// MqttConnection.h
// 轻量 MQTT 3.1.1 客户端（TCP，无 TLS）：IIoT/MES 常用的设备数据上报与指令订阅。
#ifndef MQTTCONNECTION_H
#define MQTTCONNECTION_H

#include "AbstractConnection.h"
#include <QtQml/qqmlregistration.h>
#include <QByteArray>

class QTcpSocket;
class QTimer;

class MqttConnection : public AbstractConnection
{
    Q_OBJECT
    Q_PROPERTY(QString host READ host WRITE setHost NOTIFY hostChanged)
    Q_PROPERTY(int port READ port WRITE setPort NOTIFY portChanged)
    Q_PROPERTY(QString clientId READ clientId WRITE setClientId NOTIFY clientIdChanged)
    Q_PROPERTY(QString username READ username WRITE setUsername NOTIFY usernameChanged)
    Q_PROPERTY(QString password READ password WRITE setPassword NOTIFY passwordChanged)
    Q_PROPERTY(int keepAliveSeconds READ keepAliveSeconds WRITE setKeepAliveSeconds
               NOTIFY keepAliveSecondsChanged)
    Q_PROPERTY(bool autoReconnect READ autoReconnect WRITE setAutoReconnect
               NOTIFY autoReconnectChanged)
    QML_ELEMENT

public:
    explicit MqttConnection(QObject *parent = nullptr);

    QString host() const { return m_host; }
    void setHost(const QString &host);
    int port() const { return m_port; }
    void setPort(int port);
    QString clientId() const { return m_clientId; }
    void setClientId(const QString &id);
    QString username() const { return m_username; }
    void setUsername(const QString &username);
    QString password() const { return m_password; }
    void setPassword(const QString &password);
    int keepAliveSeconds() const { return m_keepAliveSeconds; }
    void setKeepAliveSeconds(int seconds);
    bool autoReconnect() const { return m_autoReconnect; }
    void setAutoReconnect(bool enabled);

    bool connected() const override;
    QString statusText() const override;
    QString connectionType() const override { return QStringLiteral("mqtt"); }

    void connect() override;
    void disconnect() override;

    Q_INVOKABLE bool publish(const QString &topic, const QString &payload);
    Q_INVOKABLE bool subscribe(const QString &topic);

signals:
    void hostChanged();
    void portChanged();
    void clientIdChanged();
    void usernameChanged();
    void passwordChanged();
    void keepAliveSecondsChanged();
    void autoReconnectChanged();
    void messageReceived(const QString &topic, const QString &payload);
    void operationFailed(const QString &error);

private:
    void setStatusText(const QString &text);
    void setConnected(bool connected);
    void sendPacket(const QByteArray &body, quint8 fixedHeader);
    void processIncoming();
    void handlePacket(quint8 type, const QByteArray &payload);
    void scheduleReconnect();
    static QByteArray encodeString(const QString &value);
    static QByteArray encodeRemainingLength(int length);

    QTcpSocket *m_socket{nullptr};
    QTimer *m_pingTimer{nullptr};
    QTimer *m_reconnectTimer{nullptr};
    QByteArray m_buffer;
    QString m_host{QStringLiteral("127.0.0.1")};
    int m_port{1883};
    QString m_clientId{QStringLiteral("machinevision")};
    QString m_username;
    QString m_password;
    int m_keepAliveSeconds{60};
    bool m_autoReconnect{false};
    bool m_connected{false};
    bool m_manualDisconnect{false};
    quint16 m_nextPacketId{1};
    QString m_statusText{QStringLiteral("未连接")};
};

#endif // MQTTCONNECTION_H
