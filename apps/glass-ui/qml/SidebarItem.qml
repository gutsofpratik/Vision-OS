import QtQuick
Rectangle {
    id: root
    property string label: ""; property string icon: ""
    property bool selected: false; property string badge: ""
    signal clicked()
    // Right-click for GlassContextMenu call sites; x/y are window
    // coordinates, ready for menu.openAt(x, y). Left click unchanged.
    signal rightClicked(real x, real y)
    width: parent ? parent.width : 200; height: Theme.sidebarRow; radius: Theme.sidebarRowRadius
    color: root.selected ? Theme.accent : (area.containsMouse ? Theme.hover : "transparent")
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    GlassIcon { visible: root.icon.length > 0; name: root.icon
        anchors.left: parent.left; anchors.leftMargin: Theme.sidebarPad
        anchors.verticalCenter: parent.verticalCenter; width: 16; height: 16
        color: root.selected ? "white" : Theme.muted }
    Text { anchors.left: parent.left; anchors.leftMargin: root.icon.length > 0 ? Theme.sidebarLabelX : 10
           anchors.right: parent.right; anchors.rightMargin: 28; elide: Text.ElideRight
           anchors.verticalCenter: parent.verticalCenter
           text: root.label; color: root.selected ? "white" : Theme.text; font.family: Theme.font
           font.pixelSize: Theme.fontSize
           font.weight: root.selected ? Font.DemiBold : Font.Normal }
    Text { visible: root.badge.length > 0; anchors.right: parent.right
           anchors.rightMargin: Theme.space10; anchors.verticalCenter: parent.verticalCenter
           text: root.badge; color: root.selected ? "white" : Theme.muted; font.family: Theme.font
           font.pixelSize: Theme.subhead }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            if (mouse.button === Qt.RightButton) {
                const p = root.mapToItem(null, mouse.x, mouse.y)
                root.rightClicked(p.x, p.y)
            } else root.clicked()
        } }
    Accessible.role: Accessible.ListItem; Accessible.name: root.label
}
