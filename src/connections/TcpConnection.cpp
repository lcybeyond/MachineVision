#include "TcpConnection.h"

#include <QTimer>
#include <QTcpSocket>
#include <QUrl>

TcpConnection::TcpConnection(QObject *parent)
    : AbstractConnection(parent)
{
    m_socket = new QTcpSocket(this);
    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    m_reconnectTimer->setInterval(2000);
    QObject::connect(m_reconnectTimer, &QTimer::timeout, this, [this]() {
        if (!m_manualDisconnect)
            connect();
    });
    QObject::connect(m_socket, &QTcpSocket::connected, this, [this]() {
        m_manualDisconnect = false;
        setConnected(true);
        setStatusText(QStringLiteral("已连接"));
    });
    QObject::connect(m_socket, &QTcpSocket::disconnected, this, [this]() {
        setConnected(false);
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
    QObject::connect(m_socket, &QTcpSocket::readyRead, this, [this]() {
        processIncoming(m_socket->readAll());
    });
}

void TcpConnection::setIpAddress(const QString &ip)
{
    if (m_ipAddress == ip)
        return;
    m_ipAddress = ip;
    emit ipAddressChanged();
}

void TcpConnection::setPort(int port)
{
    if (m_port == port)
        return;
    m_port = port;
    emit portChanged();
}

void TcpConnection::setAutoReconnect(bool enabled)
{
    if (m_autoReconnect == enabled)
        return;
    m_autoReconnect = enabled;
    if (!enabled)
        m_reconnectTimer->stop();
    emit autoReconnectChanged();
}

bool TcpConnection::connected() const { return m_connected; }
QString TcpConnection::statusText() const { return m_statusText; }

void TcpConnection::connect()
{
    m_manualDisconnect = false;
    if (m_socket->state() == QAbstractSocket::ConnectedState) {
        setConnected(true);
        return;
    }
    m_socket->abort();
    setStatusText(QStringLiteral("连接中…"));
    m_socket->connectToHost(m_ipAddress, quint16(m_port));
}

void TcpConnection::disconnect()
{
    m_manualDisconnect = true;
    m_reconnectTimer->stop();
    m_socket->abort();
    setConnected(false);
    setStatusText(QStringLiteral("未连接"));
}

bool TcpConnection::sendText(const QString &text)
{
    if (!m_connected)
        return false;
    return m_socket->write(text.toUtf8()) >= 0;
}

bool TcpConnection::sendLine(const QString &text)
{
    if (!m_connected)
        return false;
    return m_socket->write(text.toUtf8() + '\n') >= 0;
}

bool TcpConnection::sendHex(const QString &hex)
{
    if (!m_connected)
        return false;
    const QString cleaned = hex.simplified().remove(QLatin1Char(' '));
    return m_socket->write(QByteArray::fromHex(cleaned.toLatin1())) >= 0;
}

QString TcpConnection::readBuffer()
{
    const QString text = QString::fromUtf8(m_buffer);
    m_buffer.clear();
    emit receiveBufferChanged();
    return text;
}

void TcpConnection::clearBuffer()
{
    m_buffer.clear();
    emit receiveBufferChanged();
}

void TcpConnection::setStatusText(const QString &text)
{
    if (m_statusText == text)
        return;
    m_statusText = text;
    emit statusTextChanged();
}

void TcpConnection::setConnected(bool connected)
{
    if (m_connected == connected)
        return;
    m_connected = connected;
    emit connectedChanged();
}

void TcpConnection::scheduleReconnect()
{
    if (m_autoReconnect && !m_manualDisconnect)
        m_reconnectTimer->start();
}

void TcpConnection::processIncoming(const QByteArray &data)
{
    if (data.isEmpty())
        return;
    m_buffer.append(data);
    emit dataReceived(QString::fromUtf8(data));
    m_lineBuffer.append(data);
    int newline = m_lineBuffer.indexOf('\n');
    while (newline >= 0) {
        QByteArray line = m_lineBuffer.left(newline);
        m_lineBuffer.remove(0, newline + 1);
        if (line.endsWith('\r'))
            line.chop(1);
        emit lineReceived(QString::fromUtf8(line));
        newline = m_lineBuffer.indexOf('\n');
    }
    emit receiveBufferChanged();
}
