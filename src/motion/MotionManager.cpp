#include "MotionManager.h"

#include <cmath>

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QModbusDataUnit>
#include <QModbusReply>
#include <QModbusTcpClient>
#include <QSaveFile>
#include <QSet>
#include <QStringList>
#include <QTimer>

#include <algorithm>

namespace {
QString baseDirectory()
{
    const QString overridePath = qEnvironmentVariable("MACHINEVISION_BASE_DIR").trimmed();
    if (!overridePath.isEmpty())
        return QDir(overridePath).absolutePath();
    return QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/../../.."));
}

QString motionConfigurationPath()
{
    return baseDirectory() + QStringLiteral("/Motion/motion.json");
}

int boundedTimeout(const QVariantMap &axis, const QString &key, int fallback)
{
    return qBound(100, axis.value(key, fallback).toInt(), 300000);
}

QVariantMap defaultAxis(const QString &id, int index)
{
    return {
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), id + QStringLiteral(" 轴")},
        {QStringLiteral("enabled"), true},
        {QStringLiteral("simulate"), true},
        {QStringLiteral("connectionName"), QString()},
        {QStringLiteral("ip"), QStringLiteral("127.0.0.1")},
        {QStringLiteral("port"), 502},
        {QStringLiteral("slaveId"), 1},
        {QStringLiteral("positionRegister"), 100 + index * 20},
        {QStringLiteral("positionWords"), 2},
        {QStringLiteral("wordOrder"), QStringLiteral("highFirst")},
        {QStringLiteral("positionScale"), 1.0},
        {QStringLiteral("speedRegister"), -1},
        {QStringLiteral("speed"), 0},
        {QStringLiteral("accelerationRegister"), -1},
        {QStringLiteral("acceleration"), 0},
        {QStringLiteral("commandRegister"), 200 + index},
        {QStringLiteral("homeCommand"), 1},
        {QStringLiteral("moveCommand"), 2},
        {QStringLiteral("stopCommand"), 3},
        {QStringLiteral("doneRegister"), 300 + index},
        {QStringLiteral("doneValue"), 1},
        {QStringLiteral("alarmRegister"), -1},
        {QStringLiteral("alarmMask"), 0},
        {QStringLiteral("feedbackRegister"), -1},
        {QStringLiteral("timeoutMs"), 30000},
        {QStringLiteral("settleMs"), 80},
        {QStringLiteral("connectTimeoutMs"), 3000}
    };
}

QVariantList defaultAxes()
{
    // 默认配置对应"最小示例"：单轴取图检测
    return { defaultAxis(QStringLiteral("X"), 0) };
}

// 默认点位：拍照位 / 原点（与 examples/simple-inspect 对应）
QVariantList defaultPoints()
{
    return {
        QVariantMap{{QStringLiteral("id"), QStringLiteral("photo")},
                    {QStringLiteral("name"), QStringLiteral("拍照位")},
                    {QStringLiteral("coordinates"), QVariantMap{
                         {QStringLiteral("X"), 100.0},
                         {QStringLiteral("Y"), 0.0},
                         {QStringLiteral("Z"), 0.0}}}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("home")},
                    {QStringLiteral("name"), QStringLiteral("原点")},
                    {QStringLiteral("coordinates"), QVariantMap{
                         {QStringLiteral("X"), 0.0},
                         {QStringLiteral("Y"), 0.0},
                         {QStringLiteral("Z"), 0.0}}}}
    };
}

QVariantMap normalizeAxisMap(QVariantMap axis, int index)
{
    const QString fallbackId = QStringLiteral("A%1").arg(index + 1);
    QString id = axis.value(QStringLiteral("id")).toString().trimmed().toUpper();
    if (id.isEmpty())
        id = fallbackId;
    QVariantMap defaults = defaultAxis(id, index);
    for (auto it = defaults.constBegin(); it != defaults.constEnd(); ++it) {
        if (!axis.contains(it.key()))
            axis.insert(it.key(), it.value());
    }
    axis.insert(QStringLiteral("id"), id);
    if (axis.value(QStringLiteral("name")).toString().trimmed().isEmpty())
        axis.insert(QStringLiteral("name"), id + QStringLiteral(" 轴"));
    axis.insert(QStringLiteral("positionWords"),
                qBound(1, axis.value(QStringLiteral("positionWords")).toInt(), 2));
    axis.insert(QStringLiteral("timeoutMs"),
                qBound(100, axis.value(QStringLiteral("timeoutMs")).toInt(), 300000));
    axis.insert(QStringLiteral("settleMs"),
                qBound(0, axis.value(QStringLiteral("settleMs")).toInt(), 10000));
    if (axis.value(QStringLiteral("positionScale")).toDouble() == 0.0)
        axis.insert(QStringLiteral("positionScale"), 1.0);
    return axis;
}

QVariantMap normalizePointMap(QVariantMap point, int index)
{
    QString id = point.value(QStringLiteral("id")).toString().trimmed().toUpper();
    if (id.isEmpty())
        id = QStringLiteral("P%1").arg(index + 1);
    point.insert(QStringLiteral("id"), id);
    if (point.value(QStringLiteral("name")).toString().trimmed().isEmpty())
        point.insert(QStringLiteral("name"), id);
    QVariantMap coordinates = point.value(QStringLiteral("coordinates")).toMap();
    const QStringList keys{QStringLiteral("x"), QStringLiteral("y"),
                           QStringLiteral("z"), QStringLiteral("r")};
    for (const QString &key : keys) {
        if (!coordinates.contains(key.toUpper()) && point.contains(key))
            coordinates.insert(key.toUpper(), point.value(key).toDouble());
        if (!point.contains(key) && coordinates.contains(key.toUpper()))
            point.insert(key, coordinates.value(key.toUpper()).toDouble());
    }
    if (!coordinates.isEmpty())
        point.insert(QStringLiteral("coordinates"), coordinates);
    return point;
}

QString axisId(const QVariantMap &axis)
{
    return axis.value(QStringLiteral("id")).toString().trimmed().toUpper();
}

double coordinateForAxis(const QVariantMap &positions, const QString &id,
                         bool *found)
{
    const QString upper = id.toUpper();
    const QString lower = id.toLower();
    if (positions.contains(upper)) {
        *found = true;
        return positions.value(upper).toDouble();
    }
    if (positions.contains(lower)) {
        *found = true;
        return positions.value(lower).toDouble();
    }
    *found = false;
    return 0.0;
}

QList<quint16> encodePosition(double coordinate, const QVariantMap &axis)
{
    const double scale = axis.value(QStringLiteral("positionScale"), 1.0).toDouble();
    const qint64 scaled = qRound64(coordinate * (scale == 0.0 ? 1.0 : scale));
    const int words = qBound(1, axis.value(QStringLiteral("positionWords"), 2).toInt(), 2);
    const quint32 raw = static_cast<quint32>(static_cast<qint32>(scaled));
    if (words == 1)
        return {static_cast<quint16>(raw & 0xffffu)};
    const bool lowFirst = axis.value(QStringLiteral("wordOrder")).toString()
            == QStringLiteral("lowFirst");
    if (lowFirst)
        return {static_cast<quint16>(raw & 0xffffu),
                static_cast<quint16>((raw >> 16) & 0xffffu)};
    return {static_cast<quint16>((raw >> 16) & 0xffffu),
            static_cast<quint16>(raw & 0xffffu)};
}

double decodePosition(const QVariantList &registers, const QVariantMap &axis)
{
    if (registers.isEmpty())
        return 0.0;
    quint32 raw = registers.first().toUInt() & 0xffffu;
    if (registers.size() > 1) {
        const bool lowFirst = axis.value(QStringLiteral("wordOrder")).toString()
                == QStringLiteral("lowFirst");
        const quint32 second = registers.at(1).toUInt() & 0xffffu;
        raw = lowFirst ? (raw | (second << 16)) : ((raw << 16) | second);
    }
    const qint32 signedRaw = static_cast<qint32>(raw);
    const double scale = axis.value(QStringLiteral("positionScale"), 1.0).toDouble();
    return static_cast<double>(signedRaw) / (scale == 0.0 ? 1.0 : scale);
}

QString duplicateId(const QVariantList &items, const QString &key)
{
    QSet<QString> ids;
    for (const QVariant &value : items) {
        const QString id = value.toMap().value(key).toString().trimmed().toUpper();
        if (id.isEmpty())
            continue;
        if (ids.contains(id))
            return id;
        ids.insert(id);
    }
    return {};
}

}

MotionWorker::MotionWorker(QObject *parent)
    : QObject(parent)
{
}

MotionWorker::~MotionWorker()
{
    cleanupClients();
}

void MotionWorker::requestStop()
{
    m_cancelRequested.store(true, std::memory_order_relaxed);
}

bool MotionWorker::cancellationRequested() const
{
    return m_cancelRequested.load(std::memory_order_relaxed);
}

bool MotionWorker::sleepUnlessCancelled(int milliseconds)
{
    int remaining = qMax(0, milliseconds);
    while (remaining > 0 && !cancellationRequested()) {
        const int step = qMin(remaining, 10);
        QThread::msleep(step);
        remaining -= step;
    }
    return !cancellationRequested();
}

void MotionWorker::startOperation(quint64 requestId, const QString &action,
                                  const QVariant &target, const QVariantList &axes,
                                  const QVariantList &points)
{
    const QVariantMap result = executeBlocking(action, target, axes, points);
    emit operationFinished(requestId, result.value(QStringLiteral("ok")).toBool(),
                           result.value(QStringLiteral("message")).toString(),
                           result.value(QStringLiteral("positions")).toMap());
}

void MotionWorker::startReadPositions(quint64 requestId, const QVariantList &axes)
{
    const QVariantMap result = readPositionsBlocking(axes);
    emit positionsRead(requestId, result.value(QStringLiteral("ok")).toBool(),
                       result.value(QStringLiteral("message")).toString(),
                       result.value(QStringLiteral("positions")).toMap());
}

QVariantMap MotionWorker::executeBlocking(const QString &action, const QVariant &target,
                                          const QVariantList &axes,
                                          const QVariantList &points)
{
    m_cancelRequested.store(false, std::memory_order_relaxed);
    if (action == QStringLiteral("stopAll"))
        return stopAxes(axes, QStringLiteral("全部轴已停止"));
    if (action == QStringLiteral("homeAll") || action == QStringLiteral("homeAxis"))
        return executeHome(action == QStringLiteral("homeAll") ? QVariant() : target, axes);
    if (action == QStringLiteral("movePoint"))
        return executeMovePoint(target, axes, points);
    if (action == QStringLiteral("moveAxes"))
        return executeMoveAxes(target, axes);
    return {{QStringLiteral("ok"), false},
            {QStringLiteral("message"), QStringLiteral("未知运动动作：%1").arg(action)}};
}

QVariantMap MotionWorker::executeHome(const QVariant &target, const QVariantList &axes)
{
    const QString requestedAxis = target.toString().trimmed().toUpper();
    QVariantList selectedAxes;
    QVariantList connectedAxes;
    for (const QVariant &value : axes) {
        const QVariantMap axis = value.toMap();
        if (!axis.value(QStringLiteral("enabled"), true).toBool())
            continue;
        if (!requestedAxis.isEmpty() && axisId(axis) != requestedAxis)
            continue;
        selectedAxes.append(axis);
        if (!axis.value(QStringLiteral("simulate"), false).toBool())
            connectedAxes.append(axis);
    }
    if (selectedAxes.isEmpty())
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("message"), QStringLiteral("没有可回零的轴")}};

    for (const QVariant &value : selectedAxes) {
        const QVariantMap axis = value.toMap();
        if (cancellationRequested())
            return stopAxes(selectedAxes, QStringLiteral("回零已停止"));
        if (axis.value(QStringLiteral("simulate"), false).toBool())
            continue;
        QString error;
        if (!writeAxisRegister(axis, QStringLiteral("speedRegister"),
                               axis.value(QStringLiteral("speed")).toInt(), &error)
                || !writeAxisRegister(axis, QStringLiteral("accelerationRegister"),
                                      axis.value(QStringLiteral("acceleration")).toInt(), &error)
                || !writeAxisRegister(axis, QStringLiteral("commandRegister"),
                                      axis.value(QStringLiteral("homeCommand")).toInt(), &error)) {
            stopAxes(selectedAxes, QString());
            return {{QStringLiteral("ok"), false},
                    {QStringLiteral("message"), QStringLiteral("%1 回零启动失败：%2")
                     .arg(axisId(axis), error)}};
        }
    }

    int settleMs = 0;
    for (const QVariant &value : selectedAxes) {
        const QVariantMap axis = value.toMap();
        settleMs = qMax(settleMs, axis.value(QStringLiteral("settleMs"), 80).toInt());
        if (axis.value(QStringLiteral("simulate"), false).toBool())
            rememberPosition(axisId(axis), 0.0);
    }
    if (!sleepUnlessCancelled(qMax(80, settleMs)))
        return stopAxes(selectedAxes, QStringLiteral("回零已停止"));
    if (!waitForAxes(connectedAxes, 60000))
        return stopAxes(selectedAxes, QStringLiteral("回零等待完成超时或轴报警"));

    QVariantMap positions;
    for (const QVariant &value : selectedAxes) {
        const QVariantMap axis = value.toMap();
        const QString id = axisId(axis);
        if (axis.value(QStringLiteral("simulate"), false).toBool()) {
            positions.insert(id, 0.0);
            continue;
        }
        // 真实轴回零后必须回读反馈寄存器，而不是拿模拟缓存（那里恒为 0）
        QString readError;
        const QVariantMap position = readAxisPosition(axis, &readError);
        if (position.value(QStringLiteral("ok")).toBool())
            positions.insert(id, position.value(QStringLiteral("value")));
        else
            positions.insert(id, m_simulatedPositions.value(id, 0.0));
    }
    return {{QStringLiteral("ok"), true},
            {QStringLiteral("message"), QStringLiteral("轴回零完成")},
            {QStringLiteral("positions"), positions}};
}

QVariantMap MotionWorker::executeMovePoint(const QVariant &target,
                                           const QVariantList &axes,
                                           const QVariantList &points)
{
    const QString pointId = target.toString().trimmed().toUpper();
    QVariantMap point;
    for (const QVariant &value : points) {
        const QVariantMap item = value.toMap();
        if (item.value(QStringLiteral("id")).toString().toUpper() == pointId) {
            point = item;
            break;
        }
    }
    if (point.isEmpty())
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("message"), QStringLiteral("点位不存在：%1").arg(pointId)}};

    QVariantMap coordinates = point.value(QStringLiteral("coordinates")).toMap();
    if (coordinates.isEmpty()) {
        const QStringList keys{QStringLiteral("x"), QStringLiteral("y"),
                               QStringLiteral("z"), QStringLiteral("r")};
        for (const QString &key : keys) {
            if (point.contains(key))
                coordinates.insert(key.toUpper(), point.value(key));
        }
    }
    return executeMoveAxes(coordinates, axes);
}

QVariantMap MotionWorker::executeMoveAxes(const QVariant &target,
                                          const QVariantList &axes)
{
    const QVariantMap coordinates = target.toMap();
    if (coordinates.isEmpty())
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("message"), QStringLiteral("没有目标坐标")}};

    QVariantList movedAxes;
    QVariantList connectedAxes;
    QVariantMap positions;
    for (const QVariant &value : axes) {
        const QVariantMap axis = value.toMap();
        if (!axis.value(QStringLiteral("enabled"), true).toBool())
            continue;
        bool found = false;
        const double coordinate = coordinateForAxis(coordinates, axisId(axis), &found);
        if (!found)
            continue;
        movedAxes.append(axis);
        positions.insert(axisId(axis), coordinate);
        if (!axis.value(QStringLiteral("simulate"), false).toBool())
            connectedAxes.append(axis);
    }
    if (movedAxes.isEmpty())
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("message"), QStringLiteral("点位坐标没有匹配任何已启用轴")}};

    for (const QVariant &value : movedAxes) {
        const QVariantMap axis = value.toMap();
        if (cancellationRequested())
            return stopAxes(movedAxes, QStringLiteral("运动已停止"));
        bool found = false;
        const double coordinate = coordinateForAxis(coordinates, axisId(axis), &found);
        if (axis.value(QStringLiteral("simulate"), false).toBool()) {
            rememberPosition(axisId(axis), coordinate);
            continue;
        }
        QString error;
        if (!writeAxisRegister(axis, QStringLiteral("speedRegister"),
                               axis.value(QStringLiteral("speed")).toInt(), &error)
                || !writeAxisRegister(axis, QStringLiteral("accelerationRegister"),
                                      axis.value(QStringLiteral("acceleration")).toInt(), &error)
                || !writeAxisPosition(axis, coordinate, &error)
                || !writeAxisRegister(axis, QStringLiteral("commandRegister"),
                                      axis.value(QStringLiteral("moveCommand")).toInt(), &error)) {
            stopAxes(movedAxes, QString());
            return {{QStringLiteral("ok"), false},
                    {QStringLiteral("message"), QStringLiteral("%1 轴运动启动失败：%2")
                     .arg(axisId(axis), error)}};
        }
    }

    int settleMs = 0;
    for (const QVariant &value : movedAxes)
        settleMs = qMax(settleMs, value.toMap().value(QStringLiteral("settleMs")).toInt());
    if (!sleepUnlessCancelled(qMax(80, settleMs)))
        return stopAxes(movedAxes, QStringLiteral("运动已停止"));
    if (!waitForAxes(connectedAxes, 30000))
        return stopAxes(movedAxes, QStringLiteral("运动等待完成超时或轴报警"));
    if (cancellationRequested())
        return stopAxes(movedAxes, QStringLiteral("运动已停止"));

    return {{QStringLiteral("ok"), true},
            {QStringLiteral("message"), QStringLiteral("已到达目标点位")},
            {QStringLiteral("positions"), positions}};
}

QVariantMap MotionWorker::stopAxes(const QVariantList &axes, const QString &message)
{
    QStringList errors;
    for (const QVariant &value : axes) {
        const QVariantMap axis = value.toMap();
        if (!axis.value(QStringLiteral("enabled"), true).toBool()
                || axis.value(QStringLiteral("simulate"), false).toBool())
            continue;
        QString error;
        if (!writeAxisRegister(axis, QStringLiteral("commandRegister"),
                               axis.value(QStringLiteral("stopCommand")).toInt(), &error))
            errors.append(axisId(axis) + QStringLiteral(":") + error);
    }
    return {{QStringLiteral("ok"), false},
            {QStringLiteral("message"), message.isEmpty()
             ? QStringLiteral("轴已停止") : message},
            {QStringLiteral("stopErrors"), errors}};
}

bool MotionWorker::writeAxisPosition(const QVariantMap &axis, double value,
                                     QString *error)
{
    const int address = axis.value(QStringLiteral("positionRegister"), -1).toInt();
    if (address < 0) {
        if (error)
            *error = QStringLiteral("未配置目标位置寄存器");
        return false;
    }
    QVariantList registers;
    for (quint16 word : encodePosition(value, axis))
        registers.append(static_cast<int>(word));
    return writeHoldingRegisters(axis, address, registers, error);
}

bool MotionWorker::writeAxisRegister(const QVariantMap &axis, const QString &registerKey,
                                     int value, QString *error)
{
    const int address = axis.value(registerKey, -1).toInt();
    if (address < 0)
        return true;
    return writeHoldingRegisters(axis, address, {value}, error);
}

bool MotionWorker::waitForAxes(const QVariantList &axes, int timeoutMs)
{
    for (const QVariant &value : axes) {
        const QVariantMap axis = value.toMap();
        if (!waitForDone(axis, qMin(timeoutMs,
                                    boundedTimeout(axis, QStringLiteral("timeoutMs"), timeoutMs)),
                         nullptr))
            return false;
    }
    return true;
}

bool MotionWorker::waitForDone(const QVariantMap &axis, int timeoutMs, QString *error)
{
    const int doneAddress = axis.value(QStringLiteral("doneRegister"), -1).toInt();
    if (doneAddress < 0)
        return true;
    const int expected = axis.value(QStringLiteral("doneValue"), 1).toInt();
    const int alarmAddress = axis.value(QStringLiteral("alarmRegister"), -1).toInt();
    const int alarmMask = axis.value(QStringLiteral("alarmMask"), 0).toInt();
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (cancellationRequested()) {
            if (error)
                *error = QStringLiteral("操作已取消");
            return false;
        }
        QString readError;
        const QVariantList done = readHoldingRegisters(axis, doneAddress, 1, &readError);
        if (done.isEmpty()) {
            if (error)
                *error = readError;
            return false;
        }
        if (done.first().toInt() == expected)
            return true;
        if (alarmAddress >= 0 && alarmMask != 0) {
            const QVariantList alarm = readHoldingRegisters(axis, alarmAddress, 1, &readError);
            if (!alarm.isEmpty() && (alarm.first().toInt() & alarmMask) != 0) {
                if (error)
                    *error = QStringLiteral("%1 轴报警").arg(axisId(axis));
                return false;
            }
        }
        if (!sleepUnlessCancelled(50))
            return false;
    }
    if (error)
        *error = QStringLiteral("%1 轴等待完成超时").arg(axisId(axis));
    return false;
}

QVariantMap MotionWorker::readPositionsBlocking(const QVariantList &axes)
{
    m_cancelRequested.store(false, std::memory_order_relaxed);
    QVariantMap positions;
    QStringList errors;
    for (const QVariant &value : axes) {
        const QVariantMap axis = value.toMap();
        if (!axis.value(QStringLiteral("enabled"), true).toBool())
            continue;
        if (axis.value(QStringLiteral("simulate"), false).toBool()) {
            positions.insert(axisId(axis), m_simulatedPositions.value(axisId(axis), 0.0));
            continue;
        }
        QString error;
        const QVariantMap position = readAxisPosition(axis, &error);
        if (position.value(QStringLiteral("ok")).toBool())
            positions.insert(axisId(axis), position.value(QStringLiteral("value")));
        else
            errors.append(axisId(axis) + QStringLiteral(": ") + error);
    }
    return {{QStringLiteral("ok"), errors.isEmpty()},
            {QStringLiteral("message"), errors.isEmpty()
             ? QStringLiteral("当前位置读取完成") : errors.join(QStringLiteral("; "))},
            {QStringLiteral("positions"), positions}};
}

QVariantMap MotionWorker::readAxisPosition(const QVariantMap &axis, QString *error)
{
    const int address = axis.value(QStringLiteral("feedbackRegister"), -1).toInt();
    if (address < 0) {
        if (error)
            *error = QStringLiteral("未配置反馈位置寄存器");
        return {{QStringLiteral("ok"), false}};
    }
    const int words = qBound(1, axis.value(QStringLiteral("positionWords"), 2).toInt(), 2);
    const QVariantList registers = readHoldingRegisters(axis, address, words, error);
    if (registers.isEmpty())
        return {{QStringLiteral("ok"), false}};
    return {{QStringLiteral("ok"), true}, {QStringLiteral("value"), decodePosition(registers, axis)}};
}

QModbusClient *MotionWorker::clientForAxis(const QVariantMap &axis, QString *error)
{
    const QString connectionName = axis.value(QStringLiteral("connectionName")).toString();
    const QString ip = axis.value(QStringLiteral("ip")).toString();
    const int port = axis.value(QStringLiteral("port")).toInt();
    if (connectionName.isEmpty() || ip.isEmpty() || port <= 0) {
        if (error)
            *error = QStringLiteral("未配置 Modbus TCP 连接");
        return nullptr;
    }
    const QString key = QStringLiteral("%1|%2|%3").arg(connectionName, ip,
                                                      QString::number(port));
    QModbusClient *client = m_clients.value(key);
    if (!client) {
        auto *tcp = new QModbusTcpClient(this);
        tcp->setConnectionParameter(QModbusDevice::NetworkAddressParameter, ip);
        tcp->setConnectionParameter(QModbusDevice::NetworkPortParameter, port);
        tcp->setTimeout(1500);
        tcp->setNumberOfRetries(1);
        client = tcp;
        m_clients.insert(key, client);
    }
    if (client->state() == QModbusDevice::ConnectedState)
        return client;
    if (client->state() == QModbusDevice::ConnectingState)
        return client;

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    const int timeout = boundedTimeout(axis, QStringLiteral("connectTimeoutMs"), 3000);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    const auto stateConnection = QObject::connect(client, &QModbusClient::stateChanged,
                                                  &loop, [&](QModbusDevice::State state) {
        if (state == QModbusDevice::ConnectedState)
            loop.quit();
    });
    timer.start(timeout);
    client->connectDevice();
    if (client->state() != QModbusDevice::ConnectedState)
        loop.exec();
    QObject::disconnect(stateConnection);
    if (client->state() != QModbusDevice::ConnectedState) {
        if (error)
            *error = client->errorString().isEmpty()
                    ? QStringLiteral("Modbus TCP 连接超时") : client->errorString();
        return nullptr;
    }
    return client;
}

QVariantList MotionWorker::readHoldingRegisters(const QVariantMap &axis, int address,
                                                int count, QString *error)
{
    QModbusClient *client = clientForAxis(axis, error);
    if (!client)
        return {};
    const int slaveId = qBound(0, axis.value(QStringLiteral("slaveId"), 1).toInt(), 255);
    QModbusDataUnit unit(QModbusDataUnit::HoldingRegisters, address,
                         static_cast<quint16>(qBound(1, count, 125)));
    QModbusReply *reply = client->sendReadRequest(unit, slaveId);
    if (!reply) {
        if (error)
            *error = client->errorString();
        return {};
    }
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(reply, &QModbusReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(2500);
    if (!reply->isFinished())
        loop.exec();
    if (!reply->isFinished()) {
        reply->deleteLater();
        if (error)
            *error = QStringLiteral("寄存器读取超时");
        return {};
    }
    if (reply->error() != QModbusDevice::NoError) {
        if (error)
            *error = reply->errorString();
        reply->deleteLater();
        return {};
    }
    const QModbusDataUnit result = reply->result();
    QVariantList values;
    for (int i = 0; i < result.valueCount(); ++i)
        values.append(static_cast<int>(result.value(i)));
    reply->deleteLater();
    return values;
}

bool MotionWorker::writeHoldingRegisters(const QVariantMap &axis, int address,
                                         const QVariantList &values, QString *error)
{
    if (values.isEmpty() || values.size() > 123) {
        if (error)
            *error = QStringLiteral("寄存器写入数量无效");
        return false;
    }
    QModbusClient *client = clientForAxis(axis, error);
    if (!client)
        return false;
    QModbusDataUnit unit(QModbusDataUnit::HoldingRegisters, address,
                         static_cast<quint16>(values.size()));
    for (int i = 0; i < values.size(); ++i)
        unit.setValue(i, static_cast<quint16>(values.at(i).toInt()));
    const int slaveId = qBound(0, axis.value(QStringLiteral("slaveId"), 1).toInt(), 255);
    QModbusReply *reply = client->sendWriteRequest(unit, slaveId);
    if (!reply) {
        if (error)
            *error = client->errorString();
        return false;
    }
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(reply, &QModbusReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(2500);
    if (!reply->isFinished())
        loop.exec();
    if (!reply->isFinished()) {
        reply->deleteLater();
        if (error)
            *error = QStringLiteral("寄存器写入超时");
        return false;
    }
    const bool ok = reply->error() == QModbusDevice::NoError;
    if (!ok && error)
        *error = reply->errorString();
    reply->deleteLater();
    return ok;
}

void MotionWorker::rememberPosition(const QString &axisId, double value)
{
    m_simulatedPositions.insert(axisId, value);
}

void MotionWorker::cleanupClients()
{
    for (QModbusClient *client : std::as_const(m_clients)) {
        client->disconnectDevice();
        delete client;
    }
    m_clients.clear();
}

MotionManager::MotionManager(QObject *parent)
    : QObject(parent)
    , m_worker(new MotionWorker)
{
    m_worker->moveToThread(&m_workerThread);
    connect(&m_workerThread, &QThread::finished, m_worker, &QObject::deleteLater);
    connectWorker();
    m_workerThread.setObjectName(QStringLiteral("MachineVisionMotion"));
    m_workerThread.start();
    ensureDefaults();
    loadConfiguration();
}

MotionManager::~MotionManager()
{
    if (!m_worker)
        return;
    m_worker->requestStop();
    m_workerThread.quit();
    m_workerThread.wait(3000);
    m_worker = nullptr;
}

QString MotionManager::configurationPath() const
{
    return motionConfigurationPath();
}

QObject *MotionManager::workerObject() const
{
    return m_worker;
}

void MotionManager::setConnectionManager(QObject *manager)
{
    if (m_connectionManager == manager)
        return;
    m_connectionManager = manager;
    refreshExecutionSnapshot();
    emit connectionManagerChanged();
}

void MotionManager::connectWorker()
{
    connect(m_worker, &MotionWorker::operationFinished, this,
            [this](quint64 requestId, bool ok, const QString &message,
                   const QVariantMap &positions) {
        if (requestId == 0 || requestId != m_activeRequestId)
            return;
        m_activeRequestId = 0;
        setBusy(false);
        setStatusText(message);
        if (!ok)
            setLastError(message);
        else
            setLastError(QString());
        setCurrentPositions(positions);
        m_operationActive.store(false, std::memory_order_relaxed);
        emit operationFinished(m_activeAction, m_activeTarget.toString(), ok, message);
        m_activeAction.clear();
        m_activeTarget.clear();
    }, Qt::QueuedConnection);
    connect(m_worker, &MotionWorker::positionsRead, this,
            [this](quint64 requestId, bool ok, const QString &message,
                   const QVariantMap &positions) {
        if (requestId != 0 && requestId != m_activeRequestId)
            return;
        m_activeRequestId = 0;
        setBusy(false);
        setStatusText(message);
        if (!ok)
            setLastError(message);
        else
            setLastError(QString());
        setCurrentPositions(positions);
        m_activeAction.clear();
        m_activeTarget.clear();
        m_operationActive.store(false, std::memory_order_relaxed);
        emit positionsRead(ok, message, positions);
    }, Qt::QueuedConnection);
}

void MotionManager::ensureDefaults()
{
    if (m_axes.isEmpty())
        m_axes = defaultAxes();
    if (m_points.isEmpty())
        m_points = defaultPoints();
}

bool MotionManager::loadConfiguration()
{
    QFile file(configurationPath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        ensureDefaults();
        refreshExecutionSnapshot();
        emit configurationChanged();
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        setLastError(QStringLiteral("运动配置解析失败：%1").arg(parseError.errorString()));
        ensureDefaults();
        refreshExecutionSnapshot();
        emit configurationChanged();
        return false;
    }
    const QJsonObject root = document.object();
    m_axes = normalizeAxes(root.value(QStringLiteral("axes")).toArray().toVariantList());
    m_points = normalizePoints(root.value(QStringLiteral("points")).toArray().toVariantList());
    ensureDefaults();
    refreshExecutionSnapshot();
    setLastError(QString());
    emit configurationChanged();
    return true;
}

QVariantList MotionManager::validateConfiguration(const QVariantList &axes,
                                                    const QVariantList &points) const
{
    const QVariantList normalizedAxes = normalizeAxes(axes);
    const QVariantList normalizedPoints = normalizePoints(points);

    QVariantList issues;
    const auto addIssue = [&issues](const QString &text, bool blocking) {
        issues.append(QVariantMap{{QStringLiteral("text"), text},
                                  {QStringLiteral("blocking"), blocking}});
    };

    const QString duplicateAxis = duplicateId(normalizedAxes, QStringLiteral("id"));
    if (!duplicateAxis.isEmpty())
        addIssue(QStringLiteral("轴 ID 重复：%1").arg(duplicateAxis), true);
    const QString duplicatePoint = duplicateId(normalizedPoints, QStringLiteral("id"));
    if (!duplicatePoint.isEmpty())
        addIssue(QStringLiteral("点位 ID 重复：%1").arg(duplicatePoint), true);

    // -1 表示该寄存器未使用；其余必须是合法的 16 位 Modbus 地址
    const QStringList registerKeys{
        QStringLiteral("positionRegister"), QStringLiteral("speedRegister"),
        QStringLiteral("accelerationRegister"), QStringLiteral("commandRegister"),
        QStringLiteral("doneRegister"), QStringLiteral("alarmRegister"),
        QStringLiteral("feedbackRegister")
    };
    for (const QVariant &value : normalizedAxes) {
        const QVariantMap axis = value.toMap();
        const QString axisId = axis.value(QStringLiteral("id")).toString();
        for (const QString &key : registerKeys) {
            const int address = axis.value(key, -1).toInt();
            if (address < -1 || address > 65535)
                addIssue(QStringLiteral("轴 %1 的 %2 地址必须在 0-65535 之间（-1 表示未使用）")
                             .arg(axisId, key), true);
        }
        if (axis.value(QStringLiteral("simulate"), false).toBool())
            continue;
        if (axis.value(QStringLiteral("positionRegister"), -1).toInt() < 0)
            addIssue(QStringLiteral("轴 %1 未配置目标位置寄存器").arg(axisId), true);
        if (axis.value(QStringLiteral("commandRegister"), -1).toInt() < 0)
            addIssue(QStringLiteral("轴 %1 未配置命令寄存器").arg(axisId), true);
    }

    const QStringList coordinateKeys{QStringLiteral("X"), QStringLiteral("Y"),
                                     QStringLiteral("Z"), QStringLiteral("R")};
    for (const QVariant &value : normalizedPoints) {
        const QVariantMap point = value.toMap();
        const QString pointId = point.value(QStringLiteral("id")).toString();
        const QVariantMap coordinates = point.value(QStringLiteral("coordinates")).toMap();
        for (const QString &key : coordinateKeys) {
            if (!coordinates.contains(key))
                continue;
            const double coordinate = coordinates.value(key).toDouble();
            if (!std::isfinite(coordinate))
                addIssue(QStringLiteral("点位 %1 的 %2 坐标不是有效数字")
                             .arg(pointId, key), true);
        }
    }

    return issues;
}

bool MotionManager::saveConfiguration(const QVariantList &axes,
                                      const QVariantList &points)
{
    const QVariantList issues = validateConfiguration(axes, points);
    QStringList blocking;
    for (const QVariant &value : issues) {
        const QVariantMap issue = value.toMap();
        if (issue.value(QStringLiteral("blocking")).toBool())
            blocking << issue.value(QStringLiteral("text")).toString();
    }
    if (!blocking.isEmpty()) {
        setLastError(blocking.first());
        setStatusText(QStringLiteral("配置未保存：%1").arg(blocking.size()));
        return false;
    }

    const QVariantList normalizedAxes = normalizeAxes(axes);
    const QVariantList normalizedPoints = normalizePoints(points);
    if (!writeConfiguration(normalizedAxes, normalizedPoints))
        return false;
    m_axes = normalizedAxes;
    m_points = normalizedPoints;
    refreshExecutionSnapshot();
    setStatusText(QStringLiteral("轴和点位配置已保存"));
    setLastError(QString());
    emit configurationChanged();
    return true;
}

QVariantList MotionManager::normalizeAxes(const QVariantList &axes) const
{
    QVariantList result;
    for (int i = 0; i < axes.size(); ++i)
        result.append(normalizeAxisMap(axes.at(i).toMap(), i));
    return result.isEmpty() ? defaultAxes() : result;
}

QVariantList MotionManager::normalizePoints(const QVariantList &points) const
{
    QVariantList result;
    for (int i = 0; i < points.size(); ++i)
        result.append(normalizePointMap(points.at(i).toMap(), i));
    return result;
}

bool MotionManager::writeConfiguration(const QVariantList &axes,
                                       const QVariantList &points)
{
    const QString path = configurationPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        setLastError(QStringLiteral("无法写入运动配置：%1").arg(file.errorString()));
        return false;
    }
    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 1);
    root.insert(QStringLiteral("axes"), QJsonArray::fromVariantList(axes));
    root.insert(QStringLiteral("points"), QJsonArray::fromVariantList(points));
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        setLastError(QStringLiteral("保存运动配置失败：%1").arg(file.errorString()));
        return false;
    }
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

QVariantMap MotionManager::executionConfiguration() const
{
    QVariantList preparedAxes;
    for (const QVariant &value : m_axes) {
        QVariantMap axis = value.toMap();
        if (!axis.value(QStringLiteral("simulate"), false).toBool() && m_connectionManager) {
            QObject *connection = nullptr;
            QMetaObject::invokeMethod(m_connectionManager, "connection", Qt::DirectConnection,
                                      Q_RETURN_ARG(QObject *, connection),
                                      Q_ARG(QString, axis.value(QStringLiteral("connectionName")).toString()));
            if (connection) {
                axis.insert(QStringLiteral("ip"), connection->property("ipAddress"));
                axis.insert(QStringLiteral("port"), connection->property("port"));
                axis.insert(QStringLiteral("slaveId"), connection->property("slaveId"));
            }
        }
        preparedAxes.append(axis);
    }
    QMutexLocker locker(&m_executionSnapshotMutex);
    m_executionAxes = preparedAxes;
    m_executionPoints = m_points;
    return {{QStringLiteral("axes"), m_executionAxes},
            {QStringLiteral("points"), m_executionPoints}};
}

void MotionManager::refreshExecutionSnapshot()
{
    executionConfiguration();
}

bool MotionManager::homeAll()
{
    return startOperation(QStringLiteral("homeAll"), QVariant());
}

bool MotionManager::homeAxis(const QString &axisId)
{
    return startOperation(QStringLiteral("homeAxis"), axisId);
}

bool MotionManager::moveToPoint(const QString &pointId)
{
    return startOperation(QStringLiteral("movePoint"), pointId);
}

bool MotionManager::moveAxes(const QVariantMap &positions)
{
    return startOperation(QStringLiteral("moveAxes"), positions);
}

void MotionManager::stopAll()
{
    requestStopFromAnyThread();
}

void MotionManager::requestStopFromAnyThread()
{
    if (!m_worker)
        return;
    m_worker->requestStop();
    QMetaObject::invokeMethod(this, [this]() {
        setStatusText(QStringLiteral("正在停止所有轴"));
    }, Qt::QueuedConnection);
}

bool MotionManager::readPositions()
{
    bool expected = false;
    if (!m_operationActive.compare_exchange_strong(expected, true))
        return false;
    if (m_busy || !m_worker) {
        m_operationActive.store(false, std::memory_order_relaxed);
        return false;
    }
    const QVariantMap configuration = executionConfiguration();
    m_activeRequestId = ++m_requestSequence;
    m_activeAction = QStringLiteral("readPositions");
    m_activeTarget.clear();
    setBusy(true);
    setStatusText(QStringLiteral("正在读取轴位置"));
    if (!QMetaObject::invokeMethod(
            m_worker, "startReadPositions", Qt::QueuedConnection,
            Q_ARG(quint64, m_activeRequestId),
            Q_ARG(QVariantList, configuration.value(QStringLiteral("axes")).toList()))) {
        m_activeRequestId = 0;
        m_operationActive.store(false, std::memory_order_relaxed);
        setBusy(false);
        setLastError(QStringLiteral("无法启动位置读取"));
        return false;
    }
    return true;
}

bool MotionManager::startOperation(const QString &action, const QVariant &target)
{
    bool expected = false;
    if (!m_operationActive.compare_exchange_strong(expected, true))
        return false;
    if (m_busy || !m_worker) {
        m_operationActive.store(false, std::memory_order_relaxed);
        return false;
    }
    const QVariantMap configuration = executionConfiguration();
    m_activeRequestId = ++m_requestSequence;
    m_activeAction = action;
    m_activeTarget = target;
    setBusy(true);
    setLastError(QString());
    setStatusText(QStringLiteral("正在执行运动动作"));
    if (!QMetaObject::invokeMethod(
            m_worker, "startOperation", Qt::QueuedConnection,
            Q_ARG(quint64, m_activeRequestId),
            Q_ARG(QString, action),
            Q_ARG(QVariant, target),
            Q_ARG(QVariantList, configuration.value(QStringLiteral("axes")).toList()),
            Q_ARG(QVariantList, configuration.value(QStringLiteral("points")).toList()))) {
        m_activeRequestId = 0;
        m_activeAction.clear();
        m_activeTarget.clear();
        m_operationActive.store(false, std::memory_order_relaxed);
        setBusy(false);
        setLastError(QStringLiteral("无法启动运动动作"));
        return false;
    }
    return true;
}

QVariantMap MotionManager::executeSynchronously(const QString &action,
                                                const QVariant &target)
{
    if (!m_worker)
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("message"), QStringLiteral("运动模块未就绪")}};

    bool expected = false;
    if (!m_operationActive.compare_exchange_strong(expected, true)) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("message"), QStringLiteral("运动模块正忙，请等待当前动作完成")}};
    }

    QVariantList axes;
    QVariantList points;
    {
        QMutexLocker locker(&m_executionSnapshotMutex);
        axes = m_executionAxes;
        points = m_executionPoints;
    }
    if (axes.isEmpty()) {
        m_operationActive.store(false, std::memory_order_relaxed);
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("message"), QStringLiteral("没有可执行的运动轴配置")}};
    }

    const QString automaticLabel = action == QStringLiteral("movePoint")
            ? QStringLiteral("自动移动点位：%1").arg(target.toString())
            : QStringLiteral("自动运动：%1").arg(action);
    QMetaObject::invokeMethod(this, [this, automaticLabel]() {
        setBusy(true);
        setStatusText(automaticLabel);
    }, Qt::QueuedConnection);

    QVariantMap result;
    const bool invoked = QMetaObject::invokeMethod(
        m_worker, "executeBlocking", Qt::BlockingQueuedConnection,
        Q_RETURN_ARG(QVariantMap, result), Q_ARG(QString, action),
        Q_ARG(QVariant, target), Q_ARG(QVariantList, axes),
        Q_ARG(QVariantList, points));
    m_operationActive.store(false, std::memory_order_relaxed);
    if (!invoked) {
        QMetaObject::invokeMethod(this, [this]() {
            setBusy(false);
            setStatusText(QStringLiteral("运动工作线程调用失败"));
            setLastError(QStringLiteral("运动工作线程调用失败"));
        }, Qt::QueuedConnection);
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("message"), QStringLiteral("运动工作线程调用失败")}};
    }

    const bool ok = result.value(QStringLiteral("ok")).toBool();
    const QString message = result.value(QStringLiteral("message")).toString();
    const QVariantMap positions = result.value(QStringLiteral("positions")).toMap();
    QMetaObject::invokeMethod(this, [this, ok, message, positions]() {
        setBusy(false);
        setStatusText(message);
        setLastError(ok ? QString() : message);
        if (!positions.isEmpty())
            setCurrentPositions(positions);
    }, Qt::QueuedConnection);
    return result;
}

void MotionManager::setBusy(bool busy)
{
    if (m_busy == busy)
        return;
    m_busy = busy;
    emit busyChanged();
}

void MotionManager::setStatusText(const QString &text)
{
    if (m_statusText == text)
        return;
    m_statusText = text;
    emit statusTextChanged();
}

void MotionManager::setLastError(const QString &message)
{
    if (m_lastError == message)
        return;
    m_lastError = message;
    emit lastErrorChanged();
}

void MotionManager::setCurrentPositions(const QVariantMap &positions)
{
    if (m_currentPositions == positions)
        return;
    m_currentPositions = positions;
    emit currentPositionsChanged();
}
