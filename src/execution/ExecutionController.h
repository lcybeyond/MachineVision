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
    // 非空表示当前有未确认的告警/错误，恢复执行会被拒绝
    Q_PROPERTY(QString resumeBlockedReason READ resumeBlockedReason
               NOTIFY resumeBlockedReasonChanged)
    Q_PROPERTY(bool resumeBlocked READ resumeBlocked
               NOTIFY resumeBlockedReasonChanged)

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
    QString resumeBlockedReason() const { return m_resumeBlockedReason; }
    bool resumeBlocked() const { return !m_resumeBlockedReason.isEmpty(); }

    void setHoldActive(bool active);
    void setAutoResumeOnHoldClear(bool enabled);

    Q_INVOKABLE void start();
    Q_INVOKABLE void requestPause(const QString &reason = QStringLiteral("操作员暂停"));
    Q_INVOKABLE void requestResume();
    Q_INVOKABLE void stop();
    // 由主界面根据 Logger 告警状态设置；空字符串表示允许恢复
    Q_INVOKABLE void setResumeGuard(const QString &reason);
    Q_INVOKABLE void clearResumeGuard();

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
    void resumeBlockedReasonChanged();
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
    QString m_resumeBlockedReason;
};

#endif // EXECUTIONCONTROLLER_H
