import QtQuick
// Scroll-edge frost (Pratik Dec 20, video Finder): when content
// scrolls under the toolbar (top) or reaches the window's
// bottom edge, it BLURS/frosts into the pure content surface.
// It is never a black shadow gradient. This strip is the
// content-colour frost fade: opaque surface colour at the edge
// dissolving into the scrolling content, so rows soften and
// vanish into white (light) / charcoal (dark) exactly like the
// video scroll edge. Sampled backdrop blur is compositor work
// (KWin material); this in-scene frost is the always-painting
// layer under software RHI where shader effects render nothing.
Item {
    id: root
    // "top": frost hangs below the toolbar, content fades up
    // into it. "bottom": frost rises from the bottom edge.
    property string edge: "top"
    // Frost exists only while content is actually scrolled under
    // the edge. Always-on, it washed the list header + first row
    // into a grey band at rest (video f-0242 header is crisp).
    property bool active: true
    opacity: active ? 1 : 0
    visible: opacity > 0.01
    Behavior on opacity { NumberAnimation {
        duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
    height: Theme.scrollEdgeHeight
    Accessible.ignored: true
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop {
                position: 0
                color: root.edge === "top"
                    ? Theme.scrollEdgeFrost : "transparent" }
            GradientStop {
                position: 0.55
                color: Qt.rgba(Theme.scrollEdgeFrost.r,
                               Theme.scrollEdgeFrost.g,
                               Theme.scrollEdgeFrost.b, 0.72) }
            GradientStop {
                position: 1
                color: root.edge === "top"
                    ? "transparent" : Theme.scrollEdgeFrost } }
    }
}
