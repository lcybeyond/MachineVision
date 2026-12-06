// ===== 等待启动 (wait) =====
var lastOk = getResult("inspectionOk") === true
var lastMean = Number(getResult("grayMean"))
setResult("inspectionOk", false)
if (lastMean >= 0 && getResult("grayMean") !== undefined) {
    setStatus("等待启动按钮 · 上次灰度均值: " + lastMean.toFixed(2)
              + (lastOk ? " OK" : " NG"))
} else {
    setStatus("等待启动按钮")
}
log("等待启动按钮：IO start（modbus1 寄存器 0 bit0）或状态机页发送事件 start")

// ===== 前往拍照位 (move) =====
moveToPoint("photo")
setResult("photoPosition", motionPositions()["X"])
log("拍照位 X: " + motionPositions()["X"])
raiseEvent("moved")

// ===== 拍照检测 (inspect) =====
var image = capture("camera1")
if (!image || image.data === undefined) {
    setResult("grayMean", -1)
    setResult("inspectionOk", false)
    setVerdict("ng")
    setStatus("采图失败 · NG")
} else {
    var data = image.data
    var pixelCount = image.width * image.height
    var sum = 0
    for (var i = 0; i < data.length; i += 4)
        sum += data[i] * 0.299 + data[i + 1] * 0.587 + data[i + 2] * 0.114
    var grayMean = pixelCount > 0 ? sum / pixelCount : 0
    var ok = grayMean > 20
    setResult("grayMean", grayMean)
    setResult("inspectionOk", ok)
    setResult("imageWidth", image.width)
    setResult("imageHeight", image.height)
    setVerdict(ok ? "ok" : "ng")
    setStatus("灰度均值: " + grayMean.toFixed(2) + (ok ? " · OK" : " · NG"))
    log("灰度均值: " + grayMean.toFixed(2) + (ok ? " · OK" : " · NG"))
}
raiseEvent("inspected")

// ===== 回传结果 (report) =====
var ok = getResult("inspectionOk") === true
var mean = Number(getResult("grayMean"))
if (mean < 0) mean = 0
// Modbus TCP 回传：400 = 判定（1 OK / 0 NG），401 = 灰度均值（取整）
writeRegs("modbus1", 400, [ok ? 1 : 0, Math.round(mean)])
setResult("reportedVerdict", ok ? "ok" : "ng")
setStatus("结果已回传 modbus1[400]=" + (ok ? 1 : 0) + " [401]=" + Math.round(mean))
log("结果已回传 modbus1[400]=" + (ok ? 1 : 0) + " [401]=" + Math.round(mean))
raiseEvent("reported")

// ===== 返回原点 (home) =====
moveToPoint("home")
setResult("homePosition", motionPositions()["X"])
log("回原点 X: " + motionPositions()["X"])
raiseEvent("homed")

