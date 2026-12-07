pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.language
import com.lcy.theme
import "../components"
import "../dialogs"

// 状态机页右栏：状态属性、动作、运动、迁移与 IO 配置。
// 通过 page 属性访问页面模型与业务函数，避免把页面状态复制一份出来。
Rectangle {
    id: panel

    property var page: null

    color: Theme.surface

    component EditorButton: FluentActionButton {
    }

    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 1
        color: Theme.border
    }

    ScrollView {
        id: inspectorScroll
        anchors.fill: parent
        anchors.margins: 14
        clip: true
        // 右栏只允许上下滚动：内容宽度跟随视口，关闭水平滚动条/横向拖动
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        ColumnLayout {
            // 用视口可用宽度，而不是内容项隐式宽度；再留 12px 给右侧滚动条和
            // 按钮焦点环，避免滚动条压住「加入动作」等控件。
            width: Math.max(0, inspectorScroll.availableWidth - 12)
            spacing: 10

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 38

                Label {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    text: Language.text("状态属性")
                    color: Theme.textPrimary
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }

                RowLayout {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8

                    Label {
                        text: panel.page.stateModelRef.count + Language.text(" 个状态")
                        color: Theme.textMuted
                        font.pixelSize: 10
                        Layout.alignment: Qt.AlignVCenter
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: panel.page.stateIndexFor(panel.page.selectedStateId) < 0
                text: Language.text("选择一个状态节点后可编辑动作。")
                color: Theme.textMuted
                font.pixelSize: 11
                wrapMode: Text.WordWrap
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                visible: panel.page.stateIndexFor(panel.page.selectedStateId) >= 0

                Label { text: Language.text("名称"); color: Theme.textSecondary; font.pixelSize: 10 }
                FluentTextField {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30
                    text: {
                        panel.page.revision
                        var index = panel.page.stateIndexFor(panel.page.selectedStateId)
                        return index >= 0 ? panel.page.stateModelRef.get(index).title : ""
                    }
                    onEditingFinished: panel.page.setStateField("title", text)
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Label {
                        text: "ID"
                        color: Theme.textMuted
                        font.pixelSize: 10
                    }
                    FluentTextField {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 26
                        compact: true
                        readOnly: true
                        text: panel.page.selectedStateId
                        font.family: Theme.fontFamilyMono
                        font.pixelSize: 10
                    }
                }

                EditorButton {
                    Layout.fillWidth: true
                    label: panel.page.selectedStateId === panel.page.initialId ? Language.text("当前初始状态") : Language.text("设为初始状态")
                    selected: panel.page.selectedStateId === panel.page.initialId
                    onClicked: panel.page.setInitialState()
                }

                Label { text: Language.text("父状态"); color: Theme.textSecondary; font.pixelSize: 10 }
                FluentComboBox {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30
                    model: panel.page.parentStateEntries()
                    textRole: "title"
                    valueRole: "id"
                    currentIndex: {
                        panel.page.revision
                        var index = panel.page.stateIndexFor(panel.page.selectedStateId)
                        if (index < 0)
                            return 0
                        var value = panel.page.stateModelRef.get(index).parentId || ""
                        var entries = panel.page.parentStateEntries()
                        for (var i = 0; i < entries.length; ++i)
                            if (entries[i].id === value)
                                return i
                        return 0
                    }
                    onActivated: panel.page.setStateField("parentId", currentValue)
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: panel.page.initialChildEntries().length > 0
                    Label {
                        Layout.fillWidth: true
                        text: Language.text("并行状态")
                        color: Theme.textSecondary
                        font.pixelSize: 10
                    }
                    FluentSwitch {
                        checked: {
                            panel.page.revision
                            var index = panel.page.stateIndexFor(panel.page.selectedStateId)
                            return index >= 0 ? panel.page.stateModelRef.get(index).parallel === true : false
                        }
                        onToggled: panel.page.setStateField("parallel", checked)
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: panel.page.initialChildEntries().length > 0
                           && !(panel.page.selectedStateValue("parallel", false) === true)
                    text: Language.text("初始子状态")
                    color: Theme.textSecondary
                    font.pixelSize: 10
                }
                FluentComboBox {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30
                    visible: panel.page.initialChildEntries().length > 0
                             && !(panel.page.selectedStateValue("parallel", false) === true)
                    model: panel.page.initialChildEntries()
                    textRole: "title"
                    valueRole: "id"
                    currentIndex: {
                        panel.page.revision
                        var index = panel.page.stateIndexFor(panel.page.selectedStateId)
                        if (index < 0)
                            return 0
                        var value = panel.page.stateModelRef.get(index).initialChildId || ""
                        var entries = panel.page.initialChildEntries()
                        for (var i = 0; i < entries.length; ++i)
                            if (entries[i].id === value)
                                return i
                        return 0
                    }
                    onActivated: panel.page.setStateField("initialChildId", currentValue)
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Label {
                        text: Language.text("周期")
                        color: Theme.textMuted
                        font.pixelSize: 10
                    }
                    Label {
                        Layout.fillWidth: true
                        text: panel.page.stateMachineRunner
                              ? "#" + panel.page.stateMachineRunner.cycleCount
                                + "  ·  " + Language.text("进入 ")
                                + (panel.page.stateMachineRunner.stateVisitCounts[panel.page.selectedStateId] || 0)
                                + " " + Language.text("次")
                              : "-"
                        color: Theme.textSecondary
                        font.pixelSize: 10
                    }
                }

                Label { text: Language.text("状态超时(ms)"); color: Theme.textSecondary; font.pixelSize: 10 }
                FluentSpinBox {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30
                    from: 0
                    to: 3600000
                    stepSize: 100
                    editable: true
                    value: {
                        panel.page.revision
                        var index = panel.page.stateIndexFor(panel.page.selectedStateId)
                        return index >= 0 ? Number(panel.page.stateModelRef.get(index).timeoutMs || 0) : 0
                    }
                    onValueModified: panel.page.setStateField("timeoutMs", value)
                }

                Label { text: Language.text("超时事件"); color: Theme.textSecondary; font.pixelSize: 10 }
                FluentTextField {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 28
                    placeholderText: Language.text("例如 state.timeout")
                    text: {
                        panel.page.revision
                        var index = panel.page.stateIndexFor(panel.page.selectedStateId)
                        return index >= 0 ? panel.page.stateModelRef.get(index).timeoutEvent : ""
                    }
                    onEditingFinished: panel.page.setStateField("timeoutEvent", text)
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Label {
                        Layout.fillWidth: true
                        text: Language.text("进入动作")
                        color: Theme.textSecondary
                        font.pixelSize: 10
                    }
                    FluentButton {
                        compact: true
                        kind: "subtle"
                        iconName: "expand"
                        onClicked: {
                            var index = panel.page.stateIndexFor(panel.page.selectedStateId)
                            var text = index >= 0
                                    ? panel.page.stateModelRef.get(index).entryAction : ""
                            entryActionDialog.openFor(Language.text("编辑进入动作"), text)
                        }
                        ToolTip.visible: hovered
                        ToolTip.text: Language.text("放大")
                        ToolTip.delay: 450
                    }
                }
                FluentTextArea {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 82
                    font.family: Theme.fontFamilyMono
                    font.pixelSize: 11
                    text: {
                        panel.page.revision
                        var index = panel.page.stateIndexFor(panel.page.selectedStateId)
                        return index >= 0 ? panel.page.stateModelRef.get(index).entryAction : ""
                    }
                    onActiveFocusChanged: {
                        if (!activeFocus)
                            panel.page.setStateField("entryAction", text)
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Label {
                        Layout.fillWidth: true
                        text: Language.text("退出动作")
                        color: Theme.textSecondary
                        font.pixelSize: 10
                    }
                    FluentButton {
                        compact: true
                        kind: "subtle"
                        iconName: "expand"
                        onClicked: {
                            var index = panel.page.stateIndexFor(panel.page.selectedStateId)
                            var text = index >= 0
                                    ? panel.page.stateModelRef.get(index).exitAction : ""
                            exitActionDialog.openFor(Language.text("编辑退出动作"), text)
                        }
                        ToolTip.visible: hovered
                        ToolTip.text: Language.text("放大")
                        ToolTip.delay: 450
                    }
                }
                FluentTextArea {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 82
                    font.family: Theme.fontFamilyMono
                    font.pixelSize: 11
                    text: {
                        panel.page.revision
                        var index = panel.page.stateIndexFor(panel.page.selectedStateId)
                        return index >= 0 ? panel.page.stateModelRef.get(index).exitAction : ""
                    }
                    onActiveFocusChanged: {
                        if (!activeFocus)
                            panel.page.setStateField("exitAction", text)
                    }
                }

                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        Layout.fillWidth: true
                        text: Language.text("运动动作")
                        color: Theme.textPrimary
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    Label {
                        Layout.maximumWidth: 170
                        text: panel.page.motionActionCode() || Language.text("未选择")
                        color: panel.page.motionActionCode() === "" ? Theme.textMuted : Theme.accent
                        font.family: Theme.fontFamilyMono
                        font.pixelSize: 9
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignRight
                    }
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 8
                    rowSpacing: 5

                    Label { text: Language.text("动作"); color: Theme.textSecondary; font.pixelSize: 10 }
                    FluentComboBox {
                        Layout.fillWidth: true
                        model: [Language.text("移动到点位"), Language.text("全部轴回零"),
                                Language.text("单轴回零"), Language.text("停止全部轴"),
                                Language.text("移动指定轴")]
                        currentIndex: panel.page.motionActionType === "movePoint" ? 0
                                      : panel.page.motionActionType === "homeAll" ? 1
                                      : panel.page.motionActionType === "homeAxis" ? 2
                                      : panel.page.motionActionType === "stopMotion" ? 3
                                      : panel.page.motionActionType === "moveAxes" ? 4 : 0
                        onActivated: {
                            panel.page.motionActionType = currentIndex === 0 ? "movePoint"
                                    : currentIndex === 1 ? "homeAll"
                                    : currentIndex === 2 ? "homeAxis"
                                    : currentIndex === 3 ? "stopMotion" : "moveAxes"
                        }
                    }

                    ColumnLayout {
                        Layout.columnSpan: 2
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        spacing: 5
                        visible: panel.page.motionActionType === "moveAxes"

                        Label {
                            Layout.fillWidth: true
                            text: Language.text("勾选要移动的轴并填写目标位置，未勾选的轴保持不动")
                            color: Theme.textMuted
                            font.pixelSize: 9
                            wrapMode: Text.WordWrap
                        }

                        Repeater {
                            model: panel.page.motionAxisIds()
                            RowLayout {
                                id: axisRow
                                required property string modelData
                                Layout.fillWidth: true
                                spacing: 8

                                FluentCheckBox {
                                    Layout.preferredWidth: 85
                                    text: axisRow.modelData
                                    checked: {
                                        panel.page.motionRevision
                                        return panel.page.motionAxisSelected(axisRow.modelData)
                                    }
                                    onToggled: panel.page.setMotionAxisSelected(axisRow.modelData, checked)
                                }
                                Label {
                                    text: Language.text("目标位置")
                                    color: Theme.textMuted
                                    font.pixelSize: 9
                                }
                                FluentTextField {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 28
                                    text: {
                                        panel.page.motionRevision
                                        return panel.page.motionAxisTarget(axisRow.modelData)
                                    }
                                    onEditingFinished: panel.page.setMotionAxisTarget(axisRow.modelData, text)
                                }
                            }
                        }
                    }

                    Label {
                        text: Language.text("轴")
                        color: Theme.textSecondary
                        font.pixelSize: 10
                        visible: panel.page.motionActionType === "homeAxis"
                    }
                    FluentComboBox {
                        Layout.fillWidth: true
                        visible: panel.page.motionActionType === "homeAxis"
                        model: panel.page.motionAxisIds()
                        currentIndex: {
                            panel.page.motionRevision
                            var index = panel.page.motionAxisIds().indexOf(panel.page.motionAxisId)
                            return index < 0 && panel.page.motionAxisIds().length > 0 ? 0 : index
                        }
                        onActivated: panel.page.motionAxisId = currentText
                    }

                    Label {
                        text: Language.text("点位")
                        color: Theme.textSecondary
                        font.pixelSize: 10
                        visible: panel.page.motionActionType === "movePoint"
                    }
                    FluentComboBox {
                        Layout.fillWidth: true
                        visible: panel.page.motionActionType === "movePoint"
                        model: panel.page.motionPointIds()
                        currentIndex: {
                            panel.page.motionRevision
                            var index = panel.page.motionPointIds().indexOf(panel.page.motionPointId)
                            return index < 0 && panel.page.motionPointIds().length > 0 ? 0 : index
                        }
                        onActivated: panel.page.motionPointId = currentText
                    }

                    Label { text: Language.text("写入位置"); color: Theme.textSecondary; font.pixelSize: 10 }
                    FluentComboBox {
                        Layout.fillWidth: true
                        model: [Language.text("进入动作"), Language.text("退出动作"), Language.text("迁移动作")]
                        currentIndex: panel.page.motionTargetField === "entry" ? 0
                                      : panel.page.motionTargetField === "exit" ? 1 : 2
                        onActivated: panel.page.motionTargetField = currentIndex === 0 ? "entry"
                                      : currentIndex === 1 ? "exit" : "transition"
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: Language.text("追加")
                        color: Theme.textSecondary
                        font.pixelSize: 10
                    }
                    FluentSwitch {
                        Layout.preferredWidth: 40
                        Layout.preferredHeight: 22
                        checked: panel.page.motionAppend
                        onToggled: panel.page.motionAppend = checked
                    }
                    Item { Layout.fillWidth: true }
                    EditorButton {
                        label: Language.text("试运行")
                        available: panel.page.motionManager !== null
                                && !panel.page.motionManager.busy
                                && panel.page.motionActionCode() !== ""
                        onClicked: panel.page.runMotionPreview()
                    }
                    EditorButton {
                        label: Language.text("加入动作")
                        primary: true
                        available: panel.page.motionActionCode() !== ""
                        onClicked: panel.page.applyMotionAction()
                    }
                }

                // 寄存器写入生成器：把 writeReg(...) 追加到选中的进入/退出/迁移动作
                Label {
                    text: Language.text("寄存器写入")
                    color: Theme.textSecondary
                    font.pixelSize: 10
                    font.weight: Font.DemiBold
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    FluentComboBox {
                        id: registerConnectionBox
                        Layout.fillWidth: true
                        model: panel.page.ioConnectionNames()
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Label {
                        text: Language.text("地址")
                        color: Theme.textSecondary
                        font.pixelSize: 10
                    }
                    FluentSpinBox {
                        id: registerAddressBox
                        from: 0; to: 65535; value: 0
                        Layout.preferredWidth: 80
                    }
                    Label {
                        text: Language.text("值")
                        color: Theme.textSecondary
                        font.pixelSize: 10
                    }
                    FluentSpinBox {
                        id: registerValueBox
                        from: 0; to: 65535; value: 0
                        Layout.preferredWidth: 80
                    }
                    Item { Layout.fillWidth: true }
                    EditorButton {
                        label: Language.text("加入动作")
                        available: registerConnectionBox.currentText !== ""
                        onClicked: panel.page.appendActionSnippet(
                            panel.page.motionTargetField,
                            "writeReg(\"" + registerConnectionBox.currentText + "\", "
                                + registerAddressBox.value + ", " + registerValueBox.value + ");")
                    }
                }

                ArrayScanEditor {
                    Layout.fillWidth: true
                    arrayEnabled: panel.page.selectedStateValue("arrayEnabled", false)
                    pointCount: panel.page.selectedStateValue("arrayPointCount", 0)
                    onFieldEdited: function(field, value) {
                        panel.page.setArrayField(field, value)
                        if (field === "enabled" && value)
                            panel.page.openArrayEditor()
                    }
                    onEditRequested: panel.page.openArrayEditor()
                }

                EditorButton {
                    Layout.fillWidth: true
                    label: Language.text("复制状态")
                    onClicked: panel.page.duplicateState()
                }

                EditorButton {
                    Layout.fillWidth: true
                    label: Language.text("删除状态")
                    danger: true
                    onClicked: panel.page.removeSelectedState()
                }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    text: Language.text("迁移")
                    color: Theme.textPrimary
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }
                EditorButton {
                    label: Language.text("+ 通配迁移")
                    compactButton: true
                    onClicked: panel.page.addGlobalTransition("event")
                }
                Label {
                    text: panel.page.transitionModelRef.count + Language.text(" 条")
                    color: Theme.textMuted
                    font.pixelSize: 10
                }
            }

            // 迁移列表不再嵌套滚动：全部展开，由外层检查器统一滚动。
            // 用边框把它和其它区块区分开。
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: transitionColumn.implicitHeight + 12
                radius: Theme.controlRadius
                color: "transparent"
                border.color: Theme.border
                border.width: 1

                ColumnLayout {
                    id: transitionColumn
                    anchors.fill: parent
                    anchors.margins: 6
                    spacing: 2

                    Repeater {
                        model: panel.page.transitionModelRef

                        Rectangle {
                            id: transitionRow
                            required property string transitionId
                            required property string eventName
                            required property string fromState
                            required property string toState
                            Layout.fillWidth: true
                            height: 36
                            radius: 4
                            color: transitionRow.transitionId === panel.page.selectedTransitionId
                                ? Theme.accentSoft
                                : (transitionHover.containsMouse ? Theme.surfaceRaised : "transparent")
                            border.color: transitionRow.transitionId === panel.page.selectedTransitionId
                                          ? Theme.accent : "transparent"
                            border.width: 1
                            Behavior on color { ColorAnimation { duration: Theme.durationFast } }
                            Behavior on border.color { ColorAnimation { duration: Theme.durationFast } }

                            MouseArea {
                                id: transitionHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    panel.page.selectedTransitionId = transitionRow.transitionId
                                    panel.page.revision += 1
                                }
                            }
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 6
                                spacing: 6
                                Label {
                                    Layout.fillWidth: true
                                    text: transitionRow.eventName + "   "
                                          + Language.text(panel.page.stateTitleFor(transitionRow.fromState))
                                          + " → " + Language.text(panel.page.stateTitleFor(transitionRow.toState))
                                    color: Theme.textSecondary
                                    font.pixelSize: 10
                                    elide: Text.ElideRight
                                }
                                Label {
                                    text: "×"
                                    color: transitionDelete.containsMouse ? Theme.danger : Theme.textMuted
                                    font.pixelSize: 14
                                    MouseArea {
                                        id: transitionDelete
                                        anchors.fill: parent
                                        anchors.margins: -5
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: panel.page.removeTransition(transitionRow.transitionId)
                                    }
                                }
                            }
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                visible: panel.page.transitionIndexFor(panel.page.selectedTransitionId) >= 0

                Label { text: Language.text("起始状态"); color: Theme.textSecondary; font.pixelSize: 10 }
                FluentComboBox {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 28
                    model: panel.page.transitionFromEntries()
                    textRole: "title"
                    valueRole: "id"
                    currentIndex: {
                        panel.page.revision
                        var index = panel.page.transitionIndexFor(panel.page.selectedTransitionId)
                        if (index < 0)
                            return 0
                        var from = panel.page.transitionModelRef.get(index).fromState
                        var entries = panel.page.transitionFromEntries()
                        for (var i = 0; i < entries.length; ++i) {
                            if (entries[i].id === from)
                                return i
                        }
                        return 0
                    }
                    onActivated: function(index) {
                        panel.page.setTransitionFrom(currentValue)
                    }
                }

                Label { text: Language.text("事件"); color: Theme.textSecondary; font.pixelSize: 10 }
                FluentTextField {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 28
                    text: {
                        panel.page.revision
                        var index = panel.page.transitionIndexFor(panel.page.selectedTransitionId)
                        return index >= 0 ? panel.page.transitionModelRef.get(index).eventName : ""
                    }
                    font.family: Theme.fontFamilyMono
                    font.pixelSize: 11
                    onEditingFinished: panel.page.setTransitionField("eventName", text)
                }

                Label { text: Language.text("条件"); color: Theme.textSecondary; font.pixelSize: 10 }
                FluentTextField {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 28
                    placeholderText: Language.text("例如 servoReady")
                    text: {
                        panel.page.revision
                        var index = panel.page.transitionIndexFor(panel.page.selectedTransitionId)
                        return index >= 0 ? panel.page.transitionModelRef.get(index).condition : ""
                    }
                    font.family: Theme.fontFamilyMono
                    font.pixelSize: 11
                    onEditingFinished: panel.page.setTransitionField("condition", text)
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Label {
                        Layout.fillWidth: true
                        text: Language.text("动作")
                        color: Theme.textSecondary
                        font.pixelSize: 10
                    }
                    FluentButton {
                        compact: true
                        kind: "subtle"
                        iconName: "expand"
                        onClicked: {
                            var index = panel.page.transitionIndexFor(panel.page.selectedTransitionId)
                            var text = index >= 0
                                    ? panel.page.transitionModelRef.get(index).action : ""
                            transitionActionDialog.openFor(Language.text("编辑迁移动作"), text)
                        }
                        ToolTip.visible: hovered
                        ToolTip.text: Language.text("放大")
                        ToolTip.delay: 450
                    }
                }
                FluentTextArea {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 64
                    font.family: Theme.fontFamilyMono
                    font.pixelSize: 11
                    text: {
                        panel.page.revision
                        var index = panel.page.transitionIndexFor(panel.page.selectedTransitionId)
                        return index >= 0 ? panel.page.transitionModelRef.get(index).action : ""
                    }
                    onActiveFocusChanged: {
                        if (!activeFocus)
                            panel.page.setTransitionField("action", text)
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    text: Language.text("事件调试")
                    color: Theme.textPrimary
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }
                Rectangle {
                    Layout.preferredWidth: 8
                    Layout.preferredHeight: 8
                    radius: 4
                    color: panel.page.activeStateId === "" ? Theme.textMuted : Theme.success
                }
            }

            Label {
                Layout.fillWidth: true
                text: Language.text("流程：") + (panel.page.activeStateId === "" ? Language.text("未启动")
                      : Language.text(panel.page.stateTitleFor(panel.page.activeStateId)))
                      + Language.text("  ·  执行：") + (panel.page.executionController
                                                      ? Language.text(panel.page.executionController.modeText)
                                                      : Language.text("未连接"))
                color: panel.page.executionController
                       && panel.page.executionController.mode !== 1
                       && panel.page.executionController.mode !== 4
                       ? Theme.warning : Theme.textSecondary
                font.pixelSize: 11
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                FluentTextField {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30
                    text: panel.page.eventInput
                    font.family: Theme.fontFamilyMono
                    font.pixelSize: 11
                    placeholderText: Language.text("事件名")
                    onTextEdited: panel.page.eventInput = text
                }
                EditorButton {
                    label: Language.text("发送")
                    primary: true
                    onClicked: panel.page.fireEvent()
                }
                EditorButton {
                    label: Language.text("复位")
                    onClicked: panel.page.resetSimulation()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    text: Language.text("最近事件")
                    color: Theme.textSecondary
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }
                EditorButton {
                    label: Language.text("清空")
                    onClicked: panel.page.eventHistory = []
                }
            }

            Repeater {
                model: panel.page.recentEventHistory()
                delegate: RowLayout {
                    id: eventRow
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 6

                    Label {
                        text: eventRow.modelData.time
                        color: Theme.textMuted
                        font.family: Theme.fontFamilyMono
                        font.pixelSize: 10
                    }
                    Rectangle {
                        Layout.preferredWidth: 7
                        Layout.preferredHeight: 7
                        radius: 3.5
                        color: eventRow.modelData.accepted ? Theme.success : Theme.warning
                    }
                    Label {
                        text: eventRow.modelData.event
                        color: Theme.textPrimary
                        font.family: Theme.fontFamilyMono
                        font.pixelSize: 10
                    }
                    Label {
                        Layout.fillWidth: true
                        text: eventRow.modelData.message
                        color: Theme.textMuted
                        font.pixelSize: 10
                        elide: Text.ElideRight
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: panel.page.eventHistory.length === 0
                text: Language.text("还没有事件；运行流程后可在这里看到事件处理结果")
                color: Theme.textMuted
                font.pixelSize: 10
                wrapMode: Text.Wrap
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    text: Language.text("最近故障")
                    color: Theme.textSecondary
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }
                EditorButton {
                    label: Language.text("清空")
                    onClicked: panel.page.clearFaultHistory()
                }
            }

            Repeater {
                model: panel.page.recentFaultHistory()
                delegate: RowLayout {
                    id: faultRow
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 6

                    Label {
                        text: faultRow.modelData.time
                        color: Theme.textMuted
                        font.family: Theme.fontFamilyMono
                        font.pixelSize: 10
                    }
                    Label {
                        text: faultRow.modelData.code
                        color: Theme.danger
                        font.family: Theme.fontFamilyMono
                        font.pixelSize: 9
                    }
                    Label {
                        Layout.fillWidth: true
                        text: faultRow.modelData.message
                        color: Theme.textSecondary
                        font.pixelSize: 10
                        elide: Text.ElideRight
                    }
                    Label {
                        text: Language.text(faultRow.modelData.state)
                        color: Theme.textMuted
                        font.pixelSize: 9
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: panel.page.recentFaultHistory().length === 0
                text: Language.text("暂无故障记录")
                color: Theme.textMuted
                font.pixelSize: 10
            }
        }
    }

    ScriptActionDialog {
        id: entryActionDialog
        onAcceptedText: function(text) {
            panel.page.setStateField("entryAction", text)
        }
    }

    ScriptActionDialog {
        id: exitActionDialog
        onAcceptedText: function(text) {
            panel.page.setStateField("exitAction", text)
        }
    }

    ScriptActionDialog {
        id: transitionActionDialog
        onAcceptedText: function(text) {
            panel.page.setTransitionField("action", text)
        }
    }
}
