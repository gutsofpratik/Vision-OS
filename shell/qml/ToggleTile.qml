import QtQuick
import GlassShell
import GlassUI as GlassUI
// Prototype Control Centre tile: capsule glass card, circular glyph that
// turns blue glass when ON (grey when OFF), label + quiet subtitle. No
// switch pill. actionMode = one-shot action (chevron, never pretends to
// be a state). Unavailable: disc/glyph dimmed, label stays readable
// (Pratik Dec 23 off-tile rule), inert to press/AT (batch657).
Rectangle {
    id: root
    property string label: ""
    property string subtitle: ""
    property string icon: "check"
    property bool on: false
    property bool enabled: true
    property bool actionMode: false
    signal toggled(bool value)
    signal activated()
    // Batch657 F4: panel owns the focus chain (tiles + pills +
    // field in panel order); tile only reports the key intent.
    signal navigate(int delta) // +1 next / -1 previous
    signal navigateEdge(bool last) // Home / End
    signal typeAhead(string text)
    // Batch657 F8: optimistic pending state. press() used to
    // emit toggled(!on) and rely on the parent rebinding before
    // the next press, so a double-click faster than the
    // refreshPrefs/System round-trip emitted the same value
    // twice. Assigning the bound property would break it,
    // so the pending value lives beside it: displayOn is what
    // the tile shows/announces/emits from, cleared when the
    // parent acknowledges (on reaches the pending value) or
    // after a timeout (parent rejected/failed, tile reverts).
    property bool pendingValid: false
    property bool pendingValue: false
    readonly property bool displayOn: root.pendingValid
        ? root.pendingValue : root.on
    onOnChanged: if (root.pendingValid
                      && root.on === root.pendingValue) {
                     root.pendingValid = false
                     pendingTimer.stop() }
    Timer { id: pendingTimer; interval: 1500
            onTriggered: root.pendingValid = false }
    // Batch657 F11: empty label must not be a blank clickable
    // capsule with Accessible.name "" -- fall back to the
    // subtitle, then the icon name, for both ink and AT.
    readonly property string displayLabel: root.label !== ""
        ? root.label : root.subtitle !== "" ? root.subtitle
                                            : root.icon
    readonly property bool rtl:
        Qt.application.layoutDirection === Qt.RightToLeft
    // Batch44: tiles sit on the Accessibility panel's
    // Clear veil over wallpaper; subtitle/off glyph sat
    // at muted white 0.72 with no halo, washed over the
    // pale band in Dark. Same CC batch43 recipe as the
    // panel: Dark muted white 0.88 + Outline black 0.65
    // halo + DemiBold subtitle, Light dark ink + Raised
    // white halo + regular. No scrim/slab, veil untouched.
    readonly property color tileMuted: Theme.increaseContrast
        || Theme.light ? Theme.muted : Qt.rgba(1, 1, 1, 0.88)
    readonly property int tileTextStyle: Theme.light
        ? Text.Raised : Text.Outline
    readonly property color tileHalo: Theme.light
        ? Theme.menuTextHalo : Qt.rgba(0, 0, 0, 0.65)
    readonly property int tileMutedWeight: Theme.light
        ? Font.Normal : Font.DemiBold
    // Batch657 F12: mirror disc/chevron/text in RTL locales;
    // childrenInherit so anchors flip through the subtree.
    LayoutMirroring.enabled: root.rtl
    LayoutMirroring.childrenInherit: true
    // Batch657 F11: a floor so disc + a readable label stem
    // always fit; call sites stretch to panel width as before.
    implicitWidth: 200
    height: 64; radius: height / 2
    color: area.containsMouse && root.enabled ? Theme.cardHover : Theme.card
    border.color: root.activeFocus ? Theme.focusRing : Theme.hairline
    // Batch657 F10: was a dead 1:1 ternary -- the focus ring
    // was hairline-weight and Increase Contrast never
    // thickened it, easy to lose over a pale band. 2px, IC 3px
    // (macOS Full Keyboard Access outline grammar).
    border.width: root.activeFocus
                  ? (Theme.increaseContrast ? 3 : 2) : 1
    // Batch657 F6: no whole-tile half opacity (label washed to
    // half over Clear glass); disc/glyph/chevron dim below.
    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
    // Jelly press: squash Y, stretch X (volume-preserving).
    transform: Scale { origin.x: root.width / 2; origin.y: root.height / 2
        xScale: (area.pressed || root.spaceHeld) && root.enabled
                && !Theme.reduceMotion ? 1.0 + Theme.jellySquash : 1.0
        yScale: (area.pressed || root.spaceHeld) && root.enabled
                && !Theme.reduceMotion ? 1.0 - Theme.jellySquash : 1.0
        Behavior on xScale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springJelly
            damping: Theme.jellyDamping; epsilon: 0.002 } }
        Behavior on yScale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springJelly
            damping: Theme.jellyDamping; epsilon: 0.002 } } }
    Accessible.role: root.actionMode ? Accessible.Button : Accessible.CheckBox
    Accessible.name: root.displayLabel
    // Batch657 F6: disabled tile announces unavailable instead
    // of offering a Press that silently does nothing.
    Accessible.description: root.enabled ? root.subtitle
        : (root.subtitle !== "" ? root.subtitle + ". " : "")
          + "Unavailable"
    // Batch657 F7: actionMode is a plain Button -- checked
    // only ever belongs to the CheckBox role, never a stale
    // `on` binding behind a chevron.
    Accessible.checkable: !root.actionMode
    Accessible.checked: !root.actionMode && root.displayOn
    Accessible.onPressAction: if (root.enabled) root.press()
    // Full Keyboard Access / Keyboard navigation (Theme, live):
    // Tab stops in shell panels exist only while either row is on.
    activeFocusOnTab: root.enabled && Theme.keyboardNavigation
    // Batch657 F1: held Space/Return auto-repeated the toggle
    // at key-repeat rate (final state = repeat parity) and
    // Ctrl+Space / Cmd+Return toggled instead of passing the
    // shortcut through. macOS grammar: Space shows pressed on
    // down, commits on release, Esc cancels; Return commits
    // once on down; auto-repeat and any modifier never
    // activate (modified keys are not accepted, they pass on).
    property bool spaceHeld: false
    onActiveFocusChanged: if (!activeFocus) root.spaceHeld = false
    Keys.onPressed: event => {
        if (event.modifiers !== Qt.NoModifier) return
        if (event.key === Qt.Key_Escape && root.spaceHeld) {
            root.spaceHeld = false; event.accepted = true; return }
        if (!root.enabled) return
        // Batch657 F4: arrows/Home/End move focus tile-to-tile
        // (panel chain), type-ahead jumps by label initial.
        if (event.key === Qt.Key_Down || event.key === Qt.Key_Right) {
            root.navigate(1); event.accepted = true; return }
        if (event.key === Qt.Key_Up || event.key === Qt.Key_Left) {
            root.navigate(-1); event.accepted = true; return }
        if (event.key === Qt.Key_Home) {
            root.navigateEdge(false); event.accepted = true; return }
        if (event.key === Qt.Key_End) {
            root.navigateEdge(true); event.accepted = true; return }
        if (event.key === Qt.Key_Space) {
            if (!event.isAutoRepeat) root.spaceHeld = true
            event.accepted = true
        } else if (event.key === Qt.Key_Return
                   || event.key === Qt.Key_Enter) {
            if (!event.isAutoRepeat) root.press()
            event.accepted = true
        } else if (event.text !== ""
                   && event.text.trim() !== "") {
            root.typeAhead(event.text); event.accepted = true }
    }
    Keys.onReleased: event => {
        if (event.key !== Qt.Key_Space || event.isAutoRepeat) return
        if (root.spaceHeld && root.enabled
                && event.modifiers === Qt.NoModifier) root.press()
        root.spaceHeld = false; event.accepted = true }
    function press() {
        if (!root.enabled) return
        if (root.actionMode) { root.activated(); return }
        var value = !root.displayOn
        root.pendingValue = value
        root.pendingValid = true
        pendingTimer.restart()
        root.toggled(value)
    }
    // Dwell control (Accessibility > Pointer Control, Theme live):
    // resting the pointer here clicks after a pause; moving more
    // than a few px restarts the pause, leaving cancels it, and it
    // fires once per entry. The bar shows the pause filling.
    property real dwellProgress: 0
    property bool dwellDone: false
    property real dwellX: 0
    property real dwellY: 0
    NumberAnimation { id: dwellAnim; target: root
        property: "dwellProgress"; from: 0; to: 1; duration: Theme.dwellMs
        onFinished: {
            // Batch657 F5: a dwell that outlived disable/hide/
            // Dwell-Control-off must not latch dwellDone (it
            // blocked every later dwell under a stationary
            // pointer); only a live dwell fires and latches.
            if (Theme.dwellControl && root.enabled && root.visible) {
                root.dwellDone = true; root.press()
            } else root.dwellCancel() } }
    function dwellStart(x, y) {
        root.dwellX = x; root.dwellY = y
        if (Theme.dwellControl && root.enabled && root.visible
                && !root.dwellDone)
            dwellAnim.restart()
    }
    function dwellCancel() {
        dwellAnim.stop(); root.dwellProgress = 0
        root.dwellDone = false
    }
    // Batch657 F5: dwell state went stale across disable,
    // panel hide/show and Dwell Control flips -- cancel on
    // the way out, re-arm on the way back if the pointer is
    // already resting here (no exit/re-enter needed).
    onEnabledChanged: {
        if (!root.enabled) { root.dwellCancel(); root.spaceHeld = false }
        else if (area.containsMouse)
            root.dwellStart(area.mouseX, area.mouseY) }
    onVisibleChanged: {
        if (!root.visible) { root.dwellCancel(); root.spaceHeld = false }
        else if (area.containsMouse)
            root.dwellStart(area.mouseX, area.mouseY) }
    Connections { target: Theme
        function onDwellControlChanged() {
            if (!Theme.dwellControl) root.dwellCancel()
            else if (area.containsMouse)
                root.dwellStart(area.mouseX, area.mouseY) } }
    GlassEdge { anchors.fill: parent; radius: root.radius }
    // Batch657 F9: pressed shade (PillButton recipe) so mouse
    // press under Reduce Motion and keyboard Space both show
    // a pressed state -- colour feedback, not scale alone.
    Loader { anchors.fill: parent
        active: root.enabled && (area.pressed || root.spaceHeld)
        sourceComponent: Rectangle {
            radius: root.radius; color: Theme.pressedShade } }
    Rectangle { id: circle; width: 38; height: 38; radius: 19
        anchors.left: parent.left; anchors.leftMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        // Batch657 F6: unavailable dims disc/glyph only.
        opacity: root.enabled ? 1.0 : 0.5
        color: root.displayOn && root.enabled && !root.actionMode ? Theme.accent : Theme.off
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
GlassEdge { anchors.fill: parent; radius: parent.radius }
        GlassUI.GlassIcon { anchors.centerIn: parent; name: root.icon
               weight: root.displayOn && root.enabled && !root.actionMode ? "fill" : "bold"
               width: 19; height: 19
               // Batch69: off glyph at muted ink (Light black
               // 0.62) washed out -- sparse 1px strokes (Zoom
               // expand brackets) on the pale off disc over
               // lavender, same study wallpaper, while the
               // haloed label/subtitle beside it stayed crisp
               // (NC snooze/dismiss pills, urgency dot, CC
               // mirror/transport, lock battery/avatar, Search
               // chips, Dock stack all judged defined). Full
               // Theme.text ink + existing tileHalo, the
               // batch43/44 recipe; subtitle stays muted.
               color: root.displayOn && root.enabled && !root.actionMode ? "white" : Theme.text
               haloColor: root.displayOn && root.enabled && !root.actionMode
                          ? "transparent" : root.tileHalo
               Behavior on color { ColorAnimation {
                   duration: Theme.fadeMs } } } }
    Column { id: textCol
             anchors.left: circle.right; anchors.leftMargin: 10
             anchors.verticalCenter: parent.verticalCenter; spacing: 1
             // Batch657 F11: clamped -- below ~80px tile width
             // the anchored column width went negative.
             width: Math.max(0, root.width - 50 - 10
                             - (chevron.visible ? 30 : 10))
        Text { id: labelText; text: root.displayLabel; color: Theme.text
               elide: Text.ElideRight
               horizontalAlignment: root.rtl ? Text.AlignRight
                                             : Text.AlignLeft
               style: root.tileTextStyle; styleColor: root.tileHalo
               Accessible.ignored: true // name/description on tile
               width: parent.width
               font.family: Theme.font; font.pixelSize: Theme.fontSize; font.bold: true }
        Text { id: subtitleText
               text: root.label !== "" ? root.subtitle : ""
               visible: root.label !== "" && root.subtitle !== ""
               Accessible.ignored: true
               color: root.tileMuted; elide: Text.ElideRight; width: parent.width
               horizontalAlignment: root.rtl ? Text.AlignRight
                                             : Text.AlignLeft
               style: root.tileTextStyle; styleColor: root.tileHalo
               font.weight: root.tileMutedWeight
               font.family: Theme.font; font.pixelSize: Theme.subhead } }
    GlassUI.GlassIcon { id: chevron; visible: root.actionMode
        // Batch657 F12: chevron points forward in RTL too.
        name: root.actionMode
              ? (root.rtl ? "chevron-left" : "chevron-right") : ""
        width: 16; height: 16; color: Theme.text // batch69, as above
        opacity: root.enabled ? 1.0 : 0.5 // batch657 F6
        haloColor: root.tileHalo
        anchors.right: parent.right; anchors.rightMargin: 14
        anchors.verticalCenter: parent.verticalCenter }
    Loader { anchors.fill: parent
        active: root.dwellProgress > 0 && !root.dwellDone
        sourceComponent: Item { Rectangle { height: 3; radius: 1.5
            color: Theme.focusRing
            anchors.left: parent.left; anchors.leftMargin: 24
            y: parent.height - 8
            // Batch657 F11: clamped, was negative under 48px.
            width: Math.max(0, parent.width - 48) * root.dwellProgress } } }
    // Batch657 F11: truncated label/subtitle (long localised
    // strings, large text) reads in full on hover -- Dock
    // tooltip recipe (glassStrong pill, hairline, no shadow),
    // only while actually truncated, never a new option.
    property bool tipShown: false
    Timer { id: tipTimer; interval: 700
            onTriggered: root.tipShown = area.containsMouse
                && (labelText.truncated || subtitleText.truncated) }
    Loader { z: 10; active: root.tipShown && area.containsMouse
        anchors.left: parent.left; anchors.leftMargin: 12
        anchors.bottom: parent.top; anchors.bottomMargin: 6
        sourceComponent: Rectangle {
            width: tipText.implicitWidth + 20; height: 24
            implicitWidth: width; implicitHeight: height
            radius: height / 2
            color: Theme.glassStrong
            border.color: Theme.hairline; border.width: 1
            GlassEdge { anchors.fill: parent; radius: parent.radius
                        strong: true }
            Text { id: tipText; anchors.centerIn: parent
                   Accessible.ignored: true
                   text: root.subtitle !== "" && root.label !== ""
                         ? root.label + " — " + root.subtitle
                         : root.displayLabel
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.subhead } } }
    // Batch657 F6: MouseArea stays enabled while the tile is
    // unavailable so hover/tooltip still work; every press
    // path below gates on root.enabled itself.
    MouseArea { id: area; anchors.fill: parent
                hoverEnabled: true
                onEntered: { root.dwellStart(mouseX, mouseY)
                             tipTimer.restart() }
                onExited: { root.dwellCancel(); tipTimer.stop()
                            root.tipShown = false }
                onPositionChanged: mouse => {
                    if (Math.abs(mouse.x - root.dwellX) > 8
                            || Math.abs(mouse.y - root.dwellY) > 8)
                        root.dwellStart(mouse.x, mouse.y) }
                // Batch657 F3: click focuses the tile, so a
                // following Space/Return toggles the clicked
                // tile and the scan position is not dropped.
                onPressed: mouse => {
                    if (root.enabled) root.forceActiveFocus() }
                // Batch657 F2: dwell IS the click -- the natural
                // confirm-click in the same entry must not
                // double-toggle back; exit re-arms (dwellCancel).
                onClicked: { if (!root.dwellDone) root.press() } }
}
