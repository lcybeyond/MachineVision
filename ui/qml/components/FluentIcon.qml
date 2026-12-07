import QtQuick
pragma ComponentBehavior: Bound

Item {
    id: root

    property string name: ""
    property color color: "#000000"
    property real strokeWidth: 1.8

    implicitWidth: 16
    implicitHeight: 16

    onNameChanged: canvas.requestPaint()
    onColorChanged: canvas.requestPaint()
    onStrokeWidthChanged: canvas.requestPaint()
    onWidthChanged: canvas.requestPaint()
    onHeightChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent

        onPaint: {
            var ctx = getContext("2d")
            ctx.clearRect(0, 0, root.width, root.height)
            if (root.width <= 0 || root.height <= 0)
                return

            ctx.save()
            ctx.scale(root.width / 24, root.height / 24)
            ctx.strokeStyle = root.color
            ctx.fillStyle = root.color
            ctx.lineWidth = root.strokeWidth
            ctx.lineCap = "round"
            ctx.lineJoin = "round"

            function strokePath(draw) {
                ctx.beginPath()
                draw()
                ctx.stroke()
            }

            function circle(x, y, radius) {
                ctx.beginPath()
                ctx.arc(x, y, radius, 0, Math.PI * 2)
            }

            function roundedRect(x, y, width, height, radius) {
                ctx.beginPath()
                ctx.moveTo(x + radius, y)
                ctx.lineTo(x + width - radius, y)
                ctx.quadraticCurveTo(x + width, y, x + width, y + radius)
                ctx.lineTo(x + width, y + height - radius)
                ctx.quadraticCurveTo(x + width, y + height, x + width - radius, y + height)
                ctx.lineTo(x + radius, y + height)
                ctx.quadraticCurveTo(x, y + height, x, y + height - radius)
                ctx.lineTo(x, y + radius)
                ctx.quadraticCurveTo(x, y, x + radius, y)
                ctx.closePath()
            }

            switch (root.name) {
            case "run":
                ctx.beginPath()
                ctx.moveTo(8, 5)
                ctx.lineTo(19, 12)
                ctx.lineTo(8, 19)
                ctx.closePath()
                ctx.fill()
                break
            case "recipes":
                strokePath(function() {
                    roundedRect(5, 4, 14, 16, 2)
                })
                strokePath(function() {
                    ctx.moveTo(8, 9)
                    ctx.lineTo(16, 9)
                    ctx.moveTo(8, 13)
                    ctx.lineTo(16, 13)
                    ctx.moveTo(8, 17)
                    ctx.lineTo(13, 17)
                })
                break
            case "connections":
                strokePath(function() {
                    ctx.moveTo(9, 8)
                    ctx.lineTo(7, 8)
                    ctx.arc(7, 11, 3, Math.PI * 1.5, Math.PI * 0.5)
                    ctx.lineTo(9, 14)
                    ctx.moveTo(15, 8)
                    ctx.lineTo(17, 8)
                    ctx.arc(17, 11, 3, Math.PI * 1.5, Math.PI * 0.5, true)
                    ctx.lineTo(15, 14)
                    ctx.moveTo(8, 11)
                    ctx.lineTo(16, 11)
                })
                break
            case "camera":
                strokePath(function() {
                    roundedRect(4, 7, 16, 12, 2)
                    ctx.moveTo(8, 7)
                    ctx.lineTo(9.5, 4.5)
                    ctx.lineTo(14.5, 4.5)
                    ctx.lineTo(16, 7)
                })
                circle(12, 13, 3.2)
                ctx.stroke()
                break
            case "scripts":
                strokePath(function() {
                    ctx.moveTo(8, 7)
                    ctx.lineTo(3, 12)
                    ctx.lineTo(8, 17)
                    ctx.moveTo(16, 7)
                    ctx.lineTo(21, 12)
                    ctx.lineTo(16, 17)
                    ctx.moveTo(14, 4)
                    ctx.lineTo(10, 20)
                })
                break
            case "state":
                strokePath(function() {
                    roundedRect(3, 4, 7, 6, 1.5)
                    roundedRect(14, 14, 7, 6, 1.5)
                    ctx.moveTo(10, 7)
                    ctx.lineTo(14, 7)
                    ctx.lineTo(14, 17)
                    ctx.lineTo(14, 17)
                })
                circle(14, 7, 1.2)
                ctx.fill()
                break
            case "database":
                strokePath(function() {
                    ctx.moveTo(5, 6)
                    ctx.bezierCurveTo(5, 3.8, 19, 3.8, 19, 6)
                    ctx.lineTo(19, 18)
                    ctx.bezierCurveTo(19, 20.2, 5, 20.2, 5, 18)
                    ctx.closePath()
                })
                strokePath(function() {
                    ctx.moveTo(5, 6)
                    ctx.bezierCurveTo(5, 8.2, 19, 8.2, 19, 6)
                    ctx.moveTo(5, 12)
                    ctx.bezierCurveTo(5, 14.2, 19, 14.2, 19, 12)
                })
                break
            case "table":
                strokePath(function() {
                    roundedRect(4, 5, 16, 14, 2)
                    ctx.moveTo(4, 10)
                    ctx.lineTo(20, 10)
                    ctx.moveTo(10, 10)
                    ctx.lineTo(10, 19)
                })
                break
            case "users":
                circle(9, 8, 3)
                ctx.stroke()
                strokePath(function() {
                    ctx.moveTo(3.5, 19)
                    ctx.bezierCurveTo(4.2, 15.8, 13.8, 15.8, 14.5, 19)
                    ctx.moveTo(15.5, 5.5)
                    ctx.bezierCurveTo(19, 5.5, 20, 10.5, 17, 11)
                    ctx.moveTo(17, 15.5)
                    ctx.bezierCurveTo(19, 15.8, 20.5, 17.3, 21, 19)
                })
                break
            case "variables":
                strokePath(function() {
                    ctx.moveTo(9, 4)
                    ctx.bezierCurveTo(5, 4, 7, 8, 3, 12)
                    ctx.bezierCurveTo(7, 16, 5, 20, 9, 20)
                    ctx.moveTo(15, 4)
                    ctx.bezierCurveTo(19, 4, 17, 8, 21, 12)
                    ctx.bezierCurveTo(17, 16, 19, 20, 15, 20)
                })
                break
            case "motion":
                // 运动轴：十字轴 + 箭头
                strokePath(function() {
                    ctx.moveTo(4, 12)
                    ctx.lineTo(20, 12)
                    ctx.moveTo(16, 8)
                    ctx.lineTo(20, 12)
                    ctx.lineTo(16, 16)
                    ctx.moveTo(12, 4)
                    ctx.lineTo(12, 20)
                    ctx.moveTo(8, 16)
                    ctx.lineTo(12, 20)
                    ctx.lineTo(16, 16)
                })
                circle(12, 12, 1.2)
                ctx.fill()
                break
            case "settings":
                strokePath(function() {
                    ctx.moveTo(4, 7)
                    ctx.lineTo(20, 7)
                    ctx.moveTo(4, 17)
                    ctx.lineTo(20, 17)
                })
                circle(9, 7, 2)
                ctx.fill()
                circle(15, 17, 2)
                ctx.fill()
                break
            case "sun":
                circle(12, 12, 4)
                ctx.stroke()
                strokePath(function() {
                    for (var i = 0; i < 8; ++i) {
                        var a = i * Math.PI / 4
                        ctx.moveTo(12 + Math.cos(a) * 7, 12 + Math.sin(a) * 7)
                        ctx.lineTo(12 + Math.cos(a) * 9, 12 + Math.sin(a) * 9)
                    }
                })
                break
            case "moon":
                ctx.beginPath()
                ctx.arc(13.5, 10.5, 6.5, Math.PI * 0.45, Math.PI * 1.55)
                ctx.bezierCurveTo(8.5, 16, 8.5, 7, 13.5, 4)
                ctx.closePath()
                ctx.fill()
                break
            case "logout":
                strokePath(function() {
                    ctx.moveTo(10, 5)
                    ctx.lineTo(5, 5)
                    ctx.lineTo(5, 19)
                    ctx.lineTo(10, 19)
                    ctx.moveTo(13, 8)
                    ctx.lineTo(18, 12)
                    ctx.lineTo(13, 16)
                    ctx.moveTo(8, 12)
                    ctx.lineTo(18, 12)
                })
                break
            case "plus":
                strokePath(function() {
                    ctx.moveTo(12, 5)
                    ctx.lineTo(12, 19)
                    ctx.moveTo(5, 12)
                    ctx.lineTo(19, 12)
                })
                break
            case "chevronUp":
                strokePath(function() {
                    ctx.moveTo(6, 15)
                    ctx.lineTo(12, 9)
                    ctx.lineTo(18, 15)
                })
                break
            case "chevronDown":
                strokePath(function() {
                    ctx.moveTo(6, 9)
                    ctx.lineTo(12, 15)
                    ctx.lineTo(18, 9)
                })
                break
            case "refresh":
                strokePath(function() {
                    ctx.arc(12, 12, 7, Math.PI * 0.2, Math.PI * 1.7)
                    ctx.moveTo(16.5, 4.5)
                    ctx.lineTo(18.5, 8)
                    ctx.lineTo(14.5, 8.5)
                })
                break
            case "pause":
                strokePath(function() {
                    ctx.moveTo(9, 5)
                    ctx.lineTo(9, 19)
                    ctx.moveTo(15, 5)
                    ctx.lineTo(15, 19)
                })
                break
            case "stop":
                roundedRect(6, 6, 12, 12, 1.5)
                ctx.fill()
                break
            case "expand":
                strokePath(function() {
                    ctx.moveTo(14, 5); ctx.lineTo(19, 5); ctx.lineTo(19, 10)
                    ctx.moveTo(10, 5); ctx.lineTo(5, 5); ctx.lineTo(5, 10)
                    ctx.moveTo(5, 14); ctx.lineTo(5, 19); ctx.lineTo(10, 19)
                    ctx.moveTo(14, 19); ctx.lineTo(19, 19); ctx.lineTo(19, 14)
                })
                break
            case "edit":
                strokePath(function() {
                    ctx.moveTo(5, 19)
                    ctx.lineTo(6, 14)
                    ctx.lineTo(16, 4)
                    ctx.lineTo(20, 8)
                    ctx.lineTo(10, 18)
                    ctx.closePath()
                    ctx.moveTo(14, 6)
                    ctx.lineTo(18, 10)
                })
                break
            case "check":
                strokePath(function() {
                    ctx.moveTo(5, 12)
                    ctx.lineTo(10, 17)
                    ctx.lineTo(20, 6)
                })
                break
            case "close":
                strokePath(function() {
                    ctx.moveTo(6, 6)
                    ctx.lineTo(18, 18)
                    ctx.moveTo(18, 6)
                    ctx.lineTo(6, 18)
                })
                break
            case "info":
                strokePath(function() {
                    ctx.moveTo(12, 11)
                    ctx.lineTo(12, 17)
                })
                circle(12, 7.5, 1.1)
                ctx.fill()
                strokePath(function() {
                    circle(12, 12, 9)
                })
                break
            case "warning":
                strokePath(function() {
                    ctx.moveTo(12, 4)
                    ctx.lineTo(21, 19)
                    ctx.lineTo(3, 19)
                    ctx.closePath()
                    ctx.moveTo(12, 9.5)
                    ctx.lineTo(12, 14)
                })
                circle(12, 16.6, 1.1)
                ctx.fill()
                break
            case "error":
                strokePath(function() {
                    circle(12, 12, 9)
                    ctx.moveTo(8.5, 8.5)
                    ctx.lineTo(15.5, 15.5)
                    ctx.moveTo(15.5, 8.5)
                    ctx.lineTo(8.5, 15.5)
                })
                break
            case "spinner":
                strokePath(function() {
                    ctx.arc(12, 12, 8, -Math.PI / 2, Math.PI * 0.9)
                })
                break
            case "network":
                strokePath(function() {
                    ctx.moveTo(7, 11); ctx.lineTo(17, 7)
                    ctx.moveTo(7, 13); ctx.lineTo(17, 17)
                })
                circle(5, 12, 2.2); ctx.stroke()
                circle(19, 6, 2.2); ctx.stroke()
                circle(19, 18, 2.2); ctx.stroke()
                break
            case "serial":
                strokePath(function() {
                    roundedRect(5, 7, 14, 10, 2)
                    ctx.moveTo(9, 17); ctx.lineTo(9, 20)
                    ctx.moveTo(12, 17); ctx.lineTo(12, 20)
                    ctx.moveTo(15, 17); ctx.lineTo(15, 20)
                    ctx.moveTo(9, 10); ctx.lineTo(9, 13)
                    ctx.moveTo(12, 10); ctx.lineTo(12, 13)
                    ctx.moveTo(15, 10); ctx.lineTo(15, 13)
                })
                break
            case "web":
                strokePath(function() {
                    circle(12, 12, 8)
                    ctx.moveTo(4, 12); ctx.lineTo(20, 12)
                    ctx.moveTo(12, 4)
                    ctx.bezierCurveTo(7, 8, 7, 16, 12, 20)
                    ctx.moveTo(12, 4)
                    ctx.bezierCurveTo(17, 8, 17, 16, 12, 20)
                })
                break
            case "mqtt":
                strokePath(function() {
                    roundedRect(4, 5, 16, 11, 2)
                    ctx.moveTo(8, 16); ctx.lineTo(8, 20); ctx.lineTo(12, 16)
                })
                circle(8, 10.5, 0.9); ctx.fill()
                circle(12, 10.5, 0.9); ctx.fill()
                circle(16, 10.5, 0.9); ctx.fill()
                break
            case "opcua":
                strokePath(function() {
                    ctx.moveTo(8, 11); ctx.lineTo(16, 7)
                    ctx.moveTo(8, 13); ctx.lineTo(16, 17)
                })
                circle(5, 12, 2.4); ctx.stroke()
                circle(19, 6, 2.4); ctx.stroke()
                circle(19, 18, 2.4); ctx.stroke()
                break
            case "plc":
                strokePath(function() {
                    roundedRect(5, 6, 14, 12, 2)
                    ctx.moveTo(9, 6); ctx.lineTo(9, 3)
                    ctx.moveTo(15, 6); ctx.lineTo(15, 3)
                    ctx.moveTo(9, 18); ctx.lineTo(9, 21)
                    ctx.moveTo(15, 18); ctx.lineTo(15, 21)
                })
                circle(9, 10.5, 0.9); ctx.fill()
                circle(12, 10.5, 0.9); ctx.fill()
                circle(15, 10.5, 0.9); ctx.fill()
                break
            default:
                break
            }

            ctx.restore()
        }
    }
}
