// EtherNetIpConnection.h
// EtherNet/IP（CIP）标签读写客户端：基于 libplctag，支持 Allen-Bradley
// ControlLogix/CompactLogix/PLC5/SLC 等 PLC 的标签读取与写入。
#ifndef ETHERNETIPCONNECTION_H
#define ETHERNETIPCONNECTION_H

#include "AbstractConnection.h"
#include <QVariant>
#include <QtQml/qqmlregistration.h>

class QThread;
class EtherNetIpWorker;

class EtherNetIpConnection : public AbstractConnection
{
    Q_OBJECT
    Q_PROPERTY(QString gateway READ gateway WRITE setGateway NOTIFY gatewayChanged)
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QString plcType READ plcType WRITE setPlcType NOTIFY plcTypeChanged)
    Q_PROPERTY(int timeoutMs READ timeoutMs WRITE setTimeoutMs NOTIFY timeoutMsChanged)
    QML_ELEMENT

public:
    explicit EtherNetIpConnection(QObject *parent = nullptr);
    ~EtherNetIpConnection() override;

    QString gateway() const { return m_gateway; }
    void setGateway(const QString &gateway);
    QString path() const { return m_path; }
    void setPath(const QString &path);
    QString plcType() const { return m_plcType; }
    void setPlcType(const QString &type);
    int timeoutMs() const { return m_timeoutMs; }
    void setTimeoutMs(int ms);

    bool connected() const override;
    QString statusText() const override;
    QString connectionType() const override { return QStringLiteral("ethernetip"); }

    void connect() override;
    void disconnect() override;

    // dataType: auto / int / float / bool / string
    Q_INVOKABLE void readTag(const QString &tagName, const QString &dataType = QStringLiteral("auto"));
    Q_INVOKABLE void writeTag(const QString &tagName, const QVariant &value);
    // 同步版本（供状态机脚本使用）
    Q_INVOKABLE QVariant readTagSync(const QString &tagName,
                                     const QString &dataType = QStringLiteral("auto"),
                                     int timeoutMs = 5000);
    Q_INVOKABLE bool writeTagSync(const QString &tagName, const QVariant &value,
                                  int timeoutMs = 5000);

signals:
    void gatewayChanged();
    void pathChanged();
    void plcTypeChanged();
    void timeoutMsChanged();
    void tagValueRead(const QString &tagName, const QVariant &value);
    void tagValueWritten(const QString &tagName);
    void operationFailed(const QString &error);

private:
    void setStatusText(const QString &text);
    void setConnected(bool connected);

    QThread *m_thread{nullptr};
    EtherNetIpWorker *m_worker{nullptr};
    QString m_gateway{QStringLiteral("192.168.1.10")};
    QString m_path{QStringLiteral("1,0")};
    QString m_plcType{QStringLiteral("ControlLogix")};
    int m_timeoutMs{3000};
    bool m_connected{false};
    QString m_statusText{QStringLiteral("未连接")};
};

#endif // ETHERNETIPCONNECTION_H
