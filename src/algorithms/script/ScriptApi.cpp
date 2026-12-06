// ScriptApi.cpp —— 脚本 API 实现层
// 为 Lua 脚本提供与系统交互的接口，包括算法调用、连接读写、相机采集、结果存取和日志记录等功能
#include "plugin_api/TempImageCache.h"
#include "ScriptApi.h"
#include "algorithms/script/AlgorithmScriptEngine.h"
#include "execution/ExecutionController.h"
#include "logging/Logger.h"
#include "motion/MotionManager.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QMetaObject>
#include <QDebug>
#include <QThread>
#include <QDateTime>
#include <QImage>
#include <QDir>
#include <QJSValue>

namespace {
template<typename ReturnArg, typename... Args>
bool invokeBlocking(QObject *object, const char *member,
                    ReturnArg result, Args... args)
{
    if (!object)
        return false;
    const Qt::ConnectionType connection =
        object->thread() == QThread::currentThread()
        ? Qt::DirectConnection : Qt::BlockingQueuedConnection;
    return QMetaObject::invokeMethod(object, member, connection, result, args...);
}

template<typename... Args>
bool invokeBlockingVoid(QObject *object, const char *member, Args... args)
{
    if (!object)
        return false;
    const Qt::ConnectionType connection =
        object->thread() == QThread::currentThread()
        ? Qt::DirectConnection : Qt::BlockingQueuedConnection;
    return QMetaObject::invokeMethod(object, member, connection, args...);
}

template<typename... Args>
bool invokeQueued(QObject *object, const char *member, Args... args)
{
    if (!object)
        return false;
    const Qt::ConnectionType connection =
        object->thread() == QThread::currentThread()
        ? Qt::DirectConnection : Qt::QueuedConnection;
    return QMetaObject::invokeMethod(object, member, connection, args...);
}

QVariant invokeProperty(QObject *object, const char *name)
{
    if (!object)
        return {};
    if (object->thread() == QThread::currentThread())
        return object->property(name);

    QVariant value;
    QMetaObject::invokeMethod(object, [object, name, &value]() {
        value = object->property(name);
    }, Qt::BlockingQueuedConnection);
    return value;
}
}

ScriptApi::ScriptApi(QObject *parent)
    : QObject(parent)
{
    // 构造函数：初始化 QObject 基类
}

ScriptApi::~ScriptApi() = default;

void ScriptApi::setConnectionMgr(QObject *mgr)
{
    // 设置连接管理器，用于后续查找和管理 Modbus、串口连接
    m_connMgr = mgr;
}

void ScriptApi::setCameraManager(QObject *mgr)
{
    m_cameraMgr = mgr;
}

void ScriptApi::setAlgorithmManager(QObject *mgr)
{
    // 设置算法管理器，用于后续查找和管理各种图像处理算法
    m_algoMgr = mgr;
}

void ScriptApi::setLogger(Logger *logger)
{
    // 设置日志记录器，用于将脚本日志输出到系统日志
    m_logger = logger;
}

void ScriptApi::setLogPrefix(const QString &prefix)
{
    // 设置日志前缀，用于区分不同脚本引擎的日志输出
    m_logPrefix = prefix;
}

void ScriptApi::setEngine(AlgorithmScriptEngine *engine)
{
    // 设置关联的脚本引擎，用于结果图像显示和判据设置
    m_engine = engine;
}

void ScriptApi::setExecutionController(ExecutionController *controller)
{
    m_executionController = controller;
}

void ScriptApi::setProductionStore(QObject *store)
{
    m_productionStore = store;
}

void ScriptApi::setInspectionResultStore(QObject *store)
{
    m_inspectionResultStore = store;
}

void ScriptApi::setStateMachineRunner(QObject *runner)
{
    m_stateMachineRunner = runner;
}

bool ScriptApi::sendText(const QString &connName, const QString &text)
{
    QObject *conn = findConnection(connName);
    if (!conn) {
        log(QStringLiteral("错误: 连接 '%1' 不存在").arg(connName));
        return false;
    }
    bool accepted = false;
    if (conn->metaObject()->indexOfMethod("sendText(QString)") >= 0) {
        invokeBlocking(conn, "sendText", Q_RETURN_ARG(bool, accepted),
                       Q_ARG(QString, text));
    } else if (conn->metaObject()->indexOfMethod("write(QString)") >= 0) {
        int written = -1;
        invokeBlocking(conn, "write", Q_RETURN_ARG(int, written),
                       Q_ARG(QString, text));
        accepted = written >= 0;
    } else {
        log(QStringLiteral("错误: 连接 '%1' 不支持文本发送").arg(connName));
        return false;
    }
    return accepted;
}

QString ScriptApi::receiveText(const QString &connName)
{
    QObject *conn = findConnection(connName);
    if (!conn) {
        log(QStringLiteral("错误: 连接 '%1' 不存在").arg(connName));
        return {};
    }
    if (conn->metaObject()->indexOfMethod("readBuffer()") >= 0) {
        QString text;
        invokeBlocking(conn, "readBuffer", Q_RETURN_ARG(QString, text));
        return text;
    }
    const QVariant buffer = invokeProperty(conn, "receiveBuffer");
    if (buffer.isValid()) {
        const QString text = buffer.toString();
        invokeBlockingVoid(conn, "clearBuffer");
        return text;
    }
    return {};
}

void ScriptApi::addInspectionItem(const QString &name, const QVariant &value,
                                  const QString &unit, bool ok)
{
    if (!m_inspectionResultStore) {
        log(QStringLiteral("错误: 检测结果存储未连接，addInspectionItem 被忽略"));
        return;
    }
    invokeQueued(m_inspectionResultStore, "addItem", Q_ARG(QString, name),
                 Q_ARG(QVariant, value), Q_ARG(QString, unit), Q_ARG(bool, ok));
}

void ScriptApi::clearInspectionItems()
{
    if (!m_inspectionResultStore)
        return;
    invokeQueued(m_inspectionResultStore, "clear");
}

QVariant ScriptApi::readNode(const QString &connName, const QString &nodeId)
{
    QObject *conn = findConnection(connName);
    if (!conn || conn->metaObject()->indexOfMethod("readNodeSync(QString,int)") < 0) {
        log(QStringLiteral("错误: 连接 '%1' 不是 OPC UA 连接").arg(connName));
        return {};
    }
    QVariant result;
    invokeBlocking(conn, "readNodeSync", Q_RETURN_ARG(QVariant, result),
                   Q_ARG(QString, nodeId), Q_ARG(int, 5000));
    return result;
}

bool ScriptApi::writeNode(const QString &connName, const QString &nodeId,
                          const QVariant &value)
{
    QObject *conn = findConnection(connName);
    if (!conn || conn->metaObject()->indexOfMethod("writeNodeSync(QString,QVariant,int)") < 0) {
        log(QStringLiteral("错误: 连接 '%1' 不是 OPC UA 连接").arg(connName));
        return false;
    }
    bool ok = false;
    invokeBlocking(conn, "writeNodeSync", Q_RETURN_ARG(bool, ok),
                   Q_ARG(QString, nodeId), Q_ARG(QVariant, value), Q_ARG(int, 5000));
    return ok;
}

QVariant ScriptApi::plcReadTag(const QString &connName, const QString &tagName,
                               const QString &dataType)
{
    QObject *conn = findConnection(connName);
    if (!conn || conn->metaObject()->indexOfMethod("readTagSync(QString,QString,int)") < 0) {
        log(QStringLiteral("错误: 连接 '%1' 不是 EtherNet/IP 连接").arg(connName));
        return {};
    }
    QVariant result;
    invokeBlocking(conn, "readTagSync", Q_RETURN_ARG(QVariant, result),
                   Q_ARG(QString, tagName), Q_ARG(QString, dataType), Q_ARG(int, 5000));
    return result;
}

bool ScriptApi::plcWriteTag(const QString &connName, const QString &tagName,
                            const QVariant &value)
{
    QObject *conn = findConnection(connName);
    if (!conn || conn->metaObject()->indexOfMethod("writeTagSync(QString,QVariant,int)") < 0) {
        log(QStringLiteral("错误: 连接 '%1' 不是 EtherNet/IP 连接").arg(connName));
        return false;
    }
    bool ok = false;
    invokeBlocking(conn, "writeTagSync", Q_RETURN_ARG(bool, ok),
                   Q_ARG(QString, tagName), Q_ARG(QVariant, value), Q_ARG(int, 5000));
    return ok;
}

bool ScriptApi::mqttPublish(const QString &connName, const QString &topic,
                            const QString &payload)
{
    QObject *conn = findConnection(connName);
    if (!conn || conn->metaObject()->indexOfMethod("publish(QString,QString)") < 0) {
        log(QStringLiteral("错误: 连接 '%1' 不是 MQTT 连接").arg(connName));
        return false;
    }
    bool ok = false;
    invokeBlocking(conn, "publish", Q_RETURN_ARG(bool, ok),
                   Q_ARG(QString, topic), Q_ARG(QString, payload));
    return ok;
}

bool ScriptApi::raiseEvent(const QString &event)
{
    if (!m_stateMachineRunner) {
        log(QStringLiteral("错误: 状态机未连接，事件被忽略：") + event);
        return false;
    }
    bool accepted = false;
    invokeBlocking(m_stateMachineRunner, "postEvent", Q_RETURN_ARG(bool, accepted),
                   Q_ARG(QString, event), Q_ARG(QVariantMap, QVariantMap{}));
    return accepted;
}

void ScriptApi::setMotionManager(MotionManager *manager)
{
    m_motionManager = manager;
}

// ========== 内部辅助 ==========

QObject* ScriptApi::findConnection(const QString &name) const
{
    // 根据名称通过连接管理器查找对应的连接对象
    // 使用 QMetaObject::invokeMethod 跨线程调用 connection() 方法
    if (!m_connMgr) return nullptr;

    QObject *conn = nullptr;
    invokeBlocking(m_connMgr, "connection", Q_RETURN_ARG(QObject*, conn),
                   Q_ARG(QString, name));
    return conn;
}

QObject* ScriptApi::findCamera(const QString &name) const
{
    if (!m_cameraMgr) return nullptr;

    QObject *camera = nullptr;
    invokeBlocking(m_cameraMgr, "camera", Q_RETURN_ARG(QObject*, camera),
                   Q_ARG(QString, name));
    return camera;
}

QObject* ScriptApi::findCameraWorker(const QString &name) const
{
    if (!m_cameraMgr)
        return nullptr;

    QObject *worker = nullptr;
    invokeBlocking(m_cameraMgr, "cameraWorker", Q_RETURN_ARG(QObject*, worker),
                   Q_ARG(QString, name));
    return worker;
}

QObject* ScriptApi::findAlgorithm(const QString &name) const
{
    // 根据名称通过算法管理器查找对应的算法对象
    // 使用 QMetaObject::invokeMethod 跨线程调用 algorithm() 方法
    if (!m_algoMgr) return nullptr;

    QObject *algo = nullptr;
    invokeBlocking(m_algoMgr, "algorithm", Q_RETURN_ARG(QObject*, algo),
                   Q_ARG(QString, name));
    return algo;
}

bool ScriptApi::beginControlledAction(const QString &actionName)
{
    m_claimedAction.clear();
    if (cancellationRequested())
        return false;
    if (!m_executionController) {
        m_claimedAction = actionName;
        return true;
    }

    if (!waitForExecution()) {
        log(QStringLiteral("执行已停止，动作未执行: ") + actionName);
        return false;
    }
    bool accepted = false;
    invokeBlocking(m_executionController, "beginAction", Q_RETURN_ARG(bool, accepted),
                   Q_ARG(QString, actionName));
    if (!accepted) {
        log(QStringLiteral("执行器拒绝动作: ") + actionName);
        return false;
    }

    m_claimedAction = actionName;
    return true;
}

void ScriptApi::completeControlledAction()
{
    if (m_claimedAction.isEmpty())
        return;
    if (m_executionController && controllerCurrentAction() == m_claimedAction) {
        invokeBlockingVoid(m_executionController, "completeAction");
    }
    m_claimedAction.clear();
}

bool ScriptApi::waitForExecution()
{
    if (m_executionController
            && m_executionController->thread() == QThread::currentThread()) {
        return m_executionController->waitForExecute(-1);
    }
    while (!cancellationRequested()) {
        if (!m_executionController || controllerCanExecute())
            return true;
        if (controllerMode() == ExecutionController::Stopped)
            return false;
        QThread::msleep(5);
    }
    return false;
}

bool ScriptApi::controllerCanExecute() const
{
    bool canExecute = false;
    invokeBlocking(m_executionController, "canExecute",
                   Q_RETURN_ARG(bool, canExecute));
    return canExecute;
}

int ScriptApi::controllerMode() const
{
    int mode = ExecutionController::Stopped;
    invokeBlocking(m_executionController, "modeValue", Q_RETURN_ARG(int, mode));
    return mode;
}

QString ScriptApi::controllerCurrentAction() const
{
    QString action;
    invokeBlocking(m_executionController, "currentAction",
                   Q_RETURN_ARG(QString, action));
    return action;
}

bool ScriptApi::cancellationRequested() const
{
    return m_engine && m_engine->evaluationCancelled();
}

// ========== 核心算法调用 ==========

QVariantMap ScriptApi::callProcess(const QString &algoName,
                                    const QVariantMap &input)
{
    // 调用指定算法的 process 方法，传入输入参数并返回处理结果
    // 如果算法不存在或调用失败，返回包含错误信息的 QVariantMap
    auto *algo = findAlgorithm(algoName);
    if (!algo) {
        log("错误: 算法 '" + algoName + "' 不存在");
        return {{"ok", false}, {"error", "算法不存在: " + algoName}};
    }

    if (!beginControlledAction(QStringLiteral("algorithm:") + algoName))
        return {{"ok", false}, {"error", "执行已暂停或停止"}};

    QVariant ret;
    const bool ok = invokeBlocking(algo, "process", Q_RETURN_ARG(QVariant, ret),
                                   Q_ARG(QVariantMap, input));
    completeControlledAction();

    if (!ok) {
        log("错误: 调用 '" + algoName + ".process' 失败");
        return {{"ok", false}, {"error", "process 调用失败"}};
    }

    return ret.toMap();
}

QStringList ScriptApi::algorithmNames() const
{
    // 获取所有已注册算法的名称列表
    // 通过算法管理器获取所有算法对象，然后逐一查询其名称
    if (!m_algoMgr) return {};

    QVariant ret;
    invokeBlocking(m_algoMgr, "algorithms", Q_RETURN_ARG(QVariant, ret));

    QStringList names;
    for (const auto &v : ret.toList()) {
        QObject *algo = v.value<QObject *>();
        if (algo) {
            QVariant n;
            invokeBlocking(algo, "name", Q_RETURN_ARG(QVariant, n));
            names.append(n.toString());
        }
    }
    return names;
}

QStringList ScriptApi::algorithmTypes() const
{
    // 获取所有已注册算法的类型列表
    if (!m_algoMgr) return {};

    QVariant ret;
    invokeBlocking(m_algoMgr, "algorithmTypes", Q_RETURN_ARG(QVariant, ret));
    return ret.toStringList();
}

// ========== 连接查询 ==========

QVariantList ScriptApi::readRegs(const QString &connName, int addr, int count)
{
    // 从指定连接的起始地址 addr 处读取 count 个寄存器的值
    // 返回寄存器值列表，连接不存在时返回空列表
    auto *conn = findConnection(connName);
    if (!conn) {
        log("错误: 连接 '" + connName + "' 不存在");
        return {};
    }

    if (!beginControlledAction(QStringLiteral("readRegs:") + connName))
        return {};

    QVariant ret;
    invokeBlocking(conn, "readRegisters", Q_RETURN_ARG(QVariant, ret),
                   Q_ARG(int, addr), Q_ARG(int, count));
    completeControlledAction();
    return ret.toList();
}

void ScriptApi::writeReg(const QString &connName, int addr, int value)
{
    // 向指定连接的单个寄存器写入值，内部调用 writeRegs 实现
    writeRegs(connName, addr, {value});
}

void ScriptApi::writeRegs(const QString &connName, int addr,
                           const QVariantList &values)
{
    // 从指定连接的起始地址 addr 处批量写入多个寄存器的值
    auto *conn = findConnection(connName);
    if (!conn) {
        log("错误: 连接 '" + connName + "' 不存在");
        return;
    }

    if (!beginControlledAction(QStringLiteral("writeRegs:") + connName))
        return;

    invokeBlockingVoid(conn, "writeRegisters", Q_ARG(int, addr),
                       Q_ARG(QVariantList, values));
    completeControlledAction();
}

bool ScriptApi::isConnected(const QString &connName)
{
    // 检查指定连接是否处于已连接状态
    auto *conn = findConnection(connName);
    if (!conn)
        conn = findCamera(connName);
    if (!conn) return false;

    QVariant ret;
    invokeBlocking(conn, "connected", Q_RETURN_ARG(QVariant, ret));
    return ret.toBool();
}

QString ScriptApi::connStatus(const QString &connName)
{
    // 获取指定连接的状态文本描述
    auto *conn = findConnection(connName);
    if (!conn)
        conn = findCamera(connName);
    if (!conn) return "不存在";

    QVariant ret;
    invokeBlocking(conn, "statusText", Q_RETURN_ARG(QVariant, ret));
    return ret.toString();
}

QStringList ScriptApi::connectionNames() const
{
    // 获取所有连接和相机的名称列表
    QStringList names;

    auto appendNames = [&names](const QVariant &value) {
        for (const auto &item : value.toList()) {
            QObject *object = item.value<QObject *>();
            if (!object)
                continue;
            QVariant name;
            invokeBlocking(object, "name", Q_RETURN_ARG(QVariant, name));
            const QString text = name.toString();
            if (!text.isEmpty() && !names.contains(text))
                names.append(text);
        }
    };

    if (m_connMgr) {
        QVariant connections;
        invokeBlocking(m_connMgr, "connections", Q_RETURN_ARG(QVariant, connections));
        appendNames(connections);
    }
    if (m_cameraMgr) {
        QVariant cameras;
        invokeBlocking(m_cameraMgr, "cameras", Q_RETURN_ARG(QVariant, cameras));
        appendNames(cameras);
    }
    return names;
}

// ========== 结果存取 ==========

void ScriptApi::setResult(const QString &key, const QVariant &value)
{
    // 以键值对的形式存储脚本执行结果，供后续脚本步骤使用
    m_results[key] = value;
}

QVariant ScriptApi::getResult(const QString &key) const
{
    // 根据键名获取之前存储的脚本执行结果
    return m_results.value(key);
}

void ScriptApi::clearResults()
{
    // 清空所有已存储的结果数据
    m_results.clear();
}

// ========== 相机 / 图像 ==========

QVariantMap ScriptApi::capture(const QString &cameraName)
{
    // 从指定相机采集图像，返回包含宽度、高度和像素数据的 QVariantMap
    // 图像格式转换为 RGBA8888，像素数据以 QVariantList 形式返回
    QObject *cameraWorker = findCameraWorker(cameraName);
    QObject *camera = findCamera(cameraName);
    if (!cameraWorker && !camera) {
        log("错误: 相机 '" + cameraName + "' 不存在");
        return {};
    }

    const QString connectionType = camera
        ? invokeProperty(camera, "connectionType").toString()
        : QStringLiteral("camera");
    if (connectionType != QStringLiteral("camera")) {
        log("错误: '" + cameraName + "' 不是相机连接");
        return {};
    }

    if (!beginControlledAction(QStringLiteral("capture:") + cameraName))
        return {};

    QVariant imgVar;
    QString imagePath;
    if (cameraWorker) {
        QVariantMap result;
        invokeBlocking(cameraWorker, "captureBlocking", Q_RETURN_ARG(QVariantMap, result));
        imgVar = result.value(QStringLiteral("image"));
        imagePath = result.value(QStringLiteral("imagePath")).toString();
        const QString error = result.value(QStringLiteral("error")).toString();
        if (!error.isEmpty())
            log(QStringLiteral("相机采集失败: ") + error);
    } else if (camera) {
        invokeBlocking(camera, "capture", Q_RETURN_ARG(QVariant, imgVar));
        imagePath = invokeProperty(camera, "imagePath").toString();
    } else {
        completeControlledAction();
        return {};
    }
    completeControlledAction();
    QImage img = imgVar.value<QImage>();
    if (img.isNull()) {
        log("错误: 从 '" + cameraName + "' 采集图像失败");
        return {};
    }

    img = img.convertToFormat(QImage::Format_RGBA8888);
    int w = img.width();
    int h = img.height();
    const uchar *bits = img.constBits();
    const int byteCount = w * h * 4;

    // 像素数据用 ArrayBuffer 支持的 Uint8Array 返回：避免为每个字节创建
    // QVariant（640×480 一次采集要构造 120 万个 QVariant），脚本仍可 data[i]
    // / data.length 访问，但内存和 CPU 都降一个数量级。
    const QByteArray pixelBytes(reinterpret_cast<const char *>(bits), byteCount);
    QJSValue typedData = m_engine ? m_engine->newUint8Array(pixelBytes) : QJSValue();

    QVariantMap result;
    result["width"] = w;
    result["height"] = h;
    result["data"] = QVariant::fromValue(typedData);
    result["imagePath"] = imagePath;

    if (m_engine)
        m_engine->setResultImageUrl(imagePath);

    return result;
}

void ScriptApi::showResult(const QJSValue &pixelData)
{
    // 将像素数据渲染为 PNG 图像并显示在结果视图中
    // pixelData 应包含 width、height 和 data（RGBA8888 像素数组）
    if (!m_engine) {
        log("错误: ScriptApi 未绑定引擎");
        return;
    }

    if (!pixelData.isObject()) {
        log("错误: showResult 参数不是图像对象");
        return;
    }

    const int w = pixelData.property("width").toInt();
    const int h = pixelData.property("height").toInt();
    const QJSValue data = pixelData.property("data");
    // 上限避免超大尺寸导致乘法溢出或分配失败：4K RGBA 约 33MB，留足余量
    constexpr qint64 kMaxPixels = 64LL * 1024 * 1024;
    const qint64 pixelCount = qint64(w) * qint64(h);
    if (w <= 0 || h <= 0 || pixelCount > kMaxPixels) {
        log("错误: showResult 图像尺寸无效或过大");
        return;
    }
    const qint64 byteCount = pixelCount * 4;

    QImage img(w, h, QImage::Format_RGBA8888);
    if (img.isNull() || img.bits() == nullptr) {
        log("错误: showResult 图像分配失败");
        return;
    }
    uchar *bits = img.bits();

    // capture() 返回的是 Uint8Array：优先走 buffer 一次性拷贝，避免逐字节
    // 的 JS 属性访问（120 万次 property() 调用）；仅旧式数组走回退循环。
    const QJSValue bufferValue = data.property(QStringLiteral("buffer"));
    const QByteArray rawBytes = bufferValue.isObject()
            ? bufferValue.toVariant().toByteArray() : QByteArray();
    if (rawBytes.size() == byteCount) {
        std::memcpy(bits, rawBytes.constData(), size_t(byteCount));
    } else {
        if (qint64(data.property(QStringLiteral("length")).toInt()) != byteCount) {
            log("错误: showResult 像素数据尺寸不匹配");
            return;
        }
        for (qint64 i = 0; i < byteCount; ++i)
            bits[i] = static_cast<uchar>(data.property(static_cast<quint32>(i)).toInt());
    }

    // 结果图每帧落盘供界面显示；缓存只保留最近 200 张，避免长期运行塞满磁盘
    if (!m_resultCache)
        m_resultCache.reset(new TempImageCache(QStringLiteral("result"), 200,
                                               QStringLiteral("jpg")));
    // 结果图只用于界面展示：超过 1600px 的图先缩放再编码，避免对 4K 原图
    // 做全尺寸 PNG 压缩和 QML 解码（显示窗口通常只有几百像素）
    QImage display = img;
    constexpr int kMaxDisplayDimension = 1600;
    if (display.width() > kMaxDisplayDimension
            || display.height() > kMaxDisplayDimension) {
        display = display.scaled(kMaxDisplayDimension, kMaxDisplayDimension,
                                 Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    const QString path = m_resultCache->save(display, nullptr);
    if (path.isEmpty()) {
        log("错误: 结果图像保存失败");
        return;
    }

    m_engine->setResultImageUrl(path);
}

void ScriptApi::setStatus(const QString &message)
{
    if (m_logger)
        invokeQueued(m_logger, "setStatus", Q_ARG(QString, message));
}

void ScriptApi::setVerdict(const QString &v)
{
    // 设置当前脚本执行的判据结果（如 OK / NG）
    if (!m_engine) {
        log("错误: ScriptApi 未绑定引擎");
        return;
    }
    m_engine->setVerdict(v);
}

bool ScriptApi::recordProduction(const QVariantMap &record)
{
    if (!m_productionStore) {
        log(QStringLiteral("错误: PostgreSQL 生产数据存储未配置"));
        return false;
    }

    bool accepted = false;
    const bool invoked = invokeBlocking(
        m_productionStore, "recordInspection", Q_RETURN_ARG(bool, accepted),
        Q_ARG(QVariantMap, record));
    if (!invoked || !accepted) {
        log(QStringLiteral("警告: 生产数据未写入，PostgreSQL 未启用或当前不可用"));
        return false;
    }
    return true;
}

QVariantMap ScriptApi::homeAll()
{
    return runMotionAction(QStringLiteral("homeAll"), QVariant(), QStringLiteral("全部轴回零"));
}

QVariantMap ScriptApi::homeAxis(const QString &axisId)
{
    return runMotionAction(QStringLiteral("homeAxis"), axisId,
                           QStringLiteral("%1 轴回零").arg(axisId));
}

QVariantMap ScriptApi::moveToPoint(const QString &pointId)
{
    return runMotionAction(QStringLiteral("movePoint"), pointId,
                           QStringLiteral("移动到点位 %1").arg(pointId));
}

QVariantMap ScriptApi::moveAxes(const QVariantMap &positions)
{
    return runMotionAction(QStringLiteral("moveAxes"), positions,
                           QStringLiteral("多轴定位"));
}

QVariantMap ScriptApi::stopMotion()
{
    if (!m_motionManager)
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("运动管理器未配置")}};
    m_motionManager->requestStopFromAnyThread();
    log(QStringLiteral("已请求停止全部运动轴"));
    return {{QStringLiteral("ok"), true},
            {QStringLiteral("message"), QStringLiteral("已请求停止全部运动轴")}};
}

QVariantMap ScriptApi::motionPositions() const
{
    if (!m_motionManager)
        return {};
    return invokeProperty(m_motionManager, "currentPositions").toMap();
}

QVariantMap ScriptApi::runMotionAction(const QString &action, const QVariant &target,
                                       const QString &description)
{
    if (!m_motionManager) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("运动管理器未配置")}};
    }
    if (!beginControlledAction(QStringLiteral("motion:") + description)) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("执行已暂停或停止")}};
    }

    QVariantMap result = m_motionManager->executeSynchronously(action, target);
    completeControlledAction();

    const bool ok = result.value(QStringLiteral("ok")).toBool();
    const QString message = result.value(QStringLiteral("message")).toString();
    if (!ok) {
        if (!result.contains(QStringLiteral("error")))
            result.insert(QStringLiteral("error"), message);
        log(QStringLiteral("错误: ") + description + QStringLiteral("失败：") + message);
    }
    return result;
}

// ========== 工具 ==========

void ScriptApi::log(const QString &msg)
{
    // 输出日志消息到控制台和系统日志
    // 如果有日志前缀，会自动添加到消息前面
    qDebug().noquote() << "[Script]" << msg;
    if (m_logger) {
        QString line = m_logPrefix.isEmpty() ? msg : (m_logPrefix + ": " + msg);
        if (msg.startsWith(QStringLiteral("错误:"))
                || msg.startsWith(QStringLiteral("错误："))) {
            invokeQueued(m_logger, "logError", Q_ARG(QString, line));
        } else if (msg.startsWith(QStringLiteral("警告:"))
                   || msg.startsWith(QStringLiteral("警告："))) {
            invokeQueued(m_logger, "logWarning", Q_ARG(QString, line));
        } else {
            invokeQueued(m_logger, "append", Q_ARG(QString, line));
        }
    }
}

qint64 ScriptApi::now() const
{
    // 获取当前时间的毫秒级时间戳
    return QDateTime::currentMSecsSinceEpoch();
}

void ScriptApi::delay(int ms)
{
    // 延时按小片段执行，并在每个片段后响应全局暂停或停止。
    if (ms <= 0) return;
    if (ms > 5000) {
        log("警告: delay 超过 5 秒被限制为 5 秒");
        ms = 5000;
    }
    int remaining = ms;
    while (remaining > 0) {
        if (!beginControlledAction(QStringLiteral("delay")))
            return;

        const int slice = qMin(remaining, 20);
        QThread::msleep(slice);
        remaining -= slice;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        const int mode = controllerMode();
        const bool pauseRequested = m_executionController
                && (mode == ExecutionController::Pausing
                    || mode == ExecutionController::Paused);
        completeControlledAction();

        if (pauseRequested && !waitForExecution())
            return;
    }
}
