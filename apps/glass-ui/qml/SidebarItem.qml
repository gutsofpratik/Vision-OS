import QtQuick
// Sidebar row (mac grammar, context-based -- video 08:48/25:09):
// selectedStyle "greyBlue" (default, Files/Store nav): pale pill +
// app-accent label/glyph. "blueSlab" (Settings-type): solid accent
// pill + white text. "grey": pale pill + plain text. Hover deepens
// the pill; press deepens it further.
Rectangle {
    id: root
    property string label: ""; property string icon: ""
    property bool selected: false; property string badge: ""
    property string selectedStyle: "greyBlue" // greyBlue | blueSlab | grey
    readonly property bool _slab: root.selectedStyle === "blueSlab"
    readonly property bool _accentText: root.selectedStyle === "greyBlue"
    signal clicked()
    readonly property bool isSidebarItem: true
    readonly property bool _hasIcon: root.icon.length > 0
    readonly property bool _hasBadge: root.badge.length > 0
    // Shared hot gate for the selected-pill colour (hover or press).
    readonly property bool _hot: area.containsMouse || area.pressed
    // Right-click for GlassContextMenu call sites; x/y are window
    // coordinates, ready for menu.openAt(x, y). Left click unchanged.
    signal rightClicked(real x, real y)
    width: parent ? parent.width : 200; height: Theme.sidebarRow; radius: Theme.sidebarRowRadius
    color: !root.enabled
         ? (root.selected ? Theme.disabledCapsule : "transparent")
         : root.selected
         ? (root._slab ? (root._hot ? Qt.darker(Theme.appAccent, 1.12)
                                    : Theme.appAccent)
                       : root._hot ? Theme.sidebarSelectionHover
                                   : Theme.sidebarSelection)
         : (area.pressed ? Theme.sidebarSelection
            : area.containsMouse ? Theme.hover : "transparent")
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    // Keyboard: Tab-focusable, Space/Return activate, inset focus ring.
    activeFocusOnTab: root.enabled
    // Arrow nav (mac sidebar): Up/Down move + select sibling row,
    // Home/End jump; clamped, no wrap. Siblings found via marker
    // so section headers/dividers in the same Column are skipped.
    // Single pass, no sibling array alloc per arrow key: track
    // first/last/prev/next visible sidebar rows around root.
    function _move(dir) {
        if (!root.parent) return
        var first = null, last = null, prev = null, next = null
        var seenSelf = false
        var kids = root.parent.children
        for (var i = 0; i < kids.length; ++i) {
            var c = kids[i]
            if (!c.isSidebarItem || !c.visible) continue
            if (!first) first = c
            last = c
            if (c === root) seenSelf = true
            else if (!seenSelf) prev = c
            else if (!next) next = c
        }
        var target = dir === 0 ? first : dir === 2 ? last
                   : dir < 0 ? prev : next
        if (target && target !== root) {
            target.forceActiveFocus(); target.clicked()
        }
    }
    // One key handler (was five).
    Keys.onPressed: event => {
        Theme.noteKeyboard()
        if (event.key === Qt.Key_Up) root._move(-1)
        else if (event.key === Qt.Key_Down) root._move(1)
        else if (event.key === Qt.Key_Home) root._move(0)
        else if (event.key === Qt.Key_End) root._move(2)
        else if (event.key === Qt.Key_Space
                 || event.key === Qt.Key_Return
                 || event.key === Qt.Key_Enter) root.clicked()
        else return
        event.accepted = true
    }
    // Focus ring direct rect: Loader creation on focus added a
    // frame of latency to keyboard navigation for one rectangle.
    Rectangle { anchors.fill: parent
                visible: root.activeFocus && Theme.keyboardNavigation
                radius: root.radius; color: "transparent"
                border.width: 2; border.color: Theme.focusRing }
    // Icon direct, visible+name gated: most rows HAVE an icon, so
    // the Loader was an extra object per row; icon-less rows gate
    // the name to "" so no SVG resolves/decodes for them.
    GlassIcon { visible: root._hasIcon
        anchors.left: parent.left; anchors.leftMargin: Theme.sidebarPad
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.sidebarGlyph; height: Theme.sidebarGlyph
        name: root._hasIcon ? root.icon : ""
        weight: root.selected ? "fill" : "bold"
        color: !root.enabled ? Theme.disabledText
               : root.selected
               ? (root._slab ? Theme.appAccentInk
                  : root._accentText ? Theme.appAccentText : Theme.text)
               : Theme.muted }
    Text { anchors.left: parent.left
           anchors.leftMargin: root._hasIcon ? Theme.sidebarLabelX : Theme.space10
           anchors.right: parent.right
           // Reserve exactly the badge's width (+gap) when present;
           // the old fixed 28px elided labels early with no badge
           // and let a long badge overlap the label.
           anchors.rightMargin: root._hasBadge
                                ? badgeText.width
                                  + Theme.space10 + Theme.space8
                                : Theme.space10
           elide: Text.ElideRight
           anchors.verticalCenter: parent.verticalCenter
           text: root.label
           color: !root.enabled ? Theme.disabledText
                : root.selected && root._slab ? Theme.appAccentInk
                : root.selected && root._accentText ? Theme.appAccentText
                : Theme.text
           font.family: Theme.font
           font.pixelSize: Theme.fontSize
           font.weight: root.selected ? Font.DemiBold : Font.Normal }
    // Badge direct, visible+text gated: Loader+Text was two
    // objects per row; a hidden badge carries no text, so no
    // layout/elide work either.
    Text { id: badgeText; visible: root._hasBadge
        anchors.right: parent.right
        anchors.rightMargin: Theme.space10
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(implicitWidth, 64); elide: Text.ElideRight
        horizontalAlignment: Text.AlignRight
        text: root._hasBadge ? root.badge : ""
        color: root.selected && root._slab ? Theme.appAccentInk
                                             : Theme.muted
        font.family: Theme.font
        font.pixelSize: Theme.subhead
        font.weight: root.selected ? Font.DemiBold : Font.Normal }
    onActiveFocusChanged: if (root.activeFocus) Theme.noteFocusArrival()
    MouseArea { id: area; anchors.fill: parent; preventStealing: true; hoverEnabled: root.enabled
        enabled: root.enabled
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.ArrowCursor // sidebar rows keep the arrow (mac)
        onClicked: mouse => {
            Theme.noteMouseFocus()
            if (!root.activeFocus) root.forceActiveFocus()
            if (mouse.button === Qt.RightButton) {
                const p = root.mapToItem(null, mouse.x, mouse.y)
                root.rightClicked(p.x, p.y)
            } else root.clicked()
        } }
    Accessible.role: Accessible.ListItem; Accessible.name: root.label
    Accessible.selected: root.selected; Accessible.focusable: true
    Accessible.onPressAction: root.clicked()
}
