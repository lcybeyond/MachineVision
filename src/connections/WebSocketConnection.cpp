#include "WebSocketConnection.h"

#include <QTimer>
#include <QUrl>
#include <QWebSocket>

WebSocketConnection::WebSocketConnection(QObject *parent)
    : AbstractConnection(parent)
{
    m_socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    m_reconnectTimer->setInterval(3000);
    QObject::connect(m_reconnectTimer, &QTimer::timeout, this, [this]() {
        if (!m_manualDisconnect)
            connect();
    });
    QObject::connect(m_socket, &QWebSocket::connected, this, [this]() {
        m_manualDisconnect = false;
        setConnected(true);
        setStatusText(QStringLiteral("已连接"));
    });
    QObject::connect(m_socket, &QWebSocket::disconnected, this, [this]() {
        setConnected(false);
        setStatusText(QStringLiteral("连接已断开"));
        scheduleReconnect();
    });
    QObject::connect(m_socket, &QWebSocket::textMessageReceived, this,
            &WebSocketConnection::textMessageReceived);
    QObject::connect(m_socket, &QWebSocket::binaryMessageReceived, this,
            [this](const QByteArray &data) {
        emit binaryMessageReceivedHex(QString::fromLatin1(data.toHex()));
    });
    QObject::connect(m_socket, &QWebSocket::errorOccurred, this,
            [this](QAbstractSocket::SocketError) {
        setStatusText(m_socket->errorString());
        setConnected(false);
        emit operationFailed(m_socket->errorString());
        scheduleReconnect();
    });
}

void WebSocketConnection::setUrl(const QString &url)
{
    if (m_url == url)
        return;
    m_url = url;
    emit urlChanged();
}

void WebSocketConnection::setAutoReconnect(bool enabled)
{
    if (m_autoReconnect == enabled)
        return;
    m_autoReconnect = enabled;
    if (!enabled)
        m_reconnectTimer->stop();
    emit autoReconnectChanged();
}

bool WebSocketConnection::connected() const { return m_connected; }
QString WebSocketConnection::statusText() const { return m_statusText; }

void WebSocketConnection::connect()
{
    m_manualDisconnect = false;
    const QUrl target(m_url);
    if (!target.isValid() || target.scheme().isEmpty()) {
        setStatusText(QStringLiteral("WebSocket 地址无效"));
        emit operationFailed(m_statusText);
        return;
    }
    setStatusText(QStringLiteral("连接中…"));
    m_socket->open(target);
}

void WebSocketConnection::disconnect()
{
    m_manualDisconnect = true;
    m_reconnectTimer->stop();
    m_socket->close();
    setConnected(false);
    setStatusText(QStringLiteral("未连接"));
}

bool WebSocketConnection::sendText(const QString &text)
{
    if (!m_connected)
        return false;
    return m_socket->sendTextMessage(text) > 0;
}

bool WebSocketConnection::sendHex(const QString &hex)
{
    if (!m_connected)
        return false;
    const QByteArray data = QByteArray::fromHex(
        hex.simplified().remove(QLatin1Char(' ')).toLatin1());
    return m_socket->sendBinaryMessage(data) > 0;
}

void WebSocketConnection::setStatusText(const QString &text)
{
    if (m_statusText == text)
        return;
    m_statusText = text;
    emit statusTextChanged();
}

void WebSocketConnection::setConnected(bool connected)
{
    if (m_connected == connected)
        return;
    m_connected = connected;
    emit connectedChanged();
}

void WebSocketConnection::scheduleReconnect()
{
    if (m_autoReconnect && !m_manualDisconnect)
        m_reconnectTimer->start();
}
