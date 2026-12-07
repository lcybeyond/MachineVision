import QtQuick
import com.lcy.language
import com.lcy.theme
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.cameraManager
import com.lcy.algorithmManager
import "../components"
import "../logic/CameraParameters.js" as CameraParameters
pragma ComponentBehavior: Bound

Item {
    id: root

    property var cameraMgr: null
    property var recipeMgr: null
    property string selectedCamera: ""
    property string selectedProviderId: ""
    property string selectedRecipeId: ""
    property string parameterError: ""
    property string statusText: "选择相机后开始调参"
    property int previewRevision: 0
    property int cameraRevision: 0
    property var selectedCameraInfo: ({})
    property var pixelFormatOptions: ["Mono8", "RGB8", "BGR8"]
    // Set while an asynchronous camera request is in flight so the header can
    // show a progress ring and the buttons cannot queue duplicate requests.
    property bool cameraBusy: false
    // 连续预览：按相机帧率周期触发采集，单帧预览仍保留
    property bool continuousPreview: false

    readonly property bool selectedCameraConnected: selectedCameraInfo.connected === true
    readonly property string selectedCameraStatus: selectedCameraInfo.statusText || ""

    Connections {
        target: root.cameraMgr

        function onCameraStateChanged(name) {
            root.cameraRevision += 1
            if (name === root.selectedCamera) {
                root.refreshSelectedCamera(false)
                if (!root.selectedCameraConnected)
                    root.continuousPreview = false
            }
        }

        function onCameraCaptureFinished(name, imagePath, error) {
            if (name !== root.selectedCamera)
                return
            root.cameraBusy = false
            if (error !== "") {
                root.statusText = error
                return
            }
            root.previewRevision += 1
            root.refreshSelectedCamera(false)
            root.statusText = root.selectedCameraStatus || "采集完成"
        }

        function onCameraOperationFinished(name, operation, result) {
            if (name !== root.selectedCamera)
                return
            root.cameraBusy = false
            if (!result.ok) {
                root.statusText = result.error || root.cameraMgr.lastError
                Logger.logError("相机操作失败：" + root.statusText)
                return
            }
            if (operation === "applyParameters") {
                root.statusText = "参数已应用"
                root.previewRevision += 1
            } else if (operation === "connect") {
                root.statusText = "相机已连接"
                root.previewRevision += 1
            } else if (operation === "disconnect") {
                root.statusText = "相机已断开"
            }
            root.refreshSelectedCamera(false)
        }
    }

    ListModel { id: cameraModel }
    ListModel { id: recipeModel }

    // 完成信号丢失时兜底解除 busy；超时必须大于用户配置的相机超时，
    // 否则长超时采集会在请求仍在途时被提前解锁，导致采集请求重叠。
    Timer {
        interval: Math.max(15000, 2 * root.numberValue(timeoutField.text, 1000) + 5000)
        running: root.cameraBusy
        onTriggered: root.cameraBusy = false
    }

    // 连续预览节拍：跟随帧率但不低于 200ms（每次采集都会落盘一张预览图）
    Timer {
        interval: Math.max(200, 1000 / Math.max(1, root.numberValue(frameRateField.text, 30)))
        repeat: true
        running: root.continuousPreview
                 && root.selectedCameraConnected
                 && !root.cameraBusy
                 && root.selectedCamera !== ""
        onTriggered: root.capturePreview()
    }

    function numberValue(text, fallback) {
        return CameraParameters.numberValue(text, fallback)
    }

    function formatValue(value, fallback) {
        return CameraParameters.formatValue(value, fallback)
    }

    function positiveValue(value, fallback) {
        return CameraParameters.positiveValue(value, fallback)
    }

    function normalizedFormat(value) {
        return CameraParameters.normalizedFormat(value)
    }

    function pixelFormatDisplay(value, providerId) {
        return CameraParameters.pixelFormatDisplay(value)
    }

    function pixelFormatWireValue(value, providerId) {
        return CameraParameters.pixelFormatWireValue(value, providerId)
    }

    function updatePixelFormatOptions(currentFormat, providerId) {
        var options = CameraParameters.pixelFormatOptions(providerId)
        var display = pixelFormatDisplay(currentFormat, providerId)
        if (display !== "" && options.indexOf(display) < 0)
            options.push(display)
        pixelFormatOptions = options
        pixelFormatBox.currentIndex = display === "" ? 0 : options.indexOf(display)
    }

    function cameraInfo(name) {
        var revision = cameraRevision
        return cameraMgr ? cameraMgr.cameraInfo(name) : ({})
    }

    function refreshSelectedCamera(updateFields) {
        if (!cameraMgr || selectedCamera === "")
            return
        var info = cameraMgr.cameraInfo(selectedCamera)
        selectedCameraInfo = info
        selectedProviderId = info.providerId || ""
        if (updateFields) {
            applyParameterFields(info.parameters, selectedProviderId,
                                 info.width || 640, info.height || 480)
        }
        statusText = info.available
                ? (info.connected ? "已连接 · " : "未连接 · ") + (info.statusText || "")
                : "相机不可用"
    }

    function reloadCameras() {
        var previous = selectedCamera
        cameraModel.clear()
        if (!cameraMgr)
            return
        var names = cameraMgr.cameraNames()
        for (var i = 0; i < names.length; ++i)
            cameraModel.append({ cameraName: names[i] })
        if (previous !== "" && names.indexOf(previous) >= 0)
            selectedCamera = previous
        else {
            selectedCamera = names.length > 0 ? names[0] : ""
            selectedCameraInfo = ({})
        }
        if (selectedCamera !== "")
            selectCamera(selectedCamera)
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
                cameraName: recipe.cameraName || "",
                updatedAt: recipe.updatedAt || ""
            })
        }
    }

    function selectCamera(name) {
        if (!cameraMgr || name === "")
            return
        selectedCamera = name
        refreshSelectedCamera(true)
        previewRevision += 1
    }

    // 统一的参数回填：相机信息、预设载入、批量编辑三处共用
    function applyParameterFields(params, providerId, fallbackWidth, fallbackHeight) {
        params = params || {}
        exposureField.text = formatValue(params.exposureTimeUs, 5000)
        gainField.text = formatValue(params.gain, 0)
        frameRateField.text = formatValue(params.frameRate, 30)
        updatePixelFormatOptions(params.pixelFormat, providerId)
        offsetXField.text = formatValue(params.offsetX, 0)
        offsetYField.text = formatValue(params.offsetY, 0)
        roiWidthField.text = formatValue(positiveValue(params.width, fallbackWidth), 640)
        roiHeightField.text = formatValue(positiveValue(params.height, fallbackHeight), 480)
        triggerSourceField.text = params.triggerSource || ""
        timeoutField.text = formatValue(params.timeoutMs, 1000)
    }

    // 原样写入参数输入框（测试与手工导入用，不做格式化/回退；
    // 真实载入路径请用 applyParameterFields）
    function setParameterTexts(values) {
        function apply(field, key) {
            if (values[key] === undefined || values[key] === null)
                return
            field.text = String(values[key])
        }
        apply(exposureField, "exposureTimeUs")
        apply(gainField, "gain")
        apply(frameRateField, "frameRate")
        apply(offsetXField, "offsetX")
        apply(offsetYField, "offsetY")
        apply(roiWidthField, "width")
        apply(roiHeightField, "height")
        apply(triggerSourceField, "triggerSource")
        apply(timeoutField, "timeoutMs")
    }

    // 原始输入值：无效输入保留 NaN，交给 parameterIssues 报错，避免静默回退
    function parameterValues() {
        return {
            exposureTimeUs: Number(exposureField.text),
            gain: Number(gainField.text),
            frameRate: Number(frameRateField.text),
            offsetX: Number(offsetXField.text),
            offsetY: Number(offsetYField.text),
            width: Number(roiWidthField.text),
            height: Number(roiHeightField.text),
            timeoutMs: Number(timeoutField.text)
        }
    }

    function parameterIssues(values) {
        return CameraParameters.validateParameters(values, Language.text)
    }

    function currentParameters() {
        var parameters = {
            exposureTimeUs: numberValue(exposureField.text, 5000),
            gain: numberValue(gainField.text, 0),
            frameRate: numberValue(frameRateField.text, 30),
            offsetX: Math.round(numberValue(offsetXField.text, 0)),
            offsetY: Math.round(numberValue(offsetYField.text, 0)),
            width: Math.round(numberValue(roiWidthField.text, 640)),
            height: Math.round(numberValue(roiHeightField.text, 480)),
            triggerSource: triggerSourceField.text.trim(),
            timeoutMs: Math.round(numberValue(timeoutField.text, 1000))
        }
        var pixelFormat = pixelFormatWireValue(pixelFormatBox.currentText,
                                               selectedProviderId)
        if (pixelFormat !== "")
            parameters.pixelFormat = pixelFormat
        return parameters
    }

    function applyParameters() {
        if (!cameraMgr || selectedCamera === "") {
            statusText = "请先选择相机"
            return false
        }
        var issues = parameterIssues(parameterValues())
        if (issues.length > 0) {
            parameterError = issues.slice(0, 3).join("；")
            return false
        }
        parameterError = ""
        cameraBusy = true
        cameraMgr.applyCameraParametersAsync(selectedCamera, currentParameters())
        statusText = "正在应用参数"
        return true
    }

    function capturePreview() {
        if (!cameraMgr || selectedCamera === "") {
            statusText = "请先选择相机"
            return
        }
        cameraBusy = true
        cameraMgr.captureCamera(selectedCamera)
        statusText = continuousPreview ? "连续预览中" : "正在采集"
    }

    function previewSource() {
        if (!selectedCameraInfo || !selectedCameraInfo.imagePath)
            return ""
        return "file://" + selectedCameraInfo.imagePath + "?v=" + previewRevision
    }

    function newRecipe() {
        selectedRecipeId = ""
        recipeNameField.text = ""
        statusText = "正在新建相机参数预设"
    }

    function saveCurrentRecipe() {
        if (!recipeMgr || selectedCamera === "") {
            statusText = "请先选择相机"
            return
        }
        var info = cameraMgr.cameraInfo(selectedCamera)
        var payload = {
            cameraName: selectedCamera,
            providerId: info.providerId || "",
            deviceId: info.deviceId || "",
            parameters: currentParameters()
        }
        var id = recipeMgr.saveRecipe(selectedRecipeId, recipeNameField.text, payload)
        if (id === "") {
            statusText = recipeMgr.lastError
            return
        }
        selectedRecipeId = id
        statusText = "相机参数预设已保存"
        reloadRecipes()
    }

    function loadRecipe(recipeId) {
        if (!recipeMgr)
            return
        var recipe = recipeMgr.loadRecipe(recipeId)
        if (!recipe || !recipe.parameters) {
            statusText = recipeMgr.lastError || "相机参数预设内容无效"
            return
        }
        selectedRecipeId = recipeId
        recipeNameField.text = recipe.name || ""
        var targetCamera = recipe.cameraName || ""
        if (targetCamera !== "" && cameraMgr.cameraInfo(targetCamera).available === true)
            selectCamera(targetCamera)
        else
            selectedProviderId = recipe.providerId || selectedProviderId
        applyParameterFields(recipe.parameters, selectedProviderId, 640, 480)
        statusText = "相机参数预设已载入，点击应用参数"
    }

    function deleteRecipe(recipeId) {
        if (!recipeMgr || !recipeMgr.deleteRecipe(recipeId))
            return
        if (selectedRecipeId === recipeId) {
            selectedRecipeId = ""
            recipeNameField.text = ""
        }
        statusText = "相机参数预设已删除"
        reloadRecipes()
    }

    Component.onCompleted: {
        reloadCameras()
        reloadRecipes()
    }

    Connections {
        target: root.cameraMgr
        function onCamerasChanged() { root.reloadCameras() }
    }

    Connections {
        target: root.recipeMgr
        function onRecipesChanged() { root.reloadRecipes() }
    }

    component PanelButton: FluentActionButton {
    }

    component ParamField: FluentTextField {
        // Numeric fields reject letters at the source instead of relying on
        // numberValue() to fall back to a default after the fact.
        property bool numeric: true

        Layout.fillWidth: true
        Layout.preferredHeight: 28
        font.family: Theme.fontFamilyMono
        font.pixelSize: 10
        horizontalAlignment: TextInput.AlignHCenter
        inputMethodHints: numeric ? Qt.ImhFormattedNumbersOnly : Qt.ImhNone
        validator: numeric ? paramValidator : null

        DoubleValidator {
            id: paramValidator
            bottom: -1000000
            top: 1000000
            decimals: 3
            notation: DoubleValidator.StandardNotation
        }
    }

    component FieldLabel: FluentFieldLabel {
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
                    text: Language.text("相机工作台")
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
                PanelButton {
                    label: Language.text("刷新")
                    onClicked: {
                        root.reloadCameras()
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
                Layout.preferredWidth: 170
                Layout.fillHeight: true
                color: Theme.panel
                radius: Theme.radiusLarge
                border.color: Theme.border

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 6

                    Label {
                        text: Language.text("相机")
                        color: Theme.textPrimary
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }

                    Repeater {
                        model: cameraModel
                        Rectangle {
                            id: cameraRow
                            required property string cameraName
                            Layout.fillWidth: true
                            Layout.preferredHeight: 46
                            radius: 4
                            color: root.selectedCamera === cameraName
                                   ? Theme.accentSoft : (cameraHover.containsMouse ? Theme.surfaceRaised : "transparent")
                            border.color: root.selectedCamera === cameraName
                                          ? Theme.accent : "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 7

                                Rectangle {
                                    Layout.preferredWidth: 7
                                    Layout.preferredHeight: 7
                                    radius: 3.5
                                    color: root.cameraInfo(cameraRow.cameraName).connected === true
                                           ? Theme.success : Theme.textMuted
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1
                                    Label {
                                        Layout.fillWidth: true
                                        text: cameraRow.cameraName
                                        color: Theme.textPrimary
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: root.cameraInfo(cameraRow.cameraName).providerId || "camera"
                                        color: Theme.textMuted
                                        font.pixelSize: 9
                                        elide: Text.ElideRight
                                    }
                                }
                            }

                            MouseArea {
                                id: cameraHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.selectCamera(cameraRow.cameraName)
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: cameraModel.count === 0
                        text: Language.text("没有可用相机")
                        color: Theme.textMuted
                        font.pixelSize: 10
                        horizontalAlignment: Text.AlignHCenter
                    }

                    Item { Layout.fillHeight: true }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Theme.panel
                radius: Theme.radiusLarge
                border.color: Theme.border

                ScrollView {
                    id: tuneScroll
                    anchors.fill: parent
                    anchors.margins: 10
                    clip: true
                    contentWidth: availableWidth

                    ColumnLayout {
                        id: tuningColumn
                        width: tuneScroll.availableWidth
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Label {
                                text: root.selectedCamera === "" ? Language.text("未选择") : root.selectedCamera
                                color: Theme.textPrimary
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                            FluentProgressRing {
                                visible: root.cameraBusy
                                indeterminate: true
                                diameter: 14
                                thickness: 2
                                Layout.preferredWidth: 14
                                Layout.preferredHeight: 14
                            }
                            Label {
                                Layout.fillWidth: true
                                // While a request is in flight the camera status is
                                // still the previous one, so show what is happening.
                                text: root.cameraBusy
                                      ? Language.status(root.statusText)
                                      : Language.status(root.selectedCameraStatus)
                                color: root.selectedCameraConnected ? Theme.success : Theme.textSecondary
                                font.pixelSize: 10
                                elide: Text.ElideRight
                            }
                            PanelButton {
                                label: root.selectedCameraConnected ? Language.text("断开") : Language.text("连接")
                                available: !root.cameraBusy
                                onClicked: {
                                    if (!root.cameraMgr || root.selectedCamera === "")
                                        return
                                    if (!root.cameraMgr || root.selectedCamera === "")
                                        return
                                    root.cameraBusy = true
                                    if (root.selectedCameraConnected)
                                        root.cameraMgr.disconnectCamera(root.selectedCamera)
                                    else
                                        root.cameraMgr.connectCamera(root.selectedCamera)
                                    root.statusText = root.selectedCameraConnected
                                            ? "正在断开相机" : "正在连接相机"
                                }
                            }
                            FluentSwitch {
                                text: Language.text("连续预览")
                                checked: root.continuousPreview
                                enabled: root.selectedCameraConnected || root.continuousPreview
                                Layout.preferredWidth: 132
                                onToggled: root.continuousPreview = checked
                            }
                            PanelButton {
                                label: Language.text("采集预览")
                                primary: true
                                available: !root.cameraBusy
                                onClicked: root.capturePreview()
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 320
                            color: Theme.canvas
                            radius: 4
                            border.color: Theme.border

                            Image {
                                id: previewImage
                                anchors.fill: parent
                                anchors.margins: 4
                                fillMode: Image.PreserveAspectFit
                                cache: false
                                source: root.previewSource()
                            }

                            Label {
                                anchors.centerIn: parent
                                visible: previewImage.status !== Image.Ready
                                text: Language.text("暂无预览")
                                color: Theme.textMuted
                                font.pixelSize: 11
                            }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 7

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                FieldLabel { text: Language.text("曝光 us"); Layout.preferredWidth: 64 }
                                ParamField { id: exposureField; text: "5000"; Layout.preferredWidth: 150; Layout.fillWidth: false }
                                Item { Layout.preferredWidth: 16 }
                                FieldLabel { text: Language.text("增益"); Layout.preferredWidth: 64 }
                                ParamField { id: gainField; text: "0"; Layout.preferredWidth: 150; Layout.fillWidth: false }
                                Item { Layout.fillWidth: true }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                FieldLabel { text: Language.text("帧率"); Layout.preferredWidth: 64 }
                                ParamField { id: frameRateField; text: "30"; Layout.preferredWidth: 150; Layout.fillWidth: false }
                                Item { Layout.preferredWidth: 16 }
                                FieldLabel { text: Language.text("像素格式"); Layout.preferredWidth: 64 }
                                FluentComboBox {
                                    id: pixelFormatBox
                                    Layout.preferredWidth: 150
                                    Layout.preferredHeight: 28
                                    model: root.pixelFormatOptions
                                    compact: true
                                    font.pixelSize: 10
                                }
                                Item { Layout.fillWidth: true }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                FieldLabel { text: "ROI X"; Layout.preferredWidth: 64 }
                                ParamField { id: offsetXField; text: "0"; Layout.preferredWidth: 150; Layout.fillWidth: false }
                                Item { Layout.preferredWidth: 16 }
                                FieldLabel { text: "ROI Y"; Layout.preferredWidth: 64 }
                                ParamField { id: offsetYField; text: "0"; Layout.preferredWidth: 150; Layout.fillWidth: false }
                                Item { Layout.fillWidth: true }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                FieldLabel { text: Language.text("宽度"); Layout.preferredWidth: 64 }
                                ParamField { id: roiWidthField; text: "640"; Layout.preferredWidth: 150; Layout.fillWidth: false }
                                Item { Layout.preferredWidth: 16 }
                                FieldLabel { text: Language.text("高度"); Layout.preferredWidth: 64 }
                                ParamField { id: roiHeightField; text: "480"; Layout.preferredWidth: 150; Layout.fillWidth: false }
                                Item { Layout.fillWidth: true }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                FieldLabel { text: Language.text("触发源"); Layout.preferredWidth: 64 }
                                ParamField {
                                    id: triggerSourceField
                                    numeric: false
                                    text: ""
                                    placeholderText: Language.text("留空为连续采集")
                                    Layout.fillWidth: true
                                    Layout.maximumWidth: 320
                                }
                                Item { Layout.fillWidth: true }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                FieldLabel { text: Language.text("超时 ms"); Layout.preferredWidth: 64 }
                                ParamField { id: timeoutField; text: "1000"; Layout.preferredWidth: 150; Layout.fillWidth: false }
                                Item { Layout.fillWidth: true }
                            }
                        }

                        FluentInfoBar {
                            Layout.fillWidth: true
                            visible: root.parameterError !== ""
                            severity: "error"
                            title: Language.text("参数无效")
                            message: root.parameterError
                            closable: true
                            onClosed: root.parameterError = ""
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Item { Layout.fillWidth: true }
                            PanelButton {
                                label: Language.text("应用参数")
                                primary: true
                                available: !root.cameraBusy
                                onClicked: root.applyParameters()
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.preferredWidth: 240
                Layout.fillHeight: true
                color: Theme.panel
                radius: Theme.radiusLarge
                border.color: Theme.border

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 7

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            text: Language.text("相机参数预设")
                            color: Theme.textPrimary
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                        PanelButton {
                            label: Language.text("新建")
                            onClicked: root.newRecipe()
                        }
                    }

                    FluentTextField {
                        id: recipeNameField
                        Layout.fillWidth: true
                        Layout.preferredHeight: 30
                        placeholderText: Language.text("预设名称")
                        font.pixelSize: 11
                    }

                    PanelButton {
                        Layout.fillWidth: true
                        label: Language.text("保存当前预设")
                        primary: true
                        onClicked: root.saveCurrentRecipe()
                    }

                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        id: recipeScroll
                        clip: true
                        contentWidth: recipeColumn.width

                        ColumnLayout {
                            id: recipeColumn
                            width: recipeScroll.availableWidth
                            spacing: 5

                            Repeater {
                                model: recipeModel
                                Rectangle {
                                    id: recipeRow
                                    required property string recipeId
                                    required property string recipeName
                                    required property string cameraName
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 54
                                    radius: 4
                                    color: root.selectedRecipeId === recipeId
                                           ? Theme.accentSoft : (recipeHover.containsMouse ? Theme.surfaceRaised : Theme.panel)
                                    border.color: root.selectedRecipeId === recipeId
                                                  ? Theme.accent : Theme.border

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.margins: 7
                                        spacing: 6

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 2
                                            Label {
                                                Layout.fillWidth: true
                                                text: recipeRow.recipeName
                                                color: Theme.textPrimary
                                                font.pixelSize: 10
                                                font.weight: Font.DemiBold
                                                elide: Text.ElideRight
                                            }
                                            Label {
                                                Layout.fillWidth: true
                                                text: recipeRow.cameraName || Language.text("未绑定相机")
                                                color: Theme.textMuted
                                                font.pixelSize: 9
                                                elide: Text.ElideRight
                                            }
                                        }

                                        PanelButton {
                                            label: Language.text("载入")
                                            onClicked: root.loadRecipe(recipeRow.recipeId)
                                        }
                                        PanelButton {
                                            label: Language.text("删")
                                            danger: true
                                            onClicked: root.deleteRecipe(recipeRow.recipeId)
                                        }
                                    }

                                    MouseArea {
                                        id: recipeHover
                                        anchors.fill: parent
                                        z: -1
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.loadRecipe(recipeRow.recipeId)
                                    }
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                visible: recipeModel.count === 0
                                text: Language.text("还没有相机参数预设")
                                color: Theme.textMuted
                                font.pixelSize: 10
                                horizontalAlignment: Text.AlignHCenter
                            }
                        }
                    }
                }
            }
        }
    }

}
