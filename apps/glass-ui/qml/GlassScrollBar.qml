import QtQuick
// Overlay scrollbar for app lists (video-study 29 P1-15: the shell
// had one, apps had none -- scrollable Files/Settings/Store
// content showed no thumb at all). Thin thumb, invisible track
// (faint track in "always"), widens on hover, auto-hides per
// `mode`:
//   "automatic" (default): while scrolling or hovering the track
//   "scrolling": only while the target moves
//   "always": whenever content overflows
//   GlassScrollBar { target: flick; anchors.right: parent.right
//                    anchors.top: parent.top; anchors.bottom: parent.bottom }
// batch1157 (Testing batch1154 F1-F10): port of the shell copy's
// batch1042 shapes to this apps twin -- an unshown/fading bar
// never steals row clicks (hover-reveal stays live), When-
// scrolling gates hover too, overscroll pins+shrinks the thumb,
// track press-and-hold repeats, cancelFlick + animated paging,
// thumb capped at bar height, pressed ink + contrast halo (veil
// untouched, Clear stays truly clear), named per surface for AT,
// right/middle ignored on the shown track, Esc cancels a drag,
// double-click does not page twice, state resets on target/mode/
// scrollable change. No Tab focus at rest (list owns keyboard).
Item {
    id: bar
    property Flickable target: null
    property string mode: "automatic"
    // F8: caller names its surface ("Sidebar scroll bar") so AT
    // does not announce several identical generic bars per window.
    property string surfaceName: ""
    width: 12
    // F10: invalid mode strings fall back to automatic loudly
    // instead of silently behaving automatic-ish.
    readonly property string _mode: (bar.mode === "scrolling"
        || bar.mode === "always") ? bar.mode : "automatic"
    onModeChanged: {
        if (bar.mode !== "automatic" && bar.mode !== "scrolling"
                && bar.mode !== "always")
            console.warn("GlassScrollBar: unknown mode", bar.mode,
                         "-- using automatic")
        bar._resetState()
    }
    readonly property bool scrollable: bar.target !== null
        && bar.target.contentHeight > bar.target.height + 1
    readonly property bool _moving: bar.target !== null
        && (bar.target.moving || bar.target.flicking)
    // F2: hover reveals only outside "scrolling"; pressed and
    // actual movement may show in every mode.
    readonly property bool _shown: bar.scrollable
        && (bar._mode === "always" || bar._moving
            || bar._recentlyScrolled || barArea.pressed
            || (bar._mode !== "scrolling" && barArea.containsMouse))
    // Settings panes scroll by setting contentY directly from a
    // WheelHandler (interactive:false), which never sets
    // moving/flicking -- keying visibility off those alone meant
    // the thumb never appeared there. Show on any contentY
    // change; stay visible (opacity 0) while scrollable so the
    // track hover area is always live for hover-reveal.
    property bool _recentlyScrolled: false
    Connections {
        target: bar.target
        function onContentYChanged() {
            if (!bar.scrollable) return
            bar._recentlyScrolled = true
            hideTimer.restart()
        }
    }
    Timer { id: hideTimer; interval: 1200
            onTriggered: bar._recentlyScrolled = false }
    opacity: bar._shown ? 1 : 0
    visible: bar.scrollable
    Behavior on opacity {
        NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.fadeMs
        }
    }
    // F10: never carry hover/drag/reveal state across a target
    // swap, mode change, or content shrinking under the bar.
    function _resetState() {
        bar._recentlyScrolled = false
        hideTimer.stop()
        pageTimer.stop()
        scrollAnim.stop()
        barArea._dragOffset = -1
        barArea._pageY = -1
    }
    onTargetChanged: bar._resetState()
    onScrollableChanged: if (!bar.scrollable) bar._resetState()
    readonly property real _maxY: bar.target
        ? Math.max(0, bar.target.contentHeight - bar.target.height) : 0
    function _clampY(y) { return Math.max(0, Math.min(bar._maxY, y)) }
    // F3/F6: thumb capped at bar height (36px floor overflowed
    // short panes); rubber-band overscroll shrinks it by the
    // overshoot fraction, pinned at the track end (macOS).
    readonly property real _overshoot: bar.target
        ? Math.max(0, -bar.target.contentY,
                   bar.target.contentY - bar._maxY) : 0
    readonly property real _thumbBase: Math.min(bar.height,
        bar.target ? Math.max(36, bar.height * bar.target.height
            / Math.max(1, bar.target.contentHeight)) : 36)
    readonly property real _thumbHeight: bar.target
        ? Math.max(Math.min(12, bar.height),
            bar._thumbBase * bar.target.height
            / Math.max(1, bar.target.height + bar._overshoot))
        : bar._thumbBase
    readonly property real _travel: Math.max(0, bar.height
        - bar._thumbHeight)
    // F5: page/AT moves cancel momentum and animate like macOS
    // paging; 0ms under reduceMotion. Drag scrub stays direct.
    function _animateTo(y) {
        if (!bar.target || !bar.scrollable) return
        bar.target.cancelFlick()
        var dest = bar._clampY(y)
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
    Accessible.role: Accessible.ScrollBar
    Accessible.name: bar.surfaceName !== "" ? bar.surfaceName
                                            : qsTr("Scroll bar")
    Accessible.ignored: !bar.scrollable
    // F3/F8: percent clamped 0-100 (overscroll/stale contentY
    // announced outside it); Qt QML Accessible has no value/
    // min/max, so the range rides in the description.
    readonly property int _percent: bar._maxY > 0
        ? Math.max(0, Math.min(100,
            Math.round(100 * bar.target.contentY / bar._maxY))) : 0
    Accessible.description: bar.scrollable
        ? qsTr("%1 percent scrolled, range 0 to 100 percent")
              .arg(bar._percent) : ""
    Accessible.onIncreaseAction: if (bar.target)
        bar._animateTo(bar.target.contentY + bar.target.height * 0.9)
    Accessible.onDecreaseAction: if (bar.target)
        bar._animateTo(bar.target.contentY - bar.target.height * 0.9)

    // F7: faint track only in "always" (macOS); overlay modes
    // keep the invisible track. Veil untouched.
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 9
        radius: width / 2
        visible: bar._mode === "always"
        color: Qt.rgba(Theme.text.r, Theme.text.g, Theme.text.b, 0.08)
    }
    Rectangle {
        id: thumb
        anchors.horizontalCenter: parent.horizontalCenter
        width: barArea.containsMouse || barArea.pressed ? 9 : 7 // video f-0232 thumb ~7px solid
        Behavior on width {
            NumberAnimation {
                duration: Theme.reduceMotion ? 0 : Theme.fadeMs
            }
        }
        radius: width / 2
        // F7: full ink with an opposite halo so the thumb stays
        // legible over Clear glass on bright wallpaper; halo
        // strengthens under increase-contrast or Clear (low
        // glassAlpha). Pressed takes full ink, hover steps up.
        color: Theme.text
        border.width: 1
        border.color: Theme.dark
            ? Qt.rgba(0, 0, 0, (Theme.increaseContrast
                    || Theme.glassAlpha < 0.5) ? 0.6 : 0.35)
            : Qt.rgba(1, 1, 1, (Theme.increaseContrast
                    || Theme.glassAlpha < 0.5) ? 0.7 : 0.45)
        opacity: barArea.pressed ? 1
               : barArea.containsMouse ? 0.65 : 0.42
        height: bar._thumbHeight
        y: bar._maxY > 0
           ? bar._travel * bar._clampY(bar.target.contentY) / bar._maxY
           : 0
    }
    // F4: track press-and-hold keeps paging toward the cursor
    // until the thumb reaches it (~350ms delay, ~100ms repeat).
    Timer {
        id: pageTimer
        interval: 350; repeat: true
        onTriggered: {
            interval = 100
            if (!bar.target || !barArea.pressed) { stop(); return }
            if (barArea._pageY >= thumb.y
                    && barArea._pageY <= thumb.y + thumb.height) {
                stop(); return
            }
            var page = bar.target.height * 0.9
            bar._animateTo(bar.target.contentY
                + (barArea._pageY < thumb.y ? -page : page))
        }
    }
    // F9: Esc cancels an in-progress drag, restoring the press
    // position. Focus is taken only while pressed; at rest the
    // list keeps Tab/arrows/Home/End/Space/Return.
    focus: barArea.pressed
    Keys.onEscapePressed: {
        if (barArea._dragOffset >= 0 && bar.target) {
            scrollAnim.stop()
            bar.target.contentY = bar._clampY(barArea._pressContentY)
        }
        barArea._dragOffset = -1
        pageTimer.stop()
    }
    MouseArea {
        id: barArea
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
            | Qt.MiddleButton
        cursorShape: Qt.ArrowCursor
        property real _dragOffset: -1
        property real _pageY: -1
        property real _pressContentY: 0
        property double _lastPageMs: 0
        onPressed: mouse => {
            // F1/F10: an unshown/fading bar (automatic idle,
            // scrolling rest, content fits under a caller-
            // overridden visible) never steals the click meant
            // for the row beneath; hover reveals first, then
            // the shown track pages. F9: right/middle on the
            // shown track are accepted and ignored, not dropped
            // onto rows beneath (no menu from a scrollbar).
            if (!bar.target || !bar.scrollable || !bar._shown) {
                mouse.accepted = false; return
            }
            if (mouse.button !== Qt.LeftButton) return
            // F5: grabbing mid-flick cancels momentum so release
            // does not resume/jump.
            bar.target.cancelFlick()
            scrollAnim.stop()
            _pressContentY = bar.target.contentY
            if (mouse.y >= thumb.y && mouse.y <= thumb.y + thumb.height) {
                _dragOffset = mouse.y - thumb.y
            } else {
                // F9: double-click track pages once, not twice.
                var now = Date.now()
                if (now - _lastPageMs < 400) { _dragOffset = -1; return }
                _lastPageMs = now
                _dragOffset = -1
                _pageY = mouse.y
                var page = bar.target.height * 0.9
                bar._animateTo(bar.target.contentY
                    + (mouse.y < thumb.y ? -page : page))
                pageTimer.interval = 350
                pageTimer.restart()
            }
        }
        onPositionChanged: mouse => {
            _pageY = mouse.y
            if (!pressed || _dragOffset < 0 || !bar.target
                    || !bar.scrollable || bar._travel <= 0)
                return
            const frac = (mouse.y - _dragOffset) / bar._travel
            bar.target.contentY = bar._clampY(frac * bar._maxY)
        }
        onReleased: { _dragOffset = -1; pageTimer.stop() }
        onCanceled: { _dragOffset = -1; pageTimer.stop() }
    }
}
