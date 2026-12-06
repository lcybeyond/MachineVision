// ModbusRtuClient.h
// Modbus RTU 客户端：串口上的 Modbus，寄存器读写与 TCP 完全一致。
// 用于只提供 RS-485/RS-232 的 PLC、伺服和传感器。
#ifndef MODBUSRTUCLIENT_H
#define MODBUSRTUCLIENT_H

#include <QtQml/qqmlregistration.h>

#include "ModbusClientBase.h"

class ModbusRtuClient : public ModbusClientBase
{
    Q_OBJECT

    // 串口端口，如 /dev/cu.usbserial-1420 或 COM3
    Q_PROPERTY(QString port READ port WRITE setPort NOTIFY portChanged)
    Q_PROPERTY(int baudRate READ baudRate WRITE setBaudRate NOTIFY baudRateChanged)
    Q_PROPERTY(int dataBits READ dataBits WRITE setDataBits NOTIFY dataBitsChanged)
    Q_PROPERTY(QString stopBits READ stopBits WRITE setStopBits NOTIFY stopBitsChanged)
    Q_PROPERTY(QString parity READ parity WRITE setParity NOTIFY parityChanged)

    QML_ELEMENT

public:
    explicit ModbusRtuClient(QObject *parent = nullptr);

    QString port() const { return m_port; }
    void setPort(const QString &port);
    int baudRate() const { return m_baudRate; }
    void setBaudRate(int rate);
    int dataBits() const { return m_dataBits; }
    void setDataBits(int bits);
    QString stopBits() const { return m_stopBits; }
    void setStopBits(const QString &bits);
    QString parity() const { return m_parity; }
    void setParity(const QString &parity);

    QString connectionType() const override { return QStringLiteral("modbusRtu"); }

signals:
    void portChanged();
    void baudRateChanged();
    void dataBitsChanged();
    void stopBitsChanged();
    void parityChanged();

protected:
    void applyConnectionParameters() override;

private:
    QString m_port{QStringLiteral("COM1")};
    int m_baudRate{115200};
    int m_dataBits{8};
    QString m_stopBits{QStringLiteral("1")};
    QString m_parity{QStringLiteral("None")};
};

#endif // MODBUSRTUCLIENT_H
