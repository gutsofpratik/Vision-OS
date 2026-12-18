import QtQuick
import GlassShell
// Prototype Liquid Glass panel: clear translucent fill (wallpaper reads
// through), one specular hairline along the top edge, thin border, soft
// drop shadow. No coloured curve. True SDF refraction is the KWin
// compositor effect, not faked here.
Item {
    id: root
    property color color: Theme.glass
    property int radius: Theme.radius
    property color borderColor: Theme.hairline
    property alias border: body.border
    // Soft shadow: two offset translucent rounds, no blur shader needed.
    Rectangle { anchors.fill: parent; anchors.topMargin: 10
        radius: root.radius; color: Theme.shadow; opacity: 0.55 }
    Rectangle { anchors.fill: parent; anchors.topMargin: 4
        radius: root.radius; color: Theme.shadow; opacity: 0.45 }
    Rectangle { id: body; anchors.fill: parent; radius: root.radius
        color: root.color; border.color: root.borderColor; border.width: 1
        // Diagonal sheen: light entering from the top-left, like the
        // prototype's glass. Kept faint so content stays readable.
        Rectangle { anchors.fill: parent; anchors.margins: 1
            radius: root.radius - 1
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0
                    color: Theme.light ? Qt.rgba(1,1,1,0.20) : Qt.rgba(1,1,1,0.07) }
                GradientStop { position: 0.45; color: "transparent" }
                GradientStop { position: 1.0
                    color: Theme.light ? Qt.rgba(0,0,0,0.03) : Qt.rgba(0,0,0,0.10) }
            } }
        // Specular top edge.
        Rectangle { anchors.top: parent.top; anchors.topMargin: 1
            anchors.left: parent.left; anchors.leftMargin: root.radius
            anchors.right: parent.right; anchors.rightMargin: root.radius
            height: 1; color: Theme.highlight; opacity: 0.8 }
    }
}
