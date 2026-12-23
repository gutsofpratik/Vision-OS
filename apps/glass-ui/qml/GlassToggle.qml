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
Rectangle {
    id: toggle
    property bool on: false
    // enabled is Item.enabled: ancestor disable propagates.
    property string label: ""
    property bool reduceMotion: Theme.reduceMotion
    signal toggled(bool value)

    width: Theme.toggleW
    height: Theme.toggleH
    implicitWidth: Theme.toggleW
    implicitHeight: Theme.toggleH
    radius: Theme.toggleH / 2
    // Disabled desaturates via tokens, never blanket opacity
    // (0.45 washed the knob/track to ~2:1, video-study 29).
    color: !toggle.enabled ? Theme.disabledFill
         : toggle.on ? Theme.appAccent : Theme.off
    border.width: 1
    border.color: Theme.hairline
    opacity: 1
    activeFocusOnTab: toggle.enabled
    Accessible.role: Accessible.CheckBox
    Accessible.name: toggle.label
    Accessible.checked: toggle.on
    Accessible.focusable: toggle.enabled
    Accessible.onPressAction: if (toggle.enabled) toggle._commit(!toggle.on)
    // Disabling mid-drag/focus: cancel cleanly, never commit, ring off.
    onEnabledChanged: if (!toggle.enabled) {
        toggle._dragging = false
        toggle._knobW.setTarget(Theme.toggleKnob)
        toggle._spring.setTarget(toggle.on ? 1 : 0)
    }

    Behavior on color {
        ColorAnimation {
            duration: toggle.reduceMotion ? Theme.reduceMotionColorMs : Theme.fadeMs
        }
    }

    // Knob travel: inset 3, knob = Theme.toggleKnob (+4 while
    // pressed — the glass stretch). Position is a spring
    // value in [0,1] so drag, flick and click share one retarget path.
    // Bound to the spring (drag jumpTo drives it too): was a JS
    // onValueChanged handler + imperative writes per frame.
    readonly property real _pos: toggle._spring.value
    property bool _dragging: false
    property real _pressX: 0
    property real _lastX: 0
    property real _lastT: 0
    property real _velX: 0    // px/s, for flick commit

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
    // Knob travel cached: x binding re-ran width-6-knobWidth on
    // every spring tick (knob width itself animates on press).
    readonly property real _travel: toggle.width - 6 - knob.width
    readonly property real _knobHalf: knob.width / 2

    onOnChanged: {
        if (!toggle._dragging)
            toggle._spring.setTarget(toggle.on ? 1 : 0)
    }
    Component.onCompleted: {
        toggle._spring.jumpTo(toggle.on ? 1 : 0)
        toggle._knobW.jumpTo(Theme.toggleKnob)
    }

    // Batch77: same hairline-only white knob as GlassSlider;
    // on the pale off-track in Light it sat flat with no lift
    // (mac switch knobs cast a small underside shadow). Same
    // knobShadow recipe, sized to the knob so the press
    // stretch carries it. Disabled: no shadow (ghost capsule).
    Rectangle {
        width: knob.width; height: knob.height; radius: height / 2
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: 2
        x: knob.x; color: Theme.knobShadow
        opacity: toggle.enabled ? Theme.knobShadowOpacity : 0
        // Disabled fade (frontend118): shadow/knob grey out with
        // the track instead of snapping while the track fades
        // (GlassSlider frontend116 precedent, macOS grey fade).
        Behavior on opacity {
            NumberAnimation {
                duration: toggle.reduceMotion
                    ? Theme.reduceMotionColorMs : Theme.fadeMs
            }
        }
    }
    Rectangle {
        id: knob
        width: toggle._knobW.value
        height: Theme.toggleKnob
        radius: knob.height / 2
        color: toggle.enabled ? "white" : Theme.disabledCapsule
        Behavior on color {
            ColorAnimation {
                duration: toggle.reduceMotion
                    ? Theme.reduceMotionColorMs : Theme.fadeMs
            }
        }
        border.width: 1
        border.color: Theme.hairline
        anchors.verticalCenter: parent.verticalCenter
        x: 3 + toggle._pos * toggle._travel
        // Tahoe press lens (MacShell GlassSwitch): while held/dragged
        // the knob becomes clear glass refracting the track colour;
        // resting knob stays solid white as on mac.
        Loader { anchors.fill: parent; active: toggle._dragging
            sourceComponent: GlassSlab { cornerR: knob.height / 2
                baseColor: toggle.on ? Theme.appAccent : Theme.off
                thickness: 18; blurPx: 1.5; tint: 0.23; rim: 0.45 } }
    }
    // Focus ring: instant, outside the track, never animated in.
    // Direct rect, visible-toggled: a Loader per toggle was an
    // extra object in every Settings row, and building the ring
    // on focus added a frame of latency (SidebarItem precedent).
    Rectangle {
        visible: toggle.activeFocus && toggle.enabled
                 && Theme.keyboardNavigation
        anchors.fill: parent
        anchors.margins: -3
        radius: Theme.toggleH / 2 + 3
        color: "transparent"
        border.width: 2
        border.color: Theme.focusRing
    }

    function _commit(value) {
        if (!toggle.enabled) return // focus can outlive enabled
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
                spring.setTarget(toggle.on ? 1 : 0,
                                 toggle._velX / 18)
        } catch (e) { /* delegate destroyed by the handler */ }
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
        cursorShape: Qt.ArrowCursor
        onPressed: mouse => {
            Theme.noteMouseFocus()
            if (!toggle.activeFocus) toggle.forceActiveFocus()
            toggle._pressX = mouse.x
            toggle._lastX = mouse.x
            toggle._lastT = Date.now()
            toggle._velX = 0
            toggle._dragging = false
            toggle._knobW.setTarget(Theme.toggleKnob + 4)
        }
        onPositionChanged: mouse => {
            if (!dragArea.pressed)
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
            if (toggle._dragging) {
                // 1:1 under the pointer, clamped to the track.
                var p = (mouse.x - 3 - toggle._knobHalf) / 18
                p = Math.max(0, Math.min(1, p))
                toggle._spring.jumpTo(p)
            }
        }
        onReleased: mouse => {
            toggle._knobW.setTarget(Theme.toggleKnob)
            if (toggle._dragging
                    && Math.abs(mouse.x - toggle._pressX) < 18) {
                // Short travel is a click with pointer jitter
                // (VMware mouse), not a drag: flip like a click.
                // The 4px drag threshold turned jittered clicks
                // into position commits that kept the old state
                // ("toggle press nahi ho raha", Dec 20).
                toggle._dragging = false
                toggle._velX = 0
                if (dragArea.containsMouse)
                    toggle._commit(!toggle.on)
                else
                    toggle._spring.setTarget(toggle.on ? 1 : 0)
            } else if (toggle._dragging) {
                toggle._dragging = false
                // Flick velocity beats position (27-C05).
                var value = Math.abs(toggle._velX) > 300
                    ? toggle._velX > 0 : toggle._pos > 0.5
                toggle._commit(value)
            } else if (dragArea.containsMouse) {
                toggle._velX = 0
                toggle._commit(!toggle.on)
            } else {
                toggle._spring.setTarget(toggle.on ? 1 : 0)
            }
        }
        onCanceled: {
            toggle._knobW.setTarget(Theme.toggleKnob)
            toggle._dragging = false
            toggle._spring.setTarget(toggle.on ? 1 : 0)
        }
    }
    // One key handler (was two).
    onActiveFocusChanged: if (toggle.activeFocus) Theme.noteFocusArrival()
    Keys.onPressed: event => {
        Theme.noteKeyboard()
        if (!toggle.enabled) return
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return) {
            toggle._commit(!toggle.on); event.accepted = true
        }
    }
    function stepForTest(dtMs) {
        toggle._spring.stepForTest(dtMs)
        toggle._knobW.stepForTest(dtMs)
    }

}
