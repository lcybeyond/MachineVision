pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import com.lcy.theme

ComboBox {
    id: root

    property bool compact: false
    property var textFormatter: null

    function formattedText(value) {
        var text = value === undefined || value === null ? "" : String(value)
        return textFormatter ? String(textFormatter(text)) : text
    }

    implicitHeight: compact ? 30 : 34
    font.family: Theme.fontFamily
    font.pixelSize: compact ? Theme.fontCaption : Theme.fontBody
    leftPadding: 10
    rightPadding: 34
    hoverEnabled: true

    contentItem: Text {
        // ComboBox 的 contentItem 已经由控件按 leftPadding/rightPadding 摆放，
        // 这里再加一层 padding 会让文字比 TextField/SpinBox 多缩进 10px。
        leftPadding: 0
        rightPadding: 0
        text: root.displayText
        color: root.enabled ? Theme.textPrimary : Theme.textMuted
        font: root.font
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    indicator: FluentIcon {
        x: root.width - width - 10
        y: (root.height - height) / 2
        width: 14
        height: 14
        name: root.popup.visible ? "chevronUp" : "chevronDown"
        color: root.enabled ? Theme.textSecondary : Theme.textMuted
        rotation: root.popup.visible ? 180 : 0

        Behavior on rotation { NumberAnimation { duration: Theme.durationFast } }
    }

    background: Rectangle {
        radius: Theme.controlRadius
        color: !root.enabled ? Theme.surfaceMuted
                              : root.activeFocus ? Theme.control : Theme.input
        border.width: root.activeFocus ? 2 : 1
        border.color: root.activeFocus ? Theme.accent
                    : root.hovered ? Theme.borderStrong : Theme.border
        opacity: root.enabled ? 1.0 : 0.65

        Behavior on color { ColorAnimation { duration: Theme.durationFast } }
        Behavior on border.color { ColorAnimation { duration: Theme.durationFast } }
    }

    popup: Popup {
        y: root.height + 4
        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1
                              duration: Theme.durationFast; easing.type: Easing.OutCubic }
        }
        exit: Transition {
            NumberAnimation { property: "opacity"; from: 1; to: 0
                              duration: Theme.durationFast; easing.type: Easing.InCubic }
        }
        width: root.width
        implicitHeight: Math.min(contentItem.implicitHeight + 8, 280)
        padding: 4

        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: root.delegateModel
            currentIndex: root.highlightedIndex
            ScrollIndicator.vertical: ScrollIndicator { }
        }

        background: Rectangle {
            color: Theme.surfaceRaised
            radius: Theme.controlRadius
            border.width: 1
            border.color: Theme.borderStrong
        }
    }

    delegate: ItemDelegate {
        id: item

        required property int index
        required property var modelData

        readonly property string itemText: root.textRole === ""
                                            ? String(modelData || "")
                                            : String(modelData ? modelData[root.textRole] || "" : "")

        width: ListView.view ? ListView.view.width : root.width
        height: 32
        highlighted: root.highlightedIndex === index
        padding: 0

        contentItem: Text {
            leftPadding: 10
            rightPadding: 10
            text: root.formattedText(item.itemText)
            color: Theme.textPrimary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }

        background: Rectangle {
            radius: 3
            color: item.highlighted ? Theme.selection
                                    : item.hovered ? Theme.hover : "transparent"
        }
    }
}
