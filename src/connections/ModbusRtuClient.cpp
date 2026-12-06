// ModbusRtuClient.cpp —— Modbus RTU 客户端：只配置串口参数
#include "ModbusRtuClient.h"

#include <QModbusRtuSerialClient>
#include <QSerialPort>

namespace {

QSerialPort::DataBits toDataBits(int bits)
{
    switch (bits) {
    case 5: return QSerialPort::Data5;
    case 6: return QSerialPort::Data6;
    case 7: return QSerialPort::Data7;
    default: return QSerialPort::Data8;
    }
}

QSerialPort::StopBits toStopBits(const QString &bits)
{
    if (bits == QLatin1String("1.5"))
        return QSerialPort::OneAndHalfStop;
    if (bits == QLatin1String("2"))
        return QSerialPort::TwoStop;
    return QSerialPort::OneStop;
}

QSerialPort::Parity toParity(const QString &parity)
{
    if (parity.compare(QLatin1String("Even"), Qt::CaseInsensitive) == 0)
        return QSerialPort::EvenParity;
    if (parity.compare(QLatin1String("Odd"), Qt::CaseInsensitive) == 0)
        return QSerialPort::OddParity;
    if (parity.compare(QLatin1String("Mark"), Qt::CaseInsensitive) == 0)
        return QSerialPort::MarkParity;
    if (parity.compare(QLatin1String("Space"), Qt::CaseInsensitive) == 0)
        return QSerialPort::SpaceParity;
    return QSerialPort::NoParity;
}

} // namespace

ModbusRtuClient::ModbusRtuClient(QObject *parent)
    : ModbusClientBase(parent)
{
    setDevice(new QModbusRtuSerialClient(this));
}

void ModbusRtuClient::setPort(const QString &port)
{
    if (m_port != port) {
        m_port = port;
        emit portChanged();
    }
}

void ModbusRtuClient::setBaudRate(int rate)
{
    if (m_baudRate != rate) {
        m_baudRate = rate;
        emit baudRateChanged();
    }
}

void ModbusRtuClient::setDataBits(int bits)
{
    if (m_dataBits != bits) {
        m_dataBits = bits;
        emit dataBitsChanged();
    }
}

void ModbusRtuClient::setStopBits(const QString &bits)
{
    if (m_stopBits != bits) {
        m_stopBits = bits;
        emit stopBitsChanged();
    }
}

void ModbusRtuClient::setParity(const QString &parity)
{
    if (m_parity != parity) {
        m_parity = parity;
        emit parityChanged();
    }
}

void ModbusRtuClient::applyConnectionParameters()
{
    auto *rtuDevice = qobject_cast<QModbusRtuSerialClient *>(device());
    if (!rtuDevice)
        return;
    rtuDevice->setConnectionParameter(QModbusDevice::SerialPortNameParameter, m_port);
    rtuDevice->setConnectionParameter(QModbusDevice::SerialBaudRateParameter, m_baudRate);
    rtuDevice->setConnectionParameter(QModbusDevice::SerialDataBitsParameter,
                                      static_cast<int>(toDataBits(m_dataBits)));
    rtuDevice->setConnectionParameter(QModbusDevice::SerialStopBitsParameter,
                                      static_cast<int>(toStopBits(m_stopBits)));
    rtuDevice->setConnectionParameter(QModbusDevice::SerialParityParameter,
                                      static_cast<int>(toParity(m_parity)));
}
