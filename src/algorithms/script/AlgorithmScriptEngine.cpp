// 文件: AlgorithmScriptEngine.cpp
// 功能: 实现 AlgorithmScriptEngine 类——算法脚本引擎，封装 QJSEngine，为 JS 脚本提供调用底层
//       算法、连接、全局变量、日志等 API 的能力

#include "AlgorithmScriptEngine.h"
#include "logging/Logger.h"
#include "execution/ExecutionController.h"
#include "motion/MotionManager.h"
#include "variables/GlobalVariableManager.h"
#include <QJSEngine>
#include <QJSValue>
#include <QMetaObject>
#include <QThread>
#include <QDebug>

// 构造函数：创建 QJSEngine 和 ScriptApi 实例，并初始化全局 JS 属性
AlgorithmScriptEngine::AlgorithmScriptEngine(QObject *parent)
    : QObject(parent)
    , m_api(new ScriptApi(nullptr))
{
    // QJSEngine 延迟到首次执行脚本时创建：窗口引擎大多没有脚本，
    // 提前建 JS 堆/内置对象会白白占用启动时间和内存。
    m_api->setEngine(this);
}

void AlgorithmScriptEngine::moveToScriptThread(QObject *threadObject)
{
    auto *thread = qobject_cast<QThread *>(threadObject);
    if (!thread || thread == this->thread())
        return;
    // 引擎的 QJSEngine 与 ScriptApi 都是无父对象，必须随引擎一起迁移；
    // 否则工作线程调用 hasFunction/evaluate 会访问主线程的 JS 引擎而崩溃。
    if (parent())
        setParent(nullptr);
    moveToThread(thread);
    if (m_api && m_api->thread() != thread)
        m_api->moveToThread(thread);
    if (m_engine && m_engine->thread() != thread)
        m_engine->moveToThread(thread);
}

bool AlgorithmScriptEngine::prepareForWorkerThread(QThread *thread)
{
    if (!thread || thread == this->thread())
        return true;
    // QJSEngine/ScriptApi 一旦创建就无法再迁移线程；窗口引擎是懒创建的，
    // 正常情况下首次运行前迁移成功，之后一直留在脚本线程。
    if (m_engine || m_api->thread() == thread)
        return m_engine == nullptr;
    if (parent())
        setParent(nullptr);
    m_api->moveToThread(thread);
    moveToThread(thread);
    return true;
}

QJSEngine *AlgorithmScriptEngine::ensureEngine()
{
    if (!m_engine) {
        m_engine = new QJSEngine();
        setupEngine();
    }
    return m_engine;
}

AlgorithmScriptEngine::~AlgorithmScriptEngine()
{
    // QJSValue 成员必须先于 QJSEngine 释放，否则析构 QJSValue 会访问已销毁的引擎
    // QJSValue 成员与 ScriptApi 必须先于 QJSEngine 释放
    m_uint8ArrayFactory = QJSValue();
    delete m_api;
    m_api = nullptr;
    delete m_engine;
    m_engine = nullptr;
}

// 设置连接管理器，供脚本 API 调用连接相关功能
void AlgorithmScriptEngine::setConnectionMgr(QObject *mgr)
{
    m_api->setConnectionMgr(mgr);
}

void AlgorithmScriptEngine::setCameraManager(QObject *mgr)
{
    m_api->setCameraManager(mgr);
}

// 设置算法管理器，供脚本 API 调用算法相关功能
void AlgorithmScriptEngine::setAlgorithmManager(QObject *mgr)
{
    m_api->setAlgorithmManager(mgr);
}

// 设置全局变量管理器，用于在脚本执行前注入全局变量
void AlgorithmScriptEngine::setGlobalVariableManager(GlobalVariableManager *mgr)
{
    m_globalVarMgr = mgr;
}

// 设置日志记录器，供脚本中 log/print 函数使用
void AlgorithmScriptEngine::setLogger(QObject *logger)
{
    m_api->setLogger(qobject_cast<Logger *>(logger));
}

void AlgorithmScriptEngine::setExecutionController(ExecutionController *controller)
{
    m_api->setExecutionController(controller);
}

void AlgorithmScriptEngine::setProductionStore(QObject *store)
{
    m_api->setProductionStore(store);
}

void AlgorithmScriptEngine::setMotionManager(MotionManager *manager)
{
    m_api->setMotionManager(manager);
}

// 设置日志前缀，用于区分不同脚本的输出
void AlgorithmScriptEngine::setStateMachineRunner(QObject *runner)
{
    m_api->setStateMachineRunner(runner);
}

void AlgorithmScriptEngine::setInspectionResultStore(QObject *store)
{
    m_api->setInspectionResultStore(store);
}

void AlgorithmScriptEngine::setLogPrefix(const QString &prefix)
{
    m_api->setLogPrefix(prefix);
}

// 初始化 JS 引擎：将 ScriptApi 的各方法注册为 JS 全局函数
void AlgorithmScriptEngine::setupEngine()
{
    QJSValue global = m_engine->globalObject();

    QJSValue apiObj = m_engine->newQObject(m_api);

    // 注册连接/寄存器相关 JS 函数
    global.setProperty("readRegs",     apiObj.property("readRegs"));
    global.setProperty("writeReg",     apiObj.property("writeReg"));
    global.setProperty("writeRegs",    apiObj.property("writeRegs"));
    global.setProperty("isConnected",  apiObj.property("isConnected"));
    global.setProperty("connStatus",   apiObj.property("connStatus"));
    global.setProperty("connNames",    apiObj.property("connectionNames"));

    // 注册算法调用相关 JS 函数
    global.setProperty("callProcess",   apiObj.property("callProcess"));
    global.setProperty("algoNames",     apiObj.property("algorithmNames"));
    global.setProperty("algoTypes",     apiObj.property("algorithmTypes"));

    // 注册结果存取相关 JS 函数
    global.setProperty("setResult",    apiObj.property("setResult"));
    global.setProperty("getResult",    apiObj.property("getResult"));
    global.setProperty("clearResults", apiObj.property("clearResults"));

    // 注册采集/显示相关 JS 函数
    global.setProperty("capture",    apiObj.property("capture"));
    global.setProperty("showResult", apiObj.property("showResult"));
    global.setProperty("setVerdict", apiObj.property("setVerdict"));
    global.setProperty("recordProduction", apiObj.property("recordProduction"));
    global.setProperty("setStatus",  apiObj.property("setStatus"));

    // 注册运动控制相关 JS 函数
    global.setProperty("homeAll",       apiObj.property("homeAll"));
    global.setProperty("homeAxis",      apiObj.property("homeAxis"));
    global.setProperty("moveToPoint",   apiObj.property("moveToPoint"));
    global.setProperty("moveAxes",      apiObj.property("moveAxes"));
    global.setProperty("stopMotion",    apiObj.property("stopMotion"));
    global.setProperty("motionPositions", apiObj.property("motionPositions"));
    global.setProperty("raiseEvent", apiObj.property("raiseEvent"));
    global.setProperty("sendText", apiObj.property("sendText"));
    global.setProperty("receiveText", apiObj.property("receiveText"));
    global.setProperty("readNode", apiObj.property("readNode"));
    global.setProperty("writeNode", apiObj.property("writeNode"));
    global.setProperty("plcReadTag", apiObj.property("plcReadTag"));
    global.setProperty("plcWriteTag", apiObj.property("plcWriteTag"));
    global.setProperty("mqttPublish", apiObj.property("mqttPublish"));
    global.setProperty("addInspectionItem", apiObj.property("addInspectionItem"));
    global.setProperty("clearInspectionItems", apiObj.property("clearInspectionItems"));

    // 注册工具类 JS 函数
    global.setProperty("log",     apiObj.property("log"));
    global.setProperty("print",   apiObj.property("log"));
    global.setProperty("now",     apiObj.property("now"));
    global.setProperty("delay",   apiObj.property("delay"));
}

// 执行一段 JS 代码：注入全局变量后求值，返回结果
QVariant AlgorithmScriptEngine::evaluate(const QString &code)
{
    setLastError(QString());
    QJSValue global = ensureEngine()->globalObject();
    injectGlobalVariables();

    QJSValue result = ensureEngine()->evaluate(code);
    if (result.isError()) {
        QString err = QString("Line %1: %2")
        .arg(result.property("lineNumber").toInt())
            .arg(result.toString());
        setLastError(err);
        emit scriptError(err);
        return QVariant();
    }
    emit scriptOutput(result.toString());
    return result.toVariant();
}

QVariant AlgorithmScriptEngine::evaluateWithContext(const QString &code,
                                                    const QVariantMap &context)
{
    setLastError(QString());
    QJSValue global = ensureEngine()->globalObject();
    const QStringList injectedVars = injectGlobalVariables();

    QJSValue machine = ensureEngine()->toScriptValue(context);
    const bool hadMachine = global.hasProperty(QStringLiteral("machine"));
    const QJSValue previousMachine = global.property(QStringLiteral("machine"));
    global.setProperty(QStringLiteral("machine"), machine);

    QStringList contextVars;
    for (auto it = context.constBegin(); it != context.constEnd(); ++it) {
        if (it.key().isEmpty() || it.key() == QStringLiteral("machine"))
            continue;
        const bool hadValue = global.hasProperty(it.key());
        const QJSValue previousValue = global.property(it.key());
        global.setProperty(it.key(), ensureEngine()->toScriptValue(it.value()));
        contextVars.append(it.key());
        if (hadValue)
            global.setProperty(QStringLiteral("__machinevision_previous_") + it.key(),
                               previousValue);
    }

    QJSValue result = ensureEngine()->evaluate(code);

    for (const QString &name : std::as_const(contextVars)) {
        const QString previousName = QStringLiteral("__machinevision_previous_") + name;
        if (global.hasProperty(previousName)) {
            global.setProperty(name, global.property(previousName));
            global.deleteProperty(previousName);
        } else {
            global.deleteProperty(name);
        }
    }
    if (hadMachine)
        global.setProperty(QStringLiteral("machine"), previousMachine);
    else
        global.deleteProperty(QStringLiteral("machine"));
    for (const QString &name : injectedVars)
        global.deleteProperty(name);
    m_injectedVarNames.clear();

    if (result.isError()) {
        const QString err = QStringLiteral("Line %1: %2")
                .arg(result.property(QStringLiteral("lineNumber")).toInt())
                .arg(result.toString());
        setLastError(err);
        emit scriptError(err);
        return QVariant();
    }
    return result.toVariant();
}

// 调用 JS 全局函数：按名称查找函数，传入参数列表并执行
QVariant AlgorithmScriptEngine::callFunction(const QString &funcName,
                                             const QVariantList &args)
{
    setLastError(QString());
    QJSValue func = ensureEngine()->globalObject().property(funcName);
    if (!func.isCallable()) {
        const QString error = QStringLiteral("Function '%1' not found").arg(funcName);
        setLastError(error);
        emit scriptError(error);
        return QVariant();
    }

    QJSValueList jsArgs;
    for (const QVariant &v : args)
        jsArgs.append(ensureEngine()->toScriptValue(v));

    QJSValue result = func.call(jsArgs);
    if (result.isError()) {
        setLastError(result.toString());
        emit scriptError(result.toString());
        return QVariant();
    }
    return result.toVariant();
}

QJSValue AlgorithmScriptEngine::newUint8Array(const QByteArray &bytes)
{
    QJSEngine *engine = ensureEngine();
    if (!m_uint8ArrayFactory.isCallable())
        m_uint8ArrayFactory = engine->evaluate(
            QStringLiteral("(function(buffer) { return new Uint8Array(buffer); })"));
    const QJSValue buffer = engine->toScriptValue(bytes);
    if (!m_uint8ArrayFactory.isCallable())
        return QJSValue();
    return m_uint8ArrayFactory.call(QJSValueList{buffer});
}

// 检查 JS 全局作用域中是否存在指定名称的可调用函数
bool AlgorithmScriptEngine::hasFunction(const QString &funcName)
{
    return ensureEngine()->globalObject().property(funcName).isCallable();
}

// 中断当前正在执行的脚本
void AlgorithmScriptEngine::stop()
{
    m_evaluationCancelled.store(true, std::memory_order_relaxed);
    if (m_engine)
        m_engine->setInterrupted(true);
}

void AlgorithmScriptEngine::setEvaluationCancelled(bool cancelled)
{
    m_evaluationCancelled.store(cancelled, std::memory_order_relaxed);
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, cancelled]() {
            if (m_engine)
                m_engine->setInterrupted(cancelled);
        }, Qt::QueuedConnection);
        return;
    }
    if (m_engine)
        m_engine->setInterrupted(cancelled);
}

bool AlgorithmScriptEngine::evaluationCancelled() const
{
    return m_evaluationCancelled.load(std::memory_order_relaxed);
}

// 获取结果图像路径
QString AlgorithmScriptEngine::resultImageUrl() const
{
    return m_resultImageUrl;
}

// 设置结果图像路径，若变化则触发 resultImageUrlChanged 信号
void AlgorithmScriptEngine::setResultImageUrl(const QString &url)
{
    if (m_resultImageUrl != url) {
        m_resultImageUrl = url;
        emit resultImageUrlChanged();
        emit resultChanged(m_resultImageUrl, m_verdict);
    }
}

// 获取判定结果（OK/NG）
QString AlgorithmScriptEngine::verdict() const
{
    return m_verdict;
}

// 设置判定结果，若变化则触发 verdictChanged 信号
void AlgorithmScriptEngine::setVerdict(const QString &v)
{
    if (m_verdict != v) {
        m_verdict = v;
        emit verdictChanged();
        emit resultChanged(m_resultImageUrl, m_verdict);
    }
}

QStringList AlgorithmScriptEngine::injectGlobalVariables()
{
    QJSValue global = ensureEngine()->globalObject();
    for (const QString &name : std::as_const(m_injectedVarNames))
        global.deleteProperty(name);
    m_injectedVarNames.clear();

    if (!m_globalVarMgr)
        return {};

    const QVariantMap vars = m_globalVarMgr->toScriptValues();
    for (auto it = vars.constBegin(); it != vars.constEnd(); ++it) {
        global.setProperty(it.key(), ensureEngine()->toScriptValue(it.value()));
        m_injectedVarNames.append(it.key());
    }
    return m_injectedVarNames;
}

void AlgorithmScriptEngine::setLastError(const QString &message)
{
    if (m_lastError == message)
        return;
    m_lastError = message;
    emit lastErrorChanged();
}
