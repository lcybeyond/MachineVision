#ifndef POSTGRESSTORE_H
#define POSTGRESSTORE_H

#include <QObject>
#include <QThread>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class PostgresWorker;

class PostgresStore : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool enabled READ enabled NOTIFY configurationChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectionStateChanged)
    Q_PROPERTY(bool connecting READ connecting NOTIFY connectionStateChanged)
    Q_PROPERTY(bool usingEnvironment READ usingEnvironment NOTIFY configurationChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(QString configurationPath READ configurationPath CONSTANT)
    Q_PROPERTY(QString machineName READ machineName NOTIFY configurationChanged)
    Q_PROPERTY(QString stationName READ stationName NOTIFY configurationChanged)
    Q_PROPERTY(int pendingCount READ pendingCount NOTIFY pendingCountChanged)
    Q_PROPERTY(int storedCount READ storedCount NOTIFY storedCountChanged)

public:
    explicit PostgresStore(QObject *parent = nullptr);
    ~PostgresStore() override;

    bool enabled() const;
    bool connected() const { return m_connected; }
    bool connecting() const { return m_connecting; }
    bool usingEnvironment() const { return m_usingEnvironment; }
    QString statusText() const { return m_statusText; }
    QString lastError() const { return m_lastError; }
    QString configurationPath() const;
    QString machineName() const;
    QString stationName() const;
    int pendingCount() const { return m_pendingCount; }
    int storedCount() const { return m_storedCount; }

    Q_INVOKABLE QVariantMap configuration() const;
    Q_INVOKABLE bool applyConfiguration(const QVariantMap &configuration);
    Q_INVOKABLE void connectDatabase();
    Q_INVOKABLE void disconnectDatabase();
    Q_INVOKABLE QString newRunId() const;
    Q_INVOKABLE QString currentTimestamp() const;

    Q_INVOKABLE bool beginProductionRun(const QVariantMap &record);
    Q_INVOKABLE bool recordInspection(const QVariantMap &record);
    Q_INVOKABLE bool finishProductionRun(const QVariantMap &record);
    Q_INVOKABLE bool recordLog(const QString &timestamp, const QString &level,
                               const QString &source, const QString &message);
    Q_INVOKABLE bool recordError(const QString &source, const QString &message,
                                 const QVariantMap &context = {});

signals:
    void configurationChanged();
    void connectionStateChanged();
    void statusChanged();
    void lastErrorChanged();
    void pendingCountChanged();
    void storedCountChanged();
    void connectRequested(const QVariantMap &settings);
    void disconnectRequested();
    void runWriteRequested(const QVariantMap &record);
    void inspectionWriteRequested(const QVariantMap &record);
    void logWriteRequested(const QVariantMap &record);

private:
    void loadConfiguration();
    QVariantMap normalizedConfiguration(const QVariantMap &configuration) const;
    bool saveConfiguration(const QVariantMap &configuration);
    QVariantMap enrichedRecord(QVariantMap record) const;
    bool enqueueLog(QVariantMap record);
    void setStatus(const QString &status);
    void setLastError(const QString &error);
    void setPendingCount(int count);

    QThread m_workerThread;
    PostgresWorker *m_worker{nullptr};
    QVariantMap m_configuration;
    QString m_statusText{QStringLiteral("PostgreSQL 未配置")};
    QString m_lastError;
    bool m_connected{false};
    bool m_connecting{false};
    bool m_usingEnvironment{false};
    int m_pendingCount{0};
    int m_storedCount{0};
};

#endif // POSTGRESSTORE_H
