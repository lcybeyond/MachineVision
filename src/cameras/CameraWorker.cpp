#include "CameraWorker.h"

#include <QImage>
#include <QMetaObject>
#include <QThread>

namespace {
QVariant cameraProperty(QObject *camera, const char *name)
{
    return camera ? camera->property(name) : QVariant();
}
}

CameraWorker::CameraWorker(QObject *camera, QObject *parent)
    : QObject(parent)
    , m_camera(camera)
{
}

void CameraWorker::refreshState()
{
    emitState();
}

void CameraWorker::connectCamera(quint64 requestId)
{
    invokeVoid("connect");
    emitState();
    const bool connected = cameraProperty(m_camera, "connected").toBool();
    const QString error = connected
        ? QString()
        : cameraProperty(m_camera, "statusText").toString();
    emit operationFinished(requestId, QStringLiteral("connect"),
                           operationResult(connected, error));
}

void CameraWorker::disconnectCamera(quint64 requestId)
{
    invokeVoid("disconnect");
    emitState();
    emit operationFinished(requestId, QStringLiteral("disconnect"),
                           operationResult(true, QString()));
}

void CameraWorker::capture(quint64 requestId)
{
    const QVariantMap result = captureFrame();
    emit captureFinished(requestId, result);
}

void CameraWorker::readParameters(quint64 requestId)
{
    QVariantMap parameters;
    const bool invoked = m_camera && QMetaObject::invokeMethod(
        m_camera, "parameterValues", Qt::DirectConnection,
        Q_RETURN_ARG(QVariantMap, parameters));
    QVariantMap result = operationResult(invoked, invoked
        ? QString()
        : QStringLiteral("Camera does not expose parameter values"));
    result.insert(QStringLiteral("parameters"), parameters);
    emit operationFinished(requestId, QStringLiteral("readParameters"), result);
}

void CameraWorker::applyParameters(quint64 requestId,
                                   const QVariantMap &parameters)
{
    QVariantMap result = applyParametersToDevice(parameters);
    emit operationFinished(requestId, QStringLiteral("applyParameters"), result);
}

QVariantMap CameraWorker::applyParametersBlocking(const QVariantMap &parameters)
{
    return applyParametersToDevice(parameters);
}

QVariantMap CameraWorker::applyParametersToDevice(const QVariantMap &parameters)
{
    QVariantMap result;
    const bool invoked = m_camera && QMetaObject::invokeMethod(
        m_camera, "applyParameters", Qt::DirectConnection,
        Q_RETURN_ARG(QVariantMap, result), Q_ARG(QVariantMap, parameters));
    if (!invoked) {
        result = operationResult(false,
                                 QStringLiteral("Camera does not expose parameter updates"));
    } else {
        result.insert(QStringLiteral("state"), deviceState());
        emit stateChanged(result.value(QStringLiteral("state")).toMap());
    }
    return result;
}

QVariantMap CameraWorker::captureBlocking()
{
    return captureFrame();
}

QVariantMap CameraWorker::captureFrame()
{
    QVariant imageValue;
    const bool invoked = m_camera && QMetaObject::invokeMethod(
        m_camera, "capture", Qt::DirectConnection,
        Q_RETURN_ARG(QVariant, imageValue));

    const QImage image = imageValue.value<QImage>();
    QString error;
    if (!invoked) {
        error = QStringLiteral("Camera does not expose capture()");
    } else if (image.isNull()) {
        error = cameraProperty(m_camera, "statusText").toString();
        if (error.isEmpty())
            error = QStringLiteral("Camera capture failed");
    }

    QVariantMap result = deviceState(error);
    result.insert(QStringLiteral("ok"), image.isNull() ? false : true);
    result.insert(QStringLiteral("image"), imageValue);
    result.insert(QStringLiteral("error"), error);
    emitState();
    return result;
}

QVariantMap CameraWorker::deviceState(const QString &error) const
{
    QVariantMap parameters;
    if (m_camera) {
        QMetaObject::invokeMethod(m_camera, "parameterValues", Qt::DirectConnection,
                                  Q_RETURN_ARG(QVariantMap, parameters));
    }

    return {
        {QStringLiteral("available"), m_camera != nullptr},
        {QStringLiteral("connected"), cameraProperty(m_camera, "connected").toBool()},
        {QStringLiteral("statusText"), cameraProperty(m_camera, "statusText").toString()},
        {QStringLiteral("imagePath"), cameraProperty(m_camera, "imagePath").toString()},
        {QStringLiteral("width"), cameraProperty(m_camera, "width").toInt()},
        {QStringLiteral("height"), cameraProperty(m_camera, "height").toInt()},
        {QStringLiteral("connectionType"),
         cameraProperty(m_camera, "connectionType").toString()},
        {QStringLiteral("parameters"), parameters},
        {QStringLiteral("error"), error}
    };
}

QVariantMap CameraWorker::operationResult(bool ok, const QString &error) const
{
    return {
        {QStringLiteral("ok"), ok},
        {QStringLiteral("error"), error},
        {QStringLiteral("state"), deviceState(error)}
    };
}

void CameraWorker::emitState()
{
    emit stateChanged(deviceState());
}

void CameraWorker::invokeVoid(const char *method)
{
    if (m_camera)
        QMetaObject::invokeMethod(m_camera, method, Qt::DirectConnection);
}

void CameraWorker::releaseDevice(QThread *homeThread)
{
    if (!m_camera)
        return;

    invokeVoid("disconnect");
    if (homeThread && m_camera->thread() != homeThread)
        m_camera->moveToThread(homeThread);
    m_camera = nullptr;
}
