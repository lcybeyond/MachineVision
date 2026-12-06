#include "ExecutionController.h"

#include "auth/AuthManager.h"

#include <QDeadlineTimer>
#include <QEventLoop>
#include <QTimer>

ExecutionController::ExecutionController(QObject *parent)
    : QObject(parent)
{
}

QString ExecutionController::modeText() const
{
    switch (m_mode) {
    case Stopped:
        return QStringLiteral("已停止");
    case Running:
        return QStringLiteral("运行");
    case Pausing:
        return QStringLiteral("暂停中");
    case Paused:
        return QStringLiteral("已暂停");
    case Resuming:
        return QStringLiteral("恢复中");
    }
    return QString();
}

bool ExecutionController::canExecute() const
{
    return m_currentAction.isEmpty()
            && (m_mode == Running || m_mode == Resuming);
}

void ExecutionController::setHoldActive(bool active)
{
    if (m_holdActive == active)
        return;

    m_holdActive = active;
    emit holdActiveChanged();

    if (active) {
        m_holdPauseActive = true;
        requestPauseInternal(QStringLiteral("保持条件有效"), true);
        return;
    }

    if (m_holdPauseActive) {
        m_holdPauseActive = false;
        if (m_autoResumeOnHoldClear
                && !m_manualPauseActive
                && (m_mode == Pausing || m_mode == Paused)) {
            requestResume();
        }
    }
}

void ExecutionController::setAutoResumeOnHoldClear(bool enabled)
{
    if (m_autoResumeOnHoldClear == enabled)
        return;
    m_autoResumeOnHoldClear = enabled;
    emit autoResumeOnHoldClearChanged();
}

void ExecutionController::start()
{
    if (!AuthManager::permit(QStringLiteral("run.execute"), QStringLiteral("启动执行"))) {
        setPauseReason(QStringLiteral("当前用户无权启动执行"));
        emit actionRejected(QStringLiteral("start"), pauseReason());
        return;
    }
    if (m_holdActive) {
        m_holdPauseActive = true;
        setPauseReason(QStringLiteral("保持条件有效，禁止启动"));
        setMode(Paused);
        return;
    }

    if (m_mode == Stopped)
        setMode(Running);

    m_holdPauseActive = false;
    m_manualPauseActive = false;
}

void ExecutionController::requestPause(const QString &reason)
{
    requestPauseInternal(reason.isEmpty()
                         ? QStringLiteral("操作员暂停") : reason,
                         false);
}

void ExecutionController::requestPauseInternal(const QString &reason, bool fromHold)
{
    if (m_mode == Stopped)
        return;

    if (fromHold) {
        m_holdPauseActive = true;
        if (m_manualPauseActive)
            return;
    } else {
        m_manualPauseActive = true;
    }

    m_resumeAfterAction = false;
    setPauseReason(reason);
    setMode(m_currentAction.isEmpty() ? Paused : Pausing);
}

void ExecutionController::setResumeGuard(const QString &reason)
{
    if (m_resumeBlockedReason == reason)
        return;
    m_resumeBlockedReason = reason;
    emit resumeBlockedReasonChanged();
}

void ExecutionController::clearResumeGuard()
{
    setResumeGuard(QString());
}

void ExecutionController::requestResume()
{
    if (!AuthManager::permit(QStringLiteral("run.execute"), QStringLiteral("继续执行"))) {
        setPauseReason(QStringLiteral("当前用户无权继续执行"));
        emit actionRejected(QStringLiteral("resume"), pauseReason());
        return;
    }
    if (!m_resumeBlockedReason.isEmpty()) {
        setPauseReason(m_resumeBlockedReason);
        emit actionRejected(QStringLiteral("resume"), m_resumeBlockedReason);
        return;
    }
    if (m_mode != Pausing && m_mode != Paused)
        return;

    m_manualPauseActive = false;
    if (m_holdActive) {
        m_holdPauseActive = true;
        setPauseReason(QStringLiteral("保持条件仍有效，不能恢复"));
        return;
    }

    setPauseReason(QString());
    m_holdPauseActive = false;
    if (!m_currentAction.isEmpty() && m_mode == Pausing) {
        m_resumeAfterAction = true;
        setMode(Resuming);
        return;
    }

    m_resumeAfterAction = false;
    setMode(Resuming);
    setMode(Running);
}

void ExecutionController::stop()
{
    m_holdPauseActive = false;
    m_manualPauseActive = false;
    m_resumeAfterAction = false;
    setPauseReason(QString());
    if (!m_currentAction.isEmpty()) {
        m_currentAction.clear();
        emit currentActionChanged();
        emit executionStateChanged();
    }
    setMode(Stopped);
}

bool ExecutionController::beginAction(const QString &actionName)
{
    if (!AuthManager::permit(QStringLiteral("run.execute"),
                             QStringLiteral("执行设备动作：%1").arg(actionName))) {
        return false;
    }
    if (!canExecute() || actionName.isEmpty())
        return false;

    m_currentAction = actionName;
    emit currentActionChanged();
    emit executionStateChanged();
    return true;
}

void ExecutionController::completeAction()
{
    if (m_currentAction.isEmpty())
        return;

    m_currentAction.clear();
    emit currentActionChanged();
    emit executionStateChanged();

    if (m_resumeAfterAction) {
        m_resumeAfterAction = false;
        setMode(Running);
    } else if (m_mode == Pausing) {
        setMode(Paused);
    }
}

bool ExecutionController::waitForExecute(int timeoutMs)
{
    if (canExecute())
        return true;
    if (m_mode == Stopped)
        return false;

    QDeadlineTimer deadline(QDeadlineTimer::Forever);
    if (timeoutMs >= 0)
        deadline = QDeadlineTimer(timeoutMs, Qt::PreciseTimer);
    while (!canExecute()) {
        if (m_mode == Stopped)
            return false;
        if (timeoutMs >= 0 && deadline.hasExpired())
            return false;

        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        connect(this, &ExecutionController::modeChanged,
                &loop, &QEventLoop::quit);
        connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        const qint64 remaining = deadline.remainingTime();
        timer.start(timeoutMs < 0 ? 100 : static_cast<int>(qMax<qint64>(1, remaining)));
        loop.exec();
    }
    return true;
}

void ExecutionController::setMode(Mode mode)
{
    if (m_mode == mode)
        return;
    m_mode = mode;
    emit modeChanged();
    emit executionStateChanged();
}

void ExecutionController::setPauseReason(const QString &reason)
{
    if (m_pauseReason == reason)
        return;
    m_pauseReason = reason;
    emit pauseReasonChanged();
}
