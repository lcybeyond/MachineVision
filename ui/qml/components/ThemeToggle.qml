import QtQuick
import QtQuick.Controls
import com.lcy.language
import com.lcy.theme
pragma ComponentBehavior: Bound

FluentButton {
    id: root

    label: Theme.darkMode ? Language.text("浅色") : Language.text("深色")
    iconName: Theme.darkMode ? "sun" : "moon"
    kind: "subtle"
    onClicked: Theme.toggleMode()

    ToolTip.visible: hovered
    ToolTip.text: Theme.darkMode ? Language.text("切换到浅色主题")
                                     : Language.text("切换到深色主题")
    ToolTip.delay: 450
}
