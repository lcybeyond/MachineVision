pragma ComponentBehavior: Bound

import QtQuick
import com.lcy.language
import com.lcy.theme
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.algorithmManager
import "../panels"
import "../components"

// 连接管理视图 —— 管理所有连接配置的列表和详情面板
// 左侧为连接列表侧边栏，右侧为连接配置面板或空状态提示
// 支持新建、选择和切换连接配置
Item {
    id: root

    // 连接管理器对象，从外部传入，用于创建和管理连接实例
    property var connMgr: null
    // 相机管理器对象，从外部传入，用于创建和管理相机实例
    property var cameraMgr: null
    // 相机的连接状态不在 QML 线程，通过 revision 驱动状态点刷新
    property int cameraRevision: 0
    // 当前选中的连接索引，-1 表示未选中
    property int selectedIndex: -1

    // 连接列表数据模型，存储每个连接的文件名、显示名称和参数
    ListModel { id: connListModel }

    // 从磁盘加载所有已保存的连接配置，创建连接实例并自动连接标记为 autoConnect 的连接
    function loadAllConnections() {
        connListModel.clear()
        var dirPath = FileConfig.connDir()
        var files = FileConfig.listFiles(dirPath)
        if (!files || files.length === 0) return

        var entries = []
        // 遍历配置目录下的所有 JSON 文件
        for (var i = 0; i < files.length; i++) {
            if (!/\.json$/i.test(files[i])) continue
            var path = dirPath + "/" + files[i]
            var jsonStr = FileConfig.readFile(path)
            if (jsonStr === "") continue
            var params = {}
            try { params = JSON.parse(jsonStr) } catch (e) { continue }
            if (!params || Array.isArray(params) || !params.type) continue

            entries.push({
                fileName: files[i],
                displayName: files[i].replace(/\.json$/i, ""),
                paramsJson: jsonStr,
                params: params,
                createdAt: params.createdAt || 0
            })
        }

        // 按创建时间升序排列
        entries.sort(function(a, b) { return a.createdAt - b.createdAt })

        // 将排序后的连接条目添加到列表模型，并为每个连接创建连接实例
        for (var j = 0; j < entries.length; j++) {
            var e = entries[j]
            connListModel.append({
                fileName: e.fileName,
                displayName: e.displayName,
                paramsJson: e.paramsJson
            })

            var conn = null
            if (e.params.type === "camera" && cameraMgr) {
                var providerId = e.params.pluginId || "builtin.simulator"
                conn = cameraMgr.createCamera(
                    e.displayName,
                    providerId,
                    e.params.deviceId || "",
                    e.params.config || {})
            } else if (connMgr) {
                conn = connMgr.createConnection(e.displayName, e.params.type, e.params)
            }
            // 如果配置了自动连接，则立即建立连接
            if (conn && e.params.autoConnect === true)
                conn.connect()
            else if (!conn && connMgr && connMgr.lastError !== "")
                Logger.setStatus(e.displayName + "：" + connMgr.lastError)
        }
    }

    // 连接状态快照：相机对象由 CameraWorker 线程持有，QML 直接绑定它的属性会触发
    // "Illegal attempt to connect ... different thread" 崩溃，所以相机走 cameraInfo()。
    function connectionState(displayName, paramsJson) {
        cameraRevision   // 相机状态变化的刷新依赖
        var params = {}
        try { params = JSON.parse(paramsJson) } catch (error) {}
        if (params.type === "camera") {
            var info = cameraMgr ? cameraMgr.cameraInfo(displayName) : ({})
            return {
                available: info.available === true,
                connected: info.connected === true,
                busy: false,
                statusText: info.statusText || ""
            }
        }
        var conn = connMgr ? connMgr.connection(displayName) : null
        if (!conn)
            return { available: false, connected: false, busy: false, statusText: "" }
        return {
            available: true,
            connected: conn.connected === true,
            busy: conn.busy === true,
            statusText: conn.statusText || ""
        }
    }

    // Return the runtime instance represented by a saved connection entry.
    // 仅用于非相机连接；相机请使用 connectionState()/cameraInfo()。
    function connectionFor(displayName, paramsJson) {
        var params = {}
        try { params = JSON.parse(paramsJson) } catch (e) {}
        if (params.type === "camera")
            return null   // 相机对象在采集线程，见 connectionState()
        return connMgr ? connMgr.connection(displayName) : null
    }

    function snapshotConnections() {
        var result = []
        if (!connMgr)
            return result
        var connections = connMgr.connections || []
        for (var i = 0; i < connections.length; ++i) {
            var conn = connections[i]
            var type = conn.connectionType || ""
            var item = {
                name: conn.name || "",
                type: type,
                autoConnect: conn.connected === true
            }
            if (type === "modbusTcp") {
                item.ip = conn.ipAddress || ""
                item.port = Number(conn.port || 502)
                item.slaveId = Number(conn.slaveId || 1)
            } else if (type === "serial") {
                item.port = conn.port || ""
                item.baudRate = Number(conn.baudRate || 115200)
                item.dataBits = Number(conn.dataBits || 8)
                item.stopBits = conn.stopBits || "1"
                item.parity = conn.parity || "None"
            } else if (type === "tcp") {
                item.ip = conn.ipAddress || ""
                item.port = Number(conn.port || 9000)
                item.autoReconnect = conn.autoReconnect === true
            } else if (type === "udp") {
                item.targetIp = conn.targetIp || ""
                item.targetPort = Number(conn.targetPort || 9001)
                item.localPort = Number(conn.localPort || 0)
            } else if (type === "websocket") {
                item.url = conn.url || ""
                item.autoReconnect = conn.autoReconnect === true
            } else if (type === "opcua") {
                item.endpoint = conn.endpoint || ""
                item.username = conn.username || ""
                item.password = conn.password || ""
            } else if (type === "ethernetip") {
                item.gateway = conn.gateway || ""
                item.path = conn.path || "1,0"
                item.plcType = conn.plcType || "ControlLogix"
                item.timeoutMs = Number(conn.timeoutMs || 3000)
            } else if (type === "mqtt") {
                item.host = conn.host || ""
                item.port = Number(conn.port || 1883)
                item.clientId = conn.clientId || ""
                item.username = conn.username || ""
                item.password = conn.password || ""
                item.keepAlive = Number(conn.keepAliveSeconds || 60)
            } else if (type === "http") {
                item.baseUrl = conn.baseUrl || ""
                item.timeoutMs = Number(conn.timeoutMs || 5000)
            }
            result.push(item)
        }
        return result
    }

    function replaceConnections(items) {
        if (!connMgr)
            return false

        var existing = connMgr.connections || []
        var existingNames = []
        for (var i = 0; i < existing.length; ++i)
            existingNames.push(String(existing[i].name || ""))
        for (var existingIndex = 0; existingIndex < existingNames.length; ++existingIndex) {
            var oldName = existingNames[existingIndex]
            if (oldName === "")
                continue
            var oldConnection = connMgr.connection(oldName)
            if (oldConnection)
                oldConnection.disconnect()
            connMgr.removeConnection(oldName)
        }

        connListModel.clear()
        selectedIndex = -1
        stackLayout.currentIndex = 1

        var list = items || []
        for (var j = 0; j < list.length; ++j) {
            var item = list[j]
            var name = String(item.name || "")
            var type = String(item.type || "")
            if (name === ""
                    || (type !== "modbusTcp" && type !== "serial"
                        && type !== "tcp" && type !== "udp" && type !== "websocket"
                        && type !== "opcua" && type !== "ethernetip"
                        && type !== "mqtt" && type !== "http"))
                continue
            var params = {}
            if (type === "tcp") {
                params = {
                    ip: item.ip || "127.0.0.1",
                    port: Number(item.port || 9000),
                    autoReconnect: item.autoReconnect === true
                }
            } else if (type === "udp") {
                params = {
                    targetIp: item.targetIp || "127.0.0.1",
                    targetPort: Number(item.targetPort || 9001),
                    localPort: Number(item.localPort || 0)
                }
            } else if (type === "websocket") {
                params = {
                    url: item.url || "ws://127.0.0.1:8080",
                    autoReconnect: item.autoReconnect === true
                }
            } else if (type === "opcua") {
                params = {
                    endpoint: item.endpoint || "opc.tcp://127.0.0.1:4840",
                    username: item.username || "",
                    password: item.password || ""
                }
            } else if (type === "ethernetip") {
                params = {
                    gateway: item.gateway || "192.168.1.10",
                    path: item.path || "1,0",
                    plcType: item.plcType || "ControlLogix",
                    timeoutMs: Number(item.timeoutMs || 3000)
                }
            } else if (type === "mqtt") {
                params = {
                    host: item.host || "127.0.0.1",
                    port: Number(item.port || 1883),
                    clientId: item.clientId || "machinevision",
                    username: item.username || "",
                    password: item.password || "",
                    keepAlive: Number(item.keepAlive || 60)
                }
            } else if (type === "http") {
                params = {
                    baseUrl: item.baseUrl || "http://127.0.0.1:8080",
                    timeoutMs: Number(item.timeoutMs || 5000)
                }
            } else if (type === "modbusTcp") {
                params = {
                    ip: item.ip || "127.0.0.1",
                    port: Number(item.port || 502),
                    slaveId: Number(item.slaveId || 1)
                }
            } else {
                params = {
                    port: item.port || "COM1",
                    baudRate: Number(item.baudRate || 115200),
                    dataBits: Number(item.dataBits || 8),
                    stopBits: item.stopBits || "1",
                    parity: item.parity || "None"
                }
            }

            var connection = connMgr.createConnection(name, type, params)
            if (!connection)
                continue
            if (item.autoConnect === true)
                connection.connect()
            connListModel.append({
                fileName: name + ".json",
                displayName: name,
                paramsJson: JSON.stringify({
                    type: type,
                    autoConnect: item.autoConnect === true,
                    ip: params.ip,
                    port: params.port,
                    slaveId: params.slaveId,
                    baudRate: params.baudRate,
                    dataBits: params.dataBits,
                    stopBits: params.stopBits,
                    parity: params.parity,
                    targetIp: params.targetIp,
                    targetPort: params.targetPort,
                    localPort: params.localPort,
                    url: params.url,
                    autoReconnect: params.autoReconnect,
                    endpoint: params.endpoint,
                    username: params.username,
                    password: params.password,
                    gateway: params.gateway,
                    plcType: params.plcType,
                    timeoutMs: params.timeoutMs,
                    host: params.host,
                    clientId: params.clientId,
                    keepAlive: params.keepAlive,
                    baseUrl: params.baseUrl
                })
            })
        }
        appendCameraRows()
        return true
    }

    // 列表里是否已有同名行
    function hasConnectionRow(name) {
        for (var i = 0; i < connListModel.count; ++i) {
            if (connListModel.get(i).displayName === name)
                return true
        }
        return false
    }

    // 从磁盘补齐相机配置行：配方恢复只重建 Modbus/串口，会丢掉相机行
    function appendCameraRows() {
        var dir = FileConfig.connDir()
        var files = FileConfig.listFiles(dir)
        for (var i = 0; i < files.length; ++i) {
            var file = files[i]
            var raw = FileConfig.readFile(dir + "/" + file)
            if (raw === "")
                continue
            var params = {}
            try { params = JSON.parse(raw) } catch (error) { continue }
            if (params.type !== "camera")
                continue
            var name = file.replace(/\.json$/i, "")
            if (hasConnectionRow(name))
                continue
            connListModel.append({
                fileName: file,
                displayName: name,
                paramsJson: raw
            })
        }
    }

    // 测试与调试用：当前列表行数与名称
    function connectionIconFor(paramsJson) {
        var params = {}
        try { params = JSON.parse(paramsJson) } catch (error) {}
        switch (String(params.type || "")) {
        case "camera": return "camera"
        case "serial":
        case "modbusRtu": return "serial"
        case "modbusTcp":
        case "ethernetip": return "plc"
        case "opcua": return "opcua"
        case "mqtt": return "mqtt"
        case "websocket":
        case "http": return "web"
        default: return "network"
        }
    }

    function connectionRowNames() {
        var names = []
        for (var i = 0; i < connListModel.count; ++i)
            names.push(connListModel.get(i).displayName)
        return names
    }

    // 选中一个连接，加载其配置到右侧面板
    function selectConnection(index) {
        selectedIndex = index
        var item = connListModel.get(index)
        connectionSettings.connectionIndex = index
        connectionSettings.fileName = item.fileName
        connectionSettings.loadParams(JSON.parse(item.paramsJson))
        stackLayout.currentIndex = 0
    }

    // 新建一个空白连接配置，使用默认参数
    // 下一个可用的连接名：同时避开列表行与磁盘文件，避免覆盖已有配置
    function nextConnectionName() {
        var taken = {}
        for (var i = 0; i < connListModel.count; ++i)
            taken[connListModel.get(i).displayName] = true
        var files = FileConfig.listFiles(FileConfig.connDir())
        for (var f = 0; f < files.length; ++f)
            taken[files[f].replace(/\.json$/i, "")] = true
        var index = 1
        while (taken["conn" + index] === true)
            ++index
        return "conn" + index
    }

    function addNewConnection() {
        selectedIndex = -1
        var name = nextConnectionName()
        var defaultName = name + ".json"

        connListModel.append({
            fileName: defaultName,
            displayName: name,
            paramsJson: "{}"
        })

        connectionSettings.connectionIndex = connListModel.count - 1
        connectionSettings.fileName = defaultName
        connectionSettings.resetParams()
        stackLayout.currentIndex = 0
    }

    Connections {
        target: root.cameraMgr
        function onCamerasChanged() { root.appendCameraRows() }
        function onCameraStateChanged(cameraName) { root.cameraRevision += 1 }
    }

    // 组件初始化完成，加载所有连接配置并记录日志
    Component.onCompleted: {
        loadAllConnections()
        Logger.setStatus("连接视图初始化完成")
    }

    // 左右分栏布局：左侧连接列表 + 右侧详情面板
    RowLayout {
        anchors.margins: 8
        anchors.fill: parent
        spacing: 8

        // 左侧边栏 —— 连接列表
        Rectangle {
            Layout.preferredWidth: 200
            Layout.fillHeight: true
            color: Theme.panel
            radius: Theme.radiusXLarge
            border.color: Theme.border
            border.width: 1

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 8
                spacing: 4

                // 侧边栏标题
                Label {
                    text: Language.text("连接列表")
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    color: Theme.textMuted
                    Layout.bottomMargin: 4
                    Layout.leftMargin: 8
                }

                // 连接列表 —— 每个条目显示类型图标、名称和连接状态指示灯
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    model: connListModel
                    clip: true
                    spacing: 3

                    // 列表项委托：显示连接类型图标、名称和连接状态点
                    delegate: Rectangle {
                        id: connectionRow
                        required property int index
                        required property string fileName
                        required property string displayName
                        required property string paramsJson
                        width: ListView.view.width
                        height: 38
                        radius: Theme.radiusLarge
                        // 选中时青色背景，悬停时浅色背景，否则透明
                        color: {
                            if (root.selectedIndex === connectionRow.index) return Theme.accent
                            if (itemHover.containsMouse) return Theme.border
                            return Qt.rgba(Theme.border.r, Theme.border.g, Theme.border.b, 0)
                        }
                        Behavior on color { ColorAnimation { duration: 150 } }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 8
                            spacing: 6

                            // 连接类型图标 —— 按协议显示相机/串口/PLC/Web/MQTT/OPC UA 等图标
                            FluentIcon {
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                name: root.connectionIconFor(connectionRow.paramsJson)
                                color: root.selectedIndex === connectionRow.index
                                       ? Theme.textOnAccent : Theme.accent
                                strokeWidth: 1.7
                            }

                            // 连接名称，过长时右侧省略
                            Label {
                                Layout.fillWidth: true
                                text: connectionRow.displayName
                                font.pixelSize: 12
                                color: root.selectedIndex === connectionRow.index ? Theme.textOnAccent : Theme.textSecondary
                                font.weight: root.selectedIndex === connectionRow.index ? Font.DemiBold : Font.Normal
                                elide: Text.ElideRight
                            }

                            // 连接状态指示灯 —— 绿色表示已连接，灰色表示未连接
                            Rectangle {
                                Layout.preferredWidth: 6
                                Layout.preferredHeight: 6
                                radius: 3
                                color: {
                                    var state = root.connectionState(
                                                connectionRow.displayName,
                                                connectionRow.paramsJson)
                                    return state.connected ? Theme.success : Theme.textMuted
                                }
                            }
                        }

                        MouseArea {
                            id: itemHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            // 点击选中此连接
                            onClicked: root.selectConnection(connectionRow.index)
                        }
                    }
                }

                // 新建连接按钮：走统一 Fluent 控件，绿色只留给"已连接"状态
                FluentButton {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 36
                    label: Language.text("新建连接")
                    iconName: "plus"
                    kind: "secondary"
                    onClicked: root.addNewConnection()
                }
            }
        }

        // 右侧面板 —— 使用 StackLayout 在配置面板和空状态之间切换
        StackLayout {
            id: stackLayout
            Layout.fillWidth: true
            Layout.fillHeight: true
            // 默认显示空状态页
            currentIndex: 1

            // 连接配置面板（页面 0）
            ConnectionSettingsPanel {
                id: connectionSettings
                connMgr: root.connMgr
                cameraMgr: root.cameraMgr
                Layout.fillWidth: true
                Layout.fillHeight: true

                // 当连接保存成功后，更新列表模型中的对应条目
                onSaved: (index, fileName, paramsJson) => {
                    if (index >= 0 && index < connListModel.count) {
                        connListModel.setProperty(index, "fileName", fileName)
                        connListModel.setProperty(index, "displayName", fileName.replace(/\.json$/i, ""))
                        connListModel.setProperty(index, "paramsJson", paramsJson)
                    }
                    root.selectedIndex = index
                }

                // 当连接删除成功后，从列表模型中移除并切换到空状态
                onDeleted: (index) => {
                    if (index >= 0 && index < connListModel.count) {
                        connListModel.remove(index)
                    }
                    root.selectedIndex = -1
                    connectionSettings.resetParams()
                    stackLayout.currentIndex = 1
                }
            }

            // 空状态提示（页面 1） —— 当没有选中任何连接时显示
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Theme.panel
                radius: Theme.radiusXLarge
                border.color: Theme.border
                border.width: 1

                // 提示用户选择或新建连接
                Column {
                    anchors.centerIn: parent
                    spacing: 10

                    FluentIcon {
                        name: "connections"
                        color: Theme.textMuted
                        width: 26
                        height: 26
                        strokeWidth: 1.5
                        anchors.horizontalCenter: parent.horizontalCenter
                    }
                    Label {
                        text: Language.text("未选择连接")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontBodyLarge
                        font.weight: Font.DemiBold
                        color: Theme.textSecondary
                        anchors.horizontalCenter: parent.horizontalCenter
                    }
                    Label {
                        text: Language.text("从左侧选择一个连接，或新建 Modbus TCP / 串口连接")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontBody
                        color: Theme.textMuted
                        anchors.horizontalCenter: parent.horizontalCenter
                    }
                    FluentButton {
                        label: Language.text("新建连接")
                        iconName: "plus"
                        kind: "primary"
                        compact: true
                        anchors.horizontalCenter: parent.horizontalCenter
                        onClicked: root.addNewConnection()
                    }
                }
            }
        }
    }
}
