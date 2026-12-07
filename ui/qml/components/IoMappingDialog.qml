import QtQuick
import com.lcy.language
import com.lcy.theme
import QtQuick.Controls
import QtQuick.Layouts
pragma ComponentBehavior: Bound

Dialog {
    id: root

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.durationFast
                          easing.type: Easing.OutCubic }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.durationFast
                          easing.type: Easing.InCubic }
    }

    modal: true
    padding: 0
    anchors.centerIn: Overlay.overlay
    width: Math.min(1200, Overlay.overlay ? Overlay.overlay.width - 32 : 1020)
    height: Math.min(640, Overlay.overlay ? Overlay.overlay.height - 32 : 640)
    closePolicy: Popup.CloseOnEscape

    property var connectionNames: []
    property bool dirty: false
    property int bindingCounter: 0
    property var semantics: ["start", "pause", "resume", "stop", "hold"]
    property var semanticSourceLabels: ["启动（上升沿）",
                                        "暂停（上升沿）",
                                        "继续（上升沿）",
                                        "停止（上升沿）",
                                        "保持条件（电平）"]
    property var activeLevelSourceLabels: ["高电平有效", "低电平有效"]
    property var regions: ["holding", "input", "coil", "discrete"]
    property var regionSourceLabels: ["保持寄存器", "输入寄存器", "线圈", "离散输入"]

    signal configAccepted(var bindings)

    ListModel { id: bindingModel }

    function semanticIndex(value) {
        var index = semantics.indexOf(value)
        return index >= 0 ? index : 0
    }

    function normalizedSemantic(value) {
        return value === "safety" ? "hold" : value
    }

    function normalizedRegion(value) {
        return regions.indexOf(value) >= 0 ? value : "holding"
    }

    function regionIndex(value) {
        const index = regions.indexOf(value)
        return index >= 0 ? index : 0
    }

    function uniqueId() {
        var id = ""
        do {
            bindingCounter += 1
            id = "IO" + bindingCounter
        } while (indexFor(id) >= 0)
        return id
    }

    function indexFor(id) {
        for (var i = 0; i < bindingModel.count; ++i) {
            if (bindingModel.get(i).bindingId === id)
                return i
        }
        return -1
    }

    function updateBinding(index, field, value) {
        if (index < 0 || index >= bindingModel.count)
            return
        bindingModel.setProperty(index, field, value)
        dirty = true
    }

    function addBinding() {
        bindingModel.append({
            bindingId: uniqueId(),
            bindingName: "IO " + (bindingModel.count + 1),
            connection: connectionNames.length > 0 ? connectionNames[0] : "",
            address: 0,
            bitIndex: 0,
            semantic: "start",
            eventName: "",
            region: "holding",
            activeHigh: true,
            autoResume: true,
            autoReset: false,
            enabled: true
        })
        dirty = true
    }

    function removeBinding(index) {
        if (index < 0 || index >= bindingModel.count)
            return
        bindingModel.remove(index)
        dirty = true
    }

    function openWith(bindings, connections) {
        connectionNames = connections || []
        bindingModel.clear()
        bindingCounter = 0
        var source = bindings || []
        for (var i = 0; i < source.length; ++i) {
            var item = source[i]
            var savedSemantic = normalizedSemantic(item.semantic)
            bindingCounter += 1
            bindingModel.append({
                bindingId: item.id || ("IO" + bindingCounter),
                bindingName: item.name || ("IO " + (i + 1)),
                connection: item.connection || "",
                address: Number(item.address || 0),
                bitIndex: Math.max(0, Math.min(31, Number(item.bit || 0))),
                semantic: semantics.indexOf(savedSemantic) >= 0 ? savedSemantic : "start",
                eventName: item.eventName || "",
                region: normalizedRegion(item.region),
                activeHigh: item.activeHigh !== false,
                autoResume: item.autoResume !== false,
                autoReset: item.autoReset === true,
                enabled: item.enabled !== false
            })
        }
        dirty = false
        open()
    }

    function exportBindings() {
        var result = []
        for (var i = 0; i < bindingModel.count; ++i) {
            var item = bindingModel.get(i)
            result.push({
                id: item.bindingId,
                name: item.bindingName,
                connection: item.connection,
                address: item.address,
                bit: item.bitIndex,
                semantic: item.semantic,
                eventName: item.eventName,
                region: item.region,
                activeHigh: item.activeHigh,
                autoResume: item.autoResume,
                autoReset: item.autoReset,
                enabled: item.enabled
            })
        }
        return result
    }

    component ActionButton: FluentActionButton {
    }

    background: Rectangle {
        color: Theme.panel
        radius: Theme.radiusXLarge
        border.color: Theme.borderStrong
        border.width: 1
    }

    contentItem: Item {
        implicitWidth: 1120
        implicitHeight: 580

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 52
                color: Theme.surface

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 12

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Label {
                            text: Language.text("IO 语义映射")
                            color: Theme.textPrimary
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                        Label {
                            text: root.dirty ? Language.text("有未应用的修改") : Language.text("每个输入点独立配置语义、地址、有效电平和状态机事件")
                            color: root.dirty ? Theme.warning : Theme.textMuted
                            font.pixelSize: 10
                        }
                    }

                    ActionButton {
                        label: Language.text("+ IO 点")
                        onClicked: root.addBinding()
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                Layout.leftMargin: 12
                Layout.rightMargin: 12
                Layout.topMargin: 10
                color: Theme.panel
                radius: 5

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    spacing: 6

                    Label { text: Language.text("启用"); Layout.preferredWidth: 42; color: Theme.textMuted; font.pixelSize: 9 }
                    Label { text: Language.text("名称"); Layout.preferredWidth: 100; color: Theme.textMuted; font.pixelSize: 9 }
                    Label { text: Language.text("连接"); Layout.preferredWidth: 100; color: Theme.textMuted; font.pixelSize: 9 }
                    Label { text: Language.text("地址"); Layout.preferredWidth: 64; color: Theme.textMuted; font.pixelSize: 9 }
                    Label { text: Language.text("位"); Layout.preferredWidth: 54; color: Theme.textMuted; font.pixelSize: 9 }
                    Label { text: Language.text("语义"); Layout.preferredWidth: 120; color: Theme.textMuted; font.pixelSize: 9 }
                    Label { text: Language.text("区域"); Layout.preferredWidth: 100; color: Theme.textMuted; font.pixelSize: 9 }
                    Label { text: Language.text("状态机事件"); Layout.preferredWidth: 100; color: Theme.textMuted; font.pixelSize: 9 }
                    Label { text: Language.text("有效电平"); Layout.preferredWidth: 100; color: Theme.textMuted; font.pixelSize: 9 }
                    Label { text: Language.text("自动恢复"); Layout.preferredWidth: 60; color: Theme.textMuted; font.pixelSize: 9 }
                    Label { text: Language.text("触发后复位"); Layout.preferredWidth: 76; color: Theme.textMuted; font.pixelSize: 9 }
                    Item { Layout.fillWidth: true }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: 12
                Layout.rightMargin: 12
                Layout.topMargin: 4
                color: Theme.canvas
                radius: 5
                border.color: Theme.border
                border.width: 1
                clip: true

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 6
                    spacing: 4

                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 4
                        model: bindingModel

                        delegate: Rectangle {
                            id: bindingRow
                            required property int index
                            required property bool enabled
                            required property string bindingName
                            required property string connection
                            required property string eventName
                            required property int address
                            required property int bitIndex
                            required property string semantic
                            required property string region
                            required property bool activeHigh
                            required property bool autoResume
                            required property bool autoReset
                            width: ListView.view.width
                            height: 38
                            radius: 4
                            color: enabled ? Theme.surface : Theme.canvas
                            border.color: Theme.border
                            border.width: 1

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 8
                                spacing: 6

                                FluentCheckBox {
                                    Layout.preferredWidth: 42
                                    checked: enabled
                                    onToggled: root.updateBinding(bindingRow.index, "enabled", checked)
                                }

                                FluentTextField {
                                    Layout.preferredWidth: 100
                                    Layout.preferredHeight: 28
                                    text: bindingRow.bindingName
                                    compact: true
                                    font.pixelSize: 10
                                    onEditingFinished: root.updateBinding(bindingRow.index, "bindingName", text)
                                }

                                FluentTextField {
                                    Layout.preferredWidth: 100
                                    Layout.preferredHeight: 28
                                    text: bindingRow.connection
                                    font.family: Theme.fontFamilyMono
                                    font.pixelSize: 10
                                    placeholderText: "modbus1"
                                    onEditingFinished: root.updateBinding(bindingRow.index, "connection", text)
                                }

                                FluentSpinBox {
                                    Layout.preferredWidth: 64
                                    Layout.preferredHeight: 28
                                    compact: true
                                    from: 0
                                    to: 65535
                                    value: bindingRow.address
                                    onValueModified: root.updateBinding(bindingRow.index, "address", value)
                                }

                                FluentSpinBox {
                                    Layout.preferredWidth: 54
                                    Layout.preferredHeight: 28
                                    compact: true
                                    enabled: bindingRow.region === "holding" || bindingRow.region === "input"
                                    from: 0
                                    to: 31
                                    value: bindingRow.bitIndex
                                    onValueModified: root.updateBinding(bindingRow.index, "bitIndex", value)
                                }

                                FluentComboBox {
                                    Layout.preferredWidth: 120
                                    Layout.preferredHeight: 28
                                    compact: true
                                    model: root.semanticSourceLabels
                                    currentIndex: root.semanticIndex(bindingRow.semantic)
                                    onActivated: root.updateBinding(bindingRow.index, "semantic",
                                                                    root.semantics[currentIndex])
                                    displayText: Language.text(currentText)
                                    textFormatter: function(value) { return Language.text(value) }
                                }

                                FluentComboBox {
                                    Layout.preferredWidth: 100
                                    Layout.preferredHeight: 28
                                    compact: true
                                    model: root.regionSourceLabels
                                    currentIndex: root.regionIndex(bindingRow.region)
                                    onActivated: root.updateBinding(bindingRow.index, "region",
                                                                    root.regions[currentIndex])
                                    displayText: Language.text(currentText)
                                    textFormatter: function(value) { return Language.text(value) }
                                }

                                FluentTextField {
                                    Layout.preferredWidth: 96
                                    Layout.preferredHeight: 28
                                    text: bindingRow.eventName
                                    font.family: Theme.fontFamilyMono
                                    font.pixelSize: 10
                                    placeholderText: Language.text("事件名")
                                    onEditingFinished: root.updateBinding(bindingRow.index, "eventName", text)
                                }

                                FluentComboBox {
                                    Layout.preferredWidth: 100
                                    Layout.preferredHeight: 28
                                    compact: true
                                    model: root.activeLevelSourceLabels
                                    currentIndex: bindingRow.activeHigh ? 0 : 1
                                    onActivated: root.updateBinding(bindingRow.index, "activeHigh", currentIndex === 0)
                                    displayText: Language.text(currentText)
                                    textFormatter: function(value) { return Language.text(value) }
                                }

                                FluentCheckBox {
                                    Layout.preferredWidth: 60
                                    checked: bindingRow.autoResume
                                    enabled: bindingRow.semantic === "hold"
                                    onToggled: root.updateBinding(bindingRow.index, "autoResume", checked)
                                }

                                FluentCheckBox {
                                    Layout.preferredWidth: 76
                                    checked: bindingRow.autoReset
                                    onToggled: root.updateBinding(bindingRow.index, "autoReset", checked)
                                }

                                Item { Layout.fillWidth: true }

                                ActionButton {
                                    label: Language.text("删除")
                                    danger: true
                                    onClicked: root.removeBinding(bindingRow.index)
                                }
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: bindingModel.count === 0
                        text: Language.text("尚未配置 IO 语义")
                        color: Theme.textMuted
                        font.pixelSize: 11
                        horizontalAlignment: Text.AlignHCenter
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 50
                color: Theme.surface

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14

                    Label {
                        Layout.fillWidth: true
                        text: Language.text("“保持条件”使用电平语义；其余语义使用上升沿触发")
                        color: Theme.textMuted
                        font.pixelSize: 9
                    }
                    ActionButton {
                        label: Language.text("取消")
                        onClicked: root.close()
                    }
                    ActionButton {
                        label: Language.text("应用 IO 语义")
                        primary: true
                        onClicked: {
                            root.configAccepted(root.exportBindings())
                            root.close()
                        }
                    }
                }
            }
        }
    }
}
