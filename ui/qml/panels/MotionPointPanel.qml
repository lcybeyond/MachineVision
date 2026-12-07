pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.language
import com.lcy.theme
import "../components"

// 运动页右侧的「点位库 / 当前位置」面板。
// 通过 page 属性读写点位与位置数据。
Rectangle {
    id: panel

    property var page: null

    implicitWidth: 0
    implicitHeight: 0

    component FieldLabel: FluentFieldLabel {
    }

    component SectionTitle: FluentSectionTitle {
    }

    component EditorButton: FluentActionButton {
        enabledButton: panel.page.motionManager !== null
    }

    color: Theme.panel

    ColumnLayout {
        // 只按内容高度排布，避免 ColumnLayout 在多余高度里把各区块拉开，
        // 点位列表和按钮整体靠上。
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            SectionTitle { Layout.fillWidth: true; text: Language.text("点位库") }
            Label {
                text: panel.page.workingPoints.length
                color: Theme.textMuted
                font.pixelSize: 10
            }
        }

        RowLayout {
            Layout.fillWidth: true
            EditorButton {
                Layout.fillWidth: true
                label: Language.text("+ 点位")
                onClicked: panel.page.addPoint()
            }
            EditorButton {
                Layout.fillWidth: true
                label: Language.text("删除")
                danger: true
                available: panel.page.selectedPointIndex >= 0
                onClicked: panel.page.removeSelectedPoint()
            }
        }

        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(250, Math.max(82, panel.page.workingPoints.length * 54))
            clip: true
            spacing: 3
            model: panel.page.workingPoints
            ScrollBar.vertical: ScrollBar {
                id: pointScrollBar
                policy: ScrollBar.AsNeeded
                width: 8

                background: Rectangle { color: "transparent" }
                contentItem: Rectangle {
                    implicitWidth: 5
                    radius: 2.5
                    color: Theme.borderStrong
                    opacity: pointScrollBar.pressed ? 1 : 0.75
                }
            }

            delegate: Rectangle {
                id: pointRow
                required property var modelData
                required property int index

                // 右侧给滚动条留 10px，避免滚动条压住点位卡片内容
                width: Math.max(0, ListView.view.width - 10)
                height: 50
                radius: 4
                color: index === panel.page.selectedPointIndex
                       ? Theme.selection
                       : pointHover.containsMouse ? Theme.hover : "transparent"
                border.width: 1
                border.color: index === panel.page.selectedPointIndex ? Theme.accent : Theme.border
                Behavior on color { ColorAnimation { duration: Theme.durationFast } }
                Behavior on border.color { ColorAnimation { duration: Theme.durationFast } }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 1
                    Label {
                        text: pointRow.modelData.id + "  " + (pointRow.modelData.name || "")
                        color: Theme.textPrimary
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                    Label {
                        Layout.fillWidth: true
                        text: panel.page.axisSummary(pointRow.modelData)
                        color: Theme.textMuted
                        font.family: Theme.fontFamilyMono
                        font.pixelSize: 9
                        elide: Text.ElideRight
                    }
                }

                MouseArea {
                    id: pointHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        panel.page.selectedPointIndex = pointRow.index
                        panel.page.revision += 1
                    }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            visible: panel.page.selectedPointIndex >= 0

            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 8
                rowSpacing: 5
                FieldLabel { text: Language.text("点位 ID") }
                FluentTextField {
                    Layout.fillWidth: true
                    text: panel.page.pointValue("id", "")
                    onEditingFinished: panel.page.setPointField("id", text.trim().toUpperCase())
                }
                FieldLabel { text: Language.text("名称") }
                FluentTextField {
                    Layout.fillWidth: true
                    text: panel.page.pointValue("name", "")
                    onEditingFinished: panel.page.setPointField("name", text)
                }
            }

            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 8
                rowSpacing: 4

                Repeater {
                    model: panel.page.workingAxes
                    RowLayout {
                        id: axisRow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 6

                        FieldLabel {
                            Layout.preferredWidth: 20
                            text: String(axisRow.modelData.id || "").toUpperCase()
                        }
                        FluentTextField {
                            Layout.fillWidth: true
                            text: {
                                panel.page.revision
                                return Number(panel.page.pointCoordinate(axisRow.modelData.id, 0)).toFixed(3)
                            }
                            horizontalAlignment: TextInput.AlignRight
                            onEditingFinished: panel.page.setPointCoordinate(axisRow.modelData.id, text)
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                EditorButton {
                    Layout.fillWidth: true
                    label: Language.text("采当前位置")
                    available: !panel.page.busy
                    onClicked: panel.page.captureCurrentPosition()
                }
                EditorButton {
                    Layout.fillWidth: true
                    label: Language.text("移动到此点位")
                    primary: true
                    available: !panel.page.busy
                    onClicked: panel.page.moveSelectedPoint()
                }
            }
        }
    }
}
