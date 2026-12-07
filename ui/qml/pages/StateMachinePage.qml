pragma ComponentBehavior: Bound

import QtQuick
import com.lcy.language
import com.lcy.theme
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.algorithmManager
import com.lcy.executionManager
import "../components"
import "../panels"
import "../logic/StateMachineDocuments.js" as Docs
import "../logic/StateGraphRouting.js" as GraphRouting

Item {
    id: root

    property string machineName: "主流程"
    property string initialId: "idle"
    property string selectedStateId: "idle"
    property string selectedTransitionId: ""
    property string activeStateId: "idle"
    property var activeStateIds: []
    property string eventInput: "start"
    // 事件调试历史（最近 20 条）：操作员/调试时能看到事件是否被接受
    property var eventHistory: []
    property string statusText: "就绪"
    property bool connectMode: false
    property string connectFromId: ""
    property bool dirty: false
    // 最近一次校验结果：[{text, blocking}]
    property var validationIssues: []
    property int revision: 0
    property var executionController: null
    property var stateMachineRunner: null
    property var ioRouter: null
    // 当前物料的检测项结果（脚本 addInspectionItem 写入运行页）
    property var inspectionStore: null
    property var connectionManager: null
    property var motionManager: null
    property var ioBindings: []
    // 状态驱动 IO 输出映射：进入状态写激活值，离开写复位值
    property var ioOutputs: []
    property string motionActionType: "movePoint"
    property string motionAxisId: "X"
    property string motionPointId: ""
    // 指定轴移动：axisId -> {selected, target}
    property var motionAxisSelections: ({})
    property string motionTargetField: "entry"
    property bool motionAppend: true
    // 拖动节点时对齐参考线（-1 表示不显示）
    property real snapGuideX: -1
    property real snapGuideY: -1
    // 上一次运行保存下来的状态（用于断电/崩溃后由操作员确认恢复）
    property string recoverStateId: ""
    property string recoverStateTitle: ""
    property bool recoverScanActive: false
    property int recoverScanIndex: 0
    property var recoverScanResults: []
    property var recoverActiveLeaves: []
    property string recoverScanPhase: ""
    // 流程版本管理：保存时自动备份，允许回滚
    property var versionEntries: []
    property int motionRevision: 0

    ListModel { id: stateModel }
    ListModel { id: transitionModel }

    // 右栏面板通过这两个引用访问模型（id 本身不能跨组件访问）
    readonly property var stateModelRef: stateModel
    readonly property var transitionModelRef: transitionModel

    component EditorButton: FluentActionButton {
    }

    // 迁移连线的正交路径（画布绘制与拖动共用；纯计算，测试可直接调用）
    function transitionRoute(index) {
        if (index < 0 || index >= transitionModel.count)
            return null
        var transition = transitionModel.get(index)
        var fromIndex = stateIndexFor(transition.fromState)
        var toIndex = stateIndexFor(transition.toState)
        if (fromIndex < 0 || toIndex < 0)
            return null
        var fromState = stateModel.get(fromIndex)
        var toState = stateModel.get(toIndex)
        return GraphRouting.orthogonalPoints(fromState.nodeX, fromState.nodeY,
                                             toState.nodeX, toState.nodeY,
                                             Number(transition.routeOffset || 0))
    }

    function transitionRouteOffset(index) {
        if (index < 0 || index >= transitionModel.count)
            return 0
        return Number(transitionModel.get(index).routeOffset || 0)
    }

    // 拖动连线中间段：只更新偏移量，不动状态坐标
    function setTransitionRouteOffset(index, offset) {
        if (index < 0 || index >= transitionModel.count)
            return
        transitionModel.setProperty(index, "routeOffset", Number(offset))
        dirty = true
        revision += 1
    }

    function resetTransitionRoute(index) {
        if (index < 0 || index >= transitionModel.count)
            return
        transitionModel.setProperty(index, "routeOffset", 0)
        markDirty("已恢复连线默认路径")
    }

    function stateIndexFor(id) {
        for (var i = 0; i < stateModel.count; ++i) {
            if (stateModel.get(i).stateId === id)
                return i
        }
        return -1
    }

    function transitionIndexFor(id) {
        for (var i = 0; i < transitionModel.count; ++i) {
            if (transitionModel.get(i).transitionId === id)
                return i
        }
        return -1
    }

    function stateTitleFor(id) {
        if (id === "*")
            return Language.text("任意状态")
        var index = stateIndexFor(id)
        return index >= 0 ? stateModel.get(index).title : id
    }

    function resolveStateId(value) {
        if (stateIndexFor(value) >= 0)
            return value
        for (var i = 0; i < stateModel.count; ++i) {
            if (stateModel.get(i).title === value)
                return stateModel.get(i).stateId
        }
        return ""
    }

    function machinePath() {
        return FileConfig.stateMachineDir() + "/main.json"
    }

    // 执行控制器模式：2=Pausing，3=Paused（与 ExecutionController::Mode 对应）
    readonly property bool executionPaused: executionController
                                            && (executionController.mode === 2
                                                || executionController.mode === 3)

    function resumeExecution() {
        if (!executionController)
            return false
        if (executionController.resumeBlocked) {
            resumeAlertsDialog.open()
            return false
        }
        root.executionController.requestResume()
        statusText = "流程已恢复执行"
        return true
    }

    function togglePause() {
        if (!executionController)
            return
        if (executionPaused) {
            resumeExecution()
        } else {
            executionController.requestPause("操作员停止")
            statusText = "流程已停止，按「运行」继续"
        }
    }

    function runtimeSnapshotPath() {
        return FileConfig.stateMachineDir() + "/runtime.json"
    }

    // 每次状态变化时保存运行时快照；只保存状态 id，不自动恢复
    function saveRuntimeSnapshot() {
        if (!stateMachineRunner || !stateMachineRunner.loaded)
            return
        if (!stateMachineRunner.running && !stateMachineRunner.faulted)
            return
        if (stateMachineRunner.currentState === root.initialId
                && !stateMachineRunner.arrayScanActive) {
            if (FileConfig.readFile(runtimeSnapshotPath()) !== "")
                FileConfig.deleteFile(runtimeSnapshotPath())
            return
        }
        var snapshot = {
            machineName: root.machineName,
            stateId: stateMachineRunner.currentState,
            faulted: stateMachineRunner.faulted,
            scanActive: stateMachineRunner.arrayScanActive,
            scanIndex: stateMachineRunner.currentPointIndex,
            scanPhase: stateMachineRunner.scanPhase,
            scanResults: stateMachineRunner.scanResults,
            activeLeafStates: stateMachineRunner.activeLeafStates,
            savedAt: new Date().toISOString()
        }
        FileConfig.writeFile(runtimeSnapshotPath(), JSON.stringify(snapshot))
    }

    function loadRuntimeSnapshot() {
        var text = FileConfig.readFile(runtimeSnapshotPath())
        if (text === "")
            return
        var snapshot = null
        try { snapshot = JSON.parse(text) } catch (error) { return }
        if (!snapshot || snapshot.stateId === undefined)
            return
        if (String(snapshot.machineName || "") !== root.machineName)
            return
        if (stateIndexFor(snapshot.stateId) < 0)
            return
        if (String(snapshot.stateId) === root.initialId)
            return
        recoverStateId = String(snapshot.stateId)
        recoverStateTitle = stateTitleFor(recoverStateId)
        recoverScanActive = snapshot.scanActive === true
        recoverScanIndex = Number(snapshot.scanIndex || 0)
        recoverScanResults = snapshot.scanResults || []
        recoverActiveLeaves = snapshot.activeLeafStates || []
        recoverScanPhase = String(snapshot.scanPhase || "")
    }

    function clearRuntimeSnapshot() {
        recoverStateId = ""
        recoverStateTitle = ""
        recoverScanActive = false
        recoverScanIndex = 0
        recoverScanResults = []
        recoverActiveLeaves = []
        recoverScanPhase = ""
        if (FileConfig.readFile(runtimeSnapshotPath()) !== "")
            FileConfig.deleteFile(runtimeSnapshotPath())
    }

    function recoverLastState() {
        if (!stateMachineRunner || recoverStateId === "")
            return false
        if (stateMachineRunner.faulted)
            stateMachineRunner.acknowledgeFault()
        if (!synchronizeRunner())
            return false
        if (root.inspectionStore)
            root.inspectionStore.clear()
        var recovered = false
        if (recoverActiveLeaves.length > 0) {
            recovered = stateMachineRunner.startFromActiveLeaves(
                        recoverActiveLeaves, recoverScanIndex, recoverScanResults,
                        recoverScanPhase)
        } else if (recoverScanActive && recoverScanIndex > 0) {
            recovered = stateMachineRunner.startFromStateWithScan(
                        recoverStateId, recoverScanIndex, recoverScanResults)
        } else {
            recovered = stateMachineRunner.startFromState(recoverStateId)
        }
        if (!recovered) {
            statusText = "恢复失败：" + stateMachineRunner.lastError
            return false
        }
        root.refreshOutputsForActiveStates()
        statusText = recoverScanActive && recoverScanIndex > 0
                ? "已从阵列点位 " + (recoverScanIndex + 1) + " 恢复：" + recoverStateTitle
                : "已从状态恢复：" + recoverStateTitle
        recoverStateId = ""
        recoverStateTitle = ""
        recoverScanActive = false
        recoverScanIndex = 0
        recoverScanResults = []
        recoverActiveLeaves = []
        recoverScanPhase = ""
        return true
    }

    function markDirty(message) {
        dirty = true
        revision += 1
        statusText = message
    }

    function selectState(id) {
        if (connectMode) {
            if (connectFromId === "") {
                connectFromId = id
                statusText = "选择目标状态：" + stateTitleFor(id) + " → ?"
                revision += 1
                return
            }
            if (connectFromId === id) {
                connectMode = false
                connectFromId = ""
                statusText = "已取消连线"
                revision += 1
                return
            }
            var source = connectFromId
            connectMode = false
            connectFromId = ""
            addTransition(source, id, "event")
            return
        }

        selectedStateId = id
        selectedTransitionId = ""
        revision += 1
    }

    function addState() {
        var number = stateModel.count + 1
        var id = "state" + number
        while (stateIndexFor(id) >= 0) {
            number += 1
            id = "state" + number
        }
        var x = 70
        var y = 80
        var candidates = [
            { x: 70, y: 80 }, { x: 360, y: 80 }, { x: 650, y: 80 },
            { x: 70, y: 280 }, { x: 360, y: 280 }, { x: 650, y: 280 },
            { x: 70, y: 480 }, { x: 360, y: 480 }, { x: 650, y: 480 }
        ]
        for (var candidateIndex = 0; candidateIndex < candidates.length; ++candidateIndex) {
            var candidate = candidates[candidateIndex]
            var occupied = false
            for (var stateIndex = 0; stateIndex < stateModel.count; ++stateIndex) {
                var existing = stateModel.get(stateIndex)
                if (Math.abs(existing.nodeX - candidate.x) < 220
                        && Math.abs(existing.nodeY - candidate.y) < 130) {
                    occupied = true
                    break
                }
            }
            if (!occupied) {
                x = candidate.x
                y = candidate.y
                break
            }
        }
        stateModel.append({
            stateId: id,
            title: "状态 " + number,
            nodeX: x,
            nodeY: y,
            entryAction: "",
            exitAction: "",
            parentId: "",
            initialChildId: "",
            parallel: false,
            timeoutMs: 0,
            timeoutEvent: "",
            arrayEnabled: false,
            arrayStartX: 0,
            arrayStartY: 0,
            arrayStartZ: 0,
            arrayStepX: 10,
            arrayStepY: 10,
            arrayStepZ: 10,
            arrayCountX: 5,
            arrayCountY: 1,
            arrayCountZ: 1,
            arrayPointCount: 0,
            arrayPointsJson: "[]",
            arrayLinksJson: "[]",
            arraySettleMs: 150,
            arrayMoveAction: "",
            arrayCaptureAction: "capture(\"camera1\")",
            arrayFailurePolicy: "continue",
            arrayImagePrefix: "capture"
        })
        if (initialId === "")
            initialId = id
        selectedStateId = id
        selectedTransitionId = ""
        markDirty("已新增状态：" + id)
    }

    function addTransition(fromId, toId, eventName) {
        // fromId === "*" 表示通配迁移：任意状态都可触发
        if (fromId !== "*" && stateIndexFor(fromId) < 0)
            return
        if (stateIndexFor(toId) < 0)
            return
        var id = "transition" + (transitionModel.count + 1)
        var suffix = transitionModel.count + 1
        while (transitionIndexFor(id) >= 0) {
            suffix += 1
            id = "transition" + suffix
        }
        transitionModel.append({
            transitionId: id,
            fromState: fromId,
            toState: toId,
            eventName: eventName,
            condition: "",
            action: "",
            routeOffset: 0
        })
        selectedTransitionId = id
        selectedStateId = toId
        markDirty("已连接：" + stateTitleFor(fromId) + " → " + stateTitleFor(toId))
    }

    // 新增通配迁移：从任意状态响应事件，默认目标为当前选中状态/初始状态
    function addGlobalTransition(eventName) {
        var target = selectedStateId !== "" ? selectedStateId : initialId
        if (stateIndexFor(target) < 0) {
            statusText = "请先选择一个目标状态"
            return false
        }
        var id = "transition" + (transitionModel.count + 1)
        var suffix = transitionModel.count + 1
        while (transitionIndexFor(id) >= 0) {
            suffix += 1
            id = "transition" + suffix
        }
        transitionModel.append({
            transitionId: id,
            fromState: "*",
            toState: target,
            eventName: eventName || "event",
            condition: "",
            action: "",
            routeOffset: 0
        })
        selectedTransitionId = id
        markDirty("已新增通配迁移：" + stateTitleFor("*") + " → " + stateTitleFor(target))
        return true
    }

    // 修改迁移起始状态；fromState 为 "*" 时表示任意状态
    function setTransitionFrom(fromState) {
        var index = transitionIndexFor(selectedTransitionId)
        if (index < 0)
            return false
        if (fromState !== "*" && stateIndexFor(fromState) < 0)
            return false
        transitionModel.setProperty(index, "fromState", fromState)
        markDirty("迁移起始状态已改为：" + stateTitleFor(fromState))
        return true
    }

    // 给迁移检查器的"起始状态"下拉框使用：显示标题，值保留真实状态 id
    function transitionFromEntries() {
        var entries = [{ id: "*", title: Language.text("任意状态") }]
        for (var i = 0; i < stateModel.count; ++i) {
            var state = stateModel.get(i)
            entries.push({ id: state.stateId, title: state.title || state.stateId })
        }
        return entries
    }

    function parentStateEntries() {
        var entries = [{ id: "", title: Language.text("无（根状态）") }]
        for (var i = 0; i < stateModel.count; ++i) {
            var state = stateModel.get(i)
            if (state.stateId === selectedStateId)
                continue
            entries.push({ id: state.stateId, title: state.title || state.stateId })
        }
        return entries
    }

    function initialChildEntries() {
        var entries = []
        for (var i = 0; i < stateModel.count; ++i) {
            var state = stateModel.get(i)
            if (state.parentId === selectedStateId)
                entries.push({ id: state.stateId, title: state.title || state.stateId })
        }
        return entries
    }

    // 复制选中状态：标题/坐标稍作偏移，动作与阵列配置一并带过去
    function duplicateState() {
        var index = stateIndexFor(selectedStateId)
        if (index < 0) {
            statusText = "请先选择一个状态"
            return false
        }

        var source = stateModel.get(index)
        var candidate = source.stateId + "_copy"
        var suffix = 1
        while (stateIndexFor(candidate) >= 0) {
            suffix += 1
            candidate = source.stateId + "_copy" + suffix
        }

        var record = {}
        for (var key in source)
            record[key] = source[key]
        record.stateId = candidate
        record.title = source.title + " 副本"
        record.nodeX = Number(source.nodeX) + 40
        record.nodeY = Number(source.nodeY) + 40

        stateModel.append(record)
        selectState(candidate)
        markDirty("已复制状态：" + candidate)
        return true
    }

    function removeSelectedState() {
        var index = stateIndexFor(selectedStateId)
        if (index < 0)
            return
        for (var i = transitionModel.count - 1; i >= 0; --i) {
            var transition = transitionModel.get(i)
            if (transition.fromState === selectedStateId
                    || transition.toState === selectedStateId)
                transitionModel.remove(i)
        }
        stateModel.remove(index)
        if (initialId === selectedStateId)
            initialId = stateModel.count > 0 ? stateModel.get(0).stateId : ""
        selectedStateId = stateModel.count > 0
            ? stateModel.get(Math.min(index, stateModel.count - 1)).stateId : ""
        selectedTransitionId = ""
        markDirty("已删除状态")
    }

    function removeTransition(id) {
        var index = transitionIndexFor(id)
        if (index < 0)
            return
        transitionModel.remove(index)
        if (selectedTransitionId === id)
            selectedTransitionId = ""
        markDirty("已删除迁移")
    }

    function snapStatePosition(id, x, y) {
        var threshold = 8
        var bestX = x
        var bestY = y
        var guideX = -1
        var guideY = -1
        var minDx = threshold + 1
        var minDy = threshold + 1
        for (var i = 0; i < stateModel.count; ++i) {
            var other = stateModel.get(i)
            if (other.stateId === id)
                continue
            var dx = Math.abs(Number(other.nodeX) - x)
            if (dx < minDx) {
                minDx = dx
                bestX = Number(other.nodeX)
                guideX = Number(other.nodeX) + 92
            }
            var dy = Math.abs(Number(other.nodeY) - y)
            if (dy < minDy) {
                minDy = dy
                bestY = Number(other.nodeY)
                guideY = Number(other.nodeY) + 41
            }
        }
        if (minDx > threshold) {
            bestX = x
            guideX = -1
        }
        if (minDy > threshold) {
            bestY = y
            guideY = -1
        }
        snapGuideX = guideX
        snapGuideY = guideY
        return { x: bestX, y: bestY }
    }

    function clearSnapGuides() {
        snapGuideX = -1
        snapGuideY = -1
    }

    function moveState(id, x, y) {
        var index = stateIndexFor(id)
        if (index < 0)
            return
        stateModel.setProperty(index, "nodeX", x)
        stateModel.setProperty(index, "nodeY", y)
        dirty = true
        revision += 1
    }

    function setStateField(field, value) {
        var index = stateIndexFor(selectedStateId)
        if (index < 0)
            return
        var current = stateModel.get(index)[field]
        if (current === value)
            return
        stateModel.setProperty(index, field, value)
        markDirty("状态已修改")
    }

    function setTransitionField(field, value) {
        var index = transitionIndexFor(selectedTransitionId)
        if (index < 0)
            return
        var current = transitionModel.get(index)[field]
        if (current === value)
            return
        transitionModel.setProperty(index, field, value)
        markDirty("迁移已修改")
    }

    function selectedStateValue(field, fallback) {
        var index = stateIndexFor(selectedStateId)
        if (index < 0 || stateModel.get(index)[field] === undefined)
            return fallback
        return stateModel.get(index)[field]
    }

    function setArrayField(field, value) {
        var index = stateIndexFor(selectedStateId)
        if (index < 0)
            return
        var properties = {
            enabled: "arrayEnabled",
            startX: "arrayStartX",
            startY: "arrayStartY",
            startZ: "arrayStartZ",
            stepX: "arrayStepX",
            stepY: "arrayStepY",
            stepZ: "arrayStepZ",
            countX: "arrayCountX",
            countY: "arrayCountY",
            countZ: "arrayCountZ",
            settleMs: "arraySettleMs",
            moveAction: "arrayMoveAction",
            captureAction: "arrayCaptureAction",
            failurePolicy: "arrayFailurePolicy",
            imagePrefix: "arrayImagePrefix"
        }
        var propertyName = properties[field]
        if (!propertyName || stateModel.get(index)[propertyName] === value)
            return
        stateModel.setProperty(index, propertyName, value)
        markDirty("阵列拍照参数已修改")
    }

    function selectedArrayConfig() {
        var index = stateIndexFor(selectedStateId)
        if (index < 0)
            return {}
        var state = stateModel.get(index)
        var points = []
        var links = []
        try { points = JSON.parse(state.arrayPointsJson || "[]") } catch (error) { points = [] }
        try { links = JSON.parse(state.arrayLinksJson || "[]") } catch (error) { links = [] }
        return {
            enabled: state.arrayEnabled,
            startX: state.arrayStartX,
            startY: state.arrayStartY,
            startZ: state.arrayStartZ,
            stepX: state.arrayStepX,
            stepY: state.arrayStepY,
            stepZ: state.arrayStepZ,
            countX: state.arrayCountX,
            countY: state.arrayCountY,
            countZ: state.arrayCountZ,
            settleMs: state.arraySettleMs,
            moveAction: state.arrayMoveAction || "",
            captureAction: state.arrayCaptureAction,
            failurePolicy: state.arrayFailurePolicy || "continue",
            imagePrefix: state.arrayImagePrefix,
            points: points,
            links: links
        }
    }

    function applyArrayConfig(config) {
        var index = stateIndexFor(selectedStateId)
        if (index < 0)
            return
        stateModel.setProperty(index, "arrayEnabled", config.enabled !== false)
        stateModel.setProperty(index, "arrayStartX", config.startX)
        stateModel.setProperty(index, "arrayStartY", config.startY)
        stateModel.setProperty(index, "arrayStartZ", config.startZ)
        stateModel.setProperty(index, "arrayStepX", config.stepX)
        stateModel.setProperty(index, "arrayStepY", config.stepY)
        stateModel.setProperty(index, "arrayStepZ", config.stepZ)
        stateModel.setProperty(index, "arrayCountX", config.countX)
        stateModel.setProperty(index, "arrayCountY", config.countY)
        stateModel.setProperty(index, "arrayCountZ", config.countZ)
        stateModel.setProperty(index, "arraySettleMs", config.settleMs)
        stateModel.setProperty(index, "arrayMoveAction", config.moveAction || "")
        stateModel.setProperty(index, "arrayCaptureAction", config.captureAction)
        stateModel.setProperty(index, "arrayFailurePolicy", config.failurePolicy || "continue")
        stateModel.setProperty(index, "arrayImagePrefix", config.imagePrefix)
        stateModel.setProperty(index, "arrayPointsJson", JSON.stringify(config.points || []))
        stateModel.setProperty(index, "arrayLinksJson", JSON.stringify(config.links || []))
        stateModel.setProperty(index, "arrayPointCount", (config.points || []).length)
        markDirty("阵列点位和拍照顺序已更新")
    }

    function openArrayEditor() {
        if (stateIndexFor(selectedStateId) < 0)
            return
        arrayScanDialog.openWith(selectedArrayConfig())
    }

    function ioConnectionNames() {
        var result = []
        if (!connectionManager)
            return result
        var connections = connectionManager.connections || []
        for (var i = 0; i < connections.length; ++i) {
            var name = connections[i].name || ""
            if (name !== "")
                result.push(name)
        }
        return result
    }

    function motionAxisIds() {
        motionRevision
        if (!motionManager)
            return []
        var axes = motionManager.axes || []
        var result = []
        for (var i = 0; i < axes.length; ++i) {
            if (axes[i].enabled !== false)
                result.push(String(axes[i].id))
        }
        return result
    }

    function motionPointIds() {
        motionRevision
        if (!motionManager)
            return []
        var points = motionManager.points || []
        var result = []
        for (var i = 0; i < points.length; ++i)
            result.push(String(points[i].id))
        return result
    }

    function refreshMotionDefaults() {
        var axes = motionAxisIds()
        if ((motionAxisId === "" || axes.indexOf(motionAxisId) < 0) && axes.length > 0)
            motionAxisId = axes[0]
        var points = motionPointIds()
        if ((motionPointId === "" || points.indexOf(motionPointId) < 0) && points.length > 0)
            motionPointId = points[0]
        motionRevision += 1
    }

    function motionAxisSelected(axisId) {
        var entry = motionAxisSelections[axisId]
        return entry !== undefined && entry.selected === true
    }

    function motionAxisTarget(axisId) {
        var entry = motionAxisSelections[axisId]
        if (entry !== undefined && entry.target !== undefined)
            return String(entry.target)
        var positions = motionManager ? (motionManager.currentPositions || {}) : {}
        return positions[axisId] !== undefined ? String(positions[axisId]) : "0"
    }

    function setMotionAxisSelected(axisId, selected) {
        var next = {}
        for (var key in motionAxisSelections)
            next[key] = { selected: motionAxisSelections[key].selected,
                          target: motionAxisSelections[key].target }
        if (next[axisId] === undefined)
            next[axisId] = { selected: false, target: motionAxisTarget(axisId) }
        next[axisId].selected = selected
        motionAxisSelections = next
        motionRevision += 1
    }

    function setMotionAxisTarget(axisId, value) {
        var next = {}
        for (var key in motionAxisSelections)
            next[key] = { selected: motionAxisSelections[key].selected,
                          target: motionAxisSelections[key].target }
        if (next[axisId] === undefined)
            next[axisId] = { selected: false, target: "0" }
        next[axisId].target = value
        motionAxisSelections = next
        motionRevision += 1
    }

    function selectedMotionAxisTargets() {
        var targets = {}
        for (var key in motionAxisSelections) {
            if (motionAxisSelections[key].selected === true) {
                var value = Number(motionAxisSelections[key].target)
                targets[key] = isNaN(value) ? 0 : value
            }
        }
        return targets
    }

    function motionActionCode() {
        if (motionActionType === "moveAxes") {
            var targets = selectedMotionAxisTargets()
            var keys = Object.keys(targets)
            if (keys.length === 0)
                return ""
            var parts = []
            for (var i = 0; i < keys.length; ++i)
                parts.push(JSON.stringify(keys[i]) + ": " + targets[keys[i]])
            return "moveAxes({" + parts.join(", ") + "})"
        }
        if (motionActionType === "homeAll")
            return "homeAll()"
        if (motionActionType === "stopMotion")
            return "stopMotion()"
        if (motionActionType === "homeAxis")
            return motionAxisId === "" ? "" : "homeAxis(\"" + motionAxisId + "\")"
        if (motionActionType === "movePoint")
            return motionPointId === "" ? "" : "moveToPoint(\"" + motionPointId + "\")"
        return ""
    }

    // 把一段脚本语句追加到"进入/退出/迁移"动作里；运动动作与寄存器写入共用。
    function appendActionSnippet(targetField, snippet) {
        if (!snippet || snippet === "")
            return false

        var stateIndex = stateIndexFor(selectedStateId)
        var transitionIndex = transitionIndexFor(selectedTransitionId)
        var current = ""
        var field = "entryAction"

        if (targetField === "transition") {
            if (transitionIndex < 0) {
                statusText = "请先选择一条迁移"
                return false
            }
            current = transitionModel.get(transitionIndex).action
        } else {
            if (stateIndex < 0) {
                statusText = "请先选择一个状态"
                return false
            }
            field = targetField === "exit" ? "exitAction" : "entryAction"
            current = stateModel.get(stateIndex)[field]
        }

        var next = motionAppend && String(current).trim() !== ""
                ? String(current).replace(/\s+$/, "") + "\n" + snippet
                : snippet
        if (targetField === "transition")
            transitionModel.setProperty(transitionIndex, "action", next)
        else
            stateModel.setProperty(stateIndex, field, next)
        markDirty("已加入动作：" + snippet)
        return true
    }

    function applyMotionAction() {
        var action = motionActionCode()
        if (action === "") {
            statusText = motionActionType === "movePoint"
                    ? "请先新增或选择点位"
                    : motionActionType === "moveAxes"
                      ? "请至少勾选一个轴并填写目标位置" : "请先选择轴"
            return
        }
        appendActionSnippet(motionTargetField, action)
    }

    function runMotionPreview() {
        if (!motionManager)
            return
        if (motionActionType === "homeAll")
            motionManager.homeAll()
        else if (motionActionType === "homeAxis" && motionAxisId !== "")
            motionManager.homeAxis(motionAxisId)
        else if (motionActionType === "movePoint" && motionPointId !== "")
            motionManager.moveToPoint(motionPointId)
        else if (motionActionType === "moveAxes")
            motionManager.moveAxes(selectedMotionAxisTargets())
        else if (motionActionType === "stopMotion")
            motionManager.stopAll()
        else {
            statusText = "没有可执行的运动动作"
            return
        }
        statusText = "正在执行运动预览：" + motionActionCode()
    }

    function openIoMapping() {
        ioMappingDialog.openWith(ioBindings, ioConnectionNames())
    }

    function applyIoBindings(bindings) {
        ioBindings = bindings || []
        if (ioRouter)
            ioRouter.setBindings(ioBindings)
        markDirty("IO 语义映射已更新")
    }

    function stateIdOptions() {
        var ids = []
        for (var i = 0; i < stateModel.count; ++i)
            ids.push(stateModel.get(i).stateId)
        return ids
    }

    function openIoOutputs() {
        ioOutputDialog.openWith(ioOutputs, stateIdOptions(), ioConnectionNames())
    }

    function writeIoOutput(output, active) {
        if (!connectionManager || !output || output.stateId === "")
            return
        var conn = connectionManager.connection(output.connection)
        if (!conn)
            return
        var text = String(active ? output.activeValue : output.inactiveValue)
        var number = Number(text)
        if (isNaN(number))
            number = (text === "true" || text === "1") ? 1 : 0
        if (output.region === "coil" && conn.writeCoils)
            conn.writeCoils(Number(output.target), [number])
        else if (output.region === "opcua" && conn.writeNode)
            conn.writeNode(String(output.target), text)
        else if (output.region === "ethernetip" && conn.writeTag)
            conn.writeTag(String(output.target), number)
        else if (conn.writeHoldingRegister)
            conn.writeHoldingRegister(Number(output.target), number)
    }

    function refreshOutputsForActiveStates() {
        if (!stateMachineRunner)
            return
        var active = stateMachineRunner.activeStates || []
        for (var i = 0; i < ioOutputs.length; ++i)
            writeIoOutput(ioOutputs[i], active.indexOf(ioOutputs[i].stateId) >= 0)
    }

    function resetAllOutputs() {
        for (var i = 0; i < ioOutputs.length; ++i)
            writeIoOutput(ioOutputs[i], false)
    }

    function applyIoOutputs(outputs) {
        ioOutputs = outputs || []
        markDirty("IO 输出映射已更新")
        if (stateMachineRunner && stateMachineRunner.running)
            refreshOutputsForActiveStates()
    }

    function setInitialState() {
        if (stateIndexFor(selectedStateId) < 0)
            return
        initialId = selectedStateId
        activeStateId = selectedStateId
        markDirty("初始状态已设为：" + stateTitleFor(selectedStateId))
    }

    function clearModel() {
        stateModel.clear()
        transitionModel.clear()
        ioBindings = []
        ioOutputs = []
        if (ioRouter)
            ioRouter.setBindings([])
        selectedStateId = ""
        selectedTransitionId = ""
        activeStateId = ""
        initialId = ""
        connectMode = false
        connectFromId = ""
        revision += 1
    }

    function loadExample() {
        clearModel()
        machineName = "主流程"
        var exampleStates = [
            { id: "idle", title: "空闲", x: 70, y: 80 },
            { id: "ready", title: "就绪", x: 360, y: 80 },
            { id: "running", title: "运行", x: 650, y: 80 },
            { id: "fault", title: "故障", x: 360, y: 280 },
            { id: "estopped", title: "急停", x: 650, y: 280 }
        ]
        for (var i = 0; i < exampleStates.length; ++i) {
            var item = exampleStates[i]
            stateModel.append({
                stateId: item.id,
                title: item.title,
                nodeX: item.x,
                nodeY: item.y,
                entryAction: item.id === "running"
                             ? "setResult(\"io.green\", true)" : "",
                exitAction: item.id === "running"
                            ? "setResult(\"io.green\", false)" : "",
                parentId: "",
                initialChildId: "",
                parallel: false,
                timeoutMs: 0,
                timeoutEvent: "",
                arrayEnabled: false,
                arrayStartX: 0,
                arrayStartY: 0,
                arrayStartZ: 0,
                arrayStepX: 10,
                arrayStepY: 10,
                arrayStepZ: 10,
                arrayCountX: 5,
                arrayCountY: 1,
                arrayCountZ: 1,
                arrayPointCount: 0,
                arrayPointsJson: "[]",
                arrayLinksJson: "[]",
                arraySettleMs: 150,
                arrayMoveAction: "",
                arrayCaptureAction: "capture(\"camera1\")",
                arrayFailurePolicy: "continue",
                arrayImagePrefix: "capture"
            })
        }
        transitionModel.append({
            transitionId: "transition1", fromState: "idle", toState: "ready",
            eventName: "start", condition: "", action: "",
            routeOffset: 0
        })
        transitionModel.append({
            transitionId: "transition2", fromState: "ready", toState: "running",
            eventName: "cycleStart", condition: "",
            action: "setResult(\"io.yellow\", false)",
            routeOffset: 0
        })
        transitionModel.append({
            transitionId: "transition3", fromState: "running", toState: "fault",
            eventName: "fault", condition: "", action: "setResult(\"io.red\", true)",
            routeOffset: 0
        })
        transitionModel.append({
            transitionId: "transition4", fromState: "fault", toState: "idle",
            eventName: "reset", condition: "", action: "setResult(\"io.red\", false)",
            routeOffset: 0
        })
        transitionModel.append({
            transitionId: "transition5", fromState: "running", toState: "estopped",
            eventName: "emergencyStop", condition: "",
            action: "setResult(\"motion.stopped\", true)",
            routeOffset: 0
        })
        transitionModel.append({
            transitionId: "transition6", fromState: "estopped", toState: "idle",
            eventName: "reset", condition: "", action: "",
            routeOffset: 0
        })
        initialId = "idle"
        activeStateId = "idle"
        selectedStateId = "idle"
        selectedTransitionId = ""
        revision += 1
        dirty = true
        statusText = "已载入示例流程"
        synchronizeRunner()
    }

    function applyMachineDocument(document) {
        return Docs.applyMachineDocument(root, document)
    }



    function loadMachine() {
        var text = FileConfig.readFile(machinePath())
        if (text === "") {
            // 首次运行：用内置的最简示例（单轴取图检测）作为默认状态机，
            // 打开状态机页即可直接「运行流程」
            var defaultDocument = Docs.defaultSimpleInspectDocument()
            if (defaultDocument && applyMachineDocument(defaultDocument)) {
                FileConfig.writeFile(machinePath(),
                                     JSON.stringify(defaultDocument, null, 2))
                dirty = false
                statusText = "已创建默认状态机：单轴取图检测"
                return true
            }
            loadExample()
            return false
        }
        var document = null
        try {
            document = JSON.parse(text)
        } catch (error) {
            // 先载入示例，再把失败原因写回（否则 loadExample 会覆盖提示）
            loadExample()
            statusText = "状态机文件解析失败，已载入示例：" + error.message
            Logger.logError(statusText)
            return false
        }
        if (!applyMachineDocument(document))
            return false
        statusText = "已加载 " + machinePath()
        return true
    }

    // 从 JSON 文本载入（导入/测试用），不改动磁盘上的状态机文件
    function loadMachineFromText(text) {
        var document = null
        try { document = JSON.parse(text) } catch (error) {
            statusText = "状态机 JSON 解析失败"
            return false
        }
        if (!applyMachineDocument(document))
            return false
        statusText = "已载入状态机：" + machineName
        return true
    }

    // 校验当前模型：blocking=true 的问题会阻止保存/运行，其余只是提醒
    function validateMachine() {
        return Docs.validateMachine(stateModel, transitionModel, initialId)
    }

    function machineDocument() {
        return Docs.machineDocument(stateModel, transitionModel, machineName,
                                    initialId, ioBindings, ioOutputs)
    }

    function synchronizeRunner() {
        if (!stateMachineRunner)
            return false
        return stateMachineRunner.loadDocument(JSON.stringify(machineDocument()))
    }

    function runValidation() {
        validationIssues = validateMachine()
        var blocking = 0
        for (var i = 0; i < validationIssues.length; ++i) {
            if (validationIssues[i].blocking)
                blocking += 1
        }
        statusText = validationIssues.length === 0
                ? "校验通过"
                : "校验发现 " + validationIssues.length + " 个问题（" + blocking + " 项会阻止保存）"
        validationPopup.open()
        return validationIssues.length
    }

    function versionsDir() {
        return FileConfig.stateMachineDir() + "/versions"
    }

    function machineVersions() {
        var names = FileConfig.listFiles(versionsDir())
        var entries = []
        for (var i = names.length - 1; i >= 0; --i) {
            var name = String(names[i])
            if (!/\.json$/i.test(name))
                continue
            entries.push({ fileName: name, label: name.replace(/\.json$/i, "") })
        }
        return entries
    }

    // 保存前把当前版本备份到 versions/，最多保留 20 份
    function backupCurrentMachine() {
        var current = FileConfig.readFile(machinePath())
        if (current === "")
            return
        var stamp = new Date().toISOString().replace(/[:.]/g, "-")
        var backupPath = versionsDir() + "/main-" + stamp + ".json"
        FileConfig.writeFile(backupPath, current)
        var names = FileConfig.listFiles(versionsDir())
        var files = []
        for (var i = 0; i < names.length; ++i) {
            if (/\.json$/i.test(String(names[i])))
                files.push(String(names[i]))
        }
        files.sort()
        while (files.length > 20) {
            FileConfig.deleteFile(versionsDir() + "/" + files.shift())
        }
    }

    function openVersionPopup() {
        versionEntries = machineVersions()
        versionPopup.open()
    }

    function restoreVersion(fileName) {
        var text = FileConfig.readFile(versionsDir() + "/" + fileName)
        if (text === "") {
            statusText = "版本读取失败：" + fileName
            return false
        }
        var document = null
        try { document = JSON.parse(text) } catch (error) {
            statusText = "版本 JSON 损坏：" + fileName
            return false
        }
        backupCurrentMachine()
        if (!applyMachineDocument(document)) {
            statusText = "版本应用失败：" + fileName
            return false
        }
        FileConfig.writeFile(machinePath(), text)
        dirty = false
        versionPopup.close()
        statusText = "已恢复版本：" + fileName.replace(/\.json$/i, "")
        synchronizeRunner()
        return true
    }

    function saveMachine() {
        var issues = validateMachine()
        var blocking = []
        for (var i = 0; i < issues.length; ++i) {
            if (issues[i].blocking)
                blocking.push(issues[i].text)
        }
        if (blocking.length > 0) {
            statusText = "校验未通过：" + blocking[0]
                    + (blocking.length > 1 ? "（共 " + blocking.length + " 项）" : "")
            for (var j = 0; j < blocking.length; ++j)
                Logger.logWarning("状态机校验：" + blocking[j])
            validationIssues = issues
            return false
        }
        if (issues.length > 0)
            Logger.logWarning("状态机保存提示：" + issues[0].text)

        var document = machineDocument()
        var nextText = JSON.stringify(document, null, 2)
        var oldText = FileConfig.readFile(machinePath())
        if (oldText !== "" && oldText !== nextText)
            backupCurrentMachine()
        if (FileConfig.writeFile(machinePath(), nextText)) {
            dirty = false
            statusText = "已保存 " + machinePath()
            synchronizeRunner()
            return true
        } else {
            statusText = "保存失败：" + machinePath()
            return false
        }
    }

    function startMachine() {
        // 暂停中按「运行流程」等价于恢复，而不是从头重新启动
        if (stateMachineRunner && stateMachineRunner.running && root.executionPaused) {
            resumeExecution()
            return
        }
        if (stateMachineRunner && stateMachineRunner.running) {
            statusText = "流程正在运行"
            return
        }
        if (dirty && !saveMachine())
            return
        if (!stateMachineRunner || !synchronizeRunner()) {
            statusText = stateMachineRunner
                    ? stateMachineRunner.lastError : "状态机运行时未连接"
            return
        }
        if (root.inspectionStore)
            root.inspectionStore.clear()
        if (!stateMachineRunner.start()) {
            statusText = "流程启动失败：" + stateMachineRunner.lastError
            Logger.append(statusText)
            return
        }
        // 只有真正启动成功后才清掉旧恢复点，启动失败不能丢恢复信息
        clearRuntimeSnapshot()
        activeStateId = stateMachineRunner.currentState
        activeStateIds = stateMachineRunner.activeStates || [activeStateId]
        selectedStateId = activeStateId
        revision += 1
        root.refreshOutputsForActiveStates()
        statusText = "流程已启动：" + stateTitleFor(activeStateId)
    }

    function stopMachine() {
        resetAllOutputs()
        if (stateMachineRunner)
            stateMachineRunner.stop()
        if (executionController)
            executionController.stop()
        statusText = "流程已停止"
    }

    function resetSimulation() {
        resetAllOutputs()
        if (stateMachineRunner)
            stateMachineRunner.reset()
        else
            activeStateId = initialId
        activeStateIds = [initialId]
        clearRuntimeSnapshot()
        revision += 1
        statusText = "已回到初始状态：" + stateTitleFor(initialId)
    }

    function recentEventHistory() {
        // eventHistory 第 0 条是最新事件，直接取前 6 条给调试面板显示
        return eventHistory.slice(0, 6)
    }

    function recentFaultHistory() {
        return root.stateMachineRunner
                ? root.stateMachineRunner.faultHistory.slice(0, 5) : []
    }

    function clearFaultHistory() {
        if (root.stateMachineRunner)
            root.stateMachineRunner.clearFaultHistory()
    }

    function recordEvent(event, accepted, message) {
        var next = eventHistory.slice()
        next.unshift({
            event: String(event),
            accepted: accepted === true,
            message: String(message || ""),
            time: Qt.formatTime(new Date(), "HH:mm:ss")
        })
        if (next.length > 20)
            next.pop()
        eventHistory = next
    }

    function fireEvent() {
        if (!stateMachineRunner) {
            statusText = "状态机运行时未连接"
            return
        }
        if (dirty && !saveMachine())
            return
        if (!stateMachineRunner.loaded && !synchronizeRunner()) {
            statusText = stateMachineRunner.lastError
            return
        }
        var submittedEvent = eventInput
        if (!stateMachineRunner.postEvent(submittedEvent, {})) {
            statusText = stateMachineRunner.lastError !== ""
                    ? stateMachineRunner.lastError
                    : "事件提交失败：" + submittedEvent
            Logger.append(statusText)
            return
        }
        statusText = "事件已提交，后台执行：" + submittedEvent
    }

    function beginConnection() {
        connectMode = !connectMode
        connectFromId = ""
        statusText = connectMode ? "先点击起始状态" : "已退出连线模式"
        revision += 1
    }

    Component.onCompleted: {
        loadMachine()
        loadRuntimeSnapshot()
        refreshMotionDefaults()
        Logger.setStatus("状态机编辑器初始化完成")
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 50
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
                    text: Language.text("状态机")
                    color: Theme.textPrimary
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }

                FluentTextField {
                    Layout.preferredWidth: 180
                    Layout.preferredHeight: 30
                    text: root.machineName
                    placeholderText: Language.text("流程名称")
                    onTextEdited: {
                        root.machineName = text
                        root.dirty = true
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: Language.status(root.statusText)
                    color: root.dirty ? Theme.warning : Theme.textMuted
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }

                EditorButton {
                    label: Language.text("运行流程")
                    primary: true
                    onClicked: root.startMachine()
                }

                EditorButton {
                    label: Language.text("复位故障")
                    visible: root.stateMachineRunner && root.stateMachineRunner.faulted
                    danger: true
                    onClicked: {
                        if (root.stateMachineRunner.acknowledgeFault())
                            root.statusText = "故障已确认，可从上次状态恢复"
                        else
                            root.statusText = "当前用户无权确认故障"
                    }
                }

                EditorButton {
                    label: Language.text("恢复上次状态")
                    visible: root.recoverStateId !== ""
                             && root.stateMachineRunner
                             && !root.stateMachineRunner.running
                    onClicked: recoveryConfirmPopup.open()
                }

                EditorButton {
                    label: Language.text("空跑")
                    selected: root.stateMachineRunner && root.stateMachineRunner.dryRun
                    onClicked: {
                        if (!root.stateMachineRunner)
                            return
                        root.stateMachineRunner.dryRun = !root.stateMachineRunner.dryRun
                        root.statusText = root.stateMachineRunner.dryRun
                                ? "空跑模式：只走状态和迁移，不执行脚本动作"
                                : "已退出空跑模式"
                    }
                }

                EditorButton {
                    label: root.stateMachineRunner && root.stateMachineRunner.stepMode
                           ? Language.text("下一步") : Language.text("单步")
                    selected: root.stateMachineRunner && root.stateMachineRunner.stepMode
                    onClicked: {
                        if (!root.stateMachineRunner)
                            return
                        if (!root.stateMachineRunner.stepMode) {
                            root.stateMachineRunner.stepMode = true
                            root.statusText = "单步模式：事件进入队列，点「下一步」处理一个"
                        } else {
                            root.stateMachineRunner.step()
                        }
                    }
                }

                EditorButton {
                    label: root.executionPaused ? Language.text("运行") : Language.text("停止")
                    visible: root.executionPaused
                             || (root.executionController
                                 && (root.executionController.mode === 1
                                     || root.executionController.mode === 4))
                    onClicked: root.togglePause()
                }

                EditorButton {
                    label: Language.text("终止")
                    danger: true
                    onClicked: root.stopMachine()
                }

                EditorButton {
                    label: Language.text("IO 语义")
                    onClicked: root.openIoMapping()
                }

                EditorButton {
                    label: Language.text("IO 输出")
                    onClicked: root.openIoOutputs()
                }

                EditorButton {
                    label: root.connectMode ? Language.text("取消连线") : Language.text("连接状态")
                    selected: root.connectMode
                    onClicked: root.beginConnection()
                }

                EditorButton {
                    label: Language.text("校验")
                    onClicked: root.runValidation()
                }

                EditorButton {
                    label: Language.text("+ 状态")
                    onClicked: root.addState()
                }

                EditorButton {
                    label: Language.text("版本")
                    onClicked: root.openVersionPopup()
                }

                EditorButton {
                    label: root.dirty ? Language.text("保存 *") : Language.text("保存")
                    primary: true
                    onClicked: root.saveMachine()
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            StateGraphCanvas {
                Layout.fillWidth: true
                Layout.fillHeight: true
                page: root
            }

            StateInspectorPanel {
                Layout.preferredWidth: 380
                Layout.fillHeight: true
                page: root
            }
        }
    }

    Popup {
        id: validationPopup

        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.durationFast
                              easing.type: Easing.OutCubic }
        }
        exit: Transition {
            NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.durationFast
                              easing.type: Easing.InCubic }
        }
        anchors.centerIn: Overlay.overlay
        width: 520
        modal: true
        closePolicy: Popup.CloseOnEscape
        padding: 16

        // 未指定 background 时 Basic 样式会画白底，浅色文字完全不可读
        background: Rectangle {
            color: Theme.surfaceRaised
            radius: Theme.radius
            border.width: 1
            border.color: Theme.borderStrong
        }

        contentItem: ColumnLayout {
            spacing: 8

            Label {
                text: Language.text("状态机校验")
                color: Theme.textPrimary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSubtitle
                font.weight: Font.DemiBold
            }

            Label {
                Layout.fillWidth: true
                visible: root.validationIssues.length === 0
                text: Language.text("没有发现问题")
                color: Theme.success
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
            }

            Repeater {
                model: root.validationIssues
                delegate: Label {
                    required property var modelData
                    Layout.fillWidth: true
                    text: (modelData.blocking ? "✕ " : "! ") + modelData.text
                    color: modelData.blocking ? Theme.danger : Theme.warning
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                FluentButton {
                    label: Language.text("关闭")
                    onClicked: validationPopup.close()
                }
            }
        }
    }

    ArrayScanDialog {
        id: arrayScanDialog
        onConfigAccepted: function(config) {
            root.applyArrayConfig(config)
        }
    }

    IoMappingDialog {
        id: ioMappingDialog
        onConfigAccepted: function(bindings) {
            root.applyIoBindings(bindings)
        }
    }

    IoOutputMappingDialog {
        id: ioOutputDialog
        onOutputAccepted: function(outputs) {
            root.applyIoOutputs(outputs)
        }
    }

    Popup {
        id: recoveryConfirmPopup

        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.durationFast
                              easing.type: Easing.OutCubic }
        }
        exit: Transition {
            NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.durationFast
                              easing.type: Easing.InCubic }
        }
        modal: true
        padding: 16
        width: 520
        height: 340
        anchors.centerIn: Overlay.overlay
        closePolicy: Popup.CloseOnEscape

        background: Rectangle {
            color: Theme.surfaceRaised
            radius: Theme.radiusLarge
            border.color: Theme.border
            border.width: 1
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 10

            Label {
                text: Language.text("确认恢复上次运行")
                color: Theme.textPrimary
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }

            Label {
                Layout.fillWidth: true
                text: Language.text("恢复点：") + root.recoverStateTitle
                      + (root.recoverActiveLeaves.length > 1
                         ? " · " + root.recoverActiveLeaves.length + Language.text(" 个并行分支")
                         : "")
                      + (root.recoverScanActive && root.recoverScanIndex > 0
                         ? " · " + Language.text("阵列点位 ")
                           + (root.recoverScanIndex + 1)
                         : "")
                color: Theme.textSecondary
                font.pixelSize: 11
                wrapMode: Text.WordWrap
            }

            Label {
                Layout.fillWidth: true
                text: Language.text("恢复会重新执行当前状态的入口动作，并从保存的点位/阶段继续。")
                      + "\n"
                      + Language.text("请确认：设备处于安全位置、无运动、无报警，相关动作可重复执行。")
                color: Theme.warning
                font.pixelSize: 11
                wrapMode: Text.WordWrap
            }

            FluentCheckBox {
                id: recoverySafeCheck
                text: Language.text("已确认设备安全，允许恢复")
            }

            Item { Layout.fillHeight: true }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                FluentButton {
                    label: Language.text("取消")
                    onClicked: recoveryConfirmPopup.close()
                }
                FluentButton {
                    label: Language.text("确认恢复")
                    kind: "danger"
                    available: recoverySafeCheck.checked
                    onClicked: {
                        recoveryConfirmPopup.close()
                        root.recoverLastState()
                    }
                }
            }
        }
    }

    Popup {
        id: resumeAlertsDialog
        modal: true
        padding: 16
        width: 560
        height: 360
        anchors.centerIn: Overlay.overlay
        closePolicy: Popup.CloseOnEscape

        background: Rectangle {
            color: Theme.surfaceRaised
            radius: Theme.radiusLarge
            border.color: Theme.border
            border.width: 1
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 10

            Label {
                text: Language.text("恢复前确认告警")
                color: Theme.textPrimary
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            Label {
                Layout.fillWidth: true
                text: Language.text("存在未处理的告警，确认后才能恢复执行：")
                      + " " + Language.text("错误") + " " + Logger.errorCount
                      + "  ·  " + Language.text("警告") + " " + Logger.warningCount
                color: Theme.warning
                font.pixelSize: 11
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                visible: Logger.lastErrorMessage !== ""
                text: Logger.lastErrorMessage
                color: Theme.danger
                font.pixelSize: 10
                wrapMode: Text.WordWrap
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Theme.canvas
                radius: Theme.controlRadius
                border.color: Theme.border
                border.width: 1

                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 8
                    clip: true

                    ColumnLayout {
                        width: parent.width
                        spacing: 3
                        Repeater {
                            model: Logger.recentAlerts
                            Label {
                                required property string modelData
                                Layout.fillWidth: true
                                text: modelData
                                color: Theme.textSecondary
                                font.family: Theme.fontFamilyMono
                                font.pixelSize: 9
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                FluentButton {
                    label: Language.text("取消")
                    onClicked: resumeAlertsDialog.close()
                }
                FluentButton {
                    label: Language.text("确认并继续")
                    kind: "danger"
                    onClicked: {
                        Logger.clearAlerts()
                        root.executionController.clearResumeGuard()
                        root.executionController.requestResume()
                        root.statusText = "告警已确认，流程已恢复执行"
                        resumeAlertsDialog.close()
                    }
                }
            }
        }
    }

    Popup {
        id: versionPopup

        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.durationFast
                              easing.type: Easing.OutCubic }
        }
        exit: Transition {
            NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.durationFast
                              easing.type: Easing.InCubic }
        }
        modal: true
        padding: 16
        width: 520
        height: 420
        anchors.centerIn: Overlay.overlay
        closePolicy: Popup.CloseOnEscape

        background: Rectangle {
            color: Theme.surfaceRaised
            radius: Theme.radiusLarge
            border.color: Theme.border
            border.width: 1
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 10

            Label {
                text: Language.text("流程版本")
                color: Theme.textPrimary
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            Label {
                Layout.fillWidth: true
                text: Language.text("保存时会自动备份当前版本，最多保留 20 份")
                color: Theme.textMuted
                font.pixelSize: 10
            }

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true

                ColumnLayout {
                    width: parent.width
                    spacing: 4

                    Repeater {
                        model: root.versionEntries
                        RowLayout {
                            id: versionRow
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 8

                            Label {
                                Layout.fillWidth: true
                                text: versionRow.modelData.label
                                color: Theme.textSecondary
                                font.family: Theme.fontFamilyMono
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }
                            FluentButton {
                                compact: true
                                label: Language.text("恢复")
                                onClicked: root.restoreVersion(versionRow.modelData.fileName)
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: root.versionEntries.length === 0
                        text: Language.text("暂无历史版本")
                        color: Theme.textMuted
                        font.pixelSize: 11
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                FluentButton {
                    label: Language.text("关闭")
                    onClicked: versionPopup.close()
                }
            }
        }
    }

    Connections {
        target: root.motionManager

        function onConfigurationChanged() {
            root.refreshMotionDefaults()
        }

        function onOperationFinished(action, target, ok, message) {
            root.statusText = message
        }
    }

    Connections {
        target: root.stateMachineRunner

        function onCurrentStateChanged() {
            var nextState = root.stateMachineRunner.currentState
            root.refreshOutputsForActiveStates()
            root.activeStateId = nextState
            root.activeStateIds = root.stateMachineRunner.activeStates || [nextState]
            root.saveRuntimeSnapshot()
            root.revision += 1
        }

        function onTransitionTriggered(fromState, toState, event) {
            root.activeStateId = toState
            root.selectedStateId = toState
            root.statusText = "事件 " + event + "：" + root.stateTitleFor(fromState)
                    + " → " + root.stateTitleFor(toState)
        }

        function onEventProcessed(event, accepted, message) {
            root.recordEvent(event, accepted, message)
            if (!accepted)
                root.statusText = message !== "" ? message : "事件未触发转换：" + event
        }

        function onScanPhaseChanged() {
            root.saveRuntimeSnapshot()
        }

        function onArrayPointStarted(point) {
            root.saveRuntimeSnapshot()
            root.statusText = "阵列 " + (root.stateMachineRunner.currentPointIndex + 1)
                    + "/" + root.stateMachineRunner.pointCount
                    + "：" + point.id
        }

        function onArrayPointCompleted(result) {
            root.saveRuntimeSnapshot()
            root.statusText = "点位 " + result.id + "："
                    + (result.ok ? "OK" : "NG")
        }

        function onArrayScanFinished(results, success, aborted) {
            root.statusText = aborted ? "阵列扫描已中止"
                                      : "阵列扫描完成，" + (success ? "全部 OK" : "存在 NG")
        }

        function onErrorOccurred(message) {
            root.resetAllOutputs()
            root.statusText = message
            Logger.logError(message)
        }
    }
}
