import QtQuick
import com.lcy.language
import com.lcy.theme
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.algorithmManager
import "../components"
import "../dialogs"
pragma ComponentBehavior: Bound

// 全局脚本编辑器 —— 提供一个带行号的代码编辑器，用于编写和执行全局 JavaScript 脚本
// 包含工具栏（标题 + 执行按钮）和代码编辑区域（行号侧栏 + 编辑器主体）
Item {
    id: root

    // 脚本引擎对象，用于执行编辑器中的 JavaScript 代码
    property var scriptEngine: null

    // 组件初始化完成，记录日志
    Component.onCompleted: Logger.setStatus("全局脚本初始化完成")

    function scriptText() {
        return codeEdit.text
    }

    function setScriptText(text) {
        codeEdit.text = text || ""
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 顶部工具栏：标题 + 执行按钮
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 38
            color: Theme.panel

            // 底部边框分隔线
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Theme.border
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 8

                // 工具栏标题
                Label {
                    text: Language.text("全局脚本")
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    color: Theme.textMuted
                }

                // 弹性占位，将按钮推到右侧
                Item { Layout.fillWidth: true }

                FluentButton {
                    compact: true
                    kind: "subtle"
                    iconName: "info"
                    label: Language.text("函数")
                    onClicked: scriptHelpDialog.open()
                }

                // 执行按钮 —— 调用脚本引擎执行编辑器中的全局脚本代码
                FluentButton {
                    compact: true
                    kind: "primary"
                    iconName: "run"
                    label: Language.text("执行")
                    onClicked: {
                        if (root.scriptEngine)
                            root.scriptEngine.evaluate(codeEdit.text)
                    }
                }
            }
        }

        // 代码编辑区域 —— 编辑器底色与页面区分开，行号栏同色
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: Theme.editor
            border.width: 1
            border.color: Theme.border

        ScrollView {
            id: scrollView
            anchors.fill: parent
            clip: true

            // 内容尺寸由编辑器行组件决定
            contentWidth: editorRow.width
            contentHeight: editorRow.height

            // 编辑器行组件：行号侧栏 + 分隔线 + 代码编辑器
            Row {
                id: editorRow
                // 编辑区填满可视高度，点击空白处也能聚焦输入（文本超长时随内容增高）
                height: Math.max(codeEdit.contentHeight, scrollView.parent.height)

                // 行号侧栏 —— 显示每一行的行号（1-based）
                Rectangle {
                    id: gutter
                    width: 48
                    height: codeEdit.contentHeight
                    color: Theme.editor

                    Column {
                        anchors.right: parent.right
                        anchors.rightMargin: 8

                        // 使用 Repeater 根据代码行数动态生成行号标签
                        Repeater {
                            model: Math.max(codeEdit.lineCount, 1)

                            Label {
                                required property int index
                                width: 36
                                // 行高与编辑器一致：固定 20 会在十几行后逐行错位
                                height: codeEdit.lineCount > 0
                                        ? codeEdit.contentHeight / codeEdit.lineCount
                                        : 20
                                text: index + 1
                                color: Theme.textMuted
                                font.family: Theme.fontFamilyMono
                                font.pixelSize: 13
                                horizontalAlignment: Text.AlignRight
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                }

                // 行号与编辑器之间的分隔线
                Rectangle {
                    width: 1
                    height: codeEdit.contentHeight
                    color: Theme.border
                }

                // 代码编辑器主体 —— 多行纯文本编辑器，支持等宽字体、Tab 缩进和鼠标选中
                TextEdit {
                    id: codeEdit
                    objectName: "scriptCodeEdit"
                    ScriptHighlighter {
                        textDocument: codeEdit.textDocument
                        darkMode: Theme.darkMode
                    }
                    // 宽度取可用宽度减去行号栏宽度与较大值（至少包含右侧 32px 内边距）
                    width: Math.max(scrollView.availableWidth - 49,
                                    contentWidth + 32)
                    height: Math.max(contentHeight, scrollView.parent.height)
                    leftPadding: 16
                    color: Theme.textPrimary
                    font.family: Theme.fontFamilyMono
                    font.pixelSize: 13
                    text: ""
                    // Tab 键缩进距离
                    tabStopDistance: 32
                    selectByMouse: true
                    focus: root.visible
                    activeFocusOnTab: true
                    persistentSelection: true
                    wrapMode: TextEdit.NoWrap
                    selectionColor: Theme.selection
                    selectedTextColor: Theme.textOnAccent
                    cursorVisible: true
                    activeFocusOnPress: true

                    // 点击编辑器任意位置时显式抢回焦点，避免页面切换后第一次点击只选中文本/
                    // 只移动光标但不进入编辑状态。
                    TapHandler {
                        onTapped: codeEdit.forceActiveFocus()
                    }
                }
            }
        }
        }
    }

    ScriptHelpDialog {
        id: scriptHelpDialog
    }
}
