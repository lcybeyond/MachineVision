#ifndef EXECUTIONCONTROLLER_H
#define EXECUTIONCONTROLLER_H

#include <QObject>
#include <QtQml/qqmlregistration.h>

class ExecutionController : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(Mode mode READ mode NOTIFY modeChanged)
    Q_PROPERTY(QString modeText READ modeText NOTIFY modeChanged)
    Q_PROPERTY(QString pauseReason READ pauseReason NOTIFY pauseReasonChanged)
    Q_PROPERTY(QString currentAction READ currentAction NOTIFY currentActionChanged)
    Q_PROPERTY(bool canExecute READ canExecute NOTIFY executionStateChanged)
    Q_PROPERTY(bool holdActive READ holdActive WRITE setHoldActive
               NOTIFY holdActiveChanged)
    Q_PROPERTY(bool autoResumeOnHoldClear READ autoResumeOnHoldClear
               WRITE setAutoResumeOnHoldClear NOTIFY autoResumeOnHoldClearChanged)

public:
    enum Mode : int {
        Stopped,
        Running,
        Pausing,
        Paused,
        Resuming
    };
    Q_ENUM(Mode)

    explicit ExecutionController(QObject *parent = nullptr);

    Q_INVOKABLE Mode mode() const { return m_mode; }
    Q_INVOKABLE int modeValue() const { return static_cast<int>(m_mode); }
    QString modeText() const;
    QString pauseReason() const { return m_pauseReason; }
    Q_INVOKABLE QString currentAction() const { return m_currentAction; }
    Q_INVOKABLE bool canExecute() const;
    bool holdActive() const { return m_holdActive; }
    bool autoResumeOnHoldClear() const { return m_autoResumeOnHoldClear; }

    void setHoldActive(bool active);
    void setAutoResumeOnHoldClear(bool enabled);

    Q_INVOKABLE void start();
    Q_INVOKABLE void requestPause(const QString &reason = QStringLiteral("操作员暂停"));
    Q_INVOKABLE void requestResume();
    Q_INVOKABLE void stop();

    // Each hardware or long-running action claims this gate before it starts.
    Q_INVOKABLE bool beginAction(const QString &actionName);
    Q_INVOKABLE void completeAction();
    // Waits at a safe boundary while paused. A negative timeout waits indefinitely.
    Q_INVOKABLE bool waitForExecute(int timeoutMs = -1);

signals:
    void modeChanged();
    void executionStateChanged();
    void pauseReasonChanged();
    void currentActionChanged();
    void holdActiveChanged();
    void autoResumeOnHoldClearChanged();
    void actionRejected(const QString &actionName, const QString &reason);

private:
    void setMode(Mode mode);
    void setPauseReason(const QString &reason);
    void requestPauseInternal(const QString &reason, bool fromHold);

    Mode m_mode{Stopped};
    QString m_pauseReason;
    QString m_currentAction;
    bool m_holdActive{false};
    bool m_autoResumeOnHoldClear{true};
    bool m_holdPauseActive{false};
    bool m_manualPauseActive{false};
    bool m_resumeAfterAction{false};
};

#endif // EXECUTIONCONTROLLER_H
