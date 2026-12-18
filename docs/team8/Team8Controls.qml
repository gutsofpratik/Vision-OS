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
