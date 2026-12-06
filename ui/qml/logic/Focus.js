.pragma library

// StackLayout 切换页面时不会自动移走焦点：旧页面被隐藏后，里面的输入框仍然
// 持有 activeFocus，键盘输入会继续进入看不见的页面。切页前必须主动清掉焦点。
// 参数是 Window（用 `item.Window.window` 取），不是页面 Item。
function clearActiveFocus(window) {
    if (!window || !window.activeFocusItem)
        return false
    window.activeFocusItem.focus = false
    return true
}
