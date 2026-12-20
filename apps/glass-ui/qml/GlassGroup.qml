import QtQuick
// Floating glass capsule grouping related toolbar controls.
// Video Finder f-0232: the pills float on the pure white
// content with a proper soft shadow under each capsule
// (Pratik Dec 20: toolbar buttons need proper shadows; the
// Dock plate itself casts none, app windows/buttons do).
Item {
    id: root
    default property alias content: row.children
    property int pad: 2
    readonly property int _pad2: pad * 2
    implicitWidth: row.implicitWidth + _pad2
    implicitHeight: Theme.groupH
    // Back-compat surface props (was a Rectangle root).
    property alias color: capsule.color
    property alias radius: capsule.radius
    // Soft contact shadow: two stacked offset capsules (no
    // shader blur -- software RHI paints nothing for effects).
    Rectangle {
        anchors.fill: capsule
        anchors.topMargin: 3
        anchors.bottomMargin: -3
        radius: height / 2
        color: Theme.toolbarShadow
        opacity: 0.22
    }
    Rectangle {
        anchors.fill: capsule
        anchors.topMargin: 1
        anchors.bottomMargin: -1
        radius: height / 2
        color: Theme.toolbarShadow
        opacity: 0.32
    }
    Rectangle {
        id: capsule
        anchors.fill: parent
        radius: height / 2
        // Toolbar capsule is near-opaque white in light (video
        // pills are white on white, shadow only below); the
        // translucent card capsule let its own shadow grey it.
        color: Theme.dark ? Theme.capsule
                          : Qt.rgba(1, 1, 1, 0.92)
        border.color: Theme.hairline; border.width: 1
        // Specular strip: direct rect, invisible under Reduce
        // Transparency (Loader+rect was two objects for one strip).
        Rectangle { visible: Theme.edgesOn
            x: Theme.specularInset; y: 1
            width: parent.width - Theme.specularInset * 2
            height: 1; color: Theme.specular; opacity: 0.325 }
    }
    Row { id: row; anchors.centerIn: parent; spacing: Theme.space2 }
}
