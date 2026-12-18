import QtQuick
import GlassUI

// Team 8 motion system — Vision OS design-system polish (Dec 18, 2026).
//
// WHY THIS FILE LIVES IN iso/docs/team8/: glass-ui/CMakeLists.txt lists
// QML_FILES explicitly (no glob/auto-include), and Team 8 ownership is
// new-files-only, so this file is NOT registered yet. Coordinator wiring
// (exact steps in iso/docs/DESIGN_ALIGNMENT_ALL.md §9):
//   1. move/copy to iso/apps/glass-ui/qml/Team8Motion.qml (+ Team8Controls)
//   2. add both paths to glass-ui CMakeLists QML_FILES
//   3. delete the `import GlassUI` line above if the module rejects a
//      self-import on the target Qt (Theme is same-module then).
// Until then it loads as a plain directory type next to Team8Controls.qml.
//
// PHYSICS CONTRACT (deep-parts/27-animation-sound-haptics.md):
//   * Springs are critically damped (dampingRatio = 1.0) — NO bounce,
//     no overshoot, ever, on chrome. Response R (seconds) maps to
//     omega = 2*pi/R, so a step settles ~99% at t = R.
//   * Interruptible at any frame: retargeting changes only the spring
//     target; value + velocity are untouched, so the interrupt frame
//     jump is 0 px by construction (spec tolerance: <= 0.5 px, I2575).
//   * Input is never delayed: the incoming pane/panel is enabled on
//     frame 1; animation is a cosmetic tail (Y* in the deep spec).
//   * Reduce Motion (Theme.reduceMotion, live): spatial travel -> 0,
//     transitions become a 100 ms opacity fade in final geometry (RM1);
//     controls commit instantly (RM0). Direct manipulation (dragging a
//     thumb) still tracks 1:1 — that is input, not animation.
//   * Transform/opacity only. Nothing here animates layout except
//     Disclosure height, which is the accordion's whole point (27-C21).
//
// ROOT TYPE: Team8Motion itself is the pane-transition host (drop-in
// around a set of full-size panes). Inline components:
//   Team8Motion.SpringValue      — the spring engine (reuse everywhere)
//   Team8Motion.PanelTransition  — popover/panel/sheet enter+exit
//   Team8Motion.WindowTransition — window content enter+exit
//   Team8Motion.SelectionPill    — sidebar/tab selection highlight slide
//   Team8Motion.Disclosure       — accordion height + fade (27-C21)
Item {
    id: host
    clip: true

    // ---- Motion tokens (single source; mirror of deep-27 springs) ----
    // Response times in seconds (R) and perceptual durations in ms.
    readonly property real responseMicro: 0.12   // press/tick settle
    readonly property real responseSnap: 0.18    // toggle/segmented/selection
    readonly property real responseControl: 0.24 // disclosure, panel morph
    readonly property real responseWindow: 0.32  // window/panel enter
    readonly property real responsePage: 0.42    // card expand (mass)
    readonly property int paneMs: 200            // 27-A01 slide+fade
    readonly property int paneTravel: 12         // 27-A01 px, direction-aware
    readonly property int subpageTravel: 28      // push/pop deeper than pane
    readonly property int fadeMs: 140            // colour/label fades
    readonly property int reduceMotionFadeMs: 100 // RM1 opacity-only
    readonly property real exitFactor: 0.65      // exits = 0.65 x enter

    // ---- Pane host API -------------------------------------------------
    // Children are the panes, in sidebar order. Do NOT anchor them and
    // do not bind their visible/x/opacity — the host owns geometry.
    property int currentIndex: 0
    // "pane" (sidebar switch, 12 px) or "subpage" (push/pop, 28 px).
    property string mode: "pane"
    property bool reduceMotion: Theme.reduceMotion
    property bool animationsPaused: false
    readonly property bool transitioning: host._active > 0
    signal settled(int index)

    property int _shown: -1        // index currently targeted as visible
    property int _active: 0        // springs still running (pane springs)
    property var _springs: []      // per-child {x: SpringValue, o: SpringValue}
    property bool _ready: false
    property int _pendingIndex: -1
    property int _pendingDir: 0

    readonly property int _travel: host.reduceMotion ? 0
        : (host.mode === "subpage" ? host.subpageTravel : host.paneTravel)
    readonly property real _response: host.reduceMotion
        ? host.reduceMotionFadeMs / 1000 : host.paneMs / 1000

    // Show pane `index`. direction: +1 forward/push (new pane enters
    // from the right), -1 back/pop. Omit (0) to infer from index order.
    // Safe to call mid-flight, including reversing or jumping to a
    // third pane: every pane spring retargets from its current
    // value+velocity, so nothing jumps and nothing queues.
    function show(index, direction) {
        if (index < 0 || index >= host.children.length)
            return
        if (!host._ready) {
            // Called before completion (e.g. from a parent's
            // onCompleted, which runs first): queue, apply on ready.
            host._pendingIndex = index
            host._pendingDir = direction
            return
        }
        var dir = direction !== 0 ? (direction > 0 ? 1 : -1)
            : (index >= host._shown ? 1 : -1)
        if (index === host._shown && !host.transitioning)
            return
        host._shown = index
        if (host.currentIndex !== index)
            host.currentIndex = index
        for (var i = 0; i < host.children.length; ++i) {
            var pane = host.children[i]
            var s = host._springs[i]
            if (!s)
                continue
            s.x.response = host._response
            s.o.response = host._response
            if (i === index) {
                if (!pane.visible) {
                    // Entering from hidden: stage off-position BEFORE
                    // first paint, so there is no visible jump.
                    s.x.jumpTo(dir * host._travel)
                    s.o.jumpTo(0)
                    pane.visible = true
                }
                pane.z = 2
                pane.enabled = true   // input live on frame 1
                s.x.setTarget(0)
                s.o.setTarget(1)
            } else if (pane.visible) {
                pane.z = 1
                pane.enabled = false  // outgoing never eats clicks
                s.x.setTarget(-dir * host._travel)
                s.o.setTarget(0)
            }
        }
        host._recount()
    }

    function push(index) { host.show(index, 1) }
    function pop(index) { host.show(index, -1) }

    // Deterministic stepping for screenshot/QA harnesses: advance every
    // pane spring by dtMs without waiting for frames.
    function stepForTest(dtMs) {
        for (var i = 0; i < host._springs.length; ++i) {
            if (host._springs[i]) {
                host._springs[i].x.stepForTest(dtMs)
                host._springs[i].o.stepForTest(dtMs)
            }
        }
        host._recount()
    }

    // [{index, x, opacity, visible, enabled}] — QA/interrupt evidence.
    function debugState() {
        var out = []
        for (var i = 0; i < host.children.length; ++i) {
            var p = host.children[i]
            out.push({ index: i, x: p.x, opacity: p.opacity,
                       visible: p.visible, enabled: p.enabled })
        }
        return out
    }

    function _recount() {
        var n = 0
        for (var i = 0; i < host._springs.length; ++i) {
            var s = host._springs[i]
            if (s && (s.x.running || s.o.running))
                ++n
        }
        host._active = n
        if (n === 0 && host._ready)
            host.settled(host._shown)
    }

    function _layout() {
        for (var i = 0; i < host.children.length; ++i) {
            host.children[i].width = host.width
            host.children[i].height = host.height
            host.children[i].y = 0
        }
    }
    onWidthChanged: host._layout()
    onHeightChanged: host._layout()
    onCurrentIndexChanged: {
        if (host._ready && host.currentIndex !== host._shown)
            host.show(host.currentIndex, 0)
    }
    onAnimationsPausedChanged: {
        for (var i = 0; i < host._springs.length; ++i) {
            if (host._springs[i]) {
                host._springs[i].x.paused = host.animationsPaused
                host._springs[i].o.paused = host.animationsPaused
            }
        }
    }
    onReduceMotionChanged: {
        // 27-R09: RM toggled mid-flight — shorten in-flight springs to
        // a 120 ms fade-complete; no new travel is initiated, no jump.
        if (!host.reduceMotion)
            return
        for (var i = 0; i < host._springs.length; ++i) {
            var s = host._springs[i]
            if (s) {
                s.x.response = 0.12
                s.o.response = 0.10
            }
        }
    }

    Component.onCompleted: {
        var springs = []
        for (var i = 0; i < host.children.length; ++i) {
            var pane = host.children[i]
            var xs = springFactory.createObject(host)
            var os = springFactory.createObject(host)
            xs.epsilon = 0.05
            os.epsilon = 0.002
            // Opacity fade IS the Reduce-Motion path (RM1): the opacity
            // spring must not inherit reduceMotion or it would jump.
            os.reduceMotion = false
            // Bind spring -> pane geometry. Closures capture per-pane
            // objects; springs are QtObjects, never Item children, so
            // host.children stays exactly the caller's panes.
            ;(function (p, xSpring, oSpring) {
                xSpring.valueChanged.connect(function () { p.x = xSpring.value })
                oSpring.valueChanged.connect(function () {
                    p.opacity = oSpring.value
                })
                oSpring.settled.connect(function () {
                    if (oSpring.target === 0 && oSpring.value === 0)
                        p.visible = false
                })
                xSpring.runningChanged.connect(function () { host._recount() })
                oSpring.runningChanged.connect(function () { host._recount() })
            })(pane, xs, os)
            springs.push({ x: xs, o: os })
            var isCurrent = i === host.currentIndex
            xs.jumpTo(0)
            os.jumpTo(isCurrent ? 1 : 0)
            pane.x = 0
            pane.opacity = isCurrent ? 1 : 0
            pane.visible = isCurrent
            pane.enabled = isCurrent
            pane.z = isCurrent ? 2 : 1
        }
        host._springs = springs
        host._shown = host.currentIndex
        host._ready = true
        host._layout()
        if (host._pendingIndex >= 0
                && host._pendingIndex !== host._shown)
            host.show(host._pendingIndex, host._pendingDir)
        host._pendingIndex = -1
    }

    Component {
        id: springFactory
        SpringValue { }
    }

    // =====================================================================
    // SpringValue — critically damped spring, velocity-preserving retarget.
    // value chases target; setTarget() never touches value/velocity, so
    // reversing at 25/50/75% has a 0 px interrupt jump. Gesture release
    // passes its velocity via setTarget(target, velocityPxPerSec).
    // =====================================================================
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
