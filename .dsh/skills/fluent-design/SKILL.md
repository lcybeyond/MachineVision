---
name: fluent-design
description: MachineVision 的 Fluent 2 界面规范：Theme 令牌、控件状态、字号/圆角/焦点环/动效基线，以及缺失控件清单。新增或修改 Fluent* 控件、调整主题、对齐 Fluent 观感时使用。
whenToUse: 需要新增 UI 控件、调整主题令牌、让界面更贴近 Fluent 2 / WinUI 3 观感、或评审界面一致性时。
---

# Fluent 2 界面规范（本仓库版）

## 令牌位置

唯一来源：`ui/qml/Theme.qml`（86 行，`pragma Singleton`，`com.lcy.theme`）。
深色为默认，`Theme.setDarkMode()` 写 `ui.theme` 到 `FileConfig`。

可用令牌：

- 容器：`canvas` `header` `panel` `layer` `surface` `surfaceAlt`
  `surfaceMuted` `surfaceRaised` `input` `editor` `tableHeader` `tableRow`
  `tableRowAlt` `imageCanvas` `imageCheckerA/B`
- 交互：`hover` `pressed` `selection` `control` `controlHover` `controlPressed`
  `border` `borderStrong`
- 文本：`textPrimary` `textSecondary` `textMuted` `textOnAccent`（暗色为深色文字，保证对比度）
- 语义：`accent` `accentHover` `accentPressed` `accentSoft` `success` `successSoft`
  `warning` `warningSoft` `danger` `dangerSoft` `neutral`
- 度量：`radius`(8) `controlRadius`(4) `radiusSmall`(2) `radiusLarge`(6)
  `radiusXLarge`(8) `spacingXs/Sm/Md/Lg/Xl/Xxl`(4/8/12/16/24/32)
  `fontCaption`(10) `fontBody`(12) `fontBodyLarge`(14) `fontSubtitle`(14)
  `fontBody`/`fontSubtitle`（字号由属性直接给出）
  (14/16/20/20/28)
- 动效：`durationFast`(150) `durationNormal`(250) `durationSlow`(350)，
  动效时长 `durationFast/Normal/Slow`（配合
  `Easing.BezierSpline` 的 `easing.bezierCurve`）
- 焦点与抬升：`focusRingWidth`(2) `focusRingInnerWidth`(1) `focusRingOuter`
  `focusRingInner` `shadow`
  `fontFamily` `fontFamilyMono`

## Fluent 2 基线（目标值）

| 维度 | Fluent 2 规范 | 本仓库现状 | 结论 |
| --- | --- | --- | --- |
| 字号 | Caption1 12/16，Body1 14/20，Subtitle1 20/28 | 10 / 12（补 `fontBodyLarge` 14）/ 14 / 20 + 行高令牌 | 表格保持紧凑，表单与弹窗用 14 |
| 圆角 | small 2、medium 4、large 6、xlarge 8 | 4（控件）/ 8（容器），另补齐 2/6/8 令牌 | 一致，卡片用 8，控件用 4 |
| 焦点视觉 | 外环 2px 高对比 + 内环 1px 反向色 | 已实现双层环 | 新控件沿用 |
| 动效 | `cubic-bezier(0.33,0,0.67,1)`，fast 150 / normal 250 | 150 / 250 / 350 + 曲线令牌 | 一致 |
| 指针目标 | 标准 32px 高、紧凑 24px | Button 34 / compact 30 | 基本符合 |
| 图标 | Segoe Fluent Icons / MDL2 字体，或矢量资源 | `FluentIcon` Canvas 手绘 32 条路径 | HiDPI 发虚且重绘，建议换字体或 SVG |

## 控件状态矩阵（所有 Fluent* 控件必须齐）

rest → hover → pressed → selected → disabled → focused。

参考实现 `ui/qml/components/FluentButton.qml`：`background` 是 `Rectangle`，
`radius: Theme.controlRadius`，颜色按 `enabled/down/hovered/selected` 分支，
`border.color` 在 `activeFocus` 时切 `accent`，`opacity: enabled ? 1 : 0.48`，
`Behavior on color { ColorAnimation { duration: Theme.durationFast } }`。

新控件照这个骨架写，不要引入 `Basic` 以外的第三方样式。

## 现有控件（14 个）

FluentButton、FluentCheckBox、FluentComboBox、FluentIcon、FluentInfoBar、
FluentMenuItem、FluentProgressRing、FluentRadioButton、FluentSlider、
FluentSpinBox、FluentSwitch、FluentTabButton、FluentTextArea、FluentTextField。
另有 ThemeToggle、LanguageToggle、TopBar、BottomBar、ImageWindow、
RunDashboardWidget、StateNode、IoMappingDialog、ArrayScanEditor/Dialog。

`FluentIcon` 可用名字共 32 个，包括 run、stop、pause、refresh、settings、
check、close、info、warning、error、spinner、plus、edit、chevronUp/Down 等。

## 缺口（按使用频率排）

已补齐：`FluentProgressRing`、`FluentInfoBar`、`FluentSlider`、
`FluentRadioButton`。剩余：

1. `FluentProgressBar`——线性进度，卡死长任务用。
2. `FluentDialog`（ContentDialog 形态）——带标题栏、主/次按钮、焦点陷阱。
3. `FluentToolTip`——散落各页的 `ToolTip` 统一封装。
4. `FluentMenuFlyout` / `FluentTeachingTip` / `FluentBadge` / `FluentCard`。
5. `FluentTableView`——检测结果、配方列表，替代裸 `ListView` 手拼行。
6. `FluentNavigationView`——导航可折叠，替代固定顶栏。

## 新增控件模板

```qml
// ui/qml/components/FluentSlider.qml
import QtQuick
import QtQuick.Controls
import com.lcy.theme

Slider {
    id: root
    implicitHeight: 32
    focusPolicy: Qt.StrongFocus
    background: Rectangle {
        x: root.leftPadding
        y: root.topPadding + root.availableHeight / 2 - height / 2
        width: root.availableWidth; height: 4
        radius: 2
        color: Theme.surfaceMuted
        Rectangle {
            width: root.visualPosition * parent.width
            height: parent.height
            radius: 2
            color: Theme.accent
        }
    }
    handle: Rectangle {
        x: root.leftPadding + root.visualPosition * (root.availableWidth - width)
        y: root.topPadding + root.availableHeight / 2 - height / 2
        width: 20; height: 20; radius: 10
        color: root.pressed ? Theme.accentPressed : Theme.accent
        border.width: root.activeFocus ? 2 : 0
        border.color: Theme.accent
    }
}
```

写完后必须登记到 `cmake/Application.cmake` 的 `QML_FILES`。

## 视觉验证（改 QML 必做）

系统截图权限不可用，改用离屏渲染：

```bash
cmake --build build --target uiShot
QT_QPA_PLATFORM=offscreen ./build/uiShot tools/ui-gallery/DesignGallery.qml /tmp/g.png 1280x820
QT_QPA_PLATFORM=offscreen ./build/uiShot ui/qml/pages/LoginPage.qml /tmp/l.png 1280x800 --light
```

`uiShot` 会把 QML 渲染成 PNG；Item 根自动套 Window，Window 根直接渲染。
`tools/ui-gallery/DesignGallery.qml` 是所有 Fluent 控件的全集画廊，新增控件要
同步加进画廊。渲染结果用图像工具查看，或交给 `read_image` 类工具审阅。

查看时重点检查：禁用态是否整体变淡、未选中框是否只有描边、文字是否溢出、
两种主题对比度是否够、图标在 14–18px 下是否可辨识。

## 已知坑（都已踩过）

- 长文本用 `Text.WrapAtWordBoundaryOrAnywhere`，`Text.Wrap` 不会拆无空格路径，
  `Text.WrapAnywhere` 又会在词中间硬断。
- 控件 `contentItem` 会被拉伸到整行，图标+文字要用 `Item` + `anchors.centerIn` 包住。
- 禁用态要同时降 `background` 和 `contentItem` 的透明度，只降背景看起来仍可点。
- 所有可聚焦控件都必须有可见焦点：`FluentTabButton` / `FluentMenuItem` 曾漏掉，
  补的是和 `FluentButton` 相同的双层焦点环（外 2px `focusRingOuter` + 内 1px
  `focusRingInner`）；输入类控件用 accent 边框。
- 禁用态的**内容颜色**必须单独退到 `textMuted`：主按钮的 `textOnAccent` 在亮色主题下
  是白色，而禁用背景也是白色，会出现"白底白字"（`FluentButton` 已用
  `contentColor` / `secondaryContentColor` 统一处理）。
- 未勾选复选框/开关不要用 `Theme.control` 当底色，否则像实心块。

## 反面清单（在仓库里实际出现过）

- 往窄面板（350px 右栏）里塞一整行「下拉 + 数字框 + 按钮」：隐式宽度超过可视宽度后，
  整个 ColumnLayout 会被撑宽，右栏所有内容一起被横向裁切。窄栏里要拆成多行。

- 手写 `Rectangle` + `Label` + `MouseArea` 当按钮——已有 `FluentButton`，直接用。
- 用 `Theme.success` 当主操作色——绿色只表示"已连接/通过/成功"，主操作用 `accent`。
- 在布局里同时绑定 `contentWidth` 和子项宽度——形成循环，整列会塌成隐式宽度。
- 数值输入用 `TextField` 再靠 `numberValue()` 兜底——应加 `validator` 在输入层拦住。

## 评审自检

- 两种主题下都截图/目视检查过（默认深色）。
- 键盘 Tab 能到，焦点可见。
- 没有新增十六进制颜色。
- 没在页面里直接写 `font.pixelSize: 13` 之类的裸数值——扩令牌或复用现有值。
