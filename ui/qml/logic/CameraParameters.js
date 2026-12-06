.pragma library

// 相机参数的纯函数工具：数值解析、像素格式归一化、范围校验。
// 从 CameraPage 抽出，页面只保留 UI 绑定，便于单独测试。

function numberValue(text, fallback) {
    var value = Number(text)
    return isNaN(value) ? fallback : value
}

function formatValue(value, fallback) {
    var number = Number(value)
    return isNaN(number) ? String(fallback) : String(number)
}

function positiveValue(value, fallback) {
    var number = Number(value)
    return isNaN(number) || number <= 0 ? fallback : number
}

function normalizedFormat(value) {
    return String(value || "").toLowerCase().replace(/[\s_-]+/g, "")
}

function pixelFormatDisplay(value) {
    var format = normalizedFormat(value)
    if (format === "")
        return ""
    if (format === "mono8" || format === "mono")
        return "Mono8"
    if (format === "rgb8" || format === "rgb8packed")
        return "RGB8"
    if (format === "bgr8" || format === "bgr8packed")
        return "BGR8"
    if (format === "bayerrg8")
        return "BayerRG8"
    if (format === "bayergr8")
        return "BayerGR8"
    if (format === "bayerbg8")
        return "BayerBG8"
    if (format === "bayergb8")
        return "BayerGB8"
    return String(value)
}

function pixelFormatWireValue(value, providerId) {
    var display = pixelFormatDisplay(value)
    if (providerId !== "aravis.genicam")
        return display
    if (display === "RGB8")
        return "RGB8Packed"
    if (display === "BGR8")
        return "BGR8Packed"
    return display
}

function pixelFormatOptions(providerId) {
    return providerId === "aravis.genicam"
            ? ["Mono8", "RGB8", "BGR8", "BayerRG8", "BayerGR8", "BayerGB8", "BayerBG8"]
            : ["Mono8", "RGB8", "BGR8"]
}

// tr 为翻译函数（Language.text），保持本模块不依赖 QML 单例
function validateParameters(values, tr) {
    var issues = []
    function check(label, key, min, max, unit) {
        var value = values[key]
        if (value === undefined || value === null || isNaN(value)) {
            issues.push(tr("参数不是有效数字") + "：" + label)
            return
        }
        if (value < min)
            issues.push(label + " " + tr("不能小于") + " " + min + unit)
        else if (value > max)
            issues.push(label + " " + tr("不能大于") + " " + max + unit)
    }
    check(tr("曝光 us"), "exposureTimeUs", 1, 10000000, " µs")
    check(tr("增益"), "gain", -100, 1000, "")
    check(tr("帧率"), "frameRate", 0.1, 1000, " fps")
    check("ROI X", "offsetX", 0, 16384, " px")
    check("ROI Y", "offsetY", 0, 16384, " px")
    check(tr("宽度"), "width", 1, 16384, " px")
    check(tr("高度"), "height", 1, 16384, " px")
    check(tr("超时 ms"), "timeoutMs", 1, 600000, " ms")
    return issues
}
