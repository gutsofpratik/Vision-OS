pragma ComponentBehavior: Bound
import QtQuick
// GlassChevron: canonical control (formerly Team8Chevron, polish8).
// No-bounce spring, interruptible, RM0/RM1, keyboard+focus.
// Glyph is the shared Phosphor caret (GlassIcon, cached SVG) rotated
// by the spring -- was a per-instance Canvas with its own FBO, so a
// list of disclosure rows paid a framebuffer + repaint per chevron.
Item {
    id: chev
    property bool expanded: false
    property color color: Theme.muted
    property bool reduceMotion: Theme.reduceMotion
    implicitWidth: 13
    implicitHeight: 13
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
        width: chev.width; height: chev.height
        name: "chevron-right"
        color: chev.color
        // Declarative: was a JS onValueChanged handler per frame.
        rotation: chev._rot.value
        transformOrigin: Item.Center
    }
    function stepForTest(dtMs) { chev._rot.stepForTest(dtMs) }
}
