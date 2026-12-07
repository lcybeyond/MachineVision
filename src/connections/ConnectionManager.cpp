// 文件: ConnectionManager.cpp
// 功能: 实现 ConnectionManager 类——连接管理器，负责 Modbus TCP 和串口连接
//       的创建、删除和查询

#include "ConnectionManager.h"
#include "ModbusRtuClient.h"
#include "ModbusTcpClient.h"
#include "TcpConnection.h"
#include "UdpConnection.h"
#include "WebSocketConnection.h"
#include "HttpConnection.h"
#include "MqttConnection.h"
#ifdef MACHINEVISION_WITH_INDUSTRIAL_PROTOCOLS
#include "OpcUaConnection.h"
#include "EtherNetIpConnection.h"
#endif
#include "SerialConnection.h"
#include <QDebug>
#include <QSerialPortInfo>
#include <QTcpSocket>

namespace {

// Modbus 从站地址范围：1-247（0 为广播、248-255 保留）
bool validSlaveId(int slaveId)
{
    return slaveId >= 1 && slaveId <= 247;
}

bool validPort(int port)
{
    return port >= 1 && port <= 65535;
}

} // namespace

void ConnectionManager::setLastError(const QString &message)
{
    if (m_lastError == message)
        return;
    m_lastError = message;
    emit lastErrorChanged();
}

bool ConnectionManager::probeTcpPort(const QString &host, int port, int timeoutMs) const
{
    if (host.trimmed().isEmpty() || !validPort(port))
        return false;
    QTcpSocket socket;
    socket.connectToHost(host, quint16(port));
    const bool connected = socket.waitForConnected(qBound(50, timeoutMs, 5000));
    if (connected)
        socket.disconnectFromHost();
    return connected;
}

QString ConnectionManager::validateParameters(const QString &type,
                                              const QVariantMap &params) const
{
    if (type == "modbusTcp") {
        if (params.value(QStringLiteral("ip")).toString().trimmed().isEmpty())
            return QStringLiteral("IP 地址不能为空");
        if (!validPort(params.value(QStringLiteral("port")).toInt()))
            return QStringLiteral("端口必须在 1-65535 之间");
        if (!validSlaveId(params.value(QStringLiteral("slaveId")).toInt()))
            return QStringLiteral("Modbus 从站地址必须在 1-247 之间");
        return {};
    }
    if (type == QLatin1String("modbusRtu")) {
        if (params.value(QStringLiteral("port")).toString().trimmed().isEmpty())
            return QStringLiteral("串口设备不能为空");
        const int baudRate = params.value(QStringLiteral("baudRate"), 115200).toInt();
        if (baudRate <= 0 || baudRate > 2000000)
            return QStringLiteral("波特率无效：%1").arg(baudRate);
        if (!validSlaveId(params.value(QStringLiteral("slaveId"), 1).toInt()))
            return QStringLiteral("Modbus 从站地址必须在 1-247 之间");
        return {};
    }
    if (type == QLatin1String("tcp")) {
        if (params.value(QStringLiteral("ip")).toString().trimmed().isEmpty())
            return QStringLiteral("IP 地址不能为空");
        if (!validPort(params.value(QStringLiteral("port"), 9000).toInt()))
            return QStringLiteral("端口必须在 1-65535 之间");
        return {};
    }
    if (type == QLatin1String("udp")) {
        if (params.value(QStringLiteral("targetIp")).toString().trimmed().isEmpty())
            return QStringLiteral("目标 IP 不能为空");
        if (!validPort(params.value(QStringLiteral("targetPort"), 9001).toInt()))
            return QStringLiteral("目标端口必须在 1-65535 之间");
        const int localPort = params.value(QStringLiteral("localPort"), 0).toInt();
        if (localPort < 0 || localPort > 65535)
            return QStringLiteral("本机端口必须在 0-65535 之间");
        return {};
    }
    if (type == QLatin1String("websocket")) {
        const QString url = params.value(QStringLiteral("url")).toString().trimmed();
        if (url.isEmpty())
            return QStringLiteral("WebSocket 地址不能为空");
        if (!url.startsWith(QLatin1String("ws://"))
                && !url.startsWith(QLatin1String("wss://")))
            return QStringLiteral("WebSocket 地址必须以 ws:// 或 wss:// 开头");
        return {};
    }
    if (type == QLatin1String("opcua")) {
#ifdef MACHINEVISION_WITH_INDUSTRIAL_PROTOCOLS
        const QString endpoint = params.value(QStringLiteral("endpoint")).toString().trimmed();
        if (endpoint.isEmpty())
            return QStringLiteral("OPC UA 地址不能为空");
        if (!endpoint.startsWith(QLatin1String("opc.tcp://")))
            return QStringLiteral("OPC UA 地址必须以 opc.tcp:// 开头");
        return {};
#else
        return QStringLiteral("当前构建未启用 OPC UA 支持");
#endif
    }
    if (type == QLatin1String("ethernetip")) {
#ifdef MACHINEVISION_WITH_INDUSTRIAL_PROTOCOLS
        if (params.value(QStringLiteral("gateway")).toString().trimmed().isEmpty())
            return QStringLiteral("EtherNet/IP 网关 IP 不能为空");
        if (params.value(QStringLiteral("path")).toString().trimmed().isEmpty())
            return QStringLiteral("EtherNet/IP 路径不能为空");
        return {};
#else
        return QStringLiteral("当前构建未启用 EtherNet/IP 支持");
#endif
    }
    if (type == QLatin1String("mqtt")) {
        if (params.value(QStringLiteral("host")).toString().trimmed().isEmpty())
            return QStringLiteral("MQTT Broker 地址不能为空");
        if (!validPort(params.value(QStringLiteral("port"), 1883).toInt()))
            return QStringLiteral("MQTT 端口必须在 1-65535 之间");
        if (params.value(QStringLiteral("clientId")).toString().trimmed().isEmpty())
            return QStringLiteral("MQTT Client ID 不能为空");
        return {};
    }
    if (type == QLatin1String("http")) {
        const QString url = params.value(QStringLiteral("baseUrl")).toString().trimmed();
        if (url.isEmpty())
            return QStringLiteral("HTTP 地址不能为空");
        if (!url.startsWith(QLatin1String("http://")) && !url.startsWith(QLatin1String("https://")))
            return QStringLiteral("HTTP 地址必须以 http:// 或 https:// 开头");
        return {};
    }
    if (type == "serial") {
        if (params.value(QStringLiteral("port")).toString().trimmed().isEmpty())
            return QStringLiteral("串口设备不能为空");
        const int baudRate = params.value(QStringLiteral("baudRate"), 115200).toInt();
        if (baudRate <= 0 || baudRate > 2000000)
            return QStringLiteral("波特率无效：%1").arg(baudRate);
        const int dataBits = params.value(QStringLiteral("dataBits"), 8).toInt();
        if (dataBits < 5 || dataBits > 8)
            return QStringLiteral("数据位必须在 5-8 之间");
        const QString stopBits = params.value(QStringLiteral("stopBits"), QStringLiteral("1")).toString();
        if (stopBits != QLatin1String("1") && stopBits != QLatin1String("1.5")
            && stopBits != QLatin1String("2"))
            return QStringLiteral("停止位必须是 1、1.5 或 2");
        const QString parity = params.value(QStringLiteral("parity"), QStringLiteral("None")).toString();
        if (parity != QLatin1String("None") && parity != QLatin1String("Even")
            && parity != QLatin1String("Odd") && parity != QLatin1String("Mark")
            && parity != QLatin1String("Space"))
            return QStringLiteral("校验位无效：%1").arg(parity);
        return {};
    }
    return QStringLiteral("不支持的连接类型：%1").arg(type);
}

// 构造函数：初始化连接管理器
ConnectionManager::ConnectionManager(QObject *parent)
    : QObject(parent)
{
}

// 析构函数：释放所有连接对象
ConnectionManager::~ConnectionManager()
{
    qDeleteAll(m_connections);
}

// 获取所有连接的列表，以 QVariantList 形式返回，供 QML 侧使用
QVariantList ConnectionManager::connections() const
{
    QVariantList list;
    for (auto *conn : m_connections)
        list.append(QVariant::fromValue(static_cast<QObject *>(conn)));
    return list;
}

// 创建 Modbus TCP 连接：指定名称、IP、端口和从站 ID
QObject *ConnectionManager::createModbusTcp(const QString &name,
                                            const QString &ip,
                                            int port,
                                            int slaveId)
{
    if (name.trimmed().isEmpty()) {
        setLastError(QStringLiteral("连接名称不能为空"));
        return nullptr;
    }
    if (m_connections.contains(name)) {
        setLastError(QStringLiteral("连接名称已存在：%1").arg(name));
        return nullptr;
    }
    if (ip.trimmed().isEmpty()) {
        setLastError(QStringLiteral("IP 地址不能为空"));
        return nullptr;
    }
    if (!validPort(port)) {
        setLastError(QStringLiteral("端口必须在 1-65535 之间"));
        return nullptr;
    }
    if (!validSlaveId(slaveId)) {
        setLastError(QStringLiteral("Modbus 从站地址必须在 1-247 之间"));
        return nullptr;
    }
    setLastError(QString());

    auto *client = new ModbusTcpClient(this);
    client->setName(name);
    client->setIpAddress(ip);
    client->setPort(port);
    client->setSlaveId(slaveId);

    m_connections.insert(name, client);
    emit connectionsChanged();
    return client;
}

// 根据类型和参数创建连接：支持 modbusTcp、serial 两种类型
QObject *ConnectionManager::createModbusRtu(const QString &name,
                                            const QString &port,
                                            int baudRate,
                                            int slaveId)
{
    if (name.trimmed().isEmpty()) {
        setLastError(QStringLiteral("连接名称不能为空"));
        return nullptr;
    }
    if (m_connections.contains(name)) {
        setLastError(QStringLiteral("连接名称已存在：%1").arg(name));
        return nullptr;
    }
    if (port.trimmed().isEmpty()) {
        setLastError(QStringLiteral("串口设备不能为空"));
        return nullptr;
    }
    if (baudRate <= 0 || baudRate > 2000000) {
        setLastError(QStringLiteral("波特率无效：%1").arg(baudRate));
        return nullptr;
    }
    if (!validSlaveId(slaveId)) {
        setLastError(QStringLiteral("Modbus 从站地址必须在 1-247 之间"));
        return nullptr;
    }
    setLastError(QString());

    auto *client = new ModbusRtuClient(this);
    client->setName(name);
    client->setPort(port);
    client->setBaudRate(baudRate);
    client->setSlaveId(slaveId);

    m_connections.insert(name, client);
    emit connectionsChanged();
    return client;
}

QObject *ConnectionManager::createTcp(const QString &name, const QString &ip,
                                      int port, bool autoReconnect)
{
    const QString error = validateParameters(QStringLiteral("tcp"),
                                             {{QStringLiteral("ip"), ip},
                                              {QStringLiteral("port"), port}});
    if (!error.isEmpty()) {
        setLastError(error);
        return nullptr;
    }
    if (m_connections.contains(name)) {
        setLastError(QStringLiteral("连接名称已存在：%1").arg(name));
        return nullptr;
    }
    setLastError(QString());
    auto *connection = new TcpConnection(this);
    connection->setName(name);
    connection->setIpAddress(ip);
    connection->setPort(port);
    connection->setAutoReconnect(autoReconnect);
    m_connections.insert(name, connection);
    emit connectionsChanged();
    return connection;
}

QObject *ConnectionManager::createUdp(const QString &name, const QString &targetIp,
                                      int targetPort, int localPort)
{
    const QString error = validateParameters(QStringLiteral("udp"),
                                             {{QStringLiteral("targetIp"), targetIp},
                                              {QStringLiteral("targetPort"), targetPort},
                                              {QStringLiteral("localPort"), localPort}});
    if (!error.isEmpty()) {
        setLastError(error);
        return nullptr;
    }
    if (m_connections.contains(name)) {
        setLastError(QStringLiteral("连接名称已存在：%1").arg(name));
        return nullptr;
    }
    setLastError(QString());
    auto *connection = new UdpConnection(this);
    connection->setName(name);
    connection->setTargetIp(targetIp);
    connection->setTargetPort(targetPort);
    connection->setLocalPort(localPort);
    m_connections.insert(name, connection);
    emit connectionsChanged();
    return connection;
}

QObject *ConnectionManager::createWebSocket(const QString &name, const QString &url,
                                            bool autoReconnect)
{
    const QString error = validateParameters(QStringLiteral("websocket"),
                                             {{QStringLiteral("url"), url}});
    if (!error.isEmpty()) {
        setLastError(error);
        return nullptr;
    }
    if (m_connections.contains(name)) {
        setLastError(QStringLiteral("连接名称已存在：%1").arg(name));
        return nullptr;
    }
    setLastError(QString());
    auto *connection = new WebSocketConnection(this);
    connection->setName(name);
    connection->setUrl(url);
    connection->setAutoReconnect(autoReconnect);
    m_connections.insert(name, connection);
    emit connectionsChanged();
    return connection;
}

QObject *ConnectionManager::createOpcUa(const QString &name, const QString &endpoint,
                                       const QString &username, const QString &password)
{
#ifdef MACHINEVISION_WITH_INDUSTRIAL_PROTOCOLS
    const QString error = validateParameters(QStringLiteral("opcua"),
                                             {{QStringLiteral("endpoint"), endpoint}});
    if (!error.isEmpty() || m_connections.contains(name)) {
        setLastError(error.isEmpty() ? QStringLiteral("连接名称已存在：%1").arg(name) : error);
        return nullptr;
    }
    auto *connection = new OpcUaConnection(this);
    connection->setName(name);
    connection->setEndpoint(endpoint);
    connection->setUsername(username);
    connection->setPassword(password);
    m_connections.insert(name, connection);
    emit connectionsChanged();
    return connection;
#else
    Q_UNUSED(name)
    Q_UNUSED(endpoint)
    Q_UNUSED(username)
    Q_UNUSED(password)
    setLastError(QStringLiteral("当前构建未启用 OPC UA 支持"));
    return nullptr;
#endif
}

QObject *ConnectionManager::createEtherNetIp(const QString &name, const QString &gateway,
                                             const QString &path, const QString &plcType,
                                             int timeoutMs)
{
#ifdef MACHINEVISION_WITH_INDUSTRIAL_PROTOCOLS
    const QString error = validateParameters(
        QStringLiteral("ethernetip"),
        {{QStringLiteral("gateway"), gateway}, {QStringLiteral("path"), path}});
    if (!error.isEmpty() || m_connections.contains(name)) {
        setLastError(error.isEmpty() ? QStringLiteral("连接名称已存在：%1").arg(name) : error);
        return nullptr;
    }
    auto *connection = new EtherNetIpConnection(this);
    connection->setName(name);
    connection->setGateway(gateway);
    connection->setPath(path);
    connection->setPlcType(plcType);
    connection->setTimeoutMs(timeoutMs);
    m_connections.insert(name, connection);
    emit connectionsChanged();
    return connection;
#else
    Q_UNUSED(name)
    Q_UNUSED(gateway)
    Q_UNUSED(path)
    Q_UNUSED(plcType)
    Q_UNUSED(timeoutMs)
    setLastError(QStringLiteral("当前构建未启用 EtherNet/IP 支持"));
    return nullptr;
#endif
}

QObject *ConnectionManager::createMqtt(const QString &name, const QString &host, int port,
                                       const QString &clientId, const QString &username,
                                       const QString &password, int keepAlive)
{
    const QString error = validateParameters(
        QStringLiteral("mqtt"),
        {{QStringLiteral("host"), host}, {QStringLiteral("port"), port},
         {QStringLiteral("clientId"), clientId}});
    if (!error.isEmpty() || m_connections.contains(name)) {
        setLastError(error.isEmpty() ? QStringLiteral("连接名称已存在：%1").arg(name) : error);
        return nullptr;
    }
    auto *connection = new MqttConnection(this);
    connection->setName(name);
    connection->setHost(host);
    connection->setPort(port);
    connection->setClientId(clientId);
    connection->setUsername(username);
    connection->setPassword(password);
    connection->setKeepAliveSeconds(keepAlive);
    m_connections.insert(name, connection);
    emit connectionsChanged();
    return connection;
}

QObject *ConnectionManager::createHttp(const QString &name, const QString &baseUrl,
                                       int timeoutMs)
{
    const QString error = validateParameters(QStringLiteral("http"),
                                             {{QStringLiteral("baseUrl"), baseUrl}});
    if (!error.isEmpty() || m_connections.contains(name)) {
        setLastError(error.isEmpty() ? QStringLiteral("连接名称已存在：%1").arg(name) : error);
        return nullptr;
    }
    auto *connection = new HttpConnection(this);
    connection->setName(name);
    connection->setBaseUrl(baseUrl);
    connection->setTimeoutMs(timeoutMs);
    m_connections.insert(name, connection);
    emit connectionsChanged();
    return connection;
}

QObject *ConnectionManager::createConnection(const QString &name,
                                            const QString &type,
                                            const QVariantMap &params)
{
    if (type == "modbusTcp") {
        return createModbusTcp(name,
                               params.value("ip").toString(),
                               params.value("port").toInt(),
                               params.value("slaveId").toInt());
    }
    if (type == QLatin1String("modbusRtu")) {
        return createModbusRtu(name,
                               params.value("port").toString(),
                               params.value("baudRate", 115200).toInt(),
                               params.value("slaveId", 1).toInt());
    }

    if (type == "serial") {
        if (name.trimmed().isEmpty()) {
            setLastError(QStringLiteral("连接名称不能为空"));
            return nullptr;
        }
        if (m_connections.contains(name)) {
            setLastError(QStringLiteral("连接名称已存在：%1").arg(name));
            return nullptr;
        }
        const QString port = params.value("port", "COM1").toString();
        if (port.trimmed().isEmpty()) {
            setLastError(QStringLiteral("串口设备不能为空"));
            return nullptr;
        }
        const int baudRate = params.value("baudRate", 115200).toInt();
        if (baudRate <= 0 || baudRate > 2000000) {
            setLastError(QStringLiteral("波特率无效：%1").arg(baudRate));
            return nullptr;
        }
        const int dataBits = params.value("dataBits", 8).toInt();
        if (dataBits < 5 || dataBits > 8) {
            setLastError(QStringLiteral("数据位必须在 5-8 之间"));
            return nullptr;
        }
        const QString stopBits = params.value("stopBits", "1").toString();
        if (stopBits != QLatin1String("1") && stopBits != QLatin1String("1.5")
            && stopBits != QLatin1String("2")) {
            setLastError(QStringLiteral("停止位必须是 1、1.5 或 2"));
            return nullptr;
        }
        const QString parity = params.value("parity", "None").toString();
        if (parity != QLatin1String("None") && parity != QLatin1String("Even")
            && parity != QLatin1String("Odd") && parity != QLatin1String("Mark")
            && parity != QLatin1String("Space")) {
            setLastError(QStringLiteral("校验位无效：%1").arg(parity));
            return nullptr;
        }

        setLastError(QString());
        auto *conn = new SerialConnection(this);
        conn->setName(name);
        conn->setPort(port);
        conn->setBaudRate(baudRate);
        conn->setDataBits(dataBits);
        conn->setStopBits(stopBits);
        conn->setParity(parity);
        m_connections.insert(name, conn);
        emit connectionsChanged();
        return conn;
    }

    if (type == QLatin1String("opcua")) {
        return createOpcUa(name, params.value(QStringLiteral("endpoint")).toString(),
                           params.value(QStringLiteral("username")).toString(),
                           params.value(QStringLiteral("password")).toString());
    }
    if (type == QLatin1String("ethernetip")) {
        return createEtherNetIp(name,
                                params.value(QStringLiteral("gateway")).toString(),
                                params.value(QStringLiteral("path"), QStringLiteral("1,0")).toString(),
                                params.value(QStringLiteral("plcType"), QStringLiteral("ControlLogix")).toString(),
                                params.value(QStringLiteral("timeoutMs"), 3000).toInt());
    }
    if (type == QLatin1String("mqtt")) {
        return createMqtt(name,
                          params.value(QStringLiteral("host")).toString(),
                          params.value(QStringLiteral("port"), 1883).toInt(),
                          params.value(QStringLiteral("clientId"), QStringLiteral("machinevision")).toString(),
                          params.value(QStringLiteral("username")).toString(),
                          params.value(QStringLiteral("password")).toString(),
                          params.value(QStringLiteral("keepAlive"), 60).toInt());
    }
    if (type == QLatin1String("http")) {
        return createHttp(name,
                          params.value(QStringLiteral("baseUrl")).toString(),
                          params.value(QStringLiteral("timeoutMs"), 5000).toInt());
    }
    if (type == QLatin1String("tcp")) {
        return createTcp(name, params.value(QStringLiteral("ip"), QStringLiteral("127.0.0.1")).toString(),
                         params.value(QStringLiteral("port"), 9000).toInt(),
                         params.value(QStringLiteral("autoReconnect"), false).toBool());
    }
    if (type == QLatin1String("udp")) {
        return createUdp(name,
                         params.value(QStringLiteral("targetIp"), QStringLiteral("127.0.0.1")).toString(),
                         params.value(QStringLiteral("targetPort"), 9001).toInt(),
                         params.value(QStringLiteral("localPort"), 0).toInt());
    }
    if (type == QLatin1String("websocket")) {
        return createWebSocket(name, params.value(QStringLiteral("url")).toString(),
                               params.value(QStringLiteral("autoReconnect"), false).toBool());
    }

    setLastError(QStringLiteral("不支持的连接类型：%1").arg(type));
    return nullptr;
}

// 根据名称删除指定的连接
void ConnectionManager::removeConnection(const QString &name)
{
    if (auto *conn = m_connections.take(name)) {
        conn->deleteLater();
        emit connectionsChanged();
    }
}

// 根据名称查找并返回连接对象
QObject *ConnectionManager::connection(const QString &name) const
{
    return m_connections.value(name, nullptr);
}

QStringList ConnectionManager::serialPorts() const
{
    QStringList ports;
    const QList<QSerialPortInfo> infos = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo &info : infos) {
        const QString location = info.systemLocation();
        if (!location.isEmpty() && !ports.contains(location))
            ports.append(location);
    }
    ports.sort(Qt::CaseInsensitive);
    return ports;
}
