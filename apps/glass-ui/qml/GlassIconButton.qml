import QtQuick
// Icon-first toolbar button: drawn glyph, hover fill (80 ms), press
// scale 0.98 (0 under Reduce Motion), instant focus ring, keyboard
// Space/Return. Geometry on grid: 34x28 r14, glyph 17.
Rectangle {
    id: root
    property string icon: "search"
    property string label: ""
    property bool selected: false
    // Glyph box override (small hit areas, e.g. Calendar
    // mini-month 24x22 wants a 13 glyph, not 17).
    property int glyphSize: Theme.iconGlyph
    // Tooltip API consumer apps already set (round1): text
    // defaults to the label, "" disables; toolTipAbove for
    // bottom-bar buttons. GlassTooltip auto-places; the flag is
    // honoured as the preferred side via anchors below.
    property string toolTip: root.label
    property bool toolTipAbove: false
    // enabled is Item.enabled: ancestor disable propagates.
    signal clicked()
    readonly property bool _focused: root.activeFocus && root.enabled
                                     && Theme.keyboardNavigation
    implicitWidth: Theme.iconButtonW; implicitHeight: Theme.iconButtonH
    radius: Theme.radiusCard
    // Disabled: glyph drops to Theme.disabledText, selection fill to
    // the grey capsule — no blanket opacity (0.35 put the glyph at
    // ~3.2:1 dark / ~2.2:1 light against the body).
    scale: area.pressed && root.enabled && !Theme.reduceMotion ? Theme.pressScaleIcon : 1
    // Selected = neutral lighter pill + ink glyph, NEVER accent
    // blue (mac toolbar grammar, same rule as GlassSegmented;
    // accent fill read as a blue slab in Files view pill).
    // Selected disc must read on the white capsule in LIGHT mode:
    // segmentedPill is white there (white-on-white, invisible --
    // video f-0242 selected list disc is pale GREY). Grey step in
    // light, lighter-grey step in dark, never accent.
    color: !root.enabled ? (root.selected ? Theme.disabledCapsule : "transparent")
         : root.selected ? (Theme.dark ? Theme.segmentedPill
                                       : Theme.sidebarSelection)
         : area.pressed ? Theme.sidebarSelectionHover
         : (area.containsMouse ? Theme.hover : "transparent")
    border.color: root._focused ? Theme.focusRing : "transparent"
    border.width: root._focused ? 2 : 0
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    Behavior on scale { enabled: !Theme.reduceMotion
                        NumberAnimation { duration: Theme.pressMs
                                          easing.type: Easing.OutCubic } }
    activeFocusOnTab: root.enabled
    onActiveFocusChanged: if (root.activeFocus) Theme.noteFocusArrival()
    Keys.onPressed: event => {
        Theme.noteKeyboard()
        if (!root.enabled) return
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                || event.key === Qt.Key_Enter) {
            root.clicked(); event.accepted = true
        }
    }
    GlassIcon { anchors.centerIn: parent; name: root.icon
                weight: root.selected ? "fill" : "bold"
                width: root.glyphSize; height: root.glyphSize
                color: !root.enabled ? Theme.disabledGlyph
                 : root.selected ? Theme.text
                 : Qt.rgba(Theme.text.r, Theme.text.g,
                           Theme.text.b, 0.72) }
    MouseArea { id: area; anchors.fill: parent
                preventStealing: true
                hoverEnabled: root.enabled // no hover delivery while disabled
                enabled: root.enabled
                cursorShape: Qt.ArrowCursor
                onClicked: { Theme.noteMouseFocus()
                             if (!root.activeFocus) root.forceActiveFocus()
                             root.clicked() } }
    // Icon-only controls name themselves on hover (label was
    // Accessible-only before: 130 toolbar buttons, no tooltip).
    GlassTooltip { text: root.toolTip
                   shown: area.containsMouse && root.enabled
                          && root.toolTip.length > 0
                   above: root.toolTipAbove }
    Accessible.role: Accessible.Button; Accessible.name: root.label
    Accessible.onPressAction: if (root.enabled) root.clicked()
}
