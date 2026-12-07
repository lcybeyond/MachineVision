import QtQuick
import QtQuick.Controls
import com.lcy.theme
pragma ComponentBehavior: Bound

// Fluent slider. Deterministic styling: 4px track, 20px handle, 2px focus ring.
Slider {
    id: root

    implicitHeight: 32
    focusPolicy: Qt.StrongFocus
    Accessible.role: Accessible.Slider

    background: Rectangle {
        x: root.leftPadding
        y: root.topPadding + root.availableHeight / 2 - height / 2
        width: root.availableWidth
        height: 4
        radius: Theme.radiusSmall
        color: Theme.surfaceMuted

        Rectangle {
            width: root.visualPosition * parent.width
            height: parent.height
            radius: Theme.radiusSmall
            color: Theme.accent
            Behavior on color { ColorAnimation { duration: Theme.durationFast } }
        }
    }

    handle: Rectangle {
        x: root.leftPadding + root.visualPosition * (root.availableWidth - width)
        y: root.topPadding + root.availableHeight / 2 - height / 2
        width: 20
        height: 20
        radius: 10
        color: root.pressed ? Theme.accentPressed
                            : root.hovered ? Theme.accentHover : Theme.control
        border.width: 2
        border.color: root.enabled ? Theme.accent : Theme.border
        opacity: root.enabled ? 1.0 : 0.48

        // Fluent two-tone focus ring around the handle.
        Rectangle {
            anchors.fill: parent
            anchors.margins: -(Theme.focusRingWidth + 1)
            radius: width / 2
            color: "transparent"
            visible: root.activeFocus
            border.width: Theme.focusRingWidth
            border.color: Theme.focusRingOuter
        }

        Behavior on color { ColorAnimation { duration: Theme.durationFast } }
    }
}
