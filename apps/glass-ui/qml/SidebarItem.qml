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
    // Shared hot gate for the selected-pill colour (hover or press).
    readonly property bool _hot: area.containsMouse || area.pressed
    readonly property int _labelX: root._hasIcon ? Theme.sidebarLabelX
                                                 : Theme.space10
    // Badge reserve shared by label width (recomputed per resize).
    readonly property real _badgeReserve: root._hasBadge
        ? badgeText.width + Theme.space10 + Theme.space8
        : Theme.space10
    // Right-click for GlassContextMenu call sites; x/y are window
    // coordinates, ready for menu.openAt(x, y). Left click unchanged.
    signal rightClicked(real x, real y)
    width: parent && isFinite(parent.width)
           ? Math.max(0, parent.width) : 200
    height: Theme.sidebarRow; radius: Theme.sidebarRowRadius
    // Disabled rows (Item.enabled): grey pill + disabledText
    // below, no tab stop, no activation -- previously enabled:
    // false only stopped the MouseArea; Tab+Space still fired
    // clicked() and the row read as live.
    color: !root.enabled
         ? (root.selected ? Theme.disabledCapsule : "transparent")
         : root.selected
         ? (root._hot ? Theme.sidebarSelectionHover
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
            if (!c.isSidebarItem || !c.visible
                    || c.enabled === false) continue
            if (!first) first = c
            last = c
            if (c === root) seenSelf = true
            else if (!seenSelf) prev = c
            else if (!next) next = c
            // Early exit once the target is known (dir 2/End must
            // scan to the true last row, so it never breaks).
            if (dir === 0 && first && seenSelf)
                break
            if (dir < 0 && seenSelf)
                break
            if (dir === 1 && next)
                break
        }
        var target = dir === 0 ? first : dir === 2 ? last
                   : dir < 0 ? prev : next
        if (target && target !== root) {
            target.forceActiveFocus(); target.clicked()
            return true
        }
        return false
    }
    // One key handler (was five).
    Keys.onPressed: event => {
        Theme.keyboardFocus = true
        if (!root.enabled) return // focus can outlive enabled
        // Boundary arrows stay unaccepted so a parent scroller /
        // row-nav can still use them (Up on the first row used
        // to swallow the key and do nothing).
        if (event.key === Qt.Key_Up) {
            if (root._move(-1)) event.accepted = true
        } else if (event.key === Qt.Key_Down) {
            if (root._move(1)) event.accepted = true
        } else if (event.key === Qt.Key_Home) {
            if (root._move(0)) event.accepted = true
        } else if (event.key === Qt.Key_End) {
            if (root._move(2)) event.accepted = true
        } else if (event.key === Qt.Key_Space
                 || event.key === Qt.Key_Return
                 || event.key === Qt.Key_Enter) {
            if (!event.isAutoRepeat) root.clicked()
            event.accepted = true
        }
    }
    // Focus ring direct rect: Loader creation on focus added a
    // frame of latency to keyboard navigation for one rectangle.
    Rectangle { width: root.width; height: root.height
                visible: root.activeFocus && root.enabled
                         && Theme.keyboardFocus
                radius: root.radius; color: "transparent"
                border.width: Theme.focusRingWidth
                border.color: Theme.focusRing }
    // Icon direct, visible+name gated: most rows HAVE an icon, so
    // the Loader was an extra object per row; icon-less rows gate
    // the name to "" so no SVG resolves/decodes for them.
    GlassIcon { visible: root._hasIcon
        x: Theme.sidebarPad
        y: (root.height - Theme.sidebarGlyph) / 2
        width: Theme.sidebarGlyph; height: Theme.sidebarGlyph
        name: root._hasIcon ? root.icon : ""
        weight: root.selected ? "fill" : "bold"
        color: !root.enabled ? Theme.disabledText
             : root.selected ? Theme.text : Theme.muted }
    Text { x: root._labelX
           // Reserve exactly the badge's width (+gap) when present;
           // the old fixed 28px elided labels early with no badge
           // and let a long badge overlap the label.
           width: Math.max(0, root.width - x - root._badgeReserve)
           elide: Text.ElideRight
           y: (root.height - height) / 2
           text: root.label
           color: root.enabled ? Theme.text : Theme.disabledText
           font.family: Theme.font
           font.pixelSize: Theme.fontSize
           font.weight: root.selected ? Font.DemiBold : Font.Normal }
    // Badge direct, visible+text gated: Loader+Text was two
    // objects per row; a hidden badge carries no text, so no
    // layout/elide work either.
    Text { id: badgeText; visible: root._hasBadge
        x: root.width - width - Theme.space10
        y: (root.height - height) / 2
        width: Math.min(implicitWidth, 64); elide: Text.ElideRight
        horizontalAlignment: Text.AlignRight
        text: root._hasBadge ? root.badge : ""
        color: root.enabled ? Theme.muted : Theme.disabledText
        font.family: Theme.font
        font.pixelSize: Theme.subhead
        font.weight: root.selected ? Font.DemiBold : Font.Normal }
    MouseArea { id: area; width: root.width; height: root.height
        hoverEnabled: root.enabled; enabled: root.enabled
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onPressed: Theme.keyboardFocus = false
        onClicked: mouse => {
            if (!root.activeFocus) root.forceActiveFocus()
            if (mouse.button === Qt.RightButton) {
                const p = root.mapToItem(null, mouse.x, mouse.y)
                root.rightClicked(p.x, p.y)
            } else root.clicked()
        } }
    Accessible.role: Accessible.ListItem
    Accessible.name: root.label.length > 0 ? root.label
                     : (root._hasIcon ? root.icon : qsTr("Item"))
    // Badge (unread count etc.) was visual-only for AT.
    Accessible.description: root._hasBadge ? root.badge : ""
    Accessible.selected: root.selected
    Accessible.focusable: root.enabled
    Accessible.onPressAction: if (root.enabled) root.clicked()
}
