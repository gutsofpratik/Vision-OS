// Internal to GlassWindow (not a public GlassUI type; CMake keeps
// it out of the qmldir). Qt >= 6.7 variant of the window chrome
// rects (body / sheen / hairline frame) using Rectangle's native
// per-corner radii. This file must NEVER be loaded on Qt < 6.7:
// topLeftRadius & friends do not exist there and the assignment
// is a load-time error. GlassWindow feature-detects the property
// and only points its Loaders here when it exists; older Qt gets
// GlassWindowCornerRect.qml, which reproduces the same shape
// with a shifted uniform-radius rect. Keep the property API
// (win radii in, color/gradient/borderColor/borderWidth set by
// GlassWindow) identical across both files.
import QtQuick
import QtQuick.Window

Rectangle {
    id: root
    property var win: Window.window
    readonly property int topRadius: root.win ? root.win._topRadius : 0
    readonly property int bottomRadius: root.win ? root.win._bottomRadius : 0
    property color borderColor: "transparent"
    property int borderWidth: 0
    // color / gradient are Rectangle's own, set by GlassWindow.
    topLeftRadius: root.topRadius; topRightRadius: root.topRadius
    bottomLeftRadius: root.bottomRadius
    bottomRightRadius: root.bottomRadius
    border.color: root.borderColor; border.width: root.borderWidth
}
