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
    // Soft shadow: layered rounds offset downward + inset at the
    // sides, so the falloff reads below the panel instead of as a
    // hard dark band showing through the translucent body.
    Rectangle { anchors.fill: parent
        anchors.topMargin: 10; anchors.bottomMargin: -10
        anchors.leftMargin: 7; anchors.rightMargin: 7
        radius: root.radius; color: Theme.shadow; opacity: 0.32 }
    Rectangle { anchors.fill: parent
        anchors.topMargin: 6; anchors.bottomMargin: -6
        anchors.leftMargin: 4; anchors.rightMargin: 4
        radius: root.radius; color: Theme.shadow; opacity: 0.42 }
    Rectangle { anchors.fill: parent
        anchors.topMargin: 3; anchors.bottomMargin: -3
        anchors.leftMargin: 2; anchors.rightMargin: 2
        radius: root.radius; color: Theme.shadow; opacity: 0.5 }
    Rectangle { id: body; anchors.fill: parent; radius: root.radius
        color: root.color; border.width: 1
        border.color: Theme.reduceTransparency
                      ? (Theme.light ? Qt.rgba(0,0,0,0.22)
                                     : Qt.rgba(1,1,1,0.30))
                      : root.borderColor
        // Diagonal sheen: light entering from the top-left, like the
        // prototype's glass. Kept faint so content stays readable.
        Rectangle { anchors.fill: parent; anchors.margins: 1
            // Reduce Transparency = flat opaque panel (mac grammar):
            // no sheen gradient, no specular edge, firmer border.
            visible: !Theme.reduceTransparency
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
            height: 1; color: Theme.highlight; opacity: 0.8
            visible: !Theme.reduceTransparency }
    }
}
