pragma ComponentBehavior: Bound
import QtQuick
// GlassSlider: canonical control (formerly Team8Slider, polish8).
// No-bounce spring, interruptible, RM0/RM1, keyboard+focus.
Item {
    id: slider
    property real from: 0
    property real to: 1
    property real value: 0.5
    property real step: 0           // 0 = (to-from)/20 for keys/wheel
    property var detents: []        // values with magnetic snap (C11)
    property bool showBubble: true
    property string suffix: "%"
    property int decimals: 0
    // enabled is Item.enabled (no shadow property): a
    // disabled ancestor greys + deactivates this control
    // too; the shadow stayed true inside disabled
    // subtrees and Tab+Space still fired.
    property string label: ""
    property bool reduceMotion: Theme.reduceMotion
    signal moved(real value)

    implicitWidth: 220
    implicitHeight: 28
    // No blanket disabled opacity (was 0.45): fill/thumb below
    // desaturate per Theme grammar, staying legible.
    activeFocusOnTab: slider.enabled
    Accessible.role: Accessible.Slider
    Accessible.name: slider.label
    Accessible.focusable: slider.enabled
    Accessible.description: slider._a11yText
    Accessible.onIncreaseAction: if (slider.enabled)
        slider._setValue(slider.value + slider._step, false)
    Accessible.onDecreaseAction: if (slider.enabled)
        slider._setValue(slider.value - slider._step, false)
    onEnabledChanged: if (!slider.enabled) {
        slider._dragging = false
        slider._detentHeld = NaN
        slider._thumbScale.setTarget(1)
        slider._bubbleO.setTarget(0)
    }

    readonly property real _range: slider.to - slider.from
    // Reversed ranges (from > to) are legal in Qt controls: clamp
    // against lo/hi, not from/to, or every set pinned to `from`.
    readonly property real _lo: Math.min(slider.from, slider.to)
    readonly property real _hi: Math.max(slider.from, slider.to)
    // Finite step only: step:Infinity made every key/wheel set
    // non-finite, _setValue refused it, and keys went dead.
    readonly property real _step: slider.step > 0
        && isFinite(slider.step) ? slider.step
        : Math.abs(slider._range) / 20
    // Displayed value: exact while dragging; spring tail for
    // keyboard/wheel/programmatic changes (90 ms, 27-C12).
    // Bound to the spring (drag jumpTo drives it too): was a JS
    // onValueChanged handler + imperative writes per frame.
    readonly property real _display: slider._spring.value
    property bool _dragging: false
    property real _detentHeld: NaN

    property GlassSpring _spring: GlassSpring {
        response: 0.09
        epsilon: 0.0005
        reduceMotion: slider.reduceMotion
    }
    property GlassSpring _thumbScale: GlassSpring {
        response: 0.12
        epsilon: 0.002
        reduceMotion: slider.reduceMotion
        value: 1
    }
    // Bubble opacity bound to its spring: the bubble item itself
    // is Loader-built only while it is (fading) visible.
    readonly property real _bubbleOpacity: slider._bubbleO.value
    property GlassSpring _bubbleO: GlassSpring {
        response: 0.10
        epsilon: 0.002
        reduceMotion: false
    }
    // Track width + percent-format gate cached: both were
    // recomputed in bindings / _format on every drag tick.
    // Array only: a string detents has a length too and fed the
    // Repeater one tick per character.
    readonly property bool _hasDetents: Array.isArray(slider.detents)
                                     && slider.detents.length > 0
    // Thumb/track geometry from tokens (was literal 20/6/10
    // duplicated in six places; a token change desynced them).
    readonly property real _inset: Theme.sliderThumb / 2
    readonly property real _trackW: Math.max(0,
        slider.width - Theme.sliderThumb)
    // abs: a reversed range (-100) read as percent by <= alone.
    readonly property bool _percent: slider.suffix === "%"
                                     && Math.abs(slider._range) <= 1

    function _frac(v) {
        return slider._range === 0 ? 0
            : Math.max(0, Math.min(1, (v - slider.from) / slider._range))
    }
    function _thumbX(v) {
        return slider._inset + slider._frac(v) * slider._trackW
    }
    // One cached centre per frame, arithmetic inlined: fill width,
    // thumb x and bubble x each used to re-run _thumbX(_display)
    // (two JS calls) on every spring tick.
    readonly property real _thumbCentre: slider._range === 0
        ? slider._inset
        : slider._inset + Math.max(0, Math.min(1,
              (slider._display - slider.from) / slider._range))
              * slider._trackW
    // Cached a11y string, gated numerically: _format (toFixed +
    // concat) ran on every drag tick even when the rounded text
    // was unchanged. Compare the rounded shown value as a number
    // (sign-aware, matching toFixed's half-away-from-zero) and
    // only format when it actually moves.
    property string _a11yText: ""
    property real _a11yShown: NaN
    // toFixed throws RangeError outside 0..100; a caller decimals
    // of 200/-1 crashed _refreshA11y on the first value change.
    // decimals:NaN slipped through Math.min/max as NaN and
    // poisoned the a11y cache key (refresh on every tick).
    readonly property int _decimals: isFinite(slider.decimals)
        ? Math.max(0, Math.min(10, slider.decimals)) : 0
    readonly property real _decFactor: Math.pow(10, slider._decimals)
    // Programmatic value outside [lo,hi] (or from/to moved
    // past it): thumb already clamps via _frac, but the
    // bubble/a11y read e.g. 140% and the spring targeted the
    // raw value. Display clamps; `value` itself is the
    // caller's and is not rewritten here.
    readonly property real _shownValue: isFinite(slider.value)
        ? Math.max(slider._lo, Math.min(slider._hi, slider.value))
        : slider._lo
    function _refreshA11y() {
        var shown = slider._percent ? slider._shownValue * 100
                                    : slider._shownValue
        var rounded = (shown < 0 ? -1 : 1)
            * Math.round(Math.abs(shown) * slider._decFactor)
        // -0 formats as "-0" but === 0: sign sentinel for zero.
        var key = rounded === 0 ? (shown < 0 ? -0.5 : 0.5) : rounded
        if (key === slider._a11yShown)
            return
        slider._a11yShown = key
        // Format from the already-computed shown value: the old
        // _format() re-ran the percent multiply per refresh.
        slider._a11yText = isFinite(shown)
            ? shown.toFixed(slider._decimals) + slider.suffix : ""
    }
    function _setValue(v, fromDrag) {
        if (!isFinite(v))
            return false // NaN caller math must not poison value
        v = Math.max(slider._lo, Math.min(slider._hi, v))
        if (!isFinite(v))
            return false // NaN from/to: clamp result is NaN
        var changed = v !== slider.value
        if (changed) {
            slider.value = v
            slider.moved(v)       // commits same frame as input
        }
        if (fromDrag || slider.reduceMotion) {
            slider._spring.jumpTo(v)
        } else {
            slider._spring.setTarget(v)
        }
        return changed
    }
    // Suffix/decimals are part of the cached string: refresh it
    // when they change, not only when the value moves.
    onSuffixChanged: { slider._a11yShown = NaN; slider._refreshA11y() }
    // Range flips the percent gate: refresh the cached text too
    // (it used to stay stale until the next value change).
    onFromChanged: { slider._a11yShown = NaN; slider._refreshA11y() }
    onToChanged: { slider._a11yShown = NaN; slider._refreshA11y() }
    onDecimalsChanged: { slider._a11yShown = NaN; slider._refreshA11y() }
    onValueChanged: {
        slider._refreshA11y()
        if (!slider._dragging
                && Math.abs(slider._spring.target
                            - slider._shownValue) > 1e-9)
            slider._spring.setTarget(slider._shownValue)
    }
    function _syncDetents() {
        var repeater = detentLoader.item
        if (!repeater)
            return
        for (var i = 0; i < slider.detents.length; ++i) {
            var tick = repeater.itemAt(i)
            if (!tick) continue
            // NaN/out-of-range detent: hide the tick instead of
            // parking it at x:NaN / past the track end.
            var d = slider.detents[i]
            var ok = isFinite(d) && d >= slider._lo && d <= slider._hi
            tick.visible = ok
            if (ok)
                tick.x = slider._thumbX(d) - 1
        }
    }
    property bool _detentQueued: false
    function _runDetents() {
        slider._detentQueued = false; slider._syncDetents()
    }
    onWidthChanged: {
        if (!slider._hasDetents || slider._detentQueued) return
        slider._detentQueued = true
        Qt.callLater(slider._runDetents) // named: no closure per resize
    }
    onDetentsChanged: slider._syncDetents()
    Component.onCompleted: {
        slider._refreshA11y()
        slider._syncDetents()
        slider._spring.jumpTo(slider._shownValue)
        slider._thumbScale.jumpTo(1)
        slider._bubbleO.jumpTo(0)
    }

    // Track + fill (fill ends at thumb centre, radius-capped).
    Rectangle {
        y: (slider.height - Theme.sliderTrack) / 2
        x: slider._inset
        width: slider._trackW
        height: Theme.sliderTrack
        radius: Theme.sliderTrack / 2
        color: Theme.off
    }
    Rectangle {
        y: (slider.height - Theme.sliderTrack) / 2
        x: slider._inset
        width: Math.max(Theme.sliderTrack,
                        slider._thumbCentre - slider._inset)
        height: Theme.sliderTrack
        radius: Theme.sliderTrack / 2
        // Disabled fill is muted grey, still distinct from the
        // Theme.off track (disabledFill would match it).
        color: slider.enabled ? Theme.accentFill : Theme.muted
    }
    // Detent ticks (positions set imperatively in _syncDetents:
    // delegate bindings to outer ids are the Qt 6.4 unbound-inline
    // heap bug class, see DESIGN_ALIGNMENT_ALL.md §9). The Repeater
    // itself is Loader-built only when detents exist: most sliders
    // have none and carried an empty Repeater for nothing.
    Loader {
        id: detentLoader
        width: parent.width; height: parent.height
        active: slider._hasDetents
        onLoaded: slider._syncDetents()
        sourceComponent: Repeater {
            model: slider.detents
            delegate: Rectangle {
                id: detent
                required property var modelData
                width: 2
                height: 10
                radius: 1
                color: Theme.muted
                x: 0
                // y geometry, not an anchor: the delegate parent is
                // the Loader, whose height is the slider's.
                y: (parent.height - height) / 2
            }
        }
    }
    Rectangle {
        id: thumb
        width: Theme.sliderThumb
        height: Theme.sliderThumb
        radius: Theme.sliderThumb / 2
        color: "white"
        border.width: 1
        border.color: slider.enabled ? Theme.hairline : Theme.muted
        y: (slider.height - Theme.sliderThumb) / 2
        x: slider._thumbCentre - slider._inset
        scale: slider._thumbScale.value
        transformOrigin: Item.Center
    }
    // Value bubble: fades 100 ms in / 140 ms out, text is exact
    // every frame (never waits for the spring).
    Loader { // value bubble, built only while (fading) visible
        active: slider.showBubble && slider._bubbleOpacity > 0.01
        y: -28
        // x gated on active: the clamp re-ran on every thumb tick
        // even while the bubble did not exist.
        x: active ? Math.max(0, Math.min(slider.width - width,
                                slider._thumbCentre - width / 2)) : 0
        sourceComponent: Rectangle {
            opacity: slider._bubbleOpacity
            width: Math.min(slider.width,
                            bubbleText.implicitWidth + 16)
            height: 22
            radius: 11
            // panelColor, not glassStrong: the bubble text
            // ghosted over busy content (tooltip precedent).
            color: Theme.panelColor
            border.width: 1
            border.color: Theme.hairline
            Text {
                id: bubbleText
                x: (parent.width - width) / 2
                y: (parent.height - height) / 2
                // Cached string (same text): _format ran a second
                // time per drag tick here on top of onValueChanged.
                width: Math.max(0, parent.width - 12)
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignHCenter
                text: slider._a11yText
                color: Theme.text
                font.family: Theme.font
                font.pixelSize: Theme.subhead
                font.weight: Font.DemiBold
            }
        }
    }
    // Focus ring direct (SidebarItem precedent): Loader creation
    // on focus added a frame of latency to keyboard navigation.
    Rectangle {
        x: -Theme.focusRingOffset; y: -Theme.focusRingOffset
        width: slider.width + Theme.focusRingOffset * 2
        height: slider.height + Theme.focusRingOffset * 2
        visible: slider.activeFocus && slider.enabled
                 && Theme.keyboardFocus
        radius: height / 2
        color: "transparent"
        border.width: Theme.focusRingWidth
        border.color: Theme.focusRing
    }

    MouseArea {
        width: parent.width; height: parent.height
        enabled: slider.enabled
        onPressed: mouse => {
            Theme.keyboardFocus = false
            if (!slider.activeFocus) slider.forceActiveFocus()
            slider._dragging = true
            slider._thumbScale.setTarget(1.08)
            // Guarded: writing response re-derives the spring's
            // omega/zeta constants even when unchanged.
            if (slider._bubbleO.response !== 0.10)
                slider._bubbleO.response = 0.10
            slider._bubbleO.setTarget(1)
            slider._dragTo(mouse.x)
        }
        onPositionChanged: mouse => {
            if (pressed)
                slider._dragTo(mouse.x)
        }
        onReleased: slider._endDrag()
        onCanceled: slider._endDrag()
        onWheel: wheel => {
            if (!slider.enabled)
                return
            // Horizontal wheels report angleDelta.x; a zero delta
            // (trackpad jitter) used to step DOWN by one.
            var delta = wheel.angleDelta.y !== 0
                      ? wheel.angleDelta.y : wheel.angleDelta.x
            // Trackpads report pixelDelta with angleDelta 0: the
            // wheel was dead over sliders on precision touchpads.
            if (delta === 0)
                delta = wheel.pixelDelta.y !== 0
                      ? wheel.pixelDelta.y : wheel.pixelDelta.x
            if (delta === 0)
                return
            var dir = delta > 0 ? 1 : -1
            slider._setValue(slider.value + dir * slider._step, false)
            // Consumed: the page behind must not scroll while the
            // slider under the pointer is being adjusted.
            wheel.accepted = true
        }
    }
    // Release/cancel shared tail (was duplicated verbatim).
    function _endDrag() {
        slider._dragging = false
        slider._detentHeld = NaN
        slider._thumbScale.setTarget(1)
        if (slider._bubbleO.response !== 0.14)
            slider._bubbleO.response = 0.14
        slider._bubbleO.setTarget(0)
    }
    function _dragTo(mx) {
        if (!slider.enabled) return
        var frac = Math.max(0, Math.min(1,
            (mx - slider._inset) / Math.max(1, slider._trackW)))
        var v = slider.from + frac * slider._range
        // Magnetic detents: snap within 3 px, break free past 6 px
        // (hysteresis so hovering on a detent never flickers).
        // Detent math only when detents exist: most sliders have
        // none and paid pxPerUnit + isNaN checks per drag tick.
        if (!slider._hasDetents) {
            slider._setValue(v, true)
            return
        }
        var pxPerUnit = slider._trackW
                      / Math.max(1e-9, Math.abs(slider._range))
        if (!isNaN(slider._detentHeld)) {
            if (Math.abs(v - slider._detentHeld) * pxPerUnit > 6)
                slider._detentHeld = NaN
            else
                v = slider._detentHeld
        }
        if (isNaN(slider._detentHeld)) {
            var detents = slider.detents
            for (var i = 0; i < detents.length; ++i) {
                if (Math.abs(v - detents[i]) * pxPerUnit <= 3) {
                    slider._detentHeld = detents[i]
                    v = detents[i]
                    break
                }
            }
        }
        slider._setValue(v, true)
    }
    // One key handler (was three).
    Keys.onPressed: event => {
        Theme.keyboardFocus = true
        if (!slider.enabled) return // focus can outlive enabled
        // At the bound, Up/Down stay unaccepted so SettingsRow
        // row-nav (or a scroller) still gets the key.
        var handled = false
        if (event.key === Qt.Key_Left || event.key === Qt.Key_Down)
            handled = slider._setValue(slider.value - slider._step, false)
        else if (event.key === Qt.Key_Right || event.key === Qt.Key_Up)
            handled = slider._setValue(slider.value + slider._step, false)
        else if (event.key === Qt.Key_PageUp)
            handled = slider._setValue(slider.value + slider._step * 10, false)
        else if (event.key === Qt.Key_PageDown)
            handled = slider._setValue(slider.value - slider._step * 10, false)
        else if (event.key === Qt.Key_Home)
            // Home/End are min/max (Qt control grammar), not
            // from/to: a reversed range inverted them.
            handled = slider._setValue(slider._lo, false)
        else if (event.key === Qt.Key_End)
            handled = slider._setValue(slider._hi, false)
        else
            return
        if (handled) event.accepted = true
    }
    function stepForTest(dtMs) {
        slider._spring.stepForTest(dtMs)
        slider._thumbScale.stepForTest(dtMs)
        slider._bubbleO.stepForTest(dtMs)
    }
    // QA hook: show bubble without a pointer (screenshots).
    function showBubbleForTest() {
        slider._bubbleO.jumpTo(1)
    }

}
