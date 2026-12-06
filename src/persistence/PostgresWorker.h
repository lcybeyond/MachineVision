#ifndef POSTGRESWORKER_H
#define POSTGRESWORKER_H

#include <QObject>
#include <QQueue>
#include <QSqlDatabase>
#include <QVariantMap>

class QTimer;

class PostgresWorker final : public QObject
{
    Q_OBJECT

public:
    explicit PostgresWorker(QObject *parent = nullptr);
    ~PostgresWorker() override;

public slots:
    void connectDatabase(const QVariantMap &settings);
    void disconnectDatabase();
    void writeRun(const QVariantMap &record);
    void writeInspection(const QVariantMap &record);
    void writeLog(const QVariantMap &record);
    void shutdown();

signals:
    void connectionStateChanged(bool connected, bool connecting,
                                const QString &status, const QString &error);
    void pendingChanged(int count);
    void jobStored(int kind);
    void jobFailed(int kind, const QString &error);

private:
    enum JobKind : int {
        RunJob = 0,
        InspectionJob = 1,
        LogJob = 2
    };

    struct Job {
        JobKind kind{RunJob};
        QVariantMap record;
        int attempts{0};
    };

    bool openDatabase(const QVariantMap &settings);
    bool ensureSchema();
    bool flushQueue();
    bool executeJob(const Job &job);
    bool writeRunRecord(const QVariantMap &record);
    bool writeInspectionRecord(const QVariantMap &record);
    bool writeLogRecord(const QVariantMap &record);
    bool ensureRunExists(const QVariantMap &record);
    void enqueue(const Job &job);
    void closeDatabase();
    void markConnectionFailure(const QString &error);
    void scheduleReconnect();
    void publishConnectionState(bool connected, bool connecting,
                                const QString &status, const QString &error);

    QSqlDatabase m_database;
    QString m_connectionName{QStringLiteral("machinevision_postgres_worker")};
    QVariantMap m_settings;
    QQueue<Job> m_queue;
    QTimer *m_retryTimer{nullptr};
    bool m_desired{false};
    bool m_connected{false};
    bool m_connecting{false};
};

#endif // POSTGRESWORKER_H
