import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.language
import com.lcy.theme
import com.lcy.algorithmManager
import "../components"
pragma ComponentBehavior: Bound

// 动作脚本放大编辑：用于状态进入/退出、迁移动作等长脚本。
Popup {
    id: root

    property string dialogTitle: ""
    property string scriptText: ""
    signal acceptedText(string text)

    modal: true
    padding: 0
    width: Math.max(760, (Overlay.overlay ? Overlay.overlay.width : 1280) * 0.72)
    height: Math.max(520, (Overlay.overlay ? Overlay.overlay.height : 800) * 0.78)
    anchors.centerIn: Overlay.overlay
    closePolicy: Popup.CloseOnEscape
    focus: true

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1
                          duration: Theme.durationFast; easing.type: Easing.OutCubic }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0
                          duration: Theme.durationFast; easing.type: Easing.InCubic }
    }

    function openFor(title, text) {
        dialogTitle = title
        scriptText = text || ""
        editor.text = scriptText
        open()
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
            Label {
                Layout.fillWidth: true
                text: root.dialogTitle
                color: Theme.textPrimary
                font.pixelSize: 16
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            FluentButton {
                compact: true
                kind: "subtle"
                iconName: "info"
                label: Language.text("函数")
                onClicked: actionHelpDialog.open()
            }
            FluentButton {
                compact: true
                kind: "subtle"
                iconName: "close"
                onClicked: root.close()
            }
        }

        Label {
            Layout.fillWidth: true
            text: Language.text("放大编辑动作脚本；按 Esc 取消，保存后写回状态机。")
            color: Theme.textMuted
            font.pixelSize: 10
        }

        // 用 TextArea 而不是只读 TextEdit，保证可以直接编辑并保持语法高亮
        ScrollView {
            id: editorScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            TextArea {
                id: editor
                text: root.scriptText
                color: Theme.textPrimary
                selectionColor: Theme.selection
                selectedTextColor: Theme.textOnAccent
                font.family: Theme.fontFamilyMono
                font.pixelSize: 13
                wrapMode: TextEdit.Wrap
                selectByMouse: true
                leftPadding: 12
                rightPadding: 12
                topPadding: 10
                bottomPadding: 10
                background: Rectangle {
                    color: Theme.editor
                    radius: Theme.controlRadius
                    border.color: editor.activeFocus ? Theme.accent : Theme.border
                    border.width: editor.activeFocus ? 2 : 1
                }

                ScriptHighlighter {
                    textDocument: editor.textDocument
                    darkMode: Theme.darkMode
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: Language.text("行数：") + editor.lineCount
                color: Theme.textMuted
                font.pixelSize: 10
            }
            FluentButton {
                label: Language.text("取消")
                onClicked: root.close()
            }
            FluentButton {
                label: Language.text("保存")
                kind: "primary"
                onClicked: {
                    root.acceptedText(editor.text)
                    root.close()
                }
            }
        }
    }

    ScriptHelpDialog {
        id: actionHelpDialog
    }
}
