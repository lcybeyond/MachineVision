#ifndef MOTIONMANAGER_H
#define MOTIONMANAGER_H

#include <QHash>
#include <QMutex>
#include <QObject>
#include <QThread>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <atomic>

class QModbusClient;

class MotionWorker : public QObject
{
    Q_OBJECT

public:
    explicit MotionWorker(QObject *parent = nullptr);
    ~MotionWorker() override;

    Q_INVOKABLE QVariantMap executeBlocking(const QString &action,
                                            const QVariant &target,
                                            const QVariantList &axes,
                                            const QVariantList &points);
    Q_INVOKABLE QVariantMap readPositionsBlocking(const QVariantList &axes);
    void requestStop();

public slots:
    void startOperation(quint64 requestId, const QString &action,
                        const QVariant &target, const QVariantList &axes,
                        const QVariantList &points);
    void startReadPositions(quint64 requestId, const QVariantList &axes);

signals:
    void operationFinished(quint64 requestId, bool ok, const QString &message,
                           const QVariantMap &positions);
    void positionsRead(quint64 requestId, bool ok, const QString &message,
                       const QVariantMap &positions);

private:
    QVariantMap executeHome(const QVariant &target, const QVariantList &axes);
    QVariantMap executeMovePoint(const QVariant &target, const QVariantList &axes,
                                 const QVariantList &points);
    QVariantMap executeMoveAxes(const QVariant &target, const QVariantList &axes);
    QVariantMap stopAxes(const QVariantList &axes, const QString &message);
    bool writeAxisPosition(const QVariantMap &axis, double value, QString *error);
    bool writeAxisRegister(const QVariantMap &axis, const QString &registerKey,
                           int value, QString *error);
    bool waitForAxes(const QVariantList &axes, int timeoutMs);
    bool waitForDone(const QVariantMap &axis, int timeoutMs, QString *error);
    QVariantMap readAxisPosition(const QVariantMap &axis, QString *error);

    QModbusClient *clientForAxis(const QVariantMap &axis, QString *error);
    QVariantList readHoldingRegisters(const QVariantMap &axis, int address,
                                      int count, QString *error);
    bool writeHoldingRegisters(const QVariantMap &axis, int address,
                               const QVariantList &values, QString *error);
    void rememberPosition(const QString &axisId, double value);
    bool cancellationRequested() const;
    bool sleepUnlessCancelled(int milliseconds);
    void cleanupClients();

    QHash<QString, QModbusClient *> m_clients;
    QHash<QString, double> m_simulatedPositions;
    std::atomic_bool m_cancelRequested{false};
};

class MotionManager : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QVariantList axes READ axes NOTIFY configurationChanged)
    Q_PROPERTY(QVariantList points READ points NOTIFY configurationChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(QVariantMap currentPositions READ currentPositions
               NOTIFY currentPositionsChanged)
    Q_PROPERTY(QString configurationPath READ configurationPath CONSTANT)
    Q_PROPERTY(QObject *workerObject READ workerObject CONSTANT)
    Q_PROPERTY(QObject *connectionManager READ connectionManager WRITE setConnectionManager
               NOTIFY connectionManagerChanged)

public:
    explicit MotionManager(QObject *parent = nullptr);
    ~MotionManager() override;

    QVariantList axes() const { return m_axes; }
    QVariantList points() const { return m_points; }
    bool busy() const { return m_busy; }
    QString statusText() const { return m_statusText; }
    QString lastError() const { return m_lastError; }
    QVariantMap currentPositions() const { return m_currentPositions; }
    QString configurationPath() const;
    QObject *workerObject() const;
    QObject *connectionManager() const { return m_connectionManager; }
    void setConnectionManager(QObject *manager);

    Q_INVOKABLE bool loadConfiguration();
    // 校验轴/点位配置，返回 [{text, blocking}]；blocking 为真时不允许保存
    Q_INVOKABLE QVariantList validateConfiguration(const QVariantList &axes,
                                                   const QVariantList &points) const;
    Q_INVOKABLE bool saveConfiguration(const QVariantList &axes,
                                       const QVariantList &points);
    Q_INVOKABLE QVariantMap executionConfiguration() const;
    Q_INVOKABLE bool homeAll();
    Q_INVOKABLE bool homeAxis(const QString &axisId);
    Q_INVOKABLE bool moveToPoint(const QString &pointId);
    Q_INVOKABLE bool moveAxes(const QVariantMap &positions);
    Q_INVOKABLE void stopAll();
    Q_INVOKABLE bool readPositions();
    void requestStopFromAnyThread();

    // State-machine scripts run on a worker thread. This entry point returns the
    // operation result to that script without blocking the QML thread.
    QVariantMap executeSynchronously(const QString &action, const QVariant &target);

signals:
    void configurationChanged();
    void busyChanged();
    void statusTextChanged();
    void lastErrorChanged();
    void currentPositionsChanged();
    void connectionManagerChanged();
    void operationFinished(const QString &action, const QString &target,
                           bool ok, const QString &message);
    void positionsRead(bool ok, const QString &message, const QVariantMap &positions);

private:
    bool startOperation(const QString &action, const QVariant &target);
    void setBusy(bool busy);
    void setStatusText(const QString &text);
    void setLastError(const QString &message);
    void setCurrentPositions(const QVariantMap &positions);
    void ensureDefaults();
    void connectWorker();

    QVariantList normalizeAxes(const QVariantList &axes) const;
    QVariantList normalizePoints(const QVariantList &points) const;
    bool writeConfiguration(const QVariantList &axes, const QVariantList &points);
    void refreshExecutionSnapshot();

    QThread m_workerThread;
    MotionWorker *m_worker{nullptr};
    QObject *m_connectionManager{nullptr};
    QVariantList m_axes;
    QVariantList m_points;
    QVariantMap m_currentPositions;
    bool m_busy{false};
    QString m_statusText;
    QString m_lastError;
    quint64 m_requestSequence{0};
    quint64 m_activeRequestId{0};
    QString m_activeAction;
    QVariant m_activeTarget;
    mutable QMutex m_executionSnapshotMutex;
    mutable QVariantList m_executionAxes;
    mutable QVariantList m_executionPoints;
    std::atomic_bool m_operationActive{false};
};

#endif // MOTIONMANAGER_H
