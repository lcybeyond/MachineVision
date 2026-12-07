import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.theme
pragma ComponentBehavior: Bound

MenuItem {
    id: root

    property string iconName: ""

    implicitHeight: 34
    leftPadding: 10
    rightPadding: 10
    hoverEnabled: true

    contentItem: RowLayout {
        spacing: 8

        FluentIcon {
            visible: root.iconName !== ""
            name: root.iconName
            color: Theme.textSecondary
            Layout.preferredWidth: 14
            Layout.preferredHeight: 14
        }

        Text {
            Layout.fillWidth: true
            text: root.text
            color: Theme.textPrimary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
    }

    background: Rectangle {
        radius: 3
        color: root.highlighted ? Theme.selection
                                : root.hovered ? Theme.hover : "transparent"
    
        Rectangle {
            anchors.fill: parent
            anchors.margins: -1
            radius: 4
            color: "transparent"
            visible: root.activeFocus
            border.width: Theme.focusRingWidth
            border.color: Theme.focusRingOuter
        }
}
}
