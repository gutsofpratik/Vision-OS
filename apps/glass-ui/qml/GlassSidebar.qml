import QtQuick
import GlassUI
import QtQuick.Shapes

// Integrated sidebar (Pratik Dec 20 + Dec 23 photo proof):
// ONE window, sidebar attached flush inside it -- no floating
// pane, no inset, no gap, full window height so the traffic
// lights live inside it (f-0232 Finder / f-1486 Settings).
// A sidebar that stops below the toolbar leaves the
// GlassWindow body cut-out clear above/below it: wallpaper
// strip + rounded slab corners (Disks photo Dec 23). Left
// corners follow the window radius, content edge is a
// hairline divider into the pure content surface.
// edge "right" mirrors it for inspector/history panes
// (Translate). squareTop/squareBottom for panes that sit
// under a full-width toolbar (Calculator history).
// SINGLE-PATH FILL (Pratik Dec 26 photos): the old build was a
// rounded Rectangle plus a full-height square-off Rectangle
// (width = windowRadius) painted OVER it in the same
// translucent colour. Translucent-over-translucent composites:
// alpha 0.84 over 0.84 = 0.974, so a 22px near-black strip ran
// down the sidebar's content edge in dark mode (and a milky
// strip in light). The material is now ONE antialiased Shape
// path -- rounded on the window edge, square on the content
// edge -- filled exactly once, so the frost is uniform edge
// to edge and the corner arc is AA-smooth instead of the
// aliased Rectangle stair Pratik photographed.
Item {
    id: root
    property string edge: "left" // left | right
    property bool squareTop: false
    property bool squareBottom: false
    // Scroll-edge frost: rows scrolling under the traffic
    // row / bottom edge fade into the sidebar material --
    // never a black shadow (material law). Enable where a
    // Flickable runs the full sidebar height.
    property bool scrollEdge: false
    property color color: Theme.sidebarGlass
    property int radius: Theme.windowRadius
    readonly property bool _right: root.edge === "right"
    // Corner radii, clamped so a collapsing sidebar (width
    // animating to 0) never inverts the path.
    readonly property real _r: Math.max(0, Math.min(root.radius, root.width / 2, root.height / 2))
    readonly property real _rTL: root._right || root.squareTop ? 0 : root._r
    readonly property real _rTR: !root._right || root.squareTop ? 0 : root._r
    readonly property real _rBR: !root._right || root.squareBottom ? 0 : root._r
    readonly property real _rBL: root._right || root.squareBottom ? 0 : root._r
    Shape {
    // batch1052 F8: draggable divider (mac sidebar resize).
    // Only where the pane width IS Theme.sidebarWidth (the
    // toggle apps); fixed panes (Calculator tape, inspectors)
    // stay inert. Width clamps 160-340, persists per app.
    MouseArea {
        anchors.top: parent.top; anchors.bottom: parent.bottom
        anchors.right: root._right ? undefined : parent.right
        anchors.left: root._right ? parent.left : undefined
        anchors.rightMargin: root._right ? 0 : -3
        anchors.leftMargin: root._right ? -3 : 0
        width: 7; z: 5
        enabled: root.width > 1
                 && Math.abs(root.width - Theme.sidebarWidth) < 24
        cursorShape: Qt.SplitHCursor
        property real _startX: 0
        property int _startW: 0
        onPressed: mouse => {
            _startX = mapToItem(null, mouse.x, 0).x
            _startW = Theme.sidebarWidth }
        onPositionChanged: mouse => {
            if (!pressed) return
            var dx = mapToItem(null, mouse.x, 0).x - _startX
            Theme.sidebarWidth = Math.max(160, Math.min(340,
                _startW + (root._right ? -dx : dx))) }
        onReleased: Prefs.setSidebarWidthState(Theme.sidebarWidth)
        onDoubleClicked: {
            Theme.sidebarWidth = 216
            Prefs.setSidebarWidthState(216) }
    }
    Component.onCompleted: {
        var w = Prefs.sidebarWidthState()
        if (w > 0 && Math.abs(root.width - Theme.sidebarWidth) < 24)
            Theme.sidebarWidth = w
    }
        anchors.fill: parent
        antialiasing: true
        // antialiasing on the Shape (not a Rectangle) is what
        // smooths the 22px arc; rendererType is read-only on
        // Qt 6.4 and preferredRendererType is 6.6+, so the
        // default renderer stands on every Qt we ship.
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
    // Hairline divider on the content edge.
    Rectangle {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: root._right ? undefined : parent.right
        anchors.left: root._right ? parent.left : undefined
        width: 1
        color: Theme.separator
    }
    // Scroll-edge frost strips (above scrolling rows z:0,
    // below traffic/header z:2 in the adopting apps). The
    // overlay alpha tops out at 0.3 of the material colour:
    // the old root.color.a + 0.12 (~0.96) composited over the
    // already-translucent sidebar into a near-opaque dark
    // band across the top 44px -- the "black strip" read.
    // Half-alpha still fades rows into the frost without
    // darkening the wallpaper the sidebar is showing.
    // Inset past the corner arcs: a full-width gradient rect
    // squares off the rounded corner with a frost triangle.
    Rectangle {
        visible: root.scrollEdge
        z: 1
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.leftMargin: root._rTL
        anchors.right: parent.right
        anchors.rightMargin: root._rTR
        height: 36
        gradient: Gradient {
            GradientStop {
                position: 0
                color: Qt.rgba(root.color.r, root.color.g, root.color.b, 0.3)
            }
            GradientStop {
                position: 1
                color: Qt.rgba(root.color.r, root.color.g, root.color.b, 0)
            }
        }
    }
    Rectangle {
        visible: root.scrollEdge
        z: 1
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.leftMargin: root._rBL
        anchors.right: parent.right
        anchors.rightMargin: root._rBR
        height: 28
        gradient: Gradient {
            GradientStop {
                position: 0
                color: Qt.rgba(root.color.r, root.color.g, root.color.b, 0)
            }
            GradientStop {
                position: 1
                color: Qt.rgba(root.color.r, root.color.g, root.color.b, 0.3)
            }
        }
    }
}
