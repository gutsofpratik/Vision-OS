import QtQuick
// Tahoe unified toolbar: NO slab. Content scrolls under; controls sit
// in floating glass capsules (GlassGroup, soft button shadow).
// Below the toolbar the content frosts into the pure surface
// (GlassScrollEdge) -- blur/frost, never a black shadow strip
// (Pratik Dec 20, video Finder f-0232/f-0242).
Item {
    id: root
    Accessible.ignored: true // scroll-edge frost is decorative
    // Host binds this to its scroller (contentY > 0). Default
    // false (batch1167 F1): unbound hosts must not wash the
    // list header at rest.
    property bool scrolled: false
    GlassScrollEdge {
        edge: "top"
        y: parent && isFinite(parent.height)
           ? Math.max(0, parent.height) : 0
        width: parent && isFinite(parent.width)
               ? Math.max(0, parent.width) : 0
        z: 50
        height: Theme.scrollEdgeHeight
        active: root.scrolled
    }
}
