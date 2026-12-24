import QtQuick
// Tahoe white-glass capsule: MacShell liquidglass shader slab
// (GlassSlab) under a hover wash. Root is a Rectangle again so
// the native border.color/border.width/color API callers set
// (Activity Monitor search capsule) exists -- dropping it when
// the root became an Item (341e4be9) broke Monitor loading (P0).
Rectangle {
    id: root; property bool hovered: false
    radius: height / 2
    color: "transparent"
    border.color: Theme.hairline; border.width: 1
    default property alias content: contentItem.data
    // No capsule shadow (Pratik Dec 24): rim/hairline only.
    GlassSlab { anchors.fill: parent; anchors.margins: root.border.width; cornerR: height / 2
        baseColor: Theme.dark ? "#3a3a3c" : "#f2f2f5" }
    Rectangle { anchors.fill: parent; anchors.margins: root.border.width; radius: height / 2
        color: root.hovered ? Theme.capsuleHover : "transparent"
        Behavior on color { ColorAnimation { duration: Theme.hoverMs } } }
    Item { id: contentItem; anchors.fill: parent }
}
