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
        // Light follows glassAlpha like dark (batch1052 F10):
        // Clear (0.2) reads clear over the frosted sidebar /
        // study wallpaper, Tinted (0.78) near the old white
        // pill; solid under Reduce Transparency / contrast.
        color: Theme.dark ? Theme.capsule
             : Theme.solidGlass ? Qt.rgba(1, 1, 1, 1)
             : Qt.rgba(1, 1, 1, 0.52 + Theme.glassAlpha * 0.48)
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
