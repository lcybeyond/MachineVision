#include "AravisCameraDevice.h"
#include "plugin_api/TempImageCache.h"

#include <QDateTime>
#include <QDir>
#include <QRegularExpression>
#include <QVector>

#ifdef signals
#undef signals
#endif
#include <arv.h>

#include <algorithm>
#include <cmath>

namespace {
QString aravisErrorText(GError **error)
{
    QString message = error && *error
        ? QString::fromUtf8((*error)->message).trimmed()
        : QStringLiteral("Unknown Aravis error");
    if (error && *error)
        g_error_free(*error);
    if (error)
        *error = nullptr;
    if (message.isEmpty())
        message = QStringLiteral("Unknown Aravis error");
    return message;
}

QString bufferStatusText(ArvBufferStatus status)
{
    switch (status) {
    case ARV_BUFFER_STATUS_SUCCESS:
        return QStringLiteral("success");
    case ARV_BUFFER_STATUS_CLEARED:
        return QStringLiteral("cleared");
    case ARV_BUFFER_STATUS_TIMEOUT:
        return QStringLiteral("timeout");
    case ARV_BUFFER_STATUS_MISSING_PACKETS:
        return QStringLiteral("missing packets");
    case ARV_BUFFER_STATUS_WRONG_PACKET_ID:
        return QStringLiteral("wrong packet id");
    case ARV_BUFFER_STATUS_SIZE_MISMATCH:
        return QStringLiteral("buffer size mismatch");
    case ARV_BUFFER_STATUS_FILLING:
        return QStringLiteral("buffer is still filling");
    case ARV_BUFFER_STATUS_ABORTED:
        return QStringLiteral("acquisition aborted");
    case ARV_BUFFER_STATUS_PAYLOAD_NOT_SUPPORTED:
        return QStringLiteral("payload not supported");
    case ARV_BUFFER_STATUS_UNKNOWN:
    default:
        return QStringLiteral("unknown status");
    }
}

int configInt(const QVariantMap &config, const QString &key, int fallback)
{
    bool ok = false;
    const int value = config.value(key).toInt(&ok);
    return ok ? value : fallback;
}

double configDouble(const QVariantMap &config, const QString &key, double fallback)
{
    bool ok = false;
    const double value = config.value(key).toDouble(&ok);
    return ok ? value : fallback;
}

enum class BayerPattern {
    RG,
    GR,
    GB,
    BG
};

BayerPattern bayerPattern(ArvPixelFormat format)
{
    switch (format) {
    case ARV_PIXEL_FORMAT_BAYER_RG_8:
        return BayerPattern::RG;
    case ARV_PIXEL_FORMAT_BAYER_GR_8:
        return BayerPattern::GR;
    case ARV_PIXEL_FORMAT_BAYER_GB_8:
        return BayerPattern::GB;
    case ARV_PIXEL_FORMAT_BAYER_BG_8:
    default:
        return BayerPattern::BG;
    }
}

int bayerChannel(BayerPattern pattern, int x, int y)
{
    const bool evenX = (x & 1) == 0;
    const bool evenY = (y & 1) == 0;
    switch (pattern) {
    case BayerPattern::RG:
        if (evenY)
            return evenX ? 0 : 1;
        return evenX ? 1 : 2;
    case BayerPattern::GR:
        if (evenY)
            return evenX ? 1 : 0;
        return evenX ? 2 : 1;
    case BayerPattern::GB:
        if (evenY)
            return evenX ? 1 : 2;
        return evenX ? 0 : 1;
    case BayerPattern::BG:
        if (evenY)
            return evenX ? 2 : 1;
        return evenX ? 1 : 0;
    }
    return 1;
}
}

AravisCameraDevice::AravisCameraDevice(QObject *parent)
    : QObject(parent)
{
}

AravisCameraDevice::~AravisCameraDevice()
{
    closeCamera();
}

QString AravisCameraDevice::name() const { return m_name; }

void AravisCameraDevice::setName(const QString &name)
{
    if (m_name == name)
        return;
    m_name = name;
    emit nameChanged();
}

bool AravisCameraDevice::connected() const { return m_connected; }
QString AravisCameraDevice::statusText() const { return m_statusText; }
QString AravisCameraDevice::connectionType() const { return QStringLiteral("camera"); }
QString AravisCameraDevice::imagePath() const { return m_imagePath; }
int AravisCameraDevice::width() const { return m_width; }
int AravisCameraDevice::height() const { return m_height; }

void AravisCameraDevice::setDeviceId(const QString &deviceId)
{
    m_deviceId = deviceId.trimmed();
}

void AravisCameraDevice::setConfig(const QVariantMap &config)
{
    if (config.contains(QStringLiteral("timeoutMs"))) {
        m_captureTimeoutMs = std::clamp(
            configInt(config, QStringLiteral("timeoutMs"), m_captureTimeoutMs),
            100, 60000);
    }
    if (config.contains(QStringLiteral("offsetX")))
        m_offsetX = configInt(config, QStringLiteral("offsetX"), m_offsetX);
    if (config.contains(QStringLiteral("offsetY")))
        m_offsetY = configInt(config, QStringLiteral("offsetY"), m_offsetY);
    if (config.contains(QStringLiteral("width")))
        m_roiWidth = configInt(config, QStringLiteral("width"), m_roiWidth);
    if (config.contains(QStringLiteral("height")))
        m_roiHeight = configInt(config, QStringLiteral("height"), m_roiHeight);
    if (config.contains(QStringLiteral("pixelFormat"))) {
        m_requestedPixelFormat = config.value(QStringLiteral("pixelFormat"))
                                     .toString().trimmed();
    }
    if (config.contains(QStringLiteral("triggerSource"))) {
        m_triggerSource = config.value(QStringLiteral("triggerSource"))
                              .toString().trimmed();
    }
    if (config.contains(QStringLiteral("exposureTimeUs"))) {
        m_exposureTimeUs = configDouble(config, QStringLiteral("exposureTimeUs"),
                                        m_exposureTimeUs);
    }
    if (config.contains(QStringLiteral("gain")))
        m_gain = configDouble(config, QStringLiteral("gain"), m_gain);
    if (config.contains(QStringLiteral("frameRate")))
        m_frameRate = configDouble(config, QStringLiteral("frameRate"), m_frameRate);
}

QVariantMap AravisCameraDevice::parameterValues() const
{
    return {
        {QStringLiteral("exposureTimeUs"), m_exposureTimeUs > 0.0 ? m_exposureTimeUs : 5000.0},
        {QStringLiteral("gain"), m_gain >= 0.0 ? m_gain : 0.0},
        {QStringLiteral("frameRate"), m_frameRate > 0.0 ? m_frameRate : 30.0},
        {QStringLiteral("pixelFormat"), m_pixelFormatName.isEmpty()
             ? m_requestedPixelFormat : m_pixelFormatName},
        {QStringLiteral("offsetX"), m_offsetX >= 0 ? m_offsetX : 0},
        {QStringLiteral("offsetY"), m_offsetY >= 0 ? m_offsetY : 0},
        {QStringLiteral("width"), m_roiWidth > 0 ? m_roiWidth : m_width},
        {QStringLiteral("height"), m_roiHeight > 0 ? m_roiHeight : m_height},
        {QStringLiteral("triggerSource"), m_triggerSource},
        {QStringLiteral("timeoutMs"), m_captureTimeoutMs}
    };
}

QVariantMap AravisCameraDevice::applyParameters(const QVariantMap &parameters)
{
    setConfig(parameters);
    if (!m_camera) {
        setStatusText(QStringLiteral("Not connected - parameters staged"));
        return {
            {QStringLiteral("ok"), true},
            {QStringLiteral("error"), QString()},
            {QStringLiteral("values"), parameterValues()}
        };
    }

    QString error;
    if (!applyConfig(&error)) {
        setStatusText(error);
        return {
            {QStringLiteral("ok"), false},
            {QStringLiteral("error"), error},
            {QStringLiteral("values"), parameterValues()}
        };
    }
    updateDimensionsFromCamera();
    setStatusText(QStringLiteral("Connected - Aravis parameters applied"));
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("error"), QString()},
        {QStringLiteral("values"), parameterValues()}
    };
}

void AravisCameraDevice::connect()
{
    QString error;
    if (!openCamera(&error)) {
        setConnected(false);
        setStatusText(error);
        return;
    }
    setConnected(true);
}

void AravisCameraDevice::disconnect()
{
    closeCamera();
    setConnected(false);
    setStatusText(QStringLiteral("Not connected"));
}

QVariant AravisCameraDevice::capture()
{
    if (!m_camera) {
        QString error;
        if (!openCamera(&error)) {
            setStatusText(error);
            return {};
        }
        setConnected(true);
    }

    GError *error = nullptr;
    ArvBuffer *buffer = arv_camera_acquisition(
        m_camera, static_cast<guint64>(m_captureTimeoutMs) * 1000, &error);
    if (!buffer) {
        setStatusText(QStringLiteral("Aravis capture failed: %1").arg(aravisErrorText(&error)));
        return {};
    }

    const ArvBufferStatus status = arv_buffer_get_status(buffer);
    if (status != ARV_BUFFER_STATUS_SUCCESS) {
        setStatusText(QStringLiteral("Aravis frame status: %1").arg(bufferStatusText(status)));
        g_object_unref(buffer);
        return {};
    }

    QString imageError;
    const QImage image = bufferToImage(buffer, &imageError);
    g_object_unref(buffer);
    if (image.isNull()) {
        setStatusText(imageError);
        return {};
    }

    if (m_width != image.width() || m_height != image.height()) {
        m_width = image.width();
        m_height = image.height();
        emit dimensionsChanged();
    }

    if (!saveImage(image, &imageError)) {
        setStatusText(imageError);
        return {};
    }

    setStatusText(QStringLiteral("Connected - Aravis %1x%2 %3")
                      .arg(image.width())
                      .arg(image.height())
                      .arg(m_pixelFormatName));
    return QVariant::fromValue(image);
}

void AravisCameraDevice::setConnected(bool value)
{
    if (m_connected == value)
        return;
    m_connected = value;
    emit connectedChanged();
}

void AravisCameraDevice::setStatusText(const QString &text)
{
    if (m_statusText == text)
        return;
    m_statusText = text;
    emit statusTextChanged();
}

bool AravisCameraDevice::openCamera(QString *error)
{
    closeCamera();
    arv_update_device_list();

    QString selectedId = m_deviceId;
    if (selectedId.isEmpty()) {
        if (arv_get_n_devices() == 0) {
            if (error)
                *error = QStringLiteral("No Aravis camera found");
            return false;
        }
        selectedId = QString::fromUtf8(arv_get_device_id(0));
    }

    const QByteArray id = selectedId.toUtf8();
    GError *gerror = nullptr;
    m_camera = arv_camera_new(id.constData(), &gerror);
    if (!m_camera) {
        if (error) {
            *error = QStringLiteral("Unable to open Aravis camera %1: %2")
                         .arg(selectedId, aravisErrorText(&gerror));
        }
        return false;
    }

    if (!applyConfig(error)) {
        closeCamera();
        return false;
    }

    updateDimensionsFromCamera();
    const char *model = arv_camera_get_model_name(m_camera, nullptr);
    const QString modelName = model ? QString::fromUtf8(model) : QStringLiteral("GenICam");
    setStatusText(QStringLiteral("Connected - Aravis %1").arg(modelName));
    return true;
}

void AravisCameraDevice::closeCamera()
{
    if (!m_camera)
        return;
    g_object_unref(m_camera);
    m_camera = nullptr;
    m_pixelFormatName.clear();
}

bool AravisCameraDevice::applyConfig(QString *error)
{
    GError *gerror = nullptr;

    if (!m_triggerSource.isEmpty()) {
        const QByteArray source = m_triggerSource.toUtf8();
        arv_camera_set_trigger(m_camera, source.constData(), &gerror);
        if (gerror) {
            if (error) {
                *error = QStringLiteral("Unable to configure trigger source: %1")
                             .arg(aravisErrorText(&gerror));
            }
            return false;
        }
    } else {
        arv_camera_clear_triggers(m_camera, &gerror);
        if (gerror)
            g_clear_error(&gerror);
    }

    if (m_roiWidth > 0 || m_roiHeight > 0
        || m_offsetX >= 0 || m_offsetY >= 0) {
        gint currentX = 0;
        gint currentY = 0;
        gint currentWidth = 0;
        gint currentHeight = 0;
        arv_camera_get_region(m_camera, &currentX, &currentY,
                              &currentWidth, &currentHeight, &gerror);
        if (gerror)
            g_clear_error(&gerror);

        const int x = m_offsetX >= 0 ? m_offsetX : currentX;
        const int y = m_offsetY >= 0 ? m_offsetY : currentY;
        const int width = m_roiWidth > 0 ? m_roiWidth : currentWidth;
        const int height = m_roiHeight > 0 ? m_roiHeight : currentHeight;
        if (width > 0 && height > 0) {
            arv_camera_set_region(m_camera, x, y, width, height, &gerror);
            if (gerror) {
                if (error) {
                    *error = QStringLiteral("Unable to configure camera region: %1")
                                 .arg(aravisErrorText(&gerror));
                }
                return false;
            }
        }
    }

    if (m_exposureTimeUs > 0.0) {
        arv_camera_set_exposure_time(m_camera, m_exposureTimeUs, &gerror);
        if (gerror) {
            if (error) {
                *error = QStringLiteral("Unable to configure exposure time: %1")
                             .arg(aravisErrorText(&gerror));
            }
            return false;
        }
    }

    if (m_gain >= 0.0) {
        arv_camera_set_gain(m_camera, m_gain, &gerror);
        if (gerror) {
            if (error) {
                *error = QStringLiteral("Unable to configure gain: %1")
                             .arg(aravisErrorText(&gerror));
            }
            return false;
        }
    }

    if (m_frameRate > 0.0 && m_triggerSource.isEmpty()) {
        arv_camera_set_frame_rate(m_camera, m_frameRate, &gerror);
        if (gerror) {
            if (error) {
                *error = QStringLiteral("Unable to configure frame rate: %1")
                             .arg(aravisErrorText(&gerror));
            }
            return false;
        }
    }

    if (!m_requestedPixelFormat.isEmpty()) {
        const QByteArray format = m_requestedPixelFormat.toUtf8();
        arv_camera_set_pixel_format_from_string(m_camera, format.constData(), &gerror);
        if (gerror) {
            if (error) {
                *error = QStringLiteral("Unable to set pixel format %1: %2")
                             .arg(m_requestedPixelFormat, aravisErrorText(&gerror));
            }
            return false;
        }
    } else {
        selectPreferredPixelFormat(nullptr);
    }

    const char *pixelFormat = arv_camera_get_pixel_format_as_string(m_camera, nullptr);
    m_pixelFormatName = pixelFormat ? QString::fromUtf8(pixelFormat) : QString();
    return true;
}

bool AravisCameraDevice::selectPreferredPixelFormat(QString *error)
{
    guint formatCount = 0;
    GError *gerror = nullptr;
    gint64 *formats = arv_camera_dup_available_pixel_formats(
        m_camera, &formatCount, &gerror);
    if (gerror || !formats) {
        if (error)
            *error = aravisErrorText(&gerror);
        return false;
    }

    const ArvPixelFormat preferred[] = {
        ARV_PIXEL_FORMAT_RGB_8_PACKED,
        ARV_PIXEL_FORMAT_BGR_8_PACKED,
        ARV_PIXEL_FORMAT_BAYER_RG_8,
        ARV_PIXEL_FORMAT_BAYER_GR_8,
        ARV_PIXEL_FORMAT_BAYER_GB_8,
        ARV_PIXEL_FORMAT_BAYER_BG_8,
        ARV_PIXEL_FORMAT_MONO_8,
        ARV_PIXEL_FORMAT_MONO_16
    };

    ArvPixelFormat selected = 0;
    for (const ArvPixelFormat candidate : preferred) {
        for (guint i = 0; i < formatCount; ++i) {
            if (static_cast<ArvPixelFormat>(formats[i]) == candidate) {
                selected = candidate;
                break;
            }
        }
        if (selected != 0)
            break;
    }
    g_free(formats);

    if (selected == 0)
        return true;

    arv_camera_set_pixel_format(m_camera, selected, &gerror);
    if (gerror) {
        if (error)
            *error = aravisErrorText(&gerror);
        return false;
    }
    return true;
}

void AravisCameraDevice::updateDimensionsFromCamera()
{
    if (!m_camera)
        return;
    gint x = 0;
    gint y = 0;
    gint width = 0;
    gint height = 0;
    arv_camera_get_region(m_camera, &x, &y, &width, &height, nullptr);
    if (m_width != width || m_height != height) {
        m_width = width;
        m_height = height;
        emit dimensionsChanged();
    }
}

QImage AravisCameraDevice::bufferToImage(ArvBuffer *buffer, QString *error) const
{
    size_t dataSize = 0;
    const auto *data = static_cast<const unsigned char *>(
        arv_buffer_get_image_data(buffer, &dataSize));
    const int width = arv_buffer_get_image_width(buffer);
    const int height = arv_buffer_get_image_height(buffer);
    if (!data || width <= 0 || height <= 0) {
        if (error)
            *error = QStringLiteral("Aravis returned an empty image buffer");
        return {};
    }

    gint xPadding = 0;
    gint yPadding = 0;
    arv_buffer_get_image_padding(buffer, &xPadding, &yPadding);
    Q_UNUSED(xPadding)
    Q_UNUSED(yPadding)

    const ArvPixelFormat pixelFormat = arv_buffer_get_image_pixel_format(buffer);
    const int rowSize = static_cast<int>(dataSize) / height;
    if (rowSize <= 0) {
        if (error)
            *error = QStringLiteral("Aravis returned an invalid image stride");
        return {};
    }

    switch (pixelFormat) {
    case ARV_PIXEL_FORMAT_MONO_8:
    case ARV_PIXEL_FORMAT_MONO_8_SIGNED:
        if (rowSize < width) {
            if (error)
                *error = QStringLiteral("Aravis Mono8 buffer is too small");
            return {};
        }
        return QImage(data, width, height, rowSize, QImage::Format_Grayscale8).copy();
    case ARV_PIXEL_FORMAT_MONO_16:
        if (rowSize < width * 2) {
            if (error)
                *error = QStringLiteral("Aravis Mono16 buffer is too small");
            return {};
        }
        return QImage(data, width, height, rowSize, QImage::Format_Grayscale16).copy();
    case ARV_PIXEL_FORMAT_RGB_8_PACKED:
        if (rowSize < width * 3) {
            if (error)
                *error = QStringLiteral("Aravis RGB8 buffer is too small");
            return {};
        }
        return QImage(data, width, height, rowSize, QImage::Format_RGB888).copy();
    case ARV_PIXEL_FORMAT_BGR_8_PACKED:
        if (rowSize < width * 3) {
            if (error)
                *error = QStringLiteral("Aravis BGR8 buffer is too small");
            return {};
        }
        return QImage(data, width, height, rowSize, QImage::Format_BGR888).copy();
    case ARV_PIXEL_FORMAT_RGBA_8_PACKED:
        if (rowSize < width * 4) {
            if (error)
                *error = QStringLiteral("Aravis RGBA8 buffer is too small");
            return {};
        }
        return QImage(data, width, height, rowSize, QImage::Format_RGBA8888).copy();
    case ARV_PIXEL_FORMAT_BGRA_8_PACKED:
        if (rowSize < width * 4) {
            if (error)
                *error = QStringLiteral("Aravis BGRA8 buffer is too small");
            return {};
        }
        return QImage(data, width, height, rowSize, QImage::Format_ARGB32).copy();
    case ARV_PIXEL_FORMAT_BAYER_RG_8:
    case ARV_PIXEL_FORMAT_BAYER_GR_8:
    case ARV_PIXEL_FORMAT_BAYER_GB_8:
    case ARV_PIXEL_FORMAT_BAYER_BG_8:
        if (rowSize < width) {
            if (error)
                *error = QStringLiteral("Aravis Bayer buffer is too small");
            return {};
        }
        return bayerToRgb8(data, width, height, rowSize, pixelFormat);
    default:
        break;
    }

    if (error) {
        *error = QStringLiteral("Unsupported Aravis pixel format 0x%1")
                     .arg(static_cast<quint32>(pixelFormat), 8, 16, QLatin1Char('0'));
    }
    return {};
}

QImage AravisCameraDevice::bayerToRgb8(const unsigned char *data,
                                       int width,
                                       int height,
                                       int stride,
                                       quint32 pixelFormat) const
{
    QImage image(width, height, QImage::Format_RGB888);
    const BayerPattern pattern = bayerPattern(pixelFormat);

    QVector<QVector<QPoint>> offsets(12);
    for (int parityY = 0; parityY < 2; ++parityY) {
        for (int parityX = 0; parityX < 2; ++parityX) {
            const int parity = parityY * 2 + parityX;
            for (int channel = 0; channel < 3; ++channel) {
                int bestDistance = 100;
                for (int dy = -2; dy <= 2; ++dy) {
                    for (int dx = -2; dx <= 2; ++dx) {
                        if (bayerChannel(pattern, parityX + dx, parityY + dy) != channel)
                            continue;
                        const int distance = std::abs(dx) + std::abs(dy);
                        if (distance < bestDistance) {
                            bestDistance = distance;
                            offsets[parity * 3 + channel].clear();
                        }
                        if (distance == bestDistance)
                            offsets[parity * 3 + channel].append(QPoint(dx, dy));
                    }
                }
            }
        }
    }

    auto sampleChannel = [&](int x, int y, int parity, int channel) {
        int sum = 0;
        int count = 0;
        for (const QPoint &offset : offsets.at(parity * 3 + channel)) {
            const int sx = std::clamp(x + offset.x(), 0, width - 1);
            const int sy = std::clamp(y + offset.y(), 0, height - 1);
            sum += data[sy * stride + sx];
            ++count;
        }
        return count > 0 ? sum / count : 0;
    };

    for (int y = 0; y < height; ++y) {
        auto *target = image.scanLine(y);
        const int parity = (y & 1) * 2;
        for (int x = 0; x < width; ++x) {
            const int pixelParity = parity + (x & 1);
            target[x * 3] = static_cast<unsigned char>(
                sampleChannel(x, y, pixelParity, 0));
            target[x * 3 + 1] = static_cast<unsigned char>(
                sampleChannel(x, y, pixelParity, 1));
            target[x * 3 + 2] = static_cast<unsigned char>(
                sampleChannel(x, y, pixelParity, 2));
        }
    }
    return image;
}

bool AravisCameraDevice::saveImage(const QImage &image, QString *error)
{
    // 每帧落盘供界面显示；缓存自动保留最近 200 张，避免长期运行塞满临时目录
    if (!m_imageCache)
        m_imageCache.reset(new TempImageCache(QStringLiteral("aravis_camera_") + m_name));
    const QString path = m_imageCache->save(image, error);
    if (path.isEmpty())
        return false;

    m_imagePath = path;
    emit imagePathChanged();
    return true;
}
