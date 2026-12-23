import QtQuick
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
Rectangle {
    id: root
    property string edge: "left" // left | right
    property bool squareTop: false
    property bool squareBottom: false
    // Scroll-edge frost: rows scrolling under the traffic
    // row / bottom edge fade into the sidebar material --
    // never a black shadow (material law). Enable where a
    // Flickable runs the full sidebar height.
    property bool scrollEdge: false
    readonly property bool _right: root.edge === "right"
    radius: Theme.windowRadius
    color: Theme.sidebarGlass
    // Square off the content-edge corners so the pane meets
    // content flush.
    Rectangle { anchors.top: parent.top; anchors.bottom: parent.bottom
                anchors.right: root._right ? undefined : parent.right
                anchors.left: root._right ? parent.left : undefined
                width: Theme.windowRadius; color: root.color }
    // Square top/bottom when the pane does not reach the
    // window edge (toolbar above / status bar below).
    Rectangle { visible: root.squareTop
                anchors.top: parent.top; anchors.left: parent.left
                anchors.right: parent.right
                height: Theme.windowRadius; color: root.color }
    Rectangle { visible: root.squareBottom
                anchors.bottom: parent.bottom; anchors.left: parent.left
                anchors.right: parent.right
                height: Theme.windowRadius; color: root.color }
    // Hairline divider on the content edge.
    Rectangle { anchors.top: parent.top; anchors.bottom: parent.bottom
                anchors.right: root._right ? undefined : parent.right
                anchors.left: root._right ? parent.left : undefined
                width: 1; color: Theme.separator }
    // Scroll-edge frost strips (above scrolling rows z:0,
    // below traffic/header z:2 in the adopting apps).
    Rectangle { visible: root.scrollEdge; z: 1
                anchors.top: parent.top; anchors.left: parent.left
                anchors.right: parent.right; height: 44
                gradient: Gradient {
                    GradientStop { position: 0
                        color: Qt.rgba(root.color.r, root.color.g,
                                       root.color.b, Math.min(1, root.color.a + 0.12)) }
                    GradientStop { position: 1
                        color: Qt.rgba(root.color.r, root.color.g,
                                       root.color.b, 0) } } }
    Rectangle { visible: root.scrollEdge; z: 1
                anchors.bottom: parent.bottom; anchors.left: parent.left
                anchors.right: parent.right; height: 28
                gradient: Gradient {
                    GradientStop { position: 0
                        color: Qt.rgba(root.color.r, root.color.g,
                                       root.color.b, 0) }
                    GradientStop { position: 1
                        color: Qt.rgba(root.color.r, root.color.g,
                                       root.color.b, Math.min(1, root.color.a + 0.12)) } } }
}
