import QtQuick
import QtQuick.Controls
import com.lcy.theme
import com.lcy.algorithmManager
pragma ComponentBehavior: Bound

TextArea {
    id: root

    property bool invalid: false

    implicitHeight: 88
    color: enabled ? Theme.textPrimary : Theme.textMuted
    placeholderTextColor: Theme.textMuted
    selectionColor: Theme.selection
    selectedTextColor: Theme.textPrimary
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody
    leftPadding: 10
    rightPadding: 10
    topPadding: 8
    bottomPadding: 8
    wrapMode: TextEdit.Wrap
    selectByMouse: true
    hoverEnabled: true

    ScriptHighlighter {
        textDocument: root.textDocument
        darkMode: Theme.darkMode
    }

    background: Rectangle {
        radius: Theme.controlRadius
        color: !root.enabled ? Theme.surfaceMuted
                              : root.activeFocus ? Theme.control : Theme.input
        border.width: root.activeFocus ? 2 : 1
        border.color: root.invalid ? Theme.danger
                    : root.activeFocus ? Theme.accent
                    : root.hovered ? Theme.borderStrong : Theme.border
        opacity: root.enabled ? 1.0 : 0.65

        Behavior on color { ColorAnimation { duration: Theme.durationFast } }
        Behavior on border.color { ColorAnimation { duration: Theme.durationFast } }
    }
}
