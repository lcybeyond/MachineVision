// ModbusClientBase.cpp —— Modbus 客户端公共实现
#include "ModbusClientBase.h"

#include <QEventLoop>
#include <QModbusReply>
#include <QTimer>

namespace {

// 同步等待应答：脚本 API 是阻塞语义，使用局部事件循环而不是轮询。
bool waitForReply(QModbusReply *reply, int timeoutMs)
{
    if (!reply)
        return false;
    if (reply->isFinished())
        return true;

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(reply, &QModbusReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(timeoutMs);
    loop.exec();
    return reply->isFinished();
}

} // namespace

ModbusClientBase::ModbusClientBase(QObject *parent)
    : AbstractConnection(parent)
{
}

ModbusClientBase::~ModbusClientBase()
{
    if (m_device)
        m_device->disconnectDevice();
}

void ModbusClientBase::setDevice(QModbusClient *device)
{
    if (m_device == device)
        return;
    m_device = device;
    attachDeviceSignals();
}

void ModbusClientBase::setSlaveId(int id)
{
    if (m_slaveId != id) {
        m_slaveId = id;
        emit slaveIdChanged();
    }
}

void ModbusClientBase::attachDeviceSignals()
{
    if (!m_device)
        return;

    // 底层设备的状态变化是连接成败的唯一事实来源：QML 只读 connected 和
    // statusText，不在点击时假设已经连上。
    QObject::connect(m_device, &QModbusClient::stateChanged, this,
                     [this](QModbusDevice::State state) {
        switch (state) {
        case QModbusDevice::ConnectedState:
            setBusy(false);
            setConnected(true);
            setStatusText(QStringLiteral("已连接"));
            break;
        case QModbusDevice::ConnectingState:
            setBusy(true);
            setConnected(false);
            setStatusText(QStringLiteral("正在连接"));
            break;
        case QModbusDevice::ClosingState:
            setBusy(true);
            setStatusText(QStringLiteral("正在断开"));
            break;
        case QModbusDevice::UnconnectedState:
            setBusy(false);
            setConnected(false);
            if (m_device->error() != QModbusDevice::NoError)
                setStatusText(m_device->errorString());
            else
                setStatusText(QStringLiteral("未连接"));
            break;
        default:
            break;
        }
    });

    QObject::connect(m_device, &QModbusClient::errorOccurred, this,
                     [this](QModbusDevice::Error error) {
        if (error != QModbusDevice::NoError)
            setStatusText(m_device->errorString());
    });
}

void ModbusClientBase::connect()
{
    if (!m_device) {
        setStatusText(QStringLiteral("连接设备未初始化"));
        emit operationFailed(m_statusText);
        return;
    }

    if (m_device->state() == QModbusDevice::ConnectedState) {
        setConnected(true);
        setStatusText(QStringLiteral("已连接"));
        return;
    }
    if (m_device->state() != QModbusDevice::UnconnectedState)
        return; // 连接或断开过程尚未结束，忽略重复请求

    applyConnectionParameters();

    m_device->setTimeout(2000);
    m_device->setNumberOfRetries(1);

    setBusy(true);
    setConnected(false);
    setStatusText(QStringLiteral("正在连接"));

    if (!m_device->connectDevice()) {
        setBusy(false);
        setConnected(false);
        setStatusText(m_device->errorString().isEmpty()
                          ? QStringLiteral("连接失败")
                          : m_device->errorString());
        emit operationFailed(m_statusText);
    }
}

void ModbusClientBase::disconnect()
{
    setConnected(false);

    if (!m_device || m_device->state() == QModbusDevice::UnconnectedState) {
        setBusy(false);
        setStatusText(QStringLiteral("未连接"));
        return;
    }

    setBusy(true);
    setStatusText(QStringLiteral("正在断开"));
    m_device->disconnectDevice();
}

bool ModbusClientBase::readyForIo(QString *error) const
{
    if (!m_device || m_device->state() != QModbusDevice::ConnectedState) {
        *error = QStringLiteral("未连接，无法访问寄存器");
        return false;
    }
    return true;
}

QModbusReply *ModbusClientBase::startRead(int address, int count)
{
    return startRead(QModbusDataUnit::HoldingRegisters, address, count);
}

QModbusReply *ModbusClientBase::startRead(QModbusDataUnit::RegisterType type,
                                          int address, int count)
{
    if (!m_device || address < 0 || count <= 0)
        return nullptr;
    const QModbusDataUnit unit(type, address, static_cast<quint16>(count));
    return m_device->sendReadRequest(unit, m_slaveId);
}

void ModbusClientBase::readUnit(QModbusDataUnit::RegisterType type, int address,
                                int count)
{
    QString error;
    if (!readyForIo(&error)) {
        emit operationFailed(error);
        return;
    }
    if (address < 0 || count <= 0) {
        emit operationFailed(QStringLiteral("地址或数量无效"));
        return;
    }
    QModbusReply *reply = startRead(type, address, count);
    if (!reply) {
        emit operationFailed(m_device->errorString());
        return;
    }
    auto finish = [this, reply, address, type]() {
        if (reply->error() == QModbusDevice::NoError) {
            const QModbusDataUnit values = reply->result();
            QVariantList list;
            list.reserve(values.valueCount());
            for (uint i = 0; i < values.valueCount(); ++i)
                list.append(values.value(i));
            switch (type) {
            case QModbusDataUnit::InputRegisters:
                emit inputRegistersRead(address, list);
                break;
            case QModbusDataUnit::Coils:
                emit coilsRead(address, list);
                break;
            case QModbusDataUnit::DiscreteInputs:
                emit discreteInputsRead(address, list);
                break;
            default:
                emit registersRead(address, list);
                break;
            }
        } else {
            emit operationFailed(reply->errorString());
        }
        reply->deleteLater();
    };
    if (reply->isFinished())
        finish();
    else
        QObject::connect(reply, &QModbusReply::finished, this, finish);
}

void ModbusClientBase::readInputRegisters(int address, int count)
{
    readUnit(QModbusDataUnit::InputRegisters, address, count);
}

void ModbusClientBase::readCoils(int address, int count)
{
    readUnit(QModbusDataUnit::Coils, address, count);
}

void ModbusClientBase::readDiscreteInputs(int address, int count)
{
    readUnit(QModbusDataUnit::DiscreteInputs, address, count);
}

void ModbusClientBase::writeCoils(int address, const QVariantList &values)
{
    QString error;
    if (!readyForIo(&error)) {
        emit operationFailed(error);
        return;
    }
    if (address < 0 || values.isEmpty() || values.size() > 1968) {
        emit operationFailed(QStringLiteral("线圈地址或数量无效"));
        return;
    }
    QModbusDataUnit unit(QModbusDataUnit::Coils, address,
                         static_cast<quint16>(values.size()));
    for (int i = 0; i < values.size(); ++i)
        unit.setValue(i, values.at(i).toBool() ? 1 : 0);
    QModbusReply *reply = m_device->sendWriteRequest(unit, m_slaveId);
    if (!reply) {
        emit operationFailed(m_device->errorString());
        return;
    }
    auto finish = [this, reply, address, values]() {
        if (reply->error() != QModbusDevice::NoError)
            emit operationFailed(reply->errorString());
        else
            for (int i = 0; i < values.size(); ++i)
                emit registerWritten(address + i, values.at(i).toInt());
        reply->deleteLater();
    };
    if (reply->isFinished())
        finish();
    else
        QObject::connect(reply, &QModbusReply::finished, this, finish);
}

void ModbusClientBase::readHoldingRegisters(int address, int count)
{
    QString error;
    if (!readyForIo(&error)) {
        emit operationFailed(error);
        return;
    }
    if (address < 0 || count <= 0) {
        emit operationFailed(QStringLiteral("寄存器地址或数量无效"));
        return;
    }

    QModbusReply *reply = startRead(address, count);
    if (!reply) {
        emit operationFailed(m_device->errorString());
        return;
    }

    auto finish = [this, reply, address]() {
        if (reply->error() == QModbusDevice::NoError) {
            const QModbusDataUnit values = reply->result();
            QVariantList list;
            list.reserve(values.valueCount());
            for (uint i = 0; i < values.valueCount(); ++i)
                list.append(values.value(i));
            emit registersRead(address, list);
        } else {
            emit operationFailed(reply->errorString());
        }
        reply->deleteLater();
    };

    if (reply->isFinished())
        finish();
    else
        QObject::connect(reply, &QModbusReply::finished, this, finish);
}

void ModbusClientBase::writeHoldingRegister(int address, int value)
{
    QString error;
    if (!readyForIo(&error)) {
        emit operationFailed(error);
        return;
    }
    if (address < 0) {
        emit operationFailed(QStringLiteral("寄存器地址无效"));
        return;
    }
    if (value < 0 || value > 0xFFFF) {
        emit operationFailed(QStringLiteral("寄存器值必须在 0-65535 之间"));
        return;
    }

    QModbusDataUnit unit(QModbusDataUnit::HoldingRegisters, address, 1);
    unit.setValue(0, static_cast<quint16>(value));
    QModbusReply *reply = m_device->sendWriteRequest(unit, m_slaveId);
    if (!reply) {
        emit operationFailed(m_device->errorString());
        return;
    }

    auto finish = [this, reply, address, value]() {
        if (reply->error() == QModbusDevice::NoError)
            emit registerWritten(address, value);
        else
            emit operationFailed(reply->errorString());
        reply->deleteLater();
    };

    if (reply->isFinished())
        finish();
    else
        QObject::connect(reply, &QModbusReply::finished, this, finish);
}

QVariant ModbusClientBase::readRegisters(int address, int count)
{
    QVariantList values;
    QString error;
    if (!readyForIo(&error)) {
        emit operationFailed(QStringLiteral("未连接，无法读取寄存器"));
        return values;
    }
    if (address < 0 || count <= 0) {
        emit operationFailed(QStringLiteral("寄存器地址或数量无效"));
        return values;
    }

    QModbusReply *reply = startRead(address, count);
    if (!reply) {
        emit operationFailed(m_device->errorString());
        return values;
    }

    if (!waitForReply(reply, 2000)) {
        emit operationFailed(QStringLiteral("读取寄存器超时"));
        reply->deleteLater();
        return values;
    }

    if (reply->error() != QModbusDevice::NoError) {
        emit operationFailed(reply->errorString());
    } else {
        const QModbusDataUnit result = reply->result();
        values.reserve(result.valueCount());
        for (uint i = 0; i < result.valueCount(); ++i)
            values.append(result.value(i));
    }
    reply->deleteLater();
    return values;
}

void ModbusClientBase::writeRegisters(int address, const QVariantList &values)
{
    QString error;
    if (!readyForIo(&error)) {
        emit operationFailed(QStringLiteral("未连接，无法写入寄存器"));
        return;
    }
    if (address < 0 || values.isEmpty() || values.size() > 123) {
        emit operationFailed(QStringLiteral("寄存器地址或数量无效"));
        return;
    }

    for (const QVariant &value : values) {
        const int raw = value.toInt();
        if (raw < 0 || raw > 0xFFFF) {
            emit operationFailed(QStringLiteral("寄存器值必须在 0-65535 之间"));
            return;
        }
    }

    QModbusDataUnit unit(QModbusDataUnit::HoldingRegisters, address,
                         static_cast<quint16>(values.size()));
    for (int i = 0; i < values.size(); ++i)
        unit.setValue(i, static_cast<quint16>(values.at(i).toInt()));

    QModbusReply *reply = m_device->sendWriteRequest(unit, m_slaveId);
    if (!reply) {
        emit operationFailed(m_device->errorString());
        return;
    }

    if (!waitForReply(reply, 2000)) {
        emit operationFailed(QStringLiteral("写入寄存器超时"));
        reply->deleteLater();
        return;
    }

    if (reply->error() != QModbusDevice::NoError) {
        emit operationFailed(reply->errorString());
    } else {
        for (int i = 0; i < values.size(); ++i)
            emit registerWritten(address + i, values.at(i).toInt());
    }
    reply->deleteLater();
}

void ModbusClientBase::setConnected(bool connected)
{
    if (m_connected != connected) {
        m_connected = connected;
        emit connectedChanged();
    }
}

void ModbusClientBase::setStatusText(const QString &text)
{
    if (m_statusText != text) {
        m_statusText = text;
        emit statusTextChanged();
    }
}

void ModbusClientBase::setBusy(bool busy)
{
    if (m_busy != busy) {
        m_busy = busy;
        emit busyChanged();
    }
}
