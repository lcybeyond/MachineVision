import QtQuick
import QtQuick.Controls
import com.lcy.theme
pragma ComponentBehavior: Bound

// 表单字段标签：多数页面使用的统一样式（10px、次要色、垂直居中）。
Label {
    color: Theme.textSecondary
    font.family: Theme.fontFamily
    font.pixelSize: 10
    verticalAlignment: Text.AlignVCenter
}
