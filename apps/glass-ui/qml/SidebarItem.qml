import QtQuick
// Sidebar row (mac grammar): selection is a quiet mac-grey pill
// (Theme.sidebarSelection), NOT an accent-blue slab — accent is
// reserved for controls/ON states. Label stays Theme.text, the
// glyph strengthens from muted to text, weight goes DemiBold.
// Hover deepens the grey; press deepens it further.
Rectangle {
    id: root
    property string label: ""; property string icon: ""
    property bool selected: false; property string badge: ""
    signal clicked()
    // Right-click for GlassContextMenu call sites; x/y are window
    // coordinates, ready for menu.openAt(x, y). Left click unchanged.
    signal rightClicked(real x, real y)
    width: parent ? parent.width : 200; height: Theme.sidebarRow; radius: Theme.sidebarRowRadius
    color: root.selected
         ? ((area.containsMouse || area.pressed) ? Theme.sidebarSelectionHover
                                                 : Theme.sidebarSelection)
         : (area.pressed ? Theme.sidebarSelection
            : area.containsMouse ? Theme.hover : "transparent")
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    // Keyboard: Tab-focusable, Space/Return activate, inset focus ring.
    activeFocusOnTab: true
    Keys.onSpacePressed: root.clicked()
    Keys.onReturnPressed: root.clicked()
    Keys.onEnterPressed: root.clicked()
    Rectangle { anchors.fill: parent; radius: parent.radius; color: "transparent"
                border.width: 2; border.color: Theme.accent
                visible: root.activeFocus }
    GlassIcon { visible: root.icon.length > 0; name: root.icon
        anchors.left: parent.left; anchors.leftMargin: Theme.sidebarPad
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.sidebarGlyph; height: Theme.sidebarGlyph
        color: root.selected ? Theme.text : Theme.muted }
    Text { anchors.left: parent.left
           anchors.leftMargin: root.icon.length > 0 ? Theme.sidebarLabelX : Theme.space10
           anchors.right: parent.right
           // Reserve exactly the badge's width (+gap) when present;
           // the old fixed 28px elided labels early with no badge
           // and let a long badge overlap the label.
           anchors.rightMargin: root.badge.length > 0
                                ? badgeText.width + Theme.space10 + Theme.space8
                                : Theme.space10
           elide: Text.ElideRight
           anchors.verticalCenter: parent.verticalCenter
           text: root.label; color: Theme.text; font.family: Theme.font
           font.pixelSize: Theme.fontSize
           font.weight: root.selected ? Font.DemiBold : Font.Normal }
    Text { id: badgeText; visible: root.badge.length > 0
           anchors.right: parent.right
           anchors.rightMargin: Theme.space10; anchors.verticalCenter: parent.verticalCenter
           width: Math.min(implicitWidth, 64); elide: Text.ElideRight
           horizontalAlignment: Text.AlignRight
           text: root.badge; color: Theme.muted; font.family: Theme.font
           font.pixelSize: Theme.subhead
           font.weight: root.selected ? Font.DemiBold : Font.Normal }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            root.forceActiveFocus()
            if (mouse.button === Qt.RightButton) {
                const p = root.mapToItem(null, mouse.x, mouse.y)
                root.rightClicked(p.x, p.y)
            } else root.clicked()
        } }
    Accessible.role: Accessible.ListItem; Accessible.name: root.label
    Accessible.selected: root.selected; Accessible.focusable: true
    Accessible.onPressAction: root.clicked()
}
