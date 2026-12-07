pragma ComponentBehavior: Bound

import QtQuick
import com.lcy.language
import com.lcy.theme
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import com.lcy.authManager
import "../components"
import "../logic/ExportUtils.js" as ExportUtils

Item {
    id: root

    signal recipeApplied(string recipeName, string productCode)
    signal recipeSaved()

    property var recipeMgr: null
    property var captureConfiguration: null
    property var applyConfiguration: null
    property string selectedRecipeId: ""
    property string statusText: "选择一个产品配方，或用当前状态新建配方"
    property var currentRecipe: null
    // 最近一次"对比当前配置"的结果
    property var diffRows: []
    readonly property bool canEdit: AuthManager.authenticated
                                    && AuthManager.can("recipe.edit")
    readonly property bool canPublish: AuthManager.authenticated
                                       && AuthManager.can("recipe.publish")

    readonly property var currentConfiguration: currentRecipe
                                                 ? (currentRecipe.configuration || {}) : ({})
    readonly property int cameraCount: (currentConfiguration.cameras || []).length
    readonly property int connectionCount: (currentConfiguration.connections || []).length
    readonly property int algorithmCount: (currentConfiguration.algorithms || []).length
    readonly property int variableCount: (currentConfiguration.variables || []).length
    readonly property int stateCount: currentConfiguration.stateMachine
                                      ? (currentConfiguration.stateMachine.states || []).length : 0
    readonly property int windowScriptCount: currentConfiguration.scripts
                                             ? (currentConfiguration.scripts.windows || []).length : 0

    ListModel { id: recipeModel }

    component ActionButton: FluentActionButton {
    }

    component DetailField: FluentTextField {
        Layout.fillWidth: true
        Layout.preferredHeight: 32
        font.pixelSize: 11
    }

    component Metric: Rectangle {
        id: metric

        property string title: ""
        property string value: "0"

        Layout.fillWidth: true
        Layout.preferredHeight: 58
        color: Theme.panel
        radius: Theme.radius
        border.color: Theme.border

        ColumnLayout {
            anchors.centerIn: parent
            spacing: 2
            Label {
                Layout.alignment: Qt.AlignHCenter
                text: metric.value
                color: Theme.textPrimary
                font.pixelSize: 18
                font.weight: Font.DemiBold
            }
            Label {
                Layout.alignment: Qt.AlignHCenter
                text: metric.title
                color: Theme.textMuted
                font.pixelSize: 9
            }
        }
    }

    function shortTimestamp(value) {
        var text = String(value || "")
        if (text.length >= 16)
            return text.substring(0, 10) + " " + text.substring(11, 16)
        return text
    }

    function reloadRecipes() {
        recipeModel.clear()
        if (!recipeMgr)
            return
        var recipes = recipeMgr.recipes
        for (var i = 0; i < recipes.length; ++i) {
            var recipe = recipes[i]
            recipeModel.append({
                recipeId: recipe.id,
                recipeName: recipe.name,
                productCode: recipe.productCode || "",
                updatedAt: recipe.updatedAt || "",
                status: recipe.status || "draft",
                version: Number(recipe.version || 0)
            })
        }
    }

    function selectRecipe(recipeId) {
        if (!recipeMgr)
            return
        var recipe = root.canEdit ? recipeMgr.loadRecipe(recipeId)
                                  : recipeMgr.loadRecipeForRun(recipeId)
        if (!recipe || !recipe.configuration) {
            statusText = recipeMgr.lastError || "配方内容无效"
            return
        }
        selectedRecipeId = recipeId
        currentRecipe = recipe
        recipeNameField.text = recipe.name || ""
        productCodeField.text = recipe.productCode || ""
        descriptionField.text = recipe.description || ""
        statusText = "已读取配方，应用后才会切换设备配置"
    }

    function newRecipe() {
        if (!AuthManager.can("recipe.edit")) {
            statusText = "当前用户无权新建配方"
            return
        }
        selectedRecipeId = ""
        currentRecipe = null
        recipeNameField.text = ""
        productCodeField.text = ""
        descriptionField.text = ""
        statusText = "输入名称后，可将当前整机状态保存为新配方"
    }

    function saveFromCurrentState() {
        if (!AuthManager.can("recipe.edit")) {
            statusText = "当前用户无权编辑配方"
            return
        }
        if (!recipeMgr) {
            statusText = "配方管理器不可用"
            return
        }
        if (!captureConfiguration) {
            statusText = "当前配置快照接口不可用"
            return
        }
        var configuration = captureConfiguration()
        if (!configuration || Object.keys(configuration).length === 0) {
            statusText = "当前配置为空，无法保存配方"
            return
        }
        var id = recipeMgr.saveRecipe(selectedRecipeId,
                                      recipeNameField.text,
                                      productCodeField.text,
                                      descriptionField.text,
                                      configuration)
        if (id === "") {
            statusText = recipeMgr.lastError
            return
        }
        selectedRecipeId = id
        recipeSaved()
        statusText = "整机配方已保存"
        reloadRecipes()
        selectRecipe(id)
    }

    function applySelectedRecipe() {
        if (!currentRecipe || !currentRecipe.configuration) {
            statusText = "请先选择配方"
            return
        }
        if (!applyConfiguration) {
            statusText = "整机配置恢复接口不可用"
            return
        }
        if (!recipeMgr.canApplyRecipe(selectedRecipeId)) {
            statusText = recipeMgr.lastError || "该配方尚未发布，不能投入生产"
            return
        }
        if (!applyConfiguration(currentRecipe.configuration)) {
            statusText = "配方恢复失败，请查看日志"
            return
        }
        statusText = "配方已应用：" + (currentRecipe.name || "")
        recipeApplied(currentRecipe.name || "", currentRecipe.productCode || "")
    }

    function exportSelectedRecipe(url) {
        if (!recipeMgr || selectedRecipeId === "")
            return
        var path = ExportUtils.localPath(url)
        if (path === "")
            return
        statusText = recipeMgr.exportRecipe(selectedRecipeId, path)
                ? "配方已导出：" + path
                : (recipeMgr.lastError || "导出失败")
    }

    function importRecipeFile(url) {
        if (!recipeMgr)
            return
        var path = ExportUtils.localPath(url)
        if (path === "")
            return
        var id = recipeMgr.importRecipe(path)
        if (id === "") {
            statusText = recipeMgr.lastError || "导入失败"
            return
        }
        reloadRecipes()
        selectRecipe(id)
        statusText = "配方已导入，状态为草稿，请核对后发布"
    }

    function sectionLabel(key) {
        var labels = {
            "cameras": Language.text("相机"),
            "connections": Language.text("设备连接"),
            "algorithms": Language.text("算法"),
            "variables": Language.text("全局变量"),
            "scripts": Language.text("脚本"),
            "layout": Language.text("运行布局"),
            "motion": Language.text("运动配置"),
            "stateMachine": Language.text("状态机"),
            "execution": Language.text("执行设置")
        }
        return labels[key] || key
    }

    function statusLabel(status) {
        if (status === "same") return Language.text("相同")
        if (status === "added") return Language.text("新增")
        if (status === "removed") return Language.text("删除")
        return Language.text("修改")
    }

    function statusColor(status) {
        if (status === "same") return Theme.textMuted
        if (status === "added") return Theme.success
        if (status === "removed") return Theme.danger
        return Theme.warning
    }

    function diffSelectedRecipe() {
        if (!currentRecipe || !captureConfiguration || !recipeMgr)
            return
        var current = captureConfiguration()
        if (!current || typeof current !== "object") {
            statusText = "当前配置不可用，无法对比"
            return
        }
        diffRows = recipeMgr.compareConfiguration(current, currentRecipe.configuration || {})
        diffPopup.open()
    }

    function duplicateSelectedRecipe() {
        if (!AuthManager.can("recipe.edit")) {
            statusText = "当前用户无权复制配方"
            return
        }
        if (!recipeMgr || selectedRecipeId === "") {
            statusText = "请先选择配方"
            return
        }
        var name = recipeNameField.text.trim()
        var newId = recipeMgr.duplicateRecipe(selectedRecipeId,
                                              name === "" ? "配方副本" : name + " 副本")
        if (newId === "") {
            statusText = recipeMgr.lastError
            return
        }
        reloadRecipes()
        selectRecipe(newId)
        statusText = "配方副本已创建"
    }

    function deleteSelectedRecipe() {
        if (!AuthManager.can("recipe.edit")) {
            statusText = "当前用户无权删除配方"
            return
        }
        if (!recipeMgr || selectedRecipeId === "") {
            statusText = "请先选择配方"
            return
        }
        if (!recipeMgr.deleteRecipe(selectedRecipeId)) {
            statusText = recipeMgr.lastError
            return
        }
        newRecipe()
        reloadRecipes()
        statusText = "配方已删除"
    }

    function publishSelectedRecipe() {
        if (!AuthManager.can("recipe.publish")) {
            statusText = "当前用户无权发布配方"
            return
        }
        if (!recipeMgr.publishRecipe(selectedRecipeId)) {
            statusText = recipeMgr.lastError
            return
        }
        statusText = "配方已发布，操作员现在可以使用"
        reloadRecipes()
        selectRecipe(selectedRecipeId)
    }

    Component.onCompleted: reloadRecipes()

    Connections {
        target: root.recipeMgr
        function onRecipesChanged() { root.reloadRecipes() }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 46
            color: Theme.surface

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 10

                Label {
                    text: Language.text("整机配方")
                    color: Theme.textPrimary
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                Label {
                    Layout.fillWidth: true
                    text: Language.status(root.statusText)
                    color: Theme.textSecondary
                    font.pixelSize: 10
                    elide: Text.ElideRight
                }
                ActionButton {
                    label: Language.text("刷新")
                    onClicked: {
                        if (root.recipeMgr)
                            root.recipeMgr.refresh()
                        root.reloadRecipes()
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 8
            spacing: 8

            Rectangle {
                Layout.preferredWidth: 255
                Layout.fillHeight: true
                color: Theme.panel
                radius: Theme.radiusLarge
                border.color: Theme.border

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 9
                    spacing: 7

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            text: Language.text("产品配方")
                            color: Theme.textPrimary
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                        ActionButton {
                            label: Language.text("新建")
                            visible: root.canEdit
                            onClicked: root.newRecipe()
                        }
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        model: recipeModel
                        clip: true
                        spacing: 5

                        delegate: Rectangle {
                            id: recipeRow
                            required property string recipeId
                            required property string recipeName
                            required property string productCode
                            required property string status
                            required property int version
                            required property string updatedAt
                            width: ListView.view.width
                            height: 58
                            radius: Theme.radius
                            color: root.selectedRecipeId === recipeId
                                   ? Theme.accentSoft : (itemHover.containsMouse ? Theme.surfaceRaised : Theme.panel)
                            border.color: root.selectedRecipeId === recipeId
                                          ? Theme.accent : Theme.border

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 2

                                Label {
                                    Layout.fillWidth: true
                                    text: recipeRow.recipeName
                                    color: Theme.textPrimary
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: recipeRow.productCode === "" ? Language.text("未设置料号") : recipeRow.productCode
                                    color: Theme.textMuted
                                    font.pixelSize: 9
                                    elide: Text.ElideRight
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: (recipeRow.status === "published" ? Language.text("已发布 v") : Language.text("草稿 v"))
                                          + recipeRow.version + " · " + root.shortTimestamp(recipeRow.updatedAt)
                                    color: recipeRow.status === "published" ? Theme.success : Theme.warning
                                    font.pixelSize: 8
                                    elide: Text.ElideRight
                                }
                            }

                            MouseArea {
                                id: itemHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.selectRecipe(recipeRow.recipeId)
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: recipeModel.count === 0
                        text: Language.text("还没有整机配方")
                        color: Theme.textMuted
                        font.pixelSize: 10
                        horizontalAlignment: Text.AlignHCenter
                    }

                    Label {
                        Layout.fillWidth: true
                        text: root.recipeMgr ? root.recipeMgr.storageDirectory : ""
                        color: Theme.textMuted
                        font.pixelSize: 8
                        elide: Text.ElideMiddle
                        visible: text !== ""
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Theme.panel
                radius: Theme.radiusLarge
                border.color: Theme.border

                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 14
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                    ColumnLayout {
                        id: detailColumn
                        width: parent.availableWidth
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                Layout.fillWidth: true
                                text: root.selectedRecipeId === "" ? Language.text("新建整机配方") : Language.text("配方详情")
                                color: Theme.textPrimary
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            ActionButton {
                                label: Language.text("载入并应用")
                                primary: true
                                enabledButton: root.currentRecipe !== null
                                onClicked: root.applySelectedRecipe()
                            }
                            ActionButton {
                                label: Language.text("对比当前")
                                enabledButton: root.currentRecipe !== null
                                        && root.captureConfiguration !== null
                                onClicked: root.diffSelectedRecipe()
                            }
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            rowSpacing: 7
                            columnSpacing: 10

                            Label { text: Language.text("配方名称"); color: Theme.textSecondary; font.pixelSize: 10 }
                            DetailField {
                                id: recipeNameField
                                objectName: "recipeNameField"
                                placeholderText: Language.text("例如：A 型壳体检测")
                                readOnly: !root.canEdit
                            }
                            Label { text: Language.text("产品料号"); color: Theme.textSecondary; font.pixelSize: 10 }
                            DetailField {
                                id: productCodeField
                                objectName: "productCodeField"
                                placeholderText: Language.text("例如：PART-A-001")
                                readOnly: !root.canEdit
                            }
                            Label { text: Language.text("说明"); color: Theme.textSecondary; font.pixelSize: 10 }
                            DetailField {
                                id: descriptionField
                                objectName: "descriptionField"
                                placeholderText: Language.text("该产品使用的工艺、治具或注意事项")
                                readOnly: !root.canEdit
                            }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

                        Label {
                            text: Language.text("当前配方包含的配置")
                            color: Theme.textSecondary
                            font.pixelSize: 10
                            font.weight: Font.DemiBold
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 3
                            rowSpacing: 8
                            columnSpacing: 8

                            Metric { title: Language.text("相机"); value: String(root.cameraCount) }
                            Metric { title: Language.text("设备连接"); value: String(root.connectionCount) }
                            Metric { title: Language.text("算法"); value: String(root.algorithmCount) }
                            Metric { title: Language.text("全局变量"); value: String(root.variableCount) }
                            Metric { title: Language.text("状态机节点"); value: String(root.stateCount) }
                            Metric { title: Language.text("窗口脚本"); value: String(root.windowScriptCount) }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 4
                            Layout.rightMargin: 4
                            spacing: 8

                            ActionButton {
                                label: Language.text("保存当前状态")
                                primary: true
                                visible: root.canEdit
                                onClicked: root.saveFromCurrentState()
                            }
                            ActionButton {
                                label: Language.text("发布")
                                visible: root.canPublish && root.currentRecipe !== null
                                         && String(root.currentRecipe.status || "draft") !== "published"
                                onClicked: root.publishSelectedRecipe()
                            }
                            ActionButton {
                                label: Language.text("复制")
                                visible: root.canEdit
                                enabledButton: root.currentRecipe !== null
                                onClicked: root.duplicateSelectedRecipe()
                            }
                            ActionButton {
                                label: Language.text("导出")
                                visible: root.canEdit
                                enabledButton: root.selectedRecipeId !== ""
                                onClicked: exportDialog.open()
                            }
                            ActionButton {
                                label: Language.text("导入")
                                visible: root.canEdit
                                onClicked: importDialog.open()
                            }
                            Item { Layout.fillWidth: true }
                            ActionButton {
                                label: Language.text("删除配方")
                                danger: true
                                visible: root.canEdit
                                enabledButton: root.selectedRecipeId !== ""
                                onClicked: deleteConfirm.open()
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: Language.text("“保存当前状态”会采集当前相机参数、设备连接、算法、脚本、全局变量、布局、状态机和 IO 映射。")
                            color: Theme.textMuted
                            font.pixelSize: 9
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
    }

    FileDialog {
        id: exportDialog
        title: Language.text("导出整机配方")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: [Language.text("整机配方") + " (*.json)"]
        onAccepted: root.exportSelectedRecipe(selectedFile)
    }

    FileDialog {
        id: importDialog
        title: Language.text("导入整机配方")
        fileMode: FileDialog.OpenFile
        nameFilters: [Language.text("整机配方") + " (*.json)"]
        onAccepted: root.importRecipeFile(selectedFile)
    }

    Popup {
        id: diffPopup

        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.durationFast
                              easing.type: Easing.OutCubic }
        }
        exit: Transition {
            NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.durationFast
                              easing.type: Easing.InCubic }
        }
        anchors.centerIn: Overlay.overlay
        width: 560
        modal: true
        closePolicy: Popup.CloseOnEscape
        padding: 16

        background: Rectangle {
            color: Theme.surfaceRaised
            radius: Theme.radius
            border.width: 1
            border.color: Theme.borderStrong
        }

        contentItem: ColumnLayout {
            spacing: 8

            Label {
                text: Language.text("配置对比")
                color: Theme.textPrimary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSubtitle
                font.weight: Font.DemiBold
            }
            Label {
                Layout.fillWidth: true
                text: Language.text("左列为配方相对当前配置的变化；应用后除“相同”外都会被覆盖。")
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            }

            Repeater {
                model: root.diffRows
                delegate: RowLayout {
                    id: diffRow
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 10

                    Label {
                        Layout.preferredWidth: 96
                        text: root.sectionLabel(diffRow.modelData.key)
                        color: Theme.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontBody
                    }
                    Label {
                        Layout.preferredWidth: 46
                        text: root.statusLabel(diffRow.modelData.status)
                        color: root.statusColor(diffRow.modelData.status)
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontCaption
                        font.weight: Font.DemiBold
                    }
                    Label {
                        Layout.fillWidth: true
                        text: diffRow.modelData.detail || ""
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontCaption
                        elide: Text.ElideRight
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                FluentButton {
                    label: Language.text("关闭")
                    onClicked: diffPopup.close()
                }
            }
        }
    }

    Popup {
        id: deleteConfirm

        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.durationFast
                              easing.type: Easing.OutCubic }
        }
        exit: Transition {
            NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.durationFast
                              easing.type: Easing.InCubic }
        }
        anchors.centerIn: Overlay.overlay
        width: 330
        modal: true
        closePolicy: Popup.CloseOnEscape
        padding: 16

        contentItem: ColumnLayout {
            spacing: 12
            Label {
                Layout.fillWidth: true
                text: Language.text("确定删除当前配方？")
                color: Theme.textPrimary
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }
            Label {
                Layout.fillWidth: true
                text: Language.text("只会删除配方文件，不会修改当前正在运行的设备配置。")
                color: Theme.textSecondary
                font.pixelSize: 10
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                ActionButton {
                    label: Language.text("取消")
                    onClicked: deleteConfirm.close()
                }
                ActionButton {
                    label: Language.text("删除")
                    danger: true
                    onClicked: {
                        deleteConfirm.close()
                        root.deleteSelectedRecipe()
                    }
                }
            }
        }
        background: Rectangle {
            color: Theme.panel
            radius: Theme.radiusLarge
            border.color: Theme.borderStrong
        }
    }
}
