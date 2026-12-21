import QtQuick
import GlassShell
import GlassUI as GlassUI
// Reference slider (Control Centre Display/Sound cards): small glyph
// left, thick filled track, oval white knob, large glyph right — all
// inside the caller's card. `value` is the bound backend input; `shown`
// renders, so dragging never breaks the binding. 0% and an unavailable
// backend render an empty track with the knob parked at the start
// (never a fake fill). Callers debounce `moved` (backend calls are
// synchronous CLI runs) and commit immediately on `released`.
// Clicking the small leading glyph emits `leadingClicked` (Sound uses
// it for mute); dragging from it still drags. Dwell control
// (Theme.dwellControl) rests 1.2 s on the track to set the value
// there, or on the leading glyph for `leadingClicked`.
Item {
    id: root
    property int value: 50
    property real shown: 50
    property bool enabled: true
    // Batch73: `enabled` also goes false in CC edit mode,
    // where the value is real and must keep rendering
    // (video f-1604 edit sliders keep their fill) -- only
    // an unavailable backend dims + parks at 0. Callers
    // set this from the backend sentinel, not editing.
    property bool unavailable: false
    property string icon: ""
    property string iconRight: ""
    property string label: ""
    // CC grammar (video): white fill, no blue, small knob.
    property bool whiteFill: false
    // CC passes its local clear-glass tokens (white ink both
    // modes at Clear); defaults keep Theme behaviour.
    property color ink: Theme.ccInk
    // Batch62: end glyphs float on the card glass over raw
    // wallpaper; unhaloed white sun/speaker washed pale Dark
    // over lavender (same-wallpaper harness) while the haloed
    // card label beside them stayed crisp. CC passes ccHalo;
    // transparent default keeps other surfaces unchanged.
    property color haloColor: "transparent"
    property color fillColor: Theme.ccSliderFill
    property color trackColor: Theme.ccSliderTrack
    signal moved(int v)
    signal released(int v)
    signal leadingClicked()
    height: 30
    opacity: root.unavailable ? Theme.menuDisabledOpacity : 1.0
    onValueChanged: if (!area.pressed) root.shown = root.clamp(root.value)
    Component.onCompleted: root.shown = root.clamp(root.value)
    // NaN guard: a corrupt backend value poisoned shown/frac
    // (Math.min/max pass NaN through) and the knob vanished.
    function clamp(v) {
        return isFinite(v) ? Math.max(0, Math.min(100, v)) : 0 }
    // Fill width and knob x both derived this per drag tick.
    readonly property real frac: root.unavailable
        ? 0 : root.shown / 100
    Accessible.role: Accessible.Slider
    Accessible.name: root.label
    // The value an assistive tool announces; an unavailable
    // backend says so instead of reading its parked 0% as real.
    Accessible.description: root.unavailable
        ? "Not available" : Math.round(root.shown) + " percent"
    Accessible.onIncreaseAction: root.step(5)
    Accessible.onDecreaseAction: root.step(-5)
    // Full Keyboard Access / Keyboard navigation (Theme, live).
    // macOS slider grammar: arrows step 5, Option+arrow is the
    // fine 1-point step, PageUp/PageDown jump 25, Home/End are
    // the ends of the track.
    activeFocusOnTab: root.enabled && Theme.keyboardNavigation
    Keys.onLeftPressed: event => root.step(
        event.modifiers & Qt.AltModifier ? -1 : -5)
    Keys.onRightPressed: event => root.step(
        event.modifiers & Qt.AltModifier ? 1 : 5)
    Keys.onDownPressed: event => root.step(
        event.modifiers & Qt.AltModifier ? -1 : -5)
    Keys.onUpPressed: event => root.step(
        event.modifiers & Qt.AltModifier ? 1 : 5)
    // No Keys.onPageUp/PageDown/Home/EndPressed handlers in
    // QtQuick (6.4 offscreen-smoke Qt verified): any one made
    // the whole shell fail to load. Generic handler for
    // those four keys only, everything else falls through.
    Keys.onPressed: event => {
        if (event.key === Qt.Key_PageUp) {
            root.step(25); event.accepted = true }
        else if (event.key === Qt.Key_PageDown) {
            root.step(-25); event.accepted = true }
        else if (event.key === Qt.Key_Home) {
            root.setTo(0); event.accepted = true }
        else if (event.key === Qt.Key_End) {
            root.setTo(100); event.accepted = true } }
    function step(d) { root.setTo(root.shown + d) }
    // Backend commit failed: knob returns to the bound real
    // value (batch3 P2 optimistic-knob-stays-wrong).
    function revertToBackend() { root.shown = root.clamp(root.value) }
    function setTo(v) {
        if (!root.enabled) return
        var next = root.clamp(v)
        // Already at the end: no moved/released, so holding an
        // arrow at 100% does not re-run the backend CLI (and
        // replay the volume earcon) on every repeat.
        if (Math.round(next) === Math.round(root.shown)) return
        root.shown = next
        root.moved(Math.round(root.shown))
        root.released(Math.round(root.shown))
    }
    // Dwell control (Theme, live): resting the pointer on the
    // track for 1.2 s sets the value at the pointer through
    // setTo() -- the same moved+released commit (and end
    // no-op guard) as a keyboard step, so callers' debounce/
    // commit wiring needs no dwell case. Resting on the small
    // leading glyph emits leadingClicked instead, exactly as
    // a tap there does: mute must stay reachable by dwell,
    // and a glyph rest must never become a value jump.
    // Moving >8px restarts the pause, leaving cancels it,
    // and it fires once per entry. A press consumes the
    // entry (dwellDone) so press/drag can never be followed
    // by a second dwell commit while the pointer stays
    // inside. Disabled sliders never arm (the MouseArea is
    // disabled too); losing enabled/visible mid-pause
    // cancels it, and the finish handler re-checks both --
    // SliderLike has no open state of its own, so a pause
    // must not outlive the surface showing it.
    property real dwellProgress: 0
    property bool dwellDone: false
    property real dwellX: 0
    property real dwellY: 0
    NumberAnimation { id: dwellAnim; target: root
        property: "dwellProgress"; from: 0; to: 1; duration: Theme.dwellMs
        onFinished: { root.dwellDone = true
            if (!Theme.dwellControl || !root.enabled
                    || !root.visible || area.pressed) return
            // Pointer position at the finish, not the entry
            // anchor: a <=8px nudge during the pause is the
            // user fine-placing the value.
            if (root.icon !== "" && area.mouseX < track.x - 8)
                root.leadingClicked()
            else if (area.mouseX >= track.x - 8)
                root.setTo(100 * (area.mouseX - track.x)
                           / track.width) } }
    function dwellStart(x, y) {
        if (area.pressed) return
        root.dwellX = x; root.dwellY = y
        if (Theme.dwellControl && root.enabled && !root.dwellDone)
            dwellAnim.restart()
    }
    function dwellCancel() {
        dwellAnim.stop(); root.dwellProgress = 0
        root.dwellDone = false
    }
    // Press/drag takes over the entry: stop the pause and
    // mark it spent until the pointer leaves and re-enters.
    function dwellConsume() {
        dwellAnim.stop(); root.dwellProgress = 0
        root.dwellDone = true
    }
    onEnabledChanged: if (!root.enabled) root.dwellCancel()
    onVisibleChanged: if (!root.visible) root.dwellCancel()
    GlassUI.GlassIcon { id: smallIcon; visible: root.icon !== ""
        name: root.icon
        width: 15; height: 15
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        color: root.ink; haloColor: root.haloColor }
    GlassUI.GlassIcon { visible: root.iconRight !== ""
        name: root.iconRight
        width: 21; height: 21
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        color: root.ink; haloColor: root.haloColor }
    Item { id: track
        anchors.left: parent.left
        anchors.leftMargin: root.icon !== "" ? 26 : 14
        anchors.right: parent.right
        anchors.rightMargin: root.iconRight !== "" ? 32 : 14
        anchors.verticalCenter: parent.verticalCenter
        height: 30
        Rectangle { id: rail
            anchors.left: parent.left; anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            // CC sliders are THICK filled tracks (video
            // f-0057, batch4: thin line + small knob read
            // broken); other surfaces keep the 6px rail.
            height: root.whiteFill ? 9 : 6; radius: height / 2
            Behavior on height { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springSnap
                damping: Theme.springDamping; epsilon: 0.05 } }
            // whiteFill = on a CC veil: track/fill follow the
            // milky rule via ccSlider tokens (dark track +
            // dark fill on light-clear/milky glass, pale track
            // + white fill on dark glass).
            color: root.whiteFill
                   ? root.trackColor
                   : Theme.light ? Qt.rgba(0, 0, 0, 0.18)
                                 : Qt.rgba(1, 1, 1, 0.34)
            Rectangle { anchors.left: parent.left
                anchors.right: parent.right; anchors.top: parent.top
                height: 1; radius: 1
                color: root.whiteFill && !Theme.light
                       ? Qt.rgba(1, 1, 1, 0.22) : "transparent" }
            Rectangle { id: fill
                width: parent.width * root.frac
                height: parent.height; radius: height / 2
                border.width: 0
                color: root.whiteFill ? root.fillColor
                       : !Theme.light ? "white" : Theme.accent
                Behavior on width { enabled: !area.pressed
                    && !Theme.reduceMotion
                    SpringAnimation { spring: Theme.springSnap
                    damping: Theme.springDamping; epsilon: 0.1 } } } }
        // Oval white knob riding the fill end, clamped inside the track.
        // Batch72: the CC (whiteFill) knob shadow was forced
        // off, so in Dark the white knob sat on the white
        // ccSliderFill with only its extra height to read by
        // (fill 246 vs knob 255, same study wallpaper) while
        // Light's dark fill outlined it. Same knobShadow
        // recipe as the non-CC slider, sized to the knob.
        Rectangle { width: knob.width; height: knob.height
            radius: height / 2
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: 2
            x: knob.x; color: Theme.knobShadow
            opacity: Theme.knobShadowOpacity }
        Rectangle { id: knob
            width: root.whiteFill ? 22 : 18
            height: root.whiteFill ? 15 : 12; radius: height / 2
            anchors.verticalCenter: parent.verticalCenter
            x: Math.max(0, Math.min(track.width - width,
                track.width * root.frac - width / 2))
            color: "white"
            scale: area.pressed ? 1.14 : 1.0
            Behavior on scale { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springSnap
                damping: Theme.springDamping; epsilon: 0.002 } }
            border.color: root.activeFocus ? Theme.focusRing : Theme.hairline
            border.width: root.activeFocus ? 1 : 1
            GlassEdge { anchors.fill: parent; radius: 10 }
            Behavior on x { enabled: !area.pressed
                && !Theme.reduceMotion
                SpringAnimation { spring: Theme.springSnap
                damping: Theme.springDamping; epsilon: 0.1 } } }
        // Dwell pause filling along the track foot (pointer
        // colour, like ToggleTile/Dock).
        Loader { anchors.fill: parent
            active: root.dwellProgress > 0 && !root.dwellDone
            sourceComponent: Item { Rectangle { height: 2; radius: 1
                color: Theme.focusRing
                y: parent.height - 3
                width: parent.width * root.dwellProgress } } }
    }
    // Hit area reaches 8px above the 30px strip: a drag that
    // starts a few px high (batch3: over the card label row)
    // still grabs the slider instead of click-opening the
    // card detail; preventStealing keeps the drag ours.
    MouseArea { id: area; anchors.fill: parent
        anchors.topMargin: -8; anchors.bottomMargin: -4
        enabled: root.enabled
        hoverEnabled: true
        preventStealing: true
        property real pressX: 0
        function apply(x) {
            var t = (x - track.x) / track.width
            var next = root.clamp(100 * t)
            // Drag ticks fire per pointer pixel; moved() only
            // when the rounded value actually changes, so the
            // caller's debounce timer/backend is not restarted
            // dozens of times inside one percent step.
            var rounded = Math.round(next)
            var changed = rounded !== Math.round(root.shown)
            root.shown = next
            if (changed) root.moved(rounded)
        }
        // A fresh entry (not a drag back inside) re-arms dwell;
        // leaving cancels it, except mid-drag, where the press
        // has already consumed the entry and a cancel would
        // wrongly re-arm it for after the release.
        onEntered: if (!area.pressed) {
                       root.dwellDone = false
                       root.dwellStart(mouseX, mouseY) }
        onExited: if (!area.pressed) root.dwellCancel()
        onPressed: e => { root.dwellConsume()
                          root.forceActiveFocus(); area.pressX = e.x
                          if (e.x >= track.x - 8) apply(e.x) }
        onPositionChanged: e => {
            if (pressed) { if (e.x >= track.x - 8) apply(e.x) }
            else if (Math.abs(e.x - root.dwellX) > 8
                    || Math.abs(e.y - root.dwellY) > 8)
                root.dwellStart(e.x, e.y) }
        onCanceled: root.dwellConsume()
        onReleased: e => {
            // A tap (no drag) on the small glyph is its own action.
            if (root.icon !== "" && e.x < track.x - 8
                    && Math.abs(e.x - area.pressX) < 6)
                root.leadingClicked()
            else
                root.released(Math.round(root.shown)) } }
}
