import QtQuick
import com.lcy.language
import com.lcy.theme
import QtQuick.Controls
import QtQuick.Layouts
pragma ComponentBehavior: Bound

Item {
    id: root

    property bool arrayEnabled: false
    property int pointCount: 0

    signal fieldEdited(string field, var value)
    signal editRequested()

    implicitHeight: frame.height

    Rectangle {
        id: frame
        width: root.width
        height: contentLayout.implicitHeight + 22
        color: Theme.surface
        radius: Theme.radiusLarge
        border.width: 1
        border.color: root.arrayEnabled ? Theme.accent : Theme.border

        ColumnLayout {
            id: contentLayout
            anchors.fill: parent
            anchors.margins: 11
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    text: Language.text("阵列拍照")
                    color: Theme.textPrimary
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }

                Label {
                    Layout.fillWidth: true
                    text: root.arrayEnabled
                          ? (root.pointCount > 0
                             ? root.pointCount + Language.text(" 个点位")
                             : Language.text("尚未生成点位"))
                          : Language.text("未启用")
                    color: root.arrayEnabled ? Theme.accent : Theme.textMuted
                    font.pixelSize: 10
                    horizontalAlignment: Text.AlignRight
                }

                FluentSwitch {
                    Layout.preferredWidth: 42
                    Layout.preferredHeight: 22
                    checked: root.arrayEnabled
                    onToggled: root.fieldEdited("enabled", checked)
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                visible: root.arrayEnabled
                radius: 4
                color: editHover.containsMouse ? Theme.accentSoft : Theme.accentSoft
                border.color: Theme.accent
                border.width: 1

                Label {
                    anchors.centerIn: parent
                    text: root.pointCount > 0 ? Language.text("编辑 XYZ 点位和拍照顺序") : Language.text("生成 XYZ 阵列点位")
                    color: Theme.accent
                    font.pixelSize: 10
                    font.weight: Font.DemiBold
                }

                MouseArea {
                    id: editHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.editRequested()
                }
            }
        }
    }
}
