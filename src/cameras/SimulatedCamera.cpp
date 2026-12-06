// SimulatedCamera.cpp - deterministic simulated camera implementation.
// 提供模拟相机功能，包括连接管理、图像采集和测试图案生成。
// 用于在没有实际硬件的情况下进行算法测试和界面调试。

#include "SimulatedCamera.h"
#include <QPainter>
#include <QDir>
#include <QDateTime>
#include <QFont>
#include <QThread>

#include <algorithm>

namespace {
int intValue(const QVariantMap &values, const QString &key, int fallback)
{
    bool ok = false;
    const int value = values.value(key).toInt(&ok);
    return ok ? value : fallback;
}

double doubleValue(const QVariantMap &values, const QString &key, double fallback)
{
    bool ok = false;
    const double value = values.value(key).toDouble(&ok);
    return ok ? value : fallback;
}
}

SimulatedCamera::SimulatedCamera(QObject *parent)
    : AbstractConnection(parent)
{
}

// 获取图像宽度
int SimulatedCamera::width() const { return m_width; }
// 获取图像高度
int SimulatedCamera::height() const { return m_height; }
// 获取当前图像文件的路径
QString SimulatedCamera::imagePath() const { return m_imagePath; }

// 获取连接状态
bool SimulatedCamera::connected() const { return m_connected; }
// 获取状态文本描述
QString SimulatedCamera::statusText() const { return m_statusText; }
// 返回连接类型标识
QString SimulatedCamera::connectionType() const { return QStringLiteral("camera"); }

// 建立相机连接
// 生成测试图案并保存到临时文件，设置连接状态为已连接
void SimulatedCamera::connect()
{
    if (!m_connected) {
        QImage img = generateTestPattern();
        m_imagePath = saveImageToTempFile(img);
        emit imagePathChanged();
        m_connected = true;
        setStatusText(QStringLiteral("已连接 - 模拟相机"));
        emit connectedChanged();
    }
}

// 断开相机连接
// 将连接状态设置为未连接
void SimulatedCamera::disconnect()
{
    if (m_connected) {
        m_connected = false;
        setStatusText(QStringLiteral("未连接"));
        emit connectedChanged();
    }
}

// 采集一帧图像
// 生成新的测试图案并保存到临时文件，返回 QImage 对象
QVariant SimulatedCamera::capture()
{
    if (m_captureDelayMs > 0)
        QThread::msleep(static_cast<unsigned long>(m_captureDelayMs));
    QImage img = generateTestPattern();
    m_imagePath = saveImageToTempFile(img);
    emit imagePathChanged();
    return QVariant::fromValue(img);
}

void SimulatedCamera::setConfig(const QVariantMap &config)
{
    applyParameters(config);
}

QVariantMap SimulatedCamera::parameterValues() const
{
    return {
        {QStringLiteral("exposureTimeUs"), m_exposureTimeUs},
        {QStringLiteral("gain"), m_gain},
        {QStringLiteral("frameRate"), m_frameRate},
        {QStringLiteral("pixelFormat"), m_pixelFormat},
        {QStringLiteral("offsetX"), m_offsetX},
        {QStringLiteral("offsetY"), m_offsetY},
        {QStringLiteral("width"), m_width},
        {QStringLiteral("height"), m_height},
        {QStringLiteral("triggerSource"), m_triggerSource},
        {QStringLiteral("timeoutMs"), m_captureTimeoutMs},
        {QStringLiteral("captureDelayMs"), m_captureDelayMs}
    };
}

QVariantMap SimulatedCamera::applyParameters(const QVariantMap &parameters)
{
    const int previousWidth = m_width;
    const int previousHeight = m_height;

    QVariantMap values = parameterValues();
    for (auto it = parameters.constBegin(); it != parameters.constEnd(); ++it)
        values.insert(it.key(), it.value());

    m_exposureTimeUs = std::clamp(
        doubleValue(values, QStringLiteral("exposureTimeUs"), m_exposureTimeUs),
        1.0, 10000000.0);
    m_gain = std::clamp(
        doubleValue(values, QStringLiteral("gain"), m_gain), -24.0, 48.0);
    m_frameRate = std::clamp(
        doubleValue(values, QStringLiteral("frameRate"), m_frameRate), 0.1, 1000.0);
    m_captureTimeoutMs = std::clamp(
        intValue(values, QStringLiteral("timeoutMs"), m_captureTimeoutMs), 100, 60000);
    m_captureDelayMs = std::clamp(
        intValue(values, QStringLiteral("captureDelayMs"), m_captureDelayMs),
        0, 60000);
    m_width = std::clamp(intValue(values, QStringLiteral("width"), m_width), 64, 4096);
    m_height = std::clamp(intValue(values, QStringLiteral("height"), m_height), 64, 4096);
    m_offsetX = std::clamp(intValue(values, QStringLiteral("offsetX"), m_offsetX), 0, 4096);
    m_offsetY = std::clamp(intValue(values, QStringLiteral("offsetY"), m_offsetY), 0, 4096);
    m_pixelFormat = values.value(QStringLiteral("pixelFormat"),
                                 m_pixelFormat).toString();
    m_triggerSource = values.value(QStringLiteral("triggerSource"),
                                   m_triggerSource).toString();

    emit parametersChanged();
    if (m_width != previousWidth || m_height != previousHeight)
        emit dimensionsChanged();
    if (m_connected)
        capture();

    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("error"), QString()},
        {QStringLiteral("values"), parameterValues()}
    };
}

// 生成模拟测试图案
// 绘制包含渐变背景、十字准线、同心圆标定靶、矩形 ROI、
// 文字标签和随机散点的合成图像，用于模拟工业相机视野
QImage SimulatedCamera::generateTestPattern() const
{
    QImage img(m_width, m_height, QImage::Format_ARGB32);
    img.fill(Qt::black);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);

    // Gradient background
    QLinearGradient grad(0, 0, m_width, m_height);
    grad.setColorAt(0.0, QColor(30, 30, 60));
    grad.setColorAt(0.5, QColor(50, 50, 80));
    grad.setColorAt(1.0, QColor(20, 40, 50));
    p.fillRect(0, 0, m_width, m_height, grad);

    // Crosshairs
    p.setPen(QPen(QColor(0, 255, 0, 120), 1));
    p.drawLine(m_width / 2, 0, m_width / 2, m_height);
    p.drawLine(0, m_height / 2, m_width, m_height / 2);

    // Concentric circles (simulated calibration target)
    QPoint center(m_width / 2 + 15, m_height / 2 - 10);
    p.setPen(QPen(QColor(255, 80, 80, 180), 2));
    p.drawEllipse(center, 70, 70);
    p.drawEllipse(center, 50, 50);
    p.drawEllipse(center, 30, 30);
    p.drawEllipse(center, 10, 10);

    // Blue target circle
    QPoint center2(m_width / 2 - 30, m_height / 2 + 25);
    p.setPen(QPen(QColor(80, 80, 255, 180), 2));
    p.drawEllipse(center2, 40, 40);
    p.drawEllipse(center2, 20, 20);

    // Rectangle region of interest
    p.setPen(QPen(QColor(255, 255, 0, 100), 1.5, Qt::DashLine));
    p.drawRect(QRect(40, 40, 100, 80));

    // Label rectangle
    p.fillRect(QRect(m_width / 2 - 60, 8, 120, 22), QColor(0, 0, 0, 140));

    // Text
    QFont font("Arial", 11, QFont::Bold);
    p.setFont(font);
    p.setPen(QColor(255, 255, 255));
    p.drawText(QRect(0, 8, m_width, 22), Qt::AlignHCenter, "TEST TARGET");

    // Scale info
    QFont smallFont("Arial", 8);
    p.setFont(smallFont);
    p.setPen(QColor(180, 180, 180));
    p.drawText(QRect(4, m_height - 16, 180, 14), Qt::AlignLeft,
               QString("%1x%2 #%3").arg(m_width).arg(m_height).arg(m_name));

    // Some random dots (simulated particles/defects)
    p.setPen(Qt::NoPen);
    int seed = 42;
    for (int i = 0; i < 15; ++i) {
        seed = (seed * 1103515245 + 12345) & 0x7fffffff;
        int x = 30 + (seed % (m_width - 60));
        seed = (seed * 1103515245 + 12345) & 0x7fffffff;
        int y = 30 + (seed % (m_height - 60));
        seed = (seed * 1103515245 + 12345) & 0x7fffffff;
        int r = 2 + (seed % 4);
        p.setBrush(QColor(255, 255, 200, 180));
        p.drawEllipse(QPoint(x, y), r, r);
    }

    p.end();

    const double exposureScale = std::clamp(m_exposureTimeUs / 5000.0, 0.25, 2.0);
    const double gainScale = std::clamp(1.0 + m_gain / 24.0, 0.25, 3.0);
    const double brightness = std::clamp(exposureScale * gainScale, 0.2, 2.5);
    if (std::abs(brightness - 1.0) > 0.01) {
        for (int y = 0; y < img.height(); ++y) {
            auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
            for (int x = 0; x < img.width(); ++x) {
                const QRgb pixel = line[x];
                line[x] = qRgb(std::clamp(qRound(qRed(pixel) * brightness), 0, 255),
                               std::clamp(qRound(qGreen(pixel) * brightness), 0, 255),
                               std::clamp(qRound(qBlue(pixel) * brightness), 0, 255));
            }
        }
    }
    return img;
}

// 将图像保存到系统临时目录
// 文件名基于相机名称生成，格式为 PNG
QString SimulatedCamera::saveImageToTempFile(const QImage &img)
{
    QString path = QDir::tempPath() + "/camera_" + m_name + ".png";
    img.save(path, "PNG");
    return path;
}

// 设置状态文本
// 仅在文本发生变化时更新并发射信号，避免不必要的 UI 刷新
void SimulatedCamera::setStatusText(const QString &text)
{
    if (m_statusText != text) {
        m_statusText = text;
        emit statusTextChanged();
    }
}
