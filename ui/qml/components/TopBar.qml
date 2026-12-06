pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.language
import com.lcy.theme
import com.lcy.authManager
import com.lcy.algorithmManager

Item {
    id: root

    signal switchPage(int index)

    property int currentPage: 0
    property string activeRecipeName: ""
    readonly property bool compact: width < 1200
    readonly property bool english: Language.english
    // 英文标签明显更长：缩小字号、图标和导航项留白，避免 1280 宽度下溢出
    readonly property int navFontSize: english ? 10 : Theme.fontBody
    readonly property int navIconSize: english ? 13 : 15
    readonly property int navPadding: english ? 12 : 20
    readonly property int navSpacing: english ? 4 : 6
    readonly property int edgeMargin: english ? 8 : 12

    Component.onCompleted: Logger.setStatus("导航栏初始化完成")

    Rectangle {
        anchors.fill: parent
        color: Theme.header

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: Theme.border
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: root.edgeMargin
            anchors.rightMargin: root.edgeMargin
            spacing: 0

            Rectangle {
                Layout.preferredWidth: 36
                Layout.preferredHeight: 36
                Layout.alignment: Qt.AlignVCenter
                radius: Theme.controlRadius
                color: logoMouse.containsMouse ? Theme.accentHover : Theme.accent
                scale: logoMouse.containsMouse ? 1.035 : 1.0
                Behavior on scale { NumberAnimation { duration: Theme.durationFast; easing.type: Easing.OutCubic } }
                Behavior on color { ColorAnimation { duration: Theme.durationFast } }

                Label {
                    anchors.centerIn: parent
                    text: "MV"
                    color: Theme.textOnAccent
                    font.family: Theme.fontFamily
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }

                MouseArea {
                    id: logoMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        root.currentPage = 0
                        root.switchPage(0)
                    }
                }
            }

            Label {
                Layout.leftMargin: 10
                visible: root.width >= 1500
                text: "MachineVision"
                color: Theme.textPrimary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                font.weight: Font.DemiBold
            }

            Item { Layout.preferredWidth: root.english ? 8 : (root.width >= 1500 ? 22 : 12) }

            Repeater {
                model: [
                    { text: Language.text("运行"), icon: "run", capability: "", page: 0 },
                    { text: Language.text("全局变量"), icon: "variables",
                      capability: "variables.edit", page: 10 },
                    { text: Language.text("配方"), icon: "recipes", capability: "recipe.select", page: 1 },
                    { text: Language.text("连接"), icon: "connections", capability: "connection.configure", page: 2 },
                    { text: Language.text("相机"), icon: "camera", capability: "camera.configure", page: 3 },
                    { text: Language.text("运动"), icon: "motion", capability: "motion.configure", page: 4 },
                    { text: Language.text("脚本"), icon: "scripts", capability: "script.edit", page: 5 },
                    { text: Language.text("状态机"), icon: "state", capability: "stateMachine.edit", page: 6 },
                    { text: Language.text("数据库"), icon: "database", capability: "database.configure", page: 7 },
                    { text: Language.text("用户"), icon: "users", capability: "users.manage", page: 8 },
                    { text: Language.text("诊断"), icon: "info", capability: "system.diagnose", page: 9 }
                ]

                Rectangle {
                    id: navItem
                    required property var modelData
                    required property int index

                    Layout.preferredWidth: navContent.implicitWidth + root.navPadding
                    Layout.preferredHeight: 36
                    Layout.alignment: Qt.AlignVCenter
                    visible: modelData.capability === "" || AuthManager.can(modelData.capability)
                    readonly property bool selected: modelData.page !== undefined
                                                     && root.currentPage === modelData.page
                    radius: Theme.controlRadius
                    // 未选中时用 hover 色的全透明版本做基准：直接写 transparent 会让
                    // ColorAnimation 从黑色透明插值到浅灰，hover 瞬间出现“先深后浅”的闪烁。
                    color: selected
                           ? (navMouse.containsMouse ? Theme.accentSoft : Theme.selection)
                           : (navMouse.containsMouse
                              ? Theme.hover
                              : Qt.rgba(Theme.hover.r, Theme.hover.g, Theme.hover.b, 0))
                    border.width: 1
                    border.color: selected ? Theme.accent : "transparent"

                    Behavior on color { ColorAnimation { duration: Theme.durationFast } }

                    RowLayout {
                        id: navContent
                        anchors.centerIn: parent
                        spacing: root.navSpacing

                        FluentIcon {
                            visible: !root.compact
                            name: navItem.modelData.icon
                            color: navItem.selected ? Theme.accent : Theme.textMuted
                            Behavior on color { ColorAnimation { duration: Theme.durationFast } }
                            Layout.preferredWidth: root.navIconSize
                            Layout.preferredHeight: root.navIconSize
                        }

                        Label {
                            text: navItem.modelData.text
                            color: navItem.selected ? Theme.textPrimary : Theme.textSecondary
                            font.family: Theme.fontFamily
                            font.pixelSize: root.navFontSize
                            font.weight: navItem.selected ? Font.DemiBold : Font.Normal
                            Behavior on color { ColorAnimation { duration: Theme.durationFast } }
                        }
                    }

                    MouseArea {
                        id: navMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.currentPage = navItem.modelData.page
                            root.switchPage(navItem.modelData.page)
                        }
                    }

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        width: navItem.selected ? parent.width - 16 : 0
                        height: 2
                        radius: 1
                        color: Theme.accent
                        Behavior on width { NumberAnimation { duration: Theme.durationNormal; easing.type: Easing.OutCubic } }
                    }
                }
            }

            Item { Layout.fillWidth: true }

            Rectangle {
                Layout.preferredWidth: recipeLabel.implicitWidth + 18
                Layout.preferredHeight: 26
                Layout.alignment: Qt.AlignVCenter
                Layout.rightMargin: 10
                visible: root.width >= (root.english ? 1420 : 1240)
                radius: Theme.controlRadius
                color: Theme.surface
                border.width: 1
                border.color: Theme.border

                Label {
                    id: recipeLabel
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, 190)
                    text: root.activeRecipeName === ""
                          ? Language.text("未载入配方")
                          : Language.text("配方：") + Language.text(root.activeRecipeName)
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    elide: Text.ElideRight
                }
            }

            Label {
                Layout.rightMargin: 10
                visible: !root.compact && (!root.english || root.width >= 1400)
                text: Language.text(AuthManager.currentDisplayName) + " · "
                      + Language.text(AuthManager.roleLabel(AuthManager.currentRole))
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                elide: Text.ElideRight
                Layout.maximumWidth: root.english ? 118 : 160
            }

            LanguageToggle {
                Layout.preferredWidth: root.english ? 50 : 58
                compact: true
                Layout.alignment: Qt.AlignVCenter
            }

            Item { Layout.preferredWidth: root.english ? 4 : 6 }

            ThemeToggle {
                Layout.preferredWidth: root.english ? 56 : 66
                compact: true
                Layout.alignment: Qt.AlignVCenter
            }

            Item { Layout.preferredWidth: 10 }

            FluentButton {
                label: root.width >= (root.english ? 1300 : 1160)
                       ? Language.text("退出") : ""
                iconName: "logout"
                kind: "subtle"
                compact: true
                Layout.alignment: Qt.AlignVCenter
                onClicked: AuthManager.logout()

                ToolTip.visible: hovered && label === ""
                ToolTip.text: Language.text("退出")
                ToolTip.delay: 450
            }
        }
    }
}
