import QtQuick
import QtQuick.Controls
import com.lcy.theme
pragma ComponentBehavior: Bound

TabButton {
    id: root

    implicitHeight: 36
    leftPadding: 14
    rightPadding: 14
    hoverEnabled: true

    contentItem: Text {
        text: root.text
        color: root.checked || root.hovered ? Theme.textPrimary : Theme.textSecondary
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontBody
        font.weight: root.checked ? Font.DemiBold : Font.Normal
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }

    background: Item {
        Rectangle {
            anchors.fill: parent
            radius: 3
            color: root.checked ? Theme.surfaceRaised
                                : root.hovered ? Theme.hover
                                : Qt.rgba(Theme.hover.r, Theme.hover.g, Theme.hover.b, 0)
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 2
            color: root.checked ? Theme.accent : "transparent"
        }

        // 键盘焦点必须可见：外圈 + 内圈，和 FluentButton 保持一致
        Rectangle {
            anchors.fill: parent
            anchors.margins: -(Theme.focusRingWidth + 1)
            radius: 3 + Theme.focusRingWidth + 1
            color: "transparent"
            visible: root.activeFocus
            border.width: Theme.focusRingWidth
            border.color: Theme.focusRingOuter
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: -1
            radius: 4
            color: "transparent"
            visible: root.activeFocus
            border.width: Theme.focusRingInnerWidth
            border.color: Theme.focusRingInner
        }
    }
}
