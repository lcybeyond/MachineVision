pragma ComponentBehavior: Bound

import QtQuick
import com.lcy.language
import com.lcy.theme
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import com.lcy.authManager
import com.lcy.algorithmManager
import "../logic/ExportUtils.js" as ExportUtils
import "../components"

Item {
    id: root

    property string selectedUserId: ""
    property string selectedUsername: ""
    property bool selectedIsCurrent: false
    property string createUserError: ""
    property string statusText: ""
    property int tabIndex: 0

    ListModel { id: userModel }
    ListModel { id: auditModel }

    component PanelField: FluentTextField {
        Layout.fillWidth: true
        Layout.preferredHeight: 36
    }

    component ActionButton: FluentActionButton {
        compactButton: false
    }

    readonly property bool canReadAudit: AuthManager.authenticated
                                        && AuthManager.can("audit.read")
    // 与后端 AuthManager 的能力检查保持一致：只有管理员能管理账号
    readonly property bool canManageUsers: AuthManager.authenticated
                                          && AuthManager.can("users.manage")

    // 导出最近的安全审计记录为 CSV，供质量追溯或合规留档
    function auditCsv() {
        var records = AuthManager.recentAudit(500)
        var lines = ["Timestamp,User,Username,Action,Result,Capability,Details"]
        for (var i = 0; i < records.length; ++i) {
            var record = records[i] || {}
            lines.push([
                ExportUtils.csvEscape(record.timestamp),
                ExportUtils.csvEscape(record.displayName),
                ExportUtils.csvEscape(record.username),
                ExportUtils.csvEscape(record.action),
                ExportUtils.csvEscape(record.result),
                ExportUtils.csvEscape(record.capability),
                ExportUtils.csvEscape(record.details)
            ].join(","))
        }
        return lines.join("\n") + "\n"
    }

    function exportAudit(url) {
        var path = ExportUtils.localPath(url)
        if (path === "")
            return
        if (FileConfig.writeFile(path, auditCsv()))
            Logger.setStatus("审计记录已导出：" + path)
        else
            Logger.logError("导出审计记录失败：" + path)
    }

    function refreshUsers() {
        userModel.clear()
        const users = AuthManager.users || []
        for (let i = 0; i < users.length; ++i) {
            const user = users[i]
            userModel.append({
                userId: user.id || "",
                username: user.username || "",
                displayName: user.displayName || "",
                role: Number(user.role || 1),
                roleLabel: user.roleLabel || "",
                active: user.active === true,
                mustChangePassword: user.mustChangePassword === true,
                isCurrent: user.isCurrent === true
            })
        }
        if (root.selectedUserId === "" && userModel.count > 0)
            root.selectUser(userModel.get(0).userId)
        else
            root.selectUser(root.selectedUserId)
    }

    function selectUser(userId) {
        let foundIndex = -1
        for (let i = 0; i < userModel.count; ++i) {
            if (userModel.get(i).userId === userId) {
                foundIndex = i
                break
            }
        }
        if (foundIndex < 0 && userModel.count > 0)
            foundIndex = 0
        if (foundIndex < 0) {
            root.selectedUserId = ""
            return
        }

        const user = userModel.get(foundIndex)
        root.selectedUserId = user.userId
        userList.currentIndex = foundIndex
        displayNameField.text = user.displayName
        roleBox.currentIndex = Math.max(0, roleBox.indexOfValue(user.role))
        activeCheck.checked = user.active
        activeCheck.enabled = !user.isCurrent
        resetPasswordField.text = ""
        root.selectedUsername = user.username
        root.selectedIsCurrent = user.isCurrent
    }

    function saveSelectedUser() {
        if (root.selectedUserId === "")
            return
        if (!AuthManager.updateUser(root.selectedUserId, displayNameField.text,
                                    roleBox.currentValue, activeCheck.checked)) {
            root.statusText = AuthManager.lastError
            return
        }
        root.statusText = "用户资料已更新"
        root.refreshUsers()
    }

    function resetSelectedPassword() {
        if (root.selectedUserId === "")
            return
        if (!AuthManager.resetPassword(root.selectedUserId, resetPasswordField.text)) {
            root.statusText = AuthManager.lastError
            return
        }
        resetPasswordField.text = ""
        root.statusText = "临时密码已重置，用户下次登录必须修改"
        root.refreshUsers()
    }

    function createNewUser() {
        if (!AuthManager.createUser(newUsernameField.text, newDisplayNameField.text,
                                    newRoleBox.currentValue, newPasswordField.text)) {
            root.createUserError = AuthManager.lastError
            return
        }
        newUsernameField.text = ""
        newDisplayNameField.text = ""
        newPasswordField.text = ""
        root.createUserError = ""
        createUserPopup.close()
        root.statusText = "用户已创建"
        root.refreshUsers()
    }

    function refreshAudit() {
        auditModel.clear()
        const records = AuthManager.recentAudit(250) || []
        for (let i = 0; i < records.length; ++i) {
            const item = records[i]
            auditModel.append({
                timestamp: String(item.timestamp || ""),
                username: item.username || "unknown",
                displayName: item.displayName || "",
                role: item.role || "",
                action: item.action || "",
                result: item.result || "",
                details: item.details || "",
                capability: item.capability || ""
            })
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.canvas

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 50
                color: Theme.surface

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 10

                    Label {
                        text: Language.text("用户与审计")
                        color: Theme.textPrimary
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                    }
                    Label {
                        text: Language.text(AuthManager.currentDisplayName) + " · "
                              + Language.text(AuthManager.roleLabel(AuthManager.currentRole))
                        color: Theme.accent
                        font.pixelSize: 10
                    }
                    Item { Layout.fillWidth: true }
                    Label {
                        Layout.maximumWidth: 480
                        text: Language.status(root.statusText)
                        color: Theme.textSecondary
                        font.pixelSize: 10
                        elide: Text.ElideRight
                    }
                    ActionButton {
                        label: Language.text("新增用户")
                        visible: root.canManageUsers
                        primary: true
                        onClicked: {
                            root.createUserError = ""
                            createUserPopup.open()
                        }
                    }
                }
            }

            TabBar {
                id: pageTabs
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                spacing: 2
                currentIndex: root.tabIndex
                onCurrentIndexChanged: {
                    root.tabIndex = currentIndex
                    if (currentIndex === 1)
                        root.refreshAudit()
                }

                background: Rectangle {
                    color: Theme.header

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: 1
                        color: Theme.border
                    }
                }

                FluentTabButton { text: Language.text("账号") }
                FluentTabButton { text: Language.text("安全审计") }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Theme.header
                visible: root.tabIndex === 0

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 12

                    Rectangle {
                        Layout.preferredWidth: 310
                        Layout.fillHeight: true
                        radius: Theme.radiusLarge
                        color: Theme.panel
                        border.width: 1
                        border.color: Theme.border

                        ListView {
                            id: userList
                            anchors.fill: parent
                            anchors.margins: 6
                            clip: true
                            model: userModel
                            spacing: 4

                            delegate: Rectangle {
                                id: userRow
                                required property int index
                                required property string userId
                                required property string username
                                required property string displayName
                                required property string roleLabel
                                required property bool active
                                required property bool isCurrent

                                width: ListView.view.width
                                height: 56
                                radius: 4
                                color: userList.currentIndex === index ? Theme.surfaceRaised
                                       : userRowMouse.containsMouse ? Theme.surfaceAlt : "transparent"

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    spacing: 2
                                    Label {
                                        Layout.fillWidth: true
                                        text: userRow.displayName + (userRow.isCurrent ? Language.text("  · 当前") : "")
                                        color: Theme.textPrimary
                                        font.pixelSize: 12
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                    }
                                    RowLayout {
                                        spacing: 8
                                        Label {
                                            text: userRow.username
                                            color: Theme.textMuted
                                            font.pixelSize: 10
                                        }
                                        Label {
                                            text: userRow.roleLabel
                                            color: Theme.accent
                                            font.pixelSize: 9
                                        }
                                        Label {
                                            text: userRow.active ? Language.text("启用") : Language.text("停用")
                                            color: userRow.active ? Theme.success : Theme.danger
                                            font.pixelSize: 9
                                        }
                                    }
                                }
                                MouseArea {
                                    id: userRowMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.selectUser(userRow.userId)
                                }
                            }
                        }

                        Column {
                            anchors.centerIn: parent
                            spacing: 6
                            visible: userList.count === 0

                            FluentIcon {
                                name: "users"
                                color: Theme.textMuted
                                width: 22
                                height: 22
                                anchors.horizontalCenter: parent.horizontalCenter
                            }
                            Label {
                                text: Language.text("暂无账号")
                                color: Theme.textMuted
                                font.pixelSize: 11
                                anchors.horizontalCenter: parent.horizontalCenter
                            }
                            Label {
                                text: Language.text("点右上角「新增用户」创建")
                                color: Theme.textMuted
                                font.pixelSize: 9
                                anchors.horizontalCenter: parent.horizontalCenter
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: Theme.radiusLarge
                        color: Theme.panel
                        border.width: 1
                        border.color: Theme.border

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 18
                            spacing: 10
                            visible: root.selectedUserId !== ""

                            Label {
                                text: Language.text("账号资料")
                                color: Theme.textPrimary
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            Label {
                                id: currentUserHint
                                text: root.selectedIsCurrent
                                      ? Language.text("当前登录账号")
                                      : Language.text("账号：") + root.selectedUsername
                                color: Theme.accent
                                font.pixelSize: 10
                            }

                            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

                            Label { text: Language.text("显示名称"); color: Theme.textSecondary; font.pixelSize: 10 }
                            PanelField { id: displayNameField; placeholderText: Language.text("操作员姓名或岗位名称") }

                            Label { text: Language.text("角色"); color: Theme.textSecondary; font.pixelSize: 10 }
                            FluentComboBox {
                                id: roleBox
                                Layout.fillWidth: true
                                Layout.preferredHeight: 36
                                model: AuthManager.roles()
                                textRole: "label"
                                valueRole: "value"
                                displayText: currentIndex >= 0 ? Language.text(currentText) : ""
                                textFormatter: function(value) { return Language.text(value) }
                            }

                            FluentCheckBox {
                                id: activeCheck
                                text: Language.text("允许登录")
                                checked: true
                            }

                            RowLayout {
                                spacing: 8
                                ActionButton {
                                    label: Language.text("保存资料")
                                    visible: root.canManageUsers
                                    primary: true
                                    onClicked: root.saveSelectedUser()
                                }
                            }

                            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

                            Label { text: Language.text("重置临时密码"); color: Theme.textSecondary; font.pixelSize: 10 }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                PanelField {
                                    id: resetPasswordField
                                    Layout.fillWidth: true
                                    placeholderText: Language.text("至少 8 个字符")
                                    echoMode: TextInput.Password
                                }
                                ActionButton {
                                    label: Language.text("重置")
                                    visible: root.canManageUsers
                                    onClicked: root.resetSelectedPassword()
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                text: Language.text("重置后的账号会在下次登录时被要求修改密码。")
                                color: Theme.textMuted
                                font.pixelSize: 9
                                wrapMode: Text.Wrap
                            }
                            Item { Layout.fillHeight: true }
                        }

                        Column {
                            anchors.centerIn: parent
                            spacing: 6
                            visible: root.selectedUserId === ""

                            FluentIcon {
                                name: "edit"
                                color: Theme.textMuted
                                width: 22
                                height: 22
                                anchors.horizontalCenter: parent.horizontalCenter
                            }
                            Label {
                                text: Language.text("未选择账号")
                                color: Theme.textMuted
                                font.pixelSize: 11
                                anchors.horizontalCenter: parent.horizontalCenter
                            }
                            Label {
                                text: Language.text("从左侧列表选择账号以编辑资料")
                                color: Theme.textMuted
                                font.pixelSize: 9
                                anchors.horizontalCenter: parent.horizontalCenter
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Theme.header
                visible: root.tabIndex === 1

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: Language.text("最近 250 条安全操作")
                            color: Theme.textPrimary
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }
                        ActionButton { label: Language.text("刷新"); onClicked: root.refreshAudit() }
                        ActionButton {
                            label: Language.text("导出审计")
                            visible: root.canReadAudit
                            onClicked: auditExportDialog.open()
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: Theme.radiusLarge
                        color: Theme.panel
                        border.width: 1
                        border.color: Theme.border

                        ListView {
                            id: auditList
                            anchors.fill: parent
                            anchors.margins: 6
                            clip: true
                            model: auditModel
                            spacing: 3

                            delegate: Rectangle {
                                id: auditRow
                                required property string timestamp
                                required property string username
                                required property string displayName
                                required property string action
                                required property string result
                                required property string details
                                required property string capability

                                width: ListView.view.width
                                height: auditColumn.implicitHeight + 14
                                radius: 4
                                color: result === "denied" ? Theme.dangerSoft : Theme.surface

                                ColumnLayout {
                                    id: auditColumn
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    spacing: 2

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Label {
                                            text: auditRow.timestamp.replace("T", " ").substring(0, 19)
                                            color: Theme.textMuted
                                            font.pixelSize: 9
                                        }
                                        Label {
                                            text: auditRow.displayName === "" ? auditRow.username : auditRow.displayName
                                            color: Theme.textSecondary
                                            font.pixelSize: 10
                                            font.weight: Font.DemiBold
                                        }
                                        Label {
                                            text: Language.auditText(auditRow.action)
                                            color: Theme.accent
                                            font.pixelSize: 10
                                        }
                                        Label {
                                            text: Language.auditText(auditRow.result)
                                            color: auditRow.result === "denied" ? Theme.danger : Theme.success
                                            font.pixelSize: 9
                                        }
                                        Item { Layout.fillWidth: true }
                                        Label {
                                            text: auditRow.capability
                                            color: Theme.textMuted
                                            font.pixelSize: 9
                                        }
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        visible: auditRow.details !== ""
                                        text: Language.text(auditRow.details)
                                        color: Theme.textMuted
                                        font.pixelSize: 9
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }

                        Column {
                            anchors.centerIn: parent
                            spacing: 6
                            visible: auditList.count === 0

                            FluentIcon {
                                name: "table"
                                color: Theme.textMuted
                                width: 22
                                height: 22
                                anchors.horizontalCenter: parent.horizontalCenter
                            }
                            Label {
                                text: Language.text("暂无审计记录")
                                color: Theme.textMuted
                                font.pixelSize: 11
                                anchors.horizontalCenter: parent.horizontalCenter
                            }
                        }
                    }
                }
            }
        }
    }

    FileDialog {
        id: auditExportDialog
        title: Language.text("导出审计记录")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "csv"
        nameFilters: [Language.text("CSV 文件") + " (*.csv)"]
        onAccepted: root.exportAudit(selectedFile)
    }

    Popup {
        id: createUserPopup

        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.durationFast
                              easing.type: Easing.OutCubic }
        }
        exit: Transition {
            NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.durationFast
                              easing.type: Easing.InCubic }
        }
        anchors.centerIn: Overlay.overlay
        width: 410
        modal: true
        closePolicy: Popup.CloseOnEscape
        padding: 18

        contentItem: ColumnLayout {
            spacing: 10
            Label {
                text: Language.text("新增用户")
                color: Theme.textPrimary
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            Label { text: Language.text("用户名"); color: Theme.textSecondary; font.pixelSize: 10 }
            PanelField { id: newUsernameField; placeholderText: Language.text("登录用户名") }
            Label { text: Language.text("显示名称"); color: Theme.textSecondary; font.pixelSize: 10 }
            PanelField { id: newDisplayNameField; placeholderText: Language.text("姓名或岗位") }
            Label { text: Language.text("角色"); color: Theme.textSecondary; font.pixelSize: 10 }
            FluentComboBox {
                id: newRoleBox
                Layout.fillWidth: true
                Layout.preferredHeight: 36
                model: AuthManager.roles()
                textRole: "label"
                valueRole: "value"
                currentIndex: 0
                displayText: currentIndex >= 0 ? Language.text(currentText) : ""
                textFormatter: function(value) { return Language.text(value) }
            }
            Label { text: Language.text("临时密码"); color: Theme.textSecondary; font.pixelSize: 10 }
            PanelField {
                id: newPasswordField
                placeholderText: Language.text("至少 8 个字符")
                echoMode: TextInput.Password
            }
            Label {
                id: newUserMessage
                Layout.fillWidth: true
                text: Language.status(root.createUserError)
                color: Theme.danger
                font.pixelSize: 10
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                ActionButton { label: Language.text("取消"); onClicked: createUserPopup.close() }
                ActionButton {
                    label: Language.text("创建")
                    primary: true
                    visible: root.canManageUsers
                    onClicked: root.createNewUser()
                }
            }
        }
        background: Rectangle {
            color: Theme.panel
            radius: Theme.radiusLarge
            border.color: Theme.borderStrong
        }
    }

    Connections {
        target: AuthManager
        function onUsersChanged() { root.refreshUsers() }
    }

    Component.onCompleted: refreshUsers()
}
