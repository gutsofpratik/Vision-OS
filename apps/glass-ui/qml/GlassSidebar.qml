import QtQuick
// Floating glass sidebar pane: inset by callers (8px), concentric
// radius, specular top, hairline. Selection pills live inside.
Rectangle {
    radius: Theme.radiusCard
    color: Theme.sidebarGlass
    border.color: Theme.hairline; border.width: 1
    // Specular strip: direct rect, invisible under Reduce
    // Transparency (Loader+rect was two objects for one strip).
    Rectangle { visible: Theme.edgesOn
        x: Theme.specularInset; y: 1
        width: parent.width - Theme.specularInset * 2
        height: 1; color: Theme.specular; opacity: 0.5 }
}
