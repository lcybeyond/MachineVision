#ifndef ARAVISCAMERADEVICE_H
#define ARAVISCAMERADEVICE_H

#include <QObject>
#include <memory>
#include <QImage>
#include <QVariant>
#include <QVariantMap>

typedef struct _ArvCamera ArvCamera;
typedef struct _ArvBuffer ArvBuffer;

class TempImageCache;

class AravisCameraDevice : public QObject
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
    explicit AravisCameraDevice(QObject *parent = nullptr);
    ~AravisCameraDevice() override;

    QString name() const;
    void setName(const QString &name);
    bool connected() const;
    QString statusText() const;
    QString connectionType() const;
    QString imagePath() const;
    int width() const;
    int height() const;

    void setDeviceId(const QString &deviceId);
    void setConfig(const QVariantMap &config);
    Q_INVOKABLE QVariantMap parameterValues() const;
    Q_INVOKABLE QVariantMap applyParameters(const QVariantMap &parameters);

    Q_INVOKABLE void connect();
    Q_INVOKABLE void disconnect();
    Q_INVOKABLE QVariant capture();

signals:
    void nameChanged();
    void connectedChanged();
    void statusTextChanged();
    void imagePathChanged();
    void dimensionsChanged();

private:
    void setConnected(bool value);
    void setStatusText(const QString &text);
    bool openCamera(QString *error);
    void closeCamera();
    bool applyConfig(QString *error);
    bool selectPreferredPixelFormat(QString *error);
    void updateDimensionsFromCamera();
    QImage bufferToImage(ArvBuffer *buffer, QString *error) const;
    QImage bayerToRgb8(const unsigned char *data,
                       int width,
                       int height,
                       int stride,
                       quint32 pixelFormat) const;
    bool saveImage(const QImage &image, QString *error);

    QString m_name;
    QString m_deviceId;
    QString m_statusText{QStringLiteral("Not connected")};
    QString m_imagePath;
    // 临时图像缓存：限制落盘张数，避免长期运行塞满临时目录
    std::unique_ptr<TempImageCache> m_imageCache;
    QString m_pixelFormatName;
    int m_captureTimeoutMs{3000};
    bool m_connected{false};
    int m_width{0};
    int m_height{0};
    int m_offsetX{-1};
    int m_offsetY{-1};
    int m_roiWidth{-1};
    int m_roiHeight{-1};
    QString m_requestedPixelFormat;
    QString m_triggerSource;
    double m_exposureTimeUs{-1.0};
    double m_gain{-1.0};
    double m_frameRate{-1.0};
    ArvCamera *m_camera{nullptr};
};

#endif // ARAVISCAMERADEVICE_H
