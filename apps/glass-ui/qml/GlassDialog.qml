// NO pragma ComponentBehavior: Bound here (GlassWindow/GlassIcon
// trap): on Qt 6.4 a Loader cannot instantiate ANY bound
// sourceComponent -- "Cannot instantiate bound component outside
// its creation context", item stays null. Under Bound the whole dialog surface
// (backdrop, panel, buttons, Escape/Return shortcuts)
// silently never existed. Unbound, Loader captures of root.*
// work and delegates' required modelData/index still bind.
// Accesses stay id-qualified; the captures are what qmllint calls
// unqualified without Bound, so silence only that check.
// qmllint disable unqualified
import QtQuick
import QtQuick.Window
// Alert/dialog, Tahoe grammar (video 07:34 Notes, 13:35 Activity
// Monitor): centred floating near-opaque card over a pale grey
// desaturating wash (dark: black dim), left-aligned title/message,
// STACKED full-width pill buttons (primary = app accent on top,
// then grey pills), NO "!" glyph disc -- an optional app/MacTahoe symbolic
// icon sits plain at the top-left. Destructive is a role, not a
// red fill: the primary stays the app accent (Quit is blue in the
// video); a destructive secondary gets red text on grey.
// API: legacy title/message/confirmLabel/cancelLabel/showCancel/
// destructive + confirmed()/cancelled(), or the buttons model for
// 3+ buttons: buttons: [{label, role:"primary"|"secondary"|
// "destructive", id}] + buttonClicked(id). sideBySide:true is the
// auth-dialog grammar (30:21) only. centered:true is onboarding.
// `glyph` is deprecated and ignored (it drew the "!" disc).
// Motion: shown drives fade+scale, visible outlives the exit fade,
// interruptible both ways; Reduce Motion collapses via Theme.
// The tree is Loader-built on first open, destroyed after exit.
// batch1127 (Testing1124 F1-F10): fully modal (wheel/right/middle/
// hover/drag swallowed, pills inert the instant the exit fade
// starts, one activation ever), one modal stack per window (only
// the top dialog owns Esc/Return/Tab/focus), Esc means the cancel
// pill (id "cancel", never a destructive), malformed model entries
// refused, AT hears title+message+pills, focus contained, panel
// clamped to narrow/short windows, RT/IC solid material, RTL
// mirrors, arrows/type-ahead/Cmd-. join Tab/Space/Return/Esc.
Item {
    id: root
    property string title: ""
    property string message: ""
    property string icon: ""       // GlassIcon name, plain, no disc
    property string glyph: ""      // deprecated: ignored, never a disc
    property string confirmLabel: qsTr("OK")
    property string cancelLabel: qsTr("Cancel")
    property bool showCancel: true
    property bool destructive: false
    property var buttons: []
    property bool sideBySide: false
    property bool centered: false
    readonly property color panelColor: Theme.panelColor
    readonly property bool shown: _shown
    property bool _shown: false
    property bool _fired: false
    readonly property bool _rtl:
        Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool _hasTitle: root.title.length > 0
    readonly property bool _hasMessage: root.message.length > 0
    readonly property bool _hasIcon: root.icon.length > 0
    // Sanitised model (F4): entries without a usable label are
    // refused (never an "undefined" pill), unknown roles read as
    // secondary, only the first primary stays primary (mac has
    // one default button), ids default to the label.
    function _sanitize(raw) {
        var out = []; var seenPrimary = false
        for (var i = 0; i < raw.length; ++i) {
            var e = raw[i]
            if (!e || e.label === undefined || e.label === null)
                continue
            var label = String(e.label)
            if (label.length === 0) continue
            var role = (e.role === "primary"
                        || e.role === "destructive"
                        || e.role === "cancel") ? e.role : "secondary"
            if (role === "primary") {
                if (seenPrimary) role = "secondary"
                seenPrimary = true
            }
            out.push({ label: label, role: role,
                       id: e.id !== undefined ? String(e.id) : label })
        }
        if (out.length === 0)
            out.push({ label: qsTr("OK"), role: "primary",
                       id: "confirm" })
        return out
    }
    readonly property var _model: root._sanitize(
        root.buttons.length > 0 ? root.buttons
        : root.showCancel
          ? [{ label: root.confirmLabel, role: "primary", id: "confirm" },
             { label: root.cancelLabel, role: "secondary", id: "cancel" }]
          : [{ label: root.confirmLabel, role: "primary", id: "confirm" }])
    signal confirmed(); signal cancelled()
    signal buttonClicked(string id)
    readonly property real _panelOpacity:
        dialogLoader.item ? dialogLoader.item.panelOpacity : 0
    readonly property bool _alive: root._shown || root._panelOpacity > 0.01
    // Modal stack (F3): index/top within this window. A dialog
    // not yet pushed (first frame) counts as top so its own
    // shortcuts work; once stacked, only the last pushed owns
    // Esc/Return/Tab/focus and paints above (z by stack index).
    readonly property int _stackIndex: {
        var s = Theme.modalStack; var idx = 0
        for (var i = 0; i < s.length; ++i)
            if (s[i].w === Window.window) {
                if (s[i].d === root) return idx
                idx++
            }
        return idx
    }
    readonly property bool _isTop: {
        var s = Theme.modalStack; var top = null
        for (var i = 0; i < s.length; ++i)
            if (s[i].w === Window.window) top = s[i].d
        return top === null || top === root
    }
    readonly property var _topDialog: {
        var s = Theme.modalStack; var top = null
        for (var i = 0; i < s.length; ++i)
            if (s[i].w === Window.window && s[i].d !== root)
                top = s[i].d
        return top
    }
    visible: root._alive
    anchors.fill: parent
    z: 20000 + root._stackIndex

    property var _returnFocus: null
    function focusDefault() {
        if (dialogLoader.item) dialogLoader.item.focusDefault()
    }
    function open() {
        // Re-open while shown must not steal focus back to the
        // primary from a user who tabbed to Cancel.
        const wasShown = root._shown
        if (!wasShown && Window.window)
            root._returnFocus = Window.window.activeFocusItem
        root._shown = true
        root._fired = false
        Theme.modalPush(root, Window.window)
        if (wasShown) return
        if (dialogLoader.item)
            dialogLoader.item.focusDefault()
        else
            Qt.callLater(function() {
                if (root._shown && dialogLoader.item)
                    dialogLoader.item.focusDefault()
            })
    }
    function close() {
        if (!root._shown && !root._alive) return
        root._shown = false
        Theme.modalPop(root)
        var t = root._returnFocus; root._returnFocus = null
        // A buried dialog still open takes focus back (F3);
        // only the last dialog out restores the trigger.
        var below = root._topDialog
        if (below && below.shown) { below.focusDefault(); return }
        if (t && t.visible && t.enabled !== false)
            t.forceActiveFocus()
    }
    function _activate(entry) {
        // F1: inert the instant the exit fade starts, and one
        // activation ever -- double-click / Esc+click mid-fade
        // must not emit confirmed()/buttonClicked twice.
        if (!root._shown || root._fired) return
        if (!entry) return
        root._fired = true
        const id = String(entry.id)
        root.close()
        root.buttonClicked(id)
        // The cancel pill never confirms, whatever role a caller
        // gave it (Store ships Cancel as primary, F4).
        if (entry.role === "primary" && id !== "cancel")
            root.confirmed()
        else
            root.cancelled()
    }
    function doConfirm() {
        for (let i = 0; i < root._model.length; ++i)
            if (root._model[i].role === "primary"
                    && root._model[i].id !== "cancel") {
                root._activate(root._model[i]); return
            }
        if (!root._shown || root._fired) return
        root._fired = true
        root.close(); root.confirmed()
    }
    function doCancel() {
        // Esc/Cmd-. mean the cancel pill (F4): id/role cancel
        // first, else the last plain secondary -- never a
        // destructive, never the primary. No cancel pill at
        // all: dismiss as cancelled without firing any pill.
        for (let i = 0; i < root._model.length; ++i) {
            const e = root._model[i]
            if (e.id === "cancel" || e.role === "cancel") {
                root._activate(e); return
            }
        }
        for (let i = root._model.length - 1; i >= 0; --i) {
            const e = root._model[i]
            if (e.role === "secondary") {
                root._activate(e); return
            }
        }
        if (!root._shown || root._fired) return
        root._fired = true
        root.close(); root.cancelled()
    }
    // Focus containment (F6): while shown+top, focus that lands
    // outside the dialog (model rebuild, trigger deleted, AT
    // move) is pulled back to a pill instead of cycling the
    // content behind the modal.
    function _focusInside(item) {
        for (var n = item; n; n = n.parent)
            if (n === root) return true
        return false
    }
    Connections {
        target: root.Window.window
        function onActiveFocusItemChanged() {
            if (!root._shown || !root._isTop || !root.Window.window)
                return
            if (!root._focusInside(root.Window.window.activeFocusItem))
                Qt.callLater(function() {
                    if (root._shown && root._isTop
                            && root.Window.window
                            && !root._focusInside(
                                root.Window.window.activeFocusItem))
                        root.focusDefault()
                })
        }
    }
    on_ModelChanged: {
        // Live model change while open rebuilds the Repeater
        // and drops pill focus; restore it (F6).
        if (root._shown && root._isTop)
            Qt.callLater(function() {
                if (root._shown && Window.window
                        && !root._focusInside(
                            Window.window.activeFocusItem))
                    root.focusDefault()
            })
    }

    Loader {
        id: dialogLoader
        anchors.fill: parent
        active: root._alive
        sourceComponent: Item {
            id: surface
            readonly property real panelOpacity: panel.opacity
            property bool _entered: false
            readonly property bool _in: root._shown && surface._entered
            Component.onCompleted: Qt.callLater(function() {
                surface._entered = true
            })
            function _btn(i) { return btnRepeater.itemAt(i) }
            // Destructive dialogs default to Cancel (batch442
            // F2, macOS sheet grammar): Return must never be a
            // one-key destructive confirm. Non-destructive
            // keeps primary default.
            function focusDefault() {
                if (!root._shown || !root._isTop) return
                if (root.destructive) {
                    for (let i = 0; i < root._model.length; ++i)
                        if ((root._model[i].id === "cancel"
                             || root._model[i].role === "secondary")
                                && surface._btn(i)) {
                            surface._btn(i).forceActiveFocus(); return
                        }
                }
                for (let i = 0; i < root._model.length; ++i)
                    if (root._model[i].role === "primary"
                            && surface._btn(i)) {
                        surface._btn(i).forceActiveFocus(); return
                    }
                if (surface._btn(0)) surface._btn(0).forceActiveFocus()
            }
            // Visual order (F9): stacked pills read model order
            // top-down; the side-by-side pair paints reverse
            // model order, so Tab/arrows walk what the eye sees.
            readonly property var _visualOrder: {
                var order = []
                for (var i = 0; i < root._model.length; ++i)
                    order.push(surface._effSide
                               ? root._model.length - 1 - i : i)
                return order
            }
            function cycleFocus(dir) {
                const n = root._model.length
                if (n === 0) return
                let cur = -1
                for (let v = 0; v < n; ++v) {
                    const b = surface._btn(surface._visualOrder[v])
                    if (b && b.activeFocus) cur = v
                }
                // F6: from no focus, Tab lands first pill,
                // Backtab last -- never n-2.
                const nextV = cur < 0 ? (dir > 0 ? 0 : n - 1)
                                      : (cur + dir + n) % n
                const next = surface._btn(surface._visualOrder[nextV])
                if (next) next.forceActiveFocus()
            }
            function focusVisual(v) {
                const n = root._model.length
                if (n === 0) return
                const b = surface._btn(
                    surface._visualOrder[Math.max(0, Math.min(n - 1, v))])
                if (b) b.forceActiveFocus()
            }
            // Type-ahead (F10): typing a letter jumps to the
            // next pill whose label starts with it, wrapping.
            function _typeAhead(ch) {
                const n = root._model.length
                let cur = -1
                for (let i = 0; i < n; ++i)
                    if (surface._btn(i) && surface._btn(i).activeFocus)
                        cur = i
                for (let k = 1; k <= n; ++k) {
                    const i = (cur + k + n) % n
                    if (root._model[i].label.toLowerCase()
                            .indexOf(ch) === 0) {
                        surface._btn(i).forceActiveFocus(); return
                    }
                }
            }
            // Geometry (F7): panel always inside the window,
            // even under 320x200; side-by-side only when every
            // pill keeps a usable width, else stacked.
            readonly property real _panelW: Math.min(
                Math.max(160, Math.min(400, root.width - 24)),
                Math.max(80, root.width - 8))
            readonly property real _panelH: Math.min(
                col.implicitHeight + 44,
                Math.max(80, root.height - 8))
            readonly property bool _effSide: root.sideBySide
                && root._model.length <= 3
                && surface._panelW - 44
                   >= root._model.length * 110
                      + (root._model.length - 1) * 8

            Rectangle { anchors.fill: parent; color: Theme.backdrop
                        opacity: surface._in ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs : Theme.backdropMs } }
                        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                        // Fully modal (F2): every button, wheel,
                        // hover and drag dies here, through the
                        // exit fade too (F1) -- nothing behind
                        // scrolls, menus, tooltips or fires.
                        MouseArea { anchors.fill: parent
                                    enabled: root._alive
                                    acceptedButtons: Qt.AllButtons
                                    hoverEnabled: true
                                    preventStealing: true
                                    cursorShape: Qt.ArrowCursor
                                    onWheel: wheel => {
                                        wheel.accepted = true }
                                    onPressed: mouse => {
                                        mouse.accepted = true
                                        if (mouse.button === Qt.LeftButton
                                                && root._shown
                                                && root._isTop)
                                            surface.focusDefault()
                                    }
                                    onPositionChanged: mouse => {
                                        mouse.accepted = true } } }
            // No dialog/sheet shadow (Pratik Dec 24):
            // backdrop wash + hairline only. No painted rim
            // either (Dec 26 fake-rim removal): edge definition
            // is the hairline, stronger under Increase Contrast.
            Rectangle {
                id: panel
                anchors.centerIn: parent
                width: surface._panelW
                height: surface._panelH; radius: Theme.radiusDialog
                clip: true
                color: root.panelColor
                border.color: Theme.hairline
                border.width: Theme.hairlineWidth
                opacity: surface._in ? 1 : 0
                scale: surface._in || Theme.reduceMotion
                       ? 1 : Theme.dialogScaleFrom
                Behavior on opacity { NumberAnimation {
                    duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs
                            : root._shown ? Theme.dialogInMs : Theme.dialogOutMs
                    easing.type: Easing.OutCubic } }
                Behavior on scale { enabled: !Theme.reduceMotion
                    NumberAnimation {
                        duration: root._shown ? Theme.dialogInMs
                                              : Theme.dialogOutMs
                        easing.type: Easing.OutCubic } }
                // Appearance / Clear<->Tinted / RT flips cross-
                // fade with the backdrop instead of snapping (F8).
                Behavior on color { ColorAnimation {
                    duration: Theme.fadeMs } }
                Behavior on border.color { ColorAnimation {
                    duration: Theme.fadeMs } }
                // Panel body swallows like the backdrop (F2);
                // pills sit above it and keep their own areas.
                MouseArea { id: panelSwallow; anchors.fill: parent
                            enabled: root._alive
                            acceptedButtons: Qt.AllButtons
                            hoverEnabled: true
                            preventStealing: true
                            cursorShape: Qt.ArrowCursor
                            onWheel: wheel => {
                                wheel.accepted = true }
                            onPressed: mouse => {
                                mouse.accepted = true }
                            onPositionChanged: mouse => {
                                mouse.accepted = true } }
                Column { id: col; anchors.fill: parent; anchors.margins: 22
                         spacing: 8
                    GlassIcon { visible: root._hasIcon
                                anchors.horizontalCenter: root.centered
                                    ? parent.horizontalCenter : undefined
                                anchors.left: !root.centered && !root._rtl
                                    ? parent.left : undefined
                                anchors.right: !root.centered && root._rtl
                                    ? parent.right : undefined
                                name: root._hasIcon ? root.icon : ""
                                width: 40; height: 40
                                color: Theme.appAccentText
                                Accessible.ignored: true }
                    // Title may embed untrusted names
                    // (batch706): PlainText, never AutoText.
                    // WrapAnywhere breaks one long filename
                    // token instead of painting past the panel
                    // edge (F7); leading-aligned under RTL (F9).
                    Text { visible: root._hasTitle
                           textFormat: Text.PlainText
                           width: parent.width
                           wrapMode: Text.WrapAnywhere
                           maximumLineCount: 3
                           elide: Text.ElideRight
                           text: root._hasTitle ? root.title : ""
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.title3
                           font.weight: Font.DemiBold
                           horizontalAlignment: root.centered
                               ? Text.AlignHCenter
                               : root._rtl ? Text.AlignRight
                                           : Text.AlignLeft
                           Accessible.role: Accessible.StaticText
                           Accessible.name: text }
                    Text { visible: root._hasMessage
                           textFormat: Text.PlainText
                           width: parent.width
                           wrapMode: Text.WrapAnywhere
                           // Short windows elide the message
                           // rather than clipping the pills (F7).
                           maximumLineCount: root.height >= 520 ? 100
                               : Math.max(2, Math.floor(
                                     (root.height - 260) / 20))
                           elide: Text.ElideRight
                           text: root._hasMessage ? root.message : ""
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize
                           lineHeight: Theme.lineHeightBody
                           horizontalAlignment: root.centered
                               ? Text.AlignHCenter
                               : root._rtl ? Text.AlignRight
                                           : Text.AlignLeft
                           Accessible.role: Accessible.StaticText
                           Accessible.name: text }
                    Item { width: 1; height: 6 }
                    // Stacked full-width pills (default) or the
                    // auth-style side-by-side pair. One Repeater;
                    // geometry switches, model does not.
                    Grid {
                        id: btnGrid
                        width: parent.width
                        columns: surface._effSide
                                 ? Math.max(1, root._model.length) : 1
                        // Auth grammar (round1 21:30/22:12): model
                        // is primary-first, but the pair paints
                        // Cancel LEFT, primary RIGHT. RTL mirrors
                        // the pair (F9): primary to the left.
                        layoutDirection: surface._effSide
                            ? (root._rtl ? Qt.LeftToRight
                                         : Qt.RightToLeft)
                            : Qt.LeftToRight
                        spacing: 8
                        Repeater {
                            id: btnRepeater
                            model: root._model
                            delegate: GlassButton {
                                id: btn
                                required property var modelData
                                required property int index
                                label: btn.modelData.label
                                primary: btn.modelData.role === "primary"
                                // Inert through the exit fade and
                                // under a stacked dialog (F1/F3).
                                inert: !root._shown || !root._isTop
                                // Destructive secondary: grey pill,
                                // red text via danger=false + label
                                // colour override below.
                                danger: false
                                labelColor: btn.modelData.role === "destructive"
                                            ? Theme.danger : "transparent"
                                width: surface._effSide
                                    ? Math.max(0, (btnGrid.width
                                       - btnGrid.spacing
                                         * (root._model.length - 1))
                                      / root._model.length)
                                    : btnGrid.width
                                height: Theme.alertButtonH
                                radius: Theme.alertButtonH / 2
                                onClicked: root._activate(btn.modelData)
                                Keys.onTabPressed: event => {
                                    Theme.noteKeyboard()
                                    surface.cycleFocus(1)
                                    event.accepted = true
                                }
                                Keys.onBacktabPressed: event => {
                                    Theme.noteKeyboard()
                                    surface.cycleFocus(-1)
                                    event.accepted = true
                                }
                                // Arrows/Home/End (F10); horizontal
                                // flips under RTL so the key moves
                                // focus the way the eye reads.
                                Keys.onLeftPressed: event => {
                                    Theme.noteKeyboard()
                                    surface.cycleFocus(root._rtl ? 1 : -1)
                                    event.accepted = true
                                }
                                Keys.onRightPressed: event => {
                                    Theme.noteKeyboard()
                                    surface.cycleFocus(root._rtl ? -1 : 1)
                                    event.accepted = true
                                }
                                Keys.onUpPressed: event => {
                                    Theme.noteKeyboard()
                                    surface.cycleFocus(-1)
                                    event.accepted = true
                                }
                                Keys.onDownPressed: event => {
                                    Theme.noteKeyboard()
                                    surface.cycleFocus(1)
                                    event.accepted = true
                                }
                                // Home/End via onPressed: Keys
                                // has no onHome/onEndPressed
                                // signal (Dec 26 load P0).
                                Keys.onPressed: event => {
                                    if (event.key === Qt.Key_Home) {
                                        Theme.noteKeyboard()
                                        surface.focusVisual(0)
                                        event.accepted = true
                                    } else if (event.key
                                               === Qt.Key_End) {
                                        Theme.noteKeyboard()
                                        surface.focusVisual(
                                            root._model.length - 1)
                                        event.accepted = true
                                    }
                                }
                            }
                        }
                    }
                }
                Keys.onTabPressed: event => {
                    Theme.noteKeyboard()
                    surface.cycleFocus(1); event.accepted = true
                }
                Keys.onBacktabPressed: event => {
                    Theme.noteKeyboard()
                    surface.cycleFocus(-1); event.accepted = true
                }
                // Type-ahead (F10): printable keys the focused
                // pill did not consume (Space/Return stay its
                // own) jump to the next matching label.
                Keys.onPressed: event => {
                    if (!root._shown || !root._isTop) return
                    if (event.modifiers !== Qt.NoModifier
                            && event.modifiers !== Qt.ShiftModifier)
                        return
                    if (event.text.length === 1
                            && event.text !== " ") {
                        Theme.noteKeyboard()
                        surface._typeAhead(event.text.toLowerCase())
                        event.accepted = true
                    }
                }
            }
            Shortcut { sequence: "Escape"
                       enabled: root._shown && root._isTop
                       onActivated: root.doCancel() }
            // Cmd-. is the mac alert cancel (F10); Ctrl-. joins
            // it on Linux keyboards without a Command key.
            Shortcut { sequences: ["Ctrl+.", "Meta+."]
                       enabled: root._shown && root._isTop
                       onActivated: root.doCancel() }
            Shortcut { sequences: ["Return", "Enter"]
                       enabled: root._shown && root._isTop
                       onActivated: {
                           // Focused button wins (explicit Tab to
                           // Remove + Return still removes); with
                           // no focus a destructive dialog cancels
                           // instead of confirming (batch442 F2).
                           for (let i = 0; i < root._model.length; ++i) {
                               const b = surface._btn(i)
                               if (b && b.activeFocus) {
                                   root._activate(root._model[i]); return
                               }
                           }
                           if (root.destructive) root.doCancel()
                           else root.doConfirm()
                       } }
        }
    }
    // AT (F5): name is the title, description the consequence;
    // an empty title still names the dialog from the message,
    // then the first pill -- never an unnamed dialog.
    readonly property string _accessibleName: root._hasTitle
        ? root.title
        : root._hasMessage ? root.message
        : root._model.length > 0 ? root._model[0].label : ""
    Accessible.role: Accessible.Dialog
    Accessible.name: root._accessibleName
    Accessible.description: root._hasTitle && root._hasMessage
        ? root.message : ""
}
