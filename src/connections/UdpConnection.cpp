#include "UdpConnection.h"

#include <QUdpSocket>

UdpConnection::UdpConnection(QObject *parent)
    : AbstractConnection(parent)
{
    m_socket = new QUdpSocket(this);
    QObject::connect(m_socket, &QUdpSocket::readyRead, this, [this]() {
        while (m_socket->hasPendingDatagrams()) {
            QByteArray data;
            data.resize(int(m_socket->pendingDatagramSize()));
            QHostAddress sender;
            quint16 senderPort = 0;
            m_socket->readDatagram(data.data(), data.size(), &sender, &senderPort);
            m_buffer.append(data);
            emit receiveBufferChanged();
            emit datagramReceived(QString::fromUtf8(data), sender.toString(),
                                  int(senderPort));
        }
    });
}

void UdpConnection::setTargetIp(const QString &ip)
{
    if (m_targetIp == ip)
        return;
    m_targetIp = ip;
    emit targetIpChanged();
}

void UdpConnection::setTargetPort(int port)
{
    if (m_targetPort == port)
        return;
    m_targetPort = port;
    emit targetPortChanged();
}

void UdpConnection::setLocalPort(int port)
{
    if (m_localPort == port)
        return;
    m_localPort = port;
    emit localPortChanged();
}

bool UdpConnection::connected() const { return m_connected; }
QString UdpConnection::statusText() const { return m_statusText; }

void UdpConnection::connect()
{
    if (m_connected) {
        setConnected(true);
        return;
    }
    if (!m_socket->bind(QHostAddress::AnyIPv4, quint16(m_localPort))) {
        setStatusText(m_socket->errorString());
        emit operationFailed(m_socket->errorString());
        setConnected(false);
        return;
    }
    setConnected(true);
    setStatusText(m_localPort > 0
                  ? QStringLiteral("已绑定本机端口 %1").arg(m_localPort)
                  : QStringLiteral("已就绪（自动分配端口）"));
}

void UdpConnection::disconnect()
{
    m_socket->close();
    setConnected(false);
    setStatusText(QStringLiteral("未连接"));
}

bool UdpConnection::sendText(const QString &text)
{
    return m_socket->writeDatagram(text.toUtf8(), QHostAddress(m_targetIp),
                                   quint16(m_targetPort)) >= 0;
}

bool UdpConnection::sendHex(const QString &hex)
{
    const QByteArray data = QByteArray::fromHex(
        hex.simplified().remove(QLatin1Char(' ')).toLatin1());
    return m_socket->writeDatagram(data, QHostAddress(m_targetIp),
                                   quint16(m_targetPort)) >= 0;
}

QString UdpConnection::readBuffer()
{
    const QString text = QString::fromUtf8(m_buffer);
    m_buffer.clear();
    emit receiveBufferChanged();
    return text;
}

void UdpConnection::clearBuffer()
{
    m_buffer.clear();
    emit receiveBufferChanged();
}

void UdpConnection::setStatusText(const QString &text)
{
    if (m_statusText == text)
        return;
    m_statusText = text;
    emit statusTextChanged();
}

void UdpConnection::setConnected(bool connected)
{
    if (m_connected == connected)
        return;
    m_connected = connected;
    emit connectedChanged();
}
