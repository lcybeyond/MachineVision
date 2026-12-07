import QtQuick
import QtQuick.Controls
import com.lcy.theme
pragma ComponentBehavior: Bound

Switch {
    id: root

    implicitHeight: 30
    spacing: 8
    leftPadding: 0
    rightPadding: 0
    topPadding: 0
    bottomPadding: 0
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody

    indicator: Rectangle {
        x: root.leftPadding
        y: (root.availableHeight - height) / 2
        implicitWidth: 40
        implicitHeight: 22
        radius: height / 2
        color: !root.enabled ? Theme.surfaceMuted
                             : root.checked ? (root.hovered ? Theme.accentHover : Theme.accent)
                                            : (root.hovered ? Theme.controlHover : Theme.control)
        border.width: 1
        border.color: root.checked ? Theme.accent
                    : root.hovered ? Theme.textSecondary : Theme.borderStrong
        opacity: root.enabled ? 1.0 : 0.55

        Behavior on color { ColorAnimation { duration: Theme.durationFast } }
        Behavior on border.color { ColorAnimation { duration: Theme.durationFast } }

        Rectangle {
            anchors.fill: parent
            anchors.margins: -(Theme.focusRingWidth + 1)
            radius: (height) / 2
            color: "transparent"
            visible: root.activeFocus && root.enabled
            border.width: Theme.focusRingWidth
            border.color: Theme.focusRingOuter
        }

        Rectangle {
            width: 18
            height: 18
            radius: 9
            y: 1.5
            x: root.checked ? parent.width - width - 2 : 2
            color: root.checked ? Theme.textOnAccent
                                : root.enabled ? Theme.textMuted : Theme.textMuted

            Behavior on x { NumberAnimation { duration: Theme.durationNormal; easing.type: Easing.OutCubic } }
            Behavior on color { ColorAnimation { duration: Theme.durationFast } }
        }
    }

    contentItem: Text {
        leftPadding: root.indicator.width + root.spacing
        text: root.text
        visible: root.text !== ""
        color: root.enabled ? Theme.textSecondary : Theme.textMuted
        font: root.font
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
