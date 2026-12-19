pragma ComponentBehavior: Bound
import QtQuick
// GlassChevron: canonical control (formerly Team8Chevron, polish8).
// No-bounce spring, interruptible, RM0/RM1, keyboard+focus.
// Glyph is the shared MacTahoe symbolic caret (GlassIcon, cached SVG) rotated
// by the spring -- was a per-instance Canvas with its own FBO, so a
// list of disclosure rows paid a framebuffer + repaint per chevron.
Item {
    id: chev
    Accessible.ignored: true // parent row carries name + state
    property bool expanded: false
    property color color: Theme.muted
    property bool reduceMotion: Theme.reduceMotion
    implicitWidth: Theme.chevronSize
    implicitHeight: Theme.chevronSize
    property GlassSpring _rot: GlassSpring {
        response: 0.18
        epsilon: 0.1
        reduceMotion: chev.reduceMotion
    }
    onExpandedChanged: if (chev._rot.target !== (chev.expanded ? 90 : 0))
                           chev._rot.setTarget(chev.expanded ? 90 : 0)
    Component.onCompleted: chev._rot.jumpTo(chev.expanded ? 90 : 0)
    GlassIcon {
        id: glyph
        // Square glyph centred in a possibly non-square box: a
        // stretched box used to stretch the caret with it.
        readonly property real _side: isFinite(chev.width)
                && isFinite(chev.height)
            ? Math.max(0, Math.min(chev.width, chev.height)) : 0
        x: (chev.width - _side) / 2; y: (chev.height - _side) / 2
        width: _side; height: _side
        name: "chevron-right"
        color: chev.color
        // Declarative: was a JS onValueChanged handler per frame.
        rotation: chev._rot.value
        transformOrigin: Item.Center
    }
    function stepForTest(dtMs) { chev._rot.stepForTest(dtMs) }
}
