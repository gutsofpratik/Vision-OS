import QtQuick
// Liquid Glass panel: translucent fill, vertical light falloff,
// diagonal sheen, inner glow ring, specular top rim fading before
// the corners, faint bottom rim shade, hairline border. Mirrors
// shell GlassPanel material (same Theme edge tokens). Reduce
// Transparency flattens every edge (tokens go transparent).
Rectangle {
    id: root
    color: Theme.glass; radius: Theme.radius
    border.color: Theme.hairline; border.width: 1
    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
    // Edge overlays exist only when transparency is on: under Reduce
    // Transparency the Loader destroys all four instead of keeping
    // invisible items (and their gradient bindings) per panel.
    Loader {
        anchors.fill: parent
        active: !Theme.reduceTransparency
        sourceComponent: Item {
            Rectangle { anchors.fill: parent; anchors.margins: 1
                                radius: Math.max(0, root.radius - 1)
                gradient: Gradient {
                    GradientStop { position: 0.0
                        color: Theme.glassSheenTop }
                    GradientStop { position: 0.38; color: "transparent" }
                    GradientStop { position: 1.0
                        color: Theme.glassShadeBottom }
                } }
            Rectangle { anchors.fill: parent; anchors.margins: 1
                                radius: Math.max(0, root.radius - 1)
                color: "transparent"
                border.width: 1; border.color: Theme.innerGlow }
            Rectangle { anchors.top: parent.top; anchors.topMargin: 1
                anchors.left: parent.left; anchors.right: parent.right
                anchors.leftMargin: Math.max(Theme.specularInset, root.radius)
                anchors.rightMargin: Math.max(Theme.specularInset, root.radius)
                height: Theme.hairlineWidth
                visible: !Theme.reduceTransparency; z: 999
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop { position: 0.18; color: Theme.specular }
                    GradientStop { position: 0.82; color: Theme.specular }
                    GradientStop { position: 1.0; color: "transparent" }
                } }
            Rectangle { anchors.bottom: parent.bottom
                anchors.bottomMargin: 1
                anchors.left: parent.left; anchors.right: parent.right
                anchors.leftMargin: Math.max(Theme.specularInset, root.radius)
                anchors.rightMargin: Math.max(Theme.specularInset, root.radius)
                height: Theme.hairlineWidth
                visible: !Theme.reduceTransparency; z: 999
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop { position: 0.18; color: Theme.rimBottom }
                    GradientStop { position: 0.82; color: Theme.rimBottom }
                    GradientStop { position: 1.0; color: "transparent" }
                } }
        }
    }
}
