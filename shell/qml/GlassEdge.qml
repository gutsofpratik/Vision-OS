import QtQuick
import GlassShell
// Liquid Glass edge for controls/cards inside a GlassPanel:
// weaker specular top rim + inner glow + bottom shade, all from
// Theme tokens, fading before corners. Flat under Reduce
// Transparency. Fill the parent; radius mirrors the parent.
Item {
    id: root
    property int radius: Theme.cardRadius
    property bool strong: false
    Rectangle { anchors.fill: parent; anchors.margins: 1
        visible: !Theme.reduceTransparency
        radius: Math.max(0, root.radius - 1)
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.cardSheen }
            GradientStop { position: 0.45; color: "transparent" }
            GradientStop { position: 1.0; color: Theme.controlShade }
        } }
    Rectangle { anchors.fill: parent; anchors.margins: 1
        visible: !Theme.reduceTransparency
        radius: Math.max(0, root.radius - 1); color: "transparent"
        border.width: 1; border.color: Theme.innerGlow }
    Rectangle { anchors.top: parent.top; anchors.topMargin: 1
        anchors.left: parent.left
        anchors.leftMargin: Math.max(6, root.radius)
        anchors.right: parent.right
        anchors.rightMargin: Math.max(6, root.radius)
        height: 1; visible: !Theme.reduceTransparency
        gradient: Gradient { orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "transparent" }
            GradientStop { position: 0.2
                color: root.strong ? Theme.specular
                                   : Theme.controlSpecular }
            GradientStop { position: 0.8
                color: root.strong ? Theme.specular
                                   : Theme.controlSpecular }
            GradientStop { position: 1.0; color: "transparent" } } }
    // Bottom rim shade, same fade as the top rim (GlassPanel
    // parity: a card lit only from above reads flat-bottomed).
    Rectangle { anchors.bottom: parent.bottom
        anchors.bottomMargin: 1
        anchors.left: parent.left
        anchors.leftMargin: Math.max(6, root.radius)
        anchors.right: parent.right
        anchors.rightMargin: Math.max(6, root.radius)
        height: 1; visible: !Theme.reduceTransparency
        gradient: Gradient { orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "transparent" }
            GradientStop { position: 0.2; color: Theme.rimBottom }
            GradientStop { position: 0.8; color: Theme.rimBottom }
            GradientStop { position: 1.0; color: "transparent" } } }
}
