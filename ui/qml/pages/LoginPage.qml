import QtQuick
import com.lcy.language
import com.lcy.theme
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.authManager
import "../components"
pragma ComponentBehavior: Bound

Item {
    id: root

    property string message: AuthManager.lastError
    property string messageSeverity: "error"
    readonly property bool passwordMode: AuthManager.authenticated
                                         && AuthManager.passwordChangeRequired

    function setMessage(text, severity) {
        root.message = text
        root.messageSeverity = severity || "error"
    }

    function submit() {
        message = ""
        if (root.passwordMode) {
            if (newPasswordField.text !== confirmPasswordField.text) {
                root.setMessage("两次输入的新密码不一致")
                return
            }
            if (!AuthManager.changePassword(currentPasswordField.text,
                                            newPasswordField.text)) {
                root.setMessage(AuthManager.lastError)
                return
            }
            root.setMessage("密码已更新", "success")
            return
        }

        if (!AuthManager.login(usernameField.text, passwordField.text)) {
            root.setMessage(AuthManager.lastError)
            passwordField.text = ""
            passwordField.forceActiveFocus()
            return
        }

        if (AuthManager.passwordChangeRequired) {
            currentPasswordField.text = passwordField.text
            passwordField.text = ""
            newPasswordField.forceActiveFocus()
        }
    }

    component LoginField: FluentTextField {
        Layout.fillWidth: true
        Layout.preferredHeight: 40
        font.pixelSize: 13
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.canvas

        Rectangle {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: Math.max(220, parent.width * 0.23)
            color: Theme.layer

            Rectangle {
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                width: 1
                color: Theme.border
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.spacingXxl
                spacing: 10

                Label {
                    text: "MV"
                    color: Theme.accent
                    font.family: Theme.fontFamily
                    font.pixelSize: 30
                    font.weight: Font.DemiBold
                }
                Label {
                    text: "MachineVision"
                    color: Theme.textPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                }
                Label {
                    Layout.maximumWidth: 240
                    text: Language.text("机器视觉与运动控制工作站")
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }
                Item { Layout.fillHeight: true }
                Label {
                    Layout.maximumWidth: 240
                    text: Language.text("本地账号库\n密码使用 PBKDF2 哈希保存")
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: 10
                    lineHeight: 1.4
                    wrapMode: Text.Wrap
                }
            }
        }

        Rectangle {
            id: loginPanel
            anchors.centerIn: parent
            anchors.horizontalCenterOffset: Math.max(110, root.width * 0.11)
            width: 390
            height: loginContent.implicitHeight + 64
            radius: Theme.radius
            color: Theme.layer
            border.width: 1
            border.color: Theme.border

            Rectangle {
                anchors.top: parent.top
                anchors.horizontalCenter: parent.horizontalCenter
                width: 72
                height: 3
                radius: 1.5
                color: Theme.accent
            }

            ColumnLayout {
                id: loginContent
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.margins: Theme.spacingXxl
                spacing: 13

                Label {
                    text: root.passwordMode ? Language.text("修改登录密码") : Language.text("设备登录")
                    color: Theme.textPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: 24
                    font.weight: Font.DemiBold
                }
                Label {
                    Layout.fillWidth: true
                    text: root.passwordMode
                          ? Language.text("当前账号仍需修改临时密码，完成后才能进入工作区。")
                          : Language.text("使用分配给你的账号进入设备。")
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.border
                }

                Label {
                    visible: !root.passwordMode
                    text: Language.text("用户名")
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: 10
                }
                LoginField {
                    id: usernameField
                    visible: !root.passwordMode
                    objectName: "loginUsernameField"
                    placeholderText: Language.text("请输入用户名")
                    text: "admin"
                    onAccepted: root.submit()
                }

                Label {
                    visible: !root.passwordMode
                    text: Language.text("密码")
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: 10
                }
                LoginField {
                    id: passwordField
                    visible: !root.passwordMode
                    objectName: "loginPasswordField"
                    placeholderText: Language.text("请输入密码")
                    echoMode: TextInput.Password
                    onAccepted: root.submit()
                }

                Label {
                    visible: root.passwordMode
                    text: Language.text("当前密码")
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: 10
                }
                LoginField {
                    id: currentPasswordField
                    objectName: "loginCurrentPasswordField"
                    visible: root.passwordMode
                    placeholderText: Language.text("当前密码")
                    echoMode: TextInput.Password
                    onAccepted: root.submit()
                }
                Label {
                    visible: root.passwordMode
                    text: Language.text("新密码")
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: 10
                }
                LoginField {
                    id: newPasswordField
                    objectName: "loginNewPasswordField"
                    visible: root.passwordMode
                    placeholderText: Language.text("至少 8 个字符")
                    echoMode: TextInput.Password
                    onAccepted: root.submit()
                }
                Label {
                    visible: root.passwordMode
                    text: Language.text("确认新密码")
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: 10
                }
                LoginField {
                    id: confirmPasswordField
                    objectName: "loginConfirmPasswordField"
                    visible: root.passwordMode
                    placeholderText: Language.text("再次输入新密码")
                    echoMode: TextInput.Password
                    onAccepted: root.submit()
                }

                FluentInfoBar {
                    Layout.fillWidth: true
                    visible: root.message !== ""
                    severity: root.messageSeverity
                    message: Language.status(root.message)
                    closable: false
                }

                FluentButton {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 40
                    label: root.passwordMode ? Language.text("更新密码并进入") : Language.text("登录")
                    iconName: "logout"
                    kind: "primary"
                    onClicked: root.submit()
                }

                Label {
                    Layout.fillWidth: true
                    text: root.passwordMode
                          ? Language.text("账号：") + AuthManager.currentUsername
                          : Language.text("首次部署默认账号 admin，默认密码 admin。首次登录必须修改密码。")
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: 9
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                }
            }
        }
    }

    Row {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 20
        spacing: 8

        LanguageToggle { width: 88 }
        ThemeToggle { width: 104 }
    }

    Connections {
        target: AuthManager
        function onLastErrorChanged() {
            if (!AuthManager.authenticated)
                root.message = AuthManager.lastError
        }
        function onSessionExpired() {
            root.message = "会话已超时，请重新登录"
        }
        function onSessionChanged() {
            if (!AuthManager.authenticated) {
                passwordField.text = ""
                newPasswordField.text = ""
                confirmPasswordField.text = ""
                usernameField.forceActiveFocus()
            }
        }
    }

    Component.onCompleted: {
        if (root.passwordMode)
            newPasswordField.forceActiveFocus()
        else
            usernameField.forceActiveFocus()
    }
}
