pragma Singleton

import QtQuick
import com.lcy.algorithmManager
pragma ComponentBehavior: Bound

QtObject {
    id: root

    property bool darkMode: FileConfig.loadSetting("ui.theme") !== "light"

    readonly property string fontFamily: {
        if (Qt.platform.os === "windows") return "Segoe UI Variable"
        if (Qt.platform.os === "osx") return "PingFang SC"
        if (Qt.platform.os === "linux") return "Noto Sans CJK SC"
        return "Sans Serif"
    }
    readonly property string fontFamilyMono: Qt.platform.os === "windows"
                                             ? "Cascadia Mono"
                                             : Qt.platform.os === "osx" ? "Menlo" : "Monospace"

    function setDarkMode(enabled) {
        darkMode = Boolean(enabled)
        FileConfig.saveSetting("ui.theme", darkMode ? "dark" : "light")
    }

    function toggleMode() {
        setDarkMode(!darkMode)
    }

    // Fluent-inspired token set. Keep it local to the application: no external
    // UI runtime or design-system dependency is required.
    readonly property color canvas: darkMode ? "#1b1b1b" : "#f3f3f3"
    // 状态机画布网格：两种主题下都保持低对比度
    readonly property color graphGrid: darkMode ? "#2c2c2c" : "#e6e6e6"
    readonly property color header: darkMode ? "#272727" : "#fbfbfb"
    readonly property color panel: darkMode ? "#2b2b2b" : "#ffffff"
    readonly property color layer: darkMode ? "#272727" : "#ffffff"
    readonly property color surface: darkMode ? "#303030" : "#f5f5f5"
    readonly property color surfaceAlt: darkMode ? "#343434" : "#f0f0f0"
    readonly property color surfaceMuted: darkMode ? "#3a3a3a" : "#e8e8e8"
    readonly property color surfaceRaised: darkMode ? "#3a3a3a" : "#ffffff"
    readonly property color input: darkMode ? "#1f1f1f" : "#ffffff"
    readonly property color editor: darkMode ? "#1b1b1b" : "#fafafa"
    readonly property color tableHeader: darkMode ? "#323232" : "#f0f0f0"
    readonly property color tableRow: darkMode ? "#292929" : "#ffffff"
    readonly property color tableRowAlt: darkMode ? "#2d2d2d" : "#fafafa"
    readonly property color hover: darkMode ? "#3f3f3f" : "#e9e9e9"
    readonly property color pressed: darkMode ? "#454545" : "#e5e5e5"
    readonly property color selection: darkMode ? "#0f3c5d" : "#e5f1fb"
    readonly property color control: darkMode ? "#333333" : "#ffffff"
    readonly property color controlHover: darkMode ? "#424242" : "#ededed"
    readonly property color controlPressed: darkMode ? "#505050" : "#e0e0e0"
    readonly property color border: darkMode ? "#444444" : "#e0e0e0"
    readonly property color borderStrong: darkMode ? "#626262" : "#c7c7c7"
    readonly property color textPrimary: darkMode ? "#ffffff" : "#242424"
    readonly property color textSecondary: darkMode ? "#c7c7c7" : "#424242"
    readonly property color textMuted: darkMode ? "#929292" : "#707070"
    // 暗色强调色 #479ef5 较亮：白色文字对比度仅 2.8:1，改用近黑文字（约 7:1）
    readonly property color textOnAccent: darkMode ? "#0b0b0b" : "#ffffff"
    readonly property color accent: darkMode ? "#479ef5" : "#0f6cbd"
    readonly property color accentHover: darkMode ? "#62abf5" : "#115ea3"
    readonly property color accentPressed: darkMode ? "#2886de" : "#0c3b5e"
    readonly property color accentSoft: darkMode ? "#153a55" : "#e5f1fb"
    readonly property color success: darkMode ? "#54b948" : "#0e700e"
    readonly property color successSoft: darkMode ? "#1f3a1f" : "#e7f4e7"
    readonly property color warning: darkMode ? "#fce100" : "#9d5d00"
    readonly property color warningSoft: darkMode ? "#3d3510" : "#fff4ce"
    readonly property color danger: darkMode ? "#ff99a4" : "#c42b1c"
    readonly property color dangerSoft: darkMode ? "#442726" : "#fde7e9"
    readonly property color neutral: darkMode ? "#929292" : "#707070"
    readonly property color imageCanvas: darkMode ? "#111111" : "#e5e5e5"
    readonly property color imageCheckerA: darkMode ? "#171717" : "#ececec"
    readonly property color imageCheckerB: darkMode ? "#1d1d1d" : "#f4f4f4"

    readonly property int radius: Theme.radiusXLarge
    readonly property int controlRadius: 4

    // Fluent 2 corner ramp: 2 / 4 / 6 / 8.
    readonly property int radiusSmall: 2
    readonly property int radiusLarge: 6
    readonly property int radiusXLarge: 8

    readonly property int spacingXs: 4
    readonly property int spacingSm: 8
    readonly property int spacingMd: 12
    readonly property int spacingLg: 16
    readonly property int spacingXxl: 32

    // Type ramp. The compact sizes stay in use for dense industrial tables;
    // fontBodyLarge is the Fluent Body1 value for forms and dialogs.
    readonly property int fontCaption: 10
    readonly property int fontBody: 12
    readonly property int fontBodyLarge: 14
    readonly property int fontSubtitle: 14
    readonly property int lineHeightBody: 16
    readonly property int lineHeightBodyLarge: 20

    readonly property int durationFast: 150
    readonly property int durationNormal: 250
    readonly property int durationSlow: 300

    // Fluent focus visual: a 2px high-contrast outer ring plus a 1px ring of
    // the opposite colour, so focus stays visible on any surface.
    readonly property int focusRingWidth: 2
    readonly property int focusRingInnerWidth: 1
    readonly property color focusRingOuter: darkMode ? "#ffffff" : "#000000"
    readonly property color focusRingInner: darkMode ? "#000000" : "#ffffff"

    // Elevation tokens mirror the Fluent shadow ramp; pair them with a
    // surfaceRaised fill and a border rather than a heavy drop shadow.
    readonly property color shadow: darkMode ? "#66000000" : "#26000000"
}


