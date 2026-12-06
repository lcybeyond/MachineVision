#include "OpcUaConnection.h"

#include <QEventLoop>
#include <QMetaObject>
#include <QThread>
#include <QTimer>
#include <QVariant>

#include <open62541/client.h>
#include <open62541/client_config_default.h>
#include <open62541/client_highlevel.h>
#include <open62541/nodeids.h>
#include <open62541/types.h>
#include <open62541/types_generated.h>
#include <open62541/util.h>

namespace {

UA_NodeId parseNodeId(const QString &text)
{
    UA_NodeId id = UA_NODEID_NULL;
    QString value = text.trimmed();
    UA_UInt16 ns = 0;
    if (value.startsWith(QLatin1String("ns="))) {
        const int semicolon = value.indexOf(QLatin1Char(';'));
        if (semicolon > 3) {
            ns = UA_UInt16(value.mid(3, semicolon - 3).toUInt());
            value = value.mid(semicolon + 1);
        }
    }
    if (value.startsWith(QLatin1String("i="))) {
        return UA_NODEID_NUMERIC(ns, value.mid(2).toUInt());
    }
    if (value.startsWith(QLatin1String("s="))) {
        const QByteArray name = value.mid(2).toUtf8();
        return UA_NODEID_STRING_ALLOC(ns, name.constData());
    }
    const QByteArray name = value.toUtf8();
    return UA_NODEID_STRING_ALLOC(ns, name.constData());
}

QVariant toVariant(const UA_Variant &value)
{
    if (UA_Variant_hasScalarType(&value, &UA_TYPES[UA_TYPES_BOOLEAN]))
        return QVariant::fromValue(*static_cast<const UA_Boolean *>(value.data));
    if (UA_Variant_hasScalarType(&value, &UA_TYPES[UA_TYPES_SBYTE]))
        return QVariant::fromValue(int(*static_cast<const UA_SByte *>(value.data)));
    if (UA_Variant_hasScalarType(&value, &UA_TYPES[UA_TYPES_BYTE]))
        return QVariant::fromValue(uint(*static_cast<const UA_Byte *>(value.data)));
    if (UA_Variant_hasScalarType(&value, &UA_TYPES[UA_TYPES_INT16]))
        return QVariant::fromValue(int(*static_cast<const UA_Int16 *>(value.data)));
    if (UA_Variant_hasScalarType(&value, &UA_TYPES[UA_TYPES_UINT16]))
        return QVariant::fromValue(uint(*static_cast<const UA_UInt16 *>(value.data)));
    if (UA_Variant_hasScalarType(&value, &UA_TYPES[UA_TYPES_INT32]))
        return QVariant::fromValue(int(*static_cast<const UA_Int32 *>(value.data)));
    if (UA_Variant_hasScalarType(&value, &UA_TYPES[UA_TYPES_UINT32]))
        return QVariant::fromValue(uint(*static_cast<const UA_UInt32 *>(value.data)));
    if (UA_Variant_hasScalarType(&value, &UA_TYPES[UA_TYPES_INT64]))
        return QVariant::fromValue(qint64(*static_cast<const UA_Int64 *>(value.data)));
    if (UA_Variant_hasScalarType(&value, &UA_TYPES[UA_TYPES_UINT64]))
        return QVariant::fromValue(quint64(*static_cast<const UA_UInt64 *>(value.data)));
    if (UA_Variant_hasScalarType(&value, &UA_TYPES[UA_TYPES_FLOAT]))
        return QVariant::fromValue(double(*static_cast<const UA_Float *>(value.data)));
    if (UA_Variant_hasScalarType(&value, &UA_TYPES[UA_TYPES_DOUBLE]))
        return QVariant::fromValue(*static_cast<const UA_Double *>(value.data));
    if (UA_Variant_hasScalarType(&value, &UA_TYPES[UA_TYPES_STRING])) {
        const auto *str = static_cast<const UA_String *>(value.data);
        return QVariant::fromValue(QString::fromUtf8(reinterpret_cast<const char *>(str->data),
                                                     int(str->length)));
    }
    return {};
}

bool toUaVariant(const QVariant &input, UA_Variant *output, UA_DataType **allocatedType,
                 void **allocatedData)
{
    *allocatedType = nullptr;
    *allocatedData = nullptr;
    UA_Variant_init(output);
    // 使用临时 C 值，copy 后由调用方清理
    if (input.typeId() == QMetaType::Bool) {
        UA_Boolean value = input.toBool() ? true : false;
        return UA_Variant_setScalarCopy(output, &value, &UA_TYPES[UA_TYPES_BOOLEAN])
                == UA_STATUSCODE_GOOD;
    }
    if (input.typeId() == QMetaType::Int || input.typeId() == QMetaType::Short
            || input.typeId() == QMetaType::UInt) {
        UA_Int32 value = input.toInt();
        return UA_Variant_setScalarCopy(output, &value, &UA_TYPES[UA_TYPES_INT32])
                == UA_STATUSCODE_GOOD;
    }
    if (input.typeId() == QMetaType::LongLong || input.typeId() == QMetaType::ULongLong) {
        UA_Int64 value = input.toLongLong();
        return UA_Variant_setScalarCopy(output, &value, &UA_TYPES[UA_TYPES_INT64])
                == UA_STATUSCODE_GOOD;
    }
    if (input.typeId() == QMetaType::Double || input.typeId() == QMetaType::Float) {
        UA_Double value = input.toDouble();
        return UA_Variant_setScalarCopy(output, &value, &UA_TYPES[UA_TYPES_DOUBLE])
                == UA_STATUSCODE_GOOD;
    }
    const QByteArray text = input.toString().toUtf8();
    UA_String value = UA_STRING_ALLOC(text.constData());
    const bool ok = UA_Variant_setScalarCopy(output, &value, &UA_TYPES[UA_TYPES_STRING])
            == UA_STATUSCODE_GOOD;
    UA_String_clear(&value);
    return ok;
}

} // namespace

class OpcUaWorker : public QObject
{
    Q_OBJECT
public:
    ~OpcUaWorker() override
    {
        if (m_client) {
            UA_Client_disconnect(m_client);
            UA_Client_delete(m_client);
        }
    }

public slots:
    void connectToEndpoint(const QString &endpoint, const QString &username,
                           const QString &password)
    {
        disconnectClient();
        m_client = UA_Client_new();
        UA_ClientConfig_setDefault(UA_Client_getConfig(m_client));
        UA_StatusCode status;
        if (!username.isEmpty()) {
            status = UA_Client_connectUsername(m_client, endpoint.toUtf8().constData(),
                                               username.toUtf8().constData(),
                                               password.toUtf8().constData());
        } else {
            status = UA_Client_connect(m_client, endpoint.toUtf8().constData());
        }
        if (status != UA_STATUSCODE_GOOD) {
            emit connectionResult(false, QString::fromUtf8(UA_StatusCode_name(status)));
            UA_Client_delete(m_client);
            m_client = nullptr;
            return;
        }
        emit connectionResult(true, {});
    }

    void disconnectClient()
    {
        if (m_client) {
            UA_Client_disconnect(m_client);
            UA_Client_delete(m_client);
            m_client = nullptr;
        }
        emit disconnected();
    }

    void readNode(const QString &nodeId)
    {
        if (!m_client) {
            emit operationFailed(QStringLiteral("OPC UA 未连接"));
            return;
        }
        UA_NodeId id = parseNodeId(nodeId);
        UA_Variant value;
        UA_Variant_init(&value);
        const UA_StatusCode status = UA_Client_readValueAttribute(m_client, id, &value);
        const QVariant result = status == UA_STATUSCODE_GOOD ? toVariant(value) : QVariant();
        UA_Variant_clear(&value);
        UA_NodeId_clear(&id);
        if (status != UA_STATUSCODE_GOOD) {
            emit operationFailed(QString::fromUtf8(UA_StatusCode_name(status)));
            return;
        }
        emit nodeValueRead(nodeId, result);
    }

    void writeNode(const QString &nodeId, const QVariant &value)
    {
        if (!m_client) {
            emit operationFailed(QStringLiteral("OPC UA 未连接"));
            return;
        }
        UA_NodeId id = parseNodeId(nodeId);
        UA_Variant uaValue;
        UA_DataType *allocatedType = nullptr;
        void *allocatedData = nullptr;
        const bool converted = toUaVariant(value, &uaValue, &allocatedType, &allocatedData);
        const UA_StatusCode status = converted
                ? UA_Client_writeValueAttribute(m_client, id, &uaValue)
                : UA_STATUSCODE_BADTYPEMISMATCH;
        UA_Variant_clear(&uaValue);
        UA_NodeId_clear(&id);
        if (status != UA_STATUSCODE_GOOD) {
            emit operationFailed(QString::fromUtf8(UA_StatusCode_name(status)));
            return;
        }
        emit nodeValueWritten(nodeId);
    }

signals:
    void connectionResult(bool ok, const QString &error);
    void disconnected();
    void nodeValueRead(const QString &nodeId, const QVariant &value);
    void nodeValueWritten(const QString &nodeId);
    void operationFailed(const QString &error);

private:
    UA_Client *m_client{nullptr};
};

OpcUaConnection::OpcUaConnection(QObject *parent)
    : AbstractConnection(parent)
{
    m_thread = new QThread(this);
    m_thread->setObjectName(QStringLiteral("OpcUaWorker"));
    m_worker = new OpcUaWorker;
    m_worker->moveToThread(m_thread);
    m_thread->start();

    QObject::connect(m_worker, &OpcUaWorker::connectionResult, this,
                     [this](bool ok, const QString &error) {
        setConnected(ok);
        setStatusText(ok ? QStringLiteral("OPC UA 已连接") : error);
        if (!ok)
            emit operationFailed(error);
    });
    QObject::connect(m_worker, &OpcUaWorker::disconnected, this, [this]() {
        setConnected(false);
        setStatusText(QStringLiteral("未连接"));
    });
    QObject::connect(m_worker, &OpcUaWorker::nodeValueRead, this,
                     &OpcUaConnection::nodeValueRead);
    QObject::connect(m_worker, &OpcUaWorker::nodeValueWritten, this,
                     &OpcUaConnection::nodeValueWritten);
    QObject::connect(m_worker, &OpcUaWorker::operationFailed, this,
                     &OpcUaConnection::operationFailed);
}

OpcUaConnection::~OpcUaConnection()
{
    if (m_worker) {
        QMetaObject::invokeMethod(m_worker, [worker = m_worker]() { delete worker; },
                                  Qt::BlockingQueuedConnection);
        m_worker = nullptr;
    }
    if (m_thread) {
        m_thread->quit();
        m_thread->wait();
    }
}

void OpcUaConnection::setEndpoint(const QString &endpoint)
{
    if (m_endpoint == endpoint)
        return;
    m_endpoint = endpoint;
    emit endpointChanged();
}
void OpcUaConnection::setUsername(const QString &username)
{
    if (m_username == username)
        return;
    m_username = username;
    emit usernameChanged();
}
void OpcUaConnection::setPassword(const QString &password)
{
    if (m_password == password)
        return;
    m_password = password;
    emit passwordChanged();
}

bool OpcUaConnection::connected() const { return m_connected; }
QString OpcUaConnection::statusText() const { return m_statusText; }

void OpcUaConnection::connect()
{
    setStatusText(QStringLiteral("连接中…"));
    QMetaObject::invokeMethod(m_worker, "connectToEndpoint", Qt::QueuedConnection,
                              Q_ARG(QString, m_endpoint), Q_ARG(QString, m_username),
                              Q_ARG(QString, m_password));
}

void OpcUaConnection::disconnect()
{
    QMetaObject::invokeMethod(m_worker, "disconnectClient", Qt::QueuedConnection);
}

void OpcUaConnection::readNode(const QString &nodeId)
{
    QMetaObject::invokeMethod(m_worker, "readNode", Qt::QueuedConnection,
                              Q_ARG(QString, nodeId));
}

void OpcUaConnection::writeNode(const QString &nodeId, const QVariant &value)
{
    QMetaObject::invokeMethod(m_worker, "writeNode", Qt::QueuedConnection,
                              Q_ARG(QString, nodeId), Q_ARG(QVariant, value));
}

QVariant OpcUaConnection::readNodeSync(const QString &nodeId, int timeoutMs)
{
    QEventLoop loop;
    QVariant result;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    auto readConnection = QObject::connect(
        this, &OpcUaConnection::nodeValueRead, &loop,
        [&](const QString &id, const QVariant &value) {
        if (id == nodeId) {
            result = value;
            loop.quit();
        }
    });
    auto failureConnection = QObject::connect(
        this, &OpcUaConnection::operationFailed, &loop, [&loop]() { loop.quit(); });
    timer.start(qMax(200, timeoutMs));
    readNode(nodeId);
    loop.exec();
    QObject::disconnect(readConnection);
    QObject::disconnect(failureConnection);
    return result;
}

bool OpcUaConnection::writeNodeSync(const QString &nodeId, const QVariant &value,
                                    int timeoutMs)
{
    QEventLoop loop;
    bool ok = false;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    auto writtenConnection = QObject::connect(
        this, &OpcUaConnection::nodeValueWritten, &loop,
        [&](const QString &id) {
        if (id == nodeId) {
            ok = true;
            loop.quit();
        }
    });
    auto failureConnection = QObject::connect(
        this, &OpcUaConnection::operationFailed, &loop, [&loop]() { loop.quit(); });
    timer.start(qMax(200, timeoutMs));
    writeNode(nodeId, value);
    loop.exec();
    QObject::disconnect(writtenConnection);
    QObject::disconnect(failureConnection);
    return ok;
}

void OpcUaConnection::setStatusText(const QString &text)
{
    if (m_statusText == text)
        return;
    m_statusText = text;
    emit statusTextChanged();
}

void OpcUaConnection::setConnected(bool connected)
{
    if (m_connected == connected)
        return;
    m_connected = connected;
    emit connectedChanged();
}

#include "OpcUaConnection.moc"
