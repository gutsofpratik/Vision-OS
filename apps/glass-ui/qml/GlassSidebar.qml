import QtQuick
// Integrated sidebar (Pratik Dec 20, video f-0232/f-0386): ONE
// window, sidebar attached flush inside it -- no floating pane,
// no inset, no gap. Left corners follow the window radius, right
// edge is a hairline divider into the pure content surface.
Rectangle {
    id: root
    radius: Theme.windowRadius
    color: Theme.sidebarGlass
    // Square off the right corners so the pane meets content flush.
    Rectangle { anchors.right: parent.right; anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: Theme.windowRadius; color: root.color }
    // Hairline divider on the content edge.
    Rectangle { anchors.right: parent.right; anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: 1; color: Theme.separator }
}
