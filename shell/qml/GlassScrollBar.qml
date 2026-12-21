// NO pragma ComponentBehavior: Bound here (hover segfault class,
// GlassSegmented Dec 20; Search click crashed whole shell in VMware).
import QtQuick
import GlassShell
// Overlay scroll bar for shell lists (Settings > Appearance >
// Show scroll bars / Click in the scroll bar to, via Theme).
// Automatic: visible while scrolling or hovering the track.
// When scrolling: only while the list is moving. Always: whenever
// the content overflows. Track click pages, or jumps to the spot
// clicked, per Theme.scrollBarClick. Dragging the thumb scrubs.
Item {
    id: bar
    property Flickable target: null
    width: 12
    readonly property bool scrollable: bar.target !== null
        && bar.target.contentHeight > bar.target.height + 1
    readonly property bool moving: bar.target !== null
        && (bar.target.moving || bar.target.flicking)
    readonly property bool shown: bar.scrollable
        && (Theme.scrollBars === "Always" || bar.moving
            || barArea.containsMouse || barArea.pressed
            || (Theme.scrollBars !== "When scrolling"
                && bar.hovering))
    property bool hovering: false
    opacity: bar.shown ? 1 : 0
    visible: opacity > 0.01
    Behavior on opacity { NumberAnimation {
        duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
    // Assistive-tech route: the bar takes no Tab focus (the list
    // owns keyboard scrolling), but a screen reader can page the
    // same target the track click pages, and hear how far through
    // the content it is. Ignored entirely when nothing overflows,
    // so a non-scrollable list announces no phantom bar.
    Accessible.role: Accessible.ScrollBar
    Accessible.name: qsTr("Scroll bar")
    Accessible.ignored: !bar.scrollable
    // Rounded percent + travel cached: the description string
    // and thumb geometry re-derived divisions on every scroll
    // frame (contentY changes per frame while flicking).
    readonly property real maxY: bar.target
        ? Math.max(0, bar.target.contentHeight - bar.target.height)
        : 0
    readonly property int percent: bar.maxY > 0
        ? Math.round(100 * bar.target.contentY / bar.maxY) : 0
    // Thumb travel + inverse range cached: thumb y divided by
    // maxY on every scroll frame.
    readonly property real travel: Math.max(0, bar.height
        - (bar.target ? Math.max(36, bar.height * bar.target.height
            / Math.max(1, bar.target.contentHeight)) : 36))
    readonly property real invMaxY: bar.maxY > 0 ? 1 / bar.maxY : 0
    Accessible.description: bar.scrollable
        ? qsTr("%1 percent scrolled").arg(bar.percent) : ""
    Accessible.onIncreaseAction: if (bar.target)
        bar.target.contentY = bar.clampY(
            bar.target.contentY + bar.target.height * 0.9)
    Accessible.onDecreaseAction: if (bar.target)
        bar.target.contentY = bar.clampY(
            bar.target.contentY - bar.target.height * 0.9)
    function clampY(y) {
        return Math.max(0, Math.min(bar.maxY, y))
    }
    Rectangle {
        id: thumb
        anchors.horizontalCenter: parent.horizontalCenter
        // Batch75: the thumb was 5px Theme.muted at
        // ghostOpacity -- in Dark that is white 0.72 x 0.75,
        // and on the Widgets panel the dim layer (0.7)
        // multiplies it again to ~0.38 effective, bare on
        // the wallpaper beside the cards (no plate under
        // it), so over the study wallpaper's pale lavender
        // band the Dark thumb nearly vanished (pixel delta
        // ~20 vs Light's ~70, same-wallpaper harness,
        // Widgets largeall + Always). Same grammar as the
        // app thumb (GlassUI, video f-0232 ~7px): 7px at
        // rest / 9px hover, full Theme.text ink at the same
        // ghost opacity, plus the opposite halo border the
        // floating-text batches use (Dark black, Light
        // white) so the edge defines on pale and saturated
        // bands alike. Track, paging, drag, Accessible and
        // the Automatic/When-scrolling/Always modes are
        // untouched; no scrim/slab, veil untouched.
        width: barArea.containsMouse || barArea.pressed ? 9 : 7
        Behavior on width { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
        radius: width / 2
        color: Theme.text
        border.width: 1
        border.color: Theme.light ? Qt.rgba(1, 1, 1, 0.45)
                                  : Qt.rgba(0, 0, 0, 0.35)
        opacity: Theme.ghostOpacity
        height: bar.target
            ? Math.max(36, bar.height * bar.target.height
                       / Math.max(1, bar.target.contentHeight)) : 36
        y: bar.target ? bar.travel * bar.target.contentY
                        * bar.invMaxY : 0
    }
    MouseArea {
        id: barArea
        anchors.fill: parent
        hoverEnabled: true
        property real dragOffset: -1
        onEntered: bar.hovering = true
        onExited: bar.hovering = false
        onPressed: mouse => {
            if (!bar.target) return
            if (mouse.y >= thumb.y && mouse.y <= thumb.y + thumb.height) {
                dragOffset = mouse.y - thumb.y
            } else if (Theme.scrollBarClick
                       === "Jump to the spot that's clicked") {
                var frac = bar.height > thumb.height
                    ? (mouse.y - thumb.height / 2)
                      / (bar.height - thumb.height) : 0
                bar.target.contentY = bar.clampY(
                    frac * bar.maxY)
                dragOffset = thumb.height / 2
            } else {
                var page = bar.target.height * 0.9
                bar.target.contentY = bar.clampY(
                    bar.target.contentY
                    + (mouse.y < thumb.y ? -page : page))
                dragOffset = -1
            }
        }
        onPositionChanged: mouse => {
            if (!pressed || dragOffset < 0 || !bar.target) return
            var frac = bar.height > thumb.height
                ? (mouse.y - dragOffset) / (bar.height - thumb.height)
                : 0
            bar.target.contentY = bar.clampY(frac * bar.maxY)
        }
        onReleased: dragOffset = -1
    }
}
