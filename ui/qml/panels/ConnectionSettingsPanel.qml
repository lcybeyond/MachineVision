import QtQuick
import com.lcy.language
import com.lcy.theme
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.algorithmManager
import "../components"
pragma ComponentBehavior: Bound

// 连接配置面板 —— 用于配置单个连接的参数
// 支持三种连接类型：串口通信、Modbus TCP 和相机
// 提供参数表单、配置文件保存/删除、连接/断开操作
Rectangle {
    id: root
    color: Theme.panel
    radius: Theme.radiusXLarge
    border.color: Theme.border
    border.width: 1

    // 连接管理器对象，负责创建、管理和销毁连接实例
    property var connMgr: null
    readonly property bool industrialProtocolsEnabled: connMgr
                                                       ? connMgr.industrialProtocolsEnabled : true
    // 相机管理器对象，负责创建、管理和销毁相机实例
    property var cameraMgr: null
    // 当前连接在列表中的索引
    property int connectionIndex: 0
    // 配置文件名称（含 .json 扩展名）
    property string fileName: ""
    // 当前选中的连接类型："serial"、"modbusTcp" 或 "camera"
    property string connectionType: "serial"
    // 是否启用自动连接（应用启动时自动建立连接）
    property bool autoConnect: false
    // 当前相机 provider 和已选设备
    property string cameraProviderId: "builtin.simulator"
    property string cameraDeviceId: ""
    property var cameraDevices: []
    property string cameraStatus: ""
    // 本机可用串口列表；控件初始化时按平台枚举，避免写死 COM1..COM6
    property var serialPortOptions: []

    // 保存成功信号 —— 连接配置保存到文件后发射
    // 参数：index 连接索引, fileName 文件名, paramsJson 参数 JSON 字符串
    signal saved(int index, string fileName, string paramsJson)
    // 删除成功信号 —— 连接配置文件被删除后发射
    // 参数：index 被删除的连接索引
    signal deleted(int index)

    // 连接状态快照：相机对象在 CameraWorker 线程，QML 绑定其属性会跨线程崩溃
    // 相机状态变化时刷新状态行
    property int cameraRevision: 0

    function connectionState() {
        cameraRevision
        var connName = root.fileName.replace(/\.json$/, "")
        if (root.connectionType === "camera") {
            var info = root.cameraMgr ? root.cameraMgr.cameraInfo(connName) : ({})
            return {
                available: info.available === true,
                connected: info.connected === true,
                busy: false,
                statusText: info.statusText || ""
            }
        }
        var conn = root.connMgr ? root.connMgr.connection(connName) : null
        if (!conn)
            return { available: false, connected: false, busy: false, statusText: "" }
        return {
            available: true,
            connected: conn.connected === true,
            busy: conn.busy === true,
            statusText: conn.statusText || ""
        }
    }

    // 规范化配置文件名：补 .json、拒绝空名与路径分隔符
    function normalizedFileName() {
        var name = String(fileNameField.text).trim()
        if (name === "" || name.indexOf("/") >= 0 || name.indexOf("\\") >= 0)
            return ""
        if (!/\.json$/i.test(name))
            name += ".json"
        return name
    }

    // 保存当前配置：先校验参数与文件名，再写盘，最后才替换运行时连接；
    // 任一步失败都不会改动已有连接，也不会留下半套状态
    function applySettings() {
        var name = root.normalizedFileName()
        if (name === "") {
            Logger.setStatus(Language.text("配置文件名不能为空，且不能包含路径分隔符"))
            return false
        }
        root.fileName = name
        var connName = name.replace(/\.json$/, "")
        var fileParams = JSON.parse(JSON.stringify(root.connectionParams))
        fileParams.autoConnect = root.autoConnect
        if (!fileParams.createdAt)
            fileParams.createdAt = Date.now()

        // 1. 参数校验（相机分支校验管理器是否存在，其它分支走参数校验）
        if (root.connectionType === "camera") {
            if (!root.cameraMgr) {
                Logger.setStatus(Language.text("相机管理器不可用"))
                return false
            }
        } else {
            var paramError = root.connMgr
                    ? root.connMgr.validateParameters(root.connectionType, root.connectionParams)
                    : Language.text("连接管理器不可用")
            if (paramError !== "") {
                Logger.setStatus(paramError)
                return false
            }
        }

        // 2. 写盘：失败时运行时连接保持原样
        var path = FileConfig.connDir() + "/" + name
        if (!FileConfig.writeFile(path, JSON.stringify(fileParams, null, 2))) {
            Logger.logError(Language.text("连接配置写入失败：") + path)
            return false
        }

        // 3. 替换运行时对象
        var runtime = null
        if (root.connectionType === "camera") {
            root.cameraMgr.removeCamera(connName)
            runtime = root.cameraMgr.createCamera(
                connName,
                root.cameraProviderId,
                root.cameraDeviceId,
                root.connectionParams.config || {})
            if (!runtime) {
                Logger.setStatus(root.cameraMgr.lastError)
                return false
            }
        } else {
            root.connMgr.removeConnection(connName)
            runtime = root.connMgr.createConnection(
                connName, root.connectionType, root.connectionParams)
            if (!runtime) {
                Logger.setStatus(root.connMgr.lastError || Language.text("连接创建失败"))
                return false
            }
        }
        root.saved(root.connectionIndex, root.fileName, JSON.stringify(fileParams))
        return true
    }

    // 串口候选：优先用管理器枚举到的真实端口，并保留已保存的自定义端口
    function refreshSerialPorts(current) {
        var ports = (root.connMgr && root.connMgr.serialPorts) ? root.connMgr.serialPorts() : []
        if (!ports || ports.length === 0)
            ports = []
        if (current && current !== "" && ports.indexOf(current) < 0)
            ports.unshift(current)
        if (ports.length === 0)
            ports = [Qt.platform.os === "windows" ? "COM1" : "/dev/ttyS0"]
        root.serialPortOptions = ports
    }

    Connections {
        target: root.cameraMgr
        function onCameraStateChanged(cameraName) { root.cameraRevision += 1 }
    }

    Component.onCompleted: {
        root.refreshSerialPorts("")
        Logger.setStatus("连接设置初始化完成")
        refreshCameraDevices(cameraDeviceId)
    }

    function providerIndex(providerId) {
        var providers = cameraMgr ? cameraMgr.cameraProviders : []
        for (var i = 0; i < providers.length; i++) {
            if (providers[i].id === providerId) return i
        }
        return 0
    }

    function deviceIndex(deviceId) {
        for (var i = 0; i < cameraDevices.length; i++) {
            if (cameraDevices[i].id === deviceId) return i
        }
        return -1
    }

    function refreshCameraDevices(preferredDeviceId) {
        if (!cameraMgr) {
            cameraDevices = []
            cameraStatus = "相机管理器不可用"
            return
        }
        cameraDevices = cameraMgr.devicesForProvider(cameraProviderId)
        cameraStatus = cameraMgr.lastError
        if (preferredDeviceId) {
            cameraDeviceId = preferredDeviceId
        } else if (cameraDeviceId === "" && cameraDevices.length > 0) {
            cameraDeviceId = cameraDevices[0].id
        }
    }

    // 从参数对象加载配置到 UI 表单，支持串口、Modbus TCP 和相机三种类型
    function loadParams(params) {
        if (!params || !params.type) return
        if (!industrialProtocolsEnabled
                && (params.type === "opcua" || params.type === "ethernetip")) {
            resetParams()
            return
        }
        autoConnect = params.autoConnect === true
        if (params.type === "serial") {
            root.connectionType = "serial"
            tabBar.currentIndex = 0
            root.refreshSerialPorts(params.port)
            portNameField.currentIndex = Math.max(0, portNameField.find(params.port))
            baudRateBox.currentIndex = baudRateBox.find(params.baudRate)
            dataBitsBox.currentIndex = dataBitsBox.find(params.dataBits)
            stopBitsBox.currentIndex = stopBitsBox.find(params.stopBits)
            parityBox.currentIndex = parityBox.find(params.parity)
        } else if (params.type === "modbusRtu") {
            root.connectionType = "modbusRtu"
            tabBar.currentIndex = 1
            root.refreshSerialPorts(params.port)
            portNameField.currentIndex = Math.max(0, portNameField.find(params.port))
            baudRateBox.currentIndex = baudRateBox.find(params.baudRate)
            dataBitsBox.currentIndex = dataBitsBox.find(params.dataBits)
            stopBitsBox.currentIndex = stopBitsBox.find(params.stopBits)
            parityBox.currentIndex = parityBox.find(params.parity)
            rtuSlaveIdBox.value = params.slaveId || 1
        } else if (params.type === "modbusTcp") {
            root.connectionType = "modbusTcp"
            tabBar.currentIndex = 2
            ipField.text = params.ip || "127.0.0.1"
            tcpPortBox.value = params.port || 502
            slaveIdBox.value = params.slaveId || 1
        } else if (params.type === "tcp") {
            root.connectionType = "tcp"
            tabBar.currentIndex = 4
            tcpClientIpField.text = params.ip || "127.0.0.1"
            tcpClientPortBox.value = params.port || 9000
            tcpAutoReconnectSwitch.checked = params.autoReconnect === true
        } else if (params.type === "udp") {
            root.connectionType = "udp"
            tabBar.currentIndex = 5
            udpTargetIpField.text = params.targetIp || "127.0.0.1"
            udpTargetPortBox.value = params.targetPort || 9001
            udpLocalPortBox.value = params.localPort || 0
        } else if (params.type === "websocket") {
            root.connectionType = "websocket"
            tabBar.currentIndex = 6
            wsUrlField.text = params.url || "ws://127.0.0.1:8080"
            wsAutoReconnectSwitch.checked = params.autoReconnect === true
        } else if (params.type === "opcua") {
            root.connectionType = "opcua"; tabBar.currentIndex = 7
            opcEndpointField.text = params.endpoint || "opc.tcp://127.0.0.1:4840"
            opcUsernameField.text = params.username || ""
            opcPasswordField.text = params.password || ""
        } else if (params.type === "ethernetip") {
            root.connectionType = "ethernetip"; tabBar.currentIndex = 8
            eipGatewayField.text = params.gateway || "192.168.1.10"
            eipPathField.text = params.path || "1,0"
            eipPlcBox.currentIndex = Math.max(0, eipPlcBox.find(params.plcType || "ControlLogix"))
            eipTimeoutBox.value = params.timeoutMs || 3000
        } else if (params.type === "mqtt") {
            root.connectionType = "mqtt"; tabBar.currentIndex = 9
            mqttHostField.text = params.host || "127.0.0.1"
            mqttPortBox.value = params.port || 1883
            mqttClientIdField.text = params.clientId || "machinevision"
            mqttUsernameField.text = params.username || ""
            mqttPasswordField.text = params.password || ""
            mqttKeepAliveBox.value = params.keepAlive || 60
        } else if (params.type === "http") {
            root.connectionType = "http"; tabBar.currentIndex = 10
            httpBaseUrlField.text = params.baseUrl || "http://127.0.0.1:8080"
            httpTimeoutBox.value = params.timeoutMs || 5000
        } else if (params.type === "camera") {
            root.connectionType = "camera"
            tabBar.currentIndex = 3
            cameraProviderId = params.pluginId || params.providerId || "builtin.simulator"
            cameraDeviceId = params.deviceId || ""
            refreshCameraDevices(cameraDeviceId)
        }
    }

    // 重置所有参数到默认值（串口 115200-8-N-1，TCP 127.0.0.1:502，关闭自动连接）
    function resetParams() {
        root.connectionType = "serial"; tabBar.currentIndex = 0
        portNameField.currentIndex = 0; baudRateBox.currentIndex = 7
        dataBitsBox.currentIndex = 3; stopBitsBox.currentIndex = 0
        parityBox.currentIndex = 0
        ipField.text = "127.0.0.1"; tcpPortBox.value = 502; slaveIdBox.value = 1
        tcpClientIpField.text = "127.0.0.1"; tcpClientPortBox.value = 9000
        tcpAutoReconnectSwitch.checked = false
        udpTargetIpField.text = "127.0.0.1"; udpTargetPortBox.value = 9001
        udpLocalPortBox.value = 0
        wsUrlField.text = "ws://127.0.0.1:8080"; wsAutoReconnectSwitch.checked = false
        opcEndpointField.text = "opc.tcp://127.0.0.1:4840"
        opcUsernameField.text = ""; opcPasswordField.text = ""
        eipGatewayField.text = "192.168.1.10"; eipPathField.text = "1,0"
        eipPlcBox.currentIndex = 0; eipTimeoutBox.value = 3000
        mqttHostField.text = "127.0.0.1"; mqttPortBox.value = 1883
        mqttClientIdField.text = "machinevision"; mqttUsernameField.text = ""
        mqttPasswordField.text = ""; mqttKeepAliveBox.value = 60
        httpBaseUrlField.text = "http://127.0.0.1:8080"; httpTimeoutBox.value = 5000
        var providers = cameraMgr ? cameraMgr.cameraProviders : []
        cameraProviderId = "builtin.simulator"
        var preferredProviders = ["aravis.genicam", "hikrobot.mvs"]
        for (var p = 0; p < preferredProviders.length && cameraProviderId === "builtin.simulator"; p++) {
            for (var i = 0; i < providers.length; i++) {
                if (providers[i].id === preferredProviders[p]) {
                    cameraProviderId = preferredProviders[p]
                    break
                }
            }
        }
        cameraDeviceId = ""
        cameraDevices = []
        cameraStatus = ""
        autoConnect = false
    }

    // 以下属性别名暴露给外部，方便直接读取当前表单值
    property alias portName: portNameField.currentText
    property alias baudRate: baudRateBox.currentValue
    property alias dataBits: dataBitsBox.currentValue
    property alias stopBits: stopBitsBox.currentText
    property alias parity: parityBox.currentText
    property alias ipAddress: ipField.text
    property alias tcpPort: tcpPortBox.value
    property alias slaveId: slaveIdBox.value

    // 探测本机默认端口上的设备模拟器，命中后直接填入连接参数
    function detectDeviceSimulator() {
        if (!root.connMgr)
            return false
        const found = root.connMgr.probeTcpPort("127.0.0.1", 15020, 300)
        if (!found) {
            Logger.setStatus(Language.text("未检测到设备模拟器（默认端口 15020）"))
            return false
        }
        root.connectionType = "modbusTcp"
        root.ipAddress = "127.0.0.1"
        root.tcpPort = 15020
        root.slaveId = 1
        Logger.setStatus(Language.text("检测到设备模拟器，已填入 127.0.0.1:15020"))
        return true
    }

    // 只读属性：根据当前连接类型，将表单参数组装为 JSON 对象
    readonly property var connectionParams: {
        if (root.connectionType === "serial")
            return {"type": "serial", "port": portName, "baudRate": baudRate,
                    "dataBits": dataBits, "stopBits": stopBits, "parity": parity}
        if (root.connectionType === "modbusRtu")
            return {"type": "modbusRtu", "port": portName, "baudRate": baudRate,
                    "dataBits": dataBits, "stopBits": stopBits, "parity": parity,
                    "slaveId": rtuSlaveIdBox.value}
        if (root.connectionType === "modbusTcp")
            return {"type": "modbusTcp", "ip": ipAddress, "port": tcpPort, "slaveId": slaveId}
        if (root.connectionType === "tcp")
            return {"type": "tcp", "ip": tcpClientIpField.text,
                    "port": tcpClientPortBox.value,
                    "autoReconnect": tcpAutoReconnectSwitch.checked}
        if (root.connectionType === "udp")
            return {"type": "udp", "targetIp": udpTargetIpField.text,
                    "targetPort": udpTargetPortBox.value,
                    "localPort": udpLocalPortBox.value}
        if (root.connectionType === "websocket")
            return {"type": "websocket", "url": wsUrlField.text,
                    "autoReconnect": wsAutoReconnectSwitch.checked}
        if (root.connectionType === "opcua")
            return {"type": "opcua", "endpoint": opcEndpointField.text,
                    "username": opcUsernameField.text, "password": opcPasswordField.text}
        if (root.connectionType === "ethernetip")
            return {"type": "ethernetip", "gateway": eipGatewayField.text,
                    "path": eipPathField.text, "plcType": eipPlcBox.currentText,
                    "timeoutMs": eipTimeoutBox.value}
        if (root.connectionType === "mqtt")
            return {"type": "mqtt", "host": mqttHostField.text,
                    "port": mqttPortBox.value, "clientId": mqttClientIdField.text,
                    "username": mqttUsernameField.text,
                    "password": mqttPasswordField.text,
                    "keepAlive": mqttKeepAliveBox.value}
        if (root.connectionType === "http")
            return {"type": "http", "baseUrl": httpBaseUrlField.text,
                    "timeoutMs": httpTimeoutBox.value}
        return {"type": "camera", "pluginId": cameraProviderId,
                "deviceId": cameraDeviceId, "config": {}}
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: Theme.spacingLg

        // 标题
        Label {
            text: Language.text("连接配置")
            font.pixelSize: 16
            font.weight: Font.DemiBold
            color: Theme.textPrimary
        }

        // 连接类型选择器 —— 通过三个标签按钮切换串口/Modbus TCP/相机
        RowLayout {
            spacing: 10

            Label {
                text: Language.text("类型")
                font.pixelSize: 12
                color: Theme.textSecondary
                Layout.preferredWidth: 60
            }

            // 类型选择按钮（数量较多，自动换行）
            Flow {
                Layout.fillWidth: true
                Layout.preferredHeight: implicitHeight
                spacing: 6
            Repeater {
                model: ["串口", "Modbus RTU", "Modbus TCP", "相机", "TCP", "UDP", "WebSocket",
                    "OPC UA", "EtherNet/IP", "MQTT", "HTTP"]
                FluentButton {
                    id: typeButton
                    required property int index
                    required property string modelData
                    Layout.preferredHeight: 30
                    compact: true
                    label: Language.text(modelData)
                    selected: tabBar.currentIndex === index
                    visible: root.industrialProtocolsEnabled || (index !== 7 && index !== 8)
                    onClicked: {
                        tabBar.currentIndex = index
                        if (index === 0) root.connectionType = "serial"
                        else if (index === 1) root.connectionType = "modbusRtu"
                        else if (index === 2) root.connectionType = "modbusTcp"
                        else if (index === 3) {
                            root.connectionType = "camera"
                            root.refreshCameraDevices(root.cameraDeviceId)
                        } else if (index === 4) root.connectionType = "tcp"
                        else if (index === 5) root.connectionType = "udp"
                        else if (index === 6) root.connectionType = "websocket"
                        else if (index === 7) root.connectionType = "opcua"
                        else if (index === 8) root.connectionType = "ethernetip"
                        else if (index === 9) root.connectionType = "mqtt"
                        else if (index === 10) root.connectionType = "http"
                    }
                }
            }
            }
        }

        // 隐藏的 TabBar，仅用于维护 currentIndex 状态供类型选择器使用
        TabBar { id: tabBar; visible: false }

        // 串口参数配置面板 —— 串口与 Modbus RTU 共用
        Rectangle {
            Layout.fillWidth: true
            visible: root.connectionType === "serial" || root.connectionType === "modbusRtu"
            color: Theme.canvas
            radius: Theme.radiusLarge
            border.color: Theme.border
            border.width: 1
            Layout.preferredHeight: serialGrid.implicitHeight + 32
            Layout.minimumHeight: serialGrid.implicitHeight + 32

            GridLayout {
                id: serialGrid
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                columns: 2
                rowSpacing: 10
                columnSpacing: 12

                // 端口号选择
                Label { text: Language.text("端口号"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentComboBox {
                    id: portNameField
                    model: root.serialPortOptions
                    currentIndex: 0; Layout.fillWidth: true
                }

                // 波特率选择（默认 115200，索引 7）
                Label { text: Language.text("波特率"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentComboBox {
                    id: baudRateBox
                    model: [2400,4800,9600,14400,19200,38400,57600,115200,230400,460800,921600]
                    currentIndex: 7; Layout.fillWidth: true
                }

                // 数据位选择（默认 8 位，索引 3）
                Label { text: Language.text("数据位"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentComboBox {
                    id: dataBitsBox
                    model: [5,6,7,8]
                    currentIndex: 3; Layout.fillWidth: true
                }

                // 停止位选择（默认 1 位）
                Label { text: Language.text("停止位"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentComboBox {
                    id: stopBitsBox
                    model: ["1","1.5","2"]
                    currentIndex: 0; Layout.fillWidth: true
                }

                // 校验位选择（默认 None）
                Label { text: Language.text("校验位"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentComboBox {
                    id: parityBox
                    model: ["None","Even","Odd","Mark","Space"]
                    currentIndex: 0; Layout.fillWidth: true
                }

                // Modbus RTU 额外需要从站号
                Label {
                    text: Language.text("从站 ID")
                    font.pixelSize: 12
                    color: Theme.textSecondary
                    Layout.preferredWidth: 70
                    visible: root.connectionType === "modbusRtu"
                }
                FluentSpinBox {
                    id: rtuSlaveIdBox
                    from: 1; to: 247; value: 1
                    visible: root.connectionType === "modbusRtu"
                    Layout.fillWidth: true
                }
            }
        }

        // Modbus TCP 参数配置面板 —— 仅在连接类型为 modbusTcp 时可见
        Rectangle {
            Layout.fillWidth: true
            visible: root.connectionType === "modbusTcp"
            color: Theme.canvas
            radius: Theme.radiusLarge
            border.color: Theme.border
            border.width: 1
            Layout.preferredHeight: tcpGrid.implicitHeight + 32

            GridLayout {
                id: tcpGrid
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                columns: 2
                rowSpacing: 10
                columnSpacing: 12

                // IP 地址输入框（默认 127.0.0.1）
                Label { text: Language.text("IP 地址"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentTextField {
                    id: ipField; text: "127.0.0.1"; Layout.fillWidth: true
                }

                // TCP 端口号选择（默认 502，范围 1-65535）
                Label { text: Language.text("端口号"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentSpinBox {
                    id: tcpPortBox; from: 1; to: 65535; value: 502; editable: true; Layout.fillWidth: true
                }

                // Modbus 从站 ID 选择（默认 1，范围 1-247）
                Label { text: Language.text("从站 ID"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentSpinBox {
                    id: slaveIdBox; from: 1; to: 247; value: 1; editable: true; Layout.fillWidth: true
                }

                FluentButton {
                    Layout.columnSpan: 2
                    Layout.fillWidth: true
                    compact: true
                    kind: "subtle"
                    label: Language.text("检测本机模拟器")
                    onClicked: root.detectDeviceSimulator()
                }
            }
        }

        // 通用 TCP 客户端（自定义文本/二进制协议设备）
        Rectangle {
            Layout.fillWidth: true
            visible: root.connectionType === "tcp"
            color: Theme.canvas
            radius: Theme.radiusLarge
            border.color: Theme.border
            border.width: 1
            Layout.preferredHeight: tcpClientGrid.implicitHeight + 32

            GridLayout {
                id: tcpClientGrid
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                columns: 2
                rowSpacing: 10
                columnSpacing: 12

                Label { text: Language.text("IP 地址"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentTextField { id: tcpClientIpField; text: "127.0.0.1"; Layout.fillWidth: true }
                Label { text: Language.text("端口号"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentSpinBox { id: tcpClientPortBox; from: 1; to: 65535; value: 9000; editable: true; Layout.fillWidth: true }
                Label { text: Language.text("自动重连"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentSwitch { id: tcpAutoReconnectSwitch; checked: false }
            }
        }

        // 通用 UDP 连接
        Rectangle {
            Layout.fillWidth: true
            visible: root.connectionType === "udp"
            color: Theme.canvas
            radius: Theme.radiusLarge
            border.color: Theme.border
            border.width: 1
            Layout.preferredHeight: udpGrid.implicitHeight + 32

            GridLayout {
                id: udpGrid
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                columns: 2
                rowSpacing: 10
                columnSpacing: 12

                Label { text: Language.text("目标 IP"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentTextField { id: udpTargetIpField; text: "127.0.0.1"; Layout.fillWidth: true }
                Label { text: Language.text("目标端口"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentSpinBox { id: udpTargetPortBox; from: 1; to: 65535; value: 9001; editable: true; Layout.fillWidth: true }
                Label { text: Language.text("本机端口"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentSpinBox { id: udpLocalPortBox; from: 0; to: 65535; value: 0; editable: true; Layout.fillWidth: true }
            }
        }

        // WebSocket 客户端
        Rectangle {
            Layout.fillWidth: true
            visible: root.connectionType === "websocket"
            color: Theme.canvas
            radius: Theme.radiusLarge
            border.color: Theme.border
            border.width: 1
            Layout.preferredHeight: wsGrid.implicitHeight + 32

            GridLayout {
                id: wsGrid
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                columns: 2
                rowSpacing: 10
                columnSpacing: 12

                Label { text: Language.text("地址"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentTextField { id: wsUrlField; text: "ws://127.0.0.1:8080"; Layout.fillWidth: true }
                Label { text: Language.text("自动重连"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentSwitch { id: wsAutoReconnectSwitch; checked: false }
            }
        }

        // OPC UA
        Rectangle {
            Layout.fillWidth: true
            visible: root.connectionType === "opcua"
            color: Theme.canvas
            radius: Theme.radiusLarge
            border.color: Theme.border
            border.width: 1
            Layout.preferredHeight: opcGrid.implicitHeight + 32
            GridLayout {
                id: opcGrid
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                anchors.margins: 16
                columns: 2; rowSpacing: 10; columnSpacing: 12
                Label { text: Language.text("地址"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentTextField { id: opcEndpointField; text: "opc.tcp://127.0.0.1:4840"; Layout.fillWidth: true }
                Label { text: Language.text("用户名"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentTextField { id: opcUsernameField; Layout.fillWidth: true }
                Label { text: Language.text("密码"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentTextField { id: opcPasswordField; echoMode: TextInput.Password; Layout.fillWidth: true }
                Label {
                    Layout.columnSpan: 2; Layout.fillWidth: true
                    text: Language.text("安全策略：None（匿名或用户名密码）；加密策略需另装 open62541 加密后端")
                    color: Theme.textMuted; font.pixelSize: 10; wrapMode: Text.Wrap
                }
            }
        }

        // EtherNet/IP (CIP)
        Rectangle {
            Layout.fillWidth: true
            visible: root.connectionType === "ethernetip"
            color: Theme.canvas
            radius: Theme.radiusLarge
            border.color: Theme.border
            border.width: 1
            Layout.preferredHeight: eipGrid.implicitHeight + 32
            GridLayout {
                id: eipGrid
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                anchors.margins: 16
                columns: 2; rowSpacing: 10; columnSpacing: 12
                Label { text: Language.text("网关 IP"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentTextField { id: eipGatewayField; text: "192.168.1.10"; Layout.fillWidth: true }
                Label { text: Language.text("路径"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentTextField { id: eipPathField; text: "1,0"; Layout.fillWidth: true }
                Label { text: Language.text("PLC 类型"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentComboBox {
                    id: eipPlcBox; Layout.fillWidth: true
                    model: ["ControlLogix", "CompactLogix", "PLC5", "SLC"]
                }
                Label { text: Language.text("超时 ms"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentSpinBox { id: eipTimeoutBox; from: 100; to: 60000; stepSize: 100; value: 3000; editable: true; Layout.fillWidth: true }
                Label {
                    Layout.columnSpan: 2; Layout.fillWidth: true
                    text: Language.text("基于 libplctag；标签读写需在脚本/页面里指定标签名（如 MyTag 或 Program:MainProgram.Tag）")
                    color: Theme.textMuted; font.pixelSize: 10; wrapMode: Text.Wrap
                }
            }
        }

        // MQTT
        Rectangle {
            Layout.fillWidth: true
            visible: root.connectionType === "mqtt"
            color: Theme.canvas
            radius: Theme.radiusLarge
            border.color: Theme.border
            border.width: 1
            Layout.preferredHeight: mqttGrid.implicitHeight + 32
            GridLayout {
                id: mqttGrid
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                anchors.margins: 16
                columns: 2; rowSpacing: 10; columnSpacing: 12
                Label { text: Language.text("Broker"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentTextField { id: mqttHostField; text: "127.0.0.1"; Layout.fillWidth: true }
                Label { text: Language.text("端口号"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentSpinBox { id: mqttPortBox; from: 1; to: 65535; value: 1883; editable: true; Layout.fillWidth: true }
                Label { text: Language.text("Client ID"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentTextField { id: mqttClientIdField; text: "machinevision"; Layout.fillWidth: true }
                Label { text: Language.text("用户名"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentTextField { id: mqttUsernameField; Layout.fillWidth: true }
                Label { text: Language.text("密码"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentTextField { id: mqttPasswordField; echoMode: TextInput.Password; Layout.fillWidth: true }
                Label { text: Language.text("Keep Alive s"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentSpinBox { id: mqttKeepAliveBox; from: 5; to: 3600; value: 60; editable: true; Layout.fillWidth: true }
            }
        }

        // HTTP / REST
        Rectangle {
            Layout.fillWidth: true
            visible: root.connectionType === "http"
            color: Theme.canvas
            radius: Theme.radiusLarge
            border.color: Theme.border
            border.width: 1
            Layout.preferredHeight: httpGrid.implicitHeight + 32
            GridLayout {
                id: httpGrid
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                anchors.margins: 16
                columns: 2; rowSpacing: 10; columnSpacing: 12
                Label { text: Language.text("地址"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentTextField { id: httpBaseUrlField; text: "http://127.0.0.1:8080"; Layout.fillWidth: true }
                Label { text: Language.text("超时 ms"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentSpinBox { id: httpTimeoutBox; from: 100; to: 60000; stepSize: 500; value: 5000; editable: true; Layout.fillWidth: true }
            }
        }

        // 相机参数面板 —— 选择相机 provider 和设备
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: cameraGrid.implicitHeight + 32
            visible: root.connectionType === "camera"
            color: Theme.canvas
            radius: Theme.radiusLarge
            border.color: Theme.border
            border.width: 1

            GridLayout {
                id: cameraGrid
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                columns: 3
                rowSpacing: 10
                columnSpacing: 12

                Label { text: Language.text("相机插件"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentComboBox {
                    id: cameraProviderBox
                    Layout.fillWidth: true
                    model: root.cameraMgr ? root.cameraMgr.cameraProviders : []
                    textRole: "name"
                    valueRole: "id"
                    currentIndex: root.providerIndex(root.cameraProviderId)
                    onActivated: {
                        root.cameraProviderId = currentValue
                        root.cameraDeviceId = ""
                        root.refreshCameraDevices("")
                    }
                }
                FluentButton {
                    Layout.preferredWidth: 48
                    Layout.preferredHeight: 30
                    compact: true
                    kind: "subtle"
                    label: Language.text("刷新")
                    onClicked: root.refreshCameraDevices(root.cameraDeviceId)
                }

                Label { text: Language.text("设备"); font.pixelSize: 12; color: Theme.textSecondary; Layout.preferredWidth: 70 }
                FluentComboBox {
                    id: cameraDeviceBox
                    Layout.fillWidth: true
                    Layout.columnSpan: 2
                    model: root.cameraDevices
                    textRole: "name"
                    valueRole: "id"
                    currentIndex: root.deviceIndex(root.cameraDeviceId)
                    displayText: count > 0 && currentIndex >= 0
                                 ? currentText : Language.text("未发现设备")
                    onActivated: root.cameraDeviceId = currentValue
                }

                Label {
                    Layout.columnSpan: 2
                    Layout.fillWidth: true
                    visible: root.cameraStatus !== ""
                    text: Language.status(root.cameraStatus)
                    wrapMode: Text.Wrap
                    font.pixelSize: 11
                    color: Theme.warning
                }
            }
        }

        // 连接操作卡片：把保存/删除、自动连接、连接按钮收进同一个卡片，
        // 与上方参数卡片保持同样的外包围，避免按钮看起来悬浮在面板背景上
        Rectangle {
            Layout.fillWidth: true
            color: Theme.canvas
            radius: Theme.radiusLarge
            border.color: Theme.border
            border.width: 1
            implicitHeight: connectionActionsColumn.implicitHeight + 24

            ColumnLayout {
                id: connectionActionsColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 12
                spacing: 10

        // 自动连接开关 —— 勾选后应用启动时自动建立此连接
        FluentSwitch {
            text: Language.text("自动连接")
            checked: root.autoConnect
            onToggled: root.autoConnect = checked
        }

        // 文件名输入框 + 保存/删除按钮
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            // 配置文件名输入框
            FluentTextField {
                id: fileNameField; text: root.fileName; Layout.fillWidth: true
                placeholderText: Language.text("配置文件名")
            }

            // 保存按钮 —— 将当前参数序列化并写入 JSON 配置文件，同时创建/更新连接
            FluentButton {
                Layout.preferredHeight: 32
                compact: true
                label: Language.text("保存")
                kind: "primary"
                onClicked: root.applySettings()
            }

            // 删除按钮 —— 删除配置文件并从连接管理器中移除连接
            FluentButton {
                Layout.preferredHeight: 32
                compact: true
                label: Language.text("删除")
                kind: "danger"
                onClicked: {
                    var name = root.normalizedFileName()
                    if (name === "")
                        return
                    var path = FileConfig.connDir() + "/" + name
                    // 以配置文件里记录的类型为准，避免改了页签后删错管理器
                    var storedType = root.connectionType
                    var stored = FileConfig.readFile(path)
                    if (stored !== "") {
                        try {
                            var parsed = JSON.parse(stored)
                            if (parsed && parsed.type)
                                storedType = String(parsed.type)
                        } catch (error) {
                            // 文件损坏时沿用当前页签类型
                        }
                    }
                    if (!FileConfig.deleteFile(path))
                        Logger.logError(Language.text("连接配置删除失败：") + path)
                    var connName = name.replace(/\.json$/, "")
                    if (storedType === "camera") {
                        if (root.cameraMgr)
                            root.cameraMgr.removeCamera(connName)
                    } else if (root.connMgr) {
                        root.connMgr.removeConnection(connName)
                    }
                    root.deleted(root.connectionIndex)
                }
            }
        }

        // 连接/断开按钮 —— 根据当前连接状态显示不同文字和颜色
        FluentButton {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            // 是否已连接状态，影响按钮颜色和文字（数据快照，非对象绑定；
            // 相机对象在采集线程，不能拿来做 QML 绑定）
            property var state: root.connectionState()
            property bool isConn: state.connected === true
            label: isConn ? Language.text("断开连接") : Language.text("建立连接")
            kind: isConn ? "danger" : "primary"
            // 点击时根据当前状态执行连接或断开操作
            onClicked: {
                var cn = root.fileName.replace(/\.json$/, "")
                if (root.connectionType === "camera") {
                    if (!root.cameraMgr)
                        return
                    // 相机连接/断开必须走 CameraManager 的异步 API，
                    // 不能直接调用采集线程里的相机对象
                    if (!root.cameraMgr.cameraInfo(cn).available)
                        root.cameraMgr.createCamera(
                            cn,
                            root.cameraProviderId,
                            root.cameraDeviceId,
                            root.connectionParams.config || {})
                    if (root.connectionState().connected)
                        root.cameraMgr.disconnectCamera(cn)
                    else
                        root.cameraMgr.connectCamera(cn)
                    return
                }
                var c = root.connMgr ? root.connMgr.connection(cn) : null
                if (!c && root.connMgr)
                    c = root.connMgr.createConnection(cn, root.connectionType,
                                                      root.connectionParams)
                if (c) {
                    if (c.connected) c.disconnect()
                    else c.connect()
                } else if (root.connMgr && root.connMgr.lastError !== "") {
                    Logger.setStatus(root.connMgr.lastError)
                }
            }
        }

        // 连接状态行：忙碌时显示进度环，成功后显示状态文本。
        // 状态由底层 QModbusTcpClient 的状态机驱动，不在点击时假设已连上。
        Row {
            Layout.alignment: Qt.AlignHCenter
            spacing: 6
            readonly property var state: root.connectionState()
            readonly property bool isBusy: state.busy === true
            readonly property bool isConnected: state.connected === true
            visible: state.available === true
                     && (isBusy || (state.statusText || "") !== "")

            FluentProgressRing {
                anchors.verticalCenter: parent.verticalCenter
                visible: parent.isBusy
                indeterminate: true
                diameter: 12
                thickness: 2
                width: 12
                height: 12
            }

            Label {
                anchors.verticalCenter: parent.verticalCenter
                text: parent.state.available
                      ? Language.status(parent.state.statusText || "") : ""
                color: parent.isConnected ? Theme.success
                                          : parent.isBusy ? Theme.textSecondary : Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
            }
        }

            }
        }

        // 弹性占位，将上方内容推到顶部
        Item { Layout.fillHeight: true }
    }
}
