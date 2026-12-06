#include "MqttConnection.h"

#include <QTcpSocket>
#include <QTimer>

namespace {
// MQTT remaining length 变长编码
QByteArray encodeRemaining(int length)
{
    QByteArray result;
    do {
        quint8 byte = quint8(length % 128);
        length /= 128;
        if (length > 0)
            byte |= 0x80;
        result.append(char(byte));
    } while (length > 0);
    return result;
}

QByteArray encodeUtf8(const QString &value)
{
    const QByteArray data = value.toUtf8();
    QByteArray result;
    result.append(char((data.size() >> 8) & 0xFF));
    result.append(char(data.size() & 0xFF));
    result.append(data);
    return result;
}
} // namespace

MqttConnection::MqttConnection(QObject *parent)
    : AbstractConnection(parent)
{
    m_socket = new QTcpSocket(this);
    m_pingTimer = new QTimer(this);
    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    m_reconnectTimer->setInterval(3000);

    QObject::connect(m_socket, &QTcpSocket::connected, this, [this]() {
        // CONNECT: 协议名/版本/标志/keepalive/payload
        QByteArray body = encodeString(QStringLiteral("MQTT"));
        body.append(char(4));   // MQTT 3.1.1
        quint8 flags = 0x02;    // clean session
        if (!m_username.isEmpty())
            flags |= 0x80;
        if (!m_password.isEmpty())
            flags |= 0x40;
        body.append(char(flags));
        body.append(char((m_keepAliveSeconds >> 8) & 0xFF));
        body.append(char(m_keepAliveSeconds & 0xFF));
        body.append(encodeString(m_clientId));
        if (!m_username.isEmpty())
            body.append(encodeString(m_username));
        if (!m_password.isEmpty())
            body.append(encodeString(m_password));
        sendPacket(body, 0x10);
    });
    QObject::connect(m_socket, &QTcpSocket::readyRead, this,
                     &MqttConnection::processIncoming);
    QObject::connect(m_socket, &QTcpSocket::disconnected, this, [this]() {
        setConnected(false);
        m_pingTimer->stop();
        setStatusText(QStringLiteral("连接已断开"));
        scheduleReconnect();
    });
    QObject::connect(m_socket, &QTcpSocket::errorOccurred, this,
                     [this](QAbstractSocket::SocketError) {
        setStatusText(m_socket->errorString());
        setConnected(false);
        emit operationFailed(m_socket->errorString());
        scheduleReconnect();
    });
    QObject::connect(m_pingTimer, &QTimer::timeout, this, [this]() {
        if (m_connected)
           sendPacket({}, 0xC0);
    });
    QObject::connect(m_reconnectTimer, &QTimer::timeout, this, [this]() {
        if (!m_manualDisconnect)
            connect();
    });
}

void MqttConnection::setHost(const QString &host)
{
    if (m_host == host)
        return;
    m_host = host;
    emit hostChanged();
}
void MqttConnection::setPort(int port)
{
    if (m_port == port)
        return;
    m_port = port;
    emit portChanged();
}
void MqttConnection::setClientId(const QString &id)
{
    if (m_clientId == id)
        return;
    m_clientId = id;
    emit clientIdChanged();
}
void MqttConnection::setUsername(const QString &username)
{
    if (m_username == username)
        return;
    m_username = username;
    emit usernameChanged();
}
void MqttConnection::setPassword(const QString &password)
{
    if (m_password == password)
        return;
    m_password = password;
    emit passwordChanged();
}
void MqttConnection::setKeepAliveSeconds(int seconds)
{
    if (m_keepAliveSeconds == seconds)
        return;
    m_keepAliveSeconds = seconds;
    emit keepAliveSecondsChanged();
}
void MqttConnection::setAutoReconnect(bool enabled)
{
    if (m_autoReconnect == enabled)
        return;
    m_autoReconnect = enabled;
    if (!enabled)
        m_reconnectTimer->stop();
    emit autoReconnectChanged();
}

bool MqttConnection::connected() const { return m_connected; }
QString MqttConnection::statusText() const { return m_statusText; }

void MqttConnection::connect()
{
    m_manualDisconnect = false;
    m_buffer.clear();
    if (m_socket->state() == QAbstractSocket::ConnectedState)
        return;
    setStatusText(QStringLiteral("连接中…"));
    m_socket->abort();
    m_socket->connectToHost(m_host, quint16(m_port));
}

void MqttConnection::disconnect()
{
    m_manualDisconnect = true;
    m_pingTimer->stop();
    m_reconnectTimer->stop();
    if (m_socket->state() == QAbstractSocket::ConnectedState) {
        sendPacket({}, 0xE0);   // DISCONNECT
        m_socket->flush();
    }
    m_socket->abort();
    setConnected(false);
    setStatusText(QStringLiteral("未连接"));
}

bool MqttConnection::publish(const QString &topic, const QString &payload)
{
    if (!m_connected)
        return false;
    QByteArray body = encodeString(topic);
    body.append(payload.toUtf8());
    sendPacket(body, 0x30);   // PUBLISH, QoS 0
    return true;
}

bool MqttConnection::subscribe(const QString &topic)
{
    if (!m_connected)
        return false;
    QByteArray body;
    const quint16 packetId = m_nextPacketId++;
    body.append(char((packetId >> 8) & 0xFF));
    body.append(char(packetId & 0xFF));
    body.append(encodeString(topic));
    body.append(char(0));   // requested QoS 0
    sendPacket(body, 0x82);
    return true;
}

void MqttConnection::sendPacket(const QByteArray &body, quint8 fixedHeader)
{
    QByteArray packet;
    packet.append(char(fixedHeader));
    packet.append(encodeRemaining(body.size()));
    packet.append(body);
    m_socket->write(packet);
    m_socket->flush();
}

void MqttConnection::processIncoming()
{
    m_buffer.append(m_socket->readAll());
    while (m_buffer.size() >= 2) {
        quint8 fixedHeader = quint8(m_buffer.at(0));
        int multiplier = 1;
        int remaining = 0;
        int index = 1;
        bool complete = false;
        while (index < m_buffer.size() && index <= 4) {
            const quint8 byte = quint8(m_buffer.at(index));
            remaining += (byte & 0x7F) * multiplier;
            multiplier *= 128;
            ++index;
            if ((byte & 0x80) == 0) {
                complete = true;
                break;
            }
        }
        if (!complete)
            return;
        if (m_buffer.size() < index + remaining)
            return;
        const QByteArray payload = m_buffer.mid(index, remaining);
        m_buffer.remove(0, index + remaining);
        handlePacket(quint8(fixedHeader >> 4), payload);
    }
}

void MqttConnection::handlePacket(quint8 type, const QByteArray &payload)
{
    if (type == 2) {   // CONNACK
        if (payload.size() >= 2 && quint8(payload.at(1)) == 0) {
            setConnected(true);
            setStatusText(QStringLiteral("已连接 MQTT：%1:%2").arg(m_host).arg(m_port));
            m_pingTimer->start(qMax(5, m_keepAliveSeconds / 2) * 1000);
        } else {
            setStatusText(QStringLiteral("MQTT 认证失败/被拒绝"));
            emit operationFailed(m_statusText);
            m_socket->abort();
        }
        return;
    }
    if (type == 9)    // SUBACK
        return;
    if (type == 13)   // PINGRESP
        return;
    if (type != 3)    // PUBLISH
        return;

    int offset = 0;
    if (payload.size() < 2)
        return;
    const int topicLength = (quint8(payload.at(0)) << 8) | quint8(payload.at(1));
    offset = 2;
    if (payload.size() < offset + topicLength)
        return;
    const QString topic = QString::fromUtf8(payload.mid(offset, topicLength));
    offset += topicLength;
    // QoS 0：无 packet id；QoS 1/2 的 packet id 也一并跳过（我们只订阅 QoS 0）
    emit messageReceived(topic, QString::fromUtf8(payload.mid(offset)));
}

void MqttConnection::setStatusText(const QString &text)
{
    if (m_statusText == text)
        return;
    m_statusText = text;
    emit statusTextChanged();
}

void MqttConnection::setConnected(bool connected)
{
    if (m_connected == connected)
        return;
    m_connected = connected;
    emit connectedChanged();
}

void MqttConnection::scheduleReconnect()
{
    if (m_autoReconnect && !m_manualDisconnect)
        m_reconnectTimer->start();
}

QByteArray MqttConnection::encodeString(const QString &value)
{
    return encodeUtf8(value);
}

QByteArray MqttConnection::encodeRemainingLength(int length)
{
    return encodeRemaining(length);
}
