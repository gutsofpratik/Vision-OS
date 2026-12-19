import QtQuick
// White-glass capsule control, hairline, specular top.
Rectangle {
    id: root; property bool hovered: false
    readonly property real _specW: isFinite(root.width)
        ? Math.max(0, root.width - root.radius * 2) : 0
    radius: isFinite(height) ? Math.max(0, height) / 2 : 0
    // Disabled ancestor: hover wash must not read as live.
    color: root.hovered && root.enabled ? Theme.capsuleHover
                                        : Theme.capsule
    border.color: Theme.hairline; border.width: 1
    // Specular strip: direct rect, invisible under Reduce
    // Transparency (Loader+rect was two objects for one strip).
    Rectangle { visible: Theme.edgesOn
        x: root.radius; y: 1; width: root._specW
        height: 1; color: Theme.specular; opacity: 0.6 }
    // Hover flip at hoverMs (80) not fadeMs (140): fewer repaint
    // frames for a pure hover wash, matching Button/SidebarItem.
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
}
