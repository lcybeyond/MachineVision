#include "AravisCameraPlugin.h"

#include "AravisCameraDevice.h"

#ifdef signals
#undef signals
#endif
#include <arv.h>

namespace {
QString textOrEmpty(const char *value)
{
    return value ? QString::fromUtf8(value).trimmed() : QString();
}

QString deviceDisplayName(const QString &vendor,
                          const QString &model,
                          const QString &serial)
{
    QString display;
    if (!vendor.isEmpty())
        display += vendor;
    if (!model.isEmpty()) {
        if (!display.isEmpty())
            display += QLatin1Char(' ');
        display += model;
    }
    if (!serial.isEmpty()) {
        if (display.isEmpty())
            display = serial;
        else
            display += QStringLiteral(" (%1)").arg(serial);
    }
    return display;
}
}

AravisCameraPlugin::AravisCameraPlugin(QObject *parent)
    : QObject(parent)
{
}

QVariantMap AravisCameraPlugin::metadata() const
{
    return {
        {QStringLiteral("apiVersion"), 1},
        {QStringLiteral("sdkConfigured"), true},
        {QStringLiteral("sdkVersion"), QStringLiteral(ARAVIS_VERSION)},
        {QStringLiteral("status"),
         QStringLiteral("Aravis %1 configured").arg(QStringLiteral(ARAVIS_VERSION))}
    };
}

QVariantList AravisCameraPlugin::enumerateDevices()
{
    m_lastError.clear();
    arv_update_device_list();

    QVariantList devices;
    const unsigned int count = arv_get_n_devices();
    for (unsigned int index = 0; index < count; ++index) {
        const QString id = textOrEmpty(arv_get_device_id(index));
        if (id.isEmpty())
            continue;

        const QString vendor = textOrEmpty(arv_get_device_vendor(index));
        const QString model = textOrEmpty(arv_get_device_model(index));
        const QString serial = textOrEmpty(arv_get_device_serial_nbr(index));
        const QString protocol = textOrEmpty(arv_get_device_protocol(index));
        const QString address = textOrEmpty(arv_get_device_address(index));
        const QString physicalId = textOrEmpty(arv_get_device_physical_id(index));

        QString name = deviceDisplayName(vendor, model, serial);
        if (name.isEmpty())
            name = id;

        devices.append(QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("name"), name},
            {QStringLiteral("serial"), serial},
            {QStringLiteral("model"), model},
            {QStringLiteral("vendor"), vendor},
            {QStringLiteral("transport"), protocol},
            {QStringLiteral("address"), address},
            {QStringLiteral("physicalId"), physicalId},
            {QStringLiteral("index"), static_cast<int>(index)}
        });
    }
    return devices;
}

QVariantMap AravisCameraPlugin::createCamera(const QString &instanceName,
                                              const QString &deviceId,
                                              const QVariantMap &config)
{
    m_lastError.clear();
    if (instanceName.trimmed().isEmpty()) {
        m_lastError = QStringLiteral("Camera instance name cannot be empty");
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), m_lastError}};
    }

    auto *camera = new AravisCameraDevice(this);
    camera->setName(instanceName);
    camera->setDeviceId(deviceId);
    camera->setConfig(config);
    return {{QStringLiteral("ok"), true}, {QStringLiteral("camera"), QVariant::fromValue(camera)}};
}

void AravisCameraPlugin::destroyCamera(QObject *camera)
{
    delete camera;
}

QString AravisCameraPlugin::lastError() const
{
    return m_lastError;
}
