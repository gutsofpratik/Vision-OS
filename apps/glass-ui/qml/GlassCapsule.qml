import QtQuick
// White-glass capsule control, hairline, specular top.
Rectangle {
    id: root; property bool hovered: false
    radius: height / 2
    color: root.hovered ? Theme.capsuleHover : Theme.capsule
    border.color: Theme.hairline; border.width: 1
    Loader { // specular strip, destroyed under Reduce Transparency
        anchors.fill: parent
        active: !Theme.reduceTransparency
        sourceComponent: Rectangle { anchors.top: parent.top; anchors.topMargin: 1
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: root.radius; anchors.rightMargin: root.radius
        height: 1; color: Theme.specular; opacity: 0.6 }
    }
    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
}
