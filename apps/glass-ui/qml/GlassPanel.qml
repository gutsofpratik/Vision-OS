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
    // Finite radius: radius:NaN poisoned the rim inset/width
    // (Math.max with NaN is NaN) and both rim strips vanished.
    readonly property real _radius: isFinite(root.radius)
        ? Math.max(0, root.radius) : Theme.radius
    readonly property real _rimInset:
        Math.max(Theme.specularInset, root._radius) - 1
    readonly property real _innerRadius: Math.max(0, root._radius - 1)
    // Rim strip width shared: both strips recomputed it per resize
    // (inner rect is panel minus the 1px margin on each side).
    readonly property real _rimW: isFinite(root.width)
        ? Math.max(0, root.width - 2 - root._rimInset * 2) : 0
    color: Theme.glass; radius: Theme.radius
    border.color: Theme.hairline; border.width: 1
    // Edge overlays exist only when transparency is on: under Reduce
    // Transparency the Loader destroys all four instead of keeping
    // invisible items (and their gradient bindings) per panel.
    Loader {
        width: isFinite(parent.width) ? Math.max(0, parent.width) : 0
        height: isFinite(parent.height) ? Math.max(0, parent.height) : 0
        active: root.edgeOverlays && Theme.edgesOn
        // Gradient rect is the content root (no wrapper Item per
        // panel); rim strips anchor to it, 1px inside the panel.
        sourceComponent: Rectangle {
            x: 1; y: 1
            width: Math.max(0, parent.width - 2)
            height: Math.max(0, parent.height - 2)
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
            // Rim strips as x/y/width: six anchor lines each
            // re-evaluated on every panel resize for inset math.
            Rectangle { x: root._rimInset; y: 0
                width: root._rimW
                height: Theme.hairlineWidth
                z: 999
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop { position: 0.18; color: Theme.specular }
                    GradientStop { position: 0.82; color: Theme.specular }
                    GradientStop { position: 1.0; color: "transparent" }
                } }
            Rectangle { x: root._rimInset
                y: parent.height - Theme.hairlineWidth
                width: root._rimW
                height: Theme.hairlineWidth
                z: 999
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
