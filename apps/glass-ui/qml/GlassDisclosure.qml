import QtQuick
// GlassDisclosure — accordion section (27-C21), promoted from the
// dead docs/team8 Team8Motion.Disclosure copy (frontend522,
// testing519 F1): the one survivor, on GlassSpring. Height springs
// at the control response (220 ms perceptual), content fades +
// rises 8 px, chevron rotation is the caller's binding:
// rotation: progress * 90. State commits instantly (expanded),
// height is the cosmetic tail; nested disclosures are independent
// springs. Caller sets contentHeight (the content's natural
// height, e.g. a Column's implicitHeight) and usually width;
// without a width it fills its parent, else its implicit width.
Item {
    id: disc
    property bool expanded: false
    property real contentHeight: 0
    property bool reduceMotion: Theme.reduceMotion
    property bool animationsPaused: false
    default property alias content: discContent.children
    readonly property real progress: disc._p.value
    // F6: a negative/NaN/Infinity contentHeight must not poison
    // height or state; clamp once, use everywhere.
    readonly property real effectiveHeight:
        isFinite(disc.contentHeight)
            ? Math.max(0, disc.contentHeight) : 0
    clip: true
    // F5: implicit size from content; width falls back to the
    // parent so the documented contract (contentHeight+expanded
    // only) is never silently invisible at width 0. An explicit
    // caller width replaces this binding as usual.
    implicitWidth: discContent.childrenRect.width
    implicitHeight: disc.height
    width: parent ? parent.width : implicitWidth
    // F3/F4: collapsed, empty, or paused-collapsing content is
    // never live input; expanding content is live on frame 1.
    enabled: disc.effectiveHeight > 0
        && (disc.expanded
            || (disc._p.running && !disc.animationsPaused))
    Accessible.ignored: true

    Item {
        id: discContent
        width: parent.width
        height: disc.effectiveHeight
        y: (1 - disc._p.value) * (disc.reduceMotion ? 0 : -8)
        opacity: disc._p.value
        // F3: settled-collapsed / empty content leaves the AT
        // walk and Tab order (invisible + ignored), not just
        // mouse input via enabled.
        visible: disc.expanded || disc._p.value > 0
        Accessible.ignored: !disc.expanded
            || disc.effectiveHeight <= 0
    }
    property GlassSpring _p: GlassSpring {
        response: 0.22
        epsilon: 0.002
        reduceMotion: false  // RM handled below: fade, no height travel
        paused: disc.animationsPaused
        onValueChanged: {
            if (!disc.reduceMotion)
                disc.height = value * disc.effectiveHeight
        }
    }
    // Imperative reads use _eff(): the effectiveHeight binding
    // may not have re-evaluated yet inside onContentHeightChanged.
    function _eff() {
        return isFinite(disc.contentHeight)
            ? Math.max(0, disc.contentHeight) : 0
    }
    function _apply(animate) {
        // F4: toggling state while animations are paused lands
        // final geometry/opacity at once; a paused collapse can
        // never leave logically-collapsed content visible+live.
        // (Pausing mid-flight without a state change still
        // freezes, for QA screenshots.)
        if (disc.animationsPaused || !animate) {
            disc._p.jumpTo(disc.expanded ? 1 : 0)
            disc.height = disc.expanded ? disc._eff() : 0
            return
        }
        if (disc.reduceMotion) {
            // RM1: final height frame 1, opacity fade only.
            disc._p.response = 0.10
            disc._p.setTarget(disc.expanded ? 1 : 0)
            disc.height = disc.expanded ? disc._eff() : 0
            return
        }
        disc._p.response = 0.22
        disc._p.setTarget(disc.expanded ? 1 : 0)
    }
    onExpandedChanged: disc._apply(true)
    onContentHeightChanged: disc.height = disc.reduceMotion
        ? (disc.expanded ? disc._eff() : 0)
        : disc._p.value * disc._eff()
    // F2: Reduce Motion toggled mid-flight snaps height to the
    // committed state (opacity keeps fading under RM); turning
    // RM off mid-fade lands final geometry instead of resuming
    // value*contentHeight and shrinking back.
    onReduceMotionChanged: {
        if (disc.reduceMotion) {
            disc._p.response = 0.10
            disc.height = disc.expanded ? disc._eff() : 0
            if (disc._p.value !== (disc.expanded ? 1 : 0))
                disc._p.setTarget(disc.expanded ? 1 : 0)
        } else {
            disc._p.response = 0.22
            disc._p.jumpTo(disc.expanded ? 1 : 0)
            disc.height = disc.expanded ? disc._eff() : 0
        }
    }
    Component.onCompleted: disc._apply(false)
    function stepForTest(dtMs) { disc._p.stepForTest(dtMs) }
}
