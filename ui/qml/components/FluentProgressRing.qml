import QtQuick
import QtQuick.Shapes
import com.lcy.theme
pragma ComponentBehavior: Bound

// Fluent progress ring. Determinate when `indeterminate` is false: `value`
// runs 0..1. Indeterminate spins a quarter arc instead of reporting progress.
Item {
    id: root

    property real value: 0
    property bool indeterminate: false
    property int thickness: 3
    property color ringColor: Theme.accent
    property color trackColor: Theme.surfaceMuted
    property int diameter: 32

    readonly property int size: Math.min(width > 0 ? width : diameter,
                                          height > 0 ? height : diameter)

    implicitWidth: diameter
    implicitHeight: diameter
    Accessible.role: Accessible.ProgressBar
    Accessible.name: qsTr("Progress")

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeWidth: root.thickness
            strokeColor: root.trackColor
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            PathAngleArc {
                centerX: root.width / 2
                centerY: root.height / 2
                radiusX: (root.size - root.thickness) / 2
                radiusY: (root.size - root.thickness) / 2
                startAngle: 0
                sweepAngle: 359.9
            }
        }

        ShapePath {
            strokeWidth: root.thickness
            strokeColor: root.ringColor
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            PathAngleArc {
                centerX: root.width / 2
                centerY: root.height / 2
                radiusX: (root.size - root.thickness) / 2
                radiusY: (root.size - root.thickness) / 2
                startAngle: -90
                sweepAngle: root.indeterminate
                            ? 90
                            : Math.max(0.01, Math.min(1, root.value) * 360)
            }
        }
    }

    RotationAnimator on rotation {
        running: root.indeterminate && root.visible
        from: 0
        to: 360
        duration: 1200
        loops: Animation.Infinite
    }

    Behavior on ringColor { ColorAnimation { duration: Theme.durationFast } }
}
