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
    readonly property real _omega: 2 * Math.PI
        / Math.max(0.03, isFinite(spring.response) ? spring.response : 0.24)
    // NaN dampingRatio: Math.max(1, NaN) is NaN, every branch test
    // below then fails and the underdamped path divides by _wd=0.
    readonly property real _zeta: !isFinite(spring.dampingRatio) ? 1.0
        : spring.allowOvershoot
          ? Math.max(0.2, spring.dampingRatio)
          : Math.max(1.0, spring.dampingRatio)
    // Settle thresholds + branch choice cached: step() runs per
    // frame per spring and recomputed epsilon*8 / |zeta-1| each time.
    // Floor: epsilon 0 meant the analytic tail had to
    // underflow before settling, frame clock spinning for
    // seconds on a sub-pixel remainder.
    readonly property real _eps: isFinite(spring.epsilon)
        ? Math.max(1e-6, spring.epsilon) : 0.05
    readonly property real _epsVel: spring._eps * 8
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
    readonly property real _r1: _zeta > 1 ? -_omega * (_zeta - _disc) : 0
    readonly property real _r2: _zeta > 1 ? -_omega * (_zeta + _disc) : 0

    function setTarget(newTarget, initialVelocity) {
        // A NaN/Infinity target (bad slider math upstream) used to
        // poison value/velocity and keep the frame clock running
        // forever: the settle test can never pass on NaN.
        if (!isFinite(newTarget))
            return
        if (spring.reduceMotion) {
            spring.jumpTo(newTarget)
            return
        }
        // Settled check before writing target/velocity: a retarget
        // onto the current value used to notify target bindings,
        // then jumpTo notified them again with the same value.
        var vel = initialVelocity !== undefined
                && isFinite(initialVelocity)
                ? initialVelocity
                : (isFinite(spring.velocity) ? spring.velocity : 0)
        // Already running to this exact target at this velocity:
        // retarget spam (segmented/slider re-syncs) re-wrote target
        // + velocity and re-synced the clock for no change.
        if (spring._running && newTarget === spring.target
                && vel === spring.velocity)
            return
        if (Math.abs(spring.value - newTarget) <= spring._eps
                && Math.abs(vel) <= spring._epsVel) {
            spring.jumpTo(newTarget)
            return
        }
        spring.target = newTarget
        // vel, not the raw argument: a NaN/Infinity initialVelocity
        // was written straight into velocity and poisoned step().
        if (initialVelocity !== undefined)
            spring.velocity = vel
        spring._running = true
        spring._syncClock()
    }

    function jumpTo(v) {
        if (!isFinite(v))
            return
        // Clamped drags jumpTo the same end value per pointer tick;
        // same-value writes still notify every bound pill/thumb.
        if (!spring._running && spring.value === v
                && spring.target === v && spring.velocity === 0)
            return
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
        if (!spring._running || !(dt > 0))
            return // NaN/negative/zero dt: no frame, no poison
        // Direct writes can still poison value/velocity/target
        // (bindings, QA hooks): a NaN x0 never passes the settle
        // test and the frame clock would run forever. Land on a
        // finite target, else stop where we are.
        if (!isFinite(spring.value) || !isFinite(spring.velocity)
                || !isFinite(spring.target)) {
            if (isFinite(spring.target))
                spring.jumpTo(spring.target)
            else {
                spring.velocity = 0
                spring._running = false
                spring._syncClock()
            }
            return
        }
        var t = Math.min(dt, 0.1)
        var omega = spring._omega
        var zeta = spring._zeta
        var target = spring.target
        var x0 = spring.value - target
        var v0 = spring.velocity
        var epsilon = spring._eps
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
        // Infinity looped forever; NaN/negative already no-op.
        var remaining = isFinite(dtMs) ? Math.min(dtMs, 60000) : 0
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
    // Reduce Motion switched on mid-flight: land now instead of
    // finishing the spatial animation the user just opted out of.
    onReduceMotionChanged: if (spring.reduceMotion && spring._running)
                               spring.jumpTo(spring.target)
    function _syncClock() {
        if (spring._running && !spring.paused) {
            if (!spring._clock)
                spring._clock = Theme.springClock.createObject(
                    spring, { spring: spring })
            if (spring._clock)
                spring._clock.running = true
        } else if (spring._clock) {
            // Rapid settle->restart->settle before the deferred
            // destroy ran used to overwrite _deadClock and leak
            // the first FrameAnimation for the spring's lifetime.
            // It is not the clock whose handler we are in (that
            // is the one being retired now), so destroy it here.
            if (spring._deadClock)
                spring._deadClock.destroy()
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
