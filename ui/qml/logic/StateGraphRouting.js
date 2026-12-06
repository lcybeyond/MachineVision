.pragma library

// 状态机迁移连线的正交路由：只走水平/垂直段，每个拐角都是 90°。
// 返回 { orientation, points, drag }，drag 是中间可拖动的线段矩形，
// 用于在画布上提供"拖动连线调整布局"的交互。
//
// nodeWidth/nodeHeight 与 StateNode 的尺寸一致（184x82）。

var nodeWidth = 184
var nodeHeight = 82

function centerOf(nodeX, nodeY) {
    return { x: nodeX + nodeWidth / 2, y: nodeY + nodeHeight / 2 }
}

// 自环：从右侧绕出再回到顶部
function selfLoop(nodeX, nodeY, offset) {
    var right = nodeX + nodeWidth
    var loopWidth = Math.max(36, 48 + Math.abs(offset))
    var top = nodeY - 34 - Math.max(0, offset * 0.25)
    var points = [
        { x: right, y: nodeY + nodeHeight * 0.35 },
        { x: right + loopWidth, y: nodeY + nodeHeight * 0.35 },
        { x: right + loopWidth, y: top },
        { x: nodeX + nodeWidth * 0.5, y: top },
        { x: nodeX + nodeWidth * 0.5, y: nodeY }
    ]
    return {
        orientation: "horizontal",
        points: points,
        drag: {
            x: right + loopWidth - 6,
            y: top,
            width: 12,
            height: nodeY + nodeHeight * 0.35 - top
        }
    }
}

function orthogonalPoints(fromX, fromY, toX, toY, offset) {
    if (fromX === toX && fromY === toY)
        return selfLoop(fromX, fromY, offset)

    var from = centerOf(fromX, fromY)
    var to = centerOf(toX, toY)
    var dx = to.x - from.x
    var dy = to.y - from.y
    // 水平占优但不重叠太近时才走左右两侧，否则走上下两侧，避免出现反向小折线
    var horizontal = Math.abs(dx) >= Math.abs(dy) && Math.abs(dx) >= nodeWidth * 0.9

    if (horizontal) {
        var dirX = dx >= 0 ? 1 : -1
        var startX = from.x + dirX * nodeWidth / 2
        var endX = to.x - dirX * nodeWidth / 2
        var startY = from.y
        var endY = to.y
        var midX = (startX + endX) / 2 + offset
        var points = [
            { x: startX, y: startY },
            { x: midX, y: startY },
            { x: midX, y: endY },
            { x: endX, y: endY }
        ]
        return {
            orientation: "horizontal",
            points: points,
            drag: {
                x: midX - 7,
                y: Math.min(startY, endY),
                width: 14,
                height: Math.max(24, Math.abs(endY - startY))
            }
        }
    }

    var dirY = dy >= 0 ? 1 : -1
    var startX2 = from.x
    var endX2 = to.x
    var startY2 = from.y + dirY * nodeHeight / 2
    var endY2 = to.y - dirY * nodeHeight / 2
    var midY = (startY2 + endY2) / 2 + offset
    var points2 = [
        { x: startX2, y: startY2 },
        { x: startX2, y: midY },
        { x: endX2, y: midY },
        { x: endX2, y: endY2 }
    ]
    return {
        orientation: "vertical",
        points: points2,
        drag: {
            x: Math.min(startX2, endX2),
            y: midY - 7,
            width: Math.max(24, Math.abs(endX2 - startX2)),
            height: 14
        }
    }
}

// 标签位置：水平路由放在竖直段中点右侧，竖直路由放在水平段中点上方
function labelPosition(route) {
    var points = route.points
    if (points.length < 4)
        return { x: points[0].x, y: points[0].y - 8 }
    if (route.orientation === "horizontal")
        return { x: points[1].x + 6, y: (points[1].y + points[2].y) / 2 - 6 }
    return { x: (points[1].x + points[2].x) / 2 + 6, y: points[1].y - 6 }
}
