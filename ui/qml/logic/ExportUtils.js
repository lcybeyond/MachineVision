.pragma library

// 导出相关小工具：CSV 字段转义与 file:// URL 转本地路径。
// 三个页面（运行结果、审计、配方导入导出）共用，避免各自复制一份后漂移。

function csvEscape(value) {
    var text = value === undefined || value === null ? "" : String(value)
    if (text.indexOf(",") >= 0 || text.indexOf("\"") >= 0 || text.indexOf("\n") >= 0
            || text.indexOf("\r") >= 0)
        return "\"" + text.replace(/"/g, "\"\"") + "\""
    return text
}

function localPath(url) {
    var text = String(url)
    if (text.indexOf("file://") === 0)
        text = text.substring(7)
    return decodeURIComponent(text)
}
