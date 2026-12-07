import QtQuick
import QtQuick.Controls
import com.lcy.language
import com.lcy.theme
pragma ComponentBehavior: Bound

FluentButton {
    id: root

    label: Language.english ? Language.text("中文") : "EN"
    glyph: "文"
    kind: "subtle"
    onClicked: Language.toggle()

    ToolTip.visible: hovered
    // 顺带提示快捷键，避免这个功能只有知道的人才会用
    ToolTip.text: (Language.english ? Language.text("切换到中文") : "Switch to English")
                  + " (Ctrl+Shift+L)"
    ToolTip.delay: 450
}
