.pragma library

// 状态机文档层：在模型与 JSON 之间转换，并做结构校验。
// 页面通过 StateMachineDocuments.js 调用，保持 QML 只负责界面与交互。

// 校验当前模型：blocking=true 的问题会阻止保存/运行，其余只是提醒
function validateMachine(stateModel, transitionModel, initialId) {
        var issues = []
        if (stateModel.count === 0) {
            issues.push({ text: "没有状态节点", blocking: true })
            return issues
        }

        var ids = {}
        for (var i = 0; i < stateModel.count; ++i) {
            var state = stateModel.get(i)
            var id = String(state.stateId || "")
            if (id === "")
                issues.push({ text: "第 " + (i + 1) + " 个状态缺少 ID", blocking: true })
            else if (ids[id] === true)
                issues.push({ text: "状态 ID 重复：" + id, blocking: true })
            ids[id] = true
        }

        if (initialId === "" || ids[initialId] !== true)
            issues.push({ text: "初始状态不存在：" + (initialId === "" ? "（未设置）" : initialId),
                          blocking: true })

        // 层次状态：父状态必须存在、不能自引用/成环，初始子状态必须是直接子状态
        var parentOf = {}
        var childrenOf = {}
        for (var s = 0; s < stateModel.count; ++s) {
            var stateItem = stateModel.get(s)
            var parent = String(stateItem.parentId || "")
            parentOf[stateItem.stateId] = parent
            if (parent !== "") {
                if (parent === String(stateItem.stateId))
                    issues.push({ text: "状态「" + stateItem.stateId + "」不能以自身为父状态", blocking: true })
                else if (ids[parent] !== true)
                    issues.push({ text: "状态「" + stateItem.stateId + "」的父状态不存在：" + parent,
                                  blocking: true })
                else {
                    if (childrenOf[parent] === undefined)
                        childrenOf[parent] = []
                    childrenOf[parent].push(String(stateItem.stateId))
                }
            }
        }
        for (var c = 0; c < stateModel.count; ++c) {
            var childState = stateModel.get(c)
            var cursor = String(childState.stateId)
            var seen = {}
            while (parentOf[cursor] !== undefined && parentOf[cursor] !== "") {
                if (seen[cursor] === true) {
                    issues.push({ text: "状态层次存在循环：" + cursor, blocking: true })
                    break
                }
                seen[cursor] = true
                cursor = parentOf[cursor]
            }
            if (childState.parallel === true) {
                var directChildren = childrenOf[childState.stateId] || []
                if (directChildren.length === 0)
                    issues.push({ text: "并行状态「" + (childState.title || childState.stateId)
                                        + "」没有子状态", blocking: false })
                var scanStates = 0
                for (var ps = 0; ps < stateModel.count; ++ps) {
                    var candidate = stateModel.get(ps)
                    if (candidate.arrayEnabled !== true)
                        continue
                    var scanCursor = String(candidate.stateId)
                    var scanSeen = {}
                    var underParallel = (scanCursor === childState.stateId)
                    while (!underParallel && parentOf[scanCursor] !== undefined
                           && parentOf[scanCursor] !== "" && !scanSeen[scanCursor]) {
                        scanSeen[scanCursor] = true
                        scanCursor = parentOf[scanCursor]
                        if (scanCursor === childState.stateId)
                            underParallel = true
                    }
                    if (underParallel)
                        ++scanStates
                }
                if (scanStates > 1)
                    issues.push({ text: "并行状态「" + (childState.title || childState.stateId)
                                        + "」有多个阵列扫描，当前 Runner 不支持，请合并/移出并行",
                                  blocking: true })

                // 同一事件不能同时从并行状态的不同直接分支触发：当前只推进第一个分支
                var eventBranches = {}
                for (var pt = 0; pt < transitionModel.count; ++pt) {
                    var parallelTransition = transitionModel.get(pt)
                    var fromState = String(parallelTransition.fromState || "")
                    if (fromState === "*" || fromState === childState.stateId || fromState === "")
                        continue
                    var branchCursor = fromState
                    var branch = ""
                    var branchSeen = {}
                    while (parentOf[branchCursor] !== undefined
                           && parentOf[branchCursor] !== "" && !branchSeen[branchCursor]) {
                        if (parentOf[branchCursor] === childState.stateId) {
                            branch = branchCursor
                            break
                        }
                        branchSeen[branchCursor] = true
                        branchCursor = parentOf[branchCursor]
                    }
                    if (branch === "")
                        continue
                    var eventKey = String(parallelTransition.eventName || "")
                    if (eventKey === "")
                        continue
                    if (eventBranches[eventKey] === undefined)
                        eventBranches[eventKey] = {}
                    eventBranches[eventKey][branch] = true
                }
                for (var eventName in eventBranches) {
                    var branchCount = Object.keys(eventBranches[eventName]).length
                    if (branchCount > 1)
                        issues.push({ text: "并行状态「" + (childState.title || childState.stateId)
                                            + "」的事件 " + eventName
                                            + " 同时命中 " + branchCount
                                            + " 个分支，当前只推进第一个；请拆分事件或改用父状态迁移",
                                      blocking: true })
                }
            }
            var initialChild = String(childState.initialChildId || "")
            if (initialChild !== "") {
                var direct = childrenOf[childState.stateId] || []
                if (ids[initialChild] !== true || direct.indexOf(initialChild) < 0)
                    issues.push({ text: "状态「" + (childState.title || childState.stateId)
                                        + "」的初始子状态不是直接子状态：" + initialChild,
                                  blocking: true })
            }
        }

        var hasIncoming = {}
        var transitionGroups = {}
        for (var j = 0; j < transitionModel.count; ++j) {
            var transition = transitionModel.get(j)
            var from = String(transition.fromState || "")
            var to = String(transition.toState || "")
            if (from !== "*" && ids[from] !== true)
                issues.push({ text: "迁移 " + transition.transitionId + " 的起始状态不存在：" + from,
                              blocking: true })
            if (ids[to] !== true)
                issues.push({ text: "迁移 " + transition.transitionId + " 的目标状态不存在：" + to,
                              blocking: true })
            else
                hasIncoming[to] = true
            if (String(transition.eventName || "").trim() === "")
                issues.push({ text: "迁移 " + transition.transitionId + " 缺少事件名",
                              blocking: true })
            var groupKey = from + "\u0000" + String(transition.eventName || "").trim()
            if (transitionGroups[groupKey] === undefined)
                transitionGroups[groupKey] = { from: from, event: transition.eventName,
                                               ids: [], hasWildcard: false,
                                               hasSpecific: false }
            transitionGroups[groupKey].ids.push(transition.transitionId)
            if (from === "*")
                transitionGroups[groupKey].hasWildcard = true
            else
                transitionGroups[groupKey].hasSpecific = true
        }

        // 同一“起始状态 + 事件”出现多条迁移时按文档顺序/条件求值；
        // 通配迁移和具体迁移同时存在时具体迁移优先。这里提示，避免静默覆盖。
        for (var key in transitionGroups) {
            var group = transitionGroups[key]
            if (group.ids.length > 1 && group.from === "*") {
                issues.push({ text: "通配迁移事件重复：" + group.event + "（会按顺序尝试，建议合并）",
                              blocking: false })
            } else if (group.ids.length > 1) {
                issues.push({ text: "状态 " + group.from + " 的事件 " + group.event
                                    + " 有多条迁移，按顺序和条件求值",
                              blocking: false })
            }
            if (group.hasWildcard && group.hasSpecific) {
                issues.push({ text: "事件 " + group.event
                                    + " 同时存在具体迁移与通配迁移，具体迁移优先",
                              blocking: false })
            }
        }

        for (var k = 0; k < stateModel.count; ++k) {
            var item = stateModel.get(k)
            if (item.stateId !== initialId && hasIncoming[item.stateId] !== true)
                issues.push({ text: "状态「" + (item.title || item.stateId) + "」没有任何迁移指向，可能不可达",
                              blocking: false })
        }
        return issues
}

// 把模型导出为状态机文档（写入 JSON 文件 / 交给 Runner）
function machineDocument(stateModel, transitionModel, machineName, initialId, ioBindings,
                         ioOutputs) {
        var states = []
        for (var i = 0; i < stateModel.count; ++i) {
            var state = stateModel.get(i)
            var arrayPoints = []
            var arrayLinks = []
            try { arrayPoints = JSON.parse(state.arrayPointsJson || "[]") } catch (error) { arrayPoints = [] }
            try { arrayLinks = JSON.parse(state.arrayLinksJson || "[]") } catch (error) { arrayLinks = [] }
            states.push({
                id: state.stateId,
                title: state.title,
                x: Math.round(state.nodeX),
                y: Math.round(state.nodeY),
                entryAction: state.entryAction,
                exitAction: state.exitAction,
                parentId: state.parentId || "",
                initialChildId: state.initialChildId || "",
                parallel: state.parallel === true,
                timeoutMs: Number(state.timeoutMs || 0),
                timeoutEvent: state.timeoutEvent || "",
                arrayScan: {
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
                    moveAction: state.arrayMoveAction,
                    captureAction: state.arrayCaptureAction,
                    failurePolicy: state.arrayFailurePolicy,
                    imagePrefix: state.arrayImagePrefix,
                    points: arrayPoints,
                    links: arrayLinks
                }
            })
        }
        var transitions = []
        for (var j = 0; j < transitionModel.count; ++j) {
            var transition = transitionModel.get(j)
            transitions.push({
                id: transition.transitionId,
                from: transition.fromState,
                to: transition.toState,
                event: transition.eventName,
                condition: transition.condition,
                action: transition.action,
                // 画布上拖动连线中间段后的偏移量（仅影响布局，不影响执行）
                routeOffset: Number(transition.routeOffset || 0)
            })
        }
        return {
            version: 6,
            name: machineName,
            initialState: initialId,
            states: states,
            transitions: transitions,
            ioSignals: ioBindings,
            ioOutputs: ioOutputs || []
        }
}

// 把文档写回页面模型；只接受当前 schema 字段
// 只把 undefined/null 当缺失：x/y 为 0 是合法坐标
function numberOr(value, fallback) {
    return (value === undefined || value === null) ? fallback : Number(value)
}

function applyMachineDocument(page, document) {
        if (!document || typeof document !== "object")
            return false
        var machineIoBindings = document.ioSignals || []
        var machineIoOutputs = document.ioOutputs || []

        page.clearModel()
        page.machineName = document.name || "主流程"
        var states = document.states || []
        for (var i = 0; i < states.length; ++i) {
            var state = states[i]
            var scan = state.arrayScan || {}
            var scanStartX = numberOr(scan.startX, 0)
            var scanStartY = numberOr(scan.startY, 0)
            var scanStartZ = numberOr(scan.startZ, 0)
            var scanStepX = numberOr(scan.stepX, 10)
            var scanStepY = numberOr(scan.stepY, 10)
            var scanStepZ = numberOr(scan.stepZ, 10)
            var scanCountX = Math.max(1, Number(numberOr(scan.countX, 5)))
            var scanCountY = Math.max(1, Number(numberOr(scan.countY, 1)))
            var scanCountZ = Math.max(1, Number(numberOr(scan.countZ, 1)))
            var scanPoints = scan.points || []
            var scanLinks = scan.links || []
            page.stateModelRef.append({
                stateId: state.id || ("state" + (i + 1)),
                title: state.title || state.name || ("状态 " + (i + 1)),
                nodeX: numberOr(state.x, 70 + ((i % 3) * 250)),
                nodeY: numberOr(state.y, 70 + (Math.floor(i / 3) * 150)),
                entryAction: state.entryAction || "",
                exitAction: state.exitAction || "",
                parentId: state.parentId || "",
                initialChildId: state.initialChildId || "",
                parallel: state.parallel === true,
                timeoutMs: numberOr(state.timeoutMs, 0),
                timeoutEvent: state.timeoutEvent || "",
                arrayEnabled: scan.enabled === true,
                arrayStartX: scanStartX,
                arrayStartY: scanStartY,
                arrayStartZ: scanStartZ,
                arrayStepX: scanStepX,
                arrayStepY: scanStepY,
                arrayStepZ: scanStepZ,
                arrayCountX: scanCountX,
                arrayCountY: scanCountY,
                arrayCountZ: scanCountZ,
                arrayPointCount: scanPoints.length,
                arrayPointsJson: JSON.stringify(scanPoints),
                arrayLinksJson: JSON.stringify(scanLinks),
                arraySettleMs: Math.max(0, Number(scan.settleMs !== undefined ? scan.settleMs : 150)),
                arrayMoveAction: scan.moveAction || "",
                arrayCaptureAction: scan.captureAction || "capture(\"camera1\")",
                arrayFailurePolicy: scan.failurePolicy || "continue",
                arrayImagePrefix: scan.imagePrefix || "capture"
            })
        }

        var transitions = document.transitions || []
        for (var j = 0; j < transitions.length; ++j) {
            var transition = transitions[j]
            var rawFrom = transition.from || ""
            var rawTo = transition.to || ""
            var fromId = page.resolveStateId(rawFrom)
            var toId = page.resolveStateId(rawTo)
            // 解析不到的状态保留原始值，让校验和界面能暴露悬空迁移而不是静默丢弃
            if (fromId === "" && toId === "" && rawFrom === "" && rawTo === "")
                continue
            page.transitionModelRef.append({
                transitionId: transition.id || ("transition" + (j + 1)),
                fromState: fromId !== "" ? fromId : String(rawFrom),
                toState: toId !== "" ? toId : String(rawTo),
                eventName: transition.event || "",
                condition: transition.condition || "",
                action: transition.action || "",
                routeOffset: Number(transition.routeOffset || 0)
            })
        }

        page.initialId = page.resolveStateId(document.initialState || "")
        if (page.initialId === "" && page.stateModelRef.count > 0)
            page.initialId = page.stateModelRef.get(0).stateId
        page.activeStateId = page.initialId
        page.selectedStateId = page.initialId
        page.selectedTransitionId = ""
        page.ioBindings = machineIoBindings
        page.ioOutputs = machineIoOutputs
        if (page.ioRouter)
            page.ioRouter.setBindings(page.ioBindings)
        page.dirty = false
        page.revision += 1
        page.synchronizeRunner()
        return true
}

// 默认状态机 = 完整最小示例：IO 启动 → 单轴移动到拍照位 → 采图 → 灰度均值 →
// Modbus TCP 回传 OK/NG → 轴回原点 → 等待下一次启动。
// 与 examples/simple-inspect/machine.json 等价，首次运行用它作为默认配置。
function defaultInspectAction(name) {
    var actions = {
        wait: [
        "var lastOk = getResult(\"inspectionOk\") === true",
        "var lastMean = Number(getResult(\"grayMean\"))",
        "setResult(\"inspectionOk\", false)",
        "if (lastMean >= 0 && getResult(\"grayMean\") !== undefined) {",
        "    setStatus(\"等待启动按钮 · 上次灰度均值: \" + lastMean.toFixed(2)",
        "              + (lastOk ? \" OK\" : \" NG\"))",
        "} else {",
        "    setStatus(\"等待启动按钮\")",
        "}",
        "log(\"等待启动按钮：IO start（modbus1 寄存器 0 bit0）或状态机页发送事件 start\")",
        ].join("\n"),
        move: [
        "moveToPoint(\"photo\")",
        "setResult(\"photoPosition\", motionPositions()[\"X\"])",
        "log(\"拍照位 X: \" + motionPositions()[\"X\"])",
        "raiseEvent(\"moved\")",
        ].join("\n"),
        inspect: [
        "var image = capture(\"camera1\")",
        "if (!image || image.data === undefined) {",
        "    setResult(\"grayMean\", -1)",
        "    setResult(\"inspectionOk\", false)",
        "    setVerdict(\"ng\")",
        "    setStatus(\"采图失败 · NG\")",
        "} else {",
        "    var data = image.data",
        "    var pixelCount = image.width * image.height",
        "    var sum = 0",
        "    for (var i = 0; i < data.length; i += 4)",
        "        sum += data[i] * 0.299 + data[i + 1] * 0.587 + data[i + 2] * 0.114",
        "    var grayMean = pixelCount > 0 ? sum / pixelCount : 0",
        "    var ok = grayMean > 20",
        "    setResult(\"grayMean\", grayMean)",
        "    setResult(\"inspectionOk\", ok)",
        "    setResult(\"imageWidth\", image.width)",
        "    setResult(\"imageHeight\", image.height)",
        "    setVerdict(ok ? \"ok\" : \"ng\")",
        "    setStatus(\"灰度均值: \" + grayMean.toFixed(2) + (ok ? \" · OK\" : \" · NG\"))",
        "    log(\"灰度均值: \" + grayMean.toFixed(2) + (ok ? \" · OK\" : \" · NG\"))",
        "}",
        "raiseEvent(\"inspected\")",
        ].join("\n"),
        report: [
        "var ok = getResult(\"inspectionOk\") === true",
        "var mean = Number(getResult(\"grayMean\"))",
        "if (mean < 0) mean = 0",
        "// Modbus TCP 回传：400 = 判定（1 OK / 0 NG），401 = 灰度均值（取整）",
        "writeRegs(\"modbus1\", 400, [ok ? 1 : 0, Math.round(mean)])",
        "setResult(\"reportedVerdict\", ok ? \"ok\" : \"ng\")",
        "setStatus(\"结果已回传 modbus1[400]=\" + (ok ? 1 : 0) + \" [401]=\" + Math.round(mean))",
        "log(\"结果已回传 modbus1[400]=\" + (ok ? 1 : 0) + \" [401]=\" + Math.round(mean))",
        "raiseEvent(\"reported\")",
        ].join("\n"),
        home: [
        "moveToPoint(\"home\")",
        "setResult(\"homePosition\", motionPositions()[\"X\"])",
        "log(\"回原点 X: \" + motionPositions()[\"X\"])",
        "raiseEvent(\"homed\")",
        ].join("\n"),
    }
    return actions[name] || ""
}

function defaultSimpleInspectDocument() {
    return {
        version: 6,
        name: "单轴取图检测（IO 启动 + Modbus 回传）",
        initialState: "wait",
        states: [
            { id: "wait", title: "等待启动", x: 80, y: 80, entryAction: defaultInspectAction("wait"), exitAction: "" },
            { id: "move", title: "前往拍照位", x: 340, y: 80, entryAction: defaultInspectAction("move"), exitAction: "" },
            { id: "inspect", title: "拍照检测", x: 600, y: 80, entryAction: defaultInspectAction("inspect"), exitAction: "" },
            { id: "report", title: "回传结果", x: 860, y: 80, entryAction: defaultInspectAction("report"), exitAction: "" },
            { id: "home", title: "返回原点", x: 340, y: 300, entryAction: defaultInspectAction("home"), exitAction: "" }
        ],
        transitions: [
            { id: "transition1", from: "wait", to: "move", event: "start", condition: "", action: "", routeOffset: 0 },
            { id: "transition2", from: "move", to: "inspect", event: "moved", condition: "", action: "", routeOffset: 0 },
            { id: "transition3", from: "inspect", to: "report", event: "inspected", condition: "", action: "", routeOffset: 0 },
            { id: "transition4", from: "report", to: "home", event: "reported", condition: "", action: "", routeOffset: 0 },
            { id: "transition5", from: "home", to: "wait", event: "homed", condition: "", action: "", routeOffset: 0 },
        ],
        ioSignals: [
            {
                id: "start_button", name: "启动按钮", connection: "modbus1",
                semantic: "start", eventName: "start", address: 0, bit: 0,
                activeHigh: true, enabled: true, autoResume: true, autoReset: true
            },
            {
                id: "stop_button", name: "停止按钮", connection: "modbus1",
                semantic: "pause", eventName: "", address: 1, bit: 0,
                activeHigh: true, enabled: true, autoResume: false, autoReset: true
            },
            {
                id: "run_button", name: "运行按钮", connection: "modbus1",
                semantic: "resume", eventName: "", address: 2, bit: 0,
                activeHigh: true, enabled: true, autoResume: true, autoReset: true
            }
        ]
    }
}
