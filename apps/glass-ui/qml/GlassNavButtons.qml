import QtQuick
import QtQuick.Window
// THE back/forward pair (Pratik Dec 23: "what the fuck is this
// back button"). Frame grammar f-0232/f-1486: ONE white glass
// capsule, two thin stroke chevrons, no divider, title ~12px
// after the capsule on the same centre line. Disabled chevron
// goes pale (Theme.disabledGlyph), capsule unchanged, no hover,
// no tooltip. Single-back sites set showForward: false and get
// the same capsule with one chevron - never a text "‹ Back".
// Usage: GlassNavButtons { canBack: model.canGoBack
//                          canForward: model.canGoForward
//                          onBack: model.goBack()
//                          onForward: model.goForward() }
//
// Press/focus grammar (batch342): chevrons are local, not
// GlassIconButton -- that shared button fires Space/Return on
// key-down and auto-repeats, so holding Space walked the whole
// history stack, drag-off kept the pressed paint, and a chevron
// that disabled/hid under focus (history exhausted, Mail/Photos
// visible toggle) stranded invisible focus that still fired.
// Here: Space/Return highlight on key-down, fire once on key-up,
// Esc/focus-loss/disable cancels, auto-repeat never fires,
// drag-off un-highlights and release-outside never fires, and
// focus moves to the usable sibling (or releases) the moment a
// chevron stops being usable. Blank labels fall back to
// Back/Forward so a chevron is never an unnamed button.
//
// batch642 (testing639 F1-F12): both default disabled until
// caller proves history; destination names tooltip + AT,
// disabled reason is AT description; long-press/right-click
// lists real history where supplied (Files/Settings only);
// side buttons + horizontal swipe navigate; RTL mirrors;
// focus moves to sibling/fallback, never vanishes. Ported
// onto the batch342 NavChevron (not GlassIconButton) so the
// press/focus grammar above is kept.
// batch1172 (testing1169): long-press no longer also
// navigates on release; swipe decays per gesture, reads
// pixelDelta, flips in RTL, one wheel owner; focus falls
// back to window content, never nowhere; whole capsule owns
// side/middle buttons; history opens from keyboard, rows
// sanitised/deduped/capped and resolved by id, not stale
// index; arrows walk chevrons, Esc returns focus, typing
// swallowed, Space+click cannot double-fire.
GlassGroup {
    id: root
    property bool canBack: false
    property bool canForward: false
    property bool showForward: true
    property string backLabel: qsTr("Back")
    property string forwardLabel: qsTr("Forward")
    property string backDestination: ""
    property string forwardDestination: ""
    property var backHistory: [] // [{label,id}] nearest first
    property var forwardHistory: []
    property bool toolTipAbove: false
    property bool keyboardFocusable: true
    property var focusFallback: null
    signal back()
    signal forward()
    signal backHistoryChosen(int index, string id)
    signal forwardHistoryChosen(int index, string id)
    pad: 2
    wheelSwallow: false // WheelHandler below is the one owner
    readonly property bool _rtl:
        Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.enabled: root._rtl
    LayoutMirroring.childrenInherit: true
    // Destination/label text is caller data (folder names):
    // strip control/bidi marks, collapse whitespace, cap length
    // so tooltip + AT never read raw newlines or a bidi spoof.
    function _cleanText(s) {
        var t = String(s === undefined || s === null ? "" : s)
            .replace(/[\u0000-\u001f\u007f\u200e\u200f\u202a-\u202e\u2066-\u2069]/g, " ")
            .replace(/\s+/g, " ").trim()
        return t.length > 80 ? t.substring(0, 79) + "\u2026" : t
    }
    readonly property string _backLabelClean: root._cleanText(root.backLabel)
    readonly property string _forwardLabelClean: root._cleanText(root.forwardLabel)
    readonly property string _backDestClean: root._cleanText(root.backDestination)
    readonly property string _forwardDestClean: root._cleanText(root.forwardDestination)
    readonly property string _backName:
        (root._backLabelClean.length > 0 ? root._backLabelClean : qsTr("Back"))
        + (root._backDestClean.length > 0
           ? qsTr(": %1").arg(root._backDestClean) : "")
        + (root.showForward && root._backLabelClean === root._forwardLabelClean
           && root._backDestClean === root._forwardDestClean
           ? qsTr(" (back)") : "")
    readonly property string _forwardName:
        (root._forwardLabelClean.length > 0 ? root._forwardLabelClean
                                      : qsTr("Forward"))
        + (root._forwardDestClean.length > 0
           ? qsTr(": %1").arg(root._forwardDestClean) : "")
        + (root.showForward && root._backLabelClean === root._forwardLabelClean
           && root._backDestClean === root._forwardDestClean
           ? qsTr(" (forward)") : "")
    // Focus never vanishes: no caller fallback -> window content.
    readonly property var _focusFallback: root.focusFallback
        ? root.focusFallback
        : (root.Window.window ? root.Window.window.contentItem : null)
    // Narrow pane: chevrons shrink (floor 22) instead of the
    // fixed 66/34 capsule clipping a chevron. Natural width
    // keeps the video 30x28 chevrons.
    // GlassGroup normally derives implicitWidth from its children. These
    // children shrink to fit the group, so their natural size must be
    // independent of the assigned width when showing/hiding the toolbar.
    implicitWidth: root.showForward ? 66 : 34
    readonly property real _chevronW: {
        var natural = root.implicitWidth
        if (root.width <= 0 || root.width >= natural) return 30
        return Math.min(30, Math.max(22,
            (root.width - (root.showForward ? 10 : 6))
            / (root.showForward ? 2 : 1)))
    }
    property var _histSnapshot: [] // ids as shown, for stale check
    property var _histMap: [] // menu row -> history index (-1 current)
    function _openHistory(backSide, item) {
        var hist = backSide ? root.backHistory : root.forwardHistory
        if (!hist || hist.length === 0) return
        var rows = [{ label: qsTr("Current location"), enabled: false }]
        var seen = {}, snapshot = [], map = [-1]
        var n = Math.min(hist.length, 24) // nearest 24; Files keeps 50
        for (var i = 0; i < n; i++) {
            var e = hist[i] || {}
            var label = root._cleanText(e.label)
            if (label.length === 0)
                label = qsTr("Location %1").arg(i + 1)
            if (seen[label]) { seen[label]++; label += " (" + seen[label] + ")" }
            else seen[label] = 1
            var id = (e.id === undefined || e.id === null) ? "" : String(e.id)
            rows.push({ label: label, id: id })
            snapshot.push(id); map.push(i)
        }
        root._histSnapshot = snapshot; root._histMap = map
        histMenu.model = rows
        histMenu._backSide = backSide
        var p = item.mapToItem(null, 0,
            root.toolTipAbove ? -6 : item.height + 6)
        var x = root._rtl ? p.x + item.width - histMenu.menuWidth : p.x
        var y = root.toolTipAbove ? p.y - histMenu.menuHeight : p.y
        histMenu.openAt(x, y)
    }
    function _resolveHistory(backSide, rowIndex, id) {
        var idx = (rowIndex >= 0 && rowIndex < root._histMap.length)
                  ? root._histMap[rowIndex] : -1
        if (idx < 0) return // current-location anchor row
        var hist = backSide ? root.backHistory : root.forwardHistory
        if (!hist) return
        var want = root._histSnapshot[idx]
        var cur = (idx < hist.length && hist[idx]
                   && hist[idx].id !== undefined && hist[idx].id !== null)
                  ? String(hist[idx].id) : ""
        if (cur !== want) {
            // Stack moved while menu was open: re-find by id,
            // drop the jump if it is gone -- never land by
            // stale index somewhere else.
            if (!want) return
            idx = hist.findIndex(function(e) {
                return e && e.id !== undefined && e.id !== null
                       && String(e.id) === want })
            if (idx < 0) return
        }
        if (backSide) root.backHistoryChosen(idx, want)
        else root.forwardHistoryChosen(idx, want)
    }
    property real _swipeAccum: 0
    property real _swipeAt: 0
    // data:, not a plain child: GlassGroup's default property
    // is row.children (Item list), so a bare WheelHandler
    // child failed the whole component load in every app
    // using nav buttons (Dec 26 store/settings).
    data: [
        WheelHandler {
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: event => {
                // Trackpads report pixelDelta, mice angleDelta.
                var raw = event.pixelDelta.x !== 0
                          ? event.pixelDelta.x : event.angleDelta.x
                var rawY = event.pixelDelta.x !== 0
                           ? event.pixelDelta.y : event.angleDelta.y
                if (Math.abs(raw) <= Math.abs(rawY)) return
                var now = Date.now()
                // Per-gesture: nudges minutes apart never sum.
                if (now - root._swipeAt > 400) root._swipeAccum = 0
                root._swipeAt = now
                var dx = root._rtl ? -raw : raw // follow the glyphs
                root._swipeAccum += dx
                if (root._swipeAccum > 60) {
                    root._swipeAccum = 0
                    if (root.canForward && root.showForward) root.forward()
                } else if (root._swipeAccum < -60) {
                    root._swipeAccum = 0
                    if (root.canBack) root.back()
                }
            }
        },
        // Whole capsule owns side/middle buttons: over padding
        // or a disabled chevron they navigate (or, middle, are
        // inert) instead of falling through to toolbar content.
        MouseArea {
            anchors.fill: parent; z: -1
            acceptedButtons: Qt.BackButton | Qt.ForwardButton
                             | Qt.MiddleButton
            onWheel: wheel => wheel.accepted = false
            onClicked: mouse => {
                if (mouse.button === Qt.BackButton && root.canBack)
                    root.back()
                else if (mouse.button === Qt.ForwardButton
                         && root.canForward && root.showForward)
                    root.forward()
            }
        }
    ]

    component NavChevron: Rectangle {
        id: btn
        property string icon: "chevron-left"
        property string label: ""
        property string fallback: ""
        property bool usable: true
        property var sibling: null
        property string description: ""
        property bool toolTipAbove: false
        property bool keyboardFocusable: true
        property var focusFallback: null
        property bool hasHistory: false
        property bool isBack: true
        property bool rtl: false
        property real chevronWidth: 30
        signal activated()
        signal longPressed()
        signal rightClicked()
        signal extraBack()
        signal extraForward()
        readonly property string _name: btn.label.trim().length > 0
                                        ? btn.label.trim() : btn.fallback
        // Ancestor visible/enabled walk: hiding the pair (Mail/
        // Photos) or disabling an ancestor must gate focus,
        // activation, ink and AT focusability, not just canBack.
        property bool _live: true
        property bool _ready: false
        readonly property bool _usable: btn.usable && btn._live
        // activeFocusOnTab flips through _syncTab(), never by
        // direct binding: releasing focus first avoids Qt's
        // "Cannot set activeFocusOnTab to false once item is
        // the active focus item" warning on disable/hide.
        property bool _tabFlag: true
        property bool _keyHeld: false
        property int _heldKey: 0
        property bool _suppressClick: false
        property real _holdProgress: 0
        implicitWidth: 30; implicitHeight: 28
        width: btn.chevronWidth; height: 28
        radius: Theme.radiusCard
        readonly property bool _pressedPaint: btn._usable
            && (btn._keyHeld
                || (area.pressed && area.containsMouse))
        scale: btn._pressedPaint && !Theme.reduceMotion
               ? Theme.pressScaleIcon : 1
        color: !btn._usable ? "transparent"
             : btn._pressedPaint ? Theme.sidebarSelectionHover
             : area.containsMouse ? Theme.hover : "transparent"
        border.color: btn.activeFocus && btn._usable
                      && Theme.keyboardNavigation
                      ? Theme.focusRing : "transparent"
        border.width: btn.activeFocus && btn._usable
                      && Theme.keyboardNavigation ? 2 : 0
        Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
        Behavior on scale { enabled: !Theme.reduceMotion
                            NumberAnimation { duration: Theme.pressMs
                                              easing.type: Easing.OutCubic } }
        activeFocusOnTab: btn._tabFlag
        function _computeLive() {
            var it = btn
            while (it) {
                if (!it.visible || !it.enabled) return false
                it = it.parent
            }
            return true
        }
        function _refreshLive() { btn._live = btn._computeLive() }
        property var _liveWatched: []
        function _rewireLive() {
            for (var n = 0; n < btn._liveWatched.length; n++) {
                btn._liveWatched[n].visibleChanged
                    .disconnect(btn._refreshLive)
                btn._liveWatched[n].enabledChanged
                    .disconnect(btn._refreshLive)
            }
            btn._liveWatched = []
            var it = btn
            while (it) {
                it.visibleChanged.connect(btn._refreshLive)
                it.enabledChanged.connect(btn._refreshLive)
                btn._liveWatched.push(it)
                it = it.parent
            }
            btn._refreshLive()
        }
        Component.onCompleted: {
            btn._ready = true; btn._rewireLive(); btn._syncTab()
        }
        onParentChanged: if (btn._ready) btn._rewireLive()
        Component.onDestruction: {
            for (var n = 0; n < btn._liveWatched.length; n++) {
                btn._liveWatched[n].visibleChanged
                    .disconnect(btn._refreshLive)
                btn._liveWatched[n].enabledChanged
                    .disconnect(btn._refreshLive)
            }
        }
        function _syncTab() {
            if (!btn._usable) {
                btn._keyHeld = false; btn._heldKey = 0
                if (btn.activeFocus) {
                    // Land on the sibling only if usable right
                    // now (fresh ancestor walk: an ancestor hide
                    // makes BOTH unusable, never ping-pong).
                    var s = btn.sibling
                    try {
                        if (s && s.visible && s.usable
                                && s.keyboardFocusable
                                && s._computeLive())
                            s.forceActiveFocus()
                        else if (btn.focusFallback
                                 && btn.focusFallback.visible
                                 && btn.focusFallback.enabled)
                            btn.focusFallback.forceActiveFocus()
                        else btn.focus = false
                    } catch (e) {}
                }
            }
            btn._tabFlag = btn._usable && btn.keyboardFocusable
        }
        on_UsableChanged: if (btn._ready) btn._syncTab()
        onKeyboardFocusableChanged: if (btn._ready) btn._syncTab()
        onActiveFocusChanged: {
            if (btn.activeFocus) Theme.noteFocusArrival()
            else { btn._keyHeld = false; btn._heldKey = 0 }
        }
        Keys.onPressed: event => {
            Theme.noteKeyboard()
            if (!btn._usable) return
            if (event.key === Qt.Key_Escape) {
                if (btn._keyHeld) {
                    btn._keyHeld = false; btn._heldKey = 0
                } else if (btn.focusFallback
                           && btn.focusFallback.visible
                           && btn.focusFallback.enabled)
                    btn.focusFallback.forceActiveFocus()
                else btn.focus = false
                event.accepted = true
            } else if (event.key === Qt.Key_Left
                       || event.key === Qt.Key_Right) {
                // Walk between chevrons in visual order (RTL
                // mirrors); never leak to the list behind.
                var visuallyLeft = btn.isBack !== btn.rtl
                var towardSibling = event.key === Qt.Key_Right
                                    ? visuallyLeft : !visuallyLeft
                var s = btn.sibling
                if (towardSibling && s && s.visible && s.usable
                        && s.keyboardFocusable && s._computeLive())
                    s.forceActiveFocus()
                event.accepted = true
            } else if (event.key === Qt.Key_Down
                       || event.key === Qt.Key_Menu
                       || (event.key === Qt.Key_F10
                           && (event.modifiers & Qt.ShiftModifier))) {
                if (btn.hasHistory) btn.longPressed()
                event.accepted = true
            } else if (event.key === Qt.Key_Space
                    || event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter) {
                if (!event.isAutoRepeat && !btn._keyHeld) {
                    btn._keyHeld = true; btn._heldKey = event.key
                }
                event.accepted = true
            } else if (event.key === Qt.Key_Home
                       || event.key === Qt.Key_End
                       || (event.text.length > 0
                           && !(event.modifiers
                                & (Qt.ControlModifier | Qt.MetaModifier
                                   | Qt.AltModifier)))) {
                event.accepted = true // typing never leaks behind
            }
        }
        Keys.onReleased: event => {
            if (btn._keyHeld && event.key === btn._heldKey) {
                btn._keyHeld = false; btn._heldKey = 0
                event.accepted = true
                if (btn._usable && !event.isAutoRepeat)
                    btn.activated()
            }
        }
        GlassIcon { anchors.centerIn: parent; name: btn.icon
                    weight: "bold"
                    width: Theme.iconGlyph; height: Theme.iconGlyph
                    color: !btn._usable ? Theme.disabledGlyph
                     : Qt.rgba(Theme.text.r, Theme.text.g,
                               Theme.text.b, 0.72) }
        MouseArea { id: area; anchors.fill: parent
                    preventStealing: true
                    hoverEnabled: btn._usable
                    enabled: btn._usable
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                     | Qt.BackButton | Qt.ForwardButton
                    pressAndHoldInterval: 450
                    cursorShape: Qt.ArrowCursor
                    onPressed: btn._suppressClick = false
                    onPressAndHold: {
                        // Menu opens; the release must not also
                        // step one (StageStrip suppressClick kin).
                        if (btn.hasHistory) {
                            btn._suppressClick = true
                            btn.longPressed()
                        }
                    }
                    onClicked: mouse => {
                        btn._keyHeld = false; btn._heldKey = 0
                        if (mouse.button === Qt.LeftButton
                                && btn._suppressClick) {
                            btn._suppressClick = false; return }
                        if (mouse.button === Qt.RightButton) {
                            btn.rightClicked(); return }
                        if (mouse.button === Qt.BackButton) {
                            btn.extraBack(); return }
                        if (mouse.button === Qt.ForwardButton) {
                            btn.extraForward(); return }
                        Theme.noteMouseFocus()
                        if (btn.keyboardFocusable && !btn.activeFocus)
                            btn.forceActiveFocus()
                        btn.activated() } }
        // Hold affordance: hairline fills over the 450ms hold
        // only where a history menu will actually open.
        Rectangle { visible: btn.hasHistory && btn._holdProgress > 0
                    anchors.bottom: parent.bottom; anchors.bottomMargin: 2
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: (parent.width - 10) * btn._holdProgress
                    height: 2; radius: 1
                    color: Qt.rgba(Theme.text.r, Theme.text.g,
                                   Theme.text.b, 0.35) }
        NumberAnimation { target: btn; property: "_holdProgress"
                          from: 0; to: 1; duration: 450
                          running: area.pressed && btn.hasHistory
                                   && btn._usable
                          onRunningChanged: if (!running)
                                                btn._holdProgress = 0 }
        GlassTooltip { anchorPressed: area.pressed; text: btn._name
                       shown: area.containsMouse && btn._usable
                              && btn._name.length > 0
                       above: btn.toolTipAbove }
        Accessible.role: Accessible.Button
        Accessible.name: btn._name
        Accessible.description: btn.description
        Accessible.focusable: btn._live && btn.keyboardFocusable
        Accessible.onPressAction: {
            btn._keyHeld = false; btn._heldKey = 0
            if (btn._usable) btn.activated()
        }
    }

    NavChevron {
        id: backBtn
        icon: root._rtl ? "chevron-right" : "chevron-left"
        label: root._backName
        fallback: qsTr("Back")
        description: !root.canBack ? qsTr("No previous location")
                     : root.backHistory.length > 0
                       ? qsTr("Press Down for history") : ""
        toolTipAbove: root.toolTipAbove
        keyboardFocusable: root.keyboardFocusable
        focusFallback: root._focusFallback
        hasHistory: root.backHistory.length > 0
        isBack: true; rtl: root._rtl; chevronWidth: root._chevronW
        usable: root.canBack
        sibling: fwdBtn
        onActivated: root.back()
        onLongPressed: root._openHistory(true, backBtn)
        onRightClicked: root._openHistory(true, backBtn)
        onExtraBack: if (root.canBack) root.back()
        onExtraForward: if (root.canForward && root.showForward)
                            root.forward()
    }
    NavChevron {
        id: fwdBtn
        visible: root.showForward
        icon: root._rtl ? "chevron-left" : "chevron-right"
        label: root._forwardName
        fallback: qsTr("Forward")
        description: !root.canForward ? qsTr("No next location")
                     : root.forwardHistory.length > 0
                       ? qsTr("Press Down for history") : ""
        toolTipAbove: root.toolTipAbove
        keyboardFocusable: root.keyboardFocusable
        focusFallback: root._focusFallback
        hasHistory: root.forwardHistory.length > 0
        isBack: false; rtl: root._rtl; chevronWidth: root._chevronW
        usable: root.canForward && root.showForward
        sibling: backBtn
        onActivated: root.forward()
        onLongPressed: root._openHistory(false, fwdBtn)
        onRightClicked: root._openHistory(false, fwdBtn)
        onExtraBack: if (root.canBack) root.back()
        onExtraForward: if (root.canForward) root.forward()
    }
    GlassContextMenu {
        id: histMenu
        property bool _backSide: true
        parent: root.Window.window ? root.Window.window.contentItem
                                   : root
        onTriggered: (index, id) =>
            root._resolveHistory(histMenu._backSide, index, id)
    }
}
