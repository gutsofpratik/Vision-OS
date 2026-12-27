import QtQuick
// GlassDisclosure — accordion section (27-C21), promoted from the
// dead docs/team8 Team8Motion.Disclosure copy (frontend522,
// testing519 F1): the one survivor, on GlassSpring. Height springs
// at the control response (220 ms perceptual), content fades +
// rises 8 px, chevron rotation is the caller's binding:
// rotation: progress * 90 (batch1132 F2: one motion, one clock —
// no separate Behavior; Reduce Motion rides the same progress).
// State commits instantly (expanded), height is the cosmetic tail;
// nested disclosures are independent springs. width is required
// (batch1132 F7: no parent-fill fallback fighting Layout/Row).
// contentHeight is optional: unset (-1) derives from the content's
// natural height (F6). disabled is the input (F5);
// enabled/interactive are computed outputs — never write enabled.
Item {
    id: disc
    property bool expanded: false
    property bool disabled: false
    property real contentHeight: -1
    readonly property bool reduceMotion: Theme.reduceMotion
    default property alias content: discContent.children
    readonly property real progress: disc._p.value
    signal settled(bool expanded)
    // F6/F8: empty content never springs open a gap; unset or
    // non-finite contentHeight derives; huge heights clamp.
    readonly property real effectiveHeight:
        discContent.children.length === 0 ? 0
        : Math.min(8192, Math.max(0,
            isFinite(disc.contentHeight) && disc.contentHeight >= 0
                ? disc.contentHeight
                : discContent.childrenRect.height))
    // F1: interactive only once actually revealed (majority
    // visible), never frame 1 of expand, never while collapsing.
    readonly property bool interactive: !disc.disabled
        && disc.expanded && disc.effectiveHeight > 0
        && disc.progress >= 0.5
    enabled: disc.interactive
    // F3: clip only while animating, so settled sections never
    // cut child tooltips, focus rings or popovers.
    clip: disc._p.running || disc._h.running
    implicitWidth: discContent.childrenRect.width
    implicitHeight: disc.height
    height: disc.reduceMotion
        ? (disc.expanded ? disc._h.value : 0)
        : disc._p.value * disc._h.value
    Accessible.ignored: true
    Item {
        id: discContent
        width: parent.width
        height: disc.effectiveHeight
        y: (1 - disc._p.value) * (disc.reduceMotion ? 0 : -8)
        opacity: disc._p.value
        visible: disc.expanded || disc._p.value > 0
        // F1: AT presence matches visual presence both ways.
        Accessible.ignored: disc.progress < 0.5
            || disc.effectiveHeight <= 0
    }
    property GlassSpring _p: GlassSpring {
        response: 0.22
        epsilon: 0.002
        reduceMotion: false
        onSettled: disc.settled(disc.expanded)
    }
    // F8: contentHeight changes spring, never jump rows below.
    property GlassSpring _h: GlassSpring {
        response: 0.22
        epsilon: 0.5
        reduceMotion: false
    }
    property bool _ready: false
    function _apply(animate) {
        if (!animate) {
            disc._p.jumpTo(disc.expanded ? 1 : 0)
            disc._h.jumpTo(disc.effectiveHeight)
            return
        }
        disc._p.response = disc.reduceMotion ? 0.10 : 0.22
        disc._p.setTarget(disc.expanded ? 1 : 0)
    }
    onExpandedChanged: disc._apply(true)
    onEffectiveHeightChanged: {
        if (!disc._ready || disc.reduceMotion)
            disc._h.jumpTo(disc.effectiveHeight)
        else
            disc._h.setTarget(disc.effectiveHeight)
    }
    onReduceMotionChanged: {
        disc._h.jumpTo(disc.effectiveHeight)
        if (disc.reduceMotion) {
            disc._p.response = 0.10
            if (disc._p.value !== (disc.expanded ? 1 : 0))
                disc._p.setTarget(disc.expanded ? 1 : 0)
        } else {
            disc._p.response = 0.22
            disc._p.jumpTo(disc.expanded ? 1 : 0)
        }
    }
    Component.onCompleted: { disc._apply(false); disc._ready = true }
}
