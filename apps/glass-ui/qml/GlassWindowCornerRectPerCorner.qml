// Internal to GlassWindow (not a public GlassUI type; CMake keeps
// it out of the qmldir). Qt >= 6.7 variant of the window chrome
// rects (body / hairline frame) using Rectangle's native
// per-corner radii. This file must NEVER be loaded on Qt < 6.7:
// topLeftRadius & friends do not exist there and the assignment
// is a load-time error. GlassWindow feature-detects the property
// and only points its Loaders here when it exists; older Qt gets
// GlassWindowCornerRect.qml, which reproduces the same shape
// with a shifted uniform-radius rect. Keep the property API
// identical across both files (batch852 F3/F4): typed per-corner
// radius inputs (tl/tr/bl/brRadius, defaulted to the window
// radius so a non-GlassWindow host never silently collapses to
// square corners), color/gradient/borderColor/borderWidth set by
// GlassWindow through Bindings -- no ambient window lookup.
import QtQuick

Rectangle {
    id: root
    property real tlRadius: Theme.windowRadius
    property real trRadius: Theme.windowRadius
    property real blRadius: Theme.windowRadius
    property real brRadius: Theme.windowRadius
    property color borderColor: "transparent"
    property real borderWidth: 0
    // color / gradient are Rectangle's own, set by GlassWindow.
    antialiasing: true // see GlassWindowCornerRect (Dec 26)
    // Decorative chrome paint only (batch852 F2/F8): antialiased
    // arcs (Rectangle defaults AA off; the 22px corners stair-
    // stepped over contrasting wallpaper, worst Clear/light and
    // software-RHI where no MSAA can be assumed), never an AT node.
    antialiasing: true
    Accessible.ignored: true
    topLeftRadius: root.tlRadius; topRightRadius: root.trRadius
    bottomLeftRadius: root.blRadius
    bottomRightRadius: root.brRadius
    border.color: root.borderColor; border.width: root.borderWidth
}
