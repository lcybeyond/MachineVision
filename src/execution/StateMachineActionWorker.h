#ifndef STATEMACHINEACTIONWORKER_H
#define STATEMACHINEACTIONWORKER_H

#include <QObject>
#include <QPointer>
#include <QThread>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

#include <functional>
#include <atomic>

class StateMachineActionWorker : public QObject
{
    Q_OBJECT

public:
    explicit StateMachineActionWorker(QObject *parent = nullptr);
    ~StateMachineActionWorker() override;

    bool attachEngine(QObject *engine);
    // allowEventProcessing=false 用于析构阶段：此时不能重入主线程事件循环
    void detachEngine(bool allowEventProcessing = true);
    bool isReady() const;

    void cancelPending(quint64 epoch);
    // 当前是否正在执行脚本/条件；stop() 用它等待动作收尾后再拆线程
    bool isBusy() const { return m_busy.load(std::memory_order_relaxed); }
    bool waitForIdle(int timeoutMs);
    void evaluateCondition(quint64 epoch, quint64 requestId,
                           const QString &condition, const QVariantMap &context);
    void runAction(quint64 epoch, quint64 requestId, const QString &action,
                   const QVariantMap &context, bool resetVerdict = false);
    void invokeFunction(quint64 epoch, quint64 requestId, const QString &function,
                        const QVariantList &arguments);

signals:
    void conditionFinished(quint64 requestId, bool invoked, bool result,
                           const QString &error, const QString &verdict);
    void actionFinished(quint64 requestId, bool invoked, const QVariant &value,
                        const QString &error, const QString &verdict);
    void functionFinished(quint64 requestId, bool invoked, const QString &error);
    void engineError(const QString &message);

private:
    struct InvocationResult {
        bool invoked{false};
        QVariant value;
        QString error;
        QString verdict;
    };

    InvocationResult invokeScript(const QString &code, const QVariantMap &context);
    void postToEngine(quint64 epoch, quint64 requestId, const std::function<void()> &work);
    bool isCurrentEpoch(quint64 epoch) const;
    void setEngineCancelled(bool cancelled);

    QThread m_thread;
    QThread *m_homeThread{nullptr};
    QPointer<QObject> m_homeParent;
    QObject *m_engine{nullptr};
    std::atomic<quint64> m_epoch{0};
    std::atomic_bool m_busy{false};
};

#endif // STATEMACHINEACTIONWORKER_H
