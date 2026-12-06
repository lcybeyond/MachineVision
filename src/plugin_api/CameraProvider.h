#ifndef ICAMERAPROVIDER_H
#define ICAMERAPROVIDER_H

#include <QObject>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

// Stable application-level interface for camera provider plugins.
// Only Qt value types and QObject pointers cross the plugin boundary.
class ICameraProvider
{
public:
    virtual ~ICameraProvider() = default;

    virtual QVariantMap metadata() const = 0;
    virtual QVariantList enumerateDevices() = 0;

    // Returns { "ok": bool, "camera": QObject*, "error": QString }.
    // The returned camera must expose the following meta-object contract:
    // properties: name, connected, statusText, connectionType, imagePath,
    //             width, height
    // methods: connect(), disconnect(), capture()
    virtual QVariantMap createCamera(const QString &instanceName,
                                     const QString &deviceId,
                                     const QVariantMap &config) = 0;
    virtual void destroyCamera(QObject *camera) = 0;

    virtual QString lastError() const { return {}; }
};

#define MACHINEVISION_CAMERA_PROVIDER_IID \
    "com.lcy.machinevision.ICameraProvider/1.0"

#endif // ICAMERAPROVIDER_H
