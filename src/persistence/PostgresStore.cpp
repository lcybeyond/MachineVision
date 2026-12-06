#include "PostgresStore.h"

#include "PostgresWorker.h"
#include "auth/AuthManager.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>

namespace {
QString baseDirectory()
{
    const QString overridePath = qEnvironmentVariable("MACHINEVISION_BASE_DIR");
    if (!overridePath.trimmed().isEmpty())
        return QDir(overridePath).absolutePath();
    return QDir::cleanPath(QCoreApplication::applicationDirPath()
                           + QStringLiteral("/../../.."));
}

QString environmentString(const char *name)
{
    return qEnvironmentVariable(name).trimmed();
}

bool environmentSwitch(const char *name, bool fallback)
{
    const QString value = environmentString(name).toLower();
    if (value.isEmpty())
        return fallback;
    return value == QStringLiteral("1") || value == QStringLiteral("true")
            || value == QStringLiteral("yes") || value == QStringLiteral("on");
}

QVariantMap defaultConfiguration()
{
    return {
        {QStringLiteral("enabled"), false},
        {QStringLiteral("host"), QStringLiteral("127.0.0.1")},
        {QStringLiteral("port"), 5432},
        {QStringLiteral("database"), QStringLiteral("machinevision")},
        {QStringLiteral("user"), QStringLiteral("machinevision")},
        {QStringLiteral("password"), QString()},
        {QStringLiteral("sslMode"), QStringLiteral("prefer")},
        {QStringLiteral("connectTimeout"), 5},
        {QStringLiteral("machineName"), QHostInfo::localHostName()},
        {QStringLiteral("stationName"), QStringLiteral("默认工位")}
    };
}
}

PostgresStore::PostgresStore(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<QVariantMap>("QVariantMap");
    m_worker = new PostgresWorker;
    m_worker->moveToThread(&m_workerThread);

    connect(&m_workerThread, &QThread::finished,
            m_worker, &QObject::deleteLater);
    connect(this, &PostgresStore::connectRequested,
            m_worker, &PostgresWorker::connectDatabase, Qt::QueuedConnection);
    connect(this, &PostgresStore::disconnectRequested,
            m_worker, &PostgresWorker::disconnectDatabase, Qt::QueuedConnection);
    connect(this, &PostgresStore::runWriteRequested,
            m_worker, &PostgresWorker::writeRun, Qt::QueuedConnection);
    connect(this, &PostgresStore::inspectionWriteRequested,
            m_worker, &PostgresWorker::writeInspection, Qt::QueuedConnection);
    connect(this, &PostgresStore::logWriteRequested,
            m_worker, &PostgresWorker::writeLog, Qt::QueuedConnection);

    connect(m_worker, &PostgresWorker::connectionStateChanged,
            this, [this](bool connected, bool connecting,
                         const QString &status, const QString &error) {
        m_connected = connected;
        m_connecting = connecting;
        setStatus(status);
        if (!error.isEmpty() || (!connected && !connecting))
            setLastError(error);
        else if (connected)
            setLastError(QString());
        emit connectionStateChanged();
    });
    connect(m_worker, &PostgresWorker::pendingChanged,
            this, &PostgresStore::setPendingCount);
    connect(m_worker, &PostgresWorker::jobStored,
            this, [this](int) {
        ++m_storedCount;
        emit storedCountChanged();
    });
    connect(m_worker, &PostgresWorker::jobFailed,
            this, [this](int, const QString &error) {
        setLastError(error);
    });

    m_workerThread.start();
    loadConfiguration();
}

PostgresStore::~PostgresStore()
{
    if (m_workerThread.isRunning()) {
        QMetaObject::invokeMethod(m_worker, "shutdown", Qt::BlockingQueuedConnection);
        m_workerThread.quit();
        m_workerThread.wait(5000);
    }
}

bool PostgresStore::enabled() const
{
    return m_configuration.value(QStringLiteral("enabled")).toBool();
}

QString PostgresStore::configurationPath() const
{
    return baseDirectory() + QStringLiteral("/Database/database.json");
}

QString PostgresStore::machineName() const
{
    return m_configuration.value(QStringLiteral("machineName")).toString();
}

QString PostgresStore::stationName() const
{
    return m_configuration.value(QStringLiteral("stationName")).toString();
}

QVariantMap PostgresStore::configuration() const
{
    return m_configuration;
}

bool PostgresStore::applyConfiguration(const QVariantMap &configuration)
{
    if (!AuthManager::permit(QStringLiteral("database.configure"),
                             QStringLiteral("修改生产数据库配置"))) {
        setLastError(QStringLiteral("当前用户无权修改数据库配置"));
        return false;
    }
    if (m_usingEnvironment) {
        setLastError(QStringLiteral("当前由环境变量配置 PostgreSQL，不能从界面覆盖"));
        return false;
    }
    const QVariantMap normalized = normalizedConfiguration(configuration);
    if (!saveConfiguration(normalized))
        return false;

    m_configuration = normalized;
    emit configurationChanged();
    setLastError(QString());
    if (enabled())
        connectDatabase();
    else
        disconnectDatabase();
    return true;
}

void PostgresStore::connectDatabase()
{
    if (!enabled()) {
        setStatus(QStringLiteral("生产数据写入未启用"));
        return;
    }
    m_connecting = true;
    setStatus(QStringLiteral("正在连接 PostgreSQL"));
    emit connectionStateChanged();
    emit connectRequested(m_configuration);
}

void PostgresStore::disconnectDatabase()
{
    m_connecting = false;
    emit disconnectRequested();
}

QString PostgresStore::newRunId() const
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString PostgresStore::currentTimestamp() const
{
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
}

bool PostgresStore::beginProductionRun(const QVariantMap &record)
{
    if (!enabled())
        return false;
    QVariantMap enriched = enrichedRecord(record);
    enriched.insert(QStringLiteral("mode"), QStringLiteral("begin"));
    emit runWriteRequested(enriched);
    return true;
}

bool PostgresStore::recordInspection(const QVariantMap &record)
{
    if (!enabled())
        return false;
    emit inspectionWriteRequested(enrichedRecord(record));
    return true;
}

bool PostgresStore::finishProductionRun(const QVariantMap &record)
{
    if (!enabled())
        return false;
    QVariantMap enriched = enrichedRecord(record);
    enriched.insert(QStringLiteral("mode"), QStringLiteral("finish"));
    emit runWriteRequested(enriched);
    return true;
}

bool PostgresStore::recordLog(const QString &timestamp, const QString &level,
                              const QString &source, const QString &message)
{
    return enqueueLog({
        {QStringLiteral("timestamp"), timestamp.isEmpty() ? currentTimestamp() : timestamp},
        {QStringLiteral("level"), level.isEmpty() ? QStringLiteral("info") : level},
        {QStringLiteral("source"), source},
        {QStringLiteral("message"), message},
        {QStringLiteral("context"), QVariantMap{}}
    });
}

bool PostgresStore::recordError(const QString &source, const QString &message,
                                const QVariantMap &context)
{
    return enqueueLog({
        {QStringLiteral("timestamp"), currentTimestamp()},
        {QStringLiteral("level"), QStringLiteral("error")},
        {QStringLiteral("source"), source},
        {QStringLiteral("message"), message},
        {QStringLiteral("context"), context}
    });
}

void PostgresStore::loadConfiguration()
{
    QVariantMap configuration = defaultConfiguration();
    QFile file(configurationPath());
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
        if (document.isObject())
            configuration = normalizedConfiguration(document.object().toVariantMap());
    }

    const QStringList environmentNames{
        QStringLiteral("MACHINEVISION_DB_HOST"),
        QStringLiteral("MACHINEVISION_DB_PORT"),
        QStringLiteral("MACHINEVISION_DB_NAME"),
        QStringLiteral("MACHINEVISION_DB_USER"),
        QStringLiteral("MACHINEVISION_DB_PASSWORD"),
        QStringLiteral("MACHINEVISION_DB_SSLMODE"),
        QStringLiteral("MACHINEVISION_DB_ENABLED"),
        QStringLiteral("MACHINEVISION_MACHINE_NAME"),
        QStringLiteral("MACHINEVISION_STATION_NAME")
    };
    for (const QString &name : environmentNames) {
        if (!qEnvironmentVariableIsSet(name.toUtf8().constData()))
            continue;
        m_usingEnvironment = true;
        configuration.insert(QStringLiteral("enabled"), true);
    }

    auto overrideValue = [&configuration](const char *envName, const QString &key) {
        const QString value = environmentString(envName);
        if (!value.isEmpty())
            configuration.insert(key, value);
    };
    overrideValue("MACHINEVISION_DB_HOST", QStringLiteral("host"));
    overrideValue("MACHINEVISION_DB_NAME", QStringLiteral("database"));
    overrideValue("MACHINEVISION_DB_USER", QStringLiteral("user"));
    overrideValue("MACHINEVISION_DB_PASSWORD", QStringLiteral("password"));
    overrideValue("MACHINEVISION_DB_SSLMODE", QStringLiteral("sslMode"));
    overrideValue("MACHINEVISION_MACHINE_NAME", QStringLiteral("machineName"));
    overrideValue("MACHINEVISION_STATION_NAME", QStringLiteral("stationName"));

    const QString port = environmentString("MACHINEVISION_DB_PORT");
    if (!port.isEmpty())
        configuration.insert(QStringLiteral("port"), port.toInt());
    if (m_usingEnvironment) {
        configuration.insert(QStringLiteral("enabled"),
                             environmentSwitch("MACHINEVISION_DB_ENABLED", true));
    }
    m_configuration = normalizedConfiguration(configuration);
    setStatus(enabled() ? QStringLiteral("等待连接 PostgreSQL")
                        : QStringLiteral("生产数据写入未启用"));
    emit configurationChanged();
}

QVariantMap PostgresStore::normalizedConfiguration(const QVariantMap &configuration) const
{
    QVariantMap result = defaultConfiguration();
    for (auto it = configuration.constBegin(); it != configuration.constEnd(); ++it)
        result.insert(it.key(), it.value());
    result.insert(QStringLiteral("enabled"), result.value(QStringLiteral("enabled")).toBool());
    result.insert(QStringLiteral("port"),
                  qBound(1, result.value(QStringLiteral("port"), 5432).toInt(), 65535));
    result.insert(QStringLiteral("connectTimeout"),
                  qBound(1, result.value(QStringLiteral("connectTimeout"), 5).toInt(), 60));
    if (result.value(QStringLiteral("host")).toString().trimmed().isEmpty())
        result.insert(QStringLiteral("host"), QStringLiteral("127.0.0.1"));
    if (result.value(QStringLiteral("database")).toString().trimmed().isEmpty())
        result.insert(QStringLiteral("database"), QStringLiteral("machinevision"));
    if (result.value(QStringLiteral("user")).toString().trimmed().isEmpty())
        result.insert(QStringLiteral("user"), QStringLiteral("machinevision"));
    if (result.value(QStringLiteral("sslMode")).toString().trimmed().isEmpty())
        result.insert(QStringLiteral("sslMode"), QStringLiteral("prefer"));
    return result;
}

bool PostgresStore::saveConfiguration(const QVariantMap &configuration)
{
    const QFileInfo info(configurationPath());
    if (!QDir().mkpath(info.absolutePath())) {
        setLastError(QStringLiteral("无法创建数据库配置目录：%1").arg(info.absolutePath()));
        return false;
    }

    QSaveFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        setLastError(QStringLiteral("无法写入数据库配置：%1").arg(file.errorString()));
        return false;
    }
    file.write(QJsonDocument(QJsonObject::fromVariantMap(configuration))
                   .toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        setLastError(QStringLiteral("保存数据库配置失败：%1").arg(file.errorString()));
        return false;
    }
    QFile::setPermissions(info.absoluteFilePath(), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

QVariantMap PostgresStore::enrichedRecord(QVariantMap record) const
{
    if (record.value(QStringLiteral("runId")).toString().isEmpty())
        record.insert(QStringLiteral("runId"), newRunId());
    if (record.value(QStringLiteral("machineName")).toString().isEmpty())
        record.insert(QStringLiteral("machineName"), machineName());
    if (record.value(QStringLiteral("stationName")).toString().isEmpty())
        record.insert(QStringLiteral("stationName"), stationName());
    if (record.value(QStringLiteral("startedAt")).toString().isEmpty())
        record.insert(QStringLiteral("startedAt"), currentTimestamp());
    if (record.value(QStringLiteral("measuredAt")).toString().isEmpty())
        record.insert(QStringLiteral("measuredAt"), currentTimestamp());
    return record;
}

bool PostgresStore::enqueueLog(QVariantMap record)
{
    if (!enabled())
        return false;
    record.insert(QStringLiteral("runId"), record.value(QStringLiteral("runId")));
    emit logWriteRequested(record);
    return true;
}

void PostgresStore::setStatus(const QString &status)
{
    if (m_statusText == status)
        return;
    m_statusText = status;
    emit statusChanged();
}

void PostgresStore::setLastError(const QString &error)
{
    if (m_lastError == error)
        return;
    m_lastError = error;
    emit lastErrorChanged();
}

void PostgresStore::setPendingCount(int count)
{
    if (m_pendingCount == count)
        return;
    m_pendingCount = count;
    emit pendingCountChanged();
}
