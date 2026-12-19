import QtQuick
// Liquid Glass panel: translucent fill, vertical light falloff,
// diagonal sheen, inner glow ring, specular top rim fading before
// the corners, faint bottom rim shade, hairline border. Mirrors
// shell GlassPanel material (same Theme edge tokens). Reduce
// Transparency flattens every edge (tokens go transparent).
Rectangle {
    id: root
    // Grouped-list cards (GroupedSection) opt out: they are opaque
    // content surfaces, and Settings carries dozens -- each paid
    // four overlay rects + two gradients for an invisible sheen.
    property bool edgeOverlays: true
    // Rim geometry cached once: four margin bindings + two radius
    // bindings each recomputed the same Math.max per radius change.
    readonly property real _rimInset:
        Math.max(Theme.specularInset, root.radius) - 1
    readonly property real _innerRadius: Math.max(0, root.radius - 1)
    color: Theme.glass; radius: Theme.radius
    border.color: Theme.hairline; border.width: 1
    // Edge overlays exist only when transparency is on: under Reduce
    // Transparency the Loader destroys all four instead of keeping
    // invisible items (and their gradient bindings) per panel.
    Loader {
        anchors.fill: parent
        active: root.edgeOverlays && Theme.edgesOn
        // Gradient rect is the content root (no wrapper Item per
        // panel); rim strips anchor to it, 1px inside the panel.
        sourceComponent: Item { Rectangle {
            anchors.fill: parent; anchors.margins: 1
            radius: root._innerRadius
            // Inner glow ring is this rect's own border (was a
            // separate transparent Rectangle at identical geometry
            // per panel -- Settings/CC carry dozens of panels).
            border.width: 1; border.color: Theme.innerGlow
            gradient: Gradient {
                GradientStop { position: 0.0
                    color: Theme.glassSheenTop }
                GradientStop { position: 0.38; color: "transparent" }
                GradientStop { position: 1.0
                    color: Theme.glassShadeBottom }
            }
            Rectangle { anchors.top: parent.top
                anchors.left: parent.left; anchors.right: parent.right
                anchors.leftMargin: root._rimInset
                anchors.rightMargin: root._rimInset
                height: Theme.hairlineWidth
                z: 999
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop { position: 0.18; color: Theme.specular }
                    GradientStop { position: 0.82; color: Theme.specular }
                    GradientStop { position: 1.0; color: "transparent" }
                } }
            Rectangle { anchors.bottom: parent.bottom
                anchors.left: parent.left; anchors.right: parent.right
                anchors.leftMargin: root._rimInset
                anchors.rightMargin: root._rimInset
                height: Theme.hairlineWidth
                z: 999
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop { position: 0.18; color: Theme.rimBottom }
                    GradientStop { position: 0.82; color: Theme.rimBottom }
                    GradientStop { position: 1.0; color: "transparent" }
                } }
        } }
    }
}
