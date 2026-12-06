// WebSocketConnection.h
// 通用 WebSocket 客户端：MES/SCADA/机器人 REST/实时消息接口常用。
#ifndef WEBSOCKETCONNECTION_H
#define WEBSOCKETCONNECTION_H

#include "AbstractConnection.h"
#include <QtQml/qqmlregistration.h>
#include <QString>

class QWebSocket;
class QTimer;

class WebSocketConnection : public AbstractConnection
{
    Q_OBJECT
    Q_PROPERTY(QString url READ url WRITE setUrl NOTIFY urlChanged)
    Q_PROPERTY(bool autoReconnect READ autoReconnect WRITE setAutoReconnect
               NOTIFY autoReconnectChanged)
    QML_ELEMENT

public:
    explicit WebSocketConnection(QObject *parent = nullptr);

    QString url() const { return m_url; }
    void setUrl(const QString &url);
    bool autoReconnect() const { return m_autoReconnect; }
    void setAutoReconnect(bool enabled);

    bool connected() const override;
    QString statusText() const override;
    QString connectionType() const override { return QStringLiteral("websocket"); }

    void connect() override;
    void disconnect() override;

    Q_INVOKABLE bool sendText(const QString &text);
    Q_INVOKABLE bool sendHex(const QString &hex);

signals:
    void urlChanged();
    void autoReconnectChanged();
    void textMessageReceived(const QString &message);
    void binaryMessageReceivedHex(const QString &hex);
    void operationFailed(const QString &error);

private:
    void setStatusText(const QString &text);
    void setConnected(bool connected);
    void scheduleReconnect();

    QWebSocket *m_socket{nullptr};
    QTimer *m_reconnectTimer{nullptr};
    QString m_url{QStringLiteral("ws://127.0.0.1:8080")};
    bool m_autoReconnect{false};
    bool m_connected{false};
    bool m_manualDisconnect{false};
    QString m_statusText{QStringLiteral("未连接")};
};

#endif // WEBSOCKETCONNECTION_H
