import QtQuick
import QtQuick.Controls
import com.lcy.theme
import "../../ui/qml/components"

// Development-only gallery: renders every Fluent component in one window so
// styling can be reviewed offline. Not registered in the application module.
//   QT_QPA_PLATFORM=offscreen ./build/uiShot tools/ui-gallery/DesignGallery.qml out.png 1280x820 [--light]
Item {
    id: root

    Column {
        anchors.fill: parent
        anchors.margins: Theme.spacingLg
        spacing: Theme.spacingLg

        Row {
            width: parent.width
            height: 34
            spacing: Theme.spacingSm

            Label {
                text: "Fluent 组件画廊"
                color: Theme.textPrimary
                font.family: Theme.fontFamily
                font.pixelSize: 20
                font.weight: Font.DemiBold
                anchors.verticalCenter: parent.verticalCenter
            }

            Item {
                width: parent.width - 420
                height: 1
            }

            Label {
                text: Theme.darkMode ? "深色主题" : "浅色主题"
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        Rectangle {
            width: parent.width
            height: 1
            color: Theme.border
        }

        Row {
            id: content
            width: parent.width
            spacing: Theme.spacingLg

            Column {
                width: 460
                spacing: Theme.spacingSm

                Label {
                    text: "按钮"
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                }
                Row {
                    spacing: Theme.spacingSm
                    FluentButton { label: "主要"; kind: "primary"; iconName: "run" }
                    FluentButton { label: "次要"; iconName: "settings" }
                    FluentButton { label: "危险"; kind: "danger"; iconName: "stop" }
                    FluentButton { label: "轻量"; kind: "subtle"; iconName: "refresh" }
                }
                Row {
                    spacing: Theme.spacingSm
                    FluentButton { label: "选中"; selected: true }
                    FluentButton { label: "禁用"; available: false }
                    FluentButton { label: "紧凑"; compact: true; iconName: "plus" }
                }

                Label {
                    text: "滑块"
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                }
                FluentSlider { from: 0; to: 100; value: 35; width: 380 }

                Label {
                    text: "单选、复选与开关"
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                }
                FluentRadioButton { text: "连续采集"; checked: true }
                FluentRadioButton { text: "软触发" }
                FluentRadioButton { text: "硬触发（禁用）"; enabled: false }
                Row {
                    spacing: Theme.spacingLg
                    FluentCheckBox { text: "记忆布局"; checked: true }
                    FluentCheckBox { text: "离线模式" }
                }
                Row {
                    spacing: Theme.spacingLg
                    FluentSwitch { text: "自动曝光"; checked: true }
                    FluentSwitch { text: "保存原图" }
                }

                Label {
                    text: "输入"
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                }
                FluentTextField { width: 300; placeholderText: "相机名称" }
                Row {
                    spacing: Theme.spacingSm
                    FluentComboBox { width: 180; model: ["Mono8", "RGB8", "BayerRG8"] }
                    FluentSpinBox { width: 120; from: 0; to: 1000; value: 120 }
                }
            }

            Column {
                width: 620
                spacing: Theme.spacingSm

                Label {
                    text: "进度"
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                }
                Row {
                    spacing: Theme.spacingLg
                    FluentProgressRing { value: 0.72; diameter: 40 }
                    FluentProgressRing { indeterminate: true; diameter: 28 }
                }

                Label {
                    text: "提示条"
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                }
                FluentInfoBar { width: 560; severity: "info"; title: "提示"; message: "相机参数将在下次连接时生效。" }
                FluentInfoBar { width: 560; severity: "success"; message: "配方已发布。" }
                FluentInfoBar { width: 560; severity: "warning"; message: "曝光接近上限，图像可能过曝。" }
                FluentInfoBar { width: 560; severity: "error"; message: "采集超时：/dev/camera/0 未响应" }

                Label {
                    text: "图标"
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                }
                Row {
                    spacing: Theme.spacingMd
                    Repeater {
                        model: ["run", "stop", "pause", "refresh", "settings", "check",
                                "close", "info", "warning", "error", "spinner", "users"]
                        delegate: FluentIcon {
                            required property string modelData
                            name: modelData
                            color: Theme.textSecondary
                            width: 18
                            height: 18
                        }
                    }
                }
            }
        }
    }
}
