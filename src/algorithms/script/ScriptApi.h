// ScriptApi.h
// 脚本 API 桥接类，为算法脚本引擎提供调用 C++ 功能的标准接口。
// 封装了算法调用、连接管理、结果存取、相机控制和工具方法等核心能力，
// 使得 JS/脚本层可以通过此类安全地访问 CPP 层的业务逻辑。

#ifndef SCRIPTAPI_H
#define SCRIPTAPI_H

#include <QObject>
#include <memory>
#include <QJSValue>
#include <QVariantList>
#include <QVariantMap>
#include "logging/Logger.h"

class AlgorithmScriptEngine;
class ExecutionController;
class MotionManager;

class TempImageCache;

class ScriptApi : public QObject
{
    Q_OBJECT

public:
    // 构造函数
    explicit ScriptApi(QObject *parent = nullptr);
    // 析构函数（定义在 cpp，保证 TempImageCache 是完整类型）
    ~ScriptApi() override;

    // 设置连接管理器，用于读写寄存器和查询连接状态
    void setConnectionMgr(QObject *mgr);
    // 设置相机管理器，用于创建、查询和采集相机
    void setCameraManager(QObject *mgr);
    // 设置算法管理器，用于调用已注册的算法处理函数
    void setAlgorithmManager(QObject *mgr);
    // 设置日志记录器，用于脚本中输出日志
    void setLogger(Logger *logger);
    // 设置日志前缀，用于区分不同脚本的输出
    void setLogPrefix(const QString &prefix);
    // 设置所属的算法脚本引擎，用于结果回调和状态同步
    void setEngine(AlgorithmScriptEngine *engine);
    // 设置全局执行控制器，所有硬件动作都通过它进行暂停门控
    void setExecutionController(ExecutionController *controller);
    // 设置 PostgreSQL 生产数据存储对象
    void setProductionStore(QObject *store);
    // 设置运动管理器，供状态机动作执行回零和点位运动
    void setMotionManager(MotionManager *manager);
    // 设置状态机运行器：脚本用 raiseEvent() 推进状态机迁移
    void setStateMachineRunner(QObject *runner);
    // 设置当前物料检测结果存储：脚本 addInspectionItem() 写入运行页表格
    void setInspectionResultStore(QObject *store);

public slots:
    // -- 核心算法调用 --
    // 调用指定名称的算法处理函数，传入 input 参数，返回处理结果
    QVariantMap callProcess(const QString &algoName, const QVariantMap &input);
    // 获取所有已注册算法的名称列表
    QStringList algorithmNames() const;
    // 获取所有已注册算法的类型列表
    QStringList algorithmTypes() const;

    // -- 连接查询 --
    // 从指定连接的从站读取连续多个寄存器的值
    QVariantList readRegs(const QString &connName, int addr, int count);
    // 向指定连接的从站写入单个寄存器的值
    void writeReg(const QString &connName, int addr, int value);
    // 向指定连接的从站批量写入多个寄存器的值
    void writeRegs(const QString &connName, int addr, const QVariantList &values);
    // 查询指定连接是否已建立连接
    bool isConnected(const QString &connName);
    // 获取指定连接的状态文本描述
    QString connStatus(const QString &connName);
    // 获取所有已注册的连接名称列表
    QStringList connectionNames() const;
    // 向状态机投递一个事件（脚本用于串联多状态流程）
    bool raiseEvent(const QString &event);
    // 通用连接文本发送：支持 TCP / UDP / WebSocket / 串口（自定义协议设备）
    bool sendText(const QString &connName, const QString &text);
    // 读取并清空通用连接的接收缓存（UTF-8）
    QString receiveText(const QString &connName);
    // OPC UA / EtherNet-IP / MQTT 脚本入口
    // 运行数据表格：追加检测项 / 清空当前物料结果
    void addInspectionItem(const QString &name, const QVariant &value,
                           const QString &unit, bool ok);
    void clearInspectionItems();
    QVariant readNode(const QString &connName, const QString &nodeId);
    bool writeNode(const QString &connName, const QString &nodeId, const QVariant &value);
    QVariant plcReadTag(const QString &connName, const QString &tagName,
                        const QString &dataType = QStringLiteral("auto"));
    bool plcWriteTag(const QString &connName, const QString &tagName,
                     const QVariant &value);
    bool mqttPublish(const QString &connName, const QString &topic,
                     const QString &payload);

    // -- 结果存取 --
    // 保存一个键值对结果，供脚本后续使用
    void setResult(const QString &key, const QVariant &value);
    // 根据键名获取之前保存的结果
    QVariant getResult(const QString &key) const;
    // 清除所有已保存的结果
    void clearResults();

    // -- 相机 / 图像 --
    // 触发指定相机拍照并返回图像数据
    QVariantMap capture(const QString &cameraName);
    // 将处理后的像素数据显示到界面
    void showResult(const QJSValue &pixelData);
    // 设置判定结果（如 OK/NG）
    void setVerdict(const QString &v);
    // 把一条状态消息显示到底部状态栏（脚本报告结果，如"灰度均值: 123.4"）
    Q_INVOKABLE void setStatus(const QString &message);
    // 写入一条生产检测记录到 PostgreSQL
    bool recordProduction(const QVariantMap &record);

    // -- 运动控制 --
    QVariantMap homeAll();
    QVariantMap homeAxis(const QString &axisId);
    QVariantMap moveToPoint(const QString &pointId);
    QVariantMap moveAxes(const QVariantMap &positions);
    QVariantMap stopMotion();
    QVariantMap motionPositions() const;

    // -- 工具 --
    // 在日志中输出一条消息
    void log(const QString &msg);
    // 获取当前时间戳（毫秒）
    qint64 now() const;
    // 阻塞延迟指定毫秒数
    void delay(int ms);

private:
    // 根据名称查找对应的连接对象
    QObject* findConnection(const QString &name) const;
    // 根据名称查找对应的相机对象
    QObject* findCamera(const QString &name) const;
    // 根据名称查找相机的后台 I/O 工作对象
    QObject* findCameraWorker(const QString &name) const;
    // 根据名称查找对应的算法对象
    QObject* findAlgorithm(const QString &name) const;
    // 在全局执行许可内声明一个可暂停动作
    bool beginControlledAction(const QString &actionName);
    // 结束当前可暂停动作；暂停请求会在该安全边界生效
    void completeControlledAction();
    // 工作线程轮询执行器，避免用阻塞调用占住 UI 线程
    bool waitForExecution();
    bool controllerCanExecute() const;
    int controllerMode() const;
    QString controllerCurrentAction() const;
    bool cancellationRequested() const;
    QVariantMap runMotionAction(const QString &action, const QVariant &target,
                                const QString &description);

    // 连接管理器指针
    QObject *m_connMgr{nullptr};
    // 相机管理器指针
    QObject *m_cameraMgr{nullptr};
    // 算法管理器指针
    QObject *m_algoMgr{nullptr};
    // 日志记录器指针
    Logger *m_logger{nullptr};
    // 所属的算法脚本引擎指针
    AlgorithmScriptEngine *m_engine{nullptr};
    // 全局执行控制器
    ExecutionController *m_executionController{nullptr};
    // PostgreSQL 生产数据存储对象
    QObject *m_productionStore{nullptr};
    // 运动管理器
    MotionManager *m_motionManager{nullptr};
    QObject *m_stateMachineRunner{nullptr};
    QObject *m_inspectionResultStore{nullptr};
    // 当前脚本动作声明的名称
    QString m_claimedAction;
    // 日志前缀字符串
    QString m_logPrefix;
    // 脚本内存储的键值对结果集
    QVariantMap m_results;
    // 结果图像缓存：只保留最近若干张临时图，避免长期运行塞满磁盘
    std::unique_ptr<TempImageCache> m_resultCache;
};

#endif // SCRIPTAPI_H
