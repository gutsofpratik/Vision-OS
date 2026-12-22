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
    // Floating toolbar pill: same soft contact shadow as
    // GlassGroup (video Finder f-0232 pills float on the pure
    // content; Pratik Dec 20 toolbar buttons cast, Dock plate
    // does not). This capsule sat flat hairline-only beside the
    // shadowed GlassGroup pill in the same Monitor toolbar row.
    // Two stacked offset capsules, no shader blur (software
    // RHI paints nothing for effects). Clipped to the strip
    // below the capsule edge: the slab fill is translucent on
    // the fallback path, and a full-size shadow rect greyed
    // the capsule interior through it (GlassGroup avoids this
    // with a near-opaque fill; this capsule cannot).
    Item {
        x: 0; y: parent.height - 2
        width: parent.width; height: 6
        clip: true
        z: -1
        Rectangle {
            x: 0; y: -parent.parent.height + 5
            width: parent.width; height: parent.parent.height
            radius: height / 2
            color: Theme.toolbarShadow
            opacity: 0.22
        }
        Rectangle {
            x: 0; y: -parent.parent.height + 3
            width: parent.width; height: parent.parent.height
            radius: height / 2
            color: Theme.toolbarShadow
            opacity: 0.32
        }
    }
    GlassSlab { anchors.fill: parent; anchors.margins: root.border.width; cornerR: height / 2
        baseColor: Theme.dark ? "#3a3a3c" : "#f2f2f5" }
    Rectangle { anchors.fill: parent; anchors.margins: root.border.width; radius: height / 2
        color: root.hovered ? Theme.capsuleHover : "transparent"
        Behavior on color { ColorAnimation { duration: Theme.hoverMs } } }
    Item { id: contentItem; anchors.fill: parent }
}
