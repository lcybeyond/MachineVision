#ifndef CONNECTIONMANAGER_H
#define CONNECTIONMANAGER_H

#include <QObject>
#include <QHash>
#include <QtQml/qqmlregistration.h>
#include <QVariant>
#include <QList>
#include "AbstractConnection.h"

// 连接管理器，负责设备连接的生命周期管理，包括创建、删除和查询。
// 注册为 QML 元素，可在 QML 中直接使用。
class ConnectionManager : public QObject
{
    Q_OBJECT
    // 当前所有连接对象的列表
    Q_PROPERTY(QVariantList connections READ connections NOTIFY connectionsChanged)
    // 最近一次创建连接的失败原因（参数非法/名称重复）
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    // 当前构建是否包含 OPC UA / EtherNet-IP 支持
    Q_PROPERTY(bool industrialProtocolsEnabled READ industrialProtocolsEnabled CONSTANT)
    // 注册为 QML 可用元素
    QML_ELEMENT

public:
    // 构造函数
    // @param parent 父对象指针
    explicit ConnectionManager(QObject *parent = nullptr);
    // 析构函数，释放所有管理的连接对象
    ~ConnectionManager() override;

    // 获取当前所有连接对象的列表
    QVariantList connections() const;
    // 最近一次创建连接的失败原因
    QString lastError() const { return m_lastError; }
    static bool industrialProtocolsEnabled() {
#ifdef MACHINEVISION_WITH_INDUSTRIAL_PROTOCOLS
        return true;
#else
        return false;
#endif
    }
    // 只校验参数是否合法，返回空字符串表示通过；不创建任何对象
    Q_INVOKABLE QString validateParameters(const QString &type,
                                           const QVariantMap &params) const;
    // 探测本机端口是否可连接（用于发现设备模拟器等本地联调工具）
    Q_INVOKABLE bool probeTcpPort(const QString &host, int port,
                                  int timeoutMs = 300) const;

    // 创建 Modbus TCP 连接（可在 QML 中调用）
    // @param name 连接名称
    // @param ip 设备 IP 地址
    // @param port 端口号
    // @param slaveId 从站 ID
    // @return 创建的连接对象指针
    Q_INVOKABLE QObject *createModbusTcp(const QString &name,
                                         const QString &ip,
                                         int port,
                                         int slaveId);
    // 创建 Modbus RTU 连接（串口）
    Q_INVOKABLE QObject *createModbusRtu(const QString &name,
                                         const QString &port,
                                         int baudRate,
                                         int slaveId);
    // 通用 TCP 客户端（自定义协议设备）
    Q_INVOKABLE QObject *createTcp(const QString &name, const QString &ip,
                                   int port, bool autoReconnect);
    // 通用 UDP 连接
    Q_INVOKABLE QObject *createUdp(const QString &name, const QString &targetIp,
                                   int targetPort, int localPort);
    // WebSocket 客户端
    Q_INVOKABLE QObject *createWebSocket(const QString &name, const QString &url,
                                         bool autoReconnect);
    // OPC UA 客户端（SecurityPolicy None）
    Q_INVOKABLE QObject *createOpcUa(const QString &name, const QString &endpoint,
                                     const QString &username, const QString &password);
    // EtherNet/IP（CIP）标签读写
    Q_INVOKABLE QObject *createEtherNetIp(const QString &name, const QString &gateway,
                                          const QString &path, const QString &plcType,
                                          int timeoutMs);
    // MQTT 3.1.1 客户端
    Q_INVOKABLE QObject *createMqtt(const QString &name, const QString &host, int port,
                                    const QString &clientId, const QString &username,
                                    const QString &password, int keepAlive);
    // HTTP/REST 客户端
    Q_INVOKABLE QObject *createHttp(const QString &name, const QString &baseUrl,
                                    int timeoutMs);
    // 创建指定类型的连接（可在 QML 中调用）
    // @param name 连接名称
    // @param type 连接类型
    // @param params 连接参数键值对
    // @return 创建的连接对象指针
    Q_INVOKABLE QObject *createConnection(const QString &name, const QString &type,
                                           const QVariantMap &params);
    // 按名称移除连接（可在 QML 中调用）
    // @param name 要移除的连接名称
    Q_INVOKABLE void removeConnection(const QString &name);
    // 按名称查找连接（可在 QML 中调用）
    // @param name 连接名称
    // @return 连接对象指针，未找到返回 nullptr
    Q_INVOKABLE QObject *connection(const QString &name) const;
    // 枚举本机可用串口，返回 systemLocation 列表（如 /dev/cu.usbserial-1420）
    Q_INVOKABLE QStringList serialPorts() const;

signals:
    // 当连接列表发生变更（新增或删除）时发射
    void connectionsChanged();
    // 当最近一次失败原因变化时发射
    void lastErrorChanged();

private:
    // 设置并广播最近一次失败原因
    void setLastError(const QString &message);

    // 连接对象哈希表，key 为连接名称，value 为连接对象指针
    QHash<QString, AbstractConnection *> m_connections;
    QString m_lastError;
};

#endif // CONNECTIONMANAGER_H
