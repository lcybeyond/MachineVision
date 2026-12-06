// ModbusClientBase.h
// Modbus 客户端公共实现：连接生命周期、保持寄存器读写、错误上报。
// ModbusTcpClient 与 ModbusRtuClient 只负责创建底层设备并配置各自的连接参数。
#ifndef MODBUSCLIENTBASE_H
#define MODBUSCLIENTBASE_H

#include <QVariantList>
#include <QModbusClient>

#include "AbstractConnection.h"

class QModbusReply;

class ModbusClientBase : public AbstractConnection
{
    Q_OBJECT

    // 连接状态（C++ → QML）
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    // 连接状态的文本描述，如"已连接"或错误信息
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    // 当前是否正在建立或关闭连接，供界面显示进度反馈
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    // Modbus 从站 ID
    Q_PROPERTY(int slaveId READ slaveId WRITE setSlaveId NOTIFY slaveIdChanged)

public:
    explicit ModbusClientBase(QObject *parent = nullptr);
    ~ModbusClientBase() override;

    bool connected() const override { return m_connected; }
    QString statusText() const override { return m_statusText; }
    bool busy() const { return m_busy; }

    int slaveId() const { return m_slaveId; }
    void setSlaveId(int id);

    // 发起连接（异步，结果通过 connected/statusText 反馈）
    void connect() override;
    // 断开连接
    void disconnect() override;

    // 异步读取保持寄存器；完成后发出 registersRead，失败发出 operationFailed
    Q_INVOKABLE void readHoldingRegisters(int address, int count);
    // 异步读取输入寄存器（%IW / 只读模拟量）
    Q_INVOKABLE void readInputRegisters(int address, int count);
    // 异步读取线圈（%QX / 数字量输出）
    Q_INVOKABLE void readCoils(int address, int count);
    // 异步读取离散输入（%IX / 数字量输入）
    Q_INVOKABLE void readDiscreteInputs(int address, int count);
    // 异步写入多个线圈（%QX），失败发出 operationFailed
    Q_INVOKABLE void writeCoils(int address, const QVariantList &values);
    // 异步写入单个保持寄存器；完成后发出 registerWritten
    Q_INVOKABLE void writeHoldingRegister(int address, int value);
    // 同步读取多个保持寄存器，供脚本 readRegs() 阻塞调用；失败返回空列表
    Q_INVOKABLE QVariant readRegisters(int address, int count);
    // 同步写入多个保持寄存器，供脚本 writeRegs() 阻塞调用
    Q_INVOKABLE void writeRegisters(int address, const QVariantList &values);

signals:
    void slaveIdChanged();
    void busyChanged();
    // 读取成功：从 address 开始的寄存器值
    void registersRead(int address, const QVariantList &values);
    void inputRegistersRead(int address, const QVariantList &values);
    void coilsRead(int address, const QVariantList &values);
    void discreteInputsRead(int address, const QVariantList &values);
    // 写入成功
    void registerWritten(int address, int value);
    // 任意读写或连接操作失败
    void operationFailed(const QString &error);

protected:
    // 子类在构造函数里调用，交出底层设备的所有权
    void setDevice(QModbusClient *device);
    // 子类实现：把自身属性写入底层设备的连接参数
    virtual void applyConnectionParameters() = 0;

    QModbusClient *device() const { return m_device; }

private:
    void setConnected(bool connected);
    void setStatusText(const QString &text);
    void setBusy(bool busy);
    void attachDeviceSignals();
    bool readyForIo(QString *error) const;
    QModbusReply *startRead(int address, int count);
    // 按 Modbus 表类型读取；失败返回 nullptr
    QModbusReply *startRead(QModbusDataUnit::RegisterType type, int address, int count);
    void readUnit(QModbusDataUnit::RegisterType type, int address, int count);

    QModbusClient *m_device{nullptr};
    int m_slaveId{1};
    bool m_connected{false};
    bool m_busy{false};
    QString m_statusText{QStringLiteral("未连接")};
};

#endif // MODBUSCLIENTBASE_H
