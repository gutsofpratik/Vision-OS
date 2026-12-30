import QtQuick
// Sidebar row, mac grammar (f-0232 Finder / f-1486 Settings;
// Pratik Dec 23 full sidebar redesign): 30px row, 18px glyph
// (or 24px coloured chip, Settings-style) + 8px gap, 13px
// Medium label, full-width inset pill radius 10.
// selectedStyle "blueSlab" (opt-in, Settings/Disks): solid accent pill +
// white text (Settings/Disks/About grammar). "greyBlue":
// pale pill + accent label/glyph (Finder f-0232 -- Files
// keeps it via its drop rows). "grey": pale pill + plain
// text. Selection and hover animate mac-smooth (Pratik
// Dec 23 19:19): pill colour fades 110ms, selected pill
// settles from 0.97 scale to full size; Reduce Motion =
// instant, pill always full size at rest.
// batch1112 (Testing1109 F1-F10): names verbatim (PlainText),
// AT/keyboard gated on usable, no key-repeat activation,
// arrow nav crosses section containers, one Tab stop per
// sidebar + type-ahead/PageUp/PageDown, drag-scroll not
// stolen, right-click keeps focus/selection, empty rows
// inert, unknown icon reserves no gap, elide tooltip,
// style validated, chip/badge dim with the row, RTL mirror.
Rectangle {
    id: root
    property string label: ""; property string icon: ""
    property bool selected: false; property string badge: ""
    // Extra label right inset for rows carrying an inline
    // control (Voice Memos Delete) so the label elides before
    // it instead of running underneath.
    property int labelRightInset: 0
    property string selectedStyle: "greyBlue" // greyBlue (mac default: Finder/Photos/Store/Music) | blueSlab (Settings/Disks only, opt-in) | grey
    // Coloured icon chip (f-1486): set chipColor and the glyph
    // renders inside a 24px rounded chip. Near-transparent
    // colours are not a chip (white glyph on a ghost chip).
    property color chipColor: "transparent"
    readonly property bool _styleValid:
        root.selectedStyle === "blueSlab"
        || root.selectedStyle === "greyBlue"
        || root.selectedStyle === "grey"
    readonly property string _style:
        root._styleValid ? root.selectedStyle : "blueSlab"
    onSelectedStyleChanged: if (!root._styleValid)
        console.warn("SidebarItem: unknown selectedStyle",
                     root.selectedStyle, "- using blueSlab")
    readonly property bool _chip: root.chipColor.a >= 0.5
    readonly property bool _slab: root._style === "blueSlab"
    readonly property bool _accentText: root._style === "greyBlue"
    signal clicked()
    signal doubleClicked()
    readonly property bool isSidebarItem: true
    readonly property bool _hasIcon: root.icon.length > 0
    readonly property bool _hasBadge: root.badge.length > 0
    // F8: a row with nothing to show is not a row -- no blank
    // Tab stop, no empty AT name, no clickable void.
    readonly property bool _empty:
        root.label.replace(/\s/g, "").length === 0
        && !root._hasIcon && !root._hasBadge
    readonly property bool _usable: root.enabled && !root._empty
    // F8: unknown glyph draws nothing, so it reserves no gap.
    readonly property bool _iconKnown: !root._hasIcon
        || (root._chip ? chipGlyph.known : bareGlyph.known)
    readonly property bool _showIcon: root._hasIcon && root._iconKnown
    // F8: badge yields before it can sit on top of the label.
    readonly property bool _showBadge:
        root._hasBadge && root.width >= 128
    readonly property bool _leftPressed: area.pressed
        && (area.pressedButtons & Qt.LeftButton) !== 0
    readonly property bool _hot: area.containsMouse || root._leftPressed
    // Right-click for GlassContextMenu call sites; x/y are window
    // coordinates, ready for menu.openAt(x, y). Left click unchanged.
    signal rightClicked(real x, real y)
    width: parent ? parent.width : 196
    height: root._empty ? 0 : Theme.sidebarRow
    visible: !root._empty
    radius: Theme.sidebarRowRadius
    color: "transparent"
    // F10: mac mirrors the sidebar under RTL (icon trailing
    // side flips, badge opposite); anchors mirror, elide flips.
    LayoutMirroring.enabled:
        Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    readonly property bool _mirrored: LayoutMirroring.enabled
    // The pill itself: colour fades, selection settles from
    // 0.97 to full size (F10: never parked inset below full size,
    // Reduce Motion lands straight at full size).
    Rectangle { id: pill; anchors.fill: parent
        radius: Theme.sidebarRowRadius
        scale: 1
        color: !root.enabled
             ? (root.selected ? Theme.disabledCapsule : "transparent")
             : root.selected
             ? (root._slab ? (root._hot ? Qt.darker(Theme.accent, 1.12)
                                        : Theme.accent)
                           : root._hot ? Theme.sidebarSelectionHover
                                       : Theme.sidebarSelection)
             : (root._leftPressed ? Theme.sidebarSelection
                : area.containsMouse ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation {
            duration: Theme.sidebarFadeMs } }
        NumberAnimation { id: settle; target: pill; property: "scale"
            from: 0.97; to: 1
            duration: Theme.sidebarAnimMs * 0.6
            easing.type: Easing.OutCubic } }
    onSelectedChanged: if (root.selected && !Theme.reduceMotion)
                           settle.restart()
                       else { settle.stop(); pill.scale = 1 }
    // F4: nav scope is the sidebar, not one container. Climb
    // to the widest ancestor still sidebar-width (section
    // Columns / Flickable / ListView delegates all live under
    // it; the wide content pane stops the climb), then collect
    // every usable row under it in visual order. Virtualized
    // lists can only offer instantiated delegates -- Home/End
    // mean first/last instantiated there, no model to ask.
    function _navRoot() {
        var n = root.parent
        if (!n) return root
        while (n.parent && n.parent.width <= root.width + 72
               && n.parent.height >= root.height)
            n = n.parent
        return n
    }
    function _collect() {
        var rows = []
        function walk(item) {
            if (!item || !item.visible) return
            var kids = item.children
            for (var i = 0; i < kids.length; ++i) {
                var c = kids[i]
                if (c.isSidebarItem) {
                    if (c.visible && c.enabled && !c._empty
                            && c.opacity > 0.01
                            && c.height > 0 && c.width > 0)
                        rows.push(c)
                } else walk(c)
            }
        }
        walk(root._navRoot())
        if (rows.indexOf(root) < 0 && root._usable) rows.push(root)
        rows.sort(function(a, b) {
            var pa = a.mapToItem(null, 0, 0)
            var pb = b.mapToItem(null, 0, 0)
            return Math.abs(pa.y - pb.y) > 2 ? pa.y - pb.y
                                             : pa.x - pb.x
        })
        return rows
    }
    function _activate(row) {
        if (row && row !== root) {
            row.forceActiveFocus(); row.clicked()
        }
    }
    function _step(delta) {
        var rows = root._collect()
        var i = rows.indexOf(root)
        if (i < 0 || rows.length === 0) return
        var t = Math.max(0, Math.min(rows.length - 1, i + delta))
        root._activate(rows[t])
    }
    function _jump(toEnd) {
        var rows = root._collect()
        if (rows.length) root._activate(rows[toEnd ? rows.length - 1 : 0])
    }
    // F5: mac sidebar is ONE Tab stop (the selected row, else
    // the first usable row); arrows/type-ahead move inside.
    readonly property bool _isTabStop: {
        if (!root._usable) return false
        var rows = root._collect()
        for (var i = 0; i < rows.length; ++i)
            if (rows[i].selected) return rows[i] === root
        return rows.length > 0 && rows[0] === root
    }
    activeFocusOnTab: root._isTabStop
    // F5: first-letter type-select, mac list grammar. Buffer
    // resets after a pause; repeating one letter cycles rows
    // starting with it.
    property string _typeBuffer: ""
    property double _typeAt: 0
    function _typeAhead(text) {
        var now = Date.now()
        root._typeBuffer = (now - root._typeAt > 800)
            ? text : root._typeBuffer + text
        root._typeAt = now
        var rows = root._collect()
        var start = rows.indexOf(root)
        var needle = root._typeBuffer.toLowerCase()
        var sameChar = needle.length > 1
            && needle.split("").every(function(ch) {
                   return ch === needle[0] })
        if (sameChar) needle = needle[0]
        for (var k = 1; k <= rows.length; ++k) {
            var c = rows[(start + k) % rows.length]
            if (c.label.toLowerCase().indexOf(needle) === 0) {
                root._activate(c); return
            }
        }
    }
    Keys.onPressed: event => {
        // F3: disabled-while-focused never activates; held keys
        // never machine-gun activation or selection.
        if (!root._usable) return
        if (event.isAutoRepeat) { event.accepted = true; return }
        Theme.noteKeyboard()
        if (event.key === Qt.Key_Up) root._step(-1)
        else if (event.key === Qt.Key_Down) root._step(1)
        else if (event.key === Qt.Key_Home) root._jump(false)
        else if (event.key === Qt.Key_End) root._jump(true)
        else if (event.key === Qt.Key_PageUp) root._step(-10)
        else if (event.key === Qt.Key_PageDown) root._step(10)
        else if (event.key === Qt.Key_Space
                 || event.key === Qt.Key_Return
                 || event.key === Qt.Key_Enter) root.clicked()
        else if (event.text.length === 1 && event.text >= " "
                 && !(event.modifiers & (Qt.ControlModifier
                        | Qt.MetaModifier | Qt.AltModifier)))
            root._typeAhead(event.text)
        else return
        event.accepted = true
    }
    Rectangle { anchors.fill: parent
                visible: root.activeFocus && Theme.keyboardNavigation
                radius: root.radius; color: "transparent"
                border.width: 2; border.color: Theme.focusRing }
    // Icon chip (Settings grammar) or bare glyph (Finder).
    // F9: chip dims with a disabled row; glyph ink follows chip
    // luminance so a pale chip never gets a white glyph.
    Rectangle { visible: root._showIcon && root._chip
        anchors.left: parent.left; anchors.leftMargin: Theme.sidebarPad
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.sidebarChip; height: Theme.sidebarChip
        radius: Theme.sidebarChipRadius; color: root.chipColor
        opacity: root.enabled ? 1 : 0.45
        GlassIcon { id: chipGlyph; anchors.centerIn: parent
            width: 14; height: 14
            name: root._hasIcon ? root.icon : ""
            weight: "bold"
            color: (0.2126 * root.chipColor.r
                    + 0.7152 * root.chipColor.g
                    + 0.0722 * root.chipColor.b) > 0.65
                   ? "#1d1d1f" : "white" } }
    GlassIcon { id: bareGlyph; visible: root._showIcon && !root._chip
        anchors.left: parent.left; anchors.leftMargin: Theme.sidebarPad
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.sidebarGlyph; height: Theme.sidebarGlyph
        name: root._hasIcon ? root.icon : ""
        weight: root.selected ? "fill" : "bold"
        color: !root.enabled ? Theme.disabledText
               : root.selected
               ? (root._slab ? Theme.accentInk
                  : root._accentText ? Theme.appAccentText : Theme.text)
               : Theme.text } // Dec 27: unselected glyph = label ink (mac), muted read washed/disabled
    Text { id: labelText; textFormat: Text.PlainText
           // F8: margins capped so narrow rows elide the label
           // instead of anchoring it into negative space.
           anchors.left: parent.left
           anchors.leftMargin: Math.min(
               !root._showIcon ? Theme.sidebarPad
               : root._chip ? Theme.sidebarChipLabelX
                            : Theme.sidebarLabelX,
               Math.max(4, root.width - 34))
           anchors.right: parent.right
           anchors.rightMargin: Math.min(
               root._showBadge ? badgeText.width
                                 + Theme.space10 + Theme.space8
                               : Theme.space10,
               Math.max(Theme.space10,
                        root.width - anchors.leftMargin - 24))
               + root.labelRightInset
           elide: root._mirrored ? Text.ElideLeft : Text.ElideRight
           horizontalAlignment: root._mirrored ? Text.AlignRight
                                               : Text.AlignLeft
           anchors.verticalCenter: parent.verticalCenter
           // F1: user-named rows show verbatim, never as markup.
           text: root.label
           color: !root.enabled ? Theme.disabledText
                : root.selected && root._slab ? Theme.accentInk
                : root.selected && root._accentText ? Theme.appAccentText
                : Theme.text
           font.family: Theme.font
           font.pixelSize: Theme.sidebarFontSize
           font.weight: root.selected ? Font.DemiBold : Font.Medium }
    Text { id: badgeText; textFormat: Text.PlainText; visible: root._showBadge
        anchors.right: parent.right
        anchors.rightMargin: Theme.space10
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(implicitWidth, 64,
                        Math.max(0, root.width * 0.35))
        elide: root._mirrored ? Text.ElideLeft : Text.ElideRight
        horizontalAlignment: root._mirrored ? Text.AlignLeft
                                            : Text.AlignRight
        text: root._hasBadge ? root.badge : ""
        // F9: badge dims with a disabled row too.
        color: !root.enabled ? Theme.disabledText
               : root.selected && root._slab ? Theme.accentInk
                                             : Theme.muted
        font.family: Theme.font
        font.pixelSize: Theme.subhead
        font.weight: root.selected ? Font.DemiBold : Font.Normal }
    // F8: full name on hover when the label elides (long and
    // duplicate-looking rows stay tellable apart by full text).
    GlassTooltip { anchorPressed: area.pressed; text: root.label
                   shown: area.containsMouse && labelText.truncated }
    onActiveFocusChanged: if (root.activeFocus) Theme.noteFocusArrival()
    // F6: preventStealing false -- drag starting on a row
    // scrolls the sidebar list (mac); a still click selects.
    MouseArea { id: area; anchors.fill: parent; preventStealing: false
        hoverEnabled: root._usable
        enabled: root._usable
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.ArrowCursor // sidebar rows keep the arrow (mac)
        onClicked: mouse => {
            // F7: context-click emits only -- focus, modality
            // and selection stay where the user left them.
            if (mouse.button === Qt.RightButton) {
                const p = root.mapToItem(null, mouse.x, mouse.y)
                root.rightClicked(p.x, p.y)
                return
            }
            Theme.noteMouseFocus()
            if (!root.activeFocus) root.forceActiveFocus()
            root.clicked()
        }
        onDoubleClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                root.doubleClicked() } }
    // F2: disabled/empty rows are not AT-focusable and AT
    // press cannot activate them; the badge count is spoken.
    Accessible.role: Accessible.ListItem; Accessible.name: root.label
    Accessible.description: root._hasBadge ? root.badge : ""
    Accessible.selected: root.selected
    Accessible.focusable: root._usable
    Accessible.onPressAction: if (root._usable) root.clicked()
}
