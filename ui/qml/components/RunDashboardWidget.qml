pragma ComponentBehavior: Bound

import QtQuick
import com.lcy.language
import com.lcy.theme
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root

    property string widgetType: "image"
    property string widgetTitle: ""
    property bool editMode: false
    property int imageIndex: 0
    property var imageEngine: null
    property var dataSource: null
    // 当前物料的检测项结果（InspectionResultStore）
    property var resultStore: null
    property real minimumWidth: widgetType === "image" ? 160 : 240
    property real minimumHeight: widgetType === "image" ? 120 : 150

    signal moveRequested(real x, real y)
    signal resizeRequested(real width, real height)
    signal removeRequested()

    width: 360
    height: 240
    z: dragArea.dragging ? 20 : 0

    Rectangle {
        anchors.fill: parent
        radius: Theme.radius
        color: Theme.panel
        border.width: root.editMode ? 2 : 1
        border.color: root.editMode
                      ? (dragArea.dragging || resizeArea.dragging ? Theme.accent : Theme.borderStrong)
                      : Theme.border

        Rectangle {
            id: header
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            // 图像窗口的标题移到图像区域内部的序号旁边，非编辑模式下不再
            // 保留一整行空白 header；编辑模式仍保留拖动/删除操作条。
            height: (root.widgetType === "image" && !root.editMode) ? 0 : 36
            radius: Theme.radius
            color: root.editMode ? Theme.surfaceRaised : Theme.surfaceAlt

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Theme.border
            }

            Label {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 12
                text: root.widgetType === "image" ? "" : Language.text(root.widgetTitle)
                color: Theme.textPrimary
                font.pixelSize: 13
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                width: parent.width - (root.editMode ? 72 : 24)
            }

            MouseArea {
                id: dragArea

                property real pressX: 0
                property real pressY: 0
                property real startX: 0
                property real startY: 0
                readonly property bool dragging: pressed && root.editMode

                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: removeButton.left
                enabled: root.editMode
                cursorShape: dragging ? Qt.ClosedHandCursor : Qt.OpenHandCursor

                onPressed: function(mouse) {
                    pressX = mouse.x
                    pressY = mouse.y
                    startX = root.x
                    startY = root.y
                }

                onPositionChanged: function(mouse) {
                    if (!pressed || !root.parent)
                        return
                    root.x = Math.max(0, Math.min(root.parent.width - root.width,
                                                  startX + mouse.x - pressX))
                    root.y = Math.max(0, Math.min(root.parent.height - root.height,
                                                  startY + mouse.y - pressY))
                }

                onReleased: root.moveRequested(root.x, root.y)
                onCanceled: root.moveRequested(root.x, root.y)
            }

            Rectangle {
                id: removeButton
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.rightMargin: 8
                width: 22
                height: 22
                radius: 4
                visible: root.editMode
                color: removeMouse.containsMouse ? Theme.dangerSoft : "transparent"

                Label {
                    anchors.centerIn: parent
                    text: "×"
                    color: removeMouse.containsMouse ? Theme.danger : Theme.textSecondary
                    font.pixelSize: 16
                }

                MouseArea {
                    id: removeMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.removeRequested()
                }
            }
        }

        // 按类型惰性加载：非图像部件不创建 ImageWindow（含定时器/动画）
        Loader {
            objectName: "imageLoader"
            anchors.fill: parent
            anchors.topMargin: header.height + 2
            anchors.margins: 6
            active: root.widgetType === "image"
            sourceComponent: Component {
                ImageWindow {
                    anchors.fill: parent
                    windowIndex: root.imageIndex
                    windowTitle: root.widgetTitle
                    windowScriptEngine: root.imageEngine
                }
            }
        }

        // 表格部件仅在选中该类型时创建
        Loader {
            objectName: "tableLoader"
            anchors.fill: parent
            active: root.widgetType === "table"
            sourceComponent: Component {
            Item {
                id: tableBody
                anchors.fill: parent
                anchors.topMargin: header.height + 1
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                anchors.bottomMargin: 10
                readonly property var rows: root.resultStore ? (root.resultStore.items || []) : []
                property int okCount: 0
                property int ngCount: 0

                function refreshCounts() {
                    var ok = 0
                    var ng = 0
                    for (var i = 0; i < rows.length; ++i) {
                        if (rows[i].ok === true)
                            ++ok
                        else
                            ++ng
                    }
                    okCount = ok
                    ngCount = ng
                }

                onRowsChanged: refreshCounts()
                Component.onCompleted: refreshCounts()

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Label {
                            Layout.fillWidth: true
                            text: Language.text("检测结果")
                            color: Theme.textPrimary
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Label {
                            text: "OK " + tableBody.okCount
                            color: Theme.success
                            font.pixelSize: 10
                        }
                        Label {
                            text: "NG " + tableBody.ngCount
                            color: Theme.danger
                            font.pixelSize: 10
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 28
                        radius: Theme.controlRadius
                        color: Theme.tableHeader

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 7
                            anchors.rightMargin: 7
                            spacing: 4

                            Label { text: Language.text("序号"); color: Theme.textSecondary; font.pixelSize: 10; font.weight: Font.DemiBold; Layout.preferredWidth: 26 }
                            Label { text: Language.text("检测项"); color: Theme.textSecondary; font.pixelSize: 10; font.weight: Font.DemiBold; Layout.fillWidth: true; Layout.minimumWidth: 44; elide: Text.ElideRight }
                            Label { text: Language.text("值"); color: Theme.textSecondary; font.pixelSize: 10; font.weight: Font.DemiBold; Layout.preferredWidth: 62; horizontalAlignment: Text.AlignRight }
                            Label { text: Language.text("单位"); color: Theme.textSecondary; font.pixelSize: 10; font.weight: Font.DemiBold; Layout.preferredWidth: 30; horizontalAlignment: Text.AlignRight }
                            Label { text: Language.text("结果"); color: Theme.textSecondary; font.pixelSize: 10; font.weight: Font.DemiBold; Layout.preferredWidth: 36; horizontalAlignment: Text.AlignRight }
                        }
                    }

                    ListView {
                        id: resultList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: tableBody.rows
                        spacing: 2

                        delegate: Rectangle {
                            id: resultRow

                            required property int index
                            required property var modelData

                            width: ListView.view.width
                            height: 29
                            radius: Theme.controlRadius
                            color: resultRow.modelData.ok !== true
                                   ? Theme.dangerSoft
                                   : (index % 2 === 0 ? Theme.tableRow : Theme.tableRowAlt)
                            border.width: resultRow.modelData.ok !== true ? 1 : 0
                            border.color: Theme.danger

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 7
                                anchors.rightMargin: 7
                                spacing: 4

                                Label {
                                    text: resultRow.index + 1
                                    color: Theme.textMuted
                                    font.pixelSize: 9
                                    Layout.preferredWidth: 26
                                }
                                Label {
                                    text: resultRow.modelData.name || "-"
                                    color: Theme.textSecondary
                                    font.pixelSize: 9
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                                Label {
                                    text: String(resultRow.modelData.value !== undefined
                                                 ? resultRow.modelData.value : "-")
                                    color: Theme.textPrimary
                                    font.pixelSize: 9
                                    Layout.preferredWidth: 62
                                    horizontalAlignment: Text.AlignRight
                                    elide: Text.ElideLeft
                                }
                                Label {
                                    text: resultRow.modelData.unit || ""
                                    color: Theme.textMuted
                                    font.pixelSize: 9
                                    Layout.preferredWidth: 30
                                    horizontalAlignment: Text.AlignRight
                                }
                                Label {
                                    text: resultRow.modelData.ok === true ? "OK" : "NG"
                                    color: resultRow.modelData.ok === true ? Theme.success : Theme.danger
                                    font.pixelSize: 9
                                    font.weight: Font.DemiBold
                                    Layout.preferredWidth: 36
                                    horizontalAlignment: Text.AlignRight
                                }
                            }
                        }

                        Label {
                            anchors.centerIn: parent
                            visible: resultList.count === 0
                            text: Language.text("等待运行数据")
                            color: Theme.textMuted
                            font.pixelSize: 11
                        }
                    }
                }
            }
            }
        }

        // 状态部件仅在选中该类型时创建
        Loader {
            objectName: "stateLoader"
            anchors.fill: parent
            active: root.widgetType === "state"
            sourceComponent: Component {
            Item {
                id: stateBody
                anchors.fill: parent
                anchors.topMargin: header.height + 1
                anchors.margins: 12
                readonly property bool active: root.dataSource ? root.dataSource.running === true : false
                readonly property bool busy: root.dataSource ? root.dataSource.actionBusy === true : false
                readonly property int pointIndex: root.dataSource ? root.dataSource.currentPointIndex : 0
                readonly property int totalPoints: root.dataSource ? root.dataSource.pointCount : 0
                readonly property real progress: totalPoints > 0
                                              ? Math.max(0, Math.min(1, pointIndex / totalPoints))
                                              : 0

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Item {
                            Layout.preferredWidth: 22
                            Layout.preferredHeight: 22

                            Rectangle {
                                anchors.centerIn: parent
                                width: 12
                                height: 12
                                radius: Theme.radiusLarge
                                color: stateBody.active ? Theme.success : Theme.textMuted

                                SequentialAnimation on scale {
                                    running: stateBody.active
                                    loops: Animation.Infinite
                                    NumberAnimation { from: 1.0; to: 1.55; duration: 700; easing.type: Easing.OutSine }
                                    NumberAnimation { from: 1.55; to: 1.0; duration: 700; easing.type: Easing.InSine }
                                }
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: root.dataSource
                                  ? (Language.text(root.dataSource.machineName) || Language.text("状态机"))
                                  : Language.text("状态机")
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }
                        Label {
                            text: stateBody.active ? (stateBody.busy ? Language.text("执行动作") : Language.text("运行中")) : Language.text("已停止")
                            color: stateBody.active ? Theme.success : Theme.textMuted
                            font.pixelSize: 10
                            font.weight: Font.DemiBold
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: root.dataSource && root.dataSource.loaded
                              ? Language.text(root.dataSource.currentStateTitle || root.dataSource.currentState)
                              : Language.text("未加载状态机")
                        color: stateBody.active ? Theme.textPrimary : Theme.textSecondary
                        font.pixelSize: Math.max(18, Math.min(28, root.height * 0.1))
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignLeft

                        Behavior on color { ColorAnimation { duration: 220 } }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: root.dataSource
                              ? root.dataSource.currentState
                              : ""
                        color: Theme.accent
                        font.family: Theme.fontFamilyMono
                        font.pixelSize: 10
                        elide: Text.ElideRight
                    }

                    Item {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 18

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            height: 4
                            radius: Theme.radiusSmall
                            color: Theme.border

                            Rectangle {
                                width: parent.width * stateBody.progress
                                height: parent.height
                                radius: Theme.radiusSmall
                                color: Theme.accent
                                Behavior on width { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                            }

                            Rectangle {
                                id: flowDot
                                width: 18
                                height: 4
                                radius: Theme.radiusSmall
                                color: Theme.accentHover
                                opacity: stateBody.active ? 0.9 : 0

                                SequentialAnimation on x {
                                    running: stateBody.active
                                    loops: Animation.Infinite
                                    NumberAnimation {
                                        from: 0
                                        to: Math.max(0, flowDot.parent.width - flowDot.width)
                                        duration: 1100
                                        easing.type: Easing.InOutSine
                                    }
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Label { text: Language.text("点位进度"); color: Theme.textMuted; font.pixelSize: 9 }
                            Label {
                                text: stateBody.totalPoints > 0
                                      ? stateBody.pointIndex + " / " + stateBody.totalPoints
                                      : "—"
                                color: Theme.textPrimary
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Label { text: Language.text("当前动作"); color: Theme.textMuted; font.pixelSize: 9 }
                            Label {
                                text: stateBody.busy ? Language.text("执行中") : Language.text("等待事件")
                                color: stateBody.busy ? Theme.warning : Theme.textSecondary
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }
                }

                Rectangle {
                    id: transitionFlash
                    anchors.fill: parent
                    radius: 5
                    color: "transparent"
                    border.width: 2
                    border.color: Theme.accent
                    opacity: 0

                    SequentialAnimation {
                        id: flashAnimation
                        NumberAnimation { target: transitionFlash; property: "opacity"; from: 0; to: 1; duration: 100 }
                        NumberAnimation { target: transitionFlash; property: "opacity"; from: 1; to: 0; duration: 420 }
                    }
                }

                Connections {
                    target: root.dataSource

                    function onTransitionTriggered(fromState, toState, event) {
                        flashAnimation.restart()
                    }
                }
            }
            }
        }
    }

    Rectangle {
        id: resizeHandle
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 3
        width: 20
        height: 20
        radius: 4
        visible: root.editMode
        color: resizeArea.dragging ? Theme.accent : (resizeArea.containsMouse ? Theme.borderStrong : Theme.surfaceRaised)

        Label {
            anchors.centerIn: parent
            text: "⌟"
            color: Theme.textSecondary
            font.pixelSize: 13
        }

        MouseArea {
            id: resizeArea

            property real pressX: 0
            property real pressY: 0
            property real startWidth: 0
            property real startHeight: 0
            readonly property bool dragging: pressed

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.SizeFDiagCursor

            onPressed: function(mouse) {
                pressX = mouse.x
                pressY = mouse.y
                startWidth = root.width
                startHeight = root.height
            }

            onPositionChanged: function(mouse) {
                if (!pressed || !root.parent)
                    return
                root.width = Math.max(root.minimumWidth,
                                      Math.min(root.parent.width - root.x,
                                               startWidth + mouse.x - pressX))
                root.height = Math.max(root.minimumHeight,
                                       Math.min(root.parent.height - root.y,
                                                startHeight + mouse.y - pressY))
            }

            onReleased: root.resizeRequested(root.width, root.height)
            onCanceled: root.resizeRequested(root.width, root.height)
        }
    }
}
