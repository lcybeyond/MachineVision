import QtQuick
import com.lcy.language
import com.lcy.theme
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.systemMonitor
import com.lcy.algorithmManager
import com.lcy.authManager
pragma ComponentBehavior: Bound

// 底部状态栏 —— 左侧系统资源，中间应用状态（级别色点 + 最近状态文本），
// 右侧关键状态摘要（用户 / 生产数据 / 状态机）与版本号。
Item {
    id: root

    // 由主窗口注入的应用对象；为 null 时显示"未启用/未加载"
    property var productionStore: null
    property var stateMachineRunner: null

    // 操作员看到告警后可以一键跳到诊断页
    signal diagnosticsRequested()

    SystemMonitor {
        id: sysMonitor
    }


    component ResourceMeter: RowLayout {
        id: meter
        property string title: ""
        property int percent: 0

        spacing: 5
        Layout.alignment: Qt.AlignVCenter
        visible: percent >= 0

        Label {
            text: meter.title
            font.pixelSize: 10
            color: Theme.textMuted
        }
        Rectangle {
            Layout.preferredWidth: 42
            Layout.preferredHeight: 5
            radius: 2.5
            color: Theme.border

            Rectangle {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: parent.width * (meter.percent / 100)
                radius: 2.5
                color: meter.percent > 80 ? Theme.danger
                       : meter.percent > 60 ? Theme.warning : Theme.accent
                Behavior on width { NumberAnimation { duration: Theme.durationSlow; easing.type: Easing.OutCubic } }
                Behavior on color { ColorAnimation { duration: Theme.durationSlow } }
            }
        }
        Label {
            text: meter.percent + "%"
            font.pixelSize: 10
            font.weight: Font.DemiBold
            color: meter.percent > 80 ? Theme.danger
                   : meter.percent > 60 ? Theme.warning : Theme.textSecondary
        }
    }

    Component.onCompleted: Logger.setStatus("状态栏初始化完成")

    // 状态级别 → 颜色/动画：info 用强调色并呼吸，warning/error 静态醒目
    readonly property color statusColor: {
        switch (Logger.statusLevel) {
        case "warning": return Theme.warning
        case "error":
        case "critical": return Theme.danger
        case "success": return Theme.success
        default: return Theme.accent
        }
    }
    readonly property bool statusBusy: Logger.statusLevel === "info"

    readonly property bool databaseEnabled: productionStore ? productionStore.enabled === true : false
    readonly property bool databaseConnected: productionStore ? productionStore.connected === true : false
    readonly property bool databaseConnecting: productionStore ? productionStore.connecting === true : false
    readonly property int databasePending: productionStore ? productionStore.pendingCount : 0

    readonly property string machineText: {
        if (!stateMachineRunnerVisible())
            return Language.text("未加载")
        if (stateMachineRunner.running === true)
            return stateMachineRunner.actionBusy === true
                    ? Language.text("动作执行中") : Language.text("运行中")
        return stateMachineRunner.loaded === true
                ? Language.text("已停止") : Language.text("未加载")
    }
    readonly property color machineColor: {
        if (!stateMachineRunnerVisible())
            return Theme.textMuted
        if (stateMachineRunner.running === true)
            return Theme.success
        return stateMachineRunner.loaded === true ? Theme.warning : Theme.textMuted
    }
    readonly property string machineTooltip: {
        if (!stateMachineRunnerVisible())
            return Language.text("未加载状态机")
        return Language.text("状态机状态") + "：" + machineText
    }

    function stateMachineRunnerVisible() {
        return stateMachineRunner !== null && stateMachineRunner !== undefined
    }

    // 紧凑状态摘要：色点 + 短文本 + 悬停提示
    component StatusChip: Item {
        id: chip
        property color dotColor: Theme.textMuted
        property string text: ""
        property string tooltip: ""
        property bool clickable: false
        signal clicked()

        Layout.alignment: Qt.AlignVCenter
        implicitWidth: chipRow.implicitWidth
        implicitHeight: chipRow.implicitHeight

        RowLayout {
            id: chipRow
            anchors.fill: parent
            spacing: 5

            Rectangle {
                Layout.preferredWidth: 6
                Layout.preferredHeight: 6
                radius: 3
                color: chip.dotColor
                Behavior on color { ColorAnimation { duration: Theme.durationFast } }
            }
            Label {
                text: chip.text
                font.pixelSize: 10
                color: Theme.textSecondary
                elide: Text.ElideRight
                Layout.maximumWidth: 150
            }
        }
        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: chip.clickable ? Qt.LeftButton : Qt.NoButton
            cursorShape: chip.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: chip.clicked()
            ToolTip.visible: containsMouse && chip.tooltip !== ""
            ToolTip.delay: 400
            ToolTip.text: chip.tooltip
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.header

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            spacing: Theme.spacingLg

            // ---- 左：CPU / 内存 / 磁盘 ----
            RowLayout {
                spacing: 12
                Layout.alignment: Qt.AlignVCenter

                ResourceMeter { title: "CPU"; percent: sysMonitor.cpuUsagePercent }
                ResourceMeter { title: Language.text("内存"); percent: sysMonitor.memoryUsagePercent }
                ResourceMeter { title: Language.text("磁盘"); percent: sysMonitor.diskUsagePercent }
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.preferredHeight: 16
                color: Theme.border
            }

            // ---- 中：应用状态（最近一条状态文本，按级别着色）----
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Layout.alignment: Qt.AlignVCenter

                Rectangle {
                    id: statusDot
                    objectName: "statusDot"
                    Layout.preferredWidth: 7
                    Layout.preferredHeight: 7
                    radius: 3.5
                    color: root.statusColor
                    opacity: root.statusBusy ? 0.6 : 1.0

                    SequentialAnimation on opacity {
                        running: root.statusBusy
                        loops: Animation.Infinite
                        NumberAnimation { from: 0.4; to: 1.0; duration: 900; easing.type: Easing.InOutSine }
                        NumberAnimation { from: 1.0; to: 0.4; duration: 900; easing.type: Easing.InOutSine }
                    }
                }

                Label {
                    id: statusLabel
                    objectName: "statusLabel"
                    Layout.fillWidth: true
                    text: Language.status(Logger.statusText)
                    font.pixelSize: 11
                    color: root.statusBusy ? Theme.textSecondary : root.statusColor
                    elide: Text.ElideRight
                    ToolTip.visible: statusTextHover.containsMouse && Logger.statusText !== ""
                    ToolTip.delay: 500
                    ToolTip.text: Language.status(Logger.statusText)

                    MouseArea {
                        id: statusTextHover
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.NoButton
                    }
                }
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.preferredHeight: 16
                color: Theme.border
            }

            // ---- 右：关键状态摘要 ----
            RowLayout {
                spacing: 12
                Layout.alignment: Qt.AlignVCenter

                StatusChip {
                    objectName: "errorChip"
                    visible: Logger.errorCount > 0 || Logger.warningCount > 0
                    dotColor: Logger.errorCount > 0 ? Theme.danger : Theme.warning
                    text: Logger.errorCount > 0
                          ? Language.text("错误") + " " + Logger.errorCount
                          : Language.text("警告") + " " + Logger.warningCount
                    tooltip: (Logger.lastErrorMessage !== ""
                              ? Logger.lastErrorMessage + "\n" : "")
                             + Language.text("点击打开诊断页")
                    clickable: true
                    onClicked: root.diagnosticsRequested()
                }

                StatusChip {
                    objectName: "userChip"
                    visible: AuthManager.authenticated
                    dotColor: Theme.accent
                    text: AuthManager.currentDisplayName !== ""
                          ? AuthManager.currentDisplayName : AuthManager.currentUsername
                    tooltip: Language.text("当前用户") + "：" + AuthManager.currentUsername
                             + " · " + Language.status(AuthManager.roleLabel(AuthManager.currentRole))
                }

                StatusChip {
                    objectName: "databaseChip"
                    dotColor: !root.databaseEnabled ? Theme.textMuted
                             : root.databaseConnected ? Theme.success
                             : root.databaseConnecting ? Theme.warning
                             : Theme.danger
                    text: !root.databaseEnabled ? Language.text("生产数据关闭")
                          : root.databasePending > 0
                            ? Language.text("待写入") + " " + root.databasePending
                            : root.databaseConnected ? Language.text("数据库已连接")
                            : root.databaseConnecting ? Language.text("数据库连接中")
                            : Language.text("数据库离线")
                    tooltip: root.productionStore
                             ? (root.productionStore.statusText || "") + (root.productionStore.lastError
                                ? "\n" + root.productionStore.lastError : "")
                             : Language.text("生产数据未启用")
                }

                StatusChip {
                    objectName: "machineChip"
                    dotColor: root.machineColor
                    text: root.machineText
                    tooltip: root.machineTooltip
                }
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.preferredHeight: 16
                color: Theme.border
            }

            Label {
                text: "v0.1"
                font.pixelSize: 10
                color: Theme.textMuted
                Layout.alignment: Qt.AlignVCenter
            }
        }
    }
}
