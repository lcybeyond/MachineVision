#include "PostgresWorker.h"

#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QTimer>

namespace {
constexpr int kMaxQueuedJobs = 20000;
constexpr int kMaximumAttempts = 3;
constexpr int kRetryIntervalMs = 5000;

QString jsonText(const QVariant &value)
{
    if (value.metaType().id() == QMetaType::QVariantMap)
        return QString::fromUtf8(QJsonDocument(
            QJsonObject::fromVariantMap(value.toMap())).toJson(QJsonDocument::Compact));
    if (value.metaType().id() == QMetaType::QVariantList)
        return QString::fromUtf8(QJsonDocument(
            QJsonArray::fromVariantList(value.toList())).toJson(QJsonDocument::Compact));
    const QString text = value.toString().trimmed();
    return text.isEmpty() ? QStringLiteral("{}") : text;
}

QString timestampOrNow(const QVariantMap &record, const QString &key)
{
    return record.value(key).toString().trimmed();
}
}

PostgresWorker::PostgresWorker(QObject *parent)
    : QObject(parent)
{
    m_retryTimer = new QTimer(this);
    m_retryTimer->setSingleShot(true);
    connect(m_retryTimer, &QTimer::timeout, this, [this]() {
        if (m_desired && !m_connected)
            connectDatabase(m_settings);
    });
}

PostgresWorker::~PostgresWorker()
{
    closeDatabase();
}

void PostgresWorker::connectDatabase(const QVariantMap &settings)
{
    m_desired = settings.value(QStringLiteral("enabled")).toBool();
    m_settings = settings;
    m_retryTimer->stop();
    if (!m_desired) {
        closeDatabase();
        publishConnectionState(false, false, QStringLiteral("生产数据写入未启用"), QString());
        return;
    }

    m_connecting = true;
    publishConnectionState(false, true, QStringLiteral("正在连接 PostgreSQL"), QString());
    if (!openDatabase(settings)) {
        m_connecting = false;
        scheduleReconnect();
        return;
    }
    if (!ensureSchema()) {
        const QString error = m_database.lastError().text().trimmed();
        markConnectionFailure(error.isEmpty()
                              ? QStringLiteral("创建数据表失败") : error);
        return;
    }

    m_connected = true;
    m_connecting = false;
    publishConnectionState(true, false, QStringLiteral("PostgreSQL 已连接"), QString());
    flushQueue();
}

void PostgresWorker::disconnectDatabase()
{
    m_desired = false;
    m_retryTimer->stop();
    while (!m_queue.isEmpty()) {
        const Job dropped = m_queue.dequeue();
        emit jobFailed(dropped.kind,
                       QStringLiteral("PostgreSQL 已断开，未落库记录被丢弃（%1 条待写入）")
                           .arg(m_queue.size() + 1));
    }
    emit pendingChanged(0);
    closeDatabase();
    publishConnectionState(false, false, QStringLiteral("PostgreSQL 已断开"), QString());
}

void PostgresWorker::writeRun(const QVariantMap &record)
{
    enqueue({RunJob, record, 0});
}

void PostgresWorker::writeInspection(const QVariantMap &record)
{
    enqueue({InspectionJob, record, 0});
}

void PostgresWorker::writeLog(const QVariantMap &record)
{
    enqueue({LogJob, record, 0});
}

void PostgresWorker::shutdown()
{
    m_desired = false;
    m_retryTimer->stop();
    closeDatabase();
}

bool PostgresWorker::openDatabase(const QVariantMap &settings)
{
    closeDatabase();
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QPSQL"))) {
        publishConnectionState(false, false,
                               QStringLiteral("PostgreSQL 驱动不可用"),
                               QStringLiteral("Qt 未加载 QPSQL 驱动，请安装 PostgreSQL 客户端库和 Qt PostgreSQL 驱动"));
        return false;
    }

    m_database = QSqlDatabase::addDatabase(QStringLiteral("QPSQL"), m_connectionName);
    m_database.setHostName(settings.value(QStringLiteral("host")).toString());
    m_database.setPort(settings.value(QStringLiteral("port"), 5432).toInt());
    m_database.setDatabaseName(settings.value(QStringLiteral("database")).toString());
    m_database.setUserName(settings.value(QStringLiteral("user")).toString());
    m_database.setPassword(settings.value(QStringLiteral("password")).toString());
    const int timeout = settings.value(QStringLiteral("connectTimeout"), 5).toInt();
    const QString sslMode = settings.value(QStringLiteral("sslMode"),
                                           QStringLiteral("prefer")).toString();
    m_database.setConnectOptions(QStringLiteral("connect_timeout=%1;sslmode=%2")
                                     .arg(qMax(1, timeout))
                                     .arg(sslMode));

    if (!m_database.open()) {
        const QString error = m_database.lastError().text().trimmed();
        closeDatabase();
        publishConnectionState(false, false, QStringLiteral("PostgreSQL 连接失败"), error);
        return false;
    }
    return true;
}

bool PostgresWorker::ensureSchema()
{
    const QStringList statements{
        QStringLiteral(R"SQL(
CREATE TABLE IF NOT EXISTS mv_production_runs (
    run_id UUID PRIMARY KEY,
    machine_name TEXT NOT NULL DEFAULT '',
    station_name TEXT NOT NULL DEFAULT '',
    recipe_name TEXT NOT NULL DEFAULT '',
    product_code TEXT NOT NULL DEFAULT '',
    started_at TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    finished_at TIMESTAMPTZ,
    total_points INTEGER NOT NULL DEFAULT 0,
    ok_points INTEGER NOT NULL DEFAULT 0,
    ng_points INTEGER NOT NULL DEFAULT 0,
    success BOOLEAN,
    aborted BOOLEAN NOT NULL DEFAULT FALSE
))SQL"),
        QStringLiteral(R"SQL(
CREATE TABLE IF NOT EXISTS mv_inspections (
    id BIGSERIAL PRIMARY KEY,
    run_id UUID NOT NULL REFERENCES mv_production_runs(run_id) ON DELETE CASCADE,
    machine_name TEXT NOT NULL DEFAULT '',
    station_name TEXT NOT NULL DEFAULT '',
    recipe_name TEXT NOT NULL DEFAULT '',
    product_code TEXT NOT NULL DEFAULT '',
    point_id TEXT NOT NULL DEFAULT '',
    point_index INTEGER,
    x_mm DOUBLE PRECISION,
    y_mm DOUBLE PRECISION,
    z_mm DOUBLE PRECISION,
    verdict TEXT NOT NULL DEFAULT '',
    ok BOOLEAN NOT NULL,
    error_message TEXT NOT NULL DEFAULT '',
    image_path TEXT NOT NULL DEFAULT '',
    measured_at TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    payload JSONB NOT NULL DEFAULT '{}'::jsonb
))SQL"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_mv_inspections_run_id ON mv_inspections(run_id)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_mv_inspections_measured_at ON mv_inspections(measured_at DESC)"),
        QStringLiteral(R"SQL(
CREATE TABLE IF NOT EXISTS mv_logs (
    id BIGSERIAL PRIMARY KEY,
    occurred_at TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    log_level VARCHAR(16) NOT NULL DEFAULT 'info',
    source TEXT NOT NULL DEFAULT '',
    message TEXT NOT NULL,
    context JSONB NOT NULL DEFAULT '{}'::jsonb
))SQL"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_mv_logs_occurred_at ON mv_logs(occurred_at DESC)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_mv_logs_level ON mv_logs(log_level)"),
        QStringLiteral(R"SQL(
CREATE TABLE IF NOT EXISTS mv_errors (
    id BIGSERIAL PRIMARY KEY,
    occurred_at TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    source TEXT NOT NULL DEFAULT '',
    error_code TEXT NOT NULL DEFAULT '',
    message TEXT NOT NULL,
    run_id UUID,
    context JSONB NOT NULL DEFAULT '{}'::jsonb
))SQL"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_mv_errors_occurred_at ON mv_errors(occurred_at DESC)")
    };

    for (const QString &statement : statements) {
        QSqlQuery query(m_database);
        if (!query.exec(statement))
            return false;
    }
    return true;
}

bool PostgresWorker::flushQueue()
{
    if (!m_connected)
        return false;

    while (!m_queue.isEmpty() && m_connected) {
        Job job = m_queue.dequeue();
        emit pendingChanged(m_queue.size());
        if (executeJob(job)) {
            emit jobStored(job.kind);
            continue;
        }

        const QSqlError error = m_database.lastError();
        const bool connectionProblem = error.type() == QSqlError::ConnectionError
                || !m_database.isOpen();

        ++job.attempts;
        if (connectionProblem && job.attempts < kMaximumAttempts) {
            m_queue.prepend(job);
            emit pendingChanged(m_queue.size());
            markConnectionFailure(error.text().trimmed());
            return false;
        }

        // 数据/SQL 错误与连接无关：丢弃这条"毒丸"任务继续处理后续记录，
        // 否则一条非法数据会让健康连接被反复关闭重连、整个队列被阻塞
        emit jobFailed(job.kind, error.text().trimmed());
        if (connectionProblem) {
            markConnectionFailure(error.text().trimmed());
            return false;
        }
    }
    emit pendingChanged(m_queue.size());
    return true;
}

bool PostgresWorker::executeJob(const Job &job)
{
    switch (job.kind) {
    case RunJob:
        return writeRunRecord(job.record);
    case InspectionJob:
        return writeInspectionRecord(job.record);
    case LogJob:
        return writeLogRecord(job.record);
    }
    return false;
}

bool PostgresWorker::writeRunRecord(const QVariantMap &record)
{
    QSqlQuery query(m_database);
    const QString mode = record.value(QStringLiteral("mode"), QStringLiteral("begin")).toString();
    if (mode == QStringLiteral("finish")) {
        query.prepare(QStringLiteral(R"SQL(
INSERT INTO mv_production_runs
    (run_id, machine_name, station_name, recipe_name, product_code,
     started_at, finished_at, total_points, ok_points, ng_points, success, aborted)
VALUES
    (CAST(:run_id AS uuid), :machine_name, :station_name, :recipe_name, :product_code,
     COALESCE(NULLIF(:started_at, '')::timestamptz, NOW()),
     COALESCE(NULLIF(:finished_at, '')::timestamptz, NOW()),
     :total_points, :ok_points, :ng_points, :success, :aborted)
ON CONFLICT (run_id) DO UPDATE SET
    finished_at = EXCLUDED.finished_at,
    total_points = EXCLUDED.total_points,
    ok_points = EXCLUDED.ok_points,
    ng_points = EXCLUDED.ng_points,
    success = EXCLUDED.success,
    aborted = EXCLUDED.aborted
)SQL"));
    } else {
        query.prepare(QStringLiteral(R"SQL(
INSERT INTO mv_production_runs
    (run_id, machine_name, station_name, recipe_name, product_code, started_at)
VALUES
    (CAST(:run_id AS uuid), :machine_name, :station_name, :recipe_name, :product_code,
     COALESCE(NULLIF(:started_at, '')::timestamptz, NOW()))
ON CONFLICT (run_id) DO NOTHING
)SQL"));
    }

    query.bindValue(QStringLiteral(":run_id"), record.value(QStringLiteral("runId")).toString());
    query.bindValue(QStringLiteral(":machine_name"), record.value(QStringLiteral("machineName")).toString());
    query.bindValue(QStringLiteral(":station_name"), record.value(QStringLiteral("stationName")).toString());
    query.bindValue(QStringLiteral(":recipe_name"), record.value(QStringLiteral("recipeName")).toString());
    query.bindValue(QStringLiteral(":product_code"), record.value(QStringLiteral("productCode")).toString());
    query.bindValue(QStringLiteral(":started_at"), timestampOrNow(record, QStringLiteral("startedAt")));
    if (mode == QStringLiteral("finish")) {
        query.bindValue(QStringLiteral(":finished_at"), timestampOrNow(record, QStringLiteral("finishedAt")));
        query.bindValue(QStringLiteral(":total_points"), record.value(QStringLiteral("totalPoints"), 0));
        query.bindValue(QStringLiteral(":ok_points"), record.value(QStringLiteral("okPoints"), 0));
        query.bindValue(QStringLiteral(":ng_points"), record.value(QStringLiteral("ngPoints"), 0));
        query.bindValue(QStringLiteral(":success"), record.value(QStringLiteral("success"), false).toBool());
        query.bindValue(QStringLiteral(":aborted"), record.value(QStringLiteral("aborted"), false).toBool());
    }
    return query.exec();
}

bool PostgresWorker::ensureRunExists(const QVariantMap &record)
{
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(R"SQL(
INSERT INTO mv_production_runs
    (run_id, machine_name, station_name, recipe_name, product_code, started_at)
VALUES
    (CAST(:run_id AS uuid), :machine_name, :station_name, :recipe_name, :product_code,
     COALESCE(NULLIF(:started_at, '')::timestamptz, NOW()))
ON CONFLICT (run_id) DO NOTHING
)SQL"));
    query.bindValue(QStringLiteral(":run_id"), record.value(QStringLiteral("runId")).toString());
    query.bindValue(QStringLiteral(":machine_name"), record.value(QStringLiteral("machineName")).toString());
    query.bindValue(QStringLiteral(":station_name"), record.value(QStringLiteral("stationName")).toString());
    query.bindValue(QStringLiteral(":recipe_name"), record.value(QStringLiteral("recipeName")).toString());
    query.bindValue(QStringLiteral(":product_code"), record.value(QStringLiteral("productCode")).toString());
    query.bindValue(QStringLiteral(":started_at"), timestampOrNow(record, QStringLiteral("startedAt")));
    return query.exec();
}

bool PostgresWorker::writeInspectionRecord(const QVariantMap &record)
{
    if (!ensureRunExists(record))
        return false;

    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(R"SQL(
INSERT INTO mv_inspections
    (run_id, machine_name, station_name, recipe_name, product_code,
     point_id, point_index, x_mm, y_mm, z_mm, verdict, ok,
     error_message, image_path, measured_at, payload)
VALUES
    (CAST(:run_id AS uuid), :machine_name, :station_name, :recipe_name, :product_code,
     :point_id, NULLIF(:point_index, -1), :x_mm, :y_mm, :z_mm, :verdict, :ok,
     :error_message, :image_path,
     COALESCE(NULLIF(:measured_at, '')::timestamptz, NOW()),
     CAST(:payload AS jsonb))
)SQL"));
    query.bindValue(QStringLiteral(":run_id"), record.value(QStringLiteral("runId")).toString());
    query.bindValue(QStringLiteral(":machine_name"), record.value(QStringLiteral("machineName")).toString());
    query.bindValue(QStringLiteral(":station_name"), record.value(QStringLiteral("stationName")).toString());
    query.bindValue(QStringLiteral(":recipe_name"), record.value(QStringLiteral("recipeName")).toString());
    query.bindValue(QStringLiteral(":product_code"), record.value(QStringLiteral("productCode")).toString());
    query.bindValue(QStringLiteral(":point_id"), record.value(QStringLiteral("pointId")).toString());
    query.bindValue(QStringLiteral(":point_index"), record.value(QStringLiteral("pointIndex"), -1));
    query.bindValue(QStringLiteral(":x_mm"), record.value(QStringLiteral("x")));
    query.bindValue(QStringLiteral(":y_mm"), record.value(QStringLiteral("y")));
    query.bindValue(QStringLiteral(":z_mm"), record.value(QStringLiteral("z")));
    query.bindValue(QStringLiteral(":verdict"), record.value(QStringLiteral("verdict")).toString());
    query.bindValue(QStringLiteral(":ok"), record.value(QStringLiteral("ok")).toBool());
    query.bindValue(QStringLiteral(":error_message"), record.value(QStringLiteral("error")).toString());
    query.bindValue(QStringLiteral(":image_path"), record.value(QStringLiteral("imagePath")).toString());
    query.bindValue(QStringLiteral(":measured_at"), timestampOrNow(record, QStringLiteral("measuredAt")));
    query.bindValue(QStringLiteral(":payload"), jsonText(record.value(QStringLiteral("payload"))));
    return query.exec();
}

bool PostgresWorker::writeLogRecord(const QVariantMap &record)
{
    if (!m_database.transaction())
        return false;

    QSqlQuery logQuery(m_database);
    logQuery.prepare(QStringLiteral(R"SQL(
INSERT INTO mv_logs (occurred_at, log_level, source, message, context)
VALUES
    (COALESCE(NULLIF(:occurred_at, '')::timestamptz, NOW()),
     :log_level, :source, :message, CAST(:context AS jsonb))
)SQL"));
    logQuery.bindValue(QStringLiteral(":occurred_at"), timestampOrNow(record, QStringLiteral("timestamp")));
    logQuery.bindValue(QStringLiteral(":log_level"), record.value(QStringLiteral("level"), QStringLiteral("info")).toString());
    logQuery.bindValue(QStringLiteral(":source"), record.value(QStringLiteral("source")).toString());
    logQuery.bindValue(QStringLiteral(":message"), record.value(QStringLiteral("message")).toString());
    logQuery.bindValue(QStringLiteral(":context"), jsonText(record.value(QStringLiteral("context"))));
    if (!logQuery.exec()) {
        m_database.rollback();
        return false;
    }

    const QString level = record.value(QStringLiteral("level")).toString().toLower();
    if (level == QStringLiteral("error") || level == QStringLiteral("critical")) {
        QSqlQuery errorQuery(m_database);
        errorQuery.prepare(QStringLiteral(R"SQL(
INSERT INTO mv_errors (occurred_at, source, error_code, message, run_id, context)
VALUES
    (COALESCE(NULLIF(:occurred_at, '')::timestamptz, NOW()),
     :source, :error_code, :message,
     NULLIF(:run_id, '')::uuid,
     CAST(:context AS jsonb))
)SQL"));
        errorQuery.bindValue(QStringLiteral(":occurred_at"), timestampOrNow(record, QStringLiteral("timestamp")));
        errorQuery.bindValue(QStringLiteral(":source"), record.value(QStringLiteral("source")).toString());
        errorQuery.bindValue(QStringLiteral(":error_code"), record.value(QStringLiteral("errorCode")).toString());
        errorQuery.bindValue(QStringLiteral(":message"), record.value(QStringLiteral("message")).toString());
        errorQuery.bindValue(QStringLiteral(":run_id"), record.value(QStringLiteral("runId")).toString());
        errorQuery.bindValue(QStringLiteral(":context"), jsonText(record.value(QStringLiteral("context"))));
        if (!errorQuery.exec()) {
            m_database.rollback();
            return false;
        }
    }

    if (!m_database.commit()) {
        m_database.rollback();
        return false;
    }
    return true;
}

void PostgresWorker::enqueue(const Job &job)
{
    if (!m_desired)
        return;
    while (m_queue.size() >= kMaxQueuedJobs) {
        const Job dropped = m_queue.dequeue();
        emit jobFailed(dropped.kind, QStringLiteral("PostgreSQL 写入队列已满，最旧任务被丢弃"));
    }
    m_queue.enqueue(job);
    emit pendingChanged(m_queue.size());
    if (m_connected)
        flushQueue();
    else if (!m_connecting)
        scheduleReconnect();
}

void PostgresWorker::closeDatabase()
{
    if (!m_database.isValid())
        return;
    m_database.close();
    m_database = QSqlDatabase();
    QSqlDatabase::removeDatabase(m_connectionName);
    m_connected = false;
}

void PostgresWorker::markConnectionFailure(const QString &error)
{
    closeDatabase();
    m_connecting = false;
    publishConnectionState(false, false,
                           QStringLiteral("PostgreSQL 连接中断"), error);
    scheduleReconnect();
}

void PostgresWorker::scheduleReconnect()
{
    if (m_desired && !m_retryTimer->isActive())
        m_retryTimer->start(kRetryIntervalMs);
}

void PostgresWorker::publishConnectionState(bool connected, bool connecting,
                                            const QString &status, const QString &error)
{
    emit connectionStateChanged(connected, connecting, status, error);
}
