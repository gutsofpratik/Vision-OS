// NO pragma ComponentBehavior: Bound here (GlassWindow/GlassIcon
// trap): on Qt 6.4 a Loader cannot instantiate ANY bound
// sourceComponent -- "Cannot instantiate bound component outside
// its creation context", item stays null. Under Bound the press-lens GlassSlab
// inside the knob
// silently never existed. Unbound, Loader captures of toggle.*
// work and delegates' required modelData/index still bind.
// Accesses stay id-qualified; the captures are what qmllint calls
// unqualified without Bound, so silence only that check.
// qmllint disable unqualified
import QtQuick
// GlassToggle: canonical control (formerly Team8Toggle, polish8).
// No-bounce spring, interruptible, RM0/RM1, keyboard+focus.
// Batch1092 (Testing1089 F1-F10): named AT switch, flick decay,
// GlassButton key grammar, 1:1 drag, colour follows the knob,
// drag-off cancel, readable disabled state, RTL mirror, geometry
// derived from height, hover + token focus ring.
Rectangle {
    id: toggle
    property bool on: false
    // enabled is Item.enabled: ancestor disable propagates.
    // label is the AT name only (the row title beside the switch
    // is the visual label); callers must forward that title --
    // an unnamed switch is announced as a bare checked state.
    property string label: ""
    property bool reduceMotion: Theme.reduceMotion
    signal toggled(bool value)

    width: Theme.toggleW
    height: Theme.toggleH
    implicitWidth: Theme.toggleW
    implicitHeight: Theme.toggleH
    radius: toggle.height / 2
    // Geometry from the actual height (F9): inset/knob scale with
    // a custom height instead of floating an 18px knob in a tall
    // track; travel clamps at 0 so a narrow width never spills
    // the knob outside. At the shipped 40x24: inset 3, knob 18.
    readonly property real _inset: Math.max(2, Math.round(toggle.height / 8))
    readonly property real _knobRest: Math.max(10,
        toggle.height - 2 * toggle._inset)
    // RTL (F8): _pos stays logical (0 off, 1 on); _phys is where
    // the knob paints, mirrored under an RTL locale like mac.
    readonly property bool _mirrored: LayoutMirroring.enabled
    readonly property real _pos: toggle._spring.value
    readonly property real _phys: toggle._mirrored
        ? 1 - toggle._pos : toggle._pos
    readonly property real _travel: Math.max(0, toggle.width
        - 2 * toggle._inset - knob.width)
    readonly property real _knobHalf: knob.width / 2
    // Short-travel click jitter, derived from travel (F4) -- at
    // 40x24 this is the old 18px VMware-jitter allowance.
    readonly property real _jitter: Math.max(8, toggle._travel + 2)
    property bool _dragging: false
    property bool _dragCancelled: false
    property bool _spaceHeld: false
    readonly property bool _pressed: toggle.enabled
        && ((dragArea.pressedButtons & Qt.LeftButton)
            || toggle._spaceHeld)
    property real _pressX: 0
    property real _lastX: 0
    property real _lastT: 0
    property real _velX: 0    // physical px/s, for flick commit

    // Track colour follows the knob (F5): dragging toward on
    // fills the track progressively, mac switch grammar, instead
    // of staying grey until release. The spring animates _pos,
    // (colour Behavior below is drag-disabled, no double-anim).
    // Disabled keeps a muted accent when on (F7) so state and
    // disabled are both readable; hover lifts the off track /
    // lightens the on track a step (F10).
    function _mix(a, b, t) {
        var k = Math.max(0, Math.min(1, t))
        return Qt.rgba(a.r + (b.r - a.r) * k,
                       a.g + (b.g - a.g) * k,
                       a.b + (b.b - a.b) * k,
                       a.a + (b.a - a.a) * k)
    }
    readonly property color _offColor: dragArea.containsMouse
            && toggle.enabled ? Theme.toggleOffHover : Theme.off
    readonly property color _onColor: dragArea.containsMouse
            && toggle.enabled ? Qt.lighter(Theme.appAccent, 1.12)
                              : Theme.appAccent
    readonly property color _trackColor: !toggle.enabled
        ? (toggle.on ? Theme.toggleDisabledOn : Theme.disabledFill)
        : toggle._mix(toggle._offColor, toggle._onColor, toggle._pos)
    color: toggle._trackColor
    // Fade on state/disable flips; disabled while dragging so
    // the colour tracks the knob 1:1 with no chase lag (F5).
    Behavior on color {
        enabled: !toggle._dragging
        ColorAnimation {
            duration: toggle.reduceMotion
                ? Theme.reduceMotionColorMs : Theme.fadeMs
        }
    }
    border.width: 1
    border.color: Theme.hairline
    opacity: 1
    activeFocusOnTab: toggle.enabled
    // Qt has no Accessible.Switch role; CheckBox + checkable +
    // checked is the closest switch semantics Qt exposes (F1).
    Accessible.role: Accessible.CheckBox
    Accessible.name: toggle.label.length > 0 ? toggle.label
                                              : qsTr("Switch")
    Accessible.checkable: true
    Accessible.checked: toggle.on
    Accessible.focusable: toggle.enabled
    Accessible.onPressAction: if (toggle.enabled) toggle._commit(!toggle.on, 0)
    // Disabling mid-drag/focus: cancel cleanly, never commit,
    // ring off, and drop focus so Tab order does not strand on
    // a dead control (F7).
    onEnabledChanged: if (!toggle.enabled) {
        toggle._dragging = false
        toggle._dragCancelled = false
        toggle._spaceHeld = false
        toggle._velX = 0
        toggle._knobW.setTarget(toggle._knobRest)
        toggle._spring.setTarget(toggle.on ? 1 : 0)
        if (toggle.activeFocus) toggle.focus = false
    }

    property GlassSpring _spring: GlassSpring {
        response: 0.18
        epsilon: 0.002
        reduceMotion: toggle.reduceMotion
    }
    property GlassSpring _knobW: GlassSpring {
        response: 0.12
        epsilon: 0.05
        reduceMotion: toggle.reduceMotion
        value: Theme.toggleKnob
    }

    onOnChanged: {
        if (!toggle._dragging)
            toggle._spring.setTarget(toggle.on ? 1 : 0)
    }
    on_KnobRestChanged: if (!toggle._pressed)
        toggle._knobW.setTarget(toggle._knobRest)
    Component.onCompleted: {
        toggle._spring.jumpTo(toggle.on ? 1 : 0)
        toggle._knobW.jumpTo(toggle._knobRest)
        if (toggle.label.length === 0)
            console.warn("GlassToggle: no label -- forward the "
                + "row title so assistive tech can name the switch")
    }

    // Batch77: same hairline-only white knob as GlassSlider;
    // on the pale off-track in Light it sat flat with no lift
    // (mac switch knobs cast a small underside shadow). Same
    // knobShadow recipe, sized to the knob so the press
    // stretch carries it. Disabled: no shadow.
    Rectangle {
        width: knob.width; height: knob.height; radius: height / 2
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: 2
        x: knob.x; color: Theme.knobShadow
        opacity: toggle.enabled ? Theme.knobShadowOpacity : 0
        Behavior on opacity {
            NumberAnimation {
                duration: toggle.reduceMotion
                    ? Theme.reduceMotionColorMs : Theme.fadeMs
            }
        }
    }
    Rectangle {
        id: knob
        width: Math.min(toggle._knobW.value,
                        Math.max(0, toggle.width - 2 * toggle._inset))
        height: Math.min(toggle._knobRest,
                         Math.max(0, toggle.height - 2 * toggle._inset))
        radius: knob.height / 2
        // Disabled knob is a readable grey step off the track
        // (F7: was disabledCapsule at ~1.1:1, position invisible).
        color: toggle.enabled ? "white" : Theme.toggleDisabledKnob
        Behavior on color {
            ColorAnimation {
                duration: toggle.reduceMotion
                    ? Theme.reduceMotionColorMs : Theme.fadeMs
            }
        }
        border.width: 1
        border.color: Theme.hairline
        anchors.verticalCenter: parent.verticalCenter
        x: toggle._inset + toggle._phys * toggle._travel
        // Tahoe press lens (MacShell GlassSwitch): while held or
        // dragged the knob becomes clear glass refracting the
        // track colour under it (F5: lens on press, not only
        // past the 4px drag threshold; base follows the drag).
        Loader { anchors.fill: parent; active: toggle._pressed
            sourceComponent: GlassSlab { cornerR: knob.height / 2
                baseColor: toggle._trackColor
                thickness: 18; blurPx: 1.5; tint: 0.23; rim: 0.45 } }
    }
    // Focus ring: instant, outside the track, never animated in,
    // sized from the Theme ring tokens (F10).
    Rectangle {
        visible: toggle.activeFocus && toggle.enabled
                 && Theme.keyboardNavigation
        anchors.fill: parent
        anchors.margins: -Theme.focusRingOffset
        radius: toggle.height / 2 + Theme.focusRingOffset
        color: "transparent"
        border.width: Theme.focusRingWidth
        border.color: Theme.focusRing
    }

    // vel is the logical flick velocity in pos/s for the spring;
    // keyboard/AT/click commits pass 0 -- a stale drag velocity
    // must never throw a later keyboard flip (F2).
    function _commit(value, vel) {
        if (!toggle.enabled) return // focus can outlive enabled
        toggle._velX = 0
        // Signal first (state commits frame 1); spring follows when
        // the parent writes `on` back. If the parent declines, the
        // spring returns to the unchanged state — no stuck thumb.
        // The handler may destroy this delegate synchronously
        // (Focus modes list rebuilds on setFocusActive): _spring
        // is then a zombie and setTarget threw TypeError on
        // every Focus toggle (Dec 23 journal). Capture + guard.
        var spring = toggle._spring
        if (value !== toggle.on)
            toggle.toggled(value)
        try {
            if (spring && typeof spring.setTarget === "function")
                spring.setTarget(toggle.on ? 1 : 0, vel || 0)
        } catch (e) { /* delegate destroyed by the handler */ }
    }
    function _cancelDrag() {
        toggle._dragging = false
        toggle._velX = 0
        toggle._knobW.setTarget(toggle._knobRest)
        toggle._spring.setTarget(toggle.on ? 1 : 0)
    }
    // Released well outside the control cancels a real drag
    // (F6, mac drag-off grammar); a small expanded bounds keeps
    // ordinary overshoot committing.
    function _outsideBounds(mx, my) {
        return mx < -12 || mx > toggle.width + 12
            || my < -12 || my > toggle.height + 12
    }

    // preventStealing on every control MouseArea (toggle/slider/
    // button/picker/rows): Settings panes + sidebar are Flickables,
    // and a press with a few px of pointer travel (VMware mouse)
    // was stolen by the Flickable -- the control got onCanceled
    // and the click never fired ("buttons press nahi ho rahe",
    // Dec 20; reproduced: 14px jitter click on a toggle = dead).
    MouseArea {
        id: dragArea
        anchors.fill: parent
        preventStealing: true // Flickable panes must not eat the click/drag
        enabled: toggle.enabled
        hoverEnabled: true
        // Right/middle are swallowed on the control (F6) instead
        // of falling through to the row menu beneath it.
        acceptedButtons: Qt.LeftButton | Qt.RightButton
                         | Qt.MiddleButton
        cursorShape: Qt.ArrowCursor
        onPressed: mouse => {
            if (mouse.button !== Qt.LeftButton) {
                mouse.accepted = true
                return
            }
            Theme.noteMouseFocus()
            if (!toggle.activeFocus) toggle.forceActiveFocus()
            toggle._pressX = mouse.x
            toggle._lastX = mouse.x
            toggle._lastT = Date.now()
            toggle._velX = 0
            toggle._dragging = false
            toggle._dragCancelled = false
            toggle._knobW.setTarget(toggle._knobRest + 4)
        }
        onPositionChanged: mouse => {
            if (!dragArea.pressed || toggle._dragCancelled)
                return
            var now = Date.now()
            if (now > toggle._lastT)
                toggle._velX = (mouse.x - toggle._lastX)
                    * 1000 / (now - toggle._lastT)
            toggle._lastX = mouse.x
            toggle._lastT = now
            if (!toggle._dragging
                    && Math.abs(mouse.x - toggle._pressX) > 4)
                toggle._dragging = true
            if (toggle._dragging && toggle._travel > 0) {
                // 1:1 under the pointer (F4: divide by the real
                // travel, not a hardcoded 18), clamped to track.
                var p = (mouse.x - toggle._inset - toggle._knobHalf)
                        / toggle._travel
                p = Math.max(0, Math.min(1, p))
                toggle._spring.jumpTo(toggle._mirrored ? 1 - p : p)
            }
        }
        onReleased: mouse => {
            if (mouse.button !== Qt.LeftButton)
                return
            toggle._knobW.setTarget(toggle._knobRest)
            if (toggle._dragCancelled) {
                toggle._dragCancelled = false
                toggle._cancelDrag()
            } else if (toggle._dragging
                    && Math.abs(mouse.x - toggle._pressX)
                       < toggle._jitter) {
                // Short travel is a click with pointer jitter
                // (VMware mouse), not a drag: flip like a click.
                // The 4px drag threshold turned jittered clicks
                // into position commits that kept the old state
                // ("toggle press nahi ho raha", Dec 20).
                toggle._dragging = false
                if (dragArea.containsMouse)
                    toggle._commit(!toggle.on, 0)
                else
                    toggle._cancelDrag()
            } else if (toggle._dragging) {
                toggle._dragging = false
                if (toggle._outsideBounds(mouse.x, mouse.y)) {
                    toggle._cancelDrag()
                    return
                }
                // Flick velocity beats position (27-C05), but a
                // velocity older than ~80ms is a pause, not a
                // flick (F2), and its sign is logical under RTL.
                var logicalVel = toggle._mirrored
                    ? -toggle._velX : toggle._velX
                if (Date.now() - toggle._lastT > 80)
                    logicalVel = 0
                var value = Math.abs(logicalVel) > 300
                    ? logicalVel > 0 : toggle._pos > 0.5
                var springVel = toggle._travel > 0
                    ? logicalVel / toggle._travel : 0
                toggle._commit(value, springVel)
            } else if (dragArea.containsMouse) {
                toggle._commit(!toggle.on, 0)
            } else {
                toggle._cancelDrag()
            }
        }
        onCanceled: {
            toggle._dragCancelled = false
            toggle._cancelDrag()
        }
    }
    // Key grammar mirrors GlassButton (F3): Space highlights on
    // press and commits on release, auto-repeat never flip-flops
    // the setting, Return/Enter commit on press, Esc cancels a
    // held Space or a live drag, arrows set off/on directionally
    // (mirrored under RTL), Home/End are off/on.
    onActiveFocusChanged: {
        if (toggle.activeFocus) Theme.noteFocusArrival()
        else if (toggle._spaceHeld) {
            toggle._spaceHeld = false
            toggle._knobW.setTarget(toggle._knobRest)
        }
    }
    Keys.onPressed: event => {
        Theme.noteKeyboard()
        if (!toggle.enabled) return
        if (event.key === Qt.Key_Escape) {
            if (toggle._spaceHeld) {
                toggle._spaceHeld = false
                toggle._knobW.setTarget(toggle._knobRest)
                event.accepted = true
            } else if (toggle._dragging) {
                toggle._dragCancelled = true
                toggle._cancelDrag()
                event.accepted = true
            }
            return
        }
        if (event.isAutoRepeat) {
            if (event.key === Qt.Key_Space
                    || event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter)
                event.accepted = true
            return
        }
        if (event.key === Qt.Key_Space) {
            toggle._spaceHeld = true
            toggle._knobW.setTarget(toggle._knobRest + 4)
            event.accepted = true
        } else if (event.key === Qt.Key_Return
                || event.key === Qt.Key_Enter) {
            toggle._commit(!toggle.on, 0); event.accepted = true
        } else if (event.key === Qt.Key_Left
                || event.key === Qt.Key_Right) {
            var towardOn = (event.key === Qt.Key_Right)
                !== toggle._mirrored
            toggle._commit(towardOn, 0); event.accepted = true
        } else if (event.key === Qt.Key_Up
                || event.key === Qt.Key_End) {
            toggle._commit(true, 0); event.accepted = true
        } else if (event.key === Qt.Key_Down
                || event.key === Qt.Key_Home) {
            toggle._commit(false, 0); event.accepted = true
        }
    }
    Keys.onReleased: event => {
        if (event.key !== Qt.Key_Space || event.isAutoRepeat) return
        if (toggle._spaceHeld && toggle.enabled)
            toggle._commit(!toggle.on, 0)
        toggle._spaceHeld = false
        toggle._knobW.setTarget(toggle._knobRest)
        event.accepted = true
    }
    function stepForTest(dtMs) {
        toggle._spring.stepForTest(dtMs)
        toggle._knobW.stepForTest(dtMs)
    }

}
