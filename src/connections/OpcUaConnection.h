// OpcUaConnection.h
// OPC UA 客户端（open62541，SecurityPolicy None）：读写节点、现代自动化设备标准接口。
#ifndef OPCUACONNECTION_H
#define OPCUACONNECTION_H

#include "AbstractConnection.h"
#include <QtQml/qqmlregistration.h>
#include <QVariant>

class QThread;
class OpcUaWorker;

class OpcUaConnection : public AbstractConnection
{
    Q_OBJECT
    Q_PROPERTY(QString endpoint READ endpoint WRITE setEndpoint NOTIFY endpointChanged)
    Q_PROPERTY(QString username READ username WRITE setUsername NOTIFY usernameChanged)
    Q_PROPERTY(QString password READ password WRITE setPassword NOTIFY passwordChanged)
    QML_ELEMENT

public:
    explicit OpcUaConnection(QObject *parent = nullptr);
    ~OpcUaConnection() override;

    QString endpoint() const { return m_endpoint; }
    void setEndpoint(const QString &endpoint);
    QString username() const { return m_username; }
    void setUsername(const QString &username);
    QString password() const { return m_password; }
    void setPassword(const QString &password);

    bool connected() const override;
    QString statusText() const override;
    QString connectionType() const override { return QStringLiteral("opcua"); }

    void connect() override;
    void disconnect() override;

    // 节点 ID 支持 "ns=2;s=Demo.Var" / "ns=2;i=123" / "i=85"
    Q_INVOKABLE void readNode(const QString &nodeId);
    Q_INVOKABLE void writeNode(const QString &nodeId, const QVariant &value);
    // 同步版本（供状态机脚本等需要返回值的场景使用，内部等待工作线程结果）
    Q_INVOKABLE QVariant readNodeSync(const QString &nodeId, int timeoutMs = 5000);
    Q_INVOKABLE bool writeNodeSync(const QString &nodeId, const QVariant &value,
                                   int timeoutMs = 5000);

signals:
    void endpointChanged();
    void usernameChanged();
    void passwordChanged();
    void nodeValueRead(const QString &nodeId, const QVariant &value);
    void nodeValueWritten(const QString &nodeId);
    void operationFailed(const QString &error);

private:
    void setStatusText(const QString &text);
    void setConnected(bool connected);

    QThread *m_thread{nullptr};
    OpcUaWorker *m_worker{nullptr};
    QString m_endpoint{QStringLiteral("opc.tcp://127.0.0.1:4840")};
    QString m_username;
    QString m_password;
    bool m_connected{false};
    QString m_statusText{QStringLiteral("未连接")};
};

#endif // OPCUACONNECTION_H
