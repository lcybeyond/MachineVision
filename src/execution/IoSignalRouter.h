#ifndef IOSIGNALROUTER_H
#define IOSIGNALROUTER_H

#include <QHash>
#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class ExecutionController;
class QTimer;

class IoSignalRouter : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QObject* executionController READ executionController
               WRITE setExecutionController NOTIFY executionControllerChanged)
    Q_PROPERTY(QVariantList bindings READ bindings NOTIFY bindingsChanged)
    // 连接管理器：轮询映射寄存器时从这里按名称取连接对象
    Q_PROPERTY(QObject* connectionManager READ connectionManager
               WRITE setConnectionManager NOTIFY connectionManagerChanged)
    // 是否按 pollIntervalMs 周期读取映射寄存器并推送给绑定
    Q_PROPERTY(bool polling READ isPolling WRITE setPolling NOTIFY pollingChanged)
    Q_PROPERTY(int pollIntervalMs READ pollIntervalMs WRITE setPollIntervalMs
               NOTIFY pollIntervalMsChanged)
    // 最近一次轮询失败原因；成功后清空。供界面提示"IO 映射已失效"
    Q_PROPERTY(QString lastPollError READ lastPollError NOTIFY lastPollErrorChanged)
    // 每个绑定最新的有效电平（bindingId -> bool），供运行页展示 IO 实时状态
    Q_PROPERTY(QVariantMap inputStates READ inputStates NOTIFY inputStatesChanged)

public:
    explicit IoSignalRouter(QObject *parent = nullptr);

    QObject *executionController() const;
    void setExecutionController(QObject *controller);
    QVariantList bindings() const { return m_bindingData; }

    Q_INVOKABLE void setBindings(const QVariantList &bindings);
    // 立即执行一次轮询（开启轮询时会自动先跑一次）
    Q_INVOKABLE void pollNow();
    // 定时轮询入口：长时间无输入变化时退避到较低频率，变化后立即恢复
    void pollTimerTick();
    Q_INVOKABLE void clearInputHistory();
    Q_INVOKABLE void applyDigitalInput(const QString &bindingId, bool active);
    Q_INVOKABLE void applyRegisterInput(const QString &connection,
                                        int address, int value);
    // 按数据表区域投递输入值（holding/input 用 bit 选位，coil/discrete 直接用地址）
    void applyRegionInput(const QString &connection, const QString &region,
                          int address, int value);

    QObject *connectionManager() const { return m_connectionManager; }
    void setConnectionManager(QObject *manager);
    bool isPolling() const { return m_polling; }
    void setPolling(bool polling);
    int pollIntervalMs() const { return m_pollIntervalMs; }
    void setPollIntervalMs(int intervalMs);
    QString lastPollError() const { return m_lastPollError; }
    QVariantMap inputStates() const { return m_inputStates; }
    // 已建立信号订阅的连接数量（诊断与测试用）
    int watchedConnectionCount() const { return int(m_watchedConnections.size()); }

signals:
    void executionControllerChanged();
    void connectionManagerChanged();
    void pollingChanged();
    void pollIntervalMsChanged();
    void lastPollErrorChanged();
    void inputStatesChanged();
    // 某个连接的寄存器读取失败（掉线、超时、协议错误）
    void pollFailed(const QString &connection, const QString &error);
    void bindingsChanged();
    void inputChanged(const QString &bindingId, bool active);
    void semanticTriggered(const QString &bindingId, const QString &semantic,
                           bool active);
    // 绑定配置了状态机事件时，在输入电平变化时发出（由 QML 侧投递给状态机）
    void stateEventTriggered(const QString &bindingId, const QString &eventName,
                             bool active);

private:
    struct Binding {
        QString id;
        QString name;
        QString connection;
        QString semantic;
        QString eventName;
        // Modbus 数据表：holding（默认）/ input / coil / discrete
        QString region{QStringLiteral("holding")};
        int address{0};
        int bit{0};
        bool activeHigh{true};
        bool enabled{true};
        bool autoResume{true};
        // 触发后自动把输入位写回“无效电平”，用于自复位启动按钮
        bool autoReset{false};
    };

    static Binding parseBinding(const QVariantMap &data);
    void processBinding(const Binding &binding, bool active);
    // 触发后自动复位输入位（read-modify-write 保持同寄存器其它位不变）
    void resetTriggeredInputs(const QString &connection, int address, int value);
    // 订阅某个连接对象的寄存器读取结果（每个对象只订阅一次）
    void watchConnection(QObject *connection, const QString &name);
    // 取消不再活跃/已销毁连接的订阅，避免悬空指针与串用旧连接名
    void unwatchConnections(const QStringList &activeNames = QStringList());

private slots:
    // 连接对象读取完成：把每个寄存器值按地址推给绑定
    void handleRegistersRead(int address, const QVariantList &values);
    void handleInputRegistersRead(int address, const QVariantList &values);
    void handleCoilsRead(int address, const QVariantList &values);
    void handleDiscreteInputsRead(int address, const QVariantList &values);
    // 连接读取失败：记录并向外广播，避免 IO 映射静默失效
    void handleConnectionFailure(const QString &error);
    void setLastPollError(const QString &error);
    // 合并排队发出 inputStatesChanged：轮询回调链里直接 emit 会重入崩溃，
    // 且高频刷新对界面没有意义。
    void scheduleInputStatesChanged();

private:
    ExecutionController *m_controller{nullptr};
    QObject *m_connectionManager{nullptr};
    QTimer *m_pollTimer{nullptr};
    bool m_polling{false};
    int m_pollIntervalMs{200};
    int m_idlePollTicks{0};
    // 已订阅的连接对象 → 连接名称
    QHash<QObject *, QString> m_watchedConnections;
    QString m_lastPollError;
    QVariantMap m_inputStates;
    bool m_inputStatesNotifyPending{false};
    QList<Binding> m_bindings;
    QVariantList m_bindingData;
    QHash<QString, bool> m_lastActive;
};

#endif // IOSIGNALROUTER_H
