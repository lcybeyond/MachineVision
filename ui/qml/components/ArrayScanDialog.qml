pragma ComponentBehavior: Bound

import QtQuick
import com.lcy.language
import com.lcy.theme
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: root

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.durationFast
                          easing.type: Easing.OutCubic }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.durationFast
                          easing.type: Easing.InCubic }
    }

    modal: true
    padding: 0
    anchors.centerIn: Overlay.overlay
    width: Math.min(1080, Overlay.overlay ? Overlay.overlay.width - 32 : 1080)
    height: Math.min(720, Overlay.overlay ? Overlay.overlay.height - 32 : 720)
    closePolicy: Popup.CloseOnEscape

    property real startX: 0
    property real startY: 0
    property real startZ: 0
    property real stepX: 10
    property real stepY: 10
    property real stepZ: 10
    property int countX: 5
    property int countY: 1
    property int countZ: 1
    property int settleMs: 150
    property string moveAction: ""
    property string captureAction: "capture(\"camera1\")"
    property string failurePolicy: "continue"
    property string imagePrefix: "capture"

    property string selectedPointId: ""
    property string connectFromId: ""
    property bool connectMode: false
    property bool dirty: false
    property string statusText: "配置 XYZ 参数后生成点位"
    property int revision: 0
    property int pointCounter: 0
    property var sequenceIds: []
    property var pointPositions: []

    signal configAccepted(var config)

    ListModel { id: pointModel }
    ListModel { id: linkModel }

    function markDirty(message) {
        dirty = true
        revision += 1
        statusText = message
    }

    function setFailurePolicy(policy) {
        if (failurePolicy === policy)
            return
        failurePolicy = policy
        markDirty("失败处理已改为：" + (policy === "pause" ? "暂停"
                                        : policy === "stop" ? "停止" : "继续"))
    }

    function numberOrDefault(value, fallback) {
        var number = Number(value)
        return isNaN(number) ? fallback : number
    }

    function integerOrDefault(value, fallback) {
        var number = Math.round(Number(value))
        return isNaN(number) ? fallback : number
    }

    function totalGeneratedPoints() {
        return Math.max(1, countX) * Math.max(1, countY) * Math.max(1, countZ)
    }

    function pointIndexFor(id) {
        for (var i = 0; i < pointModel.count; ++i) {
            if (pointModel.get(i).pointId === id)
                return i
        }
        return -1
    }

    function appendPoint(requestedId, x, y, z) {
        var id = requestedId || ("P" + (pointCounter + 1))
        while (pointIndexFor(id) >= 0) {
            pointCounter += 1
            id = "P" + pointCounter
        }
        pointCounter += 1
        pointModel.append({ pointId: id, px: x, py: y, pz: z })
        return id
    }

    function updatePoint(index, field, value) {
        if (index < 0 || index >= pointModel.count || isNaN(value))
            return
        pointModel.setProperty(index, field, value)
        markDirty("点位坐标已修改")
        rebuildProjection()
    }

    function addPoint() {
        var id = appendPoint("", startX, startY, startZ)
        selectedPointId = id
        markDirty("已添加点位 " + id)
        rebuildSequence()
        rebuildProjection()
    }

    function removeSelectedPoint() {
        var index = pointIndexFor(selectedPointId)
        if (index < 0 || pointModel.count <= 1)
            return
        for (var i = linkModel.count - 1; i >= 0; --i) {
            var link = linkModel.get(i)
            if (link.fromId === selectedPointId || link.toId === selectedPointId)
                linkModel.remove(i)
        }
        pointModel.remove(index)
        selectedPointId = pointModel.count > 0
                          ? pointModel.get(Math.min(index, pointModel.count - 1)).pointId : ""
        connectFromId = ""
        markDirty("已删除点位")
        rebuildSequence()
        rebuildProjection()
    }

    function generatePoints() {
        var total = totalGeneratedPoints()
        if (total > 1000) {
            statusText = "点位总数不能超过 1000，当前为 " + total
            return
        }

        pointModel.clear()
        linkModel.clear()
        pointCounter = 0
        for (var zi = 0; zi < Math.max(1, countZ); ++zi) {
            for (var yi = 0; yi < Math.max(1, countY); ++yi) {
                for (var xi = 0; xi < Math.max(1, countX); ++xi) {
                    appendPoint("", startX + xi * stepX,
                                startY + yi * stepY,
                                startZ + zi * stepZ)
                }
            }
        }
        selectedPointId = pointModel.count > 0 ? pointModel.get(0).pointId : ""
        connectFromId = ""
        automaticOrder()
        markDirty("已生成 " + pointModel.count + " 个点位及默认拍照顺序")
        rebuildProjection()
    }

    function automaticOrder() {
        linkModel.clear()
        for (var i = 0; i < pointModel.count - 1; ++i) {
            linkModel.append({
                fromId: pointModel.get(i).pointId,
                toId: pointModel.get(i + 1).pointId
            })
        }
        markDirty("已按点位列表自动串联拍照顺序")
        rebuildSequence()
    }

    function incomingLinkIndex(pointId) {
        for (var i = 0; i < linkModel.count; ++i) {
            if (linkModel.get(i).toId === pointId)
                return i
        }
        return -1
    }

    function outgoingLinkIndex(pointId) {
        for (var i = 0; i < linkModel.count; ++i) {
            if (linkModel.get(i).fromId === pointId)
                return i
        }
        return -1
    }

    function nextPointId(pointId) {
        var index = outgoingLinkIndex(pointId)
        return index >= 0 ? linkModel.get(index).toId : ""
    }

    function wouldCreateCycle(fromId, toId) {
        var current = toId
        var visited = ({})
        while (current !== "") {
            if (current === fromId)
                return true
            if (visited[current])
                return true
            visited[current] = true
            current = nextPointId(current)
        }
        return false
    }

    function addConnection(fromId, toId) {
        if (fromId === "" || toId === "" || fromId === toId)
            return false
        if (pointIndexFor(fromId) < 0 || pointIndexFor(toId) < 0)
            return false
        if (wouldCreateCycle(fromId, toId)) {
            statusText = "这条连线会形成循环，已取消"
            return false
        }

        var outgoing = outgoingLinkIndex(fromId)
        if (outgoing >= 0)
            linkModel.remove(outgoing)
        var incoming = incomingLinkIndex(toId)
        if (incoming >= 0)
            linkModel.remove(incoming)
        linkModel.append({ fromId: fromId, toId: toId })
        markDirty("已连接 " + fromId + " → " + toId)
        rebuildSequence()
        return true
    }

    function clearConnections() {
        linkModel.clear()
        connectFromId = ""
        markDirty("已清空拍照顺序连线")
        rebuildSequence()
    }

    function rebuildSequence() {
        var result = []
        if (pointModel.count === 0 || linkModel.count === 0) {
            sequenceIds = result
            return
        }

        var startId = ""
        for (var i = 0; i < pointModel.count; ++i) {
            var id = pointModel.get(i).pointId
            if (incomingLinkIndex(id) < 0 && outgoingLinkIndex(id) >= 0) {
                startId = id
                break
            }
        }
        if (startId === "" && pointModel.count > 0)
            startId = pointModel.get(0).pointId

        var visited = ({})
        var current = startId
        while (current !== "" && !visited[current]) {
            visited[current] = true
            result.push(current)
            current = nextPointId(current)
        }
        sequenceIds = result
    }

    function sequenceNumberFor(pointId) {
        var index = sequenceIds.indexOf(pointId)
        return index >= 0 ? index + 1 : 0
    }

    // 连线在拍照顺序里的步号：等于其来源点的顺序号；不在主链路上返回 0
    function linkStepNumber(linkIndex) {
        if (linkIndex < 0 || linkIndex >= linkModel.count)
            return 0
        return sequenceNumberFor(linkModel.get(linkIndex).fromId)
    }

    function selectPoint(pointId) {
        selectedPointId = pointId
        revision += 1
        if (!connectMode)
            return
        if (connectFromId === "") {
            connectFromId = pointId
            statusText = "从 " + pointId + " 开始连接，点击下一个点"
            return
        }
        if (connectFromId === pointId) {
            connectFromId = ""
            statusText = "已取消当前连线起点"
            return
        }
        var source = connectFromId
        if (addConnection(source, pointId))
            connectFromId = pointId
    }

    function toggleConnectMode() {
        connectMode = !connectMode
        connectFromId = ""
        statusText = connectMode ? "依次点击两个点，建立有向拍照连线" : "已退出连线模式"
        revision += 1
    }

    function rebuildProjection() {
        if (graphCanvas.width <= 0 || graphCanvas.height <= 0 || pointModel.count === 0) {
            pointPositions = []
            return
        }

        var minX = Infinity, maxX = -Infinity
        var minY = Infinity, maxY = -Infinity
        var minZ = Infinity, maxZ = -Infinity
        for (var i = 0; i < pointModel.count; ++i) {
            var point = pointModel.get(i)
            minX = Math.min(minX, point.px); maxX = Math.max(maxX, point.px)
            minY = Math.min(minY, point.py); maxY = Math.max(maxY, point.py)
            minZ = Math.min(minZ, point.pz); maxZ = Math.max(maxZ, point.pz)
        }

        var spanX = maxX - minX
        var spanY = maxY - minY
        var spanZ = maxZ - minZ
        var usableWidth = Math.max(80, graphCanvas.width - 90)
        var usableHeight = Math.max(80, graphCanvas.height - 80)
        var scale = 1
        if (spanX > 0 || spanY > 0) {
            scale = Math.min(spanX > 0 ? usableWidth / spanX : Infinity,
                             spanY > 0 ? usableHeight / spanY : Infinity)
        } else if (spanZ > 0) {
            scale = usableWidth / (spanZ * 0.45)
        }
        if (!isFinite(scale) || scale <= 0)
            scale = 1

        var projectedWidth = spanX * scale + spanZ * scale * 0.45
        var projectedHeight = spanY * scale + spanZ * scale * 0.28
        var fit = Math.min(projectedWidth > 0 ? usableWidth / projectedWidth : 1,
                           projectedHeight > 0 ? usableHeight / projectedHeight : 1, 1)
        scale *= Math.max(0.05, fit)
        var zScale = scale * 0.45
        var centerX = (minX + maxX) / 2
        var centerY = (minY + maxY) / 2
        var centerZ = (minZ + maxZ) / 2
        var positions = []
        for (var j = 0; j < pointModel.count; ++j) {
            var item = pointModel.get(j)
            positions.push({
                x: graphCanvas.width / 2 + (item.px - centerX) * scale
                   + (item.pz - centerZ) * zScale,
                y: graphCanvas.height / 2 - (item.py - centerY) * scale
                   - (item.pz - centerZ) * zScale * 0.62
            })
        }
        pointPositions = positions
    }

    function openWith(config) {
        config = config || {}
        startX = numberOrDefault(config.startX, 0)
        startY = numberOrDefault(config.startY, 0)
        startZ = numberOrDefault(config.startZ, 0)
        stepX = numberOrDefault(config.stepX, numberOrDefault(config.pitchX, 10))
        stepY = numberOrDefault(config.stepY, numberOrDefault(config.pitchY, 10))
        stepZ = numberOrDefault(config.stepZ, 10)
        countX = Math.max(1, integerOrDefault(config.countX, integerOrDefault(config.columns, 5)))
        countY = Math.max(1, integerOrDefault(config.countY, integerOrDefault(config.rows, 1)))
        countZ = Math.max(1, integerOrDefault(config.countZ, 1))
        settleMs = Math.max(0, integerOrDefault(config.settleMs, 150))
        moveAction = config.moveAction || config.onMove || ""
        captureAction = config.captureAction || "capture(\"camera1\")"
        failurePolicy = config.failurePolicy || "continue"
        imagePrefix = config.imagePrefix || "capture"

        pointModel.clear()
        linkModel.clear()
        pointCounter = 0
        var sourcePoints = config.points || []
        for (var i = 0; i < sourcePoints.length; ++i) {
            var point = sourcePoints[i]
            appendPoint(point.id || point.pointId || "",
                        numberOrDefault(point.x !== undefined ? point.x : point.px, 0),
                        numberOrDefault(point.y !== undefined ? point.y : point.py, 0),
                        numberOrDefault(point.z !== undefined ? point.z : point.pz, 0))
        }
        if (pointModel.count === 0)
            generatePoints()

        var hasExplicitLinks = Object.prototype.hasOwnProperty.call(config, "links")
        var sourceLinks = hasExplicitLinks ? (config.links || []) : []
        for (var j = 0; j < sourceLinks.length; ++j) {
            var link = sourceLinks[j]
            var fromId = link.from || link.fromId || ""
            var toId = link.to || link.toId || ""
            if (pointIndexFor(fromId) >= 0 && pointIndexFor(toId) >= 0)
                linkModel.append({ fromId: fromId, toId: toId })
        }
        // 显式回填输入框：text 绑定会被用户输入销毁，重新打开时必须主动刷新
        xStartField.text = String(startX)
        xStepField.text = String(stepX)
        yStartField.text = String(startY)
        yStepField.text = String(stepY)
        zStartField.text = String(startZ)
        zStepField.text = String(stepZ)
        moveActionField.text = moveAction
        captureActionField.text = captureAction
        imagePrefixField.text = imagePrefix

        if (!hasExplicitLinks)
            automaticOrder()

        selectedPointId = pointModel.count > 0 ? pointModel.get(0).pointId : ""
        connectFromId = ""
        connectMode = false
        dirty = false
        statusText = "已载入 " + pointModel.count + " 个点位"
        revision += 1
        rebuildSequence()
        open()
        rebuildProjection()
    }

    function exportConfig() {
        var points = []
        for (var i = 0; i < pointModel.count; ++i) {
            var point = pointModel.get(i)
            points.push({ id: point.pointId, x: point.px, y: point.py, z: point.pz })
        }
        var links = []
        for (var j = 0; j < linkModel.count; ++j) {
            var link = linkModel.get(j)
            links.push({ from: link.fromId, to: link.toId })
        }
        return {
            enabled: true,
            startX: startX,
            startY: startY,
            startZ: startZ,
            stepX: stepX,
            stepY: stepY,
            stepZ: stepZ,
            countX: countX,
            countY: countY,
            countZ: countZ,
            settleMs: settleMs,
            moveAction: moveAction,
            captureAction: captureAction,
            failurePolicy: failurePolicy,
            imagePrefix: imagePrefix,
            points: points,
            links: links
        }
    }

    component ActionButton: FluentActionButton {
    }

    component FieldLabel: FluentFieldLabel {
    }

    component NumberField: FluentTextField {
        Layout.fillWidth: true
        Layout.preferredHeight: 28
        font.family: Theme.fontFamilyMono
        font.pixelSize: 10
        horizontalAlignment: TextInput.AlignHCenter
    }

    component CountField: FluentSpinBox {
        Layout.preferredWidth: 82
        Layout.preferredHeight: 28
        from: 1
        to: 50
        compact: true
        font.pixelSize: 10
    }

    background: Rectangle {
        color: Theme.panel
        radius: Theme.radiusXLarge
        border.color: Theme.borderStrong
        border.width: 1
    }

    contentItem: Item {
        implicitWidth: 1000
        implicitHeight: 660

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
                    anchors.rightMargin: 12

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Label {
                            text: Language.text("XYZ 阵列点位与拍照顺序")
                            color: Theme.textPrimary
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                        Label {
                            text: Language.status(root.statusText)
                            color: root.dirty ? Theme.warning : Theme.textMuted
                            font.pixelSize: 10
                            elide: Text.ElideRight
                        }
                    }

                    ActionButton {
                        label: Language.text("关闭")
                        onClicked: root.close()
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: 12
                Layout.rightMargin: 12
                Layout.topMargin: 10
                Layout.bottomMargin: 8
                spacing: 10

                ColumnLayout {
                    Layout.preferredWidth: 420
                    Layout.fillHeight: true
                    spacing: 8

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: axisGrid.implicitHeight + 22
                        color: Theme.panel
                        radius: Theme.radiusLarge
                        border.color: Theme.border
                        border.width: 1

                        GridLayout {
                            id: axisGrid
                            anchors.fill: parent
                            anchors.margins: 11
                            columns: 4
                            columnSpacing: 7
                            rowSpacing: 6

                            FieldLabel { text: Language.text("轴") }
                            FieldLabel { text: Language.text("起点 (mm)") }
                            FieldLabel { text: Language.text("每步 (mm)") }
                            FieldLabel { text: Language.text("点数") }

                            Label { text: "X"; color: Theme.success; font.weight: Font.DemiBold; font.pixelSize: 11 }
                            NumberField {
                                id: xStartField
                                objectName: "arrayStartXField"
                                // text 不再绑定 root：绑定会被用户输入销毁，刷新交给 openWith()
                                onEditingFinished: {
                                    if (text.trim() === "") {
                                        text = String(root.startX)
                                        return
                                    }
                                    var value = Number(text)
                                    if (!isNaN(value)) {
                                        root.startX = value
                                        root.dirty = true
                                        root.revision += 1
                                    } else {
                                        text = String(root.startX)
                                    }
                                }
                            }
                            NumberField {
                                id: xStepField
                                objectName: "arrayStepXField"
                                // text 不再绑定 root：绑定会被用户输入销毁，刷新交给 openWith()
                                onEditingFinished: {
                                    if (text.trim() === "") {
                                        text = String(root.stepX)
                                        return
                                    }
                                    var value = Number(text)
                                    if (!isNaN(value)) {
                                        root.stepX = value
                                        root.dirty = true
                                        root.revision += 1
                                    } else {
                                        text = String(root.stepX)
                                    }
                                }
                            }
                            CountField {
                                value: root.countX
                                onValueModified: {
                                    root.countX = value
                                    root.dirty = true
                                    root.revision += 1
                                }
                            }

                            Label { text: "Y"; color: Theme.accent; font.weight: Font.DemiBold; font.pixelSize: 11 }
                            NumberField {
                                id: yStartField
                                objectName: "arrayStartYField"
                                // text 不再绑定 root：绑定会被用户输入销毁，刷新交给 openWith()
                                onEditingFinished: {
                                    if (text.trim() === "") {
                                        text = String(root.startY)
                                        return
                                    }
                                    var value = Number(text)
                                    if (!isNaN(value)) {
                                        root.startY = value
                                        root.dirty = true
                                        root.revision += 1
                                    } else {
                                        text = String(root.startY)
                                    }
                                }
                            }
                            NumberField {
                                id: yStepField
                                objectName: "arrayStepYField"
                                // text 不再绑定 root：绑定会被用户输入销毁，刷新交给 openWith()
                                onEditingFinished: {
                                    if (text.trim() === "") {
                                        text = String(root.stepY)
                                        return
                                    }
                                    var value = Number(text)
                                    if (!isNaN(value)) {
                                        root.stepY = value
                                        root.dirty = true
                                        root.revision += 1
                                    } else {
                                        text = String(root.stepY)
                                    }
                                }
                            }
                            CountField {
                                value: root.countY
                                onValueModified: {
                                    root.countY = value
                                    root.dirty = true
                                    root.revision += 1
                                }
                            }

                            Label { text: "Z"; color: Theme.warning; font.weight: Font.DemiBold; font.pixelSize: 11 }
                            NumberField {
                                id: zStartField
                                objectName: "arrayStartZField"
                                // text 不再绑定 root：绑定会被用户输入销毁，刷新交给 openWith()
                                onEditingFinished: {
                                    if (text.trim() === "") {
                                        text = String(root.startZ)
                                        return
                                    }
                                    var value = Number(text)
                                    if (!isNaN(value)) {
                                        root.startZ = value
                                        root.dirty = true
                                        root.revision += 1
                                    } else {
                                        text = String(root.startZ)
                                    }
                                }
                            }
                            NumberField {
                                id: zStepField
                                objectName: "arrayStepZField"
                                // text 不再绑定 root：绑定会被用户输入销毁，刷新交给 openWith()
                                onEditingFinished: {
                                    if (text.trim() === "") {
                                        text = String(root.stepZ)
                                        return
                                    }
                                    var value = Number(text)
                                    if (!isNaN(value)) {
                                        root.stepZ = value
                                        root.dirty = true
                                        root.revision += 1
                                    } else {
                                        text = String(root.stepZ)
                                    }
                                }
                            }
                            CountField {
                                value: root.countZ
                                onValueModified: {
                                    root.countZ = value
                                    root.dirty = true
                                    root.revision += 1
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            text: Language.text("预计 ") + root.totalGeneratedPoints() + Language.text(" 点（点数包含起点）")
                            color: root.totalGeneratedPoints() > 1000 ? Theme.danger : Theme.textMuted
                            font.pixelSize: 10
                        }
                        ActionButton {
                            label: Language.text("生成点位")
                            primary: true
                            onClicked: root.generatePoints()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            text: Language.text("点位列表 · ") + pointModel.count + Language.text(" 点")
                            color: Theme.textPrimary
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }
                        ActionButton {
                            label: Language.text("+ 点")
                            onClicked: root.addPoint()
                        }
                        ActionButton {
                            label: Language.text("删除")
                            danger: true
                            onClicked: root.removeSelectedPoint()
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        color: Theme.canvas
                        radius: 5
                        border.color: Theme.border
                        border.width: 1
                        clip: true

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 6
                            spacing: 4

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 5
                                Label { text: Language.text("顺序"); Layout.preferredWidth: 30; color: Theme.textMuted; font.pixelSize: 9 }
                                Label { text: Language.text("点"); Layout.preferredWidth: 38; color: Theme.textMuted; font.pixelSize: 9 }
                                Label { text: "X"; Layout.fillWidth: true; color: Theme.success; font.pixelSize: 9 }
                                Label { text: "Y"; Layout.fillWidth: true; color: Theme.accent; font.pixelSize: 9 }
                                Label { text: "Z"; Layout.fillWidth: true; color: Theme.warning; font.pixelSize: 9 }
                            }

                            ListView {
                                id: pointList
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                spacing: 3
                                model: pointModel

                                delegate: Rectangle {
                                    id: pointRow
                                    required property string pointId
                                    required property int index
                                    required property real px
                                    required property real py
                                    required property real pz
                                    width: ListView.view.width
                                    height: 32
                                    radius: Theme.radius
                                    color: pointRow.pointId === root.selectedPointId ? Theme.accentSoft
                                         : (pointHover.containsMouse ? Theme.panel : "transparent")
                                    border.color: pointRow.pointId === root.selectedPointId ? Theme.accent : "transparent"
                                    border.width: 1

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 5
                                        anchors.rightMargin: 5
                                        spacing: 5

                                        Label {
                                            Layout.preferredWidth: 30
                                            text: root.sequenceNumberFor(pointRow.pointId) > 0
                                                  ? root.sequenceNumberFor(pointRow.pointId) : "-"
                                            color: root.sequenceNumberFor(pointRow.pointId) > 0 ? Theme.success : Theme.textMuted
                                            font.pixelSize: 9
                                            horizontalAlignment: Text.AlignHCenter
                                        }
                                        Label {
                                            Layout.preferredWidth: 38
                                            text: pointRow.pointId
                                            color: Theme.textSecondary
                                            font.family: Theme.fontFamilyMono
                                            font.pixelSize: 9
                                        }
                                        NumberField {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 52
                                            Layout.preferredHeight: 24
                                            text: pointRow.px
                                            onEditingFinished: root.updatePoint(pointRow.index, "px", Number(text))
                                        }
                                        NumberField {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 52
                                            Layout.preferredHeight: 24
                                            text: pointRow.py
                                            onEditingFinished: root.updatePoint(pointRow.index, "py", Number(text))
                                        }
                                        NumberField {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 52
                                            Layout.preferredHeight: 24
                                            text: pointRow.pz
                                            onEditingFinished: root.updatePoint(pointRow.index, "pz", Number(text))
                                        }
                                    }

                                    MouseArea {
                                        id: pointHover
                                        anchors.fill: parent
                                        acceptedButtons: Qt.LeftButton
                                        hoverEnabled: true
                                        z: -1
                                        onClicked: root.selectPoint(pointRow.pointId)
                                    }
                                }
                            }
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Label {
                            Layout.fillWidth: true
                            text: Language.text("连线即拍照顺序 · ") + root.sequenceIds.length + Language.text(" 个有序点")
                            color: Theme.textPrimary
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }
                        ActionButton {
                            label: root.connectMode ? Language.text("结束连线") : Language.text("手动连线")
                            selected: root.connectMode
                            onClicked: root.toggleConnectMode()
                        }
                        ActionButton {
                            label: Language.text("自动顺序")
                            onClicked: root.automaticOrder()
                        }
                        ActionButton {
                            label: Language.text("清空线")
                            danger: true
                            onClicked: root.clearConnections()
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: Theme.radiusLarge
                        color: Theme.editor
                        border.color: root.connectMode ? Theme.warning : Theme.border
                        border.width: 1
                        clip: true

                        Item {
                            id: graphCanvas
                            anchors.fill: parent
                            anchors.margins: 8

                            onWidthChanged: root.rebuildProjection()
                            onHeightChanged: root.rebuildProjection()

                            Canvas {
                                id: linkCanvas
                                anchors.fill: parent

                                property int graphRevision: root.revision
                                property var positions: root.pointPositions
                                onGraphRevisionChanged: requestPaint()
                                onPositionsChanged: requestPaint()
                                onWidthChanged: requestPaint()
                                onHeightChanged: requestPaint()

                                onPaint: {
                                    var ctx = getContext("2d")
                                    ctx.clearRect(0, 0, width, height)

                                    ctx.strokeStyle = Theme.surface
                                    ctx.lineWidth = 1
                                    for (var gx = 0; gx < width; gx += 42) {
                                        ctx.beginPath(); ctx.moveTo(gx, 0); ctx.lineTo(gx, height); ctx.stroke()
                                    }
                                    for (var gy = 0; gy < height; gy += 42) {
                                        ctx.beginPath(); ctx.moveTo(0, gy); ctx.lineTo(width, gy); ctx.stroke()
                                    }

                                    for (var i = 0; i < linkModel.count; ++i) {
                                        var link = linkModel.get(i)
                                        var fromIndex = root.pointIndexFor(link.fromId)
                                        var toIndex = root.pointIndexFor(link.toId)
                                        if (fromIndex < 0 || toIndex < 0
                                                || !root.pointPositions[fromIndex]
                                                || !root.pointPositions[toIndex])
                                            continue
                                        var fromPoint = root.pointPositions[fromIndex]
                                        var toPoint = root.pointPositions[toIndex]
                                        ctx.strokeStyle = Theme.warning
                                        ctx.fillStyle = Theme.warning
                                        ctx.lineWidth = 1.5
                                        ctx.beginPath()
                                        ctx.moveTo(fromPoint.x, fromPoint.y)
                                        ctx.lineTo(toPoint.x, toPoint.y)
                                        ctx.stroke()

                                        var angle = Math.atan2(toPoint.y - fromPoint.y,
                                                               toPoint.x - fromPoint.x)
                                        var arrowSize = 7
                                        ctx.beginPath()
                                        ctx.moveTo(toPoint.x, toPoint.y)
                                        ctx.lineTo(toPoint.x - arrowSize * Math.cos(angle - Math.PI / 6),
                                                   toPoint.y - arrowSize * Math.sin(angle - Math.PI / 6))
                                        ctx.lineTo(toPoint.x - arrowSize * Math.cos(angle + Math.PI / 6),
                                                   toPoint.y - arrowSize * Math.sin(angle + Math.PI / 6))
                                        ctx.closePath()
                                        ctx.fill()

                                        // 编号统一用执行顺序号（与点位列表左侧列一致），
                                        // 而不是连线插入顺序，避免两套编号对不上
                                        var step = root.linkStepNumber(i)
                                        if (step > 0) {
                                            ctx.font = "9px sans-serif"
                                            ctx.fillText(String(step),
                                                         (fromPoint.x + toPoint.x) / 2 + 4,
                                                         (fromPoint.y + toPoint.y) / 2 - 4)
                                        }
                                    }
                                }
                            }

                            Repeater {
                                model: pointModel

                                delegate: Rectangle {
                                    id: graphPoint
                                    required property int index
                                    required property string pointId
                                    width: 22
                                    height: 22
                                    radius: 11
                                    x: {
                                        root.revision
                                        var position = root.pointPositions[graphPoint.index]
                                        return position ? position.x - width / 2 : -100
                                    }
                                    y: {
                                        root.revision
                                        var position = root.pointPositions[graphPoint.index]
                                        return position ? position.y - height / 2 : -100
                                    }
                                    z: 2
                                    // 三种状态：连线起点 / 选中 / 普通，各有区分
                                    color: graphPoint.pointId === root.connectFromId ? Theme.warningSoft
                                         : graphPoint.pointId === root.selectedPointId ? Theme.accentSoft
                                         : Theme.surface
                                    border.width: graphPoint.pointId === root.selectedPointId
                                                  || graphPoint.pointId === root.connectFromId ? 2 : 1
                                    border.color: graphPoint.pointId === root.connectFromId ? Theme.warning
                                                  : graphPoint.pointId === root.selectedPointId ? Theme.accent
                                                  : Theme.border

                                    Label {
                                        anchors.centerIn: parent
                                        text: root.sequenceNumberFor(graphPoint.pointId) > 0
                                              ? root.sequenceNumberFor(graphPoint.pointId) : ""
                                        color: Theme.accentHover
                                        font.pixelSize: 8
                                        font.weight: Font.DemiBold
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.selectPoint(graphPoint.pointId)
                                    }
                                }
                            }

                            Label {
                                anchors.centerIn: parent
                                visible: pointModel.count === 0
                                text: Language.text("生成点位后在这里设置拍照顺序")
                                color: Theme.textMuted
                                font.pixelSize: 11
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 86
                        color: Theme.panel
                        radius: 5
                        border.color: Theme.border
                        border.width: 1

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 7

                                FieldLabel { text: Language.text("移动动作") }
                                NumberField {
                                    Layout.fillWidth: true
                                    id: moveActionField
                                objectName: "arrayMoveActionField"
                                    placeholderText: Language.text("留空跳过")
                                    onEditingFinished: {
                                        root.moveAction = text
                                        root.dirty = true
                                        root.revision += 1
                                    }
                                }
                                FieldLabel { text: Language.text("拍照动作") }
                                NumberField {
                                    Layout.fillWidth: true
                                    id: captureActionField
                                objectName: "arrayCaptureActionField"
                                    onEditingFinished: {
                                        root.captureAction = text
                                        root.dirty = true
                                        root.revision += 1
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 7

                                FieldLabel { text: Language.text("稳定等待") }
                                CountField {
                                    Layout.preferredWidth: 76
                                    from: 0
                                    to: 60000
                                    stepSize: 10
                                    value: root.settleMs
                                    onValueModified: {
                                        root.settleMs = value
                                        root.dirty = true
                                        root.revision += 1
                                    }
                                }

                                FieldLabel { text: Language.text("失败处理") }
                                RowLayout {
                                    spacing: 3
                                    ActionButton {
                                        label: Language.text("继续")
                                        selected: root.failurePolicy === "continue"
                                        onClicked: root.setFailurePolicy("continue")
                                    }
                                    ActionButton {
                                        label: Language.text("暂停")
                                        selected: root.failurePolicy === "pause"
                                        onClicked: root.setFailurePolicy("pause")
                                    }
                                    ActionButton {
                                        label: Language.text("停止")
                                        selected: root.failurePolicy === "stop"
                                        onClicked: root.setFailurePolicy("stop")
                                    }
                                }

                                Item { Layout.fillWidth: true }
                                FieldLabel { text: Language.text("图片前缀") }
                                NumberField {
                                    Layout.preferredWidth: 100
                                    id: imagePrefixField
                                objectName: "arrayImagePrefixField"
                                    onEditingFinished: {
                                        root.imagePrefix = text
                                        root.dirty = true
                                        root.revision += 1
                                    }
                                }
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: root.connectMode
                              ? Language.text("连线模式：点击起点，再点击终点；之后会自动把终点作为新的起点。")
                              : Language.text("箭头编号即列表序号（第 N 步）；修改坐标不会改变拍照顺序。")
                        color: root.connectMode ? Theme.warning : Theme.textMuted
                        font.pixelSize: 9
                        elide: Text.ElideRight
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 50
                color: Theme.surface

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14

                    Label {
                        Layout.fillWidth: true
                        text: Language.text("点为实际 XYZ 坐标（mm），连线决定拍照先后顺序")
                        color: Theme.textMuted
                        font.pixelSize: 9
                    }
                    ActionButton {
                        label: Language.text("取消")
                        onClicked: root.close()
                    }
                    ActionButton {
                        label: Language.text("应用阵列")
                        primary: true
                        onClicked: {
                            if (root.captureAction.trim() === "") {
                                root.statusText = "拍照动作不能为空"
                                return
                            }
                            root.configAccepted(root.exportConfig())
                            root.close()
                        }
                    }
                }
            }
        }
    }
}
