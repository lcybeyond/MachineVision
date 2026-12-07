import QtQuick
import QtQuick.Controls
import com.lcy.theme
pragma ComponentBehavior: Bound

// 分节标题（12px、主文字色、DemiBold），运动页与状态机页共用。
Label {
    color: Theme.textPrimary
    font.family: Theme.fontFamily
    font.pixelSize: 12
    font.weight: Font.DemiBold
}
