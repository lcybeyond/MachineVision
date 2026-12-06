pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import com.lcy.language
import com.lcy.theme
import "../components"
import "../logic/StateGraphRouting.js" as GraphRouting

// 状态机图画布：网格、迁移连线、状态节点与空状态提示。
// 通过 page 属性访问页面模型与交互函数（选中、拖动、迁移）。
Flickable {
    id: canvasRoot

    property var page: null


    clip: true
    contentWidth: graphSurface.width
    contentHeight: graphSurface.height
    boundsBehavior: Flickable.StopAtBounds

    ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }
    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

    Item {
        id: graphSurface
        width: 2200
        height: 1400
        scale: 1

        Rectangle {
            anchors.fill: parent
            color: Theme.canvas
        }

        Canvas {
            id: transitionCanvas
            anchors.fill: parent
            z: 1

            property int graphRevision: canvasRoot.page.revision
            onGraphRevisionChanged: requestPaint()
            Component.onCompleted: requestPaint()

            onPaint: {
                var ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)

                // 网格背景
                ctx.strokeStyle = Theme.surface
                ctx.lineWidth = 1
                for (var gx = 0; gx < width; gx += 36) {
                    ctx.beginPath()
                    ctx.moveTo(gx, 0)
                    ctx.lineTo(gx, height)
                    ctx.stroke()
                }
                for (var gy = 0; gy < height; gy += 36) {
                    ctx.beginPath()
                    ctx.moveTo(0, gy)
                    ctx.lineTo(width, gy)
                    ctx.stroke()
                }

                for (var i = 0; i < canvasRoot.page.transitionModelRef.count; ++i) {
                    var route = canvasRoot.page.transitionRoute(i)
                    if (!route)
                        continue
                    var transition = canvasRoot.page.transitionModelRef.get(i)
                    var points = route.points
                    var selected = transition.transitionId === canvasRoot.page.selectedTransitionId
                    var highlight = canvasRoot.page.connectFromId === transition.fromState

                    ctx.strokeStyle = selected ? Theme.warning
                        : (highlight ? Theme.accent : Theme.borderStrong)
                    ctx.fillStyle = ctx.strokeStyle
                    ctx.lineWidth = selected ? 2.5 : 1.5
                    ctx.beginPath()
                    ctx.moveTo(points[0].x, points[0].y)
                    for (var p = 1; p < points.length; ++p)
                        ctx.lineTo(points[p].x, points[p].y)
                    ctx.stroke()

                    // 箭头方向取最后一段（正交线，因此一定是 0/90/180/270 度）
                    var last = points[points.length - 1]
                    var prev = points[points.length - 2]
                    var angle = Math.atan2(last.y - prev.y, last.x - prev.x)
                    var arrowSize = 8
                    ctx.beginPath()
                    ctx.moveTo(last.x, last.y)
                    ctx.lineTo(last.x - arrowSize * Math.cos(angle - Math.PI / 6),
                               last.y - arrowSize * Math.sin(angle - Math.PI / 6))
                    ctx.lineTo(last.x - arrowSize * Math.cos(angle + Math.PI / 6),
                               last.y - arrowSize * Math.sin(angle + Math.PI / 6))
                    ctx.closePath()
                    ctx.fill()

                    var label = GraphRouting.labelPosition(route)
                    ctx.font = "11px sans-serif"
                    ctx.fillStyle = selected ? Theme.warning : Theme.textSecondary
                    ctx.fillText(transition.eventName, label.x, label.y)
                }
            }
        }

        // 连线中间段拖动把手：水平路由拖左右、竖直路由拖上下，双击恢复默认
        Repeater {
            model: canvasRoot.page.transitionModelRef

            delegate: Item {
                id: routeHandle
                required property int index
                required property string transitionId

                readonly property var route: {
                    canvasRoot.page.revision
                    return canvasRoot.page.transitionRoute(routeHandle.index)
                }
                readonly property bool horizontalRoute: route !== null
                                                      && route.orientation === "horizontal"

                x: route !== null ? route.drag.x : -1000
                y: route !== null ? route.drag.y : -1000
                width: route !== null ? route.drag.width : 0
                height: route !== null ? route.drag.height : 0
                z: 1.5

                Rectangle {
                    anchors.fill: parent
                    color: Theme.accentSoft
                    opacity: routeHover.containsMouse
                             || canvasRoot.page.selectedTransitionId === routeHandle.transitionId
                             ? 0.35 : 0.0
                    radius: 3
                }

                MouseArea {
                    id: routeHover
                    anchors.fill: parent
                    hoverEnabled: true
                    preventStealing: true
                    cursorShape: routeHandle.horizontalRoute
                                 ? Qt.SizeHorCursor : Qt.SizeVerCursor

                    property point pressPoint: Qt.point(0, 0)
                    property real startOffset: 0
                    property bool routeDragged: false

                    onPressed: function(mouse) {
                        canvasRoot.page.selectedTransitionId = routeHandle.transitionId
                        canvasRoot.page.revision += 1
                        pressPoint = mapToItem(graphSurface, mouse.x, mouse.y)
                        startOffset = canvasRoot.page.transitionRouteOffset(routeHandle.index)
                        routeDragged = false
                    }
                    onPositionChanged: function(mouse) {
                        if (!pressed || !routeHandle.route)
                            return
                        var current = mapToItem(graphSurface, mouse.x, mouse.y)
                        var delta = routeHandle.horizontalRoute
                                ? current.x - pressPoint.x
                                : current.y - pressPoint.y
                        if (Math.abs(delta) < 2 && !routeDragged)
                            return
                        routeDragged = true
                        canvasRoot.page.setTransitionRouteOffset(routeHandle.index,
                                                                 startOffset + delta)
                    }
                    onReleased: {
                        if (routeDragged)
                            canvasRoot.page.markDirty("已调整连线路径")
                    }
                    onDoubleClicked: canvasRoot.page.resetTransitionRoute(routeHandle.index)
                }
            }
        }

        Repeater {
            model: canvasRoot.page.stateModelRef
            delegate: StateNode {
                id: stateNode
                required property string stateId
                required property string title
                required property real nodeX
                required property real nodeY
                required property bool arrayEnabled
                required property int arrayPointCount

                nodeId: stateNode.stateId
                nodeTitle: stateNode.title
                positionX: stateNode.nodeX
                positionY: stateNode.nodeY
                selected: stateNode.stateId === canvasRoot.page.selectedStateId
                initialState: stateNode.stateId === canvasRoot.page.initialId
                activeState: stateNode.stateId === canvasRoot.page.activeStateId
                             || (canvasRoot.page.activeStateIds
                                 && canvasRoot.page.activeStateIds.indexOf(stateNode.stateId) >= 0)
                connectionSource: stateNode.stateId === canvasRoot.page.connectFromId
                arrayEnabled: stateNode.arrayEnabled
                arrayPointCount: stateNode.arrayPointCount
                onNodeClicked: function(id) { canvasRoot.page.selectState(id) }
                onNodeMoved: function(id, x, y) { canvasRoot.page.moveState(id, x, y) }
            }
        }

        Label {
            anchors.centerIn: parent
            visible: canvasRoot.page.stateModelRef.count === 0
            text: Language.text("还没有状态")
            color: Theme.textMuted
            font.pixelSize: 14
        }
    }
}
