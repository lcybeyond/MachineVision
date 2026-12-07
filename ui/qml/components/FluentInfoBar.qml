import QtQuick
import QtQuick.Controls
import com.lcy.theme
pragma ComponentBehavior: Bound

// Fluent InfoBar: an inline message band with severities info / success /
// warning / error. Anchors rather than layouts: the message must be able to
// wrap, and layout implicit widths would otherwise push past the band and clip.
// The owner controls visibility; the close button emits `closed`.
Rectangle {
    id: root

    property string severity: "info"        // info | success | warning | error
    property string title: ""
    property string message: ""
    property bool closable: true
    property bool showIcon: true

    readonly property bool isError: severity === "error"
    readonly property bool isWarning: severity === "warning"
    readonly property bool isSuccess: severity === "success"
    readonly property string iconName: isError ? "error"
                                             : isWarning ? "warning"
                                             : isSuccess ? "check" : "info"
    readonly property color accentColor: isError ? Theme.danger
                                       : isWarning ? Theme.warning
                                       : isSuccess ? Theme.success : Theme.accent

    signal closed()

    implicitHeight: textColumn.implicitHeight + Theme.spacingMd * 2
    radius: Theme.controlRadius
    color: isError ? Theme.dangerSoft
                   : isWarning ? Theme.warningSoft
                   : isSuccess ? Theme.successSoft : Theme.accentSoft
    border.width: 1
    border.color: accentColor
    Accessible.role: Accessible.AlertMessage
    Accessible.name: title !== "" ? title : message
    Accessible.description: title !== "" ? message : ""

    FluentIcon {
        id: icon
        x: Theme.spacingMd
        y: Theme.spacingMd
        width: 16
        height: 16
        visible: root.showIcon
        name: root.iconName
        strokeWidth: 1.6
        color: root.accentColor
    }

    FluentButton {
        id: closeButton
        width: 30
        height: 30
        anchors.right: parent.right
        anchors.rightMargin: 6
        anchors.top: parent.top
        anchors.topMargin: 6
        visible: root.closable
        kind: "subtle"
        iconName: "close"
        compact: true
        Accessible.name: qsTr("Dismiss message")
        onClicked: root.closed()
    }

    Column {
        id: textColumn
        anchors.left: root.showIcon ? icon.right : parent.left
        anchors.leftMargin: Theme.spacingMd
        anchors.right: root.closable ? closeButton.left : parent.right
        anchors.rightMargin: Theme.spacingMd
        anchors.top: parent.top
        anchors.topMargin: Theme.spacingMd
        spacing: Theme.spacingXs

        Label {
            width: parent.width
            visible: root.title !== ""
            text: root.title
            color: Theme.textPrimary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBodyLarge
            font.weight: Font.DemiBold
            lineHeight: Theme.lineHeightBodyLarge
            lineHeightMode: Text.FixedHeight
            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
        }

        Label {
            width: parent.width
            visible: root.message !== ""
            text: root.message
            color: Theme.textSecondary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            lineHeight: Theme.lineHeightBody
            lineHeightMode: Text.FixedHeight
            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
        }
    }
}
