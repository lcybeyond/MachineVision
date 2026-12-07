import QtQuick
import QtQuick.Controls
import com.lcy.theme
pragma ComponentBehavior: Bound

SpinBox {
    id: root

    // 端口、寄存器地址等数值不要千分位分组（15020 不能显示成 15,020）
    locale: Qt.locale("C")

    property bool compact: false

    implicitHeight: compact ? 30 : 34
    // SpinBox 默认自带 Control padding，会叠在 contentItem 的 leftPadding 上，
    // 导致数字比普通输入框更靠右、看起来“前面多了一段空格”。清零后由
    // contentItem 统一使用与 FluentTextField 相同的 10px 左内边距。
    padding: 0
    leftPadding: 0
    // 右侧给加/减按钮留出点击区域；否则 contentItem 会盖住 up/down 指示器，
    // 点击上下箭头会被 TextInput 吃掉，表现得“点了没反应”。
    rightPadding: 30
    topPadding: 0
    bottomPadding: 0
    editable: true
    font.family: Theme.fontFamily
    font.pixelSize: compact ? Theme.fontCaption : Theme.fontBody
    hoverEnabled: true

    background: Rectangle {
        radius: Theme.controlRadius
        color: !root.enabled ? Theme.surfaceMuted : Theme.input
        border.width: root.activeFocus ? 2 : 1
        border.color: root.activeFocus ? Theme.accent
                    : root.hovered ? Theme.borderStrong : Theme.border
        opacity: root.enabled ? 1.0 : 0.65
    }

    contentItem: TextInput {
        id: valueInput

        leftPadding: 10
        rightPadding: 30
        text: root.textFromValue(root.value, root.locale)
        color: root.enabled ? Theme.textPrimary : Theme.textMuted
        font: root.font
        horizontalAlignment: TextInput.AlignLeft
        verticalAlignment: TextInput.AlignVCenter
        selectByMouse: true
        readOnly: !root.editable
        validator: root.validator
        inputMethodHints: Qt.ImhFormattedNumbersOnly

        onEditingFinished: {
            root.value = root.valueFromText(text, root.locale)
            text = root.textFromValue(root.value, root.locale)
        }

        Connections {
            target: root
            function onValueChanged() {
                if (!valueInput.activeFocus)
                    valueInput.text = root.textFromValue(root.value, root.locale)
            }
        }
    }

    up.indicator: Rectangle {
        x: root.width - width - 1
        y: 1
        width: 26
        height: (root.height - 3) / 2
        color: root.up.hovered ? Theme.controlHover
                              : root.up.pressed ? Theme.controlPressed : "transparent"
        radius: 3

        FluentIcon {
            anchors.centerIn: parent
            width: 10
            height: 10
            name: "chevronUp"
            color: root.enabled ? Theme.textSecondary : Theme.textMuted
        }
    }

    down.indicator: Rectangle {
        x: root.width - width - 1
        y: root.height / 2 + 0.5
        width: 26
        height: (root.height - 3) / 2
        color: root.down.hovered ? Theme.controlHover
                                : root.down.pressed ? Theme.controlPressed : "transparent"
        radius: 3

        FluentIcon {
            anchors.centerIn: parent
            width: 10
            height: 10
            name: "chevronDown"
            color: root.enabled ? Theme.textSecondary : Theme.textMuted
        }
    }
}
