pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.language
import com.lcy.theme
import com.lcy.authManager
import com.lcy.algorithmManager
import com.lcy.systemMonitor
import "../components"

// 现场诊断：把插件加载、相机、连接、数据库与系统资源的当前状态集中在一页，
// 全部只读。排障时先看这里，再去对应页面改配置。
Item {
    id: root

    property var cameraMgr: null
    property var connectionMgr: null
    property var productionStore: null
    property var recipeMgr: null

    // 相机与连接的状态来自 C++ 方法调用，用一个低频 revision 驱动刷新
    property int revision: 0

    readonly property var plugins: cameraMgr && cameraMgr.pluginManager
                                   ? (cameraMgr.pluginManager.plugins || []) : []
    readonly property var pluginPaths: cameraMgr && cameraMgr.pluginManager
                                       ? (cameraMgr.pluginManager.searchPaths || []) : []
    readonly property var cameras: {
        root.revision
        return cameraMgr ? (cameraMgr.cameraNames() || []) : []
    }
    readonly property var connections: connectionMgr ? (connectionMgr.connections || []) : []

    function cameraInfo(name) {
        return cameraMgr ? (cameraMgr.cameraInfo(name) || {}) : ({})
    }

    Component.onCompleted: Logger.setStatus("诊断页初始化完成")

    SystemMonitor { id: monitor }

    // 只读快照也要跟随设备状态缓慢刷新
    Timer {
        interval: 2000
        running: root.visible
        repeat: true
        onTriggered: root.revision += 1
    }

    component SectionTitle: Label {
        Layout.fillWidth: true
        Layout.topMargin: 6
        color: Theme.textSecondary
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontCaption
        font.weight: Font.DemiBold
    }

    // 卡片高度跟随内容：Rectangle 没有隐式高度，必须显式绑定，否则整页塌陷
    component InfoCard: Rectangle {
        Layout.fillWidth: true
        implicitHeight: cardColumn.implicitHeight + 24
        radius: Theme.radius
        color: Theme.panel
        border.width: 1
        border.color: Theme.border

        default property alias content: cardColumn.data

        ColumnLayout {
            id: cardColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 12
            spacing: 6
        }
    }

    component InfoRow: RowLayout {
        property string label: ""
        property string value: ""

        Layout.fillWidth: true
        spacing: 8

        Label {
            Layout.preferredWidth: 150
            text: parent.label
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontCaption
            elide: Text.ElideRight
        }
        Label {
            Layout.fillWidth: true
            text: parent.value
            color: Theme.textPrimary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            elide: Text.ElideRight
        }
    }

    // 路径行：左侧标签 + 等宽路径 + 打开按钮
    component PathRow: RowLayout {
        property string label: ""
        property string path: ""

        Layout.fillWidth: true
        spacing: 8

        Label {
            Layout.preferredWidth: 110
            text: parent.label
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontCaption
            elide: Text.ElideRight
        }
        Label {
            Layout.fillWidth: true
            text: parent.path
            color: Theme.textSecondary
            font.family: Theme.fontFamilyMono
            font.pixelSize: 9
            elide: Text.ElideMiddle
        }
        FluentButton {
            compact: true
            kind: "subtle"
            label: Language.text("打开")
            onClicked: FileConfig.revealPath(parent.path)
        }
    }

    component StatusDot: Rectangle {
        property bool ok: false
        Layout.preferredWidth: 7
        Layout.preferredHeight: 7
        radius: 3.5
        color: ok ? Theme.success : Theme.warning
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 46
            color: Theme.surface

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 10

                Label {
                    text: Language.text("诊断")
                    color: Theme.textPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSubtitle
                    font.weight: Font.DemiBold
                }
                Label {
                    Layout.fillWidth: true
                    text: Language.text("只读快照：插件、相机、连接、数据库与系统资源")
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    elide: Text.ElideRight
                }
                FluentButton {
                    compact: true
                    label: Language.text("刷新插件")
                    iconName: "refresh"
                    onClicked: {
                        if (root.cameraMgr && root.cameraMgr.pluginManager)
                            root.cameraMgr.pluginManager.refresh()
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.border
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                x: 14
                width: parent.width - 28
                spacing: 8

                SectionTitle { text: Language.text("应用与系统") }

                InfoCard {
                    InfoRow {
                        label: Language.text("应用版本")
                        value: Qt.application.name + " " + Qt.application.version
                    }
                    InfoRow {
                        label: Language.text("运行平台")
                        value: Qt.platform.os
                    }
                    InfoRow {
                        label: Language.text("内存占用")
                        value: monitor.memoryUsagePercent + " %"
                    }
                    InfoRow {
                        label: Language.text("当前用户")
                        value: AuthManager.currentDisplayName + " · " + AuthManager.currentRoleName
                    }
                }

                SectionTitle {
                    text: Language.text("相机插件") + " (" + root.plugins.length + ")"
                }

                InfoCard {
                    Repeater {
                        model: root.plugins
                        delegate: RowLayout {
                            id: pluginRow
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 8

                            StatusDot { ok: pluginRow.modelData.status === "loaded" }
                            Label {
                                Layout.fillWidth: true
                                text: (pluginRow.modelData.name || pluginRow.modelData.id) + " " + (pluginRow.modelData.version || "")
                                color: Theme.textPrimary
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontBody
                                elide: Text.ElideRight
                            }
                            Label {
                                text: pluginRow.modelData.status
                                color: pluginRow.modelData.status === "loaded" ? Theme.success : Theme.danger
                                font.family: Theme.fontFamilyMono
                                font.pixelSize: Theme.fontCaption
                            }
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: root.plugins.length === 0
                        text: Language.text("没有发现相机插件")
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontCaption
                    }
                    Repeater {
                        model: root.plugins
                        delegate: Label {
                            required property var modelData
                            Layout.fillWidth: true
                            visible: (modelData.error || "") !== ""
                            text: modelData.id + ": " + modelData.error
                            color: Theme.danger
                            font.family: Theme.fontFamilyMono
                            font.pixelSize: 9
                            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                        }
                    }
                }

                SectionTitle {
                    text: Language.text("相机") + " (" + root.cameras.length + ")"
                }

                InfoCard {
                    Repeater {
                        model: root.cameras
                        delegate: RowLayout {
                            id: cameraStatusRow
                            required property string modelData
                            Layout.fillWidth: true
                            spacing: 8

                            StatusDot {
                                ok: {
                                    root.revision
                                    return root.cameraInfo(cameraStatusRow.modelData).connected === true
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                text: cameraStatusRow.modelData
                                color: Theme.textPrimary
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontBody
                            }
                            Label {
                                Layout.preferredWidth: 200
                                text: {
                                    root.revision
                                    return Language.status(root.cameraInfo(cameraStatusRow.modelData).statusText || "")
                                }
                                color: Theme.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontCaption
                                elide: Text.ElideRight
                                horizontalAlignment: Text.AlignRight
                            }
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: root.cameras.length === 0
                        text: Language.text("还没有创建相机")
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontCaption
                    }
                }

                SectionTitle {
                    text: Language.text("连接") + " (" + root.connections.length + ")"
                }

                InfoCard {
                    Repeater {
                        model: root.connections
                        delegate: RowLayout {
                            id: connectionRow
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 8

                            StatusDot { ok: connectionRow.modelData.connected === true }
                            Label {
                                Layout.fillWidth: true
                                text: connectionRow.modelData.name || ""
                                color: Theme.textPrimary
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontBody
                            }
                            Label {
                                Layout.preferredWidth: 200
                                text: Language.status(connectionRow.modelData.statusText || "")
                                color: Theme.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontCaption
                                elide: Text.ElideRight
                                horizontalAlignment: Text.AlignRight
                            }
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: root.connections.length === 0
                        text: Language.text("还没有创建连接")
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontCaption
                    }
                }

                SectionTitle { text: Language.text("生产数据库") }

                InfoCard {
                    InfoRow {
                        label: Language.text("状态")
                        value: root.productionStore
                               ? (root.productionStore.connected === true
                                  ? Language.text("已连接")
                                  : (root.productionStore.enabled === true
                                     ? Language.text("已启用但未连接")
                                     : Language.text("未启用")))
                               : Language.text("不可用")
                    }
                    InfoRow {
                        label: Language.text("待写入 / 已写入")
                        value: root.productionStore
                               ? (root.productionStore.pendingCount + " / "
                                  + root.productionStore.storedCount)
                               : "-"
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: root.productionStore
                                 && (root.productionStore.lastError || "") !== ""
                        text: root.productionStore ? root.productionStore.lastError : ""
                        color: Theme.danger
                        font.family: Theme.fontFamilyMono
                        font.pixelSize: 9
                        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                    }
                }

                SectionTitle { text: Language.text("数据目录") }

                InfoCard {
                    PathRow { label: Language.text("应用数据"); path: FileConfig.dataRoot() }
                    PathRow { label: Language.text("状态机文件"); path: FileConfig.stateMachineDir() }
                    PathRow { label: Language.text("连接目录"); path: FileConfig.connDir() }
                    PathRow { label: Language.text("脚本"); path: FileConfig.scriptDir() }
                    PathRow { label: Language.text("日志目录"); path: Logger.logDirectory }
                    PathRow {
                        label: Language.text("配方目录")
                        path: root.recipeMgr ? (root.recipeMgr.storageDirectory || "") : ""
                    }
                    PathRow {
                        label: Language.text("账号目录")
                        path: AuthManager.storageDirectory || ""
                    }
                    PathRow {
                        label: Language.text("数据库配置")
                        path: root.productionStore
                              ? (root.productionStore.configurationPath || "") : ""
                    }
                }

                SectionTitle { text: Language.text("最近告警") }

                InfoCard {
                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            text: Language.text("本次运行最近 20 条警告/错误")
                            color: Theme.textMuted
                            font.pixelSize: 10
                        }
                        FluentButton {
                            label: Language.text("清空告警")
                            compact: true
                            kind: "subtle"
                            visible: Logger.errorCount > 0 || Logger.warningCount > 0
                            onClicked: Logger.clearAlerts()
                        }
                    }
                    Repeater {
                        model: Logger.recentAlerts
                        delegate: Label {
                            required property string modelData
                            Layout.fillWidth: true
                            text: modelData
                            color: modelData.indexOf("[error]") >= 0
                                   || modelData.indexOf("[critical]") >= 0
                                   ? Theme.danger : Theme.warning
                            font.family: Theme.fontFamilyMono
                            font.pixelSize: 9
                            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: Logger.recentAlerts.length === 0
                        text: Language.text("暂无告警")
                        color: Theme.textMuted
                        font.pixelSize: 10
                    }
                }

                SectionTitle { text: Language.text("插件搜索路径") }

                InfoCard {
                    Repeater {
                        model: root.pluginPaths
                        delegate: Label {
                            required property string modelData
                            Layout.fillWidth: true
                            text: modelData
                            color: Theme.textSecondary
                            font.family: Theme.fontFamilyMono
                            font.pixelSize: 9
                            elide: Text.ElideMiddle
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: root.pluginPaths.length === 0
                        text: Language.text("没有可用的插件搜索路径")
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontCaption
                    }
                }

                Item { Layout.preferredHeight: 8 }
            }
        }
    }
}
