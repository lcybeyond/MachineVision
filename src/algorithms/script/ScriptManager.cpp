// ScriptManager.cpp —— 脚本引擎管理器实现
// 负责创建、管理和销毁多个 AlgorithmScriptEngine 实例，统一分配算法管理器、连接管理器、相机管理器、全局变量管理器和日志记录器
#include "ScriptManager.h"
#include "algorithms/script/AlgorithmScriptEngine.h"
#include "algorithms/script/ScriptEngineView.h"
#include "execution/ExecutionController.h"
#include "logging/Logger.h"
#include "motion/MotionManager.h"
#include "variables/GlobalVariableManager.h"

#include <QThread>

ScriptManager::ScriptManager(QObject *parent)
    : QObject(parent)
{
    // 构造函数：初始化 QObject 基类
}

ScriptManager::~ScriptManager()
{
    // 先把已迁移到脚本线程的引擎在引擎线程内删除，再停线程，避免跨线程
    // 析构 QJSEngine。
    if (m_windowThread) {
        for (int i = m_scriptEngines.size() - 1; i >= 0; --i) {
            AlgorithmScriptEngine *engine = m_scriptEngines.at(i);
            if (engine->thread() != QThread::currentThread()) {
                m_scriptEngines.removeAt(i);
                QMetaObject::invokeMethod(engine, [engine]() { delete engine; },
                                          Qt::BlockingQueuedConnection);
            }
        }
        m_windowThread->quit();
        m_windowThread->wait();
    }
    qDeleteAll(m_scriptEngines);
    m_scriptEngines.clear();
    qDeleteAll(m_views);
    m_views.clear();
}

void ScriptManager::ensureWindowThread()
{
    if (m_windowThread)
        return;
    m_windowThread = new QThread(this);
    m_windowThread->setObjectName(QStringLiteral("WindowScriptWorker"));
    m_windowThread->start();
}

QObject *ScriptManager::viewAt(int index) const
{
    if (index < 0 || index >= m_views.size())
        return nullptr;
    return m_views.at(index);
}

bool ScriptManager::runWindowScript(int index, const QString &code)
{
    auto *engine = qobject_cast<AlgorithmScriptEngine *>(engineAt(index));
    if (!engine)
        return false;
    ensureWindowThread();
    if (engine->thread() == QThread::currentThread()) {
        engine->setLogPrefix(QStringLiteral("窗口%1").arg(index + 1));
        if (!engine->prepareForWorkerThread(m_windowThread)) {
            // 引擎已在主线程创建过 JS 堆（例如手动"执行"过），无法迁移；
            // 退化为主线程同步执行仍可工作，只是没有后台线程收益。
            engine->evaluate(code);
            return true;
        }
    }
    QMetaObject::invokeMethod(engine, "evaluate", Qt::QueuedConnection,
                              Q_ARG(QString, code));
    return true;
}

void ScriptManager::stopWindowScript(int index)
{
    auto *engine = qobject_cast<AlgorithmScriptEngine *>(engineAt(index));
    if (!engine)
        return;
    if (engine->thread() == QThread::currentThread())
        engine->stop();
    else
        QMetaObject::invokeMethod(engine, "stop", Qt::QueuedConnection);
}

void ScriptManager::setAlgorithmManager(QObject *mgr)
{
    // 设置算法管理器，并向所有已创建的脚本引擎同步传递
    if (m_algoMgr != mgr) {
        m_algoMgr = mgr;
        for (auto *e : m_scriptEngines)
            e->setAlgorithmManager(mgr);
        emit algorithmManagerChanged();
    }
}

void ScriptManager::setConnectionMgr(QObject *mgr)
{
    // 设置连接管理器，并向所有已创建的脚本引擎同步传递
    if (m_connectionMgr != mgr) {
        m_connectionMgr = mgr;
        for (auto *e : m_scriptEngines)
            e->setConnectionMgr(mgr);
        emit connectionMgrChanged();
    }
}

void ScriptManager::setCameraManager(QObject *mgr)
{
    if (m_cameraManager != mgr) {
        m_cameraManager = mgr;
        for (auto *e : m_scriptEngines)
            e->setCameraManager(mgr);
        emit cameraManagerChanged();
    }
}

QObject *ScriptManager::globalVariableManager() const
{
    // 获取当前绑定的全局变量管理器
    return m_globalVarMgr;
}

void ScriptManager::setGlobalVariableManager(QObject *mgr)
{
    // 设置全局变量管理器，并向所有已创建的脚本引擎同步传递
    auto *gvm = qobject_cast<GlobalVariableManager *>(mgr);
    if (m_globalVarMgr != gvm) {
        m_globalVarMgr = gvm;
        for (auto *e : m_scriptEngines)
            e->setGlobalVariableManager(gvm);
        emit globalVariableManagerChanged();
    }
}

QObject* ScriptManager::logger() const
{
    // 获取当前绑定的日志记录器
    return m_logger;
}

void ScriptManager::setLogger(QObject *mgr)
{
    // 设置日志记录器，并向所有已创建的脚本引擎同步传递
    auto *l = qobject_cast<Logger *>(mgr);
    if (m_logger != l) {
        m_logger = l;
        for (auto *e : m_scriptEngines)
            e->setLogger(l);
        emit loggerChanged();
    }
}

QObject* ScriptManager::executionController() const
{
    return m_executionController;
}

void ScriptManager::setExecutionController(QObject *mgr)
{
    auto *controller = qobject_cast<ExecutionController *>(mgr);
    if (m_executionController != controller) {
        m_executionController = controller;
        for (auto *e : m_scriptEngines)
            e->setExecutionController(controller);
        emit executionControllerChanged();
    }
}

QObject *ScriptManager::productionStore() const
{
    return m_productionStore;
}

void ScriptManager::setProductionStore(QObject *store)
{
    if (m_productionStore == store)
        return;
    m_productionStore = store;
    for (auto *e : m_scriptEngines)
        e->setProductionStore(store);
    emit productionStoreChanged();
}

QObject *ScriptManager::motionManager() const
{
    return m_motionManager;
}

void ScriptManager::setMotionManager(QObject *manager)
{
    auto *motion = qobject_cast<MotionManager *>(manager);
    if (m_motionManager == motion)
        return;
    m_motionManager = motion;
    for (auto *e : m_scriptEngines)
        e->setMotionManager(motion);
    emit motionManagerChanged();
}

void ScriptManager::setStateMachineRunner(QObject *runner)
{
    if (m_stateMachineRunner == runner)
        return;
    m_stateMachineRunner = runner;
    for (auto *engine : std::as_const(m_scriptEngines))
        engine->setStateMachineRunner(runner);
}

void ScriptManager::setInspectionResultStore(QObject *store)
{
    if (m_inspectionResultStore == store)
        return;
    m_inspectionResultStore = store;
    for (auto *engine : std::as_const(m_scriptEngines))
        engine->setInspectionResultStore(store);
}

AlgorithmScriptEngine *ScriptManager::createEngineInternal(const QString &logPrefix,
                                                             bool registerInList)
{
    auto *engine = new AlgorithmScriptEngine(this);
    if (m_algoMgr)
        engine->setAlgorithmManager(m_algoMgr);
    if (m_connectionMgr)
        engine->setConnectionMgr(m_connectionMgr);
    if (m_cameraManager)
        engine->setCameraManager(m_cameraManager);
    if (m_globalVarMgr)
        engine->setGlobalVariableManager(m_globalVarMgr);
    if (m_logger)
        engine->setLogger(m_logger);
    if (m_executionController)
        engine->setExecutionController(m_executionController);
    if (m_productionStore)
        engine->setProductionStore(m_productionStore);
    if (m_motionManager)
        engine->setMotionManager(m_motionManager);
    if (m_stateMachineRunner)
        engine->setStateMachineRunner(m_stateMachineRunner);
    if (m_inspectionResultStore)
        engine->setInspectionResultStore(m_inspectionResultStore);

    connect(engine, &AlgorithmScriptEngine::scriptError, this, [this](const QString &message) {
        if (m_logger)
            m_logger->logError(message);
    });
    if (!logPrefix.isEmpty())
        engine->setLogPrefix(logPrefix);
    if (registerInList) {
        m_scriptEngines.append(engine);
        auto *view = new ScriptEngineView(this);
        view->attachEngine(engine);
        m_views.append(view);
        emit countChanged();
    }
    return engine;
}

QObject* ScriptManager::createEngine()
{
    return createEngineInternal(QString(), true);
}

QObject* ScriptManager::createExecutionEngine()
{
    // 执行引擎不进入窗口引擎列表：它由状态机 runner 收养并负责释放
    return createEngineInternal(QStringLiteral("状态机"), false);
}

void ScriptManager::removeEngineAt(int index)
{
    // 移除并销毁指定索引位置的脚本引擎
    if (index < 0 || index >= m_scriptEngines.size())
        return;
    AlgorithmScriptEngine *engine = m_scriptEngines.takeAt(index);
    if (index < m_views.size())
        delete m_views.takeAt(index);
    if (engine->thread() != QThread::currentThread()
            && m_windowThread && m_windowThread->isRunning()) {
        QMetaObject::invokeMethod(engine, [engine]() { delete engine; },
                                  Qt::BlockingQueuedConnection);
    } else {
        delete engine;
    }
    emit countChanged();
}

QObject* ScriptManager::engineAt(int index) const
{
    // 获取指定索引位置的脚本引擎指针
    // 索引越界时返回 nullptr
    if (index >= 0 && index < m_scriptEngines.size())
        return m_scriptEngines[index];
    return nullptr;
}

void ScriptManager::ensureCount(int count)
{
    // 确保脚本引擎数量达到指定值
    // 数量不足时创建新引擎，数量超出时销毁多余引擎
    while (m_scriptEngines.size() < count)
        createEngine();
    while (m_scriptEngines.size() > count)
        removeEngineAt(m_scriptEngines.size() - 1);
    emit countChanged();
}
