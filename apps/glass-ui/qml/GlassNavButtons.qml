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
    readonly property bool _rtl:
        Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.enabled: root._rtl
    LayoutMirroring.childrenInherit: true
    readonly property string _backName:
        (root.backLabel.length > 0 ? root.backLabel : qsTr("Back"))
        + (root.backDestination.length > 0
           ? qsTr(": %1").arg(root.backDestination) : "")
        + (root.showForward && root.backLabel === root.forwardLabel
           && root.backDestination === root.forwardDestination
           ? qsTr(" (back)") : "")
    readonly property string _forwardName:
        (root.forwardLabel.length > 0 ? root.forwardLabel
                                      : qsTr("Forward"))
        + (root.forwardDestination.length > 0
           ? qsTr(": %1").arg(root.forwardDestination) : "")
        + (root.showForward && root.backLabel === root.forwardLabel
           && root.backDestination === root.forwardDestination
           ? qsTr(" (forward)") : "")
    function _openHistory(backSide, item) {
        var hist = backSide ? root.backHistory : root.forwardHistory
        if (!hist || hist.length === 0) return
        histMenu.model = hist.map(function(e) {
            return { label: e.label, id: String(e.id) } })
        histMenu._backSide = backSide
        var p = item.mapToItem(null, 0, item.height + 6)
        histMenu.openAt(p.x, p.y)
    }
    property real _swipeAccum: 0
    // data:, not a plain child: GlassGroup's default property
    // is row.children (Item list), so a bare WheelHandler
    // child failed the whole component load in every app
    // using nav buttons (Dec 26 store/settings).
    data: WheelHandler {
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: event => {
            if (Math.abs(event.angleDelta.x)
                    <= Math.abs(event.angleDelta.y)) return
            root._swipeAccum += event.angleDelta.x
            if (root._swipeAccum > 60) {
                root._swipeAccum = 0
                if (root.canForward && root.showForward) root.forward()
            } else if (root._swipeAccum < -60) {
                root._swipeAccum = 0
                if (root.canBack) root.back()
            }
        }
    }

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
        implicitWidth: 30; implicitHeight: 28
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
            if (event.key === Qt.Key_Escape && btn._keyHeld) {
                btn._keyHeld = false; btn._heldKey = 0
                event.accepted = true
            } else if (event.key === Qt.Key_Space
                    || event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter) {
                if (!event.isAutoRepeat && !btn._keyHeld) {
                    btn._keyHeld = true; btn._heldKey = event.key
                }
                event.accepted = true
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
                    onWheel: wheel => wheel.accepted = true
                    onPressAndHold: btn.longPressed()
                    onClicked: mouse => {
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
        GlassTooltip { text: btn._name
                       shown: area.containsMouse && btn._usable
                              && btn._name.length > 0
                       above: btn.toolTipAbove }
        Accessible.role: Accessible.Button
        Accessible.name: btn._name
        Accessible.description: btn.description
        Accessible.focusable: btn._usable && btn.keyboardFocusable
        Accessible.onPressAction: if (btn._usable) btn.activated()
    }

    NavChevron {
        id: backBtn
        icon: root._rtl ? "chevron-right" : "chevron-left"
        label: root._backName
        fallback: qsTr("Back")
        description: root.canBack ? root._backName
                                  : qsTr("No previous location")
        toolTipAbove: root.toolTipAbove
        keyboardFocusable: root.keyboardFocusable
        focusFallback: root.focusFallback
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
        description: root.canForward ? root._forwardName
                                     : qsTr("No next location")
        toolTipAbove: root.toolTipAbove
        keyboardFocusable: root.keyboardFocusable
        focusFallback: root.focusFallback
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
        onTriggered: (index, id) => {
            if (histMenu._backSide) root.backHistoryChosen(index, id)
            else root.forwardHistoryChosen(index, id)
        }
    }
}
