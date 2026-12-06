#include "StateMachineActionWorker.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QMetaObject>

#include <functional>

StateMachineActionWorker::StateMachineActionWorker(QObject *parent)
    : QObject(parent)
{
}

StateMachineActionWorker::~StateMachineActionWorker()
{
    detachEngine();
}

bool StateMachineActionWorker::attachEngine(QObject *engine)
{
    if (m_engine == engine && isReady())
        return true;
    detachEngine();
    if (!engine)
        return false;

    m_homeThread = engine->thread();
    m_homeParent = engine->parent();
    if (engine->parent())
        engine->setParent(nullptr);
    QMetaObject::invokeMethod(engine, "moveToScriptThread", Qt::DirectConnection,
                              Q_ARG(QObject *, &m_thread));
    connect(engine, SIGNAL(scriptError(QString)), this,
            SIGNAL(engineError(QString)), Qt::QueuedConnection);
    m_thread.start();
    m_engine = engine;
    return m_thread.isRunning();
}

void StateMachineActionWorker::detachEngine(bool allowEventProcessing)
{
    if (!m_engine)
        return;

    setEngineCancelled(true);
    QObject *engine = m_engine;

    if (m_thread.isRunning()) {
        const QThread *home = m_homeThread;
        QMetaObject::invokeMethod(engine, [engine, home]() {
            if (home) {
                QMetaObject::invokeMethod(engine, "moveToScriptThread",
                                          Qt::DirectConnection,
                                          Q_ARG(QObject *,
                                                const_cast<QThread *>(home)));
            }
            QThread::currentThread()->quit();
        }, Qt::QueuedConnection);

        // 不能直接用 BlockingQueuedConnection：脚本线程可能正阻塞在
        // 到主线程的 BlockingQueuedConnection（如执行器 beginAction），
        // 双方互等会死锁。运行期等待时处理主线程事件让脚本线程能返回；
        // 析构阶段禁止重入事件循环，只做有上限的等待后退出了事。
        QElapsedTimer timer;
        timer.start();
        while (m_thread.isRunning() && timer.elapsed() < 5000) {
            if (allowEventProcessing
                    && !QCoreApplication::closingDown()) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            }
            m_thread.wait(10);
        }
        if (m_thread.isRunning()) {
            m_thread.quit();
            m_thread.wait(1000);
        }
    }
    if (m_homeParent && !engine->parent())
        engine->setParent(m_homeParent);
    m_engine = nullptr;
    cancelPending(m_epoch.load(std::memory_order_relaxed));
    m_homeThread = nullptr;
    m_homeParent.clear();
}

bool StateMachineActionWorker::isReady() const
{
    return m_engine && m_thread.isRunning();
}

bool StateMachineActionWorker::waitForIdle(int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (m_busy.load(std::memory_order_relaxed) && timer.elapsed() < timeoutMs) {
        // 脚本线程可能阻塞在到主线程的 BlockingQueuedConnection 上，
        // 因此等待期间必须继续处理主线程事件。
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
    }
    return !m_busy.load(std::memory_order_relaxed);
}

void StateMachineActionWorker::cancelPending(quint64 epoch)
{
    m_epoch.store(epoch, std::memory_order_relaxed);
    setEngineCancelled(true);
}

void StateMachineActionWorker::evaluateCondition(quint64 epoch, quint64 requestId,
                                                 const QString &condition,
                                                 const QVariantMap &context)
{
    postToEngine(epoch, requestId, [this, epoch, requestId, condition, context]() {
        if (!isCurrentEpoch(epoch))
            return;
        setEngineCancelled(false);
        const InvocationResult result = invokeScript(condition, context);
        emit conditionFinished(requestId, result.invoked,
                               result.value.toBool(), result.error, result.verdict);
    });
}

void StateMachineActionWorker::runAction(quint64 epoch, quint64 requestId,
                                         const QString &action,
                                         const QVariantMap &context,
                                         bool resetVerdict)
{
    postToEngine(epoch, requestId,
                 [this, epoch, requestId, action, context, resetVerdict]() {
        if (!isCurrentEpoch(epoch))
            return;
        setEngineCancelled(false);
        if (resetVerdict) {
            QMetaObject::invokeMethod(m_engine, "setVerdict", Qt::DirectConnection,
                                      Q_ARG(QString, QString()));
        }
        const InvocationResult result = invokeScript(action, context);
        emit actionFinished(requestId, result.invoked, result.value,
                            result.error, result.verdict);
    });
}

void StateMachineActionWorker::invokeFunction(quint64 epoch, quint64 requestId,
                                              const QString &function,
                                              const QVariantList &arguments)
{
    postToEngine(epoch, requestId, [this, epoch, requestId, function, arguments]() {
        if (!isCurrentEpoch(epoch))
            return;
        setEngineCancelled(false);
        QVariant value;
        bool invoked = false;
        QString error;
        QMetaObject::invokeMethod(m_engine, "callFunction", Qt::DirectConnection,
                                  Q_RETURN_ARG(QVariant, value), Q_ARG(QString, function),
                                  Q_ARG(QVariantList, arguments));
        error = m_engine->property("lastError").toString();
        invoked = error.isEmpty();
        emit functionFinished(requestId, invoked, error);
    });
}

StateMachineActionWorker::InvocationResult StateMachineActionWorker::invokeScript(
    const QString &code, const QVariantMap &context)
{
    InvocationResult result;
    const QString source = code.trimmed();
    if (!m_engine || source.isEmpty()) {
        result.error = m_engine ? QStringLiteral("脚本内容为空")
                                : QStringLiteral("脚本引擎未连接");
        return result;
    }

    bool hasFunction = false;
    const bool checked = QMetaObject::invokeMethod(
        m_engine, "hasFunction", Qt::DirectConnection,
        Q_RETURN_ARG(bool, hasFunction), Q_ARG(QString, source));
    if (checked && hasFunction) {
        result.invoked = QMetaObject::invokeMethod(
            m_engine, "callFunction", Qt::DirectConnection,
            Q_RETURN_ARG(QVariant, result.value), Q_ARG(QString, source),
            Q_ARG(QVariantList, QVariantList{context}));
    } else {
        result.invoked = QMetaObject::invokeMethod(
            m_engine, "evaluateWithContext", Qt::DirectConnection,
            Q_RETURN_ARG(QVariant, result.value), Q_ARG(QString, source),
            Q_ARG(QVariantMap, context));
    }
    result.error = m_engine->property("lastError").toString();
    result.verdict = m_engine->property("verdict").toString();
    result.invoked = result.invoked && result.error.isEmpty();
    return result;
}

void StateMachineActionWorker::postToEngine(quint64 epoch, quint64 requestId,
                                            const std::function<void()> &work)
{
    if (!m_engine || !m_thread.isRunning() || !isCurrentEpoch(epoch))
        return;
    QMetaObject::invokeMethod(m_engine, [this, epoch, requestId, work]() {
        Q_UNUSED(requestId)
        if (!isCurrentEpoch(epoch))
            return;
        m_busy.store(true, std::memory_order_relaxed);
        work();
        m_busy.store(false, std::memory_order_relaxed);
    }, Qt::QueuedConnection);
}

bool StateMachineActionWorker::isCurrentEpoch(quint64 epoch) const
{
    return m_epoch.load(std::memory_order_relaxed) == epoch;
}

void StateMachineActionWorker::setEngineCancelled(bool cancelled)
{
    if (!m_engine)
        return;
    QMetaObject::invokeMethod(m_engine, "setEvaluationCancelled", Qt::DirectConnection,
                              Q_ARG(bool, cancelled));
}
