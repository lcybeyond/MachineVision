import QtQuick
import com.lcy.language
import com.lcy.theme
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.algorithmManager
import "../components"
pragma ComponentBehavior: Bound

// 算法脚本编辑对话框 —— 以弹窗形式提供算法脚本的编辑、保存和执行功能
// 支持加载/保存脚本文件，内置代码编辑器，可运行和停止脚本
Popup {
    id: root

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.durationFast
                          easing.type: Easing.OutCubic }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.durationFast
                          easing.type: Easing.InCubic }
    }
    // 弹窗居中显示，尺寸为覆盖层的 60% 宽、80% 高
    anchors.centerIn: Overlay.overlay
    width: Math.max(480, (Overlay.overlay ? Overlay.overlay.width : 1280) * 0.6)
    height: Math.max(360, (Overlay.overlay ? Overlay.overlay.height : 800) * 0.8)
    focus: true
    // 按 ESC 键可关闭弹窗
    closePolicy: Popup.CloseOnEscape
    // 模态弹窗，阻止与背景交互
    modal: true
    padding: 0
    // 当前算法索引，对应 Algo0~AlgoN 的配置键
    property int currentIndex: 0
    // 脚本引擎对象，用于执行和停止 JavaScript 脚本
    property var scriptEngine: null
    // 当前编辑的脚本文件名
    property string fileName: ""

    // 弹窗打开时加载已保存的脚本配置或使用默认文件名
    onOpened: {
        var key = "Algo" + currentIndex
        var saved = FileConfig.loadSetting(key)

        if (saved !== "") {
            fileName = saved
            defaultCode = FileConfig.readFile(FileConfig.scriptDir() + "/" + fileName)
        } else {
            fileName = "algo" + currentIndex + ".js"
            FileConfig.saveSetting(key, fileName)
        }
        Logger.setStatus("算法对话框 " + (currentIndex + 1) + " 已打开")
    }

    // 默认脚本代码内容，在弹窗打开时从文件加载
    property string defaultCode: ``

    // 弹窗内容区域
    contentItem: Rectangle {
        color: Theme.panel
        radius: Theme.radiusXLarge

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // 顶部工具栏：文件名输入框 + 保存按钮 + 关闭按钮
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 40
                color: Theme.canvas
                radius: Theme.radiusXLarge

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
                    anchors.rightMargin: 8
                    spacing: 8

                    // 脚本文件名输入框，可手动修改文件名
                    FluentTextField {
                        id: fileNameField
                        Layout.preferredHeight: 30
                        Layout.preferredWidth: 160
                        text: root.fileName
                        font.pixelSize: 12
                        font.family: Theme.fontFamilyMono
                    }

                    // 保存按钮 —— 将当前代码写入文件并更新配置
                    FluentButton {
                        compact: true
                        label: Language.text("保存")
                        kind: "primary"
                        // 点击时保存文件名到配置，并将编辑器内容写入脚本文件
                        onClicked: {
                            root.fileName = fileNameField.text
                            var key = "Algo" + root.currentIndex
                            FileConfig.saveSetting(key, root.fileName)
                            var path = FileConfig.scriptDir() + "/" + root.fileName
                            FileConfig.writeFile(path, codeEdit.text)
                        }
                    }

                    // 弹性空白占位，将后续控件推到右侧
                    Item { Layout.fillWidth: true }

                    FluentButton {
                        compact: true
                        kind: "subtle"
                        iconName: "info"
                        label: Language.text("函数")
                        onClicked: scriptHelpDialog.open()
                    }

                    // 关闭按钮 —— 关闭算法编辑弹窗
                    FluentButton {
                        compact: true
                        kind: "subtle"
                        iconName: "close"
                        onClicked: root.close()
                    }
                }
            }

            // 代码编辑器区域 —— 支持滚动、多行编辑的文本编辑器
            ScrollView {
                id: scrollView
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true

                // 文本编辑器，等宽字体，支持鼠标选中等标准编辑功能
                TextEdit {
                    id: codeEdit
                    ScriptHighlighter {
                        textDocument: codeEdit.textDocument
                        darkMode: Theme.darkMode
                    }
                    width: scrollView.availableWidth
                    // 高度至少为可用区域高度，保证可以滚动到内容末尾
                    height: contentHeight
                    leftPadding: 16
                    topPadding: 12
                    color: Theme.textPrimary
                    font.family: Theme.fontFamilyMono
                    font.pixelSize: 13
                    text: root.defaultCode
                    // Tab 键缩进距离
                    tabStopDistance: 32
                    selectByMouse: true
                    persistentSelection: true
                    wrapMode: TextEdit.NoWrap
                    selectionColor: Theme.selection
                    selectedTextColor: Theme.textOnAccent
                    cursorVisible: true
                    activeFocusOnPress: true
                }
            }

            // 底部操作栏：执行按钮 + 停止按钮
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                color: Theme.canvas

                // 顶部边框分隔线
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 1
                    color: Theme.border
                }

                RowLayout {
                    anchors.centerIn: parent
                    spacing: 12

                    // 执行按钮 —— 调用脚本引擎执行当前编辑器中的代码
                    FluentButton {
                        label: Language.text("执行")
                        iconName: "run"
                        kind: "primary"
                        onClicked: {
                            if (root.scriptEngine)
                                root.scriptEngine.evaluate(codeEdit.text)
                        }
                    }

                    // 停止按钮 —— 终止脚本引擎中正在运行的脚本
                    FluentButton {
                        label: Language.text("停止")
                        iconName: "stop"
                        kind: "danger"
                        onClicked: {
                            if (root.scriptEngine)
                                root.scriptEngine.stop()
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
