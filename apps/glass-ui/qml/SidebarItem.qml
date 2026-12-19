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
    readonly property bool isSidebarItem: true
    readonly property bool _hasIcon: root.icon.length > 0
    readonly property bool _hasBadge: root.badge.length > 0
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
    // Arrow nav (mac sidebar): Up/Down move + select sibling row,
    // Home/End jump; clamped, no wrap. Siblings found via marker
    // so section headers/dividers in the same Column are skipped.
    function _siblings() {
        var out = []
        if (!root.parent) return out
        for (var i = 0; i < root.parent.children.length; ++i) {
            var c = root.parent.children[i]
            if (c.isSidebarItem && c.visible) out.push(c)
        }
        return out
    }
    function _move(dir) {
        var sibs = root._siblings(), idx = sibs.indexOf(root)
        var next = dir === 0 ? sibs[0]
                 : dir === 2 ? sibs[sibs.length - 1]
                 : sibs[idx + dir]
        if (next && next !== root) { next.forceActiveFocus(); next.clicked() }
    }
    Keys.onUpPressed: root._move(-1)
    Keys.onDownPressed: root._move(1)
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Home) root._move(0)
        else if (event.key === Qt.Key_End) root._move(2)
        else return
        event.accepted = true
    }
    Keys.onReturnPressed: root.clicked()
    Keys.onEnterPressed: root.clicked()
    // Focus ring direct rect: Loader creation on focus added a
    // frame of latency to keyboard navigation for one rectangle.
    Rectangle { anchors.fill: parent; visible: root.activeFocus
                radius: root.radius; color: "transparent"
                border.width: 2; border.color: Theme.accent }
    // Icon Loader-gated: icon-less rows (section-like entries,
    // plain lists) carried the whole GlassIcon tree (Image + two
    // Loaders) invisible. Loader only exists when an icon does.
    Loader { active: root._hasIcon
        anchors.left: parent.left; anchors.leftMargin: Theme.sidebarPad
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.sidebarGlyph; height: Theme.sidebarGlyph
        sourceComponent: GlassIcon { anchors.fill: parent
            name: root.icon
            weight: root.selected ? "fill" : "bold"
            color: root.selected ? Theme.text : Theme.muted } }
    Text { anchors.left: parent.left
           anchors.leftMargin: root._hasIcon ? Theme.sidebarLabelX : Theme.space10
           anchors.right: parent.right
           // Reserve exactly the badge's width (+gap) when present;
           // the old fixed 28px elided labels early with no badge
           // and let a long badge overlap the label.
           anchors.rightMargin: root._hasBadge
                                ? badgeLoader.width
                                  + Theme.space10 + Theme.space8
                                : Theme.space10
           elide: Text.ElideRight
           anchors.verticalCenter: parent.verticalCenter
           text: root.label; color: Theme.text; font.family: Theme.font
           font.pixelSize: Theme.fontSize
           font.weight: root.selected ? Font.DemiBold : Font.Normal }
    // Badge Loader-gated likewise: most sidebar rows have no badge
    // and carried an invisible Text (font/layout) for nothing.
    Loader { id: badgeLoader; active: root._hasBadge
        anchors.right: parent.right
        anchors.rightMargin: Theme.space10; anchors.verticalCenter: parent.verticalCenter
        width: active ? Math.min(implicitWidth, 64) : 0
        sourceComponent: Text {
        width: Math.min(implicitWidth, 64); elide: Text.ElideRight
        horizontalAlignment: Text.AlignRight
        text: root.badge; color: Theme.muted; font.family: Theme.font
        font.pixelSize: Theme.subhead
        font.weight: root.selected ? Font.DemiBold : Font.Normal } }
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
