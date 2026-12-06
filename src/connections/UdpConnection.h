// UdpConnection.h
// 通用 UDP 连接：用于广播发现、轻量传感器、UDP 自定义协议设备。
#ifndef UDPCONNECTION_H
#define UDPCONNECTION_H

#include "AbstractConnection.h"
#include <QtQml/qqmlregistration.h>
#include <QByteArray>
#include <QHostAddress>

class QUdpSocket;

class UdpConnection : public AbstractConnection
{
    Q_OBJECT
    Q_PROPERTY(QString targetIp READ targetIp WRITE setTargetIp NOTIFY targetIpChanged)
    Q_PROPERTY(int targetPort READ targetPort WRITE setTargetPort NOTIFY targetPortChanged)
    Q_PROPERTY(int localPort READ localPort WRITE setLocalPort NOTIFY localPortChanged)
    Q_PROPERTY(QString receiveBuffer READ receiveBuffer NOTIFY receiveBufferChanged)
    QML_ELEMENT

public:
    explicit UdpConnection(QObject *parent = nullptr);

    QString targetIp() const { return m_targetIp; }
    void setTargetIp(const QString &ip);
    int targetPort() const { return m_targetPort; }
    void setTargetPort(int port);
    int localPort() const { return m_localPort; }
    void setLocalPort(int port);
    QString receiveBuffer() const { return QString::fromUtf8(m_buffer); }

    bool connected() const override;
    QString statusText() const override;
    QString connectionType() const override { return QStringLiteral("udp"); }

    void connect() override;
    void disconnect() override;

    Q_INVOKABLE bool sendText(const QString &text);
    Q_INVOKABLE bool sendHex(const QString &hex);
    Q_INVOKABLE QString readBuffer();
    Q_INVOKABLE void clearBuffer();

signals:
    void targetIpChanged();
    void targetPortChanged();
    void localPortChanged();
    void receiveBufferChanged();
    void datagramReceived(const QString &text, const QString &sender, int senderPort);
    void operationFailed(const QString &error);

private:
    void setStatusText(const QString &text);
    void setConnected(bool connected);

    QUdpSocket *m_socket{nullptr};
    QString m_targetIp{QStringLiteral("127.0.0.1")};
    int m_targetPort{9001};
    int m_localPort{0};
    QByteArray m_buffer;
    bool m_connected{false};
    QString m_statusText{QStringLiteral("未连接")};
};

#endif // UDPCONNECTION_H
