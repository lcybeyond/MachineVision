import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.language
import com.lcy.theme
pragma ComponentBehavior: Bound

// 状态机 IO 输出映射：状态进入时写激活值，离开时写复位值。
// 目前支持 Modbus holding/coil、OPC UA node、EtherNet/IP tag。
Popup {
    id: root

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.durationFast
                          easing.type: Easing.OutCubic }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.durationFast
                          easing.type: Easing.InCubic }
    }

    property var stateOptions: []
    property var connectionOptions: []
    signal outputAccepted(var outputs)

    modal: true
    padding: 16
    width: 760
    height: 560
    anchors.centerIn: Overlay.overlay
    closePolicy: Popup.CloseOnEscape

    function openWith(outputs, states, connections) {
        stateOptions = states || []
        connectionOptions = connections || []
        outputModel.clear()
        var list = outputs || []
        for (var i = 0; i < list.length; ++i) {
            var item = list[i] || {}
            outputModel.append({
                outputId: item.id || ("output" + (i + 1)),
                stateId: item.stateId || (stateOptions.length > 0 ? stateOptions[0] : ""),
                connection: item.connection || (connectionOptions.length > 0 ? connectionOptions[0] : ""),
                region: item.region || "holding",
                target: String(item.target !== undefined ? item.target : (item.address !== undefined ? item.address : "0")),
                activeValue: String(item.activeValue !== undefined ? item.activeValue : "1"),
                inactiveValue: String(item.inactiveValue !== undefined ? item.inactiveValue : "0")
            })
        }
        open()
    }

    function collect() {
        var result = []
        for (var i = 0; i < outputModel.count; ++i) {
            var item = outputModel.get(i)
            result.push({
                id: item.outputId,
                stateId: item.stateId,
                connection: item.connection,
                region: item.region,
                target: item.target,
                activeValue: item.activeValue,
                inactiveValue: item.inactiveValue
            })
        }
        return result
    }

    function addOutput() {
        outputModel.append({
            outputId: "output" + (outputModel.count + 1),
            stateId: stateOptions.length > 0 ? stateOptions[0] : "",
            connection: connectionOptions.length > 0 ? connectionOptions[0] : "",
            region: "holding",
            target: "0",
            activeValue: "1",
            inactiveValue: "0"
        })
    }

    ListModel { id: outputModel }

    background: Rectangle {
        color: Theme.surfaceRaised
        radius: Theme.radiusLarge
        border.color: Theme.border
        border.width: 1
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: Language.text("IO 输出映射")
                color: Theme.textPrimary
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }
            FluentButton {
                compact: true
                label: Language.text("+ 输出")
                kind: "subtle"
                onClicked: root.addOutput()
            }
        }

        Label {
            Layout.fillWidth: true
            text: Language.text("状态进入时写激活值，离开时写复位值；总览/停止时全部写复位值")
            color: Theme.textMuted
            font.pixelSize: 10
        }

        ScrollView {
            id: outputsScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: outputsScroll.availableWidth
                spacing: 6

                Repeater {
                    model: outputModel
                    Rectangle {
                        id: outputRow
                        required property int index
                        required property string outputId
                        required property string stateId
                        required property string connection
                        required property string region
                        required property string target
                        required property string activeValue
                        required property string inactiveValue

                        Layout.fillWidth: true
                        Layout.preferredHeight: 86
                        color: Theme.canvas
                        radius: Theme.controlRadius
                        border.color: Theme.border
                        border.width: 1

                        Column {
                            id: cardColumn
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 6

                            RowLayout {
                                width: parent.width
                                spacing: 6

                                FluentComboBox {
                                    Layout.preferredWidth: 150
                                    compact: true
                                    model: root.stateOptions
                                    currentIndex: Math.max(0, root.stateOptions.indexOf(outputRow.stateId))
                                    onActivated: outputModel.setProperty(outputRow.index, "stateId", currentText)
                                }
                                FluentComboBox {
                                    Layout.preferredWidth: 130
                                    compact: true
                                    model: root.connectionOptions
                                    currentIndex: Math.max(0, root.connectionOptions.indexOf(outputRow.connection))
                                    onActivated: outputModel.setProperty(outputRow.index, "connection", currentText)
                                }
                                FluentComboBox {
                                    Layout.preferredWidth: 120
                                    compact: true
                                    model: ["holding", "coil", "opcua", "ethernetip"]
                                    currentIndex: Math.max(0, ["holding", "coil", "opcua", "ethernetip"].indexOf(outputRow.region))
                                    onActivated: outputModel.setProperty(outputRow.index, "region", currentText)
                                }
                                FluentTextField {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 110
                                    Layout.preferredHeight: 28
                                    compact: true
                                    text: outputRow.target
                                    placeholderText: Language.text("地址/节点/tag")
                                    onTextEdited: outputModel.setProperty(outputRow.index, "target", text)
                                }
                                FluentButton {
                                    Layout.preferredWidth: 30
                                    compact: true
                                    kind: "subtle"
                                    iconName: "close"
                                    onClicked: outputModel.remove(outputRow.index)
                                }
                            }

                            RowLayout {
                                width: parent.width
                                spacing: 8
                                Label { text: Language.text("激活值"); color: Theme.textSecondary; font.pixelSize: 9 }
                                FluentTextField {
                                    Layout.preferredWidth: 100
                                    Layout.preferredHeight: 26
                                    compact: true
                                    text: outputRow.activeValue
                                    onTextEdited: outputModel.setProperty(outputRow.index, "activeValue", text)
                                }
                                Label { text: Language.text("复位值"); color: Theme.textSecondary; font.pixelSize: 9 }
                                FluentTextField {
                                    Layout.preferredWidth: 100
                                    Layout.preferredHeight: 26
                                    compact: true
                                    text: outputRow.inactiveValue
                                    onTextEdited: outputModel.setProperty(outputRow.index, "inactiveValue", text)
                                }
                                Item { Layout.fillWidth: true }
                            }
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: outputModel.count === 0
                    text: Language.text("还没有输出映射，点右上角「+ 输出」添加")
                    color: Theme.textMuted
                    font.pixelSize: 10
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            FluentButton {
                label: Language.text("取消")
                onClicked: root.close()
            }
            FluentButton {
                label: Language.text("保存")
                kind: "primary"
                onClicked: {
                    root.outputAccepted(root.collect())
                    root.close()
                }
            }
        }
    }
}
