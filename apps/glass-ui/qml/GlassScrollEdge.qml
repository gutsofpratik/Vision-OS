import QtQuick
// Scroll-edge frost (Pratik Dec 20, video Finder): when content
// scrolls under the toolbar (top) or reaches the window's
// bottom edge, it frosts into the pure content surface. It is
// never a black shadow gradient. Sampled backdrop blur is
// compositor work (KWin material); this in-scene layer is the
// always-painting frost under software RHI where shader effects
// render nothing, so its falloff is a smooth multi-stop fade
// whose alpha follows Clear/Tinted (batch1167): Clear stays
// truly clear at the edge, Tinted firmer, never a milky wash.
Item {
    id: root
    // "top": frost hangs below the toolbar, content fades up
    // into it. "bottom": frost rises from the bottom edge.
    // Those are the only two real values (batch1167 F8).
    property string edge: "top"
    readonly property bool _bottom: edge === "bottom"
    onEdgeChanged: if (edge !== "top" && edge !== "bottom")
        console.warn("GlassScrollEdge: unknown edge", edge)
    // Frost exists only while content is actually scrolled under
    // the edge (batch1167 F1): default inactive, so hosts that
    // never bind it get no grey band over the header at rest.
    property bool active: false
    // Proportional strength 0..1 (batch1167 F3): hosts with a
    // scroller bind it to the scroll offset so 5px of scroll is
    // a whisper and 500px is full frost, with no threshold
    // flicker on rubber-band bounce. Bool-only hosts keep 1.
    property real strength: 1
    readonly property real _strength: Math.max(0, Math.min(1, strength))
    opacity: enabled ? (active ? _strength : 0) : 0
    visible: opacity > 0.01 && width > 0 && height > 0
    Behavior on opacity { NumberAnimation {
        duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
    implicitWidth: parent ? parent.width : 0
    implicitHeight: Theme.scrollEdgeHeight
    // Never more than half the pane (batch1167 F5): in a short
    // pane top+bottom frosts meet instead of overlapping and
    // fully obscuring the content.
    height: parent && parent.height > 0
        ? Math.min(implicitHeight, parent.height / 2)
        : implicitHeight
    Accessible.ignored: true
    // Bottom frost insets past the window corner arcs like
    // GlassSidebar's strips (batch1167 F6): a full-width rect
    // squares off the rounded corner with a frost triangle.
    readonly property real _cornerInset: _bottom
        ? Math.min(Theme.windowRadius, width / 4) : 0
    readonly property color _frost: Theme.scrollEdgeFrost
    function _stop(factor) {
        return Qt.rgba(_frost.r, _frost.g, _frost.b,
                       _frost.a * factor)
    }
    Rectangle {
        anchors.fill: parent
        anchors.leftMargin: root._cornerInset
        anchors.rightMargin: root._cornerInset
        // Mirrored stops (batch1167 F4): bottom is the exact
        // vertical mirror of top, smoothstep-like falloff.
        gradient: Gradient {
            GradientStop { position: 0
                color: root._stop(root._bottom ? 0 : 1) }
            GradientStop { position: root._bottom ? 0.75 : 0.25
                color: root._stop(0.82) }
            GradientStop { position: 0.5
                color: root._stop(0.45) }
            GradientStop { position: root._bottom ? 0.25 : 0.75
                color: root._stop(0.16) }
            GradientStop { position: 1
                color: root._stop(root._bottom ? 1 : 0) }
        }
    }
}
