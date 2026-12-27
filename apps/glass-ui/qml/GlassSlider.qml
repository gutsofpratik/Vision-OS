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
// batch1087 (Testing1084 F1-F10): explicit percent contract,
// step/detent snap on every path, AT increase/decrease, wheel
// accumulation with end pass-through, Up/Down + RTL keys,
// Esc-cancel drag, thumb grab offset + page-toward-click +
// double-click reset, flipping PlainText bubble, finite/range
// validation, cleaned detents, hover + token focus ring.
Item {
    id: slider
    property real from: 0
    property real to: 1
    property real value: 0.5
    property real step: 0           // 0 = (to-from)/20 for keys/wheel
    property var detents: []        // values with magnetic snap (C11)
    property bool showBubble: true
    property string suffix: "%"
    // F1: "%" alone never scales. percentMode is the contract:
    // "" raw value+suffix (0..100 %, GiB, x), "range" fraction
    // of range x100 (0..1 volume), "value" value x100 (signed
    // -1..1 Photos adjust, 0.01..1 brightness).
    property string percentMode: ""
    property int decimals: 0
    // Double-click reset target; NaN = no default, no reset.
    property real defaultValue: NaN
    // enabled is Item.enabled: ancestor disable propagates.
    property string label: ""
    property bool reduceMotion: Theme.reduceMotion
    signal moved(real value)

    implicitWidth: 220
    implicitHeight: 28
    opacity: 1 // disabled desaturates via tokens below, not blanket fade
    activeFocusOnTab: slider.enabled
    Accessible.role: Accessible.Slider
    Accessible.name: slider.label !== "" ? slider.label : qsTr("Slider")
    Accessible.focusable: slider.enabled
    Accessible.description: slider._a11yText
    Accessible.onIncreaseAction: if (slider.enabled) {
        slider._setValue(slider._value + slider._step, false)
        slider._showBubble()
    }
    Accessible.onDecreaseAction: if (slider.enabled) {
        slider._setValue(slider._value - slider._step, false)
        slider._showBubble()
    }
    onEnabledChanged: if (!slider.enabled) {
        slider._dragging = false
        slider._detentHeld = NaN
        slider._wheelAccum = 0
        slider._thumbScale.setTarget(1)
        slider._bubbleO.setTarget(0)
        // F10: never leave focus on a dead control.
        if (slider.activeFocus)
            slider.focus = false
    }

    // F8: one normalisation point. Inverted from>to swaps,
    // non-finite bounds fall back, external value is clamped
    // for display/AT without writing back over a caller binding.
    function _clean(v, fallback) {
        return (typeof v === "number" && isFinite(v)) ? v : fallback
    }
    readonly property real _fromC: slider._clean(slider.from, 0)
    readonly property real _toC: slider._clean(slider.to, 1)
    readonly property real _lo: Math.min(slider._fromC, slider._toC)
    readonly property real _hi: Math.max(slider._fromC, slider._toC)
    readonly property real _range: slider._hi - slider._lo
    readonly property real _value: Math.max(slider._lo,
        Math.min(slider._hi, slider._clean(slider.value, slider._lo)))
    readonly property int _decimals: Math.max(0,
        Math.min(6, Math.round(slider._clean(slider.decimals, 0))))
    readonly property real _step: slider.step > 0
        && isFinite(slider.step) ? slider.step
        : slider._range / 20
    readonly property real _pageStep: Math.max(slider._step,
                                               slider._range / 10)
    // Displayed value: exact while dragging; spring tail for
    // keyboard/wheel/programmatic changes (90 ms, 27-C12).
    readonly property real _display: slider._spring.value
    property bool _dragging: false
    property real _detentHeld: NaN
    property real _preDragValue: NaN
    property real _grabOffset: 0
    property bool _trackDrag: false
    property real _dragStartX: 0
    property real _dragStartValue: 0
    property real _wheelAccum: 0
    property bool _bubbleBelow: false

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
    readonly property real _bubbleOpacity: slider._bubbleO.value
    property GlassSpring _bubbleO: GlassSpring {
        response: 0.10
        epsilon: 0.002
        reduceMotion: slider.reduceMotion
    }
    // F9: detents filtered to finite in-range values, deduped,
    // sorted; ticks thinned to at most 64 so they never merge
    // into a solid bar. Snap uses the full cleaned list.
    function _cleanDetents(list) {
        var out = []
        if (!list)
            return out
        for (var i = 0; i < list.length; ++i) {
            var d = list[i]
            if (typeof d !== "number" || !isFinite(d)
                    || d < slider._lo || d > slider._hi)
                continue
            if (out.indexOf(d) < 0)
                out.push(d)
        }
        out.sort(function(a, b) { return a - b })
        return out
    }
    readonly property var _detents: slider._cleanDetents(slider.detents)
    readonly property var _tickDetents: {
        var d = slider._detents
        if (d.length <= 64)
            return d
        var out = []
        for (var i = 0; i < 64; ++i)
            out.push(d[Math.round(i * (d.length - 1) / 63)])
        return out
    }
    readonly property bool _hasDetents: slider._detents.length > 0
    readonly property real _trackW: Math.max(0, slider.width - 20)
    readonly property real _bubbleMaxW: Math.max(48,
        Math.min(220, slider.width))

    function _frac(v) {
        return slider._range === 0 ? 0
            : Math.max(0, Math.min(1, (v - slider._lo) / slider._range))
    }
    function _thumbX(v) {
        return 10 + slider._frac(v) * slider._trackW
    }
    readonly property real _thumbCentre: slider._range === 0 ? 10
        : 10 + Math.max(0, Math.min(1,
              (slider._display - slider._lo) / slider._range))
              * slider._trackW
    property string _a11yText: ""
    property real _a11yShown: NaN
    readonly property real _decFactor: Math.pow(10, slider._decimals)
    function _shown() {
        if (slider.percentMode === "range")
            return slider._frac(slider._value) * 100
        if (slider.percentMode === "value")
            return slider._value * 100
        return slider._value
    }
    function _refreshA11y() {
        var shown = slider._shown()
        var rounded = (shown < 0 ? -1 : 1)
            * Math.round(Math.abs(shown) * slider._decFactor)
        var key = rounded === 0 ? (shown < 0 ? -0.5 : 0.5) : rounded
        if (key === slider._a11yShown)
            return
        slider._a11yShown = key
        slider._a11yText = shown.toFixed(slider._decimals) + slider.suffix
    }
    // F2: step grid anchored at the low end; the exact high end
    // stays reachable even when it is off-grid.
    function _snapStep(v) {
        if (!(slider.step > 0) || !isFinite(slider.step)
                || slider._range === 0)
            return v
        if (v >= slider._hi)
            return slider._hi
        if (v <= slider._lo)
            return slider._lo
        return slider._lo
            + Math.round((v - slider._lo) / slider.step) * slider.step
    }
    // F2/F9: detent snap shared by keys/wheel/AT. Threshold is
    // the smaller of 3px-equivalent and 40% of a step, so a key
    // step away from a detent always escapes it.
    function _snapDetent(v) {
        if (!slider._hasDetents || slider._range === 0)
            return v
        var px = slider._trackW / slider._range
        var tol = Math.min(px > 0 ? 3 / px : 0, slider._step * 0.4)
        if (tol <= 0)
            return v
        var best = v
        var bestDist = tol
        for (var i = 0; i < slider._detents.length; ++i) {
            var dist = Math.abs(v - slider._detents[i])
            if (dist <= bestDist) {
                bestDist = dist
                best = slider._detents[i]
            }
        }
        return best
    }
    function _setValue(v, fromDrag) {
        v = slider._clean(v, slider._value)
        v = Math.max(slider._lo, Math.min(slider._hi, v))
        // Drag already applied its hysteresis detent snap.
        if (!fromDrag)
            v = slider._snapDetent(v)
        v = slider._snapStep(v)
        v = Math.max(slider._lo, Math.min(slider._hi, v))
        if (v !== slider.value) {
            slider.value = v
            slider.moved(v)       // commits same frame as input
        }
        if (fromDrag || slider.reduceMotion) {
            slider._spring.jumpTo(v)
        } else {
            slider._spring.setTarget(v)
        }
        slider._refreshA11y()
    }
    function _showBubble() {
        if (!slider.showBubble || !slider.enabled)
            return
        // F7: flip below when there is no room above in window
        // space (slider at a sheet/pane top).
        var top = slider.mapToItem(null, 0, 0).y
        slider._bubbleBelow = top < 34
        if (slider._bubbleO.response !== 0.10)
            slider._bubbleO.response = 0.10
        slider._bubbleO.setTarget(1)
        if (!slider._dragging)
            bubbleHide.restart()
    }
    Timer {
        id: bubbleHide
        interval: 900
        onTriggered: if (!slider._dragging) {
            if (slider._bubbleO.response !== 0.14)
                slider._bubbleO.response = 0.14
            slider._bubbleO.setTarget(0)
        }
    }
    onSuffixChanged: { slider._a11yShown = NaN; slider._refreshA11y() }
    onPercentModeChanged: { slider._a11yShown = NaN; slider._refreshA11y() }
    onFromChanged: { slider._a11yShown = NaN; slider._refreshA11y() }
    onToChanged: { slider._a11yShown = NaN; slider._refreshA11y() }
    onDecimalsChanged: { slider._a11yShown = NaN; slider._refreshA11y() }
    onValueChanged: {
        slider._refreshA11y()
        if (!slider._dragging
                && Math.abs(slider._spring.target - slider._value) > 1e-9)
            slider._spring.setTarget(slider._value)
    }
    function _syncDetents() {
        var repeater = detentLoader.item
        if (!repeater)
            return
        for (var i = 0; i < slider._tickDetents.length; ++i) {
            var tick = repeater.itemAt(i)
            if (tick)
                tick.x = slider._thumbX(slider._tickDetents[i]) - 1
        }
    }
    property bool _detentQueued: false
    function _runDetents() {
        slider._detentQueued = false; slider._syncDetents()
    }
    onWidthChanged: {
        if (!slider._hasDetents || slider._detentQueued) return
        slider._detentQueued = true
        Qt.callLater(slider._runDetents)
    }
    onDetentsChanged: slider._syncDetents()
    Component.onCompleted: {
        slider._refreshA11y()
        slider._syncDetents()
        slider._spring.jumpTo(slider._value)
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
               ? Qt.rgba(Theme.text.r, Theme.text.g, Theme.text.b,
                         dragArea.containsMouse || slider._dragging
                         ? (Theme.dark ? 0.95 : 0.70)
                         : (Theme.dark ? 0.85 : 0.55))
               : Theme.disabledFill
    }
    Loader {
        id: detentLoader
        anchors.fill: parent
        active: slider._hasDetents
        onLoaded: slider._syncDetents()
        sourceComponent: Repeater {
            model: slider._tickDetents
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
    // Batch77 knob shadow recipe (see git history): disabled
    // thumb is a near-transparent capsule, no shadow.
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
    // every frame (never waits for the spring). Frosted
    // near-opaque sliderBubbleGlass so the value never ghosts
    // on Clear glass over a bright wallpaper patch; Clear stays
    // truly clear on chrome/sidebar, this is a readout pill.
    Loader {
        id: bubbleLoader
        active: slider.showBubble && slider._bubbleOpacity > 0.01
        y: slider._bubbleBelow ? slider.height + 6 : -28
        x: bubbleLoader.active
           ? Math.max(0, Math.min(slider.width - bubbleLoader.width,
                                  slider._thumbCentre
                                  - bubbleLoader.width / 2)) : 0
        sourceComponent: Item {
            opacity: slider._bubbleOpacity
            width: Math.min(slider._bubbleMaxW,
                            bubbleText.implicitWidth + 16)
            height: 22
            // No bubble shadow (Pratik Dec 24).
            Rectangle {
                anchors.fill: parent
                radius: 11
                color: Theme.sliderBubbleGlass
                border.width: 1
                border.color: Theme.hairline
            }
            Text {
                id: bubbleText
                anchors.centerIn: parent
                width: Math.min(implicitWidth, slider._bubbleMaxW - 16)
                text: slider._a11yText
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: Theme.text
                font.family: Theme.font
                font.pixelSize: Theme.subhead
                font.weight: Font.DemiBold
            }
        }
    }
    Rectangle {
        anchors.fill: parent
        anchors.margins: -Theme.focusRingOffset
        visible: slider.activeFocus && slider.enabled
                 && Theme.keyboardNavigation
        radius: height / 2
        color: "transparent"
        border.width: Math.max(1, Theme.focusRingWidth)
        border.color: Theme.focusRing
    }

    MouseArea {
        id: dragArea
        anchors.fill: parent
        // Taller hit area than the 28px row (F10), same width.
        anchors.topMargin: -6
        anchors.bottomMargin: -6
        preventStealing: true // Flickable panes must not eat the drag
        enabled: slider.enabled
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton // right/middle fall through
        cursorShape: Qt.ArrowCursor
        onPressed: mouse => {
            Theme.noteMouseFocus()
            slider.forceActiveFocus()
            slider._dragging = true
            slider._preDragValue = slider._value
            slider._thumbScale.setTarget(1.08)
            slider._showBubble()
            // F6: grabbing the thumb keeps the grab offset (no
            // centre snap); pressing the track pages toward the
            // click, then drags relative to the press point.
            if (Math.abs(mouse.x - slider._thumbCentre) <= 12) {
                slider._trackDrag = false
                slider._grabOffset = mouse.x - slider._thumbCentre
            } else {
                slider._trackDrag = true
                slider._dragStartX = mouse.x
                slider._pageToward(mouse.x)
                slider._dragStartValue = slider._value
            }
        }
        onPositionChanged: mouse => {
            if (dragArea.pressed)
                slider._dragTo(mouse.x)
        }
        onReleased: slider._endDrag()
        onCanceled: slider._endDrag()
        onDoubleClicked: mouse => {
            if (isFinite(slider.defaultValue)) {
                slider._setValue(slider.defaultValue, false)
                slider._showBubble()
            }
        }
        onWheel: wheel => {
            if (!slider.enabled)
                return
            // F4: horizontal/zero-delta events are not ours.
            if (wheel.angleDelta.y === 0 && wheel.pixelDelta.y === 0)
                return
            var fine = (wheel.modifiers & Qt.ShiftModifier)
                    || (wheel.modifiers & Qt.AltModifier)
            var unit = slider._step * (fine ? 0.1 : 1)
            // Trackpad pixelDelta accumulates (40px = one step);
            // discrete angleDelta accumulates to a 120 notch.
            var delta = wheel.pixelDelta.y !== 0
                ? wheel.pixelDelta.y / 40
                : wheel.angleDelta.y / 120
            var dir = delta > 0 ? 1 : -1
            // At the end in that direction, let the pane scroll.
            if (slider._atEnd(dir)) {
                slider._wheelAccum = 0
                return
            }
            slider._wheelAccum += delta
            var steps = Math.trunc(slider._wheelAccum)
            if (steps !== 0) {
                slider._wheelAccum -= steps
                slider._setValue(slider._value + steps * unit, false)
                slider._showBubble()
            }
            wheel.accepted = true
        }
    }
    function _atEnd(dir) {
        return dir > 0 ? slider._value >= slider._hi
                       : slider._value <= slider._lo
    }
    function _pageToward(mx) {
        var targetX = slider._thumbCentre
        if (mx > targetX)
            slider._setValue(slider._value + slider._pageStep, true)
        else if (mx < targetX)
            slider._setValue(slider._value - slider._pageStep, true)
    }
    function _endDrag() {
        slider._dragging = false
        slider._detentHeld = NaN
        slider._preDragValue = NaN
        slider._thumbScale.setTarget(
            dragArea.containsMouse && slider.enabled ? 1.04 : 1)
        bubbleHide.restart()
    }
    function _dragTo(mx) {
        if (!slider.enabled) return
        var v
        if (slider._trackDrag) {
            var dFrac = (mx - slider._dragStartX)
                / Math.max(1, slider._trackW)
            v = slider._dragStartValue + dFrac * slider._range
        } else {
            var frac = Math.max(0, Math.min(1,
                (mx - slider._grabOffset - 10)
                / Math.max(1, slider._trackW)))
            v = slider._lo + frac * slider._range
        }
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
            var detents = slider._detents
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
    onActiveFocusChanged: if (slider.activeFocus) Theme.noteFocusArrival()
    Keys.onPressed: event => {
        Theme.noteKeyboard()
        if (!slider.enabled) return
        // F5: Esc mid-drag restores the pre-drag value.
        if (event.key === Qt.Key_Escape && slider._dragging) {
            if (isFinite(slider._preDragValue))
                slider._setValue(slider._preDragValue, true)
            slider._endDrag()
            event.accepted = true
            return
        }
        var rtl = LayoutMirroring.enabled
        if (event.key === Qt.Key_Left)
            slider._setValue(slider._value
                + (rtl ? slider._step : -slider._step), false)
        else if (event.key === Qt.Key_Right)
            slider._setValue(slider._value
                + (rtl ? -slider._step : slider._step), false)
        else if (event.key === Qt.Key_Up)
            slider._setValue(slider._value + slider._step, false)
        else if (event.key === Qt.Key_Down)
            slider._setValue(slider._value - slider._step, false)
        else if (event.key === Qt.Key_PageUp)
            slider._setValue(slider._value + slider._pageStep, false)
        else if (event.key === Qt.Key_PageDown)
            slider._setValue(slider._value - slider._pageStep, false)
        else if (event.key === Qt.Key_Home)
            slider._setValue(slider._lo, false)
        else if (event.key === Qt.Key_End)
            slider._setValue(slider._hi, false)
        else if (event.key === Qt.Key_Space
                 || event.key === Qt.Key_Return
                 || event.key === Qt.Key_Enter) {
            slider._showBubble() // feedback, no value change
            event.accepted = true
            return
        } else
            return
        slider._showBubble()
        event.accepted = true
    }
    // Hover affordance (F10): thumb grows a touch, fill deepens.
    Connections {
        target: dragArea
        function onContainsMouseChanged() {
            if (!slider._dragging && slider.enabled)
                slider._thumbScale.setTarget(
                    dragArea.containsMouse ? 1.04 : 1)
        }
    }
    function stepForTest(dtMs) {
        slider._spring.stepForTest(dtMs)
        slider._thumbScale.stepForTest(dtMs)
        slider._bubbleO.stepForTest(dtMs)
    }
    function showBubbleForTest() {
        slider._bubbleO.jumpTo(1)
    }
}
