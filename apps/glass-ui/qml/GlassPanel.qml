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
    // Dec 26: no painted sheen/glow/specular overlays
    // (fake rim); panel = fill + hairline, refraction is
    // the compositor/backdrop displacement.
}
