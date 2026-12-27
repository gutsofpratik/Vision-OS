// NO pragma ComponentBehavior: Bound here (GlassWindow/GlassIcon
// trap): on Qt 6.4 a Loader cannot instantiate ANY bound
// sourceComponent -- "Cannot instantiate bound component outside
// its creation context", item stays null. Under Bound the backdrop wash and
// layered shadow stack (panel painted, no wash/shadow)
// silently never existed. Unbound, Loader captures of root.*
// work and delegates' required modelData/index still bind.
// Accesses stay id-qualified; the captures are what qmllint calls
// unqualified without Bound, so silence only that check.
// qmllint disable unqualified
import QtQuick
import QtQuick.Window
// Sheet, Tahoe grammar (video 08:03 Notes smart folder, Settings
// sheets throughout): a CENTRED floating card with all four
// corners rounded over a pale grey desaturating wash (dark: black
// dim) -- not the pre-Tahoe slide-down attached to the toolbar.
// Esc cancels, backdrop click is swallowed (modal, never a
// dismissal), focus returns to the invoker. Content in the
// default slot; footer buttons are the caller's (Cancel grey +
// primary app-accent, bottom-right). Return fires the default
// button (explicit defaultButton, else the primary button in
// content) unless focus is in a text field, whose own Return
// (onAccepted) wins -- mac sheet grammar.
//   GlassSheet { id: sheet; title: "Rename"; Column { ... } }
//   sheet.open() / sheet.close()   // close: confirm/programmatic
//   sheet.cancel()                 // THE cancel path: Esc and
//                                  // Cancel buttons call this, so
//                                  // onCancelled cleanup always runs
// Motion: scale+fade like GlassDialog, interruptible both ways.
// batch1057 (Testing batch1054 F1-F10).
Item {
    id: root
    default property alias content: contentHolder.data
    property string title: ""
    // AT name when title is empty (title-less callers announced an
    // unnamed dialog); falls back to "Dialog".
    property string accessibleName: ""
    property var defaultButton: null
    property int sheetWidth: 460
    property int sheetHeight: 300
    readonly property color panelColor: Theme.sheetPanel
    readonly property bool shown: _shown
    property bool _shown: false
    readonly property bool _hasTitle: root.title.length > 0
    readonly property real _panelW:
        Math.max(240, Math.min(root.sheetWidth, root.width - 32))
    readonly property real _panelH:
        Math.min(root.sheetHeight, Math.max(160, root.height - 48))
    signal cancelled()
    readonly property bool _alive: root._shown || panel.opacity > 0.01
    visible: root._alive
    anchors.fill: parent
    // Modal stack by open time (Theme.claimOverlayZ): above every
    // popover/menu/dialog opened before this sheet, and a sheet
    // opened later stacks above an earlier one regardless of
    // declaration order. Tooltip (30000) stays topmost.
    z: 21000

    property var _returnFocus: null
    property var _resolvedDefault: null
    readonly property var _focusItem:
        Window.window ? Window.window.activeFocusItem : null
    readonly property bool _focusInTextField: {
        const f = root._focusItem
        return !!f && f.cursorPosition !== undefined
               && f.text !== undefined && f.readOnly !== true
    }
    // Effective (ancestor) visibility/enabled: own visible:true
    // inside a hidden pane is still invisible on screen.
    function _effectivelyVisible(item) {
        for (var it = item; it; it = it.parent) {
            if (it.visible === false || it.opacity <= 0.01
                    || it.enabled === false)
                return false
        }
        return true
    }
    function _insideSheet(item) {
        for (var it = item; it; it = it.parent)
            if (it === root) return true
        return false
    }
    function open() {
        if (root._shown) return
        root.z = Theme.claimOverlayZ()
        // Only capture return-focus / grab focus when actually on
        // screen in a window; opened pre-layout or in a hidden
        // pane, focus would land invisibly.
        const ready = !!Window.window && root.width > 0
                      && root._effectivelyVisible(root.parent)
        if (ready)
            root._returnFocus = Window.window.activeFocusItem
        root._shown = true
        root._resolvedDefault = root.defaultButton
                                || root._findPrimary(contentHolder)
        if (!ready) return
        const first = root._firstFocusable()
        if (first) first.forceActiveFocus()
        else root.forceActiveFocus()
    }
    function _findPrimary(item) {
        if (!item) return null
        if (item !== contentHolder && item.primary === true
                && item.clicked !== undefined)
            return item
        const kids = item.children
        for (let i = 0; i < kids.length; ++i) {
            const hit = root._findPrimary(kids[i])
            if (hit) return hit
        }
        return null
    }
    function _collectFocusable(item, out) {
        if (!item || item.visible === false || item.opacity <= 0.05
                || item.enabled === false)
            return
        if (item !== contentHolder && item.activeFocusOnTab
                && item.width > 0 && item.height > 0) {
            // Skip clipped / scrolled-out candidates: centre must
            // lie inside the sheet content area.
            try {
                const p = item.mapToItem(contentHolder,
                                         item.width / 2,
                                         item.height / 2)
                if (p.x >= 0 && p.y >= 0
                        && p.x <= contentHolder.width
                        && p.y <= contentHolder.height)
                    out.push({ item: item, x: p.x, y: p.y })
            } catch (e) { /* not in scene yet: skip */ }
        }
        const kids = item.children
        for (let i = 0; i < kids.length; ++i)
            root._collectFocusable(kids[i], out)
    }
    function _firstFocusable() {
        const out = []
        root._collectFocusable(contentHolder, out)
        if (out.length === 0) return null
        // Visual order, not declaration order (footer-first
        // callers focused the footer): topmost, then leading edge.
        const rtl = Qt.application.layoutDirection === Qt.RightToLeft
        out.sort(function(a, b) {
            if (Math.abs(a.y - b.y) > 4) return a.y - b.y
            return rtl ? b.x - a.x : a.x - b.x
        })
        return out[0].item
    }
    function close() {
        if (!root._shown)
            return // never steal focus for a sheet that is not up
        root._shown = false
        root._restoreFocus()
    }
    // One cancel path: emit BEFORE focus restore, so a handler
    // that reopens captures the right return-focus.
    function cancel() {
        if (!root._shown) return
        root._shown = false
        root.cancelled()
        root._restoreFocus()
    }
    function _restoreFocus() {
        var t = root._returnFocus; root._returnFocus = null
        root._resolvedDefault = null
        if (t && !root._insideSheet(t)
                && root._effectivelyVisible(t))
            t.forceActiveFocus()
    }

    focus: root._shown
    Keys.onEscapePressed: if (root._shown) root.cancel()
    Shortcut {
        sequences: ["Return", "Enter"]
        enabled: root._shown && !!root._resolvedDefault
                 && !root._focusInTextField
        onActivated: {
            const b = root._resolvedDefault
            if (b && b.enabled !== false
                    && root._effectivelyVisible(b)
                    && b.clicked !== undefined)
                b.clicked()
        }
    }

    Loader {
        anchors.fill: parent
        active: root._alive
        sourceComponent: Item {
            Rectangle { anchors.fill: parent; color: Theme.sheetBackdrop
                        opacity: root._shown ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs : Theme.backdropMs } }
                        // Modal: swallow EVERY button + wheel, not
                        // just left-click -- right/middle/wheel
                        // used to reach the content behind. Click
                        // defocuses content to the sheet root,
                        // never dismisses (jo hai wahi kro).
                        MouseArea { anchors.fill: parent; enabled: root._shown
                                    acceptedButtons: Qt.AllButtons
                                    cursorShape: Qt.ArrowCursor
                                    onWheel: wheel => { wheel.accepted = true }
                                    onClicked: root.forceActiveFocus() } }
            // No sheet shadow (Pratik Dec 24): backdrop
            // wash + hairline only.
        }
    }
    GlassPanel {
        id: panel
        anchors.centerIn: parent
        width: root._panelW
        height: root._panelH
        radius: Theme.radiusSheet
        // Shared glass material (sheen/rim via GlassPanel) with a
        // near-opaque sheet fill that follows Clear/Tinted and
        // flattens under Reduce Transparency/Increase Contrast.
        color: root.panelColor
        opacity: root._shown ? 1 : 0
        scale: root._shown || Theme.reduceMotion
               ? 1 : Theme.dialogScaleFrom
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs
                    : root._shown ? Theme.sheetInMs : Theme.sheetOutMs } }
        Behavior on scale { enabled: !Theme.reduceMotion
            NumberAnimation {
                duration: root._shown ? Theme.sheetInMs : Theme.sheetOutMs
                easing.type: Easing.OutCubic } }
        // Empty-panel clicks/wheel/right-click stop here (content
        // above still gets its own events); click defocuses.
        MouseArea { id: panelSwallow; anchors.fill: parent
                    enabled: root._shown
                    acceptedButtons: Qt.AllButtons
                    onWheel: wheel => { wheel.accepted = true }
                    onClicked: root.forceActiveFocus() }
        Column {
            anchors.fill: parent; anchors.margins: 20; spacing: 12
            // Title may embed untrusted names (batch706,
            // e.g. Join "<SSID>"): PlainText, never AutoText.
            Text { id: sheetTitle; visible: root._hasTitle
                   width: parent.width
                   textFormat: Text.PlainText
                   horizontalAlignment:
                       Qt.application.layoutDirection === Qt.RightToLeft
                       ? Text.AlignRight : Text.AlignLeft
                   elide: Qt.application.layoutDirection === Qt.RightToLeft
                          ? Text.ElideLeft : Text.ElideRight
                   text: root._hasTitle ? root.title : ""
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.fontSize
                   font.weight: Font.DemiBold
                   MouseArea { id: titleHover; anchors.fill: parent
                               acceptedButtons: Qt.NoButton
                               hoverEnabled: true }
                   GlassTooltip { text: root.title; above: true
                                  shown: titleHover.containsMouse
                                         && sheetTitle.truncated } }
            Item { id: contentHolder
                   // Exit fade: content is inert the moment the sheet
                   // starts closing -- a fading/invisible footer or
                   // field must not click, Tab, AT-press or Return
                   // (testing424 F3). Entrance: _shown flips first,
                   // so open()'s focus walk sees enabled content.
                   enabled: root._shown
                   width: parent.width
                   readonly property real _titleSpace:
                       root._hasTitle ? sheetTitle.implicitHeight + 12 : 0
                   height: parent.height - contentHolder._titleSpace }
        }
    }
    Accessible.role: Accessible.Dialog
    Accessible.name: root.title.length > 0 ? root.title
                     : root.accessibleName.length > 0
                       ? root.accessibleName : qsTr("Dialog")
    Accessible.description: qsTr("Modal dialog. Press Escape to cancel.")
    Accessible.ignored: !root._shown
}
