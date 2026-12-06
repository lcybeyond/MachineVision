pragma ComponentBehavior: Bound

import QtQuick
import com.lcy.language
import com.lcy.theme
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import com.lcy.algorithmManager
import "../logic/ExportUtils.js" as ExportUtils
import com.lcy.authManager
import "../components"

Item {
    id: root

    signal modifyScriptMgr(int index)

    property int columns: 2
    property int windowCount: 2
    property real rowSpacing: 8
    property real columnSpacing: 8
    property string dashboardMode: "freeform"
    property bool editMode: false
    property bool dashboardInitialized: false
    // 布局改动只存在内存里，必须通过配方页"保存当前状态"才持久化
    property bool layoutDirty: false
    // 操作员常用动作的键盘快捷方式：F5 启动、Shift+F5 停止、Ctrl+Shift+E 切换编辑
    Shortcut {
        sequence: "F5"
        enabled: root.visible && !root.editMode && !root.executionActive
        onActivated: root.executeAll()
    }
    Shortcut {
        sequence: "Shift+F5"
        enabled: root.visible
        onActivated: root.stopAll()
    }
    Shortcut {
        sequence: "Ctrl+Shift+E"
        enabled: root.visible && root.layoutEditable
        onActivated: root.editMode = !root.editMode
    }
    property var scriptMgr: null
    // 状态机脚本引擎在动作线程，QML 不能直接绑定；结果图通过 runner 的镜像属性暴露
    property var executionController: null
    property var stateMachineRunner: null
    // IO 轮询健康状态：PLC 掉线时在顶部显示红条，而不是只留一条日志
    property var ioRouter: null
    property bool ioAlertDismissed: false
    // 当前物料的检测项结果（脚本 addInspectionItem 写入）
    property var inspectionStore: null
    // 生产数据落库状态：数据库断开时，内存队列里的数据退出即丢失
    property var productionStore: null
    property bool storeAlertDismissed: false

    readonly property bool canEditLayout: AuthManager.authenticated
                                          && AuthManager.can("layout.configure")
    // 布局是否可编辑：运行中一律禁止（编辑按钮、快捷键、重置共用这一处真值）
    readonly property bool layoutEditable: canEditLayout && !executionActive
    readonly property int resultCount: stateMachineRunner
                                       && stateMachineRunner.scanResults
                                       ? stateMachineRunner.scanResults.length : 0
    readonly property bool ioAlertVisible: ioRouter !== null
                                          && (ioRouter.lastPollError || "") !== ""
                                          && !ioAlertDismissed
    readonly property bool storeAlertVisible: productionStore !== null
                                             && productionStore.enabled === true
                                             && productionStore.connected !== true
                                             && (productionStore.pendingCount || 0) > 0
                                             && !storeAlertDismissed
    readonly property bool executionActive: (executionController && executionController.mode !== 0)
                                                || (stateMachineRunner && stateMachineRunner.running)

    property int nextWidgetId: 1

    ListModel { id: dashboardModel }

    component ToolbarButton: FluentActionButton {
    }

    Component.onCompleted: {
        Logger.setStatus("运行看板初始化完成")
        Qt.callLater(function() {
            if (!root.dashboardInitialized)
                root.createDefaultDashboard(true)
        })
    }

    function clamp(value, minimum, maximum) {
        return Math.max(minimum, Math.min(maximum, value))
    }

    function numberOr(value, fallback) {
        if (value === undefined || value === null || value === "")
            return fallback
        var number = Number(value)
        return isFinite(number) ? number : fallback
    }

    function widgetIndexById(widgetId) {
        for (var i = 0; i < dashboardModel.count; ++i) {
            if (Number(dashboardModel.get(i).dashboardWidgetId) === Number(widgetId))
                return i
        }
        return -1
    }

    function nextImageSlot() {
        var slot = 0
        for (var i = 0; i < dashboardModel.count; ++i) {
            var index = Number(dashboardModel.get(i).imageSlot)
            if (dashboardModel.get(i).dashboardType === "image" && index >= slot)
                slot = index + 1
        }
        return slot
    }

    // 状态机只有一路结果图：优先显示在布局中编号最小的图像窗口。
    function primaryImageSlot() {
        var firstSlot = -1
        for (var i = 0; i < dashboardModel.count; ++i) {
            var item = dashboardModel.get(i)
            if ((item.dashboardType || item.type) !== "image")
                continue
            var slot = Number(item.imageSlot)
            if (!isFinite(slot))
                continue
            if (firstSlot < 0 || slot < firstSlot)
                firstSlot = slot
        }
        return firstSlot
    }

    function imageEngineForSlot(slot) {
        var imageSlot = Number(slot)
        // 状态机引擎在后台线程，直接给 ImageWindow 绑定会跨线程崩溃；
        // 改绑 runner 的主线程镜像属性（resultImageUrl / verdict）。
        if (stateMachineRunner && stateMachineRunner.loaded
                && imageSlot === primaryImageSlot())
            return stateMachineRunner
        // 窗口脚本引擎可能在脚本工作线程执行；QML 只能绑定主线程镜像
        return scriptMgr ? scriptMgr.viewAt(imageSlot) : null
    }

    function imageWidgetCount() {
        var count = 0
        for (var i = 0; i < dashboardModel.count; ++i) {
            if (dashboardModel.get(i).dashboardType === "image")
                ++count
        }
        return count
    }

    function normalizeImageSlots() {
        var slot = 0
        for (var i = 0; i < dashboardModel.count; ++i) {
            if (dashboardModel.get(i).dashboardType !== "image")
                continue
            if (Number(dashboardModel.get(i).imageSlot) !== slot)
                dashboardModel.setProperty(i, "imageSlot", slot)
            ++slot
        }
    }

    function syncImageWindowCount() {
        normalizeImageSlots()
        windowCount = Math.max(1, imageWidgetCount())
        if (scriptMgr)
            scriptMgr.ensureCount(windowCount + 1)
        // 约定：索引 0..windowCount-1 是各图像窗口，索引 windowCount 是全局脚本引擎
        modifyScriptMgr(windowCount)
    }

    function appendWidget(widgetType, title, x, y, width, height, imageSlot, widgetId) {
        var assignedId = Number(widgetId || 0)
        if (assignedId > 0)
            nextWidgetId = Math.max(nextWidgetId, assignedId + 1)
        else
            assignedId = nextWidgetId++

        layoutDirty = true
        dashboardModel.append({
            dashboardWidgetId: assignedId,
            dashboardType: widgetType,
            dashboardTitle: title,
            dashboardX: Number(x),
            dashboardY: Number(y),
            dashboardWidth: Number(width),
            dashboardHeight: Number(height),
            imageSlot: Number(imageSlot || 0)
        })
    }

    function addWidget(widgetType) {
        if (!layoutEditable)
            return

        var surfaceWidth = dashboardSurface.width > 200 ? dashboardSurface.width : 900
        var surfaceHeight = dashboardSurface.height > 200 ? dashboardSurface.height : 620
        var width = widgetType === "image"
                ? clamp(surfaceWidth * 0.46, 220, 520)
                : clamp(surfaceWidth * 0.46, 300, 540)
        var height = widgetType === "image"
                ? clamp(surfaceHeight * 0.38, 150, 270)
                : clamp(surfaceHeight * 0.36, 170, 280)
        var columnCount = Math.max(1, Math.floor((surfaceWidth - 12) / (width + 10)))
        var slot = dashboardModel.count
        var x = 8 + (slot % columnCount) * (width + 10)
        var y = 8 + Math.floor(slot / columnCount) * (height + 10)
        x = clamp(x, 0, Math.max(0, surfaceWidth - width))
        y = clamp(y, 0, Math.max(0, surfaceHeight - height))

        var imageSlot = 0
        var title = ""
        if (widgetType === "image") {
            imageSlot = nextImageSlot()
            title = "图像窗口 " + (imageSlot + 1)
        } else if (widgetType === "table") {
            title = "运行数据"
        } else {
            title = "状态机状态"
        }
        appendWidget(widgetType, title, x, y, width, height, imageSlot)
        syncImageWindowCount()
    }

    function removeWidget(widgetId) {
        if (!layoutEditable)
            return
        var index = widgetIndexById(widgetId)
        if (index < 0)
            return
        dashboardModel.remove(index)
        layoutDirty = true
        syncImageWindowCount()
    }

    function moveWidget(widgetId, x, y) {
        if (!layoutEditable)
            return
        var index = widgetIndexById(widgetId)
        if (index < 0)
            return
        dashboardModel.setProperty(index, "dashboardX", Number(x))
        dashboardModel.setProperty(index, "dashboardY", Number(y))
        layoutDirty = true
    }

    function resizeWidget(widgetId, width, height) {
        if (!layoutEditable)
            return
        var index = widgetIndexById(widgetId)
        if (index < 0)
            return
        dashboardModel.setProperty(index, "dashboardWidth", Number(width))
        dashboardModel.setProperty(index, "dashboardHeight", Number(height))
        layoutDirty = true
    }

    function clearDashboard() {
        dashboardModel.clear()
        nextWidgetId = 1
    }

    function createDefaultDashboard(force) {
        // 运行中禁止重建看板：会销毁脚本引擎并中断生产。
        // force 只用于启动时初始化（此时还没有生产流程，避免用户手快先点了运行
        // 导致看板永远为空）。
        if (!force && root.executionActive)
            return
        clearDashboard()
        dashboardInitialized = true
        var surfaceWidth = dashboardSurface.width > 200 ? dashboardSurface.width : 900
        var surfaceHeight = dashboardSurface.height > 200 ? dashboardSurface.height : 620
        var gap = 8
        var itemWidth = Math.max(220, (surfaceWidth - gap * 3) / 2)
        // 右栏已承载运行数据/状态机状态，看板默认只有一行图像窗口
        var itemHeight = Math.max(150, surfaceHeight - gap * 2)

        appendWidget("image", "图像窗口 1", gap, gap,
                     itemWidth, itemHeight, 0)
        appendWidget("image", "图像窗口 2", gap * 2 + itemWidth, gap,
                     itemWidth, itemHeight, 1)
        // 运行数据/状态机状态已固定显示在右栏，不再进入可移动看板
        columns = 2
        windowCount = 2
        dashboardMode = "freeform"
        syncImageWindowCount()
        layoutDirty = false
    }

    function createImageGrid(count, columnCount) {
        dashboardInitialized = true
        var safeCount = clamp(Number(count || 1), 1, 16)
        var safeColumns = clamp(Number(columnCount || 2), 1, 6)
        var surfaceWidth = dashboardSurface.width > 200 ? dashboardSurface.width : 900
        var surfaceHeight = dashboardSurface.height > 200 ? dashboardSurface.height : 620
        var rows = Math.ceil(safeCount / safeColumns)
        var gap = 8
        var itemWidth = Math.max(160, (surfaceWidth - gap * (safeColumns + 1)) / safeColumns)
        var itemHeight = Math.max(120, (surfaceHeight - gap * (rows + 1)) / rows)

        clearDashboard()
        for (var i = 0; i < safeCount; ++i) {
            var x = gap + (i % safeColumns) * (itemWidth + gap)
            var y = gap + Math.floor(i / safeColumns) * (itemHeight + gap)
            appendWidget("image", "图像窗口 " + (i + 1), x, y,
                         itemWidth, itemHeight, i)
        }
        columns = safeColumns
        windowCount = safeCount
        dashboardMode = "freeform"
        syncImageWindowCount()
    }

    // 配方保存成功后由 MainContent 调用
    function markLayoutSaved() {
        layoutDirty = false
    }

    // 把当前检测结果导出为 CSV，便于带离设备做报表
    function resultsCsv() {
        var items = root.inspectionStore ? (root.inspectionStore.items || []) : []
        var lines = ["Index,Item,Value,Unit,Result"]
        for (var i = 0; i < items.length; ++i) {
            var item = items[i] || {}
            lines.push([
                i + 1,
                ExportUtils.csvEscape(item.name),
                ExportUtils.csvEscape(item.value),
                ExportUtils.csvEscape(item.unit),
                item.ok === true ? "OK" : "NG"
            ].join(","))
        }
        return lines.join("\n") + "\n"
    }

    function exportResults(url) {
        var path = ExportUtils.localPath(url)
        if (path === "")
            return
        if (FileConfig.writeFile(path, resultsCsv()))
            Logger.setStatus("检测结果已导出：" + path)
        else
            Logger.logError("导出检测结果失败：" + path)
    }

    function layoutConfiguration() {
        var widgets = []
        for (var i = 0; i < dashboardModel.count; ++i) {
            var item = dashboardModel.get(i)
            widgets.push({
                id: Number(item.dashboardWidgetId),
                type: item.dashboardType,
                title: item.dashboardTitle,
                x: Number(item.dashboardX),
                y: Number(item.dashboardY),
                width: Number(item.dashboardWidth),
                height: Number(item.dashboardHeight),
                imageIndex: Number(item.imageSlot)
            })
        }
        return {
            mode: dashboardMode,
            columns: columns,
            windowCount: windowCount,
            rowSpacing: rowSpacing,
            columnSpacing: columnSpacing,
            widgets: widgets
        }
    }

    function applyLayoutConfiguration(configuration) {
        dashboardInitialized = true
        editMode = false
        layoutDirty = false
        if (!configuration) {
            createDefaultDashboard()
            layoutDirty = false
            return
        }

        columns = clamp(numberOr(configuration.columns, 2), 1, 6)
        rowSpacing = numberOr(configuration.rowSpacing, 8)
        columnSpacing = numberOr(configuration.columnSpacing, 8)
        dashboardMode = configuration.mode || "freeform"

        var widgets = configuration.widgets
        if (widgets && widgets.length > 0) {
            clearDashboard()
            var highestId = 0
            for (var i = 0; i < widgets.length; ++i) {
                var widget = widgets[i] || {}
                // 看板只承载图像窗口；运行数据/状态机状态固定在右栏
                if (widget.type !== undefined && widget.type !== "image")
                    continue
                var id = Number(widget.id || (i + 1))
                highestId = Math.max(highestId, id)
                appendWidget("image",
                             widget.title || ("图像窗口 " + (Number(widget.imageIndex || i) + 1)),
                             numberOr(widget.x, 8), numberOr(widget.y, 8),
                             Math.max(160, numberOr(widget.width, 360)),
                             Math.max(120, numberOr(widget.height, 220)),
                             numberOr(widget.imageIndex, 0), id)
            }
            nextWidgetId = highestId + 1
            syncImageWindowCount()
            layoutDirty = false
            return
        }

        createDefaultDashboard()
        layoutDirty = false
    }

    function executeAll() {
        if (editMode)
            return
        if (stateMachineRunner && stateMachineRunner.loaded) {
            if (!stateMachineRunner.start()) {
                Logger.logError("流程启动失败：" + stateMachineRunner.lastError)
                return
            }
            Logger.append("状态机流程已启动，当前状态："
                          + stateMachineRunner.currentStateTitle
                          + "。只有状态进入动作、迁移事件或已启用的阵列表才会驱动相机和电机。")
            return
        }
        if (!scriptMgr)
            return
        if (executionController) {
            if (executionController.mode === 0)
                executionController.start()
            if (!executionController.waitForExecute(-1))
                return
        }
        Logger.clear()
        for (var i = 0; i < windowCount; i++) {
            if (executionController && !executionController.waitForExecute(-1))
                return
            var key = "Algo" + i
            var fileName = FileConfig.loadSetting(key)
            var code = fileName === ""
                    ? ""
                    : FileConfig.readFile(FileConfig.scriptDir() + "/" + fileName)
            if (code !== "")
                scriptMgr.runWindowScript(i, code)
        }
    }

    function stopAll() {
        if (stateMachineRunner)
            stateMachineRunner.stop()
        if (executionController)
            executionController.stop()
        if (!scriptMgr)
            return
        for (var i = 0; i < windowCount; i++)
            scriptMgr.stopWindowScript(i)
    }

    Connections {
        target: root.stateMachineRunner
        function onRunningChanged() {
            if (root.stateMachineRunner.running && root.editMode)
                root.editMode = false
        }
    }

    Connections {
        target: root.productionStore
        // 队列清空后重置"已忽略"，下次积压重新提示
        function onPendingCountChanged() {
            if (!root.productionStore)
                return
            if ((root.productionStore.pendingCount || 0) === 0)
                root.storeAlertDismissed = false
        }
    }

    Connections {
        target: root.ioRouter
        function onPollFailed(connection, error) {
            root.ioAlertDismissed = false
        }
    }

    FileDialog {
        id: exportResultsDialog
        title: Language.text("导出检测结果")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "csv"
        nameFilters: [Language.text("CSV 文件") + " (*.csv)"]
        onAccepted: root.exportResults(selectedFile)
    }

    Menu {
        id: addWidgetMenu
        width: 190
        x: Math.max(8, root.width - 460)
        y: 52
        padding: 4

        background: Rectangle {
            color: Theme.surfaceRaised
            radius: Theme.controlRadius
            border.width: 1
            border.color: Theme.borderStrong
        }

        FluentMenuItem {
            text: Language.text("图像窗口")
            iconName: "camera"
            onTriggered: root.addWidget("image")
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 10

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 8

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 46
                radius: Theme.radius
                color: Theme.panel
                border.width: 1
                border.color: Theme.border

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 10
                    spacing: 8

                    Rectangle {
                        Layout.preferredWidth: 68
                        Layout.preferredHeight: 26
                        radius: Theme.controlRadius
                        color: root.executionActive ? Theme.successSoft : Theme.surfaceAlt
                        border.width: 1
                        border.color: root.executionActive ? Theme.success : Theme.border

                        RowLayout {
                            anchors.centerIn: parent
                            spacing: 5

                            Rectangle {
                                Layout.preferredWidth: 7
                                Layout.preferredHeight: 7
                                radius: 3.5
                                color: root.executionActive ? Theme.success : Theme.neutral
                            }
                            Label {
                                text: root.executionActive ? Language.text("运行中") : Language.text("就绪")
                                color: root.executionActive ? Theme.success : Theme.textSecondary
                                font.pixelSize: 10
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                    Label {
                        text: Language.text("运行看板")
                        color: Theme.textPrimary
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                    }
                    Label {
                        Layout.fillWidth: true
                        text: root.editMode ? Language.text("编辑布局") : Language.text("生产视图")
                        color: root.editMode ? Theme.warning : Theme.textMuted
                        font.pixelSize: 10
                        horizontalAlignment: Text.AlignRight
                    }

                        ToolbarButton {
                            label: Language.text("导出结果")
                            available: root.resultCount > 0
                            onClicked: exportResultsDialog.open()
                        }

                    ToolbarButton {
                        label: root.editMode ? Language.text("完成") : Language.text("编辑")
                        ToolTip.visible: hovered
                        ToolTip.delay: 600
                        ToolTip.text: "Ctrl+Shift+E"
                        iconName: root.editMode ? "check" : "edit"
                        primary: root.editMode
                        available: root.layoutEditable
                        onClicked: root.editMode = !root.editMode
                    }

                    ToolbarButton {
                        label: Language.text("添加")
                        iconName: "plus"
                        visible: root.editMode
                        onClicked: addWidgetMenu.open()
                    }

                    ToolbarButton {
                        label: Language.text("重置")
                        iconName: "refresh"
                        visible: root.editMode
                        available: root.layoutEditable
                        onClicked: {
                            if (!root.layoutEditable)
                                return
                            root.createDefaultDashboard()
                        }
                    }
                }
            }

            FluentInfoBar {
                Layout.fillWidth: true
                visible: root.ioAlertVisible
                severity: "error"
                title: Language.text("IO 映射已失效")
                message: root.ioRouter ? root.ioRouter.lastPollError : ""
                onClosed: root.ioAlertDismissed = true
            }

            FluentInfoBar {
                Layout.fillWidth: true
                visible: root.layoutDirty
                severity: "warning"
                title: Language.text("运行布局未保存")
                message: Language.text("布局改动只在内存中；到「配方」页用「保存当前状态」写入配方，否则重启后丢失。")
                closable: false
            }

            FluentInfoBar {
                Layout.fillWidth: true
                visible: root.storeAlertVisible
                severity: "warning"
                title: Language.text("生产数据未写入数据库")
                message: Language.text("数据库未连接，待写入 ")
                         + (root.productionStore ? root.productionStore.pendingCount : 0)
                         + Language.text(" 条；退出应用将丢失。")
                onClosed: root.storeAlertDismissed = true
            }

            Rectangle {
                id: dashboardSurface
                objectName: "dashboardSurface"
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: Theme.radius
                color: Theme.surface
                border.width: 1
                border.color: root.editMode ? Theme.borderStrong : Theme.border
                clip: true

                Repeater {
                    model: dashboardModel

                    RunDashboardWidget {
                        required property int dashboardWidgetId
                        required property string dashboardType
                        required property string dashboardTitle
                        required property real dashboardX
                        required property real dashboardY
                        required property real dashboardWidth
                        required property real dashboardHeight
                        required property int imageSlot

                        x: dashboardX
                        y: dashboardY
                        width: dashboardWidth
                        height: dashboardHeight
                        widgetType: dashboardType
                        widgetTitle: dashboardTitle
                        editMode: root.editMode
                        imageIndex: imageSlot
                        imageEngine: root.imageEngineForSlot(imageSlot)
                        dataSource: root.stateMachineRunner
                        resultStore: root.inspectionStore

                        onMoveRequested: function(x, y) {
                            root.moveWidget(dashboardWidgetId, x, y)
                        }
                        onResizeRequested: function(width, height) {
                            root.resizeWidget(dashboardWidgetId, width, height)
                        }
                        onRemoveRequested: root.removeWidget(dashboardWidgetId)
                    }
                }

                Label {
                    anchors.centerIn: parent
                    visible: dashboardModel.count === 0
                    text: Language.text("暂无运行组件")
                    color: Theme.textMuted
                    font.pixelSize: 12
                }
            }
        }

        Rectangle {
            Layout.preferredWidth: 280
            Layout.fillHeight: true
            color: Theme.panel
            radius: Theme.radius
            border.color: Theme.border
            border.width: 1

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 10
                spacing: 10

                Label {
                    text: Language.text("操作控制")
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    color: Theme.textPrimary
                    Layout.bottomMargin: 2
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    FluentButton {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 44
                        label: root.stateMachineRunner && root.stateMachineRunner.loaded
                               ? Language.text("运行流程") : Language.text("执行全部")
                        iconName: "run"
                        kind: "primary"
                        available: !root.editMode && !root.executionActive
                        onClicked: root.executeAll()
                        ToolTip.visible: hovered
                        ToolTip.delay: 600
                        ToolTip.text: "F5"
                    }

                    FluentButton {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 40
                        label: Language.text("停止全部")
                        iconName: "stop"
                        kind: "danger"
                        onClicked: root.stopAll()
                        ToolTip.visible: hovered
                        ToolTip.delay: 600
                        ToolTip.text: "Shift+F5"
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: Language.text("F5 运行 · Shift+F5 停止 · Ctrl+Shift+E 编辑布局")
                    color: Theme.textMuted
                    font.pixelSize: 10
                    wrapMode: Text.Wrap
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.border
                }

                // 运行数据 / 状态机状态：复用运行看板里已有的部件，
                // 竖直排列在原日志输出的位置
                RunDashboardWidget {
                    objectName: "sidebarRunDataWidget"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 170
                    widgetType: "table"
                    widgetTitle: Language.text("运行数据")
                    editMode: false
                    resultStore: root.inspectionStore
                }

                RunDashboardWidget {
                    objectName: "sidebarMachineStateWidget"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 170
                    widgetType: "state"
                    widgetTitle: Language.text("状态机状态")
                    editMode: false
                    dataSource: root.stateMachineRunner
                }
            }
        }
    }
}
