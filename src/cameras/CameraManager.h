#ifndef CAMERAMANAGER_H
#define CAMERAMANAGER_H

#include <QObject>
#include <QHash>
#include <QPointer>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class PluginManager;
class CameraWorker;
class QThread;

class CameraManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList cameras READ cameras NOTIFY camerasChanged)
    Q_PROPERTY(QVariantList cameraProviders READ cameraProviders NOTIFY cameraProvidersChanged)
    Q_PROPERTY(QObject *pluginManager READ pluginManager WRITE setPluginManager
               NOTIFY pluginManagerChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    QML_ELEMENT

public:
    explicit CameraManager(QObject *parent = nullptr);
    ~CameraManager() override;

    QVariantList cameras() const;
    QVariantList cameraProviders() const;
    QObject *pluginManager() const;
    void setPluginManager(QObject *manager);
    QString lastError() const;

    Q_INVOKABLE QObject *createCamera(const QString &name,
                                      const QString &providerId,
                                      const QString &deviceId,
                                      const QVariantMap &config);
    Q_INVOKABLE QObject *createSimulatedCamera(const QString &name);
    Q_INVOKABLE void removeCamera(const QString &name);
    Q_INVOKABLE QObject *camera(const QString &name) const;

    // Requests return immediately; completion is reported by the signals below.
    Q_INVOKABLE void connectCamera(const QString &name);
    Q_INVOKABLE void disconnectCamera(const QString &name);
    Q_INVOKABLE void captureCamera(const QString &name);
    Q_INVOKABLE void refreshCameraParameters(const QString &name);
    Q_INVOKABLE void applyCameraParametersAsync(const QString &name,
                                                const QVariantMap &parameters);

    // Blocking compatibility API. UI code should not call this directly.
    QVariant capture(const QString &name);
    Q_INVOKABLE QVariantList devicesForProvider(const QString &providerId);
    Q_INVOKABLE QStringList cameraNames() const;
    Q_INVOKABLE QVariantMap cameraInfo(const QString &name) const;
    Q_INVOKABLE QVariantMap cameraParameters(const QString &name);
    QVariantMap applyCameraParameters(const QString &name,
                                      const QVariantMap &parameters);

    // Used by ScriptApi to wait on the camera I/O thread instead of the UI thread.
    Q_INVOKABLE QObject *cameraWorker(const QString &name) const;

signals:
    void camerasChanged();
    void cameraProvidersChanged();
    void pluginManagerChanged();
    void lastErrorChanged();
    void cameraStateChanged(const QString &name);
    void cameraCaptureFinished(const QString &name, const QString &imagePath,
                               const QString &error);
    void cameraOperationFinished(const QString &name, const QString &operation,
                                 const QVariantMap &result);

private:
    quint64 nextRequestId();
    bool attachCameraWorker(const QString &name, QObject *cameraObject);
    void updateCameraState(const QString &name, const QVariantMap &state);
    QVariantMap cachedCameraState(const QString &name) const;
    void setLastError(const QString &message);
    bool hasCameraContract(QObject *candidate) const;

    QHash<QString, QObject *> m_cameras;
    QHash<QString, CameraWorker *> m_cameraWorkers;
    QHash<QString, QThread *> m_cameraThreads;
    QHash<QString, QString> m_cameraProviders;
    QHash<QString, QString> m_cameraDevices;
    QHash<QString, QVariantMap> m_cameraConfigs;
    QHash<QString, QVariantMap> m_cameraStates;
    QPointer<PluginManager> m_pluginManager;
    QString m_lastError;
    quint64 m_requestSequence{0};
};

#endif // CAMERAMANAGER_H
