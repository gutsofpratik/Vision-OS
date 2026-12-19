import QtQuick
// Floating glass sidebar pane: inset by callers (8px), concentric
// radius, specular top, hairline. Selection pills live inside.
Rectangle {
    radius: Theme.radiusCard
    color: Theme.sidebarGlass
    border.color: Theme.hairline; border.width: 1
    // Specular strip: direct rect, invisible under Reduce
    // Transparency (Loader+rect was two objects for one strip).
    Rectangle { visible: !Theme.reduceTransparency
        anchors.top: parent.top; anchors.topMargin: 1
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: Theme.specularInset; anchors.rightMargin: Theme.specularInset
        height: 1; color: Theme.specular; opacity: 0.5 }
}
