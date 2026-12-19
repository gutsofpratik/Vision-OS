import QtQuick
// Floating glass sidebar pane: inset by callers (8px), concentric
// radius, specular top, hairline. Selection pills live inside.
Rectangle {
    radius: Theme.radiusCard
    color: Theme.sidebarGlass
    border.color: Theme.hairline; border.width: 1
    Loader { // specular strip, destroyed under Reduce Transparency
        anchors.fill: parent
        active: !Theme.reduceTransparency
        sourceComponent: Rectangle { anchors.top: parent.top; anchors.topMargin: 1
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: Theme.specularInset; anchors.rightMargin: Theme.specularInset
        height: 1; color: Theme.specular; opacity: 0.5 }
    }
    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
}
