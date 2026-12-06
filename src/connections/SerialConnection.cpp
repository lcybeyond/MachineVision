// SerialConnection.cpp —— 串口连接实现
// 使用 Qt SerialPort 的 QSerialPort 真实打开串口，支持参数配置、发送与接收。
#include "SerialConnection.h"

#include <QSerialPort>
#include <QString>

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

SerialConnection::SerialConnection(QObject *parent)
    : AbstractConnection(parent)
{
}

QString SerialConnection::port() const { return m_port; }
void SerialConnection::setPort(const QString &port)
{
    // 设置串口端口号（如 COM1、/dev/ttyUSB0），值变化时发出通知
    if (m_port != port) {
        m_port = port;
        emit portChanged();
    }
}

int SerialConnection::baudRate() const { return m_baudRate; }
void SerialConnection::setBaudRate(int rate)
{
    // 设置串口波特率（如 9600、115200），值变化时发出通知
    if (m_baudRate != rate) {
        m_baudRate = rate;
        emit baudRateChanged();
    }
}

int SerialConnection::dataBits() const { return m_dataBits; }
void SerialConnection::setDataBits(int bits)
{
    // 设置数据位（通常为 5、6、7、8），值变化时发出通知
    if (m_dataBits != bits) {
        m_dataBits = bits;
        emit dataBitsChanged();
    }
}

QString SerialConnection::stopBits() const { return m_stopBits; }
void SerialConnection::setStopBits(const QString &bits)
{
    // 设置停止位（如 "1"、"1.5"、"2"），值变化时发出通知
    if (m_stopBits != bits) {
        m_stopBits = bits;
        emit stopBitsChanged();
    }
}

QString SerialConnection::parity() const { return m_parity; }
void SerialConnection::setParity(const QString &parity)
{
    // 设置校验位（如 None、Even、Odd），值变化时发出通知
    if (m_parity != parity) {
        m_parity = parity;
        emit parityChanged();
    }
}

bool SerialConnection::connected() const { return m_connected; }
QString SerialConnection::statusText() const { return m_statusText; }
QString SerialConnection::connectionType() const { return QStringLiteral("serial"); }

void SerialConnection::ensureSerialPort()
{
    if (m_serial)
        return;

    m_serial = new QSerialPort(this);

    QObject::connect(m_serial, &QSerialPort::readyRead, this, [this]() {
        const QByteArray data = m_serial->readAll();
        if (data.isEmpty())
            return;
        emit dataReceived(data);
        m_buffer.append(data);
        m_lineBuffer.append(data);
        int newline = m_lineBuffer.indexOf('\n');
        while (newline >= 0) {
            QByteArray line = m_lineBuffer.left(newline);
            m_lineBuffer.remove(0, newline + 1);
            if (line.endsWith('\r'))
                line.chop(1);
            emit lineReceived(QString::fromUtf8(line));
            newline = m_lineBuffer.indexOf('\n');
        }
        emit receiveBufferChanged();
    });

    // 设备被拔出或通讯失败时，界面必须立刻看到真实状态，而不是继续保持“已连接”。
    QObject::connect(m_serial, &QSerialPort::errorOccurred, this,
                     [this](QSerialPort::SerialPortError error) {
        if (error == QSerialPort::NoError)
            return;
        setStatusText(m_serial->errorString());
        if (error == QSerialPort::ResourceError || error == QSerialPort::PermissionError) {
            setConnected(false);
            if (m_serial->isOpen())
                m_serial->close();
        }
        reportFailure(m_statusText);
    });
}

void SerialConnection::connect()
{
    ensureSerialPort();

    if (m_serial->isOpen()) {
        setConnected(true);
        setStatusText(QStringLiteral("已连接"));
        return;
    }

    m_serial->setPortName(m_port);
    m_serial->setBaudRate(m_baudRate);
    m_serial->setDataBits(toDataBits(m_dataBits));
    m_serial->setStopBits(toStopBits(m_stopBits));
    m_serial->setParity(toParity(m_parity));
    m_serial->setFlowControl(QSerialPort::NoFlowControl);

    if (!m_serial->open(QIODevice::ReadWrite)) {
        setConnected(false);
        setStatusText(m_serial->errorString().isEmpty()
                          ? QStringLiteral("串口打开失败")
                          : m_serial->errorString());
        reportFailure(m_statusText);
        return;
    }

    m_lastFailure.clear();
    setConnected(true);
    setStatusText(QStringLiteral("已连接"));
}

void SerialConnection::disconnect()
{
    if (m_serial && m_serial->isOpen())
        m_serial->close();
    setConnected(false);
    setStatusText(QStringLiteral("未连接"));
}

int SerialConnection::write(const QString &data)
{
    if (!m_serial || !m_serial->isOpen()) {
        const QString error = QStringLiteral("串口未打开，无法发送数据");
        setStatusText(error);
        reportFailure(error);
        return -1;
    }

    const QByteArray payload = data.toUtf8();
    const qint64 written = m_serial->write(payload);
    if (written < 0) {
        setStatusText(m_serial->errorString());
        reportFailure(m_statusText);
        return -1;
    }

    m_serial->flush();
    return static_cast<int>(written);
}

QString SerialConnection::receiveBuffer() const
{
    return QString::fromUtf8(m_buffer);
}

int SerialConnection::sendLine(const QString &text)
{
    return write(text + QLatin1Char('\n'));
}

int SerialConnection::sendHex(const QString &hex)
{
    if (!m_serial || !m_serial->isOpen()) {
        const QString error = QStringLiteral("串口未打开，无法发送数据");
        setStatusText(error);
        reportFailure(error);
        return -1;
    }
    const QByteArray payload = QByteArray::fromHex(
        hex.simplified().remove(QLatin1Char(' ')).toLatin1());
    const qint64 written = m_serial->write(payload);
    if (written < 0)
        return -1;
    m_serial->flush();
    return static_cast<int>(written);
}

QString SerialConnection::readBuffer()
{
    const QString text = QString::fromUtf8(m_buffer);
    m_buffer.clear();
    emit receiveBufferChanged();
    return text;
}

void SerialConnection::clearBuffer()
{
    m_buffer.clear();
    emit receiveBufferChanged();
}

void SerialConnection::setConnected(bool c)
{
    // 设置连接状态（已连接/未连接），值变化时发出通知
    if (m_connected != c) {
        m_connected = c;
        emit connectedChanged();
    }
}

void SerialConnection::setStatusText(const QString &text)
{
    // 设置状态文本信息，值变化时发出通知
    if (m_statusText != text) {
        m_statusText = text;
        emit statusTextChanged();
    }
}

void SerialConnection::reportFailure(const QString &error)
{
    if (error == m_lastFailure)
        return;
    m_lastFailure = error;
    emit operationFailed(error);
}
