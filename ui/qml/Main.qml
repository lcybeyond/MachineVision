import QtQuick
import com.lcy.theme
import com.lcy.language
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.authManager
import com.lcy.algorithmManager
import "components"
import "pages"
pragma ComponentBehavior: Bound

ApplicationWindow {
    id: root

    width: 1280
    height: 800
    minimumWidth: 1080
    minimumHeight: 680
    visible: true
    title: "MachineVision"
    color: Theme.canvas

    palette.window: Theme.canvas
    palette.windowText: Theme.textPrimary
    palette.base: Theme.input
    palette.alternateBase: Theme.surface
    palette.text: Theme.textPrimary
    palette.button: Theme.control
    palette.buttonText: Theme.textPrimary
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.textOnAccent
    palette.mid: Theme.borderStrong
    palette.midlight: Theme.border
    palette.dark: Theme.borderStrong
    palette.shadow: Theme.borderStrong
    palette.toolTipBase: Theme.surfaceRaised
    palette.toolTipText: Theme.textPrimary
    palette.placeholderText: Theme.textMuted

    readonly property bool workspaceVisible: AuthManager.authenticated
                                                && !AuthManager.passwordChangeRequired

    // 启动加载进度
    property bool startupDone: false
    property real startupProgress: 0
    property string startupStatus: Language.text("正在加载主题与配置...")
    property int startupTicks: 0
    readonly property bool workspaceReady: !workspaceVisible
                                             || (workspaceLoader.status === Loader.Ready
                                                 && workspaceMainContent !== null
                                                 && workspaceMainContent.initialized === true)

    // 关闭时先展示资源回收进度，清理完再退出
    property bool shutdownStarted: false
    property bool shutdownComplete: false
    property bool shutdownCleanupDone: false
    property real shutdownProgress: 0
    property string shutdownStatus: Language.text("正在停止 IO 轮询...")
    // 工作区组件初始化后注入主内容对象，退出时用于回收资源
    property var workspaceMainContent: null

    function cleanupResources() {
        if (shutdownCleanupDone)
            return
        shutdownCleanupDone = true
        shutdownStatus = Language.text("正在回收脚本、连接与日志资源...")
        if (workspaceMainContent && workspaceMainContent.shutdown)
            workspaceMainContent.shutdown()
        Logger.setStatus(Language.text("资源回收完成"))
    }

    Timer {
        id: startupTimer
        // 启动阶段快速推进；阶段仅用于展示，不人为停留
        interval: 80
        repeat: true
        running: !root.startupDone
        onTriggered: {
            root.startupTicks += 1
            if (root.workspaceVisible && !root.workspaceReady) {
                root.startupProgress = Math.min(0.9, root.startupProgress + 0.06)
                root.startupStatus = workspaceLoader.status !== Loader.Ready
                        ? Language.text("正在构建工作区...")
                        : Language.text("正在初始化管理器与脚本引擎...")
                // 初始化异常缓慢时也保留可见进度，不阻塞界面
                if (root.startupTicks > 100)
                    root.startupStatus = Language.text("正在等待工作区初始化...")
                return
            }
            // 工作区已就绪（或未登录，无需构建工作区）时完成
            root.startupProgress = Math.min(1, root.startupProgress + 0.3)
            root.startupStatus = root.startupProgress >= 1
                    ? Language.text("就绪")
                    : Language.text("正在准备就绪...")
            if (root.startupProgress >= 1) {
                startupTimer.stop()
                startupFinishTimer.start()
            }
        }
    }

    Timer {
        id: startupFinishTimer
        interval: 220
        onTriggered: root.startupDone = true
    }

    Timer {
        id: shutdownTimer
        // 资源回收阶段快速推进；实际清理完成后退出
        interval: 90
        repeat: true
        onTriggered: {
            if (root.shutdownProgress < 0.2) {
                root.shutdownProgress = 0.2
                root.shutdownStatus = Language.text("正在停止 IO 轮询...")
            } else if (root.shutdownProgress < 0.4) {
                root.shutdownProgress = 0.4
                root.shutdownStatus = Language.text("正在停止状态机与执行器...")
            } else if (root.shutdownProgress < 0.62) {
                root.shutdownProgress = 0.62
                root.shutdownStatus = Language.text("正在断开相机与连接...")
            } else if (root.shutdownProgress < 0.84) {
                root.shutdownProgress = 0.84
                root.shutdownStatus = Language.text("正在释放脚本与界面资源...")
            } else if (root.shutdownProgress < 0.98) {
                root.shutdownProgress = 0.98
                root.shutdownStatus = Language.text("正在写入日志...")
            } else {
                root.shutdownProgress = 1
                shutdownTimer.stop()
                root.cleanupResources()
                root.shutdownComplete = true
                shutdownQuitTimer.start()
            }
        }
    }

    Timer {
        id: shutdownQuitTimer
        interval: 260
        onTriggered: Qt.quit()
    }

    Loader {
        id: workspaceLoader
        anchors.fill: parent
        active: root.workspaceVisible
        sourceComponent: workspaceComponent
    }

    Component {
        id: workspaceComponent

        ColumnLayout {
            anchors.fill: parent
            spacing: 0
            property alias mainContentRef: mainContent

            Component.onCompleted: root.workspaceMainContent = mainContent
            Component.onDestruction: {
                if (root.workspaceMainContent === mainContent)
                    root.workspaceMainContent = null
            }

            TopBar {
                id: topBar
                activeRecipeName: mainContent.activeRecipeName
                Layout.fillWidth: true
                Layout.preferredHeight: 56
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.border
            }

            MainContent {
                id: mainContent
                Layout.fillWidth: true
                Layout.fillHeight: true
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.border
            }

            BottomBar {
                id: bottomBar
                Layout.fillWidth: true
                Layout.preferredHeight: 36
                productionStore: mainContent.productionStoreRef
                stateMachineRunner: mainContent.stateMachineRunnerRef
            }

            Connections {
                target: bottomBar
                function onDiagnosticsRequested() { mainContent.changeIndex(9) }
            }

            Connections {
                target: topBar
                function onSwitchPage(index) { mainContent.changeIndex(index) }
            }
        }
    }

    LoginPage {
        id: loginPage
        objectName: "loginPage"
        anchors.fill: parent
        visible: !root.workspaceVisible
    }

    AppLoadingOverlay {
        id: startupOverlay
        title: "MachineVision"
        status: root.startupStatus
        progress: root.startupProgress
        visible: !root.startupDone || opacity > 0
        opacity: root.startupDone ? 0 : 1
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationNormal; easing.type: Easing.OutCubic }
        }
    }

    AppLoadingOverlay {
        id: shutdownOverlay
        title: "MachineVision"
        status: root.shutdownStatus
        progress: root.shutdownProgress
        closing: true
        visible: root.shutdownStarted
    }

    TapHandler {
        onTapped: AuthManager.touchSession()
    }

    Shortcut {
        sequence: "Ctrl+Shift+L"
        onActivated: Language.toggle()
    }

    onClosing: function(close) {
        if (root.shutdownComplete)
            return
        close.accepted = false
        if (root.shutdownStarted)
            return
        root.shutdownStarted = true
        root.shutdownProgress = 0
        root.shutdownStatus = Language.text("正在停止 IO 轮询...")
        shutdownTimer.start()
    }

    Component.onCompleted: {
        Logger.setStatus("主窗口初始化完成")
        startupTimer.start()
    }
}
