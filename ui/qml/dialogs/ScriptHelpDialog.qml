import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.algorithmManager
import com.lcy.language
import com.lcy.theme
import "../components"
pragma ComponentBehavior: Bound

// 脚本函数提示：只列出 MachineVision 自己提供的全局函数，不列 JS 内置函数。
Popup {
    id: root

    property string query: ""

    modal: true
    padding: 0
    width: 720
    height: 560
    anchors.centerIn: Overlay.overlay
    closePolicy: Popup.CloseOnEscape

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1
                          duration: Theme.durationFast; easing.type: Easing.OutCubic }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0
                          duration: Theme.durationFast; easing.type: Easing.InCubic }
    }

    ScriptReference { id: reference }

    function filteredEntries() {
        var all = reference.functions()
        var text = root.query.trim().toLowerCase()
        if (text === "")
            return all
        var result = []
        for (var i = 0; i < all.length; ++i) {
            var item = all[i]
            if ((item.name + " " + item.signature + " " + item.description + " " + item.category)
                    .toLowerCase().indexOf(text) >= 0)
                result.push(item)
        }
        return result
    }

    background: Rectangle {
        color: Theme.surfaceRaised
        radius: Theme.radiusLarge
        border.color: Theme.border
        border.width: 1
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Label {
                    text: Language.text("脚本函数提示")
                    color: Theme.textPrimary
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }
                Label {
                    text: Language.text("以下是可以直接在脚本中调用的 MachineVision 函数；JS 内置函数不在此列出。")
                    color: Theme.textMuted
                    font.pixelSize: 10
                    wrapMode: Text.WordWrap
                }
            }
            FluentButton {
                compact: true
                kind: "subtle"
                iconName: "close"
                onClicked: root.close()
            }
        }

        FluentTextField {
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            placeholderText: Language.text("搜索函数名、参数或用途…")
            text: root.query
            onTextEdited: root.query = text
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            ListView {
                id: functionList
                width: parent.width
                model: root.filteredEntries()
                spacing: 3
                clip: true

                delegate: ColumnLayout {
                    id: functionRow
                    required property var modelData
                    required property int index

                    width: ListView.view.width
                    spacing: 3

                    Label {
                        Layout.fillWidth: true
                        visible: functionRow.index === 0
                                 || root.filteredEntries()[functionRow.index - 1].category
                                    !== functionRow.modelData.category
                        text: functionRow.modelData.category
                        color: Theme.accent
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        topPadding: 5
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: functionContent.implicitHeight + 12
                        radius: Theme.controlRadius
                        color: functionHover.containsMouse ? Theme.hover : Theme.surface

                        ColumnLayout {
                            id: functionContent
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 2

                            Label {
                                text: functionRow.modelData.signature
                                color: Theme.textPrimary
                                font.family: Theme.fontFamilyMono
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                            }
                            Label {
                                Layout.fillWidth: true
                                text: functionRow.modelData.description
                                color: Theme.textMuted
                                font.pixelSize: 10
                                wrapMode: Text.WordWrap
                            }
                        }

                        MouseArea {
                            id: functionHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.ArrowCursor
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: Language.text("共 ") + root.filteredEntries().length + Language.text(" 个函数")
                color: Theme.textMuted
                font.pixelSize: 10
            }
            FluentButton {
                label: Language.text("关闭")
                onClicked: root.close()
            }
        }
    }
}
