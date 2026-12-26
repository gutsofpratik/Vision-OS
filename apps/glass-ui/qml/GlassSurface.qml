import QtQuick
import QtQuick.Window
import QtQuick.Shapes

// Full-bleed window surface with REAL window corners
// (Pratik Dec 26 rough-edge audit): 16 apps painted a square
// anchors.fill Rectangle over GlassWindow's rounded body, so
// every corner was a rough square poking past the hairline
// frame -- the "rough rectangle" edge. This is the shared
// replacement: one antialiased Shape path, per-corner radii
// following the window state (normal: all rounded;
// maximised: top square, bottom rounded; fullscreen: square),
// filled exactly once. Per-corner overrides (-1 = auto) cover
// surfaces that meet a sidebar divider or sit under a toolbar
// (Settings content: square top + square bottom-left,
// rounded bottom-right).
Item {
    id: root
    property color color: Theme.contentSurface
    property real radiusTopLeft: -1
    property real radiusTopRight: -1
    property real radiusBottomRight: -1
    property real radiusBottomLeft: -1
    readonly property var _win: Window.window
    readonly property real _top: root._win && root._win._topRadius !== undefined ? root._win._topRadius : Theme.windowRadius
    readonly property real _bottom: root._win && root._win._bottomRadius !== undefined ? root._win._bottomRadius : Theme.windowRadius
    readonly property real _cap: Math.max(0, Math.min(root.width / 2, root.height / 2))
    function _r(override, auto) {
        return Math.max(0, Math.min(root._cap, override >= 0 ? override : auto));
    }
    readonly property real _rTL: root._r(root.radiusTopLeft, root._top)
    readonly property real _rTR: root._r(root.radiusTopRight, root._top)
    readonly property real _rBR: root._r(root.radiusBottomRight, root._bottom)
    readonly property real _rBL: root._r(root.radiusBottomLeft, root._bottom)
    Shape {
        anchors.fill: parent
        antialiasing: true
        ShapePath {
            fillColor: root.color
            strokeColor: "transparent"
            strokeWidth: 0
            startX: root._rTL
            startY: 0
            PathLine {
                x: root.width - root._rTR
                y: 0
            }
            PathArc {
                x: root.width
                y: root._rTR
                radiusX: root._rTR
                radiusY: root._rTR
            }
            PathLine {
                x: root.width
                y: root.height - root._rBR
            }
            PathArc {
                x: root.width - root._rBR
                y: root.height
                radiusX: root._rBR
                radiusY: root._rBR
            }
            PathLine {
                x: root._rBL
                y: root.height
            }
            PathArc {
                x: 0
                y: root.height - root._rBL
                radiusX: root._rBL
                radiusY: root._rBL
            }
            PathLine {
                x: 0
                y: root._rTL
            }
            PathArc {
                x: root._rTL
                y: 0
                radiusX: root._rTL
                radiusY: root._rTL
            }
        }
    }
}
