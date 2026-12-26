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
// Batch1042 (Testing batch1039 F1-F10): the hit area stays alive
// while scrollable (opacity-only hide) so Automatic hover-reveal
// can actually enter; When-scrolling gates hover too; state
// resets on scrollable/target change and onCanceled; page
// press-and-hold repeats; an unshown/fading bar never steals
// row clicks; percent clamped + named per surface; thumb capped
// at bar height; cancelFlick + animated paging; pressed ink and
// contrast-aware halo (veil untouched, Clear stays truly clear);
// right/middle ignored on the shown track, wheel forwarded to
// the target, Esc cancels a drag, double-click does not page
// twice. No Tab focus at rest (the list owns keyboard scroll).
Item {
    id: bar
    property Flickable target: null
    // F6: caller names its surface ("Launcher scroll bar") so AT
    // does not announce six identical generic bars.
    property string surfaceName: ""
    width: 14
    readonly property bool scrollable: bar.target !== null
        && bar.target.contentHeight > bar.target.height + 1
    readonly property bool moving: bar.target !== null
        && (bar.target.moving || bar.target.flicking)
    // F2: hover (containsMouse and hovering alike) reveals only
    // outside When-scrolling; pressed may stay in every mode.
    readonly property bool shown: bar.scrollable
        && (Theme.scrollBars === "Always" || bar.moving
            || barArea.pressed
            || (Theme.scrollBars !== "When scrolling"
                && (bar.hovering || barArea.containsMouse)))
    property bool hovering: false
    opacity: bar.shown ? 1 : 0
    // F1: opacity-only hide -- visible:false killed the MouseArea,
    // so hovering the idle track could never reveal it.
    visible: bar.scrollable
    Behavior on opacity { NumberAnimation {
        duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
    // F3: exited may never fire when content shrinks or the panel
    // closes; never carry hover/drag state into the next overflow.
    onScrollableChanged: if (!bar.scrollable) {
        bar.hovering = false; barArea.dragOffset = -1
        pageTimer.stop()
    }
    onTargetChanged: {
        bar.hovering = false; barArea.dragOffset = -1
        pageTimer.stop(); scrollAnim.stop()
    }
    // Assistive-tech route: no Tab focus at rest, but a screen
    // reader can page the same target and hear how far through
    // the content it is (Qt QML Accessible has no value/min/max
    // properties, so the 0-100 range rides in the description).
    // Ignored entirely when nothing overflows.
    Accessible.role: Accessible.ScrollBar
    Accessible.name: bar.surfaceName !== "" ? bar.surfaceName
                                            : qsTr("Scroll bar")
    Accessible.ignored: !bar.scrollable
    readonly property real maxY: bar.target
        ? Math.max(0, bar.target.contentHeight - bar.target.height)
        : 0
    // F6: clamp -- stale contentY after a shrink announced >100%.
    readonly property int percent: bar.maxY > 0
        ? Math.max(0, Math.min(100,
            Math.round(100 * bar.target.contentY / bar.maxY))) : 0
    // F7: thumb capped at bar height (36px floor overflowed short
    // panels at both ends); travel derives from the capped size.
    readonly property real thumbHeight: Math.min(bar.height,
        bar.target ? Math.max(36, bar.height * bar.target.height
            / Math.max(1, bar.target.contentHeight)) : 36)
    readonly property real travel: Math.max(0, bar.height
        - bar.thumbHeight)
    readonly property real invMaxY: bar.maxY > 0 ? 1 / bar.maxY : 0
    Accessible.description: bar.scrollable
        ? qsTr("%1 percent scrolled, range 0 to 100 percent")
              .arg(bar.percent) : ""
    Accessible.onIncreaseAction: if (bar.target)
        bar.animateTo(bar.target.contentY + bar.target.height * 0.9)
    Accessible.onDecreaseAction: if (bar.target)
        bar.animateTo(bar.target.contentY - bar.target.height * 0.9)
    function clampY(y) {
        return Math.max(0, Math.min(bar.maxY, y))
    }
    // F8: page/jump/AT moves animate like macOS paging; 0ms
    // under reduceMotion. Drag scrub stays direct.
    function animateTo(y) {
        if (!bar.target) return
        var dest = bar.clampY(y)
        if (Theme.reduceMotion) { bar.target.contentY = dest; return }
        scrollAnim.stop()
        scrollAnim.from = bar.target.contentY
        scrollAnim.to = dest
        scrollAnim.start()
    }
    NumberAnimation {
        id: scrollAnim
        target: bar.target; property: "contentY"
        duration: Theme.reduceMotion ? 0 : 180
        easing.type: Easing.OutCubic
    }
    Rectangle {
        id: thumb
        anchors.horizontalCenter: parent.horizontalCenter
        // Batch75 grammar kept: 7px rest / 9px hover, Theme.text
        // ink, opposite halo. F9: pressed takes full ink (hover
        // only widened before) and the halo strengthens under
        // increase-contrast or Clear (not tintedGlass), where a
        // truly-clear panel over pale wallpaper bands left the
        // Dark thumb on a 1px 0.35 halo alone. Veil untouched.
        width: barArea.containsMouse || barArea.pressed ? 9 : 7
        Behavior on width { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
        radius: width / 2
        color: Theme.text
        border.width: 1
        border.color: Theme.light
            ? Qt.rgba(1, 1, 1, (Theme.increaseContrast
                    || !Theme.tintedGlass) ? 0.7 : 0.45)
            : Qt.rgba(0, 0, 0, (Theme.increaseContrast
                    || !Theme.tintedGlass) ? 0.6 : 0.35)
        opacity: barArea.pressed ? 1 : Theme.ghostOpacity
        height: bar.thumbHeight
        y: bar.target ? bar.travel * bar.clampY(bar.target.contentY)
                        * bar.invMaxY : 0
    }
    // F4: page press-and-hold repeats toward the cursor until
    // the thumb reaches it (macOS), instead of paging once dead.
    Timer {
        id: pageTimer
        interval: 350; repeat: true
        onTriggered: {
            if (!bar.target || !barArea.pressed) { stop(); return }
            if (barArea.pageY >= thumb.y
                    && barArea.pageY <= thumb.y + thumb.height) {
                stop(); return
            }
            var page = bar.target.height * 0.9
            bar.animateTo(bar.target.contentY
                + (barArea.pageY < thumb.y ? -page : page))
        }
    }
    // F10: Esc cancels an in-progress drag, restoring the press
    // position. Focus is taken only while pressed; at rest the
    // list keeps Tab/arrows/Home/End/Space/Return.
    focus: barArea.pressed
    Keys.onEscapePressed: {
        if (barArea.dragOffset >= 0 && bar.target) {
            scrollAnim.stop()
            bar.target.contentY = bar.clampY(barArea.pressContentY)
        }
        barArea.dragOffset = -1
        pageTimer.stop()
    }
    MouseArea {
        id: barArea
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
            | Qt.MiddleButton
        cursorShape: Qt.ArrowCursor
        property real dragOffset: -1
        property real pageY: -1
        property real pressContentY: 0
        property double _lastPageMs: 0
        onEntered: bar.hovering = true
        onExited: bar.hovering = false
        onPressed: mouse => {
            // F5: unshown/fading bar (Automatic idle, fade-out)
            // never steals the row click under it; hover still
            // reveals first, then the shown track pages. F10:
            // right/middle on the shown track are accepted and
            // ignored, not dropped onto rows beneath.
            if (!bar.target || !bar.shown) {
                mouse.accepted = false; return
            }
            if (mouse.button !== Qt.LeftButton) return
            // F8: grabbing mid-flick cancels momentum so release
            // does not resume/jump.
            bar.target.cancelFlick()
            scrollAnim.stop()
            pressContentY = bar.target.contentY
            if (mouse.y >= thumb.y && mouse.y <= thumb.y + thumb.height) {
                dragOffset = mouse.y - thumb.y
            } else if (Theme.scrollBarClick
                       === "Jump to the spot that's clicked") {
                var frac = bar.travel > 0
                    ? (mouse.y - thumb.height / 2) / bar.travel : 0
                bar.animateTo(frac * bar.maxY)
                dragOffset = thumb.height / 2
            } else {
                // F10: double-click track pages once, not twice.
                var now = Date.now()
                if (now - _lastPageMs < 400) { dragOffset = -1; return }
                _lastPageMs = now
                pageY = mouse.y
                var page = bar.target.height * 0.9
                bar.animateTo(bar.target.contentY
                    + (mouse.y < thumb.y ? -page : page))
                dragOffset = -1
                pageTimer.restart()
            }
        }
        onPositionChanged: mouse => {
            pageY = mouse.y
            if (!pressed || dragOffset < 0 || !bar.target) return
            var frac = bar.travel > 0
                ? (mouse.y - dragOffset) / bar.travel : 0
            bar.target.contentY = bar.clampY(frac * bar.maxY)
        }
        onReleased: { dragOffset = -1; pageTimer.stop() }
        // F3: a cancelled press leaves no stale drag state.
        onCanceled: { dragOffset = -1; pageTimer.stop() }
        // F10: wheel over the bar scrolls the target explicitly,
        // not by sibling propagation luck.
        onWheel: wheel => {
            if (!bar.target) { wheel.accepted = false; return }
            bar.target.cancelFlick()
            scrollAnim.stop()
            var dy = wheel.pixelDelta.y !== 0 ? wheel.pixelDelta.y
                     : wheel.angleDelta.y / 2
            bar.target.contentY = bar.clampY(
                bar.target.contentY - dy)
            wheel.accepted = true
        }
    }
}
