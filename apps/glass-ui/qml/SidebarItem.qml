import QtQuick
// Sidebar row, mac grammar (f-0232 Finder / f-1486 Settings;
// Pratik Dec 23 full sidebar redesign): 30px row, 18px glyph
// (or 24px coloured chip, Settings-style) + 8px gap, 13px
// Medium label, full-width inset pill radius 10.
// selectedStyle "blueSlab" (default): solid accent pill +
// white text (Settings/Disks/About grammar). "greyBlue":
// pale pill + accent label/glyph (Finder f-0232 -- Files
// keeps it via its drop rows). "grey": pale pill + plain
// text. Selection and hover animate mac-smooth (Pratik
// Dec 23 19:19): pill colour fades 110ms, selected pill
// settles from 0.97 scale; Reduce Motion = instant.
Rectangle {
    id: root
    property string label: ""; property string icon: ""
    property bool selected: false; property string badge: ""
    // Extra label right inset for rows carrying an inline
    // control (Voice Memos Delete) so the label elides before
    // it instead of running underneath.
    property int labelRightInset: 0
    property string selectedStyle: "blueSlab" // blueSlab | greyBlue | grey
    // Coloured icon chip (f-1486): set chipColor and the glyph
    // renders white inside a 24px rounded chip.
    property color chipColor: "transparent"
    readonly property bool _chip: root.chipColor.a > 0
    readonly property bool _slab: root.selectedStyle === "blueSlab"
    readonly property bool _accentText: root.selectedStyle === "greyBlue"
    signal clicked()
    signal doubleClicked()
    readonly property bool isSidebarItem: true
    readonly property bool _hasIcon: root.icon.length > 0
    readonly property bool _hasBadge: root.badge.length > 0
    readonly property bool _hot: area.containsMouse || area.pressed
    // Right-click for GlassContextMenu call sites; x/y are window
    // coordinates, ready for menu.openAt(x, y). Left click unchanged.
    signal rightClicked(real x, real y)
    width: parent ? parent.width : 196; height: Theme.sidebarRow
    radius: Theme.sidebarRowRadius
    color: "transparent"
    // The pill itself: colour + settle scale animate, so the
    // selection visibly travels/fades instead of snapping.
    Rectangle { id: pill; anchors.fill: parent
        radius: Theme.sidebarRowRadius
        scale: root.selected && !Theme.reduceMotion ? 1 : 0.985
        Behavior on scale { NumberAnimation {
            duration: Theme.sidebarAnimMs * 0.6
            easing.type: Easing.OutCubic } }
        color: !root.enabled
             ? (root.selected ? Theme.disabledCapsule : "transparent")
             : root.selected
             ? (root._slab ? (root._hot ? Qt.darker(Theme.accent, 1.12)
                                        : Theme.accent)
                           : root._hot ? Theme.sidebarSelectionHover
                                       : Theme.sidebarSelection)
             : (area.pressed ? Theme.sidebarSelection
                : area.containsMouse ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation {
            duration: Theme.sidebarFadeMs } } }
    // Keyboard: Tab-focusable, Space/Return activate, inset focus ring.
    activeFocusOnTab: root.enabled
    // Arrow nav (mac sidebar): Up/Down move + select sibling row,
    // Home/End jump; clamped, no wrap. Siblings found via marker
    // so section headers/dividers in the same Column are skipped.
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
    Rectangle { anchors.fill: parent
                visible: root.activeFocus && Theme.keyboardNavigation
                radius: root.radius; color: "transparent"
                border.width: 2; border.color: Theme.focusRing }
    // Icon chip (Settings grammar) or bare glyph (Finder).
    Rectangle { visible: root._hasIcon && root._chip
        anchors.left: parent.left; anchors.leftMargin: Theme.sidebarPad
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.sidebarChip; height: Theme.sidebarChip
        radius: Theme.sidebarChipRadius; color: root.chipColor
        GlassIcon { anchors.centerIn: parent
            width: 14; height: 14
            name: root._hasIcon ? root.icon : ""
            weight: "bold"; color: "white" } }
    GlassIcon { visible: root._hasIcon && !root._chip
        anchors.left: parent.left; anchors.leftMargin: Theme.sidebarPad
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.sidebarGlyph; height: Theme.sidebarGlyph
        name: root._hasIcon ? root.icon : ""
        weight: root.selected ? "fill" : "bold"
        color: !root.enabled ? Theme.disabledText
               : root.selected
               ? (root._slab ? Theme.accentInk
                  : root._accentText ? Theme.appAccentText : Theme.text)
               : Theme.muted }
    Text {
        textFormat: Text.PlainText
        anchors.left: parent.left
           anchors.leftMargin: !root._hasIcon ? Theme.sidebarPad
                               : root._chip ? Theme.sidebarChipLabelX
                                            : Theme.sidebarLabelX
           anchors.right: parent.right
           anchors.rightMargin: (root._hasBadge
           textFormat: Text.PlainText
                                ? badgeText.width
                                  + Theme.space10 + Theme.space8
                                : Theme.space10)
                                + root.labelRightInset
           elide: Text.ElideRight
           textFormat: Text.PlainText
           anchors.verticalCenter: parent.verticalCenter
           // Labels are names, never markup (testing574 F13: a
           // file named "<b>bold</b> note.md" rendered bold).
           textFormat: Text.PlainText
           text: root.label
           color: !root.enabled ? Theme.disabledText
                : root.selected && root._slab ? Theme.accentInk
                : root.selected && root._accentText ? Theme.appAccentText
                : Theme.text
           font.family: Theme.font
           font.pixelSize: Theme.sidebarFontSize
           font.weight: root.selected ? Font.DemiBold : Font.Medium }
    Text {
        textFormat: Text.PlainText
        id: badgeText; visible: root._hasBadge
        anchors.right: parent.right
        anchors.rightMargin: Theme.space10
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(implicitWidth, 64); elide: Text.ElideRight
        horizontalAlignment: Text.AlignRight
        textFormat: Text.PlainText
        text: root._hasBadge ? root.badge : ""
        color: root.selected && root._slab ? Theme.accentInk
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
        }
        onDoubleClicked: mouse => {
            if (mouse.button === Qt.LeftButton) root.doubleClicked()
        } }
    Accessible.role: Accessible.ListItem; Accessible.name: root.label
    Accessible.selected: root.selected; Accessible.focusable: true
    Accessible.onPressAction: root.clicked()
}
