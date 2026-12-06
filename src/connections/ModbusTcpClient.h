// ModbusTcpClient.h
// Modbus TCP 客户端：在 ModbusClientBase 之上只负责网络参数。
#ifndef MODBUSTCPCLIENT_H
#define MODBUSTCPCLIENT_H

#include <QtQml/qqmlregistration.h>

#include "ModbusClientBase.h"

class ModbusTcpClient : public ModbusClientBase
{
    Q_OBJECT

    // 目标设备的 IP 地址，默认 127.0.0.1
    Q_PROPERTY(QString ipAddress READ ipAddress WRITE setIpAddress NOTIFY ipAddressChanged)
    // 目标设备的 TCP 端口号，默认 502（Modbus 标准端口）
    Q_PROPERTY(int port READ port WRITE setPort NOTIFY portChanged)

    QML_ELEMENT

public:
    explicit ModbusTcpClient(QObject *parent = nullptr);

    QString ipAddress() const { return m_ipAddress; }
    void setIpAddress(const QString &ip);

    int port() const { return m_port; }
    void setPort(int port);

    QString connectionType() const override { return QStringLiteral("modbusTcp"); }

signals:
    void ipAddressChanged();
    void portChanged();

protected:
    void applyConnectionParameters() override;

private:
    QString m_ipAddress{"127.0.0.1"};
    int m_port{502};
};

#endif // MODBUSTCPCLIENT_H
