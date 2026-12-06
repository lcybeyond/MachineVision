// ModbusTcpClient.cpp —— Modbus TCP 客户端：只配置网络参数
#include "ModbusTcpClient.h"

#include <QModbusTcpClient>

ModbusTcpClient::ModbusTcpClient(QObject *parent)
    : ModbusClientBase(parent)
{
    setDevice(new QModbusTcpClient(this));
}

void ModbusTcpClient::setIpAddress(const QString &ip)
{
    if (m_ipAddress != ip) {
        m_ipAddress = ip;
        emit ipAddressChanged();
    }
}

void ModbusTcpClient::setPort(int port)
{
    if (m_port != port) {
        m_port = port;
        emit portChanged();
    }
}

void ModbusTcpClient::applyConnectionParameters()
{
    auto *tcpDevice = qobject_cast<QModbusTcpClient *>(device());
    if (!tcpDevice)
        return;
    tcpDevice->setConnectionParameter(QModbusDevice::NetworkAddressParameter, m_ipAddress);
    tcpDevice->setConnectionParameter(QModbusDevice::NetworkPortParameter, m_port);
}
