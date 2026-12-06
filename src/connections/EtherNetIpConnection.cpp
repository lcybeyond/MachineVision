#include "EtherNetIpConnection.h"

#include <QEventLoop>
#include <QMetaObject>
#include <QThread>
#include <QTimer>
#include <QVariant>

#include <libplctag.h>

namespace {
constexpr int kTagError = -1;
}

class EtherNetIpWorker : public QObject
{
    Q_OBJECT
public slots:
    void readTag(const QString &tagString, const QString &tagName,
                 const QString &dataType, int timeoutMs)
    {
        const int tag = plc_tag_create(tagString.toUtf8().constData(), timeoutMs);
        if (tag < 0) {
            emit operationFailed(QStringLiteral("创建 EtherNet/IP 标签失败：%1")
                                 .arg(QString::fromUtf8(plc_tag_decode_error(tag))));
            return;
        }
        const int size = plc_tag_get_size(tag);
        if (plc_tag_read(tag, timeoutMs) != PLCTAG_STATUS_OK) {
            emit operationFailed(QString::fromUtf8(plc_tag_decode_error(plc_tag_status(tag))));
            plc_tag_destroy(tag);
            return;
        }
        QVariant value;
        if (dataType == QLatin1String("float")) {
            value = plc_tag_get_float64(tag, 0);
        } else if (dataType == QLatin1String("bool")) {
            value = plc_tag_get_int64(tag, 0) != 0;
        } else if (dataType == QLatin1String("string")) {
            const int length = plc_tag_get_string_length(tag, 0);
            QByteArray buffer(qMax(1, length + 1), '\0');
            plc_tag_get_string(tag, 0, buffer.data(), buffer.size());
            value = QString::fromUtf8(buffer.constData());
        } else if (size == 8) {
            value = qint64(plc_tag_get_int64(tag, 0));
        } else {
            value = qint64(plc_tag_get_int64(tag, 0));
        }
        plc_tag_destroy(tag);
        emit tagValueRead(tagName, value);
    }

    void writeTag(const QString &tagString, const QString &tagName,
                  const QVariant &value, int timeoutMs)
    {
        const int tag = plc_tag_create(tagString.toUtf8().constData(), timeoutMs);
        if (tag < 0) {
            emit operationFailed(QStringLiteral("创建 EtherNet/IP 标签失败：%1")
                                 .arg(QString::fromUtf8(plc_tag_decode_error(tag))));
            return;
        }
        int status = PLCTAG_STATUS_OK;
        if (value.typeId() == QMetaType::Bool) {
            status = plc_tag_set_int64(tag, 0, value.toBool() ? 1 : 0);
        } else if (value.typeId() == QMetaType::Double
                   || value.typeId() == QMetaType::Float) {
            status = plc_tag_set_float64(tag, 0, value.toDouble());
        } else if (value.typeId() == QMetaType::QString) {
            status = plc_tag_set_string(tag, 0, value.toString().toUtf8().constData());
        } else {
            status = plc_tag_set_int64(tag, 0, value.toLongLong());
        }
        if (status == PLCTAG_STATUS_OK)
            status = plc_tag_write(tag, timeoutMs);
        plc_tag_destroy(tag);
        if (status != PLCTAG_STATUS_OK) {
            emit operationFailed(QString::fromUtf8(plc_tag_decode_error(status)));
            return;
        }
        emit tagValueWritten(tagName);
    }

signals:
    void tagValueRead(const QString &tagName, const QVariant &value);
    void tagValueWritten(const QString &tagName);
    void operationFailed(const QString &error);
};

EtherNetIpConnection::EtherNetIpConnection(QObject *parent)
    : AbstractConnection(parent)
{
    m_thread = new QThread(this);
    m_thread->setObjectName(QStringLiteral("EtherNetIpWorker"));
    m_worker = new EtherNetIpWorker;
    m_worker->moveToThread(m_thread);
    m_thread->start();
    QObject::connect(m_worker, &EtherNetIpWorker::tagValueRead, this,
                     &EtherNetIpConnection::tagValueRead);
    QObject::connect(m_worker, &EtherNetIpWorker::tagValueWritten, this,
                     &EtherNetIpConnection::tagValueWritten);
    QObject::connect(m_worker, &EtherNetIpWorker::operationFailed, this,
                     &EtherNetIpConnection::operationFailed);
}

EtherNetIpConnection::~EtherNetIpConnection()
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

void EtherNetIpConnection::setGateway(const QString &gateway)
{
    if (m_gateway == gateway)
        return;
    m_gateway = gateway;
    emit gatewayChanged();
}
void EtherNetIpConnection::setPath(const QString &path)
{
    if (m_path == path)
        return;
    m_path = path;
    emit pathChanged();
}
void EtherNetIpConnection::setPlcType(const QString &type)
{
    if (m_plcType == type)
        return;
    m_plcType = type;
    emit plcTypeChanged();
}
void EtherNetIpConnection::setTimeoutMs(int ms)
{
    if (m_timeoutMs == ms)
        return;
    m_timeoutMs = ms;
    emit timeoutMsChanged();
}

bool EtherNetIpConnection::connected() const { return m_connected; }
QString EtherNetIpConnection::statusText() const { return m_statusText; }

void EtherNetIpConnection::connect()
{
    if (m_gateway.trimmed().isEmpty()) {
        setStatusText(QStringLiteral("网关 IP 不能为空"));
        emit operationFailed(m_statusText);
        return;
    }
    setConnected(true);
    setStatusText(QStringLiteral("EtherNet/IP 就绪：%1").arg(m_gateway));
}

void EtherNetIpConnection::disconnect()
{
    setConnected(false);
    setStatusText(QStringLiteral("未连接"));
}

void EtherNetIpConnection::readTag(const QString &tagName, const QString &dataType)
{
    if (!m_connected) {
        emit operationFailed(QStringLiteral("EtherNet/IP 未连接"));
        return;
    }
    const QString tagString = QStringLiteral(
        "protocol=ab-eip&gateway=%1&path=%2&plc=%3&name=%4&timeout=%5")
        .arg(m_gateway, m_path, m_plcType, tagName).arg(m_timeoutMs);
    QMetaObject::invokeMethod(m_worker, "readTag", Qt::QueuedConnection,
                              Q_ARG(QString, tagString), Q_ARG(QString, tagName),
                              Q_ARG(QString, dataType), Q_ARG(int, m_timeoutMs));
}

void EtherNetIpConnection::writeTag(const QString &tagName, const QVariant &value)
{
    if (!m_connected) {
        emit operationFailed(QStringLiteral("EtherNet/IP 未连接"));
        return;
    }
    const QString tagString = QStringLiteral(
        "protocol=ab-eip&gateway=%1&path=%2&plc=%3&name=%4&timeout=%5")
        .arg(m_gateway, m_path, m_plcType, tagName).arg(m_timeoutMs);
    QMetaObject::invokeMethod(m_worker, "writeTag", Qt::QueuedConnection,
                              Q_ARG(QString, tagString), Q_ARG(QString, tagName),
                              Q_ARG(QVariant, value), Q_ARG(int, m_timeoutMs));
}

QVariant EtherNetIpConnection::readTagSync(const QString &tagName,
                                           const QString &dataType, int timeoutMs)
{
    QEventLoop loop;
    QVariant result;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    auto readConnection = QObject::connect(
        this, &EtherNetIpConnection::tagValueRead, &loop,
        [&](const QString &name, const QVariant &value) {
        if (name == tagName) {
            result = value;
            loop.quit();
        }
    });
    auto failureConnection = QObject::connect(
        this, &EtherNetIpConnection::operationFailed, &loop, [&loop]() { loop.quit(); });
    timer.start(qMax(200, timeoutMs));
    readTag(tagName, dataType);
    loop.exec();
    QObject::disconnect(readConnection);
    QObject::disconnect(failureConnection);
    return result;
}

bool EtherNetIpConnection::writeTagSync(const QString &tagName, const QVariant &value,
                                        int timeoutMs)
{
    QEventLoop loop;
    bool ok = false;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    auto writtenConnection = QObject::connect(
        this, &EtherNetIpConnection::tagValueWritten, &loop,
        [&](const QString &name) {
        if (name == tagName) {
            ok = true;
            loop.quit();
        }
    });
    auto failureConnection = QObject::connect(
        this, &EtherNetIpConnection::operationFailed, &loop, [&loop]() { loop.quit(); });
    timer.start(qMax(200, timeoutMs));
    writeTag(tagName, value);
    loop.exec();
    QObject::disconnect(writtenConnection);
    QObject::disconnect(failureConnection);
    return ok;
}

void EtherNetIpConnection::setStatusText(const QString &text)
{
    if (m_statusText == text)
        return;
    m_statusText = text;
    emit statusTextChanged();
}

void EtherNetIpConnection::setConnected(bool connected)
{
    if (m_connected == connected)
        return;
    m_connected = connected;
    emit connectedChanged();
}

#include "EtherNetIpConnection.moc"
