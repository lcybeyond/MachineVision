import QtQuick
import com.lcy.theme
pragma ComponentBehavior: Bound

// 页面内联按钮的共享实现：primary/danger 语义映射到 FluentButton 的 kind。
// 各页面只声明自己的差异化部分（如 available 条件），不再各自复制一份。
FluentButton {
    id: action

    property bool primary: false
    property bool danger: false
    // 与现有多数页面的命名保持一致
    property bool enabledButton: true
    // 少数页面用非紧凑按钮
    property bool compactButton: true

    kind: danger ? "danger" : primary ? "primary" : "secondary"
    compact: compactButton
    available: enabledButton
}
