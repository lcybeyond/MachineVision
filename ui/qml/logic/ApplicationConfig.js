.pragma library

// 整机配置的采集与应用：从 MainContent 抽出，避免页面装配代码与序列化逻辑混在一起。
// 所有外部对象（管理器、页面、FileConfig/Logger 单例）都由调用方显式传入，方便单独测试。

function captureCameras(page) {
    var result = []
    var names = page.cameraManager.cameraNames()
    for (var i = 0; i < names.length; ++i) {
        var info = page.cameraManager.cameraInfo(names[i])
        if (!info || info.available !== true)
            continue
        result.push({
            name: names[i],
            providerId: info.providerId || "builtin.simulator",
            deviceId: info.deviceId || "",
            parameters: info.parameters || {},
            autoConnect: info.connected === true
        })
    }
    return result
}

function captureAlgorithms(page) {
    var result = []
    var algorithms = page.algorithmManager.algorithms || []
    for (var i = 0; i < algorithms.length; ++i) {
        var algorithm = algorithms[i]
        var item = {
            name: algorithm.name || "",
            type: algorithm.algorithmType || "default"
        }
        if (algorithm.threshold !== undefined)
            item.threshold = Number(algorithm.threshold)
        result.push(item)
    }
    return result
}

function captureScripts(page, fileConfig) {
    var windows = []
    for (var i = 0; i < page.runPage.windowCount; ++i) {
        var key = "Algo" + i
        var fileName = fileConfig.loadSetting(key)
        var source = fileName === ""
                ? "" : fileConfig.readFile(fileConfig.scriptDir() + "/" + fileName)
        windows.push({ index: i, fileName: fileName, source: source })
    }
    return {
        global: page.scriptPage.scriptText(),
        windows: windows
    }
}

function captureConfiguration(page, fileConfig) {
    return {
        schemaVersion: 1,
        cameras: captureCameras(page),
        connections: page.connectionPage.snapshotConnections(),
        algorithms: captureAlgorithms(page),
        scripts: captureScripts(page, fileConfig),
        variables: page.globalVariableManager.variables,
        layout: page.runPage.layoutConfiguration(),
        execution: {
            autoResumeOnHoldClear: page.executionController.autoResumeOnHoldClear
        },
        motion: {
            axes: page.motionManager.axes,
            points: page.motionManager.points
        },
        stateMachine: page.stateMachinePage.machineDocument()
    }
}

function applyVariables(page, items, fileConfig) {
    var manager = page.globalVariableManager
    var existing = manager.variables || []
    var existingNames = []
    for (var i = 0; i < existing.length; ++i)
        existingNames.push(String(existing[i].name || ""))
    for (var existingIndex = 0; existingIndex < existingNames.length; ++existingIndex) {
        if (existingNames[existingIndex] !== "")
            manager.removeVariable(existingNames[existingIndex])
    }
    var variables = items || []
    for (var j = 0; j < variables.length; ++j) {
        var item = variables[j]
        if (item.name)
            manager.addVariable(item.name, item.type || "string", item.value)
    }
    manager.saveToFile(fileConfig.scriptDir() + "/GlobalVars.json")
}

function applyCameras(page, items) {
    var cameraManager = page.cameraManager
    var existing = cameraManager.cameraNames()
    for (var i = 0; i < existing.length; ++i)
        cameraManager.removeCamera(existing[i])

    var cameras = items || []
    for (var j = 0; j < cameras.length; ++j) {
        var item = cameras[j]
        if (!item.name)
            continue
        var camera = cameraManager.createCamera(item.name,
                                                item.providerId || "builtin.simulator",
                                                item.deviceId || "",
                                                item.parameters || {})
        if (camera && item.autoConnect === true)
            cameraManager.connectCamera(item.name)
    }
}

function applyAlgorithms(page, items, logger) {
    var algorithmManager = page.algorithmManager
    while (algorithmManager.algorithmCount > 0)
        algorithmManager.removeAlgorithmAt(0)
    var algorithms = items || []
    for (var i = 0; i < algorithms.length; ++i) {
        var item = algorithms[i]
        var algorithm = algorithmManager.createAlgorithm(item.name || ("算法" + (i + 1)),
                                                          item.type || "default")
        if (!algorithm) {
            logger.logError("整机配方：算法创建失败 - "
                            + (algorithmManager.lastError || item.type || "default"))
            continue
        }
        if (item.threshold !== undefined)
            algorithm.threshold = Number(item.threshold)
    }
}

function applyScripts(page, scripts, fileConfig) {
    if (!scripts)
        return
    page.scriptPage.setScriptText(scripts.global || "")
    var windows = scripts.windows || []
    for (var i = 0; i < windows.length; ++i) {
        var item = windows[i]
        var index = Number(item.index)
        if (isNaN(index) || index < 0)
            continue
        var key = "Algo" + index
        var fileName = item.fileName || ("algo" + index + ".js")
        fileConfig.saveSetting(key, fileName)
        fileConfig.writeFile(fileConfig.scriptDir() + "/" + fileName, item.source || "")
    }
}

function applyMotion(page, configuration, logger) {
    if (!configuration || !configuration.axes)
        return true
    if (!page.motionManager.saveConfiguration(configuration.axes || [],
                                              configuration.points || [])) {
        logger.logError("整机配方：运动配置恢复失败 - " + page.motionManager.lastError)
        return false
    }
    return true
}

function applyStateMachine(page, document, fileConfig) {
    if (!document)
        return false
    var path = page.stateMachinePage.machinePath()
    if (!fileConfig.writeFile(path, JSON.stringify(document, null, 2)))
        return false
    page.stateMachinePage.loadMachine()
    return true
}

function applyConfiguration(page, configuration, fileConfig, logger) {
    if (!configuration)
        return false

    page.executionController.stop()
    page.stateMachineRunner.stop()
    page.runPage.stopAll()

    page.runPage.applyLayoutConfiguration(configuration.layout || {})
    // 与 RunPage 的约定一致：窗口引擎 + 1 个全局脚本引擎
    page.scriptManagerInstance.ensureCount(page.runPage.windowCount + 1)
    applyVariables(page, configuration.variables || [], fileConfig)
    page.connectionPage.replaceConnections(configuration.connections || [])
    applyCameras(page, configuration.cameras || [])
    applyAlgorithms(page, configuration.algorithms || [], logger)
    applyScripts(page, configuration.scripts || {}, fileConfig)
    var execution = configuration.execution || {}
    page.executionController.autoResumeOnHoldClear = execution.autoResumeOnHoldClear !== false
    if (!applyMotion(page, configuration.motion, logger)) {
        logger.logError("整机配方：运动配置恢复失败")
        return false
    }
    if (!applyStateMachine(page, configuration.stateMachine, fileConfig)) {
        logger.logError("整机配方：状态机配置恢复失败")
        return false
    }

    logger.setStatus("整机配方已应用")
    return true
}
