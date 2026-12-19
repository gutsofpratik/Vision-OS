import QtQuick
// Floating glass sidebar pane: inset by callers (8px), concentric
// radius, specular top, hairline. Selection pills live inside.
Rectangle {
    id: root
    readonly property real _specW: isFinite(root.width)
        ? Math.max(0, root.width - Theme.specularInset * 2) : 0
    // Radius clamped to the pane: a short/narrow sidebar kept
    // the full card radius and the specular strip floated
    // outside the rounded corner.
    radius: Math.max(0, Math.min(Theme.radiusCard,
        (isFinite(root.width) ? root.width : 0) / 2,
        (isFinite(root.height) ? root.height : 0) / 2))
    color: Theme.sidebarGlass
    border.color: Theme.hairline; border.width: 1
    // Specular strip: direct rect, invisible under Reduce
    // Transparency (Loader+rect was two objects for one strip).
    Rectangle { visible: Theme.edgesOn
        x: Theme.specularInset; y: 1; width: root._specW
        height: 1; color: Theme.specular; opacity: 0.5 }
}
