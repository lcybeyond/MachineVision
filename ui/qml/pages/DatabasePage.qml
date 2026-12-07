import QtQuick
import com.lcy.language
import com.lcy.theme
import QtQuick.Controls
import QtQuick.Layouts
import "../components"
pragma ComponentBehavior: Bound

Item {
    id: root

    property var store: null
    property string message: "数据库配置保存在本机 Database/database.json"
    // 连接超时秒数不属于界面字段，但保存时必须原样回传，不能被重置为默认值
    property int connectTimeoutSeconds: 5

    function loadConfiguration() {
        if (!root.store)
            return
        var config = root.store.configuration()
        enabledToggle.checked = config.enabled === true
        hostField.text = config.host || "127.0.0.1"
        portField.text = String(config.port || 5432)
        databaseField.text = config.database || "machinevision"
        userField.text = config.user || "machinevision"
        passwordField.text = config.password || ""
        sslBox.currentIndex = Math.max(0, sslBox.find(config.sslMode || "prefer"))
        machineField.text = config.machineName || ""
        stationField.text = config.stationName || ""
        root.connectTimeoutSeconds = Number(config.connectTimeout || 5)
    }

    function configuration() {
        return {
            enabled: enabledToggle.checked,
            host: hostField.text.trim(),
            port: Number(portField.text || 5432),
            database: databaseField.text.trim(),
            user: userField.text.trim(),
            password: passwordField.text,
            sslMode: sslBox.currentText,
            connectTimeout: root.connectTimeoutSeconds,
            machineName: machineField.text.trim(),
            stationName: stationField.text.trim()
        }
    }

    function saveAndConnect() {
        if (!root.store)
            return
        if (!root.store.applyConfiguration(root.configuration())) {
            root.message = root.store.lastError
            return
        }
        root.message = enabledToggle.checked ? "配置已保存，正在连接 PostgreSQL"
                                            : "配置已保存，生产数据写入已关闭"
    }

    component FieldLabel: Label {
        Layout.preferredWidth: 88
        color: Theme.textSecondary
        font.pixelSize: 11
    }

    component DatabaseField: FluentTextField {
        Layout.fillWidth: true
        Layout.preferredHeight: 34
    }

    component ActionButton: FluentActionButton {
        compactButton: false
    }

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
                    text: Language.text("生产数据库")
                    color: Theme.textPrimary
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }

                Rectangle {
                    Layout.preferredWidth: 8
                    Layout.preferredHeight: 8
                    radius: 4
                    color: root.store && root.store.connected ? Theme.success
                         : root.store && root.store.connecting ? Theme.warning : Theme.textMuted
                }

                Label {
                    Layout.fillWidth: true
                    text: root.store
                          ? Language.text(root.store.statusText)
                            + (root.store.pendingCount > 0
                               ? Language.text(" · 待写入 ") + root.store.pendingCount : "")
                          : Language.text("PostgreSQL 未配置")
                    color: Theme.textSecondary
                    font.pixelSize: 10
                    elide: Text.ElideRight
                }

                Label {
                    text: root.store ? Language.text("本次已写入 ") + root.store.storedCount : ""
                    color: Theme.textMuted
                    font.pixelSize: 10
                }
            }
        }

        ScrollView {
            id: configurationScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            contentHeight: configurationColumn.implicitHeight + 40
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            ColumnLayout {
                id: configurationColumn
                x: 20
                y: 20
                width: configurationScroll.availableWidth - 40
                spacing: 14

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 54
                    color: Theme.panel
                    radius: Theme.radiusLarge
                    border.color: Theme.border

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 16
                        spacing: 12

                        Label {
                            Layout.fillWidth: true
                            text: Language.text("启用 PostgreSQL 生产数据写入")
                            color: Theme.textPrimary
                            font.pixelSize: 12
                        }

                        FluentSwitch {
                            id: enabledToggle
                            Layout.preferredWidth: 42
                            Layout.preferredHeight: 22
                            checked: false
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 440
                    color: Theme.panel
                    radius: Theme.radiusLarge
                    border.color: Theme.border

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 10

                        Label {
                            text: Language.text("连接参数")
                            color: Theme.textPrimary
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            rowSpacing: 9
                            columnSpacing: 12

                            FieldLabel { text: Language.text("主机") }
                            DatabaseField { id: hostField; placeholderText: "127.0.0.1" }
                            FieldLabel { text: Language.text("端口") }
                            DatabaseField {
                                id: portField
                                Layout.preferredWidth: 120
                                Layout.fillWidth: false
                                inputMethodHints: Qt.ImhDigitsOnly
                                validator: IntValidator { bottom: 1; top: 65535 }
                            }
                            FieldLabel { text: Language.text("数据库") }
                            DatabaseField { id: databaseField; placeholderText: "machinevision" }
                            FieldLabel { text: Language.text("用户名") }
                            DatabaseField { id: userField; placeholderText: "machinevision" }
                            FieldLabel { text: Language.text("密码") }
                            DatabaseField {
                                id: passwordField
                                echoMode: TextInput.Password
                                placeholderText: Language.text("数据库密码")
                            }
                            FieldLabel { text: Language.text("SSL 模式") }
                            FluentComboBox {
                                id: sslBox
                                Layout.fillWidth: true
                                Layout.preferredHeight: 34
                                model: ["disable", "allow", "prefer", "require", "verify-ca", "verify-full"]
                            }
                            FieldLabel { text: Language.text("设备名称") }
                            DatabaseField { id: machineField; placeholderText: Language.text("产线设备名称") }
                            FieldLabel { text: Language.text("工位名称") }
                            DatabaseField { id: stationField; placeholderText: Language.text("例如：检测工位 1") }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Item { Layout.fillWidth: true }
                            ActionButton {
                                label: Language.text("保存并连接")
                                primary: true
                                available: !(root.store && root.store.usingEnvironment)
                                onClicked: root.saveAndConnect()
                            }
                            ActionButton {
                                label: Language.text("断开")
                                danger: true
                                available: root.store && root.store.connected
                                onClicked: root.store.disconnectDatabase()
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 150
                    color: Theme.panel
                    radius: Theme.radiusLarge
                    border.color: Theme.border

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 8

                        Label {
                            text: Language.text("自动创建的数据表")
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }
                        Label {
                            Layout.fillWidth: true
                            text: Language.text("mv_production_runs · 生产批次\n")
                                  + Language.text("mv_inspections · 单点检测结果\n")
                                  + Language.text("mv_logs · 运行日志\n")
                                  + Language.text("mv_errors · 错误记录")
                            color: Theme.textSecondary
                            font.family: Theme.fontFamilyMono
                            font.pixelSize: 10
                            lineHeight: 1.45
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: root.store && root.store.usingEnvironment
                          ? Language.text("当前配置来自环境变量，界面暂不能覆盖。")
                          : Language.status(root.message)
                    color: root.store && root.store.lastError !== "" ? Theme.danger : Theme.textMuted
                    font.pixelSize: 10
                    wrapMode: Text.Wrap
                }

                Label {
                    Layout.fillWidth: true
                    text: root.store ? Language.status(root.store.lastError) : ""
                    visible: text !== ""
                    color: Theme.danger
                    font.pixelSize: 10
                    wrapMode: Text.Wrap
                }

                Label {
                    Layout.fillWidth: true
                    text: root.store ? Language.text("配置文件：") + root.store.configurationPath : ""
                    color: Theme.textMuted
                    font.pixelSize: 9
                    elide: Text.ElideMiddle
                }
            }
        }
    }

    Component.onCompleted: loadConfiguration()

    Connections {
        target: root.store
        function onConfigurationChanged() { root.loadConfiguration() }
    }
}
