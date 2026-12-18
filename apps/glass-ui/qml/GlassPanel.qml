import QtQuick
// Liquid Glass panel: translucent, hairline, specular top edge.
Rectangle {
    color: Theme.glass; radius: Theme.radius
    border.color: Theme.hairline; border.width: 1
    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
    Rectangle { anchors.top: parent.top; anchors.topMargin: 1
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: Theme.specularInset
        anchors.rightMargin: Theme.specularInset
        height: Theme.hairlineWidth; color: Theme.specular; opacity: 0.55; z: 999 }
}
