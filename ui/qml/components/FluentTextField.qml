import QtQuick
import QtQuick.Controls
import com.lcy.theme
pragma ComponentBehavior: Bound

TextField {
    id: root

    property bool compact: false
    property bool invalid: false

    implicitHeight: compact ? 30 : 34
    color: enabled ? Theme.textPrimary : Theme.textMuted
    placeholderTextColor: Theme.textMuted
    selectionColor: Theme.selection
    selectedTextColor: Theme.textPrimary
    font.family: Theme.fontFamily
    font.pixelSize: compact ? Theme.fontCaption : Theme.fontBody
    leftPadding: 10
    rightPadding: 10
    topPadding: 0
    bottomPadding: 0
    verticalAlignment: TextInput.AlignVCenter
    selectByMouse: true
    hoverEnabled: true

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
