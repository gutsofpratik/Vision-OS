import QtQuick
import GlassUI

// Team 8 controls — drop-in smooth replacements for GlassToggle /
// GlassSlider / GlassSegmented (same property + signal names, so a
// pane swaps the type name and nothing else). Lives in iso/docs/team8/
// until the coordinator registers it in glass-ui (see Team8Motion.qml
// header + DESIGN_ALIGNMENT_ALL.md §9 for exact wiring).
//
// Smoothness contract (deep-parts/27 §2, rows C04/C05/C08-C12):
//   * State commits on frame 1 (signal emitted immediately); the thumb
//     / pill spring is a cosmetic tail that retargets mid-flight with
//     0 px jump — rapid toggling/tabbing never queues, never sticks.
//   * Springs are SpringValue: critically damped, no bounce.
//   * Dragging tracks the pointer 1:1 (no smoothing lag); release
//     commits by position (>50%) OR flick velocity (flick wins, C05).
//   * Reduce Motion: commit + final geometry instantly (RM0); track /
//     label colour still fades 80 ms so the change is perceivable.
//   * Keyboard: Tab focus with an instant accent ring (never animated
//     in, 27-C02), Space/Return toggle, arrows step slider/segmented.
//   * Geometry is on the alignment grid (DESIGN_ALIGNMENT_ALL.md §2):
//     toggle 44x26 knob 20 inset 3; slider thumb 20 track 6, thumb
//     centre inset 10 so it never overflows the row edge; segmented
//     32 high, pill inset 4, equal-width segments by default so label
//     weight changes cannot shift neighbours.
//
// Usage:  Team8Controls.Team8Toggle { on: x; onToggled: v => x = v }
//         Team8Controls.Team8Slider { value: v; onMoved: nv => v = nv }
//         Team8Controls.Team8Segmented { options: [...]; value: v;
//                                        onChanged: nv => v = nv }
Item {
    id: controlsRoot
    width: 0
    height: 0
    visible: false

    // SpringValue is duplicated verbatim from Team8Motion.qml so this
    // file is self-contained and qmllint-clean before registration
    // (qmllint cannot see another file's inline components without
    // generated qmltypes). COORDINATOR: on registering both files in
    // glass-ui, delete this copy and rename SpringValue ->
    // Team8Motion.SpringValue in this file (8 sites).
    component SpringValue: QtObject {
        id: spring
        property real value: 0
        property real target: 0
        property real velocity: 0       // units per second
        property real response: 0.24    // R, seconds (~99% settle)
        // Chrome is no-bounce: damping is clamped to >= 1 unless a
        // data surface (gauge/chart, 27 needle) opts in explicitly.
        property real dampingRatio: 1.0
        property bool allowOvershoot: false
        property real epsilon: 0.05     // settle distance, in value units
        property bool reduceMotion: Theme.reduceMotion
        property bool paused: false   // QA/screenshot freeze; stepForTest still advances
        readonly property bool running: spring._running
        property bool _running: false
        signal settled()

        function setTarget(newTarget, initialVelocity) {
            if (spring.reduceMotion) {
                spring.jumpTo(newTarget)
                return
            }
            spring.target = newTarget
            if (initialVelocity !== undefined)
                spring.velocity = initialVelocity
            if (Math.abs(spring.value - spring.target) <= spring.epsilon
                    && Math.abs(spring.velocity) <= spring.epsilon * 8) {
                spring.jumpTo(newTarget)
                return
            }
            spring._running = true
        }

        function jumpTo(v) {
            spring.value = v
            spring.target = v
            spring.velocity = 0
            if (spring._running) {
                spring._running = false
                spring.settled()
            }
        }

        // Advance by dt seconds. Semi-implicit Euler, substeps <= 4 ms
        // (stable for the fastest token, micro R=0.12 -> omega=52).
        // dt is clamped to 33 ms: a hitched frame slows motion slightly
        // instead of exploding or teleporting (27-X07 spiral guard).
        function step(dt) {
            if (!spring._running)
                return
            var total = Math.min(dt, 0.033)
            var omega = 2 * Math.PI / Math.max(0.03, spring.response)
            var zeta = spring.allowOvershoot
                ? Math.max(0.2, spring.dampingRatio)
                : Math.max(1.0, spring.dampingRatio)
            var steps = Math.max(1, Math.ceil(total / 0.004))
            var h = total / steps
            for (var i = 0; i < steps; ++i) {
                var accel = -2 * zeta * omega * spring.velocity
                    - omega * omega * (spring.value - spring.target)
                spring.velocity += accel * h
                spring.value += spring.velocity * h
            }
            if (Math.abs(spring.value - spring.target) <= spring.epsilon
                    && Math.abs(spring.velocity) <= spring.epsilon * 8) {
                spring.value = spring.target   // land pixel-exact
                spring.velocity = 0
                spring._running = false
                spring.settled()
            }
        }

        // QA: advance dtMs total in frame-sized slices (step() clamps
        // a single dt to 33 ms as a spiral guard).
        function stepForTest(dtMs) {
            var remaining = dtMs
            while (remaining > 0) {
                var slice = Math.min(16, remaining)
                spring.step(slice / 1000)
                remaining -= slice
            }
        }

        property FrameAnimation _clock: FrameAnimation {
            running: spring._running && !spring.paused
            onTriggered: spring.step(frameTime)
        }
    }

    // =====================================================================
    // Team8Toggle — 27-C04 click + 27-C05 drag/flick.
    // =====================================================================
    component Team8Toggle: Rectangle {
        id: toggle
        property bool on: false
        property bool enabled: true
        property string label: ""
        property bool reduceMotion: Theme.reduceMotion
        signal toggled(bool value)

        width: 44
        height: 26
        radius: 13
        color: toggle.on ? Theme.accent : Theme.off
        border.width: 1
        border.color: Theme.hairline
        opacity: toggle.enabled ? 1 : 0.45
        activeFocusOnTab: toggle.enabled
        Accessible.role: Accessible.CheckBox
        Accessible.name: toggle.label
        Accessible.checked: toggle.on

        Behavior on color {
            ColorAnimation {
                duration: toggle.reduceMotion ? 80 : 140
            }
        }
        Behavior on opacity {
            NumberAnimation { duration: 120 }
        }

        // Knob travel: inset 3, knob 20 (24 while pressed — the glass
        // stretch), so x in [3, 44-3-knobWidth]. Position is a spring
        // value in [0,1] so drag, flick and click share one retarget path.
        property real _pos: toggle.on ? 1 : 0
        property bool _dragging: false
        property real _pressX: 0
        property real _lastX: 0
        property real _lastT: 0
        property real _velX: 0    // px/s, for flick commit

        property SpringValue _spring: SpringValue {
            response: 0.18
            epsilon: 0.002
            reduceMotion: toggle.reduceMotion
            onValueChanged: toggle._pos = value
        }
        property SpringValue _knobW: SpringValue {
            response: 0.12
            epsilon: 0.05
            reduceMotion: toggle.reduceMotion
            onValueChanged: knob.width = value
        }

        onOnChanged: {
            if (!toggle._dragging)
                toggle._spring.setTarget(toggle.on ? 1 : 0)
        }
        Component.onCompleted: {
            toggle._spring.jumpTo(toggle.on ? 1 : 0)
            toggle._pos = toggle.on ? 1 : 0
            toggle._knobW.jumpTo(20)
        }

        Rectangle {
            id: knob
            width: 20
            height: 20
            radius: height / 2
            color: "white"
            border.width: 1
            border.color: Theme.hairline
            anchors.verticalCenter: parent.verticalCenter
            x: 3 + toggle._pos * (toggle.width - 6 - width)
        }
        // Focus ring: instant, outside the track, never animated in.
        Rectangle {
            anchors.fill: parent
            anchors.margins: -3
            radius: 16
            color: "transparent"
            border.width: 2
            border.color: Theme.accent
            visible: toggle.activeFocus
        }

        function _commit(value) {
            // Signal first (state commits frame 1); spring follows when
            // the parent writes `on` back. If the parent declines, the
            // spring returns to the unchanged state — no stuck thumb.
            if (value !== toggle.on)
                toggle.toggled(value)
            toggle._spring.setTarget(toggle.on ? 1 : 0,
                                     toggle._velX / 18)
        }

        MouseArea {
            anchors.fill: parent
            enabled: toggle.enabled
            onPressed: mouse => {
                toggle.forceActiveFocus()
                toggle._pressX = mouse.x
                toggle._lastX = mouse.x
                toggle._lastT = Date.now()
                toggle._velX = 0
                toggle._dragging = false
                toggle._knobW.setTarget(24)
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
                    var p = (mouse.x - 3 - knob.width / 2) / 18
                    p = Math.max(0, Math.min(1, p))
                    toggle._spring.jumpTo(p)
                    toggle._pos = p
                }
            }
            onReleased: mouse => {
                toggle._knobW.setTarget(20)
                if (toggle._dragging) {
                    toggle._dragging = false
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
                toggle._knobW.setTarget(20)
                toggle._dragging = false
                toggle._spring.setTarget(toggle.on ? 1 : 0)
            }
        }
        Keys.onSpacePressed: if (toggle.enabled) toggle._commit(!toggle.on)
        Keys.onReturnPressed: if (toggle.enabled) toggle._commit(!toggle.on)
        function stepForTest(dtMs) {
            toggle._spring.stepForTest(dtMs)
            toggle._knobW.stepForTest(dtMs)
        }
    }

    // =====================================================================
    // Team8Slider — 27-C10 drag, C11 detents, C12 keyboard.
    // Thumb centre range is inset by the thumb radius (10 px), so the
    // thumb is flush with the control edge at min/max instead of
    // overflowing into the row padding (GlassSlider overflows by 10).
    // =====================================================================
    component Team8Slider: Item {
        id: slider
        property real from: 0
        property real to: 1
        property real value: 0.5
        property real step: 0           // 0 = (to-from)/20 for keys/wheel
        property var detents: []        // values with magnetic snap (C11)
        property bool showBubble: true
        property string suffix: "%"
        property int decimals: 0
        property bool enabled: true
        property string label: ""
        property bool reduceMotion: Theme.reduceMotion
        signal moved(real value)

        implicitWidth: 220
        implicitHeight: 28
        opacity: slider.enabled ? 1 : 0.45
        activeFocusOnTab: slider.enabled
        Accessible.role: Accessible.Slider
        Accessible.name: slider.label

        readonly property real _range: slider.to - slider.from
        readonly property real _step: slider.step > 0 ? slider.step
            : slider._range / 20
        // Displayed value: exact while dragging; spring tail for
        // keyboard/wheel/programmatic changes (90 ms, 27-C12).
        property real _display: slider.value
        property bool _dragging: false
        property real _detentHeld: NaN

        property SpringValue _spring: SpringValue {
            response: 0.09
            epsilon: 0.0005
            reduceMotion: slider.reduceMotion
            onValueChanged: slider._display = value
        }
        property SpringValue _thumbScale: SpringValue {
            response: 0.12
            epsilon: 0.002
            reduceMotion: slider.reduceMotion
            onValueChanged: thumb.scale = value
        }
        property SpringValue _bubbleO: SpringValue {
            response: 0.10
            epsilon: 0.002
            reduceMotion: false
            onValueChanged: bubble.opacity = value
        }

        function _frac(v) {
            return slider._range === 0 ? 0
                : Math.max(0, Math.min(1, (v - slider.from) / slider._range))
        }
        function _thumbX(v) {
            return 10 + slider._frac(v) * (slider.width - 20)
        }
        function _format(v) {
            var shown = slider.suffix === "%" && slider._range <= 1
                ? v * 100 : v
            return shown.toFixed(slider.decimals) + slider.suffix
        }
        function _setValue(v, fromDrag) {
            v = Math.max(slider.from, Math.min(slider.to, v))
            if (v !== slider.value) {
                slider.value = v
                slider.moved(v)       // commits same frame as input
            }
            if (fromDrag || slider.reduceMotion) {
                slider._spring.jumpTo(v)
                slider._display = v
            } else {
                slider._spring.setTarget(v)
            }
        }
        onValueChanged: {
            if (!slider._dragging
                    && Math.abs(slider._spring.target - slider.value) > 1e-9)
                slider._spring.setTarget(slider.value)
        }
