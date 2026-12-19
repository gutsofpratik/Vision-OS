import QtQuick
// Critically-damped spring (no bounce on chrome), interruptible:
// retarget preserves value+velocity (0 px jump). Extracted from
// Team8Motion.SpringValue so qmltypes/qmllint resolve it cross-file.
QtObject {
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
    // Cached per-frame constants (were recomputed every frame).
    readonly property real _omega: 2 * Math.PI / Math.max(0.03, spring.response)
    readonly property real _zeta: spring.allowOvershoot
        ? Math.max(0.2, spring.dampingRatio)
        : Math.max(1.0, spring.dampingRatio)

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
        var omega = spring._omega
        var zeta = spring._zeta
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
