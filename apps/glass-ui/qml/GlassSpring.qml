import QtQuick
// Critically-damped spring (no bounce on chrome), interruptible:
// retarget preserves value+velocity (0 px jump). Standalone type so
// qmltypes/qmllint resolve it cross-file.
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
        spring._syncClock()
    }

    function jumpTo(v) {
        spring.value = v
        spring.target = v
        spring.velocity = 0
        if (spring._running) {
            spring._running = false
            spring._syncClock()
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
        // Integrate in locals: writing spring.value/velocity per
        // substep fired every consumer binding up to 8x per frame.
        var v = spring.value, vel = spring.velocity, tgt = spring.target
        var twoZetaOmega = 2 * zeta * omega, omega2 = omega * omega
        for (var i = 0; i < steps; ++i) {
            var accel = -twoZetaOmega * vel - omega2 * (v - tgt)
            vel += accel * h
            v += vel * h
        }
        if (Math.abs(v - tgt) <= spring.epsilon
                && Math.abs(vel) <= spring.epsilon * 8) {
            spring.velocity = 0
            spring.value = tgt   // land pixel-exact
            spring._running = false
            spring._syncClock()
            spring.settled()
        } else {
            spring.velocity = vel
            spring.value = v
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

    // Frame clock exists only while the spring is actually running:
    // every segmented/slider/toggle/chevron carries 1-3 springs, and
    // an idle FrameAnimation per spring was pure object overhead in
    // list-heavy surfaces (Settings). Created on first retarget,
    // destroyed on settle/jump/pause; stepForTest bypasses it.
    property var _clock: null
    onPausedChanged: spring._syncClock()
    function _syncClock() {
        if (spring._running && !spring.paused) {
            if (!spring._clock)
                spring._clock = spring._clockComponent.createObject(spring)
            if (spring._clock)
                spring._clock.running = true
        } else if (spring._clock) {
            const clock = spring._clock
            spring._clock = null
            clock.running = false
            // Deferred: settle can happen inside the clock's own
            // onTriggered, so never delete it mid-handler.
            Qt.callLater(function() { clock.destroy() })
        }
    }
    property Component _clockComponent: Component {
        FrameAnimation {
            id: clock
            onTriggered: spring.step(clock.frameTime)
        }
    }

}
