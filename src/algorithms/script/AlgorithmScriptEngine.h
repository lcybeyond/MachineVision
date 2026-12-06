#ifndef ALGORITHMSCRIPTENGINE_H
#define ALGORITHMSCRIPTENGINE_H

#include <QObject>
#include <QVariant>
#include <QJSEngine>
#include "algorithms/script/ScriptApi.h"

#include <atomic>

class QThread;
class GlobalVariableManager;
class ExecutionController;
class MotionManager;

// 算法脚本引擎，封装 QJSEngine 提供 JavaScript 执行环境。
// 用于运行算法脚本，支持与算法管理器、连接管理器、相机管理器和全局变量管理器交互。
class AlgorithmScriptEngine : public QObject
{
    Q_OBJECT
    // 结果图像的 URL，用于展示检测结果图片
    Q_PROPERTY(QString resultImageUrl READ resultImageUrl NOTIFY resultImageUrlChanged)
    // 检测判定结果文本，例如 "OK" 或 "NG"
    Q_PROPERTY(QString verdict READ verdict NOTIFY verdictChanged)
    // 最近一次脚本执行错误，供状态机运行时和界面读取
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    // 构造函数
    // @param parent 父对象指针
    explicit AlgorithmScriptEngine(QObject *parent = nullptr);
    // 析构函数，释放 JS 引擎和相关资源
    ~AlgorithmScriptEngine() override;

    // 设置连接管理器，使脚本可以访问设备连接
    void setConnectionMgr(QObject *mgr);
    // 设置相机管理器，使脚本可以访问相机实例
    void setCameraManager(QObject *mgr);
    // 设置算法管理器，使脚本可以访问其他算法
    void setAlgorithmManager(QObject *mgr);
    // 设置全局变量管理器，使脚本可以读写全局变量
    void setGlobalVariableManager(GlobalVariableManager *mgr);
    // 设置日志记录器，用于脚本的日志输出
    void setLogger(QObject *logger);
    // 设置全局执行控制器，供脚本硬件动作检查暂停状态
    void setExecutionController(ExecutionController *controller);
    // 设置 PostgreSQL 生产数据存储对象
    void setProductionStore(QObject *store);
    // 设置运动管理器
    void setMotionManager(MotionManager *manager);
    // 设置状态机运行器（脚本 raiseEvent 使用）
    void setStateMachineRunner(QObject *runner);
    // 设置当前物料检测结果存储
    void setInspectionResultStore(QObject *store);

    // 设置日志输出前缀（可在 QML 中调用）
    Q_INVOKABLE void setLogPrefix(const QString &prefix);

    // 执行 JavaScript 代码并返回结果（可在 QML 中调用）
    // @param code 要执行的 JavaScript 代码
    // @return 执行结果
    Q_INVOKABLE QVariant evaluate(const QString &code);
    // 在临时上下文中执行代码；上下文会作为 machine 对象以及同名全局变量注入
    Q_INVOKABLE QVariant evaluateWithContext(const QString &code,
                                              const QVariantMap &context);
    // 调用脚本中已定义的函数（可在 QML 中调用）
    // @param funcName 函数名称
    // @param args 函数参数列表
    // @return 函数返回值
    Q_INVOKABLE QVariant callFunction(const QString &funcName,
                                      const QVariantList &args);
    // 检查脚本中是否存在指定函数（可在 QML 中调用）
    // @param funcName 函数名称
    // @return 存在返回 true，否则返回 false
    Q_INVOKABLE bool hasFunction(const QString &funcName);
    // 停止当前正在执行的脚本（可在 QML 中调用）
    Q_INVOKABLE void stop();
    // 供状态机后台执行器安全取消旧动作
    Q_INVOKABLE void setEvaluationCancelled(bool cancelled);
    Q_INVOKABLE bool evaluationCancelled() const;

    // 获取结果图像 URL
    QString resultImageUrl() const;
    // 设置结果图像 URL（可在 QML 中调用）
    Q_INVOKABLE void setResultImageUrl(const QString &url);
    // 获取检测判定结果
    QString verdict() const;
    // 设置检测判定结果（可在 QML 中调用）
    Q_INVOKABLE void setVerdict(const QString &v);
    // 获取最近一次脚本错误
    QString lastError() const { return m_lastError; }
    // 把字节数组包装成 JS Uint8Array（capture 像素数据零拷贝桥使用）
    QJSValue newUint8Array(const QByteArray &bytes);
    // 迁移到脚本工作线程（仅当 JS 引擎尚未创建时允许，避免跨线程 QJSEngine）
    bool prepareForWorkerThread(QThread *thread);
    // 把引擎及其内部 QJSEngine/ScriptApi 一起迁移到指定线程（供状态机 worker 使用）
    Q_INVOKABLE void moveToScriptThread(QObject *threadObject);

signals:
    // 当脚本执行出错时发射，携带错误信息
    void scriptError(const QString &message);
    // 当脚本产生输出时发射，携带输出内容
    void scriptOutput(const QString &message);
    // 当结果图像 URL 变更时发射
    void resultImageUrlChanged();
    // 当检测判定结果变更时发射
    void verdictChanged();
    // 结果图/判定一起变化：供跨线程镜像，参数化避免接收端读引擎属性
    void resultChanged(const QString &imageUrl, const QString &verdict);
    // 当脚本错误状态变更时发射
    void lastErrorChanged();

private:
    // 懒加载 JS 引擎：只有真正执行/调用脚本时才创建 QJSEngine
    QJSEngine *ensureEngine();
    // 初始化 JS 引擎，注册 ScriptApi 和全局变量
    void setupEngine();
    // 注入全局变量，返回本次注入的变量名称
    QStringList injectGlobalVariables();
    // 设置最近一次脚本错误
    void setLastError(const QString &message);
    // JavaScript 引擎实例（懒创建）
    QJSEngine *m_engine{nullptr};
    // Uint8Array 构造函数缓存（每引擎一个）
    QJSValue m_uint8ArrayFactory;
    // 脚本 API 对象，暴露给 JS 的 C++ 接口
    ScriptApi *m_api{nullptr};
    // 全局变量管理器
    GlobalVariableManager *m_globalVarMgr{nullptr};
    // 已注入到 JS 环境中的全局变量名称列表
    QStringList m_injectedVarNames;
    // 结果图像 URL
    QString m_resultImageUrl;
    // 检测判定结果
    QString m_verdict;
    // 最近一次脚本错误
    QString m_lastError;
    // 状态机动作取消标记，可从其他线程写入
    std::atomic_bool m_evaluationCancelled{false};
};

#endif // ALGORITHMSCRIPTENGINE_H
