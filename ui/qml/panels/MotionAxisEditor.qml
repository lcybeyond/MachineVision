pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.language
import com.lcy.theme
import "../components"

// 运动页中间的「轴参数 / 寄存器映射」表单。
// 通过 page 属性读取选中轴与连接列表，写回也走页面函数。
Rectangle {
    id: panel

    property var page: null

    // 避免根物件带上 ScrollView 内容的隐式尺寸，在 RowLayout 里被压缩
    implicitWidth: 0
    implicitHeight: 0

    component FieldLabel: FluentFieldLabel {
    }

    component SectionTitle: FluentSectionTitle {
    }

    color: Theme.canvas

    ScrollView {
        anchors.fill: parent
        anchors.margins: 14
        clip: true

        ColumnLayout {
            width: parent.width
            spacing: 12

            SectionTitle { text: Language.text("轴参数") }

            GridLayout {
                Layout.fillWidth: true
                columns: 4
                columnSpacing: 10
                rowSpacing: 6

                FieldLabel { text: Language.text("轴 ID") }
                FluentTextField {
                    Layout.fillWidth: true
                    Layout.columnSpan: 1
                    text: panel.page.axisValue("id", "")
                    onEditingFinished: panel.page.setAxis("id", text.trim().toUpperCase())
                }
                FieldLabel { text: Language.text("显示名称") }
                FluentTextField {
                    Layout.fillWidth: true
                    text: panel.page.axisValue("name", "")
                    onEditingFinished: panel.page.setAxis("name", text)
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 18
                FieldLabel { text: Language.text("启用") }
                FluentSwitch {
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 22
                    checked: Boolean(panel.page.axisValue("enabled", true))
                    onToggled: panel.page.setAxis("enabled", checked)
                }
                FieldLabel { text: Language.text("模拟轴") }
                FluentSwitch {
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 22
                    checked: Boolean(panel.page.axisValue("simulate", true))
                    onToggled: panel.page.setAxis("simulate", checked)
                }
                Item { Layout.fillWidth: true }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }
            SectionTitle { text: Language.text("Modbus TCP 连接") }

            GridLayout {
                Layout.fillWidth: true
                columns: 4
                columnSpacing: 10
                rowSpacing: 6

                FieldLabel { text: Language.text("连接") }
                FluentComboBox {
                    Layout.fillWidth: true
                    model: panel.page.connectionChoices
                    currentIndex: {
                        panel.page.revision
                        var name = String(panel.page.axisValue("connectionName", ""))
                        var index = panel.page.connectionChoices.indexOf(name)
                        return index >= 0 ? index : 0
                    }
                    onActivated: panel.page.setAxis("connectionName",
                                              currentIndex === 0 ? "" : currentText)
                }
                FieldLabel { text: "IP" }
                FluentTextField {
                    Layout.fillWidth: true
                    text: panel.page.axisValue("ip", "127.0.0.1")
                    onEditingFinished: panel.page.setAxis("ip", text.trim())
                }

                FieldLabel { text: Language.text("端口") }
                FluentSpinBox {
                    Layout.fillWidth: true
                    from: 1
                    to: 65535
                    value: Number(panel.page.axisValue("port", 502))
                    onValueModified: panel.page.setAxisNumber("port", value)
                }
                FieldLabel { text: Language.text("从站号") }
                FluentSpinBox {
                    Layout.fillWidth: true
                    from: 0
                    to: 255
                    value: Number(panel.page.axisValue("slaveId", 1))
                    onValueModified: panel.page.setAxisNumber("slaveId", value)
                }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }
            SectionTitle { text: Language.text("位置与比例") }

            GridLayout {
                Layout.fillWidth: true
                columns: 4
                columnSpacing: 10
                rowSpacing: 6

                FieldLabel { text: Language.text("目标位置寄存器") }
                FluentSpinBox {
                    Layout.fillWidth: true
                    from: -1
                    to: 65535
                    value: Number(panel.page.axisValue("positionRegister", -1))
                    onValueModified: panel.page.setAxisNumber("positionRegister", value)
                }
                FieldLabel { text: Language.text("位置字数") }
                FluentComboBox {
                    Layout.fillWidth: true
                    model: ["1", "2"]
                    currentIndex: Number(panel.page.axisValue("positionWords", 2)) === 1 ? 0 : 1
                    onActivated: panel.page.setAxisNumber("positionWords", Number(currentText))
                }

                FieldLabel { text: Language.text("字序") }
                FluentComboBox {
                    Layout.fillWidth: true
                    model: [Language.text("高字在前"), Language.text("低字在前")]
                    currentIndex: String(panel.page.axisValue("wordOrder", "highFirst")) === "lowFirst" ? 1 : 0
                    onActivated: panel.page.setAxis("wordOrder",
                                              currentIndex === 1 ? "lowFirst" : "highFirst")
                }
                FieldLabel { text: Language.text("比例 脉冲/单位") }
                FluentTextField {
                    Layout.fillWidth: true
                    text: Number(panel.page.axisValue("positionScale", 1))
                    onEditingFinished: panel.page.setAxisNumber("positionScale", text)
                }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }
            SectionTitle { text: Language.text("寄存器映射") }

            GridLayout {
                Layout.fillWidth: true
                columns: 4
                columnSpacing: 10
                rowSpacing: 6

                Repeater {
                    model: [
                        { key: "speedRegister", label: Language.text("速度寄存器"), fallback: -1 },
                        { key: "speed", label: Language.text("速度值"), fallback: 0 },
                        { key: "accelerationRegister", label: Language.text("加速度寄存器"), fallback: -1 },
                        { key: "acceleration", label: Language.text("加速度值"), fallback: 0 },
                        { key: "commandRegister", label: Language.text("命令寄存器"), fallback: -1 },
                        { key: "homeCommand", label: Language.text("回零命令值"), fallback: 1 },
                        { key: "moveCommand", label: Language.text("移动命令值"), fallback: 2 },
                        { key: "stopCommand", label: Language.text("停止命令值"), fallback: 3 },
                        { key: "doneRegister", label: Language.text("完成信号寄存器"), fallback: -1 },
                        { key: "doneValue", label: Language.text("完成信号值"), fallback: 1 },
                        { key: "alarmRegister", label: Language.text("报警寄存器"), fallback: -1 },
                        { key: "alarmMask", label: Language.text("报警掩码"), fallback: 0 },
                        { key: "feedbackRegister", label: Language.text("反馈位置寄存器"), fallback: -1 }
                    ]

                    delegate: Item {
                        id: registerField
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: 44

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 3
                            FieldLabel { text: registerField.modelData.label }
                            FluentSpinBox {
                                Layout.fillWidth: true
                                from: -1
                                to: 65535
                                value: Number(panel.page.axisValue(registerField.modelData.key,
                                                            registerField.modelData.fallback))
                                onValueModified: panel.page.setAxisNumber(
                                                     registerField.modelData.key, value)
                            }
                        }
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }
            SectionTitle { text: Language.text("时序") }

            GridLayout {
                Layout.fillWidth: true
                columns: 6
                columnSpacing: 10
                rowSpacing: 6

                FieldLabel { text: Language.text("动作超时 ms") }
                FluentSpinBox {
                    Layout.fillWidth: true
                    from: 100
                    to: 300000
                    stepSize: 100
                    value: Number(panel.page.axisValue("timeoutMs", 30000))
                    onValueModified: panel.page.setAxisNumber("timeoutMs", value)
                }
                FieldLabel { text: Language.text("稳定等待 ms") }
                FluentSpinBox {
                    Layout.fillWidth: true
                    from: 0
                    to: 10000
                    stepSize: 10
                    value: Number(panel.page.axisValue("settleMs", 80))
                    onValueModified: panel.page.setAxisNumber("settleMs", value)
                }
                FieldLabel { text: Language.text("连接超时 ms") }
                FluentSpinBox {
                    Layout.fillWidth: true
                    from: 100
                    to: 30000
                    stepSize: 100
                    value: Number(panel.page.axisValue("connectTimeoutMs", 3000))
                    onValueModified: panel.page.setAxisNumber("connectTimeoutMs", value)
                }
            }

            Label {
                Layout.fillWidth: true
                text: Language.text("寄存器地址必须按伺服或 PLC 手册填写。模拟轴用于没有设备时验证状态机点位流程。")
                color: Theme.textMuted
                font.pixelSize: 10
                wrapMode: Text.WordWrap
            }
        }
    }
}
