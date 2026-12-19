pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window // Window.window for tooltip clamp
// Icon-first toolbar button: drawn glyph, hover fill (80 ms), press
// scale 0.98 (0 under Reduce Motion), instant focus ring, keyboard
// Space/Return. Geometry on grid: 34x28 r14, glyph 17.
Rectangle {
    id: root
    property string icon: "search"
    property string label: ""
    // Tooltip text (icon-only control: the label IS the tooltip).
    // Override for a longer hint; "" disables. toolTipAbove for
    // bottom-bar buttons whose tooltip would fall off-window.
    property string toolTip: root.label
    property bool toolTipAbove: false
    property bool selected: false
    // enabled is Item.enabled (no shadow property): a
    // disabled ancestor greys + deactivates this control
    // too; the shadow stayed true inside disabled
    // subtrees and Tab+Space still fired.
    signal clicked()
    readonly property bool _focused: root.activeFocus && root.enabled
                                     && Theme.keyboardFocus
    readonly property bool _pressed: root.enabled && area.pressed
    implicitWidth: Theme.iconButtonW; implicitHeight: Theme.iconButtonH
    radius: Theme.radiusCard
    // Disabled: glyph drops to Theme.disabledText, selection fill to
    // the grey capsule — no blanket opacity (0.35 put the glyph at
    // ~3.2:1 dark / ~2.2:1 light against the body).
    scale: root._pressed && !Theme.reduceMotion ? Theme.pressScaleIcon : 1
    color: !root.enabled ? (root.selected ? Theme.disabledCapsule : "transparent")
         : root.selected ? Theme.selection
         : (area.containsMouse ? Theme.hover : "transparent")
    // Subtle neutral focus edge (no blue outline).
    border.color: root._focused ? Theme.focusRing : "transparent"
    border.width: root._focused ? Theme.focusRingWidth : 0
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    Behavior on scale { enabled: !Theme.reduceMotion
                        NumberAnimation { duration: Theme.pressMs
                                          easing.type: Easing.OutCubic } }
    activeFocusOnTab: root.enabled
    Keys.onPressed: event => {
        Theme.keyboardFocus = true
        if (!root.enabled || event.isAutoRepeat) return
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                || event.key === Qt.Key_Enter) {
            root.clicked(); event.accepted = true
        }
    }
    GlassIcon { x: (root.width - Theme.iconGlyph) / 2
                y: (root.height - Theme.iconGlyph) / 2; name: root.icon
                weight: root.selected ? "fill" : "bold"
                width: Theme.iconGlyph; height: Theme.iconGlyph
                color: !root.enabled ? Theme.disabledText
                     : root.selected ? Theme.accentText : Theme.text }
    MouseArea { id: area; width: root.width; height: root.height
                hoverEnabled: root.enabled // no hover delivery while disabled
                enabled: root.enabled
                onPressed: Theme.keyboardFocus = false
                onClicked: { if (!root.activeFocus) root.forceActiveFocus(); root.clicked() } }
    Accessible.role: Accessible.Button
    Accessible.name: root.label !== "" ? root.label : root.icon
    // Longer tooltip hint / selected state: description below.
    Accessible.focusable: root.enabled
    // Selected state was visual-only for AT.
    // Selected state AND the longer hint: selected used to
    // swallow the tooltip description entirely.
    Accessible.description: root.selected
        ? (root.toolTip !== root.label && root.toolTip.length > 0
           ? qsTr("Selected. %1").arg(root.toolTip) : qsTr("Selected"))
        : (root.toolTip !== root.label ? root.toolTip : "")
    Accessible.onPressAction: if (root.enabled) root.clicked()
    // Tooltip (Dock pattern): 450 ms settle on hover so sweeping a
    // toolbar flashes nothing; keyboard focus gets the same delay
    // so Tabbing through does not strobe labels. Near-opaque
    // panelColor pill: glassStrong ghosted over busy content.
    readonly property bool _tipWanted: root.enabled
        && root.toolTip.length > 0
        && (area.containsMouse
            || (root.activeFocus && Theme.keyboardFocus))
    property bool _tipShown: false
    // Tooltip x clamped inside the window: centred on a
    // first/last toolbar button it used to fall off-window
    // (known leftover). Placed when shown (mapToItem is not
    // reactive to ancestor moves); window resize re-places.
    property real _tipX: 0
    property real _tipY: 0
    function _placeTip() {
        var centred = (root.width - tip.width) / 2
        var below = root.height + 6
        var above = -tip.height - 6
        if (!Window.window) {
            root._tipX = centred
            root._tipY = root.toolTipAbove ? above : below
            return
        }
        var origin = root.mapToItem(null, 0, 0)
        var lo = 4 - origin.x
        var hi = Window.window.width - tip.width - 4 - origin.x
        root._tipX = hi < lo ? lo : Math.max(lo, Math.min(hi, centred))
        // Vertical auto-flip: toolTipAbove was a manual caller
        // flag, so a bottom-bar button that forgot it showed
        // its tooltip off-window. Honour the preference, flip
        // only when that side has no room.
        var roomBelow = origin.y + below + tip.height
                        <= Window.window.height - 4
        var roomAbove = origin.y + above >= 4
        root._tipY = root.toolTipAbove
            ? (roomAbove || !roomBelow ? above : below)
            : (roomBelow || !roomAbove ? below : above)
    }
    on_TipShownChanged: if (root._tipShown) root._placeTip()
    onWidthChanged: if (root._tipShown) root._placeTip()
    on_TipWantedChanged: {
        if (root._tipWanted) tipTimer.restart()
        else { tipTimer.stop(); root._tipShown = false }
    }
    Timer { id: tipTimer; interval: 450
            onTriggered: if (root._tipWanted) root._tipShown = true }
    Rectangle { id: tip; z: 999; visible: opacity > 0.01
        opacity: root._tipShown ? 1 : 0
        Behavior on opacity { NumberAnimation {
            duration: Theme.fadeMs } }
        width: Math.min(tipText.implicitWidth + 20, 280)
        height: Theme.tooltipH; radius: Theme.tooltipH / 2
        x: root._tipX
        y: root._tipY
        color: Theme.panelColor
        border.color: Theme.hairline; border.width: 1
        Text { id: tipText; anchors.centerIn: parent
               width: Math.min(implicitWidth, 260)
               elide: Text.ElideRight
               // Carry text while hidden: _placeTip runs on
               // _tipShownChanged, when opacity is still 0 --
               // the gated text measured a 20px pill and the
               // window clamp placed the real tooltip wrong.
               text: root.toolTip
               color: Theme.text; font.family: Theme.font
               font.pixelSize: Theme.callout } }
}
