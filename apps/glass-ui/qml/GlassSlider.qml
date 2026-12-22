// NO pragma ComponentBehavior: Bound here (GlassWindow/GlassIcon
// trap): on Qt 6.4 a Loader cannot instantiate ANY bound
// sourceComponent -- "Cannot instantiate bound component outside
// its creation context", item stays null. Under Bound the detent ticks and
// the value bubble
// silently never existed. Unbound, Loader captures of slider.*
// work and delegates' required modelData/index still bind.
// Accesses stay id-qualified; the captures are what qmllint calls
// unqualified without Bound, so silence only that check.
// qmllint disable unqualified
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
    // enabled is Item.enabled: ancestor disable propagates.
    property string label: ""
    property bool reduceMotion: Theme.reduceMotion
    signal moved(real value)

    implicitWidth: 220
    implicitHeight: 28
    opacity: 1 // disabled desaturates via tokens below, not blanket fade
    activeFocusOnTab: slider.enabled
    Accessible.role: Accessible.Slider
    Accessible.name: slider.label
    Accessible.focusable: slider.enabled
    Accessible.description: slider._a11yText
    onEnabledChanged: if (!slider.enabled) {
        slider._dragging = false
        slider._detentHeld = NaN
        slider._thumbScale.setTarget(1)
        slider._bubbleO.setTarget(0)
    }

    readonly property real _range: slider.to - slider.from
    readonly property real _step: slider.step > 0 ? slider.step
        : slider._range / 20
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
    readonly property bool _hasDetents: slider.detents.length > 0
    readonly property real _trackW: slider.width - 20
    readonly property bool _percent: slider.suffix === "%"
                                     && slider._range <= 1

    function _frac(v) {
        return slider._range === 0 ? 0
            : Math.max(0, Math.min(1, (v - slider.from) / slider._range))
    }
    function _thumbX(v) {
        return 10 + slider._frac(v) * slider._trackW
    }
    // One cached centre per frame, arithmetic inlined: fill width,
    // thumb x and bubble x each used to re-run _thumbX(_display)
    // (two JS calls) on every spring tick.
    readonly property real _thumbCentre: slider._range === 0 ? 10
        : 10 + Math.max(0, Math.min(1,
              (slider._display - slider.from) / slider._range))
              * slider._trackW
    // Cached a11y string, gated numerically: _format (toFixed +
    // concat) ran on every drag tick even when the rounded text
    // was unchanged. Compare the rounded shown value as a number
    // (sign-aware, matching toFixed's half-away-from-zero) and
    // only format when it actually moves.
    property string _a11yText: ""
    property real _a11yShown: NaN
    readonly property real _decFactor: Math.pow(10, slider.decimals)
    function _refreshA11y() {
        var shown = slider._percent ? slider.value * 100 : slider.value
        var rounded = (shown < 0 ? -1 : 1)
            * Math.round(Math.abs(shown) * slider._decFactor)
        // -0 formats as "-0" but === 0: sign sentinel for zero.
        var key = rounded === 0 ? (shown < 0 ? -0.5 : 0.5) : rounded
        if (key === slider._a11yShown)
            return
        slider._a11yShown = key
        // Format from the already-computed shown value: the old
        // _format() re-ran the percent multiply per refresh.
        slider._a11yText = shown.toFixed(slider.decimals) + slider.suffix
    }
    function _setValue(v, fromDrag) {
        v = Math.max(slider.from, Math.min(slider.to, v))
        if (v !== slider.value) {
            slider.value = v
            slider.moved(v)       // commits same frame as input
        }
        if (fromDrag || slider.reduceMotion) {
            slider._spring.jumpTo(v)
        } else {
            slider._spring.setTarget(v)
        }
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
                && Math.abs(slider._spring.target - slider.value) > 1e-9)
            slider._spring.setTarget(slider.value)
    }
    function _syncDetents() {
        var repeater = detentLoader.item
        if (!repeater)
            return
        for (var i = 0; i < slider.detents.length; ++i) {
            var tick = repeater.itemAt(i)
            if (tick)
                tick.x = slider._thumbX(slider.detents[i]) - 1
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
        slider._spring.jumpTo(slider.value)
        slider._thumbScale.jumpTo(1)
        slider._bubbleO.jumpTo(0)
    }

    // Track + fill (fill ends at thumb centre, radius-capped).
    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        x: 10
        width: slider._trackW
        height: 6
        radius: 3
        color: Theme.off
    }
    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        x: 10
        width: Math.max(6, slider._thumbCentre - 10)
        height: 6
        radius: 3
        // Neutral ink fill, never accent blue (mac zoom/volume
        // sliders; blue track read as a focus/selection slab).
        color: slider.enabled
               ? (Theme.dark ? Qt.rgba(1,1,1,0.85) : Qt.rgba(0,0,0,0.55))
               : Theme.disabledFill
    }
    // Detent ticks (positions set imperatively in _syncDetents:
    // delegate bindings to outer ids are the Qt 6.4 unbound-inline
    // heap bug class, see DESIGN_ALIGNMENT_ALL.md §9). The Repeater
    // itself is Loader-built only when detents exist: most sliders
    // have none and carried an empty Repeater for nothing.
    Loader {
        id: detentLoader
        anchors.fill: parent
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
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }
    // Batch77: white thumb carried only its hairline border
    // (Light black 0.15) on the pale grouped card (243 vs knob
    // 255, same study wallpaper), top/bottom edge washed out.
    // Same knobShadow underside recipe SliderLike/DeskSlider
    // got in batch72/76, sized to the thumb, scaling with it.
    // Disabled thumb is a near-transparent capsule: no shadow,
    // or the ghost knob would read as a dark blob.
    Rectangle {
        width: thumb.width; height: thumb.height; radius: height / 2
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: 2
        x: thumb.x; color: Theme.knobShadow
        opacity: slider.enabled ? Theme.knobShadowOpacity : 0
        scale: slider._thumbScale.value
        transformOrigin: Item.Center
    }
    Rectangle {
        id: thumb
        width: 20
        height: 20
        radius: 10
        color: slider.enabled ? "white" : Theme.disabledCapsule
        border.width: 1
        border.color: Theme.hairline
        anchors.verticalCenter: parent.verticalCenter
        x: slider._thumbCentre - 10
        scale: slider._thumbScale.value
        transformOrigin: Item.Center
    }
    // Value bubble: fades 100 ms in / 140 ms out, text is exact
    // every frame (never waits for the spring).
    Loader { // value bubble, built only while (fading) visible
        id: bubbleLoader
        active: slider.showBubble && slider._bubbleOpacity > 0.01
        y: -28
        // x gated on active: the clamp re-ran on every thumb tick
        // even while the bubble did not exist.
        x: bubbleLoader.active
           ? Math.max(0, Math.min(slider.width - bubbleLoader.width,
                                  slider._thumbCentre
                                  - bubbleLoader.width / 2)) : 0
        sourceComponent: Item {
            opacity: slider._bubbleOpacity
            width: bubbleText.implicitWidth + 16
            height: 22
            // Contact shadow (batch81): the bubble is the last
            // menuGlass floating pill with none -- fill is ~the
            // content surface in both appearances (light white
            // on 255, dark ~38 on 38, study-wallpaper harness),
            // so hairline-only read flat pasted-on while menu,
            // popover and tooltip (batch80) all cast
            // Theme.shadowSoft. Same recipe, pill-sized at the
            // contact offset; fades with the bubble opacity.
            Rectangle {
                anchors.fill: parent
                anchors.topMargin: Theme.shadowContactY
                anchors.bottomMargin: -Theme.shadowContactY
                radius: 11
                color: Theme.shadowSoft
                opacity: Theme.shadowContactOpacity
            }
            Rectangle {
                anchors.fill: parent
                radius: 11
                color: Theme.menuGlass
                border.width: 1
                border.color: Theme.hairline
            }
            Text {
                id: bubbleText
                anchors.centerIn: parent
                // Cached string (same text): _format ran a second
                // time per drag tick here on top of onValueChanged.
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
        anchors.fill: parent
        anchors.margins: -3
        visible: slider.activeFocus && slider.enabled
                 && Theme.keyboardNavigation
        radius: 17
        color: "transparent"
        border.width: 2
        border.color: Theme.focusRing
    }

    MouseArea {
        id: dragArea
        anchors.fill: parent
        preventStealing: true // Flickable panes must not eat the drag
        enabled: slider.enabled
        cursorShape: Qt.ArrowCursor
        onPressed: mouse => {
            Theme.noteMouseFocus()
            slider.forceActiveFocus()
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
            if (dragArea.pressed)
                slider._dragTo(mouse.x)
        }
        onReleased: slider._endDrag()
        onCanceled: slider._endDrag()
        onWheel: wheel => {
            if (!slider.enabled)
                return
            var dir = wheel.angleDelta.y > 0 ? 1 : -1
            slider._setValue(slider.value + dir * slider._step, false)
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
            (mx - 10) / Math.max(1, slider._trackW)))
        var v = slider.from + frac * slider._range
        // Magnetic detents: snap within 3 px, break free past 6 px
        // (hysteresis so hovering on a detent never flickers).
        // Detent math only when detents exist: most sliders have
        // none and paid pxPerUnit + isNaN checks per drag tick.
        if (!slider._hasDetents) {
            slider._setValue(v, true)
            return
        }
        var pxPerUnit = slider._trackW / Math.max(1e-9, slider._range)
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
    // One key handler (was three). Focus ring must return for
    // keyboard use after mouse use (frontend117, testing118):
    // slider was the only keyboard-operable control missing the
    // noteFocusArrival/noteKeyboard pair Toggle/Segmented have,
    // so Theme.keyboardNavigation stayed false and the ring
    // never showed while arrow-keying.
    onActiveFocusChanged: if (slider.activeFocus) Theme.noteFocusArrival()
    Keys.onPressed: event => {
        Theme.noteKeyboard()
        if (!slider.enabled) return // focus can outlive enabled
        if (event.key === Qt.Key_Left)
            slider._setValue(slider.value - slider._step, false)
        else if (event.key === Qt.Key_Right)
            slider._setValue(slider.value + slider._step, false)
        else if (event.key === Qt.Key_PageUp)
            slider._setValue(slider.value + slider._step * 10, false)
        else if (event.key === Qt.Key_PageDown)
            slider._setValue(slider.value - slider._step * 10, false)
        else if (event.key === Qt.Key_Home)
            slider._setValue(slider.from, false)
        else if (event.key === Qt.Key_End)
            slider._setValue(slider.to, false)
        else
            return
        event.accepted = true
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
