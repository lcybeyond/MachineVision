pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.language
import com.lcy.theme
import com.lcy.algorithmManager
import "../components"
import "../panels"

Item {
    id: root

    property var motionManager: null
    property var workingAxes: []
    property var workingPoints: []
    property var connectionChoices: [Language.text("直接配置")]
    property int selectedAxisIndex: -1
    property int selectedPointIndex: -1
    property int revision: 0
    property int positionRevision: 0
    property bool dirty: false
    property bool captureAfterRead: false
    property string statusText: Language.text("轴配置和点位库")

    readonly property bool busy: motionManager ? motionManager.busy : false
    readonly property var currentPositions: {
        positionRevision
        return motionManager ? motionManager.currentPositions : ({})
    }

    component EditorButton: FluentActionButton {
        enabledButton: root.motionManager !== null
    }

    component FieldLabel: FluentFieldLabel {
    }

    component SectionTitle: FluentSectionTitle {
    }

    function clone(value) {
        return JSON.parse(JSON.stringify(value === undefined ? null : value))
    }

    function axisValue(key, fallback) {
        revision
        if (selectedAxisIndex < 0 || selectedAxisIndex >= workingAxes.length)
            return fallback
        var value = workingAxes[selectedAxisIndex][key]
        return value === undefined ? fallback : value
    }

    function pointValue(key, fallback) {
        revision
        if (selectedPointIndex < 0 || selectedPointIndex >= workingPoints.length)
            return fallback
        var value = workingPoints[selectedPointIndex][key]
        return value === undefined ? fallback : value
    }

    function pointCoordinate(axis, fallback) {
        revision
        if (selectedPointIndex < 0 || selectedPointIndex >= workingPoints.length)
            return fallback
        var point = workingPoints[selectedPointIndex]
        var coordinates = point.coordinates || ({})
        var key = String(axis).toUpperCase()
        var value = coordinates[key]
        if (value === undefined)
            value = point[String(axis).toLowerCase()]
        return value === undefined ? fallback : Number(value)
    }

    function markDirty(message) {
        dirty = true
        revision += 1
        statusText = message
    }

    function setAxis(key, value) {
        if (selectedAxisIndex < 0 || selectedAxisIndex >= workingAxes.length)
            return
        var next = clone(workingAxes)
        if (next[selectedAxisIndex][key] === value)
            return
        next[selectedAxisIndex][key] = value
        workingAxes = next
        markDirty(Language.text("轴参数已修改"))
    }

    function setAxisNumber(key, value) {
        var number = Number(value)
        setAxis(key, isNaN(number) ? 0 : number)
    }

    function setPointField(key, value) {
        if (selectedPointIndex < 0 || selectedPointIndex >= workingPoints.length)
            return
        var next = clone(workingPoints)
        if (next[selectedPointIndex][key] === value)
            return
        next[selectedPointIndex][key] = value
        workingPoints = next
        markDirty(Language.text("点位已修改"))
    }

    function setPointCoordinate(axis, value) {
        if (selectedPointIndex < 0 || selectedPointIndex >= workingPoints.length)
            return
        var number = Number(value)
        var next = clone(workingPoints)
        var coordinates = next[selectedPointIndex].coordinates || ({})
        coordinates[String(axis).toUpperCase()] = isNaN(number) ? 0 : number
        next[selectedPointIndex].coordinates = coordinates
        next[selectedPointIndex][String(axis).toLowerCase()] = isNaN(number) ? 0 : number
        workingPoints = next
        markDirty(Language.text("点位坐标已修改"))
    }

    function nextAxisId() {
        var letters = ["X", "Y", "Z", "R", "A", "B", "C"]
        for (var i = 0; i < letters.length; ++i) {
            var used = false
            for (var j = 0; j < workingAxes.length; ++j) {
                if (String(workingAxes[j].id).toUpperCase() === letters[i]) {
                    used = true
                    break
                }
            }
            if (!used)
                return letters[i]
        }
        return "A" + (workingAxes.length + 1)
    }

    function makeAxis(id, index) {
        return {
            id: id,
            name: id + Language.text(" 轴"),
            enabled: true,
            simulate: true,
            connectionName: "",
            ip: "127.0.0.1",
            port: 502,
            slaveId: 1,
            positionRegister: 100 + index * 20,
            positionWords: 2,
            wordOrder: "highFirst",
            positionScale: 1,
            speedRegister: -1,
            speed: 0,
            accelerationRegister: -1,
            acceleration: 0,
            commandRegister: 200 + index,
            homeCommand: 1,
            moveCommand: 2,
            stopCommand: 3,
            doneRegister: 300 + index,
            doneValue: 1,
            alarmRegister: -1,
            alarmMask: 0,
            feedbackRegister: -1,
            timeoutMs: 30000,
            settleMs: 80,
            connectTimeoutMs: 3000
        }
    }

    function addAxis() {
        var next = clone(workingAxes)
        var axis = makeAxis(nextAxisId(), next.length)
        next.push(axis)
        workingAxes = next
        selectedAxisIndex = next.length - 1
        markDirty(Language.text("已添加轴"))
    }

    function removeSelectedAxis() {
        if (selectedAxisIndex < 0 || workingAxes.length <= 1)
            return
        var next = clone(workingAxes)
        next.splice(selectedAxisIndex, 1)
        workingAxes = next
        selectedAxisIndex = Math.min(selectedAxisIndex, next.length - 1)
        markDirty(Language.text("已删除轴"))
    }

    function addPoint() {
        var next = clone(workingPoints)
        var number = next.length + 1
        var id = "P" + number
        while (pointIndexById(id) >= 0) {
            number += 1
            id = "P" + number
        }
        next.push({
            id: id,
            name: Language.text("点位 ") + number,
            coordinates: { X: 0, Y: 0, Z: 0, R: 0 },
            x: 0, y: 0, z: 0, r: 0
        })
        workingPoints = next
        selectedPointIndex = next.length - 1
        markDirty(Language.text("已添加点位"))
    }

    function pointIndexById(id) {
        for (var i = 0; i < workingPoints.length; ++i) {
            if (String(workingPoints[i].id).toUpperCase() === String(id).toUpperCase())
                return i
        }
        return -1
    }

    function removeSelectedPoint() {
        if (selectedPointIndex < 0)
            return
        var next = clone(workingPoints)
        next.splice(selectedPointIndex, 1)
        workingPoints = next
        selectedPointIndex = Math.min(selectedPointIndex, next.length - 1)
        markDirty(Language.text("已删除点位"))
    }

    function reload() {
        if (!motionManager)
            return
        workingAxes = clone(motionManager.axes || [])
        workingPoints = clone(motionManager.points || [])
        var choices = [Language.text("直接配置")]
        var connections = motionManager.connectionManager
                ? motionManager.connectionManager.connections || [] : []
        for (var i = 0; i < connections.length; ++i) {
            if (connections[i].connectionType === "modbusTcp")
                choices.push(connections[i].name)
        }
        connectionChoices = choices
        if (selectedAxisIndex < 0 && workingAxes.length > 0)
            selectedAxisIndex = 0
        if (selectedPointIndex < 0 && workingPoints.length > 0)
            selectedPointIndex = 0
        revision += 1
        dirty = false
    }

    function saveAll() {
        if (!motionManager)
            return false
        // 先收集全部阻塞问题：只显示第一条，其余写进运行日志，便于一次改完
        var issues = motionManager.validateConfiguration(workingAxes, workingPoints) || []
        var blocking = []
        for (var i = 0; i < issues.length; ++i) {
            if (issues[i].blocking)
                blocking.push(issues[i].text)
        }
        if (blocking.length > 0) {
            statusText = blocking[0]
            for (var j = 1; j < blocking.length; ++j)
                Logger.logWarning(Language.text("运动配置问题") + "：" + blocking[j])
            return false
        }
        if (!motionManager.saveConfiguration(workingAxes, workingPoints)) {
            statusText = motionManager.lastError
            return false
        }
        dirty = false
        statusText = Language.text("轴和点位配置已保存")
        return true
    }

    function persistIfDirty() {
        return !dirty || saveAll()
    }

    function homeAllAxes() {
        if (!persistIfDirty())
            return
        motionManager.homeAll()
        statusText = Language.text("正在执行全部轴回零")
    }

    function homeSelectedAxis() {
        if (!persistIfDirty() || selectedAxisIndex < 0)
            return
        var id = String(workingAxes[selectedAxisIndex].id)
        motionManager.homeAxis(id)
        statusText = id + Language.text(" 轴正在回零")
    }

    function moveSelectedPoint() {
        if (!persistIfDirty() || selectedPointIndex < 0)
            return
        var id = String(workingPoints[selectedPointIndex].id)
        motionManager.moveToPoint(id)
        statusText = Language.text("正在移动到点位 ") + id
    }

    function readCurrentPositions() {
        if (!motionManager.readPositions())
            statusText = motionManager.lastError || Language.text("无法读取当前位置")
        else
            statusText = Language.text("正在读取当前位置")
    }

    function captureCurrentPosition() {
        if (selectedPointIndex < 0)
            return
        if (!currentPositions || Object.keys(currentPositions).length === 0) {
            captureAfterRead = true
            readCurrentPositions()
            return
        }
        applyCurrentPositionToPoint()
    }

    function applyCurrentPositionToPoint() {
        if (selectedPointIndex < 0)
            return
        var next = clone(workingPoints)
        var coordinates = { X: 0, Y: 0, Z: 0, R: 0 }
        var keys = ["X", "Y", "Z", "R"]
        for (var i = 0; i < keys.length; ++i) {
            var key = keys[i]
            coordinates[key] = Number(currentPositions[key] || currentPositions[key.toLowerCase()] || 0)
        }
        next[selectedPointIndex].coordinates = coordinates
        next[selectedPointIndex].x = coordinates.X
        next[selectedPointIndex].y = coordinates.Y
        next[selectedPointIndex].z = coordinates.Z
        next[selectedPointIndex].r = coordinates.R
        workingPoints = next
        markDirty(Language.text("已采集当前位置到点位"))
    }

    function positionText(axisId) {
        positionRevision
        var value = currentPositions ? currentPositions[axisId] : undefined
        if (value === undefined && currentPositions)
            value = currentPositions[String(axisId).toLowerCase()]
        return value === undefined ? "--" : Number(value).toFixed(3)
    }

    function axisSummary(point) {
        var coordinates = point.coordinates || ({})
        var parts = []
        for (var i = 0; i < workingAxes.length; ++i) {
            var axisId = String(workingAxes[i].id || "").toUpperCase()
            if (axisId === "")
                continue
            var value = coordinates[axisId]
            if (value === undefined)
                value = point[axisId.toLowerCase()]
            if (value === undefined)
                value = 0
            parts.push(axisId + " " + Number(value).toFixed(2))
        }
        return parts.join("  ")
    }

    Connections {
        target: root.motionManager

        function onConfigurationChanged() {
            root.reload()
        }

        function onCurrentPositionsChanged() {
            root.positionRevision += 1
        }

        function onPositionsRead(ok, message, positions) {
            if (!ok) {
                // 读取失败即消费掉这次采集意图，避免之后某次成功读取静默改写点位
                if (root.captureAfterRead) {
                    root.captureAfterRead = false
                    root.statusText = Language.text("读取位置失败，未采集当前点位：") + message
                } else {
                    root.statusText = message
                }
                return
            }
            if (root.captureAfterRead) {
                root.captureAfterRead = false
                root.applyCurrentPositionToPoint()
            }
        }

        function onOperationFinished(action, target, ok, message) {
            root.statusText = message
            if (!ok)
                Logger.logError(Language.text("运动：") + message)
        }
    }

    Component.onCompleted: reload()

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 52
            color: Theme.surface

            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: Theme.border
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 8

                Label {
                    text: Language.text("运动控制")
                    color: Theme.textPrimary
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }

                Rectangle {
                    Layout.preferredWidth: modeLabel.implicitWidth + 14
                    Layout.preferredHeight: 22
                    radius: 4
                    color: Theme.accentSoft
                    Label {
                        id: modeLabel
                        anchors.centerIn: parent
                        text: root.busy ? Language.text("运动中") : Language.text("就绪")
                        color: Theme.accent
                        font.pixelSize: 10
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: root.motionManager && root.motionManager.lastError !== ""
                          ? root.motionManager.lastError : Language.status(root.statusText)
                    color: root.motionManager && root.motionManager.lastError !== ""
                           ? Theme.danger : Theme.textMuted
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }

                EditorButton {
                    label: Language.text("全部回零")
                    available: root.motionManager !== null && !root.busy
                    onClicked: root.homeAllAxes()
                }

                EditorButton {
                    label: Language.text("读取位置")
                    available: root.motionManager !== null && !root.busy
                    onClicked: root.readCurrentPositions()
                }

                EditorButton {
                    label: Language.text("停止全部")
                    danger: true
                    available: root.motionManager !== null
                    onClicked: root.motionManager.stopAll()
                }

                EditorButton {
                    label: root.dirty ? Language.text("保存 *") : Language.text("保存")
                    primary: true
                    available: root.motionManager !== null && !root.busy
                    onClicked: root.saveAll()
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            Rectangle {
                Layout.preferredWidth: 210
                Layout.fillHeight: true
                color: Theme.panel

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        SectionTitle { Layout.fillWidth: true; text: Language.text("电机轴") }
                        Label {
                            text: root.workingAxes.length
                            color: Theme.textMuted
                            font.pixelSize: 10
                        }
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 4
                        model: root.workingAxes

                        delegate: Rectangle {
                            id: axisRow
                            required property var modelData
                            required property int index

                            width: ListView.view.width
                            height: 58
                            radius: 4
                            color: index === root.selectedAxisIndex
                                   ? Theme.selection
                                   : axisHover.containsMouse ? Theme.hover : "transparent"
                            border.width: 1
                            border.color: index === root.selectedAxisIndex ? Theme.accent : Theme.border
                            Behavior on color { ColorAnimation { duration: Theme.durationFast } }
                            Behavior on border.color { ColorAnimation { duration: Theme.durationFast } }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 9
                                spacing: 2
                                RowLayout {
                                    Layout.fillWidth: true
                                    Label {
                                        text: axisRow.modelData.id + "  " + axisRow.modelData.name
                                        color: Theme.textPrimary
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: axisRow.modelData.simulate ? Language.text("模拟") : Language.text("设备")
                                        color: axisRow.modelData.simulate ? Theme.warning : Theme.success
                                        font.pixelSize: 9
                                        horizontalAlignment: Text.AlignRight
                                    }
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: Language.text("位置 ") + root.positionText(axisRow.modelData.id)
                                    color: Theme.textMuted
                                    font.family: Theme.fontFamilyMono
                                    font.pixelSize: 10
                                }
                            }

                            MouseArea {
                                id: axisHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    root.selectedAxisIndex = axisRow.index
                                    root.revision += 1
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        EditorButton {
                            Layout.fillWidth: true
                            label: Language.text("+ 轴")
                            available: root.motionManager !== null
                            onClicked: root.addAxis()
                        }
                        EditorButton {
                            Layout.fillWidth: true
                            label: Language.text("删除")
                            danger: true
                            available: root.workingAxes.length > 1
                            onClicked: root.removeSelectedAxis()
                        }
                    }

                    EditorButton {
                        Layout.fillWidth: true
                        label: Language.text("当前轴回零")
                        primary: true
                        available: root.motionManager !== null && !root.busy && root.selectedAxisIndex >= 0
                        onClicked: root.homeSelectedAxis()
                    }
                }
            }

            Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.border }

            MotionAxisEditor {
                Layout.fillWidth: true
                Layout.fillHeight: true
                page: root
            }

            Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.border }

            MotionPointPanel {
                Layout.preferredWidth: 390
                Layout.fillHeight: true
                page: root
            }
        }
    }
}
