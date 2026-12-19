import QtQuick
// White-glass capsule control, hairline, specular top.
Rectangle {
    id: root; property bool hovered: false
    radius: height / 2
    color: root.hovered ? Theme.capsuleHover : Theme.capsule
    border.color: Theme.hairline; border.width: 1
    // Specular strip: direct rect, invisible under Reduce
    // Transparency (Loader+rect was two objects for one strip).
    Rectangle { visible: Theme.edgesOn
        anchors.top: parent.top; anchors.topMargin: 1
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: root.radius; anchors.rightMargin: root.radius
        height: 1; color: Theme.specular; opacity: 0.6 }
    // Hover flip at hoverMs (80) not fadeMs (140): fewer repaint
    // frames for a pure hover wash, matching Button/SidebarItem.
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
}
