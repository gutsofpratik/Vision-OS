import QtQuick
// Tahoe white-glass capsule: MacShell liquidglass shader slab
// (GlassSlab) under a hover wash. API unchanged (hovered + children).
Item {
    id: root; property bool hovered: false
    default property alias content: contentItem.data
    GlassSlab { anchors.fill: parent; cornerR: height / 2
        baseColor: Theme.dark ? "#3a3a3c" : "#f2f2f5" }
    Rectangle { anchors.fill: parent; radius: height / 2
        color: root.hovered ? Theme.capsuleHover : "transparent"
        Behavior on color { ColorAnimation { duration: Theme.hoverMs } } }
    Item { id: contentItem; anchors.fill: parent }
}
