#ifndef CAMERAWORKER_H
#define CAMERAWORKER_H

#include <QObject>
#include <QVariantMap>

class QThread;

// Owns one camera object after it has been moved to a dedicated I/O thread.
// All device access must happen through this object, never from the UI thread.
class CameraWorker : public QObject
{
    Q_OBJECT

public:
    explicit CameraWorker(QObject *camera, QObject *parent = nullptr);
    ~CameraWorker() override = default;

    // Synchronous entry point used only by background script workers.
    Q_INVOKABLE QVariantMap captureBlocking();
    Q_INVOKABLE QVariantMap applyParametersBlocking(const QVariantMap &parameters);

    // Called in the worker thread. The device is moved back before deletion so
    // the plugin remains responsible for its normal lifecycle.
    void releaseDevice(QThread *homeThread);

public slots:
    void refreshState();
    void connectCamera(quint64 requestId);
    void disconnectCamera(quint64 requestId);
    void capture(quint64 requestId);
    void readParameters(quint64 requestId);
    void applyParameters(quint64 requestId, const QVariantMap &parameters);

signals:
    void stateChanged(const QVariantMap &state);
    void captureFinished(quint64 requestId, const QVariantMap &result);
    void operationFinished(quint64 requestId, const QString &operation,
                           const QVariantMap &result);

private:
    QVariantMap captureFrame();
    QVariantMap applyParametersToDevice(const QVariantMap &parameters);
    QVariantMap deviceState(const QString &error = QString()) const;
    QVariantMap operationResult(bool ok, const QString &error) const;
    void emitState();
    void invokeVoid(const char *method);

    QObject *m_camera{nullptr};
};

#endif // CAMERAWORKER_H
