#ifndef HIKCAMERADEVICE_H
#define HIKCAMERADEVICE_H

#include <QObject>
#include <memory>
#include <QImage>
#include <QVariant>
#include <QVariantMap>

#ifdef MACHINEVISION_HAS_HIK_MVS_SDK
#include "MvCameraControl.h"
#endif

class TempImageCache;

class HikCameraDevice : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(QString connectionType READ connectionType CONSTANT)
    Q_PROPERTY(QString imagePath READ imagePath NOTIFY imagePathChanged)
    Q_PROPERTY(int width READ width NOTIFY dimensionsChanged)
    Q_PROPERTY(int height READ height NOTIFY dimensionsChanged)

public:
    explicit HikCameraDevice(QObject *parent = nullptr);
    ~HikCameraDevice() override;

    QString name() const;
    void setName(const QString &name);
    bool connected() const;
    QString statusText() const;
    QString connectionType() const;
    QString imagePath() const;
    int width() const;
    int height() const;

    void setDeviceId(const QString &deviceId);
    void setCaptureTimeout(int milliseconds);
    void setConfig(const QVariantMap &config);

    Q_INVOKABLE void connect();
    Q_INVOKABLE void disconnect();
    Q_INVOKABLE QVariant capture();
    Q_INVOKABLE QVariantMap parameterValues() const;
    Q_INVOKABLE QVariantMap applyParameters(const QVariantMap &parameters);

signals:
    void nameChanged();
    void connectedChanged();
    void statusTextChanged();
    void imagePathChanged();
    void dimensionsChanged();

private:
    void setConnected(bool value);
    void setStatusText(const QString &text);
    bool openDevice(QString *error);
    void closeDevice();
    QImage frameToImage(const unsigned char *data,
                        int width,
                        int height,
                        int frameLength,
                        quint64 pixelType) const;
    bool saveImage(const QImage &image, QString *error);

    QString m_name;
    QString m_deviceId;
    QString m_statusText{QStringLiteral("Not connected")};
    QString m_imagePath;
    // 临时图像缓存：限制落盘张数，避免长期运行塞满临时目录
    std::unique_ptr<TempImageCache> m_imageCache;
    int m_captureTimeoutMs{1000};
    QVariantMap m_config;
    bool m_connected{false};
    int m_width{0};
    int m_height{0};

#ifdef MACHINEVISION_HAS_HIK_MVS_SDK
    void *m_handle{nullptr};
    MV_CC_DEVICE_INFO m_deviceInfo{};
    QByteArray m_frameBuffer;
    qint64 m_payloadSize{0};
    quint64 m_pixelType{0};
#endif
};

#endif // HIKCAMERADEVICE_H
