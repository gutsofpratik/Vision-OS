// Internal to GlassWindow (not a public GlassUI type; CMake keeps
// it out of the qmldir). Qt < 6.7 fallback for the window chrome
// rects (body / sheen / hairline frame): Rectangle's per-corner
// radii (topLeftRadius & friends) only exist from Qt 6.7, and
// assigning them on Qt 6.4 is a load-time error that takes down
// the whole GlassWindow type -- every app fails to start. An
// inline Loader sourceComponent does NOT dodge it (the file is
// compiled whole, active or not; verified on 6.4), so the
// per-corner variant lives in GlassWindowCornerRectPerCorner.qml
// and GlassWindow's Loaders pick the source by feature detection,
// never naming the 6.7 properties in a file 6.4 must parse.
//
// Same shape without per-corner radii: one uniform-radius rect
// shifted up by (bottom - top) inside a clipped Item. The states
// GlassWindow actually uses are exact: normal (top == bottom,
// offset 0), maximised (top 0, bottom radius: the top arcs sit
// above the clip edge, so the top corners are square flush under
// the menu bar while the bottom corners keep their radius), and
// fullscreen (0/0). The clip also keeps the shifted rect from
// bleeding above the window during the entrance/minimise scale.
// Only the body gradient's stops ride the shift in maximised
// (a few px); shape, sheen and frame are pixel-identical.
import QtQuick
import QtQuick.Window

Item {
    id: root
    // Radii come from the owning GlassWindow (dynamic API, same
    // idiom as TrafficLights.win) so GlassWindow needs no
    // per-Loader radius plumbing; they track maximise/fullscreen
    // toggles live through these bindings.
    property var win: Window.window
    readonly property int topRadius: root.win ? root.win._topRadius : 0
    readonly property int bottomRadius: root.win ? root.win._bottomRadius : 0
    readonly property int _offset: Math.max(0,
                                            root.bottomRadius - root.topRadius)
    // Fill/border API mirrored by the per-corner variant, set by
    // GlassWindow through Binding elements on the Loader item.
    property alias color: inner.color
    property alias gradient: inner.gradient
    property color borderColor: "transparent"
    property int borderWidth: 0
    clip: true
    Rectangle {
        id: inner
        x: 0; y: -root._offset
        width: root.width; height: root.height + root._offset
        radius: root.bottomRadius
        border.color: root.borderColor; border.width: root.borderWidth
    }
    // The shifted rect's top border sits above the clip edge;
    // maximised still gets its top hairline (the per-corner frame
    // draws one across the square top edge).
    Rectangle {
        visible: root._offset > 0 && root.borderWidth > 0
        width: root.width; height: root.borderWidth
        color: root.borderColor
    }
}
