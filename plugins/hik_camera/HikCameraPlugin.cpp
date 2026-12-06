#include "HikCameraPlugin.h"

#include "HikCameraDevice.h"

#include <QFileInfo>

#ifdef MACHINEVISION_HAS_HIK_MVS_SDK
#include "MvCameraControl.h"
#endif

namespace {
#ifdef MACHINEVISION_HAS_HIK_MVS_SDK
QString fixedString(const unsigned char *data, int size)
{
    int length = 0;
    while (length < size && data[length] != 0)
        ++length;
    return QString::fromUtf8(reinterpret_cast<const char *>(data), length).trimmed();
}

QString serialFor(const MV_CC_DEVICE_INFO *info)
{
    if (info->nTLayerType == MV_GIGE_DEVICE) {
        return fixedString(info->SpecialInfo.stGigEInfo.chSerialNumber,
                           sizeof(info->SpecialInfo.stGigEInfo.chSerialNumber));
    }
    if (info->nTLayerType == MV_USB_DEVICE) {
        return fixedString(info->SpecialInfo.stUsb3VInfo.chSerialNumber,
                           sizeof(info->SpecialInfo.stUsb3VInfo.chSerialNumber));
    }
    return {};
}

QString modelFor(const MV_CC_DEVICE_INFO *info)
{
    if (info->nTLayerType == MV_GIGE_DEVICE) {
        return fixedString(info->SpecialInfo.stGigEInfo.chModelName,
                           sizeof(info->SpecialInfo.stGigEInfo.chModelName));
    }
    if (info->nTLayerType == MV_USB_DEVICE) {
        return fixedString(info->SpecialInfo.stUsb3VInfo.chModelName,
                           sizeof(info->SpecialInfo.stUsb3VInfo.chModelName));
    }
    return {};
}
#endif
}

HikCameraPlugin::HikCameraPlugin(QObject *parent)
    : QObject(parent)
{
}

QVariantMap HikCameraPlugin::metadata() const
{
#ifdef MACHINEVISION_HAS_HIK_MVS_SDK
    return {
        {QStringLiteral("apiVersion"), 1},
        {QStringLiteral("sdkConfigured"), true},
        {QStringLiteral("status"), QStringLiteral("Hikrobot MVS SDK configured")}
    };
#else
    return {
        {QStringLiteral("apiVersion"), 1},
        {QStringLiteral("sdkConfigured"), false},
        {QStringLiteral("status"),
         QStringLiteral("Hikrobot MVS SDK is not configured. Set HIK_MVS_ROOT before building.")}
    };
#endif
}

QVariantList HikCameraPlugin::enumerateDevices()
{
    m_lastError.clear();
#ifndef MACHINEVISION_HAS_HIK_MVS_SDK
    m_lastError = QStringLiteral("Hikrobot MVS SDK is not configured");
    return {};
#else
    MV_CC_DEVICE_INFO_LIST deviceList{};
    const int result = MV_CC_EnumDevices(MV_GIGE_DEVICE | MV_USB_DEVICE, &deviceList);
    if (result != MV_OK) {
        m_lastError = QStringLiteral("Hikrobot enumeration failed with code 0x%1")
                          .arg(static_cast<quint32>(result), 8, 16, QLatin1Char('0'));
        return {};
    }

    QVariantList devices;
    for (unsigned int i = 0; i < deviceList.nDeviceNum; ++i) {
        const MV_CC_DEVICE_INFO *info = deviceList.pDeviceInfo[i];
        if (!info)
            continue;
        const QString serial = serialFor(info);
        const QString model = modelFor(info);
        const QString transport = info->nTLayerType == MV_GIGE_DEVICE
            ? QStringLiteral("GigE")
            : QStringLiteral("USB");
        devices.append(QVariantMap{
            {QStringLiteral("id"), serial.isEmpty()
                                      ? QStringLiteral("index:%1").arg(i)
                                      : serial},
            {QStringLiteral("name"), model.isEmpty()
                                         ? QStringLiteral("Hikrobot %1").arg(transport)
                                         : QStringLiteral("%1 (%2)").arg(model, transport)},
            {QStringLiteral("serial"), serial},
            {QStringLiteral("model"), model},
            {QStringLiteral("transport"), transport},
            {QStringLiteral("index"), static_cast<int>(i)}
        });
    }
    return devices;
#endif
}

QVariantMap HikCameraPlugin::createCamera(const QString &instanceName,
                                          const QString &deviceId,
                                          const QVariantMap &config)
{
    auto *camera = new HikCameraDevice(this);
    camera->setName(instanceName);
    camera->setDeviceId(deviceId);
    camera->setConfig(config);
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("camera"), QVariant::fromValue<QObject *>(camera)},
        {QStringLiteral("error"), QString()}
    };
}

void HikCameraPlugin::destroyCamera(QObject *camera)
{
    auto *hikCamera = qobject_cast<HikCameraDevice *>(camera);
    if (!hikCamera)
        return;
    hikCamera->disconnect();
    hikCamera->deleteLater();
}

QString HikCameraPlugin::lastError() const
{
    return m_lastError;
}
