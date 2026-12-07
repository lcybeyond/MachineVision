import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.lcy.theme
pragma ComponentBehavior: Bound

// 启动/退出遮罩：显示进度环、状态文字和进度条。
// 启动时盖在登录页/工作区上方，关闭时作为资源回收提示。
Item {
    id: root

    property string title: "MachineVision"
    property string status: ""
    property real progress: 0
    property bool closing: false

    anchors.fill: parent
    visible: progress < 1 || closing
    z: 2000

    Rectangle {
        anchors.fill: parent
        color: Theme.canvas
        opacity: 0.96
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(460, parent.width - 80)
        spacing: 14

        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: 56
            Layout.preferredHeight: 56
            radius: 14
            color: Theme.accent

            Label {
                anchors.centerIn: parent
                text: "MV"
                color: Theme.textOnAccent
                font.family: Theme.fontFamily
                font.pixelSize: 22
                font.weight: Font.DemiBold
            }
        }

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: root.title
            color: Theme.textPrimary
            font.family: Theme.fontFamily
            font.pixelSize: 20
            font.weight: Font.DemiBold
        }

        Label {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 2
            horizontalAlignment: Text.AlignHCenter
            text: root.status
            color: Theme.textSecondary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontCaption
            wrapMode: Text.WordWrap
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 6
            radius: 3
            color: Theme.surfaceMuted

            Rectangle {
                width: parent.width * Math.max(0, Math.min(1, root.progress))
                height: parent.height
                radius: parent.radius
                color: root.closing ? Theme.danger : Theme.accent
                Behavior on width { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
            }
        }

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: Math.round(root.progress * 100) + "%"
            color: Theme.textMuted
            font.family: Theme.fontFamilyMono
            font.pixelSize: Theme.fontCaption
        }
    }
}
