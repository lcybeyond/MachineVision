#include "CameraManager.h"

#include "CameraWorker.h"
#include "auth/AuthManager.h"
#include "cameras/PluginManager.h"
#include "cameras/SimulatedCamera.h"

#include <QImage>
#include <QMetaObject>
#include <QQmlEngine>
#include <QThread>
#include <QtDebug>

namespace {
const QString kSimulatorProvider = QStringLiteral("builtin.simulator");

QVariantMap initialCameraState(const QVariantMap &config)
{
    return {
        {QStringLiteral("available"), true},
        {QStringLiteral("connected"), false},
        {QStringLiteral("statusText"), QStringLiteral("未连接")},
        {QStringLiteral("imagePath"), QString()},
        {QStringLiteral("width"), config.value(QStringLiteral("width"), 0).toInt()},
        {QStringLiteral("height"), config.value(QStringLiteral("height"), 0).toInt()},
        {QStringLiteral("connectionType"), QStringLiteral("camera")},
        {QStringLiteral("parameters"), config},
        {QStringLiteral("error"), QString()}
    };
}
}

CameraManager::CameraManager(QObject *parent)
    : QObject(parent)
{
}

CameraManager::~CameraManager()
{
    const auto names = m_cameras.keys();
    for (const QString &name : names)
        removeCamera(name);
}

QVariantList CameraManager::cameras() const
{
    QVariantList result;
    for (QObject *cameraObject : m_cameras)
        result.append(QVariant::fromValue(cameraObject));
    return result;
}

QVariantList CameraManager::cameraProviders() const
{
    QVariantList result;
    result.append(QVariantMap{
        {QStringLiteral("id"), kSimulatorProvider},
        {QStringLiteral("name"), QStringLiteral("Built-in Simulator")},
        {QStringLiteral("version"), QStringLiteral("1.0")},
        {QStringLiteral("apiVersion"), 1},
        {QStringLiteral("status"), QStringLiteral("builtin")},
        {QStringLiteral("sdkConfigured"), true}
    });

    if (m_pluginManager)
        result.append(m_pluginManager->cameraProviders());
    return result;
}

QObject *CameraManager::pluginManager() const
{
    return m_pluginManager;
}

void CameraManager::setPluginManager(QObject *manager)
{
    auto *pluginManager = qobject_cast<PluginManager *>(manager);
    if (m_pluginManager == pluginManager)
        return;

    if (m_pluginManager)
        disconnect(m_pluginManager, nullptr, this, nullptr);

    m_pluginManager = pluginManager;
    if (m_pluginManager) {
        connect(m_pluginManager, &PluginManager::pluginsChanged,
                this, &CameraManager::cameraProvidersChanged);
    }
    emit pluginManagerChanged();
    emit cameraProvidersChanged();
}

QString CameraManager::lastError() const
{
    return m_lastError;
}

QObject *CameraManager::createCamera(const QString &name,
                                     const QString &providerId,
                                     const QString &deviceId,
                                     const QVariantMap &config)
{
    if (name.isEmpty()) {
        setLastError(QStringLiteral("Camera name cannot be empty."));
        return nullptr;
    }
    if (m_cameras.contains(name)) {
        setLastError(QStringLiteral("Camera already exists: %1").arg(name));
        return nullptr;
    }

    QObject *cameraObject = nullptr;
    if (providerId == kSimulatorProvider) {
        auto *simulator = new SimulatedCamera;
        simulator->setName(name);
        simulator->setConfig(config);
        cameraObject = simulator;
    } else {
        if (!m_pluginManager) {
            setLastError(QStringLiteral("PluginManager is not available."));
            return nullptr;
        }

        const QVariantMap result = m_pluginManager->createCamera(
            providerId, name, deviceId, config);
        if (!result.value(QStringLiteral("ok")).toBool()) {
            setLastError(result.value(QStringLiteral("error")).toString());
            return nullptr;
        }

        cameraObject = result.value(QStringLiteral("camera")).value<QObject *>();
        if (!cameraObject || !hasCameraContract(cameraObject)) {
            if (cameraObject)
                m_pluginManager->destroyCamera(providerId, cameraObject);
            setLastError(QStringLiteral("Camera provider returned an invalid camera object."));
            return nullptr;
        }
    }

    m_cameras.insert(name, cameraObject);
    m_cameraProviders.insert(name, providerId);
    m_cameraDevices.insert(name, deviceId);
    m_cameraConfigs.insert(name, config);
    m_cameraStates.insert(name, initialCameraState(config));

    // The manager owns camera devices for their whole lifetime. Without this,
    // QML can take JavaScript ownership of a QObject returned by an invokable
    // method and destroy the device while its I/O worker still references it.
    QQmlEngine::setObjectOwnership(cameraObject, QQmlEngine::CppOwnership);

    if (!attachCameraWorker(name, cameraObject)) {
        m_cameras.remove(name);
        m_cameraProviders.remove(name);
        m_cameraDevices.remove(name);
        m_cameraConfigs.remove(name);
        m_cameraStates.remove(name);
        if (providerId == kSimulatorProvider || !m_pluginManager)
            delete cameraObject;
        else
            m_pluginManager->destroyCamera(providerId, cameraObject);
        setLastError(QStringLiteral("Unable to start camera I/O thread: %1").arg(name));
        return nullptr;
    }

    setLastError(QString());
    emit camerasChanged();
    return cameraObject;
}

QObject *CameraManager::createSimulatedCamera(const QString &name)
{
    return createCamera(name, kSimulatorProvider, QString(), {});
}

void CameraManager::removeCamera(const QString &name)
{
    QObject *cameraObject = m_cameras.take(name);
    if (!cameraObject)
        return;

    const QString providerId = m_cameraProviders.take(name);
    m_cameraDevices.remove(name);
    m_cameraConfigs.remove(name);
    m_cameraStates.remove(name);

    CameraWorker *worker = m_cameraWorkers.take(name);
    QThread *thread = m_cameraThreads.take(name);
    if (worker && thread && thread->isRunning()) {
        QThread *homeThread = this->thread();
        QMetaObject::invokeMethod(worker, [worker, homeThread]() {
            worker->releaseDevice(homeThread);
            worker->moveToThread(homeThread);
        }, Qt::BlockingQueuedConnection);
        thread->quit();
        thread->wait();
    }
    delete worker;
    delete thread;

    if (providerId == kSimulatorProvider || !m_pluginManager)
        delete cameraObject;
    else
        m_pluginManager->destroyCamera(providerId, cameraObject);

    emit camerasChanged();
}

QObject *CameraManager::camera(const QString &name) const
{
    return m_cameras.value(name, nullptr);
}

QObject *CameraManager::cameraWorker(const QString &name) const
{
    return m_cameraWorkers.value(name, nullptr);
}

void CameraManager::connectCamera(const QString &name)
{
    CameraWorker *worker = m_cameraWorkers.value(name, nullptr);
    if (!worker) {
        const QString error = QStringLiteral("Camera not found: %1").arg(name);
        setLastError(error);
        emit cameraOperationFinished(name, QStringLiteral("connect"),
                                     {{QStringLiteral("ok"), false},
                                      {QStringLiteral("error"), error}});
        return;
    }
    const quint64 requestId = nextRequestId();
    QMetaObject::invokeMethod(worker, [worker, requestId]() {
        worker->connectCamera(requestId);
    }, Qt::QueuedConnection);
}

void CameraManager::disconnectCamera(const QString &name)
{
    CameraWorker *worker = m_cameraWorkers.value(name, nullptr);
    if (!worker) {
        const QString error = QStringLiteral("Camera not found: %1").arg(name);
        setLastError(error);
        emit cameraOperationFinished(name, QStringLiteral("disconnect"),
                                     {{QStringLiteral("ok"), false},
                                      {QStringLiteral("error"), error}});
        return;
    }
    const quint64 requestId = nextRequestId();
    QMetaObject::invokeMethod(worker, [worker, requestId]() {
        worker->disconnectCamera(requestId);
    }, Qt::QueuedConnection);
}

void CameraManager::captureCamera(const QString &name)
{
    CameraWorker *worker = m_cameraWorkers.value(name, nullptr);
    if (!worker) {
        const QString error = QStringLiteral("Camera not found: %1").arg(name);
        setLastError(error);
        emit cameraCaptureFinished(name, QString(), error);
        return;
    }
    const quint64 requestId = nextRequestId();
    QMetaObject::invokeMethod(worker, [worker, requestId]() {
        worker->capture(requestId);
    }, Qt::QueuedConnection);
}

void CameraManager::refreshCameraParameters(const QString &name)
{
    CameraWorker *worker = m_cameraWorkers.value(name, nullptr);
    if (!worker) {
        const QString error = QStringLiteral("Camera not found: %1").arg(name);
        setLastError(error);
        emit cameraOperationFinished(name, QStringLiteral("readParameters"),
                                     {{QStringLiteral("ok"), false},
                                      {QStringLiteral("error"), error}});
        return;
    }
    const quint64 requestId = nextRequestId();
    QMetaObject::invokeMethod(worker, [worker, requestId]() {
        worker->readParameters(requestId);
    }, Qt::QueuedConnection);
}

void CameraManager::applyCameraParametersAsync(const QString &name,
                                               const QVariantMap &parameters)
{
    if (!AuthManager::permit(QStringLiteral("camera.configure"),
                             QStringLiteral("修改相机参数"))) {
        const QString error = QStringLiteral("当前用户无权修改相机参数");
        setLastError(error);
        emit cameraOperationFinished(name, QStringLiteral("applyParameters"),
                                     {{QStringLiteral("ok"), false},
                                      {QStringLiteral("error"), error}});
        return;
    }
    CameraWorker *worker = m_cameraWorkers.value(name, nullptr);
    if (!worker) {
        const QString error = QStringLiteral("Camera not found: %1").arg(name);
        setLastError(error);
        emit cameraOperationFinished(name, QStringLiteral("applyParameters"),
                                     {{QStringLiteral("ok"), false},
                                      {QStringLiteral("error"), error}});
        return;
    }
    const quint64 requestId = nextRequestId();
    QMetaObject::invokeMethod(worker, [worker, requestId, parameters]() {
        worker->applyParameters(requestId, parameters);
    }, Qt::QueuedConnection);
}

QVariant CameraManager::capture(const QString &name)
{
    CameraWorker *worker = m_cameraWorkers.value(name, nullptr);
    if (!worker) {
        setLastError(QStringLiteral("Camera not found: %1").arg(name));
        return {};
    }

    QVariantMap result;
    const Qt::ConnectionType connection = worker->thread() == QThread::currentThread()
        ? Qt::DirectConnection : Qt::BlockingQueuedConnection;
    const bool invoked = QMetaObject::invokeMethod(worker, [worker, &result]() {
        result = worker->captureBlocking();
    }, connection);
    if (!invoked) {
        setLastError(QStringLiteral("Camera capture request failed: %1").arg(name));
        return {};
    }

    const QVariantMap state = result.value(QStringLiteral("state")).toMap();
    if (!state.isEmpty())
        updateCameraState(name, state);
    const QString error = result.value(QStringLiteral("error")).toString();
    setLastError(error);

    const QImage image = result.value(QStringLiteral("image")).value<QImage>();
    return image.isNull() ? QVariant() : QVariant::fromValue(image);
}

QVariantList CameraManager::devicesForProvider(const QString &providerId)
{
    if (providerId == kSimulatorProvider) {
        return {QVariantMap{
            {QStringLiteral("id"), QStringLiteral("simulator")},
            {QStringLiteral("name"), QStringLiteral("Simulated 320x240 source")},
            {QStringLiteral("serial"), QStringLiteral("simulator")}
        }};
    }

    if (!m_pluginManager) {
        setLastError(QStringLiteral("PluginManager is not available."));
        return {};
    }

    const QVariantMap info = m_pluginManager->providerInfo(providerId);
    const QVariantMap providerMetadata = info
        .value(QStringLiteral("providerMetadata")).toMap();
    if (providerMetadata.contains(QStringLiteral("sdkConfigured"))
        && !providerMetadata.value(QStringLiteral("sdkConfigured")).toBool()) {
        setLastError(providerMetadata.value(QStringLiteral("status")).toString());
        return {};
    }

    const QVariantList devices = m_pluginManager->enumerateDevices(providerId);
    if (devices.isEmpty()) {
        const QString error = m_pluginManager->lastError();
        if (!error.isEmpty())
            setLastError(error);
        else if (!info.value(QStringLiteral("error")).toString().isEmpty())
            setLastError(info.value(QStringLiteral("error")).toString());
    } else {
        setLastError(QString());
    }
    return devices;
}

QStringList CameraManager::cameraNames() const
{
    QStringList names = m_cameras.keys();
    names.sort();
    return names;
}

QVariantMap CameraManager::cameraInfo(const QString &name) const
{
    if (!m_cameras.contains(name)) {
        return {
            {QStringLiteral("name"), name},
            {QStringLiteral("available"), false}
        };
    }

    QVariantMap info = cachedCameraState(name);
    info.insert(QStringLiteral("name"), name);
    info.insert(QStringLiteral("providerId"), m_cameraProviders.value(name));
    info.insert(QStringLiteral("deviceId"), m_cameraDevices.value(name));
    return info;
}

QVariantMap CameraManager::cameraParameters(const QString &name)
{
    if (!m_cameras.contains(name)) {
        setLastError(QStringLiteral("Camera not found: %1").arg(name));
        return {};
    }
    setLastError(QString());
    const QVariantMap parameters = cachedCameraState(name)
        .value(QStringLiteral("parameters")).toMap();
    return parameters.isEmpty() ? m_cameraConfigs.value(name) : parameters;
}

QVariantMap CameraManager::applyCameraParameters(const QString &name,
                                                 const QVariantMap &parameters)
{
    if (!AuthManager::permit(QStringLiteral("camera.configure"),
                             QStringLiteral("修改相机参数"))) {
        setLastError(QStringLiteral("当前用户无权修改相机参数"));
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), lastError()}};
    }
    CameraWorker *worker = m_cameraWorkers.value(name, nullptr);
    if (!worker) {
        const QString error = QStringLiteral("Camera not found: %1").arg(name);
        setLastError(error);
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), error}};
    }

    QVariantMap result;
    const Qt::ConnectionType connection = worker->thread() == QThread::currentThread()
        ? Qt::DirectConnection : Qt::BlockingQueuedConnection;
    if (!QMetaObject::invokeMethod(worker, [worker, &result, parameters]() {
            result = worker->applyParametersBlocking(parameters);
        }, connection)) {
        const QString error = QStringLiteral("Camera parameter request failed: %1")
                                  .arg(name);
        setLastError(error);
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), error}};
    }

    const QVariantMap state = result.value(QStringLiteral("state")).toMap();
    if (!state.isEmpty())
        updateCameraState(name, state);
    const bool ok = result.value(QStringLiteral("ok"), true).toBool();
    if (ok) {
        const QVariantMap values = result.value(QStringLiteral("values")).toMap();
        m_cameraConfigs.insert(name, values.isEmpty() ? parameters : values);
        setLastError(QString());
    } else {
        setLastError(result.value(QStringLiteral("error")).toString());
    }
    return result;
}

quint64 CameraManager::nextRequestId()
{
    return ++m_requestSequence;
}

bool CameraManager::attachCameraWorker(const QString &name, QObject *cameraObject)
{
    auto *thread = new QThread(this);
    auto *worker = new CameraWorker(cameraObject);

    if (cameraObject->parent())
        cameraObject->setParent(nullptr);
    cameraObject->moveToThread(thread);
    worker->moveToThread(thread);

    connect(worker, &CameraWorker::stateChanged, this,
            [this, name](const QVariantMap &state) {
                if (!m_cameras.contains(name))
                    return;
                updateCameraState(name, state);
            });
    connect(worker, &CameraWorker::captureFinished, this,
            [this, name](quint64, const QVariantMap &result) {
                if (!m_cameras.contains(name))
                    return;
                const QVariantMap state = result.value(QStringLiteral("state")).toMap();
                if (!state.isEmpty())
                    updateCameraState(name, state);
                const QString error = result.value(QStringLiteral("error")).toString();
                setLastError(error);
                emit cameraCaptureFinished(
                    name, state.value(QStringLiteral("imagePath")).toString(), error);
            });
    connect(worker, &CameraWorker::operationFinished, this,
            [this, name](quint64, const QString &operation,
                         const QVariantMap &result) {
                if (!m_cameras.contains(name))
                    return;
                const QVariantMap state = result.value(QStringLiteral("state")).toMap();
                if (!state.isEmpty())
                    updateCameraState(name, state);
                if (operation == QStringLiteral("applyParameters")
                    && result.value(QStringLiteral("ok"), true).toBool()) {
                    const QVariantMap values = result.value(QStringLiteral("values")).toMap();
                    if (!values.isEmpty())
                        m_cameraConfigs.insert(name, values);
                }
                setLastError(result.value(QStringLiteral("error")).toString());
                emit cameraOperationFinished(name, operation, result);
            });

    thread->start();
    if (!thread->isRunning()) {
        delete worker;
        delete thread;
        return false;
    }

    m_cameraWorkers.insert(name, worker);
    m_cameraThreads.insert(name, thread);
    QMetaObject::invokeMethod(worker, &CameraWorker::refreshState,
                              Qt::QueuedConnection);
    return true;
}

void CameraManager::updateCameraState(const QString &name, const QVariantMap &state)
{
    if (!m_cameras.contains(name))
        return;
    m_cameraStates.insert(name, state);
    const QVariantMap parameters = state.value(QStringLiteral("parameters")).toMap();
    if (!parameters.isEmpty())
        m_cameraConfigs.insert(name, parameters);
    emit cameraStateChanged(name);
}

QVariantMap CameraManager::cachedCameraState(const QString &name) const
{
    return m_cameraStates.value(name, initialCameraState(m_cameraConfigs.value(name)));
}

void CameraManager::setLastError(const QString &message)
{
    if (m_lastError == message)
        return;
    m_lastError = message;
    emit lastErrorChanged();
}

bool CameraManager::hasCameraContract(QObject *candidate) const
{
    const QMetaObject *meta = candidate->metaObject();
    const char *requiredProperties[] = {"name", "connected", "statusText",
                                        "connectionType", "imagePath",
                                        "width", "height"};
    for (const char *propertyName : requiredProperties) {
        if (meta->indexOfProperty(propertyName) < 0)
            return false;
    }
    return meta->indexOfMethod("connect()") >= 0
        && meta->indexOfMethod("disconnect()") >= 0
        && meta->indexOfMethod("capture()") >= 0
        && meta->indexOfMethod("parameterValues()") >= 0
        && meta->indexOfMethod("applyParameters(QVariantMap)") >= 0;
}
