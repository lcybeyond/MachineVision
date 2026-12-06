// TcpConnection.h
// 通用 TCP 客户端：用于条码枪、激光打标机、机器人、视觉传感器等
// 以自定义 ASCII/二进制协议通信的设备（不是 Modbus）。
#ifndef TCPCONNECTION_H
#define TCPCONNECTION_H

#include "AbstractConnection.h"
#include <QtQml/qqmlregistration.h>
#include <QByteArray>
#include <QString>

class QTcpSocket;
class QTimer;

class TcpConnection : public AbstractConnection
{
    Q_OBJECT
    Q_PROPERTY(QString ipAddress READ ipAddress WRITE setIpAddress NOTIFY ipAddressChanged)
    Q_PROPERTY(int port READ port WRITE setPort NOTIFY portChanged)
    Q_PROPERTY(bool autoReconnect READ autoReconnect WRITE setAutoReconnect
               NOTIFY autoReconnectChanged)
    // 收到的未读文本（按 UTF-8 解码），供脚本/界面读取
    Q_PROPERTY(QString receiveBuffer READ receiveBuffer NOTIFY receiveBufferChanged)
    QML_ELEMENT

public:
    explicit TcpConnection(QObject *parent = nullptr);

    QString ipAddress() const { return m_ipAddress; }
    void setIpAddress(const QString &ip);
    int port() const { return m_port; }
    void setPort(int port);
    bool autoReconnect() const { return m_autoReconnect; }
    void setAutoReconnect(bool enabled);

    QString receiveBuffer() const { return QString::fromUtf8(m_buffer); }

    bool connected() const override;
    QString statusText() const override;
    QString connectionType() const override { return QStringLiteral("tcp"); }

    void connect() override;
    void disconnect() override;

    // 发送文本（UTF-8）/文本 + 换行 / 十六进制字节
    Q_INVOKABLE bool sendText(const QString &text);
    Q_INVOKABLE bool sendLine(const QString &text);
    Q_INVOKABLE bool sendHex(const QString &hex);
    // 读取并清空接收缓冲区
    Q_INVOKABLE QString readBuffer();
    Q_INVOKABLE void clearBuffer();

signals:
    void ipAddressChanged();
    void portChanged();
    void autoReconnectChanged();
    void receiveBufferChanged();
    // 收到数据（UTF-8 文本）
    void dataReceived(const QString &text);
    // 收到一行（以 \n 分隔）
    void lineReceived(const QString &line);
    void operationFailed(const QString &error);

private:
    void setStatusText(const QString &text);
    void setConnected(bool connected);
    void scheduleReconnect();
    void processIncoming(const QByteArray &data);

    QTcpSocket *m_socket{nullptr};
    QTimer *m_reconnectTimer{nullptr};
    QString m_ipAddress{QStringLiteral("127.0.0.1")};
    int m_port{9000};
    bool m_autoReconnect{false};
    bool m_connected{false};
    bool m_manualDisconnect{false};
    QByteArray m_buffer;      // 累计收到的原始数据（readBuffer 读取后清空）
    QByteArray m_lineBuffer;  // 行解析用的临时缓存
    QString m_statusText{QStringLiteral("未连接")};
};

#endif // TCPCONNECTION_H
