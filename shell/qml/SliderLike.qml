import QtQuick
import QtQuick.Window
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
// Batch662 (testing659 F1-F12): effective-visibility gating, Esc /
// cancel reverts a drag (cancelled signal), glyph/gap presses inert
// with knob grab offset, FKA-only click focus + whole-slider ring,
// modifier-gated keys, wheel step, AT focusable/state, leading
// action on Return/Space/AT, RTL mirroring, narrow/RM guards.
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
    // Batch662 F9: edit mode is its own AT state, distinct
    // from a dead backend; callers pass it alongside enabled.
    property bool editing: false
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
    // Batch662 F2: drag cancelled (Esc / MouseArea cancel);
    // argument is the pre-drag value to restore. Callers stop
    // their debounce timer and re-commit it, undoing any
    // mid-drag debounce that already landed.
    signal cancelled(int v)
    signal leadingClicked()
    // Batch662 F12: floor so glyphs + a usable track always
    // fit; call sites stretch to card width as before.
    implicitWidth: 180
    implicitHeight: 30
    height: 30
    opacity: root.unavailable ? Theme.menuDisabledOpacity : 1.0
    // Batch662 F11: RTL locales mirror glyphs/track/fill/knob
    // and Left/Right. Explicit x math, not LayoutMirroring:
    // knob/fill/dwell are x-positioned, which mirroring does
    // not flip, and mixing both would double-flip anchors.
    readonly property bool rtl:
        Qt.application.layoutDirection === Qt.RightToLeft
    // Batch662 F2/F6: CC Escape shortcut yields while pressed.
    readonly property bool pressed: area.pressed
    onValueChanged: if (!area.pressed) root.shown = root.clamp(root.value)
    Component.onCompleted: root.shown = root.clamp(root.value)
    // NaN guard: a corrupt backend value poisoned shown/frac
    // (Math.min/max pass NaN through) and the knob vanished.
    function clamp(v) {
        return isFinite(v) ? Math.max(0, Math.min(100, v)) : 0 }
    // Fill width and knob x both derived this per drag tick.
    readonly property real frac: root.unavailable
        ? 0 : root.shown / 100
    // Batch662 F1: ancestors hide (CC view switch, card
    // isShown, window close) without flipping this item's
    // own visible or clearing activeFocus, so a hidden
    // slider kept stepping on arrows and an armed dwell
    // could finish with the panel gone. Walk the parent
    // chain + window; every commit path gates on this.
    function effectivelyVisible() {
        var p = root
        while (p) {
            if (p.visible === false) return false
            p = p.parent
        }
        var w = root.Window.window
        return !w || w.visible
    }
    // Batch662 F1: surface going away (CC view/hide) cancels
    // dwell and drops focus so keys land on the live surface.
    function cancelInteraction() {
        root.dwellCancel()
        if (root.activeFocus) root.focus = false
    }
    Accessible.role: Accessible.Slider
    // Batch662 F12: empty label was a nameless AT slider.
    Accessible.name: root.label !== "" ? root.label : "Slider"
    Accessible.focusable: root.enabled && !root.unavailable
    // The value an assistive tool announces; an unavailable
    // backend says so instead of reading its parked 0% as real.
    // Batch662 F9: edit-mode / disabled state is announced
    // too, never a plain percent AT then cannot change.
    Accessible.description: root.unavailable
        ? "No value"
        : Math.round(root.shown) + " percent"
          + (root.editing ? ", editing"
             : !root.enabled ? ", unavailable" : "")
    Accessible.onIncreaseAction: root.step(5)
    Accessible.onDecreaseAction: root.step(-5)
    // Batch662 F10: leading action (mute) reachable by AT,
    // not pointer/dwell only.
    Accessible.onPressAction: if (root.enabled && !root.unavailable
            && root.icon !== "" && root.effectivelyVisible())
        root.leadingClicked()
    // Full Keyboard Access / Keyboard navigation (Theme, live).
    // macOS slider grammar: arrows step 5, Option+arrow is the
    // fine 1-point step, PageUp/PageDown jump 25, Home/End are
    // the ends of the track.
    activeFocusOnTab: root.enabled && !root.unavailable
                      && Theme.keyboardNavigation
    // Batch662 F7: only plain / Option-fine arrows act;
    // Ctrl/Cmd/Shift arrows pass through to space/selection/
    // navigation shortcuts instead of changing the value.
    function plainOrAlt(event) {
        return event.modifiers === Qt.NoModifier
            || event.modifiers === Qt.AltModifier
    }
    // Batch662 F11: Left increases in RTL (mirrored track).
    Keys.onLeftPressed: event => {
        if (!root.plainOrAlt(event)) return
        root.step((event.modifiers & Qt.AltModifier ? 1 : 5)
                  * (root.rtl ? 1 : -1))
        event.accepted = true }
    Keys.onRightPressed: event => {
        if (!root.plainOrAlt(event)) return
        root.step((event.modifiers & Qt.AltModifier ? 1 : 5)
                  * (root.rtl ? -1 : 1))
        event.accepted = true }
    Keys.onDownPressed: event => {
        if (!root.plainOrAlt(event)) return
        root.step(event.modifiers & Qt.AltModifier ? -1 : -5)
        event.accepted = true }
    Keys.onUpPressed: event => {
        if (!root.plainOrAlt(event)) return
        root.step(event.modifiers & Qt.AltModifier ? 1 : 5)
        event.accepted = true }
    // Batch662 F10: Return/Space fire the leading action
    // (mute) from the focused slider; plain keys only, no
    // auto-repeat re-toggle.
    function leadingKey(event) {
        if (event.modifiers !== Qt.NoModifier || event.isAutoRepeat
                || root.icon === "" || !root.enabled
                || root.unavailable || !root.effectivelyVisible())
            return
        root.leadingClicked()
        event.accepted = true
    }
    Keys.onReturnPressed: event => root.leadingKey(event)
    Keys.onEnterPressed: event => root.leadingKey(event)
    Keys.onSpacePressed: event => root.leadingKey(event)
    // Batch662 F2: Esc mid-drag cancels and restores the
    // pre-drag value (macOS); CC's Escape shortcut also
    // routes here while pressed, focused or not.
    Keys.onEscapePressed: event => {
        if (area.pressed) {
            root.cancelDrag()
            event.accepted = true } }
    // No Keys.onPageUp/PageDown/Home/EndPressed handlers in
    // QtQuick (6.4 offscreen-smoke Qt verified): any one made
    // the whole shell fail to load. Generic handler for
    // those four keys only, everything else falls through.
    // Batch662 F7: plain keys only, modified ones pass.
    Keys.onPressed: event => {
        if (event.modifiers !== Qt.NoModifier) return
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
        // Batch662 F1/F9: unavailable and hidden-ancestor
        // sliders never commit, whatever path called in.
        if (!root.enabled || root.unavailable
                || !root.effectivelyVisible()) return
        var next = root.clamp(v)
        // Already at the end: no moved/released, so holding an
        // arrow at 100% does not re-run the backend CLI (and
        // replay the volume earcon) on every repeat.
        if (Math.round(next) === Math.round(root.shown)) return
        root.shown = next
        root.moved(Math.round(root.shown))
        root.released(Math.round(root.shown))
        // Batch662 F3: resync from the bound backend value
        // after commit (brightness floors at 5, so a 0 commit
        // must not keep reading 0%; a failed commit already
        // reverted through the caller).
        root.shown = root.clamp(root.value)
    }
    // Batch662 F5/F11: pointer zones. The track is the only
    // value zone; the leading glyph zone is its tap/dwell
    // action; the far glyph and the gaps are inert (pressing
    // the large sun/speaker slammed to 100, the gap to 0).
    function inTrack(x) {
        return x >= track.x && x <= track.x + track.width }
    function inLeadingZone(x) {
        return root.icon !== ""
            && (root.rtl ? x > track.x + track.width + 8
                         : x < track.x - 8) }
    function valueFromX(x) {
        // Batch662 F12: narrow roots made track.width <= 0
        // and apply divided by it; park at shown instead.
        if (track.width <= 0) return root.shown
        var t = (x - track.x) / track.width
        if (root.rtl) t = 1 - t
        return root.clamp(100 * t)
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
                    || root.unavailable || !root.visible
                    || !root.effectivelyVisible()
                    || area.pressed) return
            // Pointer position at the finish, not the entry
            // anchor: a <=8px nudge during the pause is the
            // user fine-placing the value. Batch662 F5: only
            // the leading zone and the track itself act; a
            // rest on the far glyph/gap does nothing.
            if (root.inLeadingZone(area.mouseX))
                root.leadingClicked()
            else if (root.inTrack(area.mouseX))
                root.setTo(root.valueFromX(area.mouseX)) } }
    function dwellStart(x, y) {
        if (area.pressed) return
        root.dwellX = x; root.dwellY = y
        // Batch662 F5: never arm over inert zones.
        if (Theme.dwellControl && root.enabled && !root.unavailable
                && !root.dwellDone
                && (root.inTrack(x) || root.inLeadingZone(x)))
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
    // Batch662 F2: cancel an in-flight drag (Esc / cancel):
    // knob back to the pre-drag value, caller told to stop
    // its debounce and restore the backend. The physical
    // release that follows is swallowed (dragCancelled).
    property real pressStartValue: 50
    property bool dragCancelled: false
    function cancelDrag() {
        if (!area.pressed || root.dragCancelled) return
        root.dragCancelled = true
        root.dwellConsume()
        root.shown = root.pressStartValue
        root.cancelled(Math.round(root.pressStartValue))
    }
    onEnabledChanged: if (!root.enabled) root.cancelInteraction()
    onUnavailableChanged: if (root.unavailable)
        root.cancelInteraction()
    onVisibleChanged: if (!root.visible) root.cancelInteraction()
    GlassUI.GlassIcon { id: smallIcon; visible: root.icon !== ""
        name: root.icon
        width: 15; height: 15
        x: root.rtl ? parent.width - width : 0
        anchors.verticalCenter: parent.verticalCenter
        color: root.ink; haloColor: root.haloColor }
    GlassUI.GlassIcon { visible: root.iconRight !== ""
        name: root.iconRight
        width: 21; height: 21
        x: root.rtl ? 0 : parent.width - width
        anchors.verticalCenter: parent.verticalCenter
        color: root.ink; haloColor: root.haloColor }
    Item { id: track
        anchors.left: parent.left
        // Batch662 F11: leading margin (26) follows the
        // leading glyph to the right in RTL, far margin (32)
        // to the left.
        anchors.leftMargin: root.rtl
            ? (root.iconRight !== "" ? 32 : 14)
            : (root.icon !== "" ? 26 : 14)
        anchors.right: parent.right
        anchors.rightMargin: root.rtl
            ? (root.icon !== "" ? 26 : 14)
            : (root.iconRight !== "" ? 32 : 14)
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
            // Batch662 F12: fill/track tokens always (the
            // non-whiteFill branch ignored Tinted/RT/IC and
            // the caller's tokens; it was dead at every call
            // site). whiteFill now only picks rail height +
            // the dark top highlight. Tokens follow the milky
            // rule via ccSlider* (dark on light-clear/milky,
            // pale/white on dark glass).
            color: root.trackColor
            Rectangle { anchors.left: parent.left
                anchors.right: parent.right; anchors.top: parent.top
                height: 1; radius: 1
                color: root.whiteFill && !Theme.light
                       ? Qt.rgba(1, 1, 1, 0.22) : "transparent" }
            Rectangle { id: fill
                x: root.rtl ? parent.width - width : 0
                width: Math.max(0, parent.width) * root.frac
                height: parent.height; radius: height / 2
                border.width: 0
                color: root.fillColor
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
            // Batch662 F11/F12: mirrored in RTL, clamp range
            // never inverts on a narrow track.
            readonly property real pos: Math.max(0, Math.min(
                Math.max(0, track.width - width),
                track.width * root.frac - width / 2))
            x: root.rtl ? Math.max(0, track.width - width) - pos
                        : pos
            color: "white"
            // Batch662 F12: no scale jump under Reduce
            // Motion; the pressed shade below carries it.
            scale: area.pressed && !Theme.reduceMotion ? 1.14 : 1.0
            Behavior on scale { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springSnap
                damping: Theme.springDamping; epsilon: 0.002 } }
            border.color: Theme.hairline
            border.width: 1
            Rectangle { anchors.fill: parent; radius: height / 2
                visible: area.pressed
                color: Theme.pressedShade }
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
                width: parent.width * root.dwellProgress
                x: root.rtl ? parent.width - width : 0 } } }
    }
    // Batch662 F6: focus ring outlines the whole slider
    // (macOS FKA grammar), 2px / IC 3px -- was a 1px dead
    // ternary on the white knob only, near-invisible on the
    // white fill over the study wallpaper. Focus only
    // arrives via Tab (FKA) or AT now, so showing it
    // whenever active is right; mouse clicks do not focus
    // with FKA off (see onPressed).
    Rectangle { anchors.fill: parent; anchors.margins: -3
        visible: root.activeFocus && root.enabled
                 && !root.unavailable
        radius: 18; color: "transparent"
        border.width: Theme.increaseContrast ? 3 : 2
        border.color: Theme.focusRing }
    // Hit area reaches 8px above the 30px strip: a drag that
    // starts a few px high (batch3: over the card label row)
    // still grabs the slider instead of click-opening the
    // card detail; preventStealing keeps the drag ours.
    MouseArea { id: area; anchors.fill: parent
        anchors.topMargin: -8; anchors.bottomMargin: -4
        // Batch662 F9: unavailable alone gates input too,
        // not only enabled=false from the caller.
        enabled: root.enabled && !root.unavailable
        hoverEnabled: true
        preventStealing: true
        property real pressX: 0
        property real pressY: 0
        property real grabOffset: 0
        property bool dragActive: false
        property bool movedFired: false
        property real wheelAccum: 0
        function apply(x) {
            var next = root.valueFromX(x)
            // Drag ticks fire per pointer pixel; moved() only
            // when the rounded value actually changes, so the
            // caller's debounce timer/backend is not restarted
            // dozens of times inside one percent step.
            var rounded = Math.round(next)
            var changed = rounded !== Math.round(root.shown)
            root.shown = next
            if (changed) {
                area.movedFired = true
                root.moved(rounded) }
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
                          root.dragCancelled = false
                          root.pressStartValue = root.shown
                          area.pressX = e.x; area.pressY = e.y
                          area.movedFired = false
                          area.dragActive = false
                          area.grabOffset = 0
                          // Batch662 F6: mouse click arms
                          // arrows/ring only under FKA.
                          if (Theme.keyboardNavigation)
                              root.forceActiveFocus()
                          // Batch662 F5: only a press inside
                          // the track sets the value; glyph/
                          // gap presses are inert until the
                          // drag reaches the track. A press on
                          // the knob keeps its grab offset (no
                          // centre snap).
                          if (root.inTrack(e.x)) {
                              area.dragActive = true
                              var centre = track.x + knob.x
                                           + knob.width / 2
                              if (Math.abs(e.x - centre)
                                      <= knob.width / 2)
                                  area.grabOffset = e.x - centre
                              apply(e.x - area.grabOffset) } }
        onPositionChanged: e => {
            if (pressed) {
                if (root.dragCancelled) return
                // Dragging in from a glyph/gap activates on
                // reaching the track; once active, dragging
                // off either end clamps (mac-like).
                if (!area.dragActive && root.inTrack(e.x))
                    area.dragActive = true
                if (area.dragActive)
                    apply(e.x - area.grabOffset) }
            else if (Math.abs(e.x - root.dwellX) > 8
                    || Math.abs(e.y - root.dwellY) > 8)
                root.dwellStart(e.x, e.y) }
        // Batch662 F8: scroll over the slider adjusts it
        // (macOS CC), accumulating trackpad deltas so one
        // notch (120) is one 5-point step through the same
        // moved+released commit + earcon as a key step.
        onWheel: wheel => {
            if (!root.enabled || root.unavailable
                    || !root.effectivelyVisible()) return
            root.dwellConsume()
            var d = wheel.angleDelta.y !== 0
                    ? wheel.angleDelta.y : wheel.angleDelta.x
            area.wheelAccum += d
            var steps = Math.trunc(area.wheelAccum / 120)
            if (steps !== 0) {
                area.wheelAccum -= steps * 120
                root.step(steps * 5) }
            wheel.accepted = true }
        // Batch662 F2: cancel reverts, never commits.
        onCanceled: root.cancelDrag()
        onReleased: e => {
            if (root.dragCancelled) {
                root.dragCancelled = false
                return }
            // A tap (no drag) on the small glyph is its own
            // action. Batch662 F10: both axes, and the press
            // must have started in the leading zone.
            if (root.inLeadingZone(e.x)
                    && root.inLeadingZone(area.pressX)
                    && Math.abs(e.x - area.pressX) < 6
                    && Math.abs(e.y - area.pressY) < 6)
                root.leadingClicked()
            else if (area.dragActive) {
                // Batch662 F10: unchanged since press and no
                // moved fired (double-click / click at the
                // current value) does not re-run the backend
                // or replay the earcon.
                if (area.movedFired
                        || Math.round(root.shown)
                           !== Math.round(root.pressStartValue))
                    root.released(Math.round(root.shown))
                // Batch662 F3: resync from backend (floor /
                // failed-commit revert) either way.
                root.shown = root.clamp(root.value) } } }
}
