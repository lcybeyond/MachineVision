import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.language
import com.lcy.theme
import com.lcy.algorithmManager
import "../components"
pragma ComponentBehavior: Bound

// 全局变量管理页：与其它功能页一致，在中间内容区域编辑/保存全局变量。
Item {
    id: root

    property var globalVarMgr: null
    property string errorText: ""
    property var pendingRemovals: []
    property bool dirty: false

    function syncFromManager() {
        varModel.clear()
        if (!globalVarMgr)
            return
        var vars = globalVarMgr.variables
        for (var i = 0; i < vars.length; ++i) {
            varModel.append({
                origName: vars[i].name,
                varName: vars[i].name,
                varType: vars[i].type,
                varValue: String(vars[i].value !== undefined ? vars[i].value : "")
            })
        }
        dirty = false
    }

    function nextVarName() {
        var taken = {}
        for (var i = 0; i < varModel.count; ++i)
            taken[varModel.get(i).varName] = true
        var index = varModel.count + 1
        while (taken["var" + index] === true)
            ++index
        return "var" + index
    }

    function addVar() {
        var name = nextVarName()
        varModel.append({ origName: name, varName: name, varType: "number", varValue: "0" })
        dirty = true
        return name
    }

    function removeVar(index) {
        if (index < 0 || index >= varModel.count)
            return false
        var removed = varModel.get(index).origName
        if (removed !== undefined && removed !== "" && pendingRemovals.indexOf(removed) < 0)
            pendingRemovals.push(removed)
        varModel.remove(index)
        dirty = true
        return true
    }

    function validateVars() {
        var seen = {}
        for (var i = 0; i < varModel.count; ++i) {
            var name = String(varModel.get(i).varName).trim()
            if (name === "") {
                errorText = Language.text("变量名不能为空")
                return false
            }
            if (seen[name] === true) {
                errorText = Language.text("变量名重复：") + name
                return false
            }
            seen[name] = true
        }
        errorText = ""
        return true
    }

    function syncToManager() {
        if (!globalVarMgr)
            return
        for (var k = 0; k < pendingRemovals.length; ++k)
            globalVarMgr.removeVariable(pendingRemovals[k])
        pendingRemovals = []
        for (var i = 0; i < varModel.count; ++i)
            globalVarMgr.removeVariable(varModel.get(i).origName)
        for (var j = 0; j < varModel.count; ++j) {
            var item = varModel.get(j)
            var val
            if (item.varType === "number") val = Number(item.varValue)
            else if (item.varType === "boolean")
                val = (item.varValue === "true" || item.varValue === "1")
            else val = item.varValue
            globalVarMgr.addVariable(item.varName, item.varType, val)
            varModel.setProperty(j, "origName", item.varName)
        }
    }

    function saveVars() {
        if (!globalVarMgr || !validateVars())
            return false
        syncToManager()
        var path = FileConfig.scriptDir() + "/GlobalVars.json"
        globalVarMgr.saveToFile(path)
        dirty = false
        Logger.setStatus(Language.status("全局变量已保存"))
        return true
    }

    function reloadVars() {
        pendingRemovals = []
        errorText = ""
        syncFromManager()
        Logger.setStatus(Language.status("已重新载入全局变量"))
    }

    Component.onCompleted: syncFromManager()
    // 页面创建早于 MainContent 从磁盘载入变量；每次进入页面时（无未保存修改）
    // 再同步一次，保证看到的是当前运行时值。
    onVisibleChanged: {
        if (visible && !dirty)
            syncFromManager()
    }

    ListModel { id: varModel }

    Connections {
        target: root.globalVarMgr
        function onVariablesChanged() {
            if (!root.dirty)
                root.syncFromManager()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Label {
                text: Language.text("全局变量")
                color: Theme.textPrimary
                font.pixelSize: 18
                font.weight: Font.DemiBold
            }
            Label {
                Layout.fillWidth: true
                text: Language.text("变量可在脚本中通过 global 对象读写；保存后写入 GlobalVars.json")
                color: Theme.textMuted
                font.pixelSize: 11
                elide: Text.ElideRight
            }
            FluentButton {
                label: Language.text("重新载入")
                compact: true
                onClicked: root.reloadVars()
            }
            FluentButton {
                label: Language.text("保存")
                compact: true
                kind: "primary"
                available: root.globalVarMgr !== null
                onClicked: root.saveVars()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: Theme.panel
            radius: Theme.radiusXLarge
            border.color: Theme.border
            border.width: 1

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 16
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Label { text: Language.text("变量名"); Layout.preferredWidth: 170; font.pixelSize: 11; font.weight: Font.DemiBold; color: Theme.textMuted }
                    Label { text: Language.text("类型"); Layout.preferredWidth: 120; font.pixelSize: 11; font.weight: Font.DemiBold; color: Theme.textMuted }
                    Label { text: Language.text("值"); Layout.fillWidth: true; font.pixelSize: 11; font.weight: Font.DemiBold; color: Theme.textMuted }
                    Label { text: Language.text("操作"); Layout.preferredWidth: 40; font.pixelSize: 11; font.weight: Font.DemiBold; color: Theme.textMuted }
                }

                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true

                    ColumnLayout {
                        width: parent.width
                        spacing: 6

                        Repeater {
                            model: varModel
                            RowLayout {
                                id: varRow
                                required property int index
                                required property string varName
                                required property string varType
                                required property string varValue
                                Layout.fillWidth: true
                                spacing: 8

                                FluentTextField {
                                    Layout.preferredWidth: 170
                                    text: varRow.varName
                                    onTextChanged: {
                                        varModel.setProperty(varRow.index, "varName", text)
                                        root.dirty = true
                                    }
                                }
                                FluentComboBox {
                                    id: typeCombo
                                    Layout.preferredWidth: 120
                                    model: ["string", "number", "boolean"]
                                    currentIndex: varRow.varType === "number" ? 1
                                                  : varRow.varType === "boolean" ? 2 : 0
                                    onCurrentTextChanged: {
                                        varModel.setProperty(varRow.index, "varType", typeCombo.currentText)
                                        root.dirty = true
                                    }
                                }
                                FluentTextField {
                                    Layout.fillWidth: true
                                    text: varRow.varValue
                                    onTextChanged: {
                                        varModel.setProperty(varRow.index, "varValue", text)
                                        root.dirty = true
                                    }
                                }
                                FluentButton {
                                    Layout.preferredWidth: 32
                                    Layout.preferredHeight: 32
                                    compact: true
                                    kind: "subtle"
                                    iconName: "close"
                                    available: root.globalVarMgr !== null
                                    onClicked: root.removeVar(varRow.index)
                                }
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            visible: varModel.count === 0
                            text: Language.text("还没有全局变量，点击下方「+ 添加变量」创建。")
                            color: Theme.textMuted
                            font.pixelSize: 11
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: root.errorText !== ""
                    text: root.errorText
                    color: Theme.danger
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }

                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    FluentButton {
                        label: Language.text("+ 添加变量")
                        compact: true
                        kind: "subtle"
                        available: root.globalVarMgr !== null
                        onClicked: root.addVar()
                    }
                    Item { Layout.fillWidth: true }
                    Label {
                        text: root.dirty ? Language.text("有未保存的修改") : ""
                        color: Theme.warning
                        font.pixelSize: 10
                    }
                }
            }
        }
    }
}
