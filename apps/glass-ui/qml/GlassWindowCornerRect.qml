// Internal to GlassWindow (not a public GlassUI type; CMake keeps
// it out of the qmldir). Qt < 6.7 fallback for the window chrome
// rects (body / hairline frame): Rectangle's per-corner radii
// (topLeftRadius & friends) only exist from Qt 6.7, and assigning
// them on Qt 6.4 is a load-time error that takes down the whole
// GlassWindow type -- every app fails to start. An inline Loader
// sourceComponent does NOT dodge it (the file is compiled whole,
// active or not; verified on 6.4), so the per-corner variant
// lives in GlassWindowCornerRectPerCorner.qml and GlassWindow's
// Loaders pick the source by feature detection, never naming the
// 6.7 properties in a file 6.4 must parse.
//
// Same shape without per-corner radii: one uniform-radius rect
// shifted inside a clipped Item. The states GlassWindow actually
// uses are exact (batch852 F3/F4 typed tl/tr/bl/brRadius inputs,
// defaulted, no ambient window lookup): frame normal
// (all radius, offset 0), maximised (top 0, bottom radius: top
// arcs above the clip, square flush under the menu bar, bottom
// rounded), fullscreen (0/0), and body beside a sidebar (divider
// side 0, outer side radius: shifted sideways so the divider
// arcs sit off-clip and that edge is square flush -- LTR divider
// left, RTL divider right). The clip also keeps the shifted rect
// from bleeding outside the window during entrance/minimise
// scale. Only the body gradient's stops ride the shift in
// maximised; GlassWindow pins that gradient flat (batch852 F6)
// so the two Qt paths cannot diverge. Shape/sheen/frame match.
import QtQuick

Item {
    id: root
    property real tlRadius: Theme.windowRadius
    property real trRadius: Theme.windowRadius
    property real blRadius: Theme.windowRadius
    property real brRadius: Theme.windowRadius
    // Fill/border API mirrored by the per-corner variant, set by
    // GlassWindow through Binding elements on the Loader item.
    property alias color: inner.color
    property alias gradient: inner.gradient
    property color borderColor: "transparent"
    property real borderWidth: 0
    readonly property real _r: Math.max(root.tlRadius, root.trRadius,
                                        root.blRadius, root.brRadius)
    readonly property bool _leftSquare: root.tlRadius === 0
                                        && root.blRadius === 0 && root._r > 0
    readonly property bool _rightSquare: root.trRadius === 0
                                         && root.brRadius === 0 && root._r > 0
    readonly property real _offsetY: Math.max(0, root.brRadius
                                               - root.trRadius)
        // AA on: Rectangle defaults antialiasing off and the
        // 22px window arc stair-stepped (Pratik Dec 26 rough
        // corner photo). One rect per window, cost is nil.
        antialiasing: true
    clip: true
    Accessible.ignored: true // decorative chrome paint (F8)
    Rectangle {
        id: inner
        antialiasing: true // F2: no stair-stepped arcs
        Accessible.ignored: true
        x: root._leftSquare ? -root._r : 0
        y: -root._offsetY
        width: root.width + (root._leftSquare || root._rightSquare
                             ? root._r : 0)
        height: root.height + root._offsetY
        radius: root._r
        border.color: root.borderColor; border.width: root.borderWidth
    }
    // The shifted rect's top border sits above the clip edge;
    // maximised still gets its top hairline (the per-corner frame
    // draws one across the square top edge).
    Rectangle {
        antialiasing: true
        Accessible.ignored: true
        visible: root._offsetY > 0 && root.borderWidth > 0
        width: root.width; height: root.borderWidth
        color: root.borderColor
    }
}
