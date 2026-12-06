#include "HikCameraDevice.h"
#include "plugin_api/TempImageCache.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#ifdef MACHINEVISION_HAS_HIK_MVS_SDK
#include "PixelType.h"

#include <cstring>
#endif

namespace {
#ifdef MACHINEVISION_HAS_HIK_MVS_SDK
QString mvsErrorText(int code)
{
    return QStringLiteral("Hikrobot MVS error 0x%1")
        .arg(static_cast<quint32>(code), 8, 16, QLatin1Char('0'));
}

QString fixedString(const unsigned char *data, int size)
{
    int length = 0;
    while (length < size && data[length] != 0)
        ++length;
    return QString::fromUtf8(reinterpret_cast<const char *>(data), length).trimmed();
}

QString deviceSerial(const MV_CC_DEVICE_INFO *info)
{
    if (!info)
        return {};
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

QString deviceModel(const MV_CC_DEVICE_INFO *info)
{
    if (!info)
        return {};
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

QString deviceDisplayName(const MV_CC_DEVICE_INFO *info)
{
    if (!info)
        return {};
    if (info->nTLayerType == MV_GIGE_DEVICE) {
        const QString userName = fixedString(
            info->SpecialInfo.stGigEInfo.chUserDefinedName,
            sizeof(info->SpecialInfo.stGigEInfo.chUserDefinedName));
        if (!userName.isEmpty())
            return userName;
    } else if (info->nTLayerType == MV_USB_DEVICE) {
        const QString userName = fixedString(
            info->SpecialInfo.stUsb3VInfo.chUserDefinedName,
            sizeof(info->SpecialInfo.stUsb3VInfo.chUserDefinedName));
        if (!userName.isEmpty())
            return userName;
    }
    const QString model = deviceModel(info);
    const QString serial = deviceSerial(info);
    return model.isEmpty() ? serial : QStringLiteral("%1 (%2)").arg(model, serial);
}
#endif
}

HikCameraDevice::HikCameraDevice(QObject *parent)
    : QObject(parent)
{
}

HikCameraDevice::~HikCameraDevice()
{
    closeDevice();
}

QString HikCameraDevice::name() const { return m_name; }

void HikCameraDevice::setName(const QString &name)
{
    if (m_name == name)
        return;
    m_name = name;
    emit nameChanged();
}

bool HikCameraDevice::connected() const { return m_connected; }
QString HikCameraDevice::statusText() const { return m_statusText; }
QString HikCameraDevice::connectionType() const { return QStringLiteral("camera"); }
QString HikCameraDevice::imagePath() const { return m_imagePath; }
int HikCameraDevice::width() const { return m_width; }
int HikCameraDevice::height() const { return m_height; }

void HikCameraDevice::setDeviceId(const QString &deviceId)
{
    m_deviceId = deviceId;
}

void HikCameraDevice::setCaptureTimeout(int milliseconds)
{
    if (milliseconds > 0)
        m_captureTimeoutMs = milliseconds;
}

void HikCameraDevice::setConfig(const QVariantMap &config)
{
    for (auto it = config.constBegin(); it != config.constEnd(); ++it)
        m_config.insert(it.key(), it.value());
    if (m_config.contains(QStringLiteral("timeoutMs")))
        setCaptureTimeout(m_config.value(QStringLiteral("timeoutMs")).toInt());
}

QVariantMap HikCameraDevice::parameterValues() const
{
    return {
        {QStringLiteral("exposureTimeUs"),
         m_config.value(QStringLiteral("exposureTimeUs"), 5000.0).toDouble()},
        {QStringLiteral("gain"),
         m_config.value(QStringLiteral("gain"), 0.0).toDouble()},
        {QStringLiteral("frameRate"),
         m_config.value(QStringLiteral("frameRate"), 30.0).toDouble()},
        {QStringLiteral("pixelFormat"),
         m_config.value(QStringLiteral("pixelFormat"), QStringLiteral("BGR8")).toString()},
        {QStringLiteral("offsetX"),
         m_config.value(QStringLiteral("offsetX"), 0).toInt()},
        {QStringLiteral("offsetY"),
         m_config.value(QStringLiteral("offsetY"), 0).toInt()},
        {QStringLiteral("width"),
         m_config.value(QStringLiteral("width"), m_width).toInt()},
        {QStringLiteral("height"),
         m_config.value(QStringLiteral("height"), m_height).toInt()},
        {QStringLiteral("triggerSource"),
         m_config.value(QStringLiteral("triggerSource"), QString()).toString()},
        {QStringLiteral("timeoutMs"), m_captureTimeoutMs}
    };
}

QVariantMap HikCameraDevice::applyParameters(const QVariantMap &parameters)
{
    setConfig(parameters);

    if (m_connected) {
        closeDevice();
        QString error;
        if (!openDevice(&error)) {
            closeDevice();
            setConnected(false);
            setStatusText(error);
            return {
                {QStringLiteral("ok"), false},
                {QStringLiteral("error"), error},
                {QStringLiteral("values"), parameterValues()}
            };
        }
        setStatusText(QStringLiteral("Connected - Hikrobot parameters applied"));
    } else {
        setStatusText(QStringLiteral("Not connected - parameters staged"));
    }

    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("error"), QString()},
        {QStringLiteral("values"), parameterValues()}
    };
}

void HikCameraDevice::connect()
{
    if (m_connected)
        return;

#ifndef MACHINEVISION_HAS_HIK_MVS_SDK
    setStatusText(QStringLiteral("Hikrobot MVS SDK is not configured"));
    return;
#else
    QString error;
    if (!openDevice(&error)) {
        closeDevice();
        setStatusText(error);
        return;
    }

    setConnected(true);
    setStatusText(QStringLiteral("Connected - Hikrobot MVS"));
#endif
}

void HikCameraDevice::disconnect()
{
    closeDevice();
    setConnected(false);
    setStatusText(QStringLiteral("Not connected"));
}

QVariant HikCameraDevice::capture()
{
#ifndef MACHINEVISION_HAS_HIK_MVS_SDK
    setStatusText(QStringLiteral("Hikrobot MVS SDK is not configured"));
    return {};
#else
    if (!m_connected) {
        if (!openDevice(nullptr)) {
            setStatusText(QStringLiteral("Camera is not connected"));
            return {};
        }
        setConnected(true);
    }

    if (!m_handle || m_payloadSize <= 0) {
        setStatusText(QStringLiteral("Hikrobot MVS payload is not available"));
        return {};
    }

    if (m_frameBuffer.size() < m_payloadSize)
        m_frameBuffer.resize(static_cast<int>(m_payloadSize));

    MV_FRAME_OUT_INFO_EX frameInfo{};
    const int result = MV_CC_GetOneFrameTimeout(
        m_handle,
        reinterpret_cast<unsigned char *>(m_frameBuffer.data()),
        static_cast<unsigned int>(m_frameBuffer.size()),
        &frameInfo,
        static_cast<unsigned int>(m_captureTimeoutMs));
    if (result != MV_OK) {
        setStatusText(QStringLiteral("Capture failed: %1").arg(mvsErrorText(result)));
        return {};
    }

    const QImage image = frameToImage(
        reinterpret_cast<const unsigned char *>(m_frameBuffer.constData()),
        static_cast<int>(frameInfo.nWidth),
        static_cast<int>(frameInfo.nHeight),
        static_cast<int>(frameInfo.nFrameLen),
        m_pixelType);
    if (image.isNull()) {
        setStatusText(QStringLiteral("Unsupported Hikrobot pixel format"));
        return {};
    }

    if (m_width != image.width() || m_height != image.height()) {
        m_width = image.width();
        m_height = image.height();
        emit dimensionsChanged();
    }

    QString error;
    if (!saveImage(image, &error)) {
        setStatusText(error);
        return {};
    }
    setStatusText(QStringLiteral("Connected - Hikrobot %1x%2")
                      .arg(image.width())
                      .arg(image.height()));
    return QVariant::fromValue(image);
#endif
}

void HikCameraDevice::setConnected(bool value)
{
    if (m_connected == value)
        return;
    m_connected = value;
    emit connectedChanged();
}

void HikCameraDevice::setStatusText(const QString &text)
{
    if (m_statusText == text)
        return;
    m_statusText = text;
    emit statusTextChanged();
}

bool HikCameraDevice::openDevice(QString *error)
{
#ifndef MACHINEVISION_HAS_HIK_MVS_SDK
    if (error)
        *error = QStringLiteral("Hikrobot MVS SDK is not configured");
    return false;
#else
    closeDevice();

    MV_CC_DEVICE_INFO_LIST deviceList{};
    int result = MV_CC_EnumDevices(MV_GIGE_DEVICE | MV_USB_DEVICE, &deviceList);
    if (result != MV_OK) {
        if (error)
            *error = QStringLiteral("Camera enumeration failed: %1").arg(mvsErrorText(result));
        return false;
    }

    const MV_CC_DEVICE_INFO *selected = nullptr;
    for (unsigned int i = 0; i < deviceList.nDeviceNum; ++i) {
        const MV_CC_DEVICE_INFO *candidate = deviceList.pDeviceInfo[i];
        if (!candidate)
            continue;
        const QString candidateId = deviceSerial(candidate);
        const QString indexId = QStringLiteral("index:%1").arg(i);
        if (m_deviceId.isEmpty()
            || m_deviceId == candidateId
            || m_deviceId == indexId) {
            selected = candidate;
            break;
        }
    }

    if (!selected) {
        if (error) {
            *error = m_deviceId.isEmpty()
                ? QStringLiteral("No Hikrobot camera found")
                : QStringLiteral("Hikrobot camera not found: %1").arg(m_deviceId);
        }
        return false;
    }

    std::memcpy(&m_deviceInfo, selected, sizeof(MV_CC_DEVICE_INFO));
    result = MV_CC_CreateHandle(&m_handle, &m_deviceInfo);
    if (result != MV_OK || !m_handle) {
        if (error)
            *error = QStringLiteral("CreateHandle failed: %1").arg(mvsErrorText(result));
        return false;
    }

    result = MV_CC_OpenDevice(m_handle, MV_ACCESS_Exclusive, 0);
    if (result != MV_OK) {
        if (error)
            *error = QStringLiteral("OpenDevice failed: %1").arg(mvsErrorText(result));
        return false;
    }

    if (m_deviceInfo.nTLayerType == MV_GIGE_DEVICE) {
#ifdef Q_OS_MACOS
        const int packetSize = MV_CC_GetOptimalPacketSize(m_handle);
        if (packetSize > 0)
            MV_CC_SetIntValue(m_handle, "GevSCPSPacketSize", packetSize);
#else
        int packetSize = 0;
        if (MV_CC_GetOptimalPacketSize(m_handle, &packetSize) == MV_OK && packetSize > 0)
            MV_CC_SetIntValue(m_handle, "GevSCPSPacketSize", packetSize);
#endif
    }

    const QString triggerSource = m_config.value(QStringLiteral("triggerSource"))
                                      .toString().trimmed();
    if (triggerSource.isEmpty()) {
        MV_CC_SetEnumValue(m_handle, "TriggerMode", MV_TRIGGER_MODE_OFF);
    } else {
        MV_CC_SetEnumValue(m_handle, "TriggerMode", MV_TRIGGER_MODE_ON);
        result = MV_CC_SetEnumValueByString(
            m_handle, "TriggerSource", triggerSource.toUtf8().constData());
        if (result != MV_OK) {
            if (error)
                *error = QStringLiteral("TriggerSource failed: %1").arg(mvsErrorText(result));
            return false;
        }
    }

    const QString requestedPixelFormat = m_config.value(
        QStringLiteral("pixelFormat"), QStringLiteral("BGR8")).toString();
    if (requestedPixelFormat.compare(QStringLiteral("Mono8"), Qt::CaseInsensitive) == 0)
        m_pixelType = PixelType_Gvsp_Mono8;
    else if (requestedPixelFormat.compare(QStringLiteral("RGB8"), Qt::CaseInsensitive) == 0)
        m_pixelType = PixelType_Gvsp_RGB8_Packed;
    else
        m_pixelType = PixelType_Gvsp_BGR8_Packed;
    result = MV_CC_SetEnumValue(m_handle, "PixelFormat",
                                static_cast<unsigned int>(m_pixelType));
    if (result != MV_OK && requestedPixelFormat.compare(QStringLiteral("BGR8"),
                                                        Qt::CaseInsensitive) == 0) {
        m_pixelType = PixelType_Gvsp_Mono8;
        result = MV_CC_SetEnumValue(m_handle, "PixelFormat", PixelType_Gvsp_Mono8);
    }
    if (result != MV_OK) {
        if (error)
            *error = QStringLiteral("Unable to configure a supported pixel format");
        return false;
    }

    auto setIntIfPresent = [this, error](const char *key, const QString &name) {
        if (!m_config.contains(name))
            return true;
        const int value = m_config.value(name).toInt();
        const int setResult = MV_CC_SetIntValueEx(m_handle, key, value);
        if (setResult != MV_OK && error) {
            *error = QStringLiteral("%1 failed: %2").arg(name, mvsErrorText(setResult));
        }
        return setResult == MV_OK;
    };
    auto setFloatIfPresent = [this, error](const char *key, const QString &name) {
        if (!m_config.contains(name))
            return true;
        const float value = m_config.value(name).toFloat();
        const int setResult = MV_CC_SetFloatValue(m_handle, key, value);
        if (setResult != MV_OK && error) {
            *error = QStringLiteral("%1 failed: %2").arg(name, mvsErrorText(setResult));
        }
        return setResult == MV_OK;
    };

    if (!setIntIfPresent("OffsetX", QStringLiteral("offsetX"))
        || !setIntIfPresent("OffsetY", QStringLiteral("offsetY"))
        || !setIntIfPresent("Width", QStringLiteral("width"))
        || !setIntIfPresent("Height", QStringLiteral("height"))
        || !setFloatIfPresent("ExposureTime", QStringLiteral("exposureTimeUs"))
        || !setFloatIfPresent("Gain", QStringLiteral("gain"))) {
        return false;
    }

    if (m_config.contains(QStringLiteral("frameRate"))) {
        MV_CC_SetBoolValue(m_handle, "AcquisitionFrameRateEnable", true);
        if (!setFloatIfPresent("AcquisitionFrameRate", QStringLiteral("frameRate")))
            return false;
    }

    MVCC_INTVALUE_EX widthValue{};
    MVCC_INTVALUE_EX heightValue{};
    if (MV_CC_GetIntValueEx(m_handle, "Width", &widthValue) == MV_OK
        && MV_CC_GetIntValueEx(m_handle, "Height", &heightValue) == MV_OK
        && widthValue.nCurValue > 0 && heightValue.nCurValue > 0) {
        const int width = static_cast<int>(widthValue.nCurValue);
        const int height = static_cast<int>(heightValue.nCurValue);
        if (m_width != width || m_height != height) {
            m_width = width;
            m_height = height;
            emit dimensionsChanged();
        }
    }

    MVCC_INTVALUE_EX payloadInfo{};
    result = MV_CC_GetIntValueEx(m_handle, "PayloadSize", &payloadInfo);
    if (result != MV_OK || payloadInfo.nCurValue <= 0) {
        if (error)
            *error = QStringLiteral("PayloadSize query failed: %1").arg(mvsErrorText(result));
        return false;
    }
    m_payloadSize = payloadInfo.nCurValue;
    m_frameBuffer.resize(static_cast<int>(m_payloadSize));

    result = MV_CC_StartGrabbing(m_handle);
    if (result != MV_OK) {
        if (error)
            *error = QStringLiteral("StartGrabbing failed: %1").arg(mvsErrorText(result));
        return false;
    }
    return true;
#endif
}

void HikCameraDevice::closeDevice()
{
#ifdef MACHINEVISION_HAS_HIK_MVS_SDK
    if (m_handle) {
        MV_CC_StopGrabbing(m_handle);
        MV_CC_CloseDevice(m_handle);
        MV_CC_DestroyHandle(m_handle);
        m_handle = nullptr;
    }
    m_frameBuffer.clear();
    m_payloadSize = 0;
#endif
}

QImage HikCameraDevice::frameToImage(const unsigned char *data,
                                     int width,
                                     int height,
                                     int frameLength,
                                     quint64 pixelType) const
{
#ifndef MACHINEVISION_HAS_HIK_MVS_SDK
    Q_UNUSED(data)
    Q_UNUSED(width)
    Q_UNUSED(height)
    Q_UNUSED(frameLength)
    Q_UNUSED(pixelType)
    return {};
#else
    if (!data || width <= 0 || height <= 0)
        return {};

    if (pixelType == PixelType_Gvsp_BGR8_Packed) {
        const int stride = width * 3;
        if (frameLength < stride * height)
            return {};
        return QImage(data, width, height, stride, QImage::Format_BGR888).copy();
    }

    if (pixelType == PixelType_Gvsp_RGB8_Packed) {
        const int stride = width * 3;
        if (frameLength < stride * height)
            return {};
        return QImage(data, width, height, stride, QImage::Format_RGB888).copy();
    }

    if (pixelType == PixelType_Gvsp_Mono8) {
        if (frameLength < width * height)
            return {};
        return QImage(data, width, height, width, QImage::Format_Grayscale8).copy();
    }
    return {};
#endif
}

bool HikCameraDevice::saveImage(const QImage &image, QString *error)
{
    // 每帧落盘供界面显示；缓存自动保留最近 200 张，避免长期运行塞满临时目录
    if (!m_imageCache)
        m_imageCache.reset(new TempImageCache(QStringLiteral("camera_") + m_name));
    const QString path = m_imageCache->save(image, error);
    if (path.isEmpty())
        return false;

    m_imagePath = path;
    emit imagePathChanged();
    return true;
}
