pragma ComponentBehavior: Bound
import QtQuick
// GlassToggle: canonical control (formerly Team8Toggle, polish8).
// No-bounce spring, interruptible, RM0/RM1, keyboard+focus.
Rectangle {
    id: toggle
    property bool on: false
    // enabled is Item.enabled (no shadow property): a
    // disabled ancestor greys + deactivates this control
    // too; the shadow stayed true inside disabled
    // subtrees and Tab+Space still fired.
    property string label: ""
    property bool reduceMotion: Theme.reduceMotion
    signal toggled(bool value)

    width: Theme.toggleW
    height: Theme.toggleH
    implicitWidth: Theme.toggleW
    implicitHeight: Theme.toggleH
    radius: isFinite(toggle.height)
        ? Math.max(0, toggle.height) / 2 : Theme.toggleH / 2
    // Disabled desaturates to the grey fill (Theme grammar);
    // the old blanket opacity 0.45 washed the accent track and
    // white knob toward the body in both appearances.
    color: !toggle.enabled ? Theme.disabledFill
         : toggle.on ? Theme.accentFill : Theme.off
    border.width: 1
    border.color: Theme.hairline
    activeFocusOnTab: toggle.enabled
    Accessible.role: Accessible.CheckBox
    Accessible.name: toggle.label !== "" ? toggle.label
                                         : qsTr("Toggle")
    Accessible.checked: toggle.on
    Accessible.focusable: toggle.enabled
    Accessible.onPressAction: if (toggle.enabled) {
        toggle._velX = 0 // stale drag flick must not spring it
        toggle._commit(!toggle.on)
    }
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

    // Knob travel: inset 3, knob 20 (24 while pressed — the glass
    // stretch), so x in [3, 44-3-knobWidth]. Position is a spring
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
    readonly property real _travel: isFinite(toggle.width)
        ? Math.max(0, toggle.width - 6 - knob.width) : 0
    // Pointer->position denominator at rest knob width: was the
    // literal 18 (44px track), wrong for any caller-set width.
    readonly property real _travelRest: isFinite(toggle.width)
        ? Math.max(1, toggle.width - 6 - Theme.toggleKnob) : 1
    readonly property real _knobHalf: knob.width / 2
    readonly property bool _focused: toggle.activeFocus && toggle.enabled
                                     && Theme.keyboardFocus
    readonly property real _knobY: (toggle.height - Theme.toggleKnob) / 2

    onOnChanged: {
        if (!toggle._dragging)
            toggle._spring.setTarget(toggle.on ? 1 : 0)
    }
    Component.onCompleted: {
        toggle._spring.jumpTo(toggle.on ? 1 : 0)
        toggle._knobW.jumpTo(Theme.toggleKnob)
    }

    Rectangle {
        id: knob
        width: toggle._knobW.value
        height: Theme.toggleKnob
        radius: Theme.toggleKnob / 2
        color: "white"
        border.width: 1
        // Disabled: muted knob edge (hairline alone let the white
        // knob merge into the light grey disabled track).
        border.color: toggle.enabled ? Theme.hairline : Theme.muted
        y: toggle._knobY
        x: 3 + toggle._pos * toggle._travel
    }
    // Focus ring: instant, outside the track, never animated in.
    // Direct rect, visible-toggled: a Loader per toggle was an
    // extra object in every Settings row, and building the ring
    // on focus added a frame of latency (SidebarItem precedent).
    Rectangle {
        visible: toggle._focused
        x: -Theme.focusRingOffset; y: -Theme.focusRingOffset
        width: toggle.width + Theme.focusRingOffset * 2
        height: toggle.height + Theme.focusRingOffset * 2
        radius: height / 2
        color: "transparent"
        border.width: Theme.focusRingWidth
        border.color: Theme.focusRing
    }

    function _commit(value) {
        if (!toggle.enabled) return // focus can outlive enabled
        // Signal first (state commits frame 1); spring follows when
        // the parent writes `on` back. If the parent declines, the
        // spring returns to the unchanged state — no stuck thumb.
        if (value !== toggle.on)
            toggle.toggled(value)
        toggle._spring.setTarget(toggle.on ? 1 : 0,
                                 toggle._velX / toggle._travelRest)
    }

    MouseArea {
        width: toggle.width; height: toggle.height
        enabled: toggle.enabled
        onPressed: mouse => {
            Theme.keyboardFocus = false
            if (!toggle.activeFocus) toggle.forceActiveFocus()
            toggle._pressX = mouse.x
            toggle._lastX = mouse.x
            toggle._lastT = Date.now()
            toggle._velX = 0
            toggle._dragging = false
            // Stretch is knob+4, not the literal 24: a token
            // change left the press stretch behind.
            toggle._knobW.setTarget(Theme.toggleKnob + 4)
        }
        onPositionChanged: mouse => {
            if (!pressed)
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
                var p = (mouse.x - 3 - toggle._knobHalf)
                      / toggle._travelRest
                p = Math.max(0, Math.min(1, p))
                toggle._spring.jumpTo(p)
            }
        }
        onReleased: mouse => {
            toggle._knobW.setTarget(Theme.toggleKnob)
            if (toggle._dragging) {
                toggle._dragging = false
                // Held still before release: the last move's
                // velocity is stale and must not read as a flick.
                if (Date.now() - toggle._lastT > 80)
                    toggle._velX = 0
                // Flick velocity beats position (27-C05).
                var value = Math.abs(toggle._velX) > 300
                    ? toggle._velX > 0 : toggle._pos > 0.5
                toggle._commit(value)
            } else if (containsMouse) {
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
    Keys.onPressed: event => {
        Theme.keyboardFocus = true
        if (!toggle.enabled || event.isAutoRepeat) return
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                || event.key === Qt.Key_Enter) {
            toggle._velX = 0
            toggle._commit(!toggle.on); event.accepted = true
        }
    }
    function stepForTest(dtMs) {
        toggle._spring.stepForTest(dtMs)
        toggle._knobW.stepForTest(dtMs)
    }

}
