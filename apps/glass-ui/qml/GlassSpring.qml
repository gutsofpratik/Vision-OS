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
    // Settle thresholds + branch choice cached: step() runs per
    // frame per spring and recomputed epsilon*8 / |zeta-1| each time.
    readonly property real _epsVel: spring.epsilon * 8
    readonly property bool _critical: Math.abs(_zeta - 1) < 1e-6
    readonly property real _zw: _zeta * _omega
    // Branch constants only compute their sqrt in the branch that
    // uses them: critical chrome springs (the common case) paid
    // both sqrts on every response/damping change.
    readonly property real _wd: _zeta < 1
        ? _omega * Math.sqrt(1 - _zeta * _zeta) : 0
    // Over-damped roots cached like _zw/_wd: step() recomputed the
    // discriminant + both roots on every frame of the branch.
    readonly property real _disc: _zeta > 1
        ? Math.sqrt(_zeta * _zeta - 1) : 0
    readonly property real _r1: -_omega * (_zeta - _disc)
    readonly property real _r2: -_omega * (_zeta + _disc)

    function setTarget(newTarget, initialVelocity) {
        // Software/VM: a spring is a FrameAnimation driving
        // full-window software repaints per frame; settle
        // instantly like Reduce Motion (gen746 app paint).
        if (spring.reduceMotion || Theme.softwareGlass) {
            spring.jumpTo(newTarget)
            return
        }
        // Settled check before writing target/velocity: a retarget
        // onto the current value used to notify target bindings,
        // then jumpTo notified them again with the same value.
        var vel = initialVelocity !== undefined
                ? initialVelocity : spring.velocity
        if (Math.abs(spring.value - newTarget) <= spring.epsilon
                && Math.abs(vel) <= spring._epsVel) {
            spring.jumpTo(newTarget)
            return
        }
        spring.target = newTarget
        if (initialVelocity !== undefined)
            spring.velocity = initialVelocity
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

    // Advance by dt seconds with the EXACT analytic solution of
    // the damped oscillator (was semi-implicit Euler in <=4 ms
    // substeps: up to 9 iterations + trig-free but repeated accel
    // math per spring per frame, and frame-rate-dependent error).
    // Analytic = one evaluation, exact at any dt, identical motion
    // at 60/120/185 Hz. dt clamped to 100 ms: a longer hitch lands
    // near-settled instead of teleporting past the target state.
    function step(dt) {
        if (!spring._running)
            return
        var t = Math.min(dt, 0.1)
        var omega = spring._omega
        var zeta = spring._zeta
        var target = spring.target
        var x0 = spring.value - target
        var v0 = spring.velocity
        var epsilon = spring.epsilon
        var epsVel = spring._epsVel
        var x, vel
        if (spring._critical) {
            // Critically damped (all chrome): x=(A+Bt)e^-wt.
            var b = v0 + omega * x0
            var e = Math.exp(-omega * t)
            var poly = x0 + b * t
            x = poly * e
            vel = (b - omega * poly) * e
        } else if (zeta > 1) {
            var r1 = spring._r1
            var r2 = spring._r2
            var c1 = (v0 - r2 * x0) / (r1 - r2)
            var c2 = x0 - c1
            var e1 = Math.exp(r1 * t), e2 = Math.exp(r2 * t)
            x = c1 * e1 + c2 * e2
            vel = c1 * r1 * e1 + c2 * r2 * e2
        } else {
            var wd = spring._wd, zw = spring._zw
            var decay = Math.exp(-zw * t)
            var cos = Math.cos(wd * t), sin = Math.sin(wd * t)
            var k = (v0 + zw * x0) / wd
            x = decay * (x0 * cos + k * sin)
            vel = decay * ((k * wd - zw * x0) * cos
                           - (x0 * wd + zw * k) * sin)
        }
        if (Math.abs(x) <= epsilon && Math.abs(vel) <= epsVel) {
            spring.velocity = 0
            spring.value = target   // land pixel-exact
            spring._running = false
            spring._syncClock()
            spring.settled()
        } else {
            spring.velocity = vel
            spring.value = target + x
        }
    }

    // QA: advance dtMs total in frame-sized slices (step() clamps
    // a single dt to 100 ms as a hitch guard).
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
    property var _deadClock: null
    function _destroyClock() {
        if (spring._deadClock) {
            spring._deadClock.destroy()
            spring._deadClock = null
        }
    }
    onPausedChanged: spring._syncClock()
    // Stop the clock before teardown: the clock is a child
    // created from Theme's factory, and a frame tick landing
    // while this spring is being destroyed called step() on
    // a dangling reference (gen648 guest TypeError).
    Component.onDestruction: {
        if (spring._clock) {
            spring._clock.running = false
            spring._clock.spring = null
            spring._clock = null
        }
        if (spring._deadClock) {
            spring._deadClock.running = false
            spring._deadClock.spring = null
            spring._deadClock = null
        }
    }
    function _syncClock() {
        if (spring._running && !spring.paused) {
            if (!spring._clock)
                spring._clock = Theme.springClock.createObject(
                    spring, { spring: spring })
            if (spring._clock)
                spring._clock.running = true
        } else if (spring._clock) {
            spring._deadClock = spring._clock
            spring._clock = null
            spring._deadClock.running = false
            // Deferred: settle can happen inside the clock's own
            // onTriggered, so never delete it mid-handler. Named
            // function: no closure alloc per settle (every toggle/
            // slider/segmented/chevron animation end).
            Qt.callLater(spring._destroyClock)
        }
    }

}
