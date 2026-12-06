#ifndef STATEMACHINERUNNER_H
#define STATEMACHINERUNNER_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QQueue>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class ExecutionController;
class StateMachineActionWorker;

class StateMachineRunner : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QObject* scriptEngine READ scriptEngine WRITE setScriptEngine
               NOTIFY scriptEngineChanged)
    Q_PROPERTY(QObject* executionController READ executionController
               WRITE setExecutionController NOTIFY executionControllerChanged)
    Q_PROPERTY(QString machineName READ machineName NOTIFY loadedChanged)
    Q_PROPERTY(QString currentState READ currentState NOTIFY currentStateChanged)
    // 当前活动状态链（层次状态：根 → 叶）
    Q_PROPERTY(QStringList activeStates READ activeStates NOTIFY activeStatesChanged)
    Q_PROPERTY(QStringList activeLeafStates READ activeLeafStates NOTIFY activeStatesChanged)
    Q_PROPERTY(QString currentStateTitle READ currentStateTitle NOTIFY currentStateChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY loadedChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    // 故障锁存：动作超时/进入动作失败/阵列扫描停止等故障后为 true，
    // 需操作员确认故障后才能再次启动或从当前状态恢复。
    Q_PROPERTY(bool faulted READ faulted NOTIFY faultedChanged)
    Q_PROPERTY(QString faultCode READ faultCode NOTIFY faultCodeChanged)
    // 最近故障历史：时间、故障码、消息、发生状态（最多 50 条）
    Q_PROPERTY(QVariantList faultHistory READ faultHistory NOTIFY faultHistoryChanged)
    Q_PROPERTY(bool arrayScanActive READ arrayScanActive NOTIFY arrayScanStateChanged)
    Q_PROPERTY(bool actionBusy READ actionBusy NOTIFY actionBusyChanged)
    Q_PROPERTY(int currentPointIndex READ currentPointIndex NOTIFY arrayScanStateChanged)
    Q_PROPERTY(int pointCount READ pointCount NOTIFY arrayScanStateChanged)
    Q_PROPERTY(QVariantList scanResults READ scanResults NOTIFY scanResultsChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    // 单个动作/条件的最长执行时间；超时按故障停机，防止脚本卡死拖住流程
    Q_PROPERTY(int actionTimeoutMs READ actionTimeoutMs WRITE setActionTimeoutMs
               NOTIFY actionTimeoutMsChanged)
    // 空跑：只推进状态和迁移，不执行脚本动作
    Q_PROPERTY(bool dryRun READ dryRun WRITE setDryRun NOTIFY dryRunChanged)
    // 单步：启用后事件只在调用 step() 时处理，处理完一个事件继续等待
    Q_PROPERTY(bool stepMode READ stepMode WRITE setStepMode NOTIFY stepModeChanged)
    Q_PROPERTY(bool stepWaiting READ stepWaiting NOTIFY stepWaitingChanged)
    // 计数器：本次启动的周期数、每个状态进入次数
    Q_PROPERTY(int cycleCount READ cycleCount NOTIFY cycleCountChanged)
    Q_PROPERTY(QVariantMap stateVisitCounts READ stateVisitCounts NOTIFY countersChanged)
    // 状态机脚本引擎的结果图/判定镜像：引擎在动作线程执行，QML 不能直接绑定它，
    // 由 runner 通过队列更新这两个主线程属性供运行页图像窗口使用
    Q_PROPERTY(QString resultImageUrl READ resultImageUrl NOTIFY resultImageUrlChanged)
    Q_PROPERTY(QString verdict READ verdict NOTIFY verdictChanged)

public:
    explicit StateMachineRunner(QObject *parent = nullptr);
    ~StateMachineRunner() override;

    QObject *scriptEngine() const { return m_scriptEngine; }
    void setScriptEngine(QObject *engine);
    QObject *executionController() const;
    void setExecutionController(QObject *controller);

    QString machineName() const { return m_machineName; }
    QString currentState() const { return m_currentStateId; }
    QStringList activeStates() const;
    QStringList activeLeafStates() const { return m_activeLeafIds; }
    QString currentStateTitle() const;
    bool loaded() const { return m_loaded; }
    bool running() const { return m_running; }
    bool faulted() const { return m_faulted; }
    QString faultCode() const { return m_faultCode; }
    QVariantList faultHistory() const { return m_faultHistory; }
    bool arrayScanActive() const { return m_arrayScanActive; }
    bool actionBusy() const { return m_actionBusy; }
    int currentPointIndex() const { return m_scanIndex; }
    QString scanPhase() const;
    int pointCount() const { return m_scanQueue.size(); }
    QVariantList scanResults() const { return m_scanResults; }
    QString resultImageUrl() const { return m_resultImageUrl; }
    QString verdict() const { return m_verdict; }
    QString lastError() const { return m_lastError; }
    int actionTimeoutMs() const { return m_actionTimeoutMs; }
    void setActionTimeoutMs(int timeoutMs);
    bool dryRun() const { return m_dryRun; }
    void setDryRun(bool dryRun);
    bool stepMode() const { return m_stepMode; }
    void setStepMode(bool stepMode);
    bool stepWaiting() const { return m_stepWaiting; }
    Q_INVOKABLE void step();
    int cycleCount() const { return m_cycleCount; }
    QVariantMap stateVisitCounts() const { return m_stateVisitCounts; }

    Q_INVOKABLE bool loadDocument(const QString &json);
    Q_INVOKABLE bool start();
    // 从指定状态开始（用于恢复上次状态）；仍会执行该状态的进入动作
    Q_INVOKABLE bool startFromState(const QString &stateId);
    // 从状态的阵列扫描中间点位恢复：跳过前 scanIndex 个点，保留已有结果
    Q_INVOKABLE bool startFromStateWithScan(const QString &stateId, int scanIndex,
                                            const QVariantList &previousResults);
    // 恢复完整并行活动叶集合；scanPhase 预留点位内阶段（move/settle/capture）
    Q_INVOKABLE bool startFromActiveLeaves(const QStringList &leaves, int scanIndex,
                                           const QVariantList &previousResults,
                                           const QString &scanPhase = QString());
    // 从当前状态继续（故障排除后使用，不重置到初始状态）
    Q_INVOKABLE bool resumeFromCurrentState();
    // 故障确认：清故障锁存，但保留当前状态供恢复
    Q_INVOKABLE bool acknowledgeFault();
    Q_INVOKABLE void clearFaultHistory();
    Q_INVOKABLE bool postEvent(const QString &event,
                               const QVariantMap &payload = {});
    Q_INVOKABLE void stop();
    Q_INVOKABLE void reset();

signals:
    void scriptEngineChanged();
    void executionControllerChanged();
    void loadedChanged();
    void runningChanged();
    void faultedChanged();
    void faultCodeChanged();
    void faultHistoryChanged();
    void currentStateChanged();
    void activeStatesChanged();
    void arrayScanStateChanged();
    void scanPhaseChanged();
    void actionBusyChanged();
    void scanResultsChanged();
    void lastErrorChanged();
    void actionTimeoutMsChanged();
    void dryRunChanged();
    void stepModeChanged();
    void stepWaitingChanged();
    void cycleCountChanged();
    void countersChanged();
    void resultImageUrlChanged();
    void verdictChanged();
    void transitionTriggered(const QString &fromState, const QString &toState,
                             const QString &event);
    void arrayScanStarted(int pointCount);
    void arrayPointStarted(const QVariantMap &point);
    void arrayPointCompleted(const QVariantMap &result);
    void arrayScanFinished(const QVariantList &results, bool success, bool aborted);
    void errorOccurred(const QString &message);
    void logMessage(const QString &message);
    void eventProcessed(const QString &event, bool accepted, const QString &message);

private:
    struct ScanConfig {
        bool enabled{false};
        int settleMs{150};
        QString moveAction;
        QString captureAction;
        QString failurePolicy{QStringLiteral("continue")};
        QString imagePrefix{QStringLiteral("capture")};
        QVariantList points;
        QVariantList links;
    };

    struct StateDefinition {
        QString id;
        QString title;
        QString entryAction;
        QString exitAction;
        // 层次状态：父状态 id；父状态可以有自己的初始子状态
        QString parentId;
        QString initialChildId;
        bool parallel{false};
        int timeoutMs{0};
        QString timeoutEvent;
        ScanConfig scan;
    };

    struct TransitionDefinition {
        QString id;
        QString from;
        QString to;
        QString event;
        QString condition;
        QString action;
    };

    struct ActionResult {
        bool ok{true};
        QVariant value;
        QString error;
    };

    enum class ScanStage {
        Idle,
        Move,
        Settle,
        Capture
    };

    enum class ActionPurpose {
        None,
        StartEntry,
        TransitionCondition,
        TransitionExit,
        TransitionAction,
        TransitionEntry,
        PointMove,
        PointCapture
    };

    void setLoaded(bool loaded);
    void setRunning(bool running);
    void setFaulted(bool faulted);
    void recordStateVisit(const QString &stateId);
    void scheduleStateTimeout();
    void setCurrentState(const QString &stateId);
    void setLastError(const QString &message);
    void setArrayScanActive(bool active);
    void setScanStage(ScanStage stage);
    void setActionBusy(bool busy);

    void submitEntryAction(const QString &stateId, const QString &previousState,
                           ActionPurpose purpose,
                           const QString &commonAncestor = QString());
    void submitEntryActionForLeaves(const QStringList &leaves, const QString &previousState,
                                    ActionPurpose purpose,
                                    const QString &commonAncestor = QString());
    QStringList ancestorChain(const QString &stateId) const;
    QString entryLeafFor(const QString &stateId) const;
    QStringList entryLeavesFor(const QString &stateId) const;
    QString combinedEntryActionForLeaves(const QStringList &leaves,
                                         const QString &commonAncestor) const;
    QString combinedExitActionForLeaves(const QStringList &leaves,
                                        const QStringList &targetLeaves) const;
    void setActiveLeaves(const QStringList &leaves);
    QString commonAncestor(const QString &left, const QString &right) const;
    QString combinedEntryAction(const QString &leaf, const QString &commonAncestor) const;
    QString combinedExitAction(const QString &leaf, const QString &targetLeaf) const;
    void submitEventTransition();
    void submitNextTransitionCondition();
    void submitCondition(const QString &condition, const QVariantMap &context);
    void submitAction(ActionPurpose purpose, const QString &action,
                      const QVariantMap &context, const QString &description,
                      bool resetVerdict = false);
    void submitDirectActionResult(ActionPurpose purpose, const ActionResult &result,
                                  const QString &description);
    void submitPointMove();
    void submitPointCapture();
    void pumpEventQueue();
    void cancelPendingActions();
    void abortRun(const QString &message, const QString &code = QStringLiteral("FAULT"));
    void appendFaultHistory(const QString &code, const QString &message);
    void finishPendingEvent(bool accepted, const QString &message);
    quint64 nextRequestId();
    ActionResult actionResult(bool invoked, const QVariant &value,
                              const QString &error) const;
    QVariantMap machineContext(const QString &event, const QVariantMap &payload) const;
    QVariantMap pointContext(const QVariantMap &point) const;

    QVariantList orderedPoints(const ScanConfig &config) const;
    void startArrayScan();
    void continueArrayScan();
    void finishArrayScan(bool success, bool aborted);
    void recordPointFailure(const QVariantMap &point, const QString &phase,
                            const QString &error);
    void applyFailurePolicy(const QVariantMap &point);

private slots:
    // 接收脚本引擎（动作线程）通过队列传来的结果，更新主线程镜像
    void updateEngineResult(const QString &imageUrl, const QString &verdict);
    void onConditionFinished(quint64 requestId, bool invoked, bool result,
                             const QString &error, const QString &verdict);
    void onActionFinished(quint64 requestId, bool invoked, const QVariant &value,
                          const QString &error, const QString &verdict);
    void onFunctionFinished(quint64 requestId, bool invoked, const QString &error);
    void onActionTimeout();

private:
    struct QueuedEvent {
        QString event;
        QVariantMap payload;
    };

    QObject *m_scriptEngine{nullptr};
    StateMachineActionWorker *m_actionWorker{nullptr};
    ExecutionController *m_executionController{nullptr};
    QString m_machineName;
    QString m_initialStateId;
    QString m_currentStateId;
    QStringList m_activeLeafIds;
    QHash<QString, StateDefinition> m_states;
    QHash<QString, QString> m_parentByChild;
    QHash<QString, QStringList> m_childrenByParent;
    QStringList m_stateOrder;
    QList<TransitionDefinition> m_transitions;
    bool m_loaded{false};
    bool m_running{false};
    bool m_faulted{false};
    QString m_faultCode;
    QVariantList m_faultHistory;
    bool m_actionBusy{false};
    bool m_processingEvent{false};
    QString m_lastError;
    QString m_resultImageUrl;
    QString m_verdict;
    QMetaObject::Connection m_resultImageConnection;

    QQueue<QueuedEvent> m_eventQueue;
    ActionPurpose m_actionPurpose{ActionPurpose::None};
    quint64 m_epoch{1};
    quint64 m_activeRequestId{0};
    quint64 m_requestSequence{0};
    // 一次事件/迁移/动作链的在飞状态：集中在一个结构里，重置与排查都只有一处
    struct PendingRequest {
        QString event;
        QVariantMap payload;
        QVariantMap context;
        QList<TransitionDefinition> candidates;
        int index{0};
        TransitionDefinition current;
        QString previousState;
        QString targetState;
        QStringList affectedLeaves;
        QStringList targetLeaves;
        QString description;
        QVariantMap point;

        void resetAll()
        {
            event.clear();
            payload.clear();
            context.clear();
            candidates.clear();
            index = 0;
            current = TransitionDefinition{};
            previousState.clear();
            targetState.clear();
            affectedLeaves.clear();
            targetLeaves.clear();
            description.clear();
            point.clear();
        }
    };
    PendingRequest m_pending;

    QTimer m_scanTimer;
    QTimer m_actionTimeoutTimer;
    QTimer m_stateTimeoutTimer;
    bool m_dryRun{false};
    bool m_stepMode{false};
    bool m_stepWaiting{false};
    int m_cycleCount{0};
    QVariantMap m_stateVisitCounts;
    int m_actionTimeoutMs{60000};
    ScanStage m_scanStage{ScanStage::Idle};
    QString m_resumeScanPhase;
    ScanConfig m_activeScan;
    QVariantList m_scanQueue;
    QVariantList m_scanResults;
    int m_scanIndex{0};
    int m_resumeScanIndex{-1};
    QVariantList m_resumeScanResults;
    bool m_arrayScanActive{false};
    bool m_scanFailed{false};
};

#endif // STATEMACHINERUNNER_H
