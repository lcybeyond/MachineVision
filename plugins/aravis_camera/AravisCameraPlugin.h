#ifndef ARAVISCAMERAPLUGIN_H
#define ARAVISCAMERAPLUGIN_H

#include "plugin_api/CameraProvider.h"

#include <QObject>
#include <QtPlugin>

// Kept in this header as well so moc resolves Q_INTERFACES directly.
Q_DECLARE_INTERFACE(ICameraProvider, "com.lcy.machinevision.ICameraProvider/1.0")

class AravisCameraPlugin : public QObject, public ICameraProvider
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "com.lcy.machinevision.ICameraProvider/1.0"
                      FILE "aravis_camera.plugin.json")
    Q_INTERFACES(ICameraProvider)

public:
    explicit AravisCameraPlugin(QObject *parent = nullptr);

    QVariantMap metadata() const override;
    QVariantList enumerateDevices() override;
    QVariantMap createCamera(const QString &instanceName,
                             const QString &deviceId,
                             const QVariantMap &config) override;
    void destroyCamera(QObject *camera) override;
    QString lastError() const override;

private:
    mutable QString m_lastError;
};

#endif // ARAVISCAMERAPLUGIN_H
