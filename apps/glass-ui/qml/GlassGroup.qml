import QtQuick
// Floating glass capsule grouping related toolbar controls.
// Video Finder f-0232 pills on pure white content; no
// shadow under the capsule (Pratik Dec 24 random-shadows
// removal supersedes Dec 20; app windows only).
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
    // No capsule shadow (Pratik Dec 24): rim/hairline only.
    Rectangle {
        id: capsule
        anchors.fill: parent
        radius: height / 2
        // Toolbar capsule is near-opaque white in light (video
        // pills are white on white, shadow only below); the
        // translucent card capsule let its own shadow grey it.
        // batch642 F8: light capsule follows glassAlpha (Clear
        // truly clear, Tinted firmer milky) + solidGlass via
        // Theme.capsule; was hardcoded opaque white in both.
        color: Theme.dark || Theme.solidGlass ? Theme.capsule
             : Qt.rgba(1, 1, 1, 0.68 + Theme.glassAlpha * 0.32)
        border.color: Theme.hairline; border.width: 1
        // Specular strip: direct rect, invisible under Reduce
        // Transparency (Loader+rect was two objects for one strip).
        Rectangle { visible: Theme.edgesOn && !Theme.increaseContrast
            x: Theme.specularInset; y: 1
            width: parent.width - Theme.specularInset * 2
            height: 1; color: Theme.specular; opacity: 0.325 }
    }
    // F11: wheel over capsule chrome never scrolls content below.
    MouseArea { anchors.fill: parent; z: -1
                acceptedButtons: Qt.NoButton
                onWheel: wheel => wheel.accepted = true }
    Row { id: row; anchors.centerIn: parent; spacing: Theme.space2 }
}
