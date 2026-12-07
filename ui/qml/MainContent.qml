// 主内容区：创建全局管理器，承载各功能页面，并处理页面之间的信号。

import QtQuick
import QtQuick.Layouts
import com.lcy.connectionManager
import com.lcy.algorithmManager
import com.lcy.cameraManager
import com.lcy.motionManager
import com.lcy.executionManager
import com.lcy.recipeManager
import com.lcy.productionStore
import com.lcy.authManager
import com.lcy.language
import com.lcy.theme
import "pages"
import "./logic/Focus.js" as Focus
import "./logic/ApplicationConfig.js" as AppConfig
pragma ComponentBehavior: Bound

Item {
    id: root
    objectName: "mainContent"

    property string activeRecipeName: "默认配置"
    property string activeProductCode: ""
    property string productionRunId: ""
    property string productionRunStartedAt: ""

    // 底部状态栏显示应用状态所需的引用（页面内 id 不是属性）
    readonly property var productionStoreRef: productionStore
    readonly property var stateMachineRunnerRef: stateMachineRunner
    readonly property var inspectionResultStoreRef: inspectionResultStore
    property bool initialized: false
    property int startupPage: -1
    // 本轮运行开始时的告警计数；只拦截本轮运行产生的告警/错误
    property int runStartErrorCount: 0
    property int runStartWarningCount: 0
    property bool shutdownDone: false
    property real pageEnterOffset: 0

    // ---------------------------------------------------------------------
    // Managers
    // ---------------------------------------------------------------------

    ConnectionManager {
        id: connectionManager
        objectName: "connectionManager"
    }

    MotionManager {
        id: motionManager
        objectName: "motionManager"
        connectionManager: connectionManager
    }

    PluginManager {
        id: pluginManager
    }

    CameraManager {
        id: cameraManager
        objectName: "cameraManager"
        pluginManager: pluginManager
    }

    property var cameraRecipeManager: CameraRecipeManager {
        id: cameraRecipeManagerInstance
    }

    ApplicationRecipeManager {
        id: applicationRecipeManager
        objectName: "applicationRecipeManager"
    }

    PostgresStore {
        id: productionStore
        objectName: "productionStore"
    }

    ExecutionController {
        id: executionController
        objectName: "executionController"
    }

    property var stateMachineScriptEngine: null

    StateMachineRunner {
        id: stateMachineRunner
        objectName: "stateMachineRunner"
        scriptEngine: root.stateMachineScriptEngine
        executionController: executionController
    }

    IoSignalRouter {
        id: ioSignalRouter
        executionController: executionController
        // IO 映射需要真实读取 PLC 寄存器；没有绑定或连接未就绪时轮询会直接跳过。
        connectionManager: connectionManager
        polling: true
    }

    Connections {
        target: ioSignalRouter
        // 掉线或读取超时会让 IO 映射静默失效，必须进运行日志让操作员看到。
        function onPollFailed(connection, error) {
            Logger.logError("IO 轮询失败：" + connection + " " + error)
        }

        function onBindingsChanged() {
            Logger.logInfo("IO 映射已加载：" + ioSignalRouter.bindings.length + " 条")
        }

        // IO 绑定的「状态机事件」：完全由 IO 语义设置里的 eventName 决定，
        // 代码不写死事件名。上升沿时自动启动（若未运行）并投递该事件。
        function onStateEventTriggered(bindingId, eventName, active) {
            if (!active || eventName === "")
                return
            Logger.logInfo("IO 事件：" + eventName)
            if (!stateMachineRunner || !stateMachineRunner.loaded)
                return
            if (!stateMachineRunner.running && !stateMachineRunner.faulted) {
                if (inspectionResultStore)
                    inspectionResultStore.clear()
                stateMachineRunner.start()
            }
            stateMachineRunner.postEvent(eventName, ({}))
        }
    }

    property var algoManager: AlgorithmManager {
        id: algorithmManager
        objectName: "algorithmManager"
    }

    property var globalVarMgr: GlobalVariableManager {
        id: globalVariableManager
        objectName: "globalVariableManager"
    }

    property var inspectionResultStore: InspectionResultStore {
        id: inspectionResultStore
        objectName: "inspectionResultStore"
    }

    property var scriptManager: ScriptManager {
        id: scriptManagerInstance
        algorithmManager: algorithmManager
        connectionMgr: connectionManager
        cameraManager: cameraManager
        globalVariableManager: globalVariableManager
        logger: Logger
        executionController: executionController
        productionStore: productionStore
        motionManager: motionManager
    }

    // ---------------------------------------------------------------------
    // Lifecycle and public functions
    // ---------------------------------------------------------------------

    Component.onCompleted: {
        initializeDefaults()
        // 仅应用主程序注入 startupPage（测试/截图工具没有该属性）
        if (startupPage >= 0 && startupPage <= 10)
            changeIndex(startupPage)
        initialized = true
        updateResumeGuard()
    }

    function updateResumeGuard() {
        if (!executionController)
            return
        // 告警被清空后重新建立基线，之后新产生的告警仍然会拦截恢复
        if (Logger.errorCount === 0 && Logger.warningCount === 0) {
            runStartErrorCount = 0
            runStartWarningCount = 0
        }
        var newErrors = Logger.errorCount - root.runStartErrorCount
        var newWarnings = Logger.warningCount - root.runStartWarningCount
        if (newErrors > 0) {
            executionController.setResumeGuard("本轮运行存在未处理的错误，请先确认/清空告警再恢复执行")
        } else if (newWarnings > 0) {
            executionController.setResumeGuard("本轮运行存在未确认的警告，请先确认/清空告警再恢复执行")
        } else {
            executionController.clearResumeGuard()
        }
    }

    function shutdown() {
        if (shutdownDone)
            return
        shutdownDone = true
        AuthManager.setSessionBusy(false)
        // 先停 IO 轮询：析构/退出过程中 stop() 会处理事件，避免定时器回调碰已销毁对象
        if (ioSignalRouter)
            ioSignalRouter.polling = false
        if (stateMachineRunner)
            stateMachineRunner.stop()
        if (executionController)
            executionController.stop()
        Logger.setStatus(Language.text("主工作区资源已回收"))
    }

    Component.onDestruction: root.shutdown()

    // 页面索引：0 运行，1 配方，2 连接，3 相机，4 运动，5 脚本，6 状态机，
    // 7 数据库，8 用户，9 诊断，10 全局变量（导航上位于"运行"之后）。
    function changeIndex(index) {
        if (contentLayout.currentIndex === index)
            return
        // 先清掉旧页面的焦点，否则隐藏页面里的输入框仍会接收键盘输入
        Focus.clearActiveFocus(contentLayout.Window.window)
        // 页面切换：先淡出/下移，再切换内容并淡入上移；只做短时过渡，不阻塞操作
        pageContainer.opacity = 0
        root.pageEnterOffset = 8
        contentLayout.currentIndex = index
        pageEnterAnimation.restart()
    }

    ParallelAnimation {
        id: pageEnterAnimation
        NumberAnimation {
            target: pageContainer
            property: "opacity"
            to: 1
            duration: Theme.durationNormal
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            target: root
            property: "pageEnterOffset"
            to: 0
            duration: Theme.durationNormal
            easing.type: Easing.OutCubic
        }
    }

    function initializeDefaults() {
        // 先注入状态机运行器与检测结果存储：执行引擎创建时才能拿到对应依赖
        scriptManagerInstance.setStateMachineRunner(stateMachineRunner)
        scriptManagerInstance.setInspectionResultStore(inspectionResultStore)
        stateMachineScriptEngine = scriptManagerInstance.createExecutionEngine()
        algorithmManager.createAlgorithm("边缘检测", "default")
        algorithmManager.createAlgorithm("缺陷识别", "default")

        // 默认 PLC 连接指向设备模拟器端口，便于开箱验证 IO 启动与结果回传
        connectionManager.createConnection("modbus1", "modbusTcp", {
            ip: "127.0.0.1",
            port: 15020,
            slaveId: 1
        })
        connectionManager.createConnection("serial1", "serial", {
            port: "COM1",
            baudRate: 115200,
            dataBits: 8,
            stopBits: "1",
            parity: "None"
        })

        // 默认演示相机：640x480 模拟相机，脚本里用 capture("camera1")
        cameraManager.createCamera("camera1", "builtin.simulator", "",
                                   { width: 640, height: 480 })
        cameraManager.connectCamera("camera1")

        const globalVarsPath = FileConfig.scriptDir() + "/GlobalVars.json"
        if (FileConfig.readFile(globalVarsPath) !== "")
            globalVariableManager.loadFromFile(globalVarsPath)

        Logger.setStatus("连接管理初始化完成")
        if (productionStore.enabled)
            productionStore.connectDatabase()
    }

    // 页面内 id 不是属性，显式组装成对象交给序列化模块
    function applicationConfigContext() {
        return {
            cameraManager: cameraManager,
            algorithmManager: algorithmManager,
            globalVariableManager: globalVariableManager,
            executionController: executionController,
            stateMachineRunner: stateMachineRunner,
            motionManager: motionManager,
            runPage: runPage,
            connectionPage: connectionPage,
            stateMachinePage: stateMachinePage,
            scriptPage: scriptPage,
            scriptManagerInstance: scriptManagerInstance
        }
    }

    function captureApplicationConfiguration() {
        return AppConfig.captureConfiguration(applicationConfigContext(), FileConfig)
    }

    function startProductionRun(pointCount) {
        if (!productionStore.enabled)
            return
        if (productionRunId !== "")
            finishProductionRun([], false, true)

        productionRunId = productionStore.newRunId()
        productionRunStartedAt = productionStore.currentTimestamp()
        productionStore.beginProductionRun({
            runId: productionRunId,
            machineName: productionStore.machineName,
            stationName: productionStore.stationName,
            recipeName: activeRecipeName,
            productCode: activeProductCode,
            operatorId: AuthManager.currentUserId,
            operatorName: AuthManager.currentDisplayName,
            startedAt: productionRunStartedAt,
            totalPoints: pointCount
        })
    }

    function recordProductionPoint(result) {
        if (!productionStore.enabled)
            return
        if (productionRunId === "")
            startProductionRun(stateMachineRunner.pointCount)

        productionStore.recordInspection({
            runId: productionRunId,
            machineName: productionStore.machineName,
            stationName: productionStore.stationName,
            recipeName: activeRecipeName,
            productCode: activeProductCode,
            operatorId: AuthManager.currentUserId,
            operatorName: AuthManager.currentDisplayName,
            pointId: result.id || "",
            pointIndex: Number(result.index),
            x: Number(result.x),
            y: Number(result.y),
            z: Number(result.z),
            verdict: result.verdict || (result.ok ? "OK" : "NG"),
            ok: result.ok === true,
            error: result.error || "",
            imagePath: result.imagePath || "",
            measuredAt: productionStore.currentTimestamp(),
            startedAt: productionRunStartedAt,
            payload: {
                machineState: stateMachineRunner.currentState,
                phase: result.phase || "",
                imageWidth: result.imageWidth || 0,
                imageHeight: result.imageHeight || 0
            }
        })
    }

    function finishProductionRun(results, success, aborted) {
        if (!productionStore.enabled || productionRunId === "")
            return
        var okPoints = 0
        var items = results || []
        for (var i = 0; i < items.length; ++i) {
            if (items[i].ok === true)
                okPoints += 1
        }
        productionStore.finishProductionRun({
            runId: productionRunId,
            machineName: productionStore.machineName,
            stationName: productionStore.stationName,
            recipeName: activeRecipeName,
            productCode: activeProductCode,
            operatorId: AuthManager.currentUserId,
            operatorName: AuthManager.currentDisplayName,
            startedAt: productionRunStartedAt,
            finishedAt: productionStore.currentTimestamp(),
            totalPoints: items.length,
            okPoints: okPoints,
            ngPoints: items.length - okPoints,
            success: success === true,
            aborted: aborted === true
        })
        productionRunId = ""
        productionRunStartedAt = ""
    }

    function applyApplicationConfiguration(configuration) {
        return AppConfig.applyConfiguration(applicationConfigContext(), configuration,
                                            FileConfig, Logger)
    }

    // ---------------------------------------------------------------------
    // Pages
    // ---------------------------------------------------------------------

    Item {
        id: pageContainer
        anchors.fill: parent
        opacity: 1
        transform: Translate { y: root.pageEnterOffset }

        StackLayout {
            id: contentLayout
            anchors.fill: parent
            currentIndex: 0

        RunPage {
            id: runPage
            objectName: "runPage"
            ioRouter: ioSignalRouter
            productionStore: productionStore
            scriptMgr: scriptManagerInstance
            executionController: executionController
            stateMachineRunner: stateMachineRunner
            inspectionStore: inspectionResultStore
            Layout.fillWidth: true
            Layout.fillHeight: true
        }

        RecipePage {
            id: recipePage
            objectName: "recipePage"
            recipeMgr: applicationRecipeManager
            onRecipeSaved: runPage.markLayoutSaved()
            captureConfiguration: function() {
                return root.captureApplicationConfiguration()
            }
            applyConfiguration: function(configuration) {
                return root.applyApplicationConfiguration(configuration)
            }
            Layout.fillWidth: true
            Layout.fillHeight: true
        }

        ConnectionPage {
            id: connectionPage
            objectName: "connectionPage"
            connMgr: connectionManager
            cameraMgr: cameraManager
            Layout.fillWidth: true
            Layout.fillHeight: true
        }

        CameraPage {
            cameraMgr: cameraManager
            recipeMgr: root.cameraRecipeManager
            Layout.fillWidth: true
            Layout.fillHeight: true
        }

        MotionPage {
            id: motionPage
            objectName: "motionPage"
            motionManager: motionManager
            Layout.fillWidth: true
            Layout.fillHeight: true
        }

        ScriptPage {
            id: scriptPage
            objectName: "scriptPage"
            Layout.fillWidth: true
            Layout.fillHeight: true
        }

        StateMachinePage {
            id: stateMachinePage
            objectName: "stateMachinePage"
            executionController: executionController
            stateMachineRunner: stateMachineRunner
            inspectionStore: inspectionResultStore
            ioRouter: ioSignalRouter
            connectionManager: connectionManager
            motionManager: motionManager
            Layout.fillWidth: true
            Layout.fillHeight: true
        }

        DatabasePage {
            id: databasePage
            objectName: "databasePage"
            store: productionStore
            Layout.fillWidth: true
            Layout.fillHeight: true
        }

        UsersPage {
            id: usersPage
            objectName: "usersPage"
            Layout.fillWidth: true
            Layout.fillHeight: true
        }
        DiagnosticsPage {
            id: diagnosticsPage
            recipeMgr: applicationRecipeManager
            cameraMgr: cameraManager
            connectionMgr: connectionManager
            productionStore: productionStore
            Layout.fillWidth: true
            Layout.fillHeight: true
        }

        GlobalVariablesPage {
            id: globalVariablesPage
            objectName: "globalVariablesPage"
            globalVarMgr: globalVariableManager
            Layout.fillWidth: true
            Layout.fillHeight: true
        }

        }
    }

    // ---------------------------------------------------------------------
    // Signal wiring
    // ---------------------------------------------------------------------

    Connections {
        target: Logger
        function onCountersChanged() {
            root.updateResumeGuard()
        }
    }

    Connections {
        target: runPage

        function onModifyScriptMgr(count) {
            scriptPage.scriptEngine = scriptManagerInstance.engineAt(count)
        }
    }

    Connections {
        target: recipePage

        function onRecipeApplied(recipeName, productCode) {
            root.activeRecipeName = recipeName
            root.activeProductCode = productCode
            Logger.setStatus("已应用整机配方：" + recipeName)
        }
    }

    Connections {
        target: executionController

        function onModeChanged() {
            var reason = executionController.pauseReason
            AuthManager.setSessionBusy(executionController.mode !== 0)
            Logger.setStatus("执行模式：" + executionController.modeText
                             + (reason === "" ? "" : " · " + reason))
        }

        function onActionRejected(action, reason) {
            if (action === "resume")
                Logger.setStatus(reason)
        }
    }

    Connections {
        target: stateMachineRunner

        function onRunningChanged() {
            if (stateMachineRunner.running) {
                root.runStartErrorCount = Logger.errorCount
                root.runStartWarningCount = Logger.warningCount
                root.updateResumeGuard()
            }
        }

        function onLogMessage(message) {
            Logger.append(message)
        }

        function onErrorOccurred(message) {
            Logger.logError("状态机：" + message)
        }

        function onArrayScanStarted(pointCount) {
            root.startProductionRun(pointCount)
        }

        function onArrayPointCompleted(result) {
            root.recordProductionPoint(result)
        }

        function onArrayScanFinished(results, success, aborted) {
            root.finishProductionRun(results, success, aborted)
        }
    }

    Connections {
        target: Logger

        function onEntryLogged(timestamp, level, source, message) {
            if (productionStore.enabled)
                productionStore.recordLog(timestamp, level, source, message)
        }
    }
}
