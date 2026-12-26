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
    readonly property bool _hasTitle: root.title.length > 0
    readonly property bool _hasMessage: root.message.length > 0
    readonly property bool _hasIcon: root.icon.length > 0
    readonly property var _model: root.buttons.length > 0 ? root.buttons
        : root.showCancel
          ? [{ label: root.confirmLabel, role: "primary", id: "confirm" },
             { label: root.cancelLabel, role: "secondary", id: "cancel" }]
          : [{ label: root.confirmLabel, role: "primary", id: "confirm" }]
    signal confirmed(); signal cancelled()
    signal buttonClicked(string id)
    readonly property real _panelOpacity:
        dialogLoader.item ? dialogLoader.item.panelOpacity : 0
    readonly property bool _alive: root._shown || root._panelOpacity > 0.01
    visible: root._alive
    anchors.fill: parent
    z: 20000

    property var _returnFocus: null
    function open() {
        // Re-open while shown must not steal focus back to the
        // primary from a user who tabbed to Cancel.
        const wasShown = root._shown
        if (!wasShown && Window.window)
            root._returnFocus = Window.window.activeFocusItem
        root._shown = true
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
        root._shown = false
        var t = root._returnFocus; root._returnFocus = null
        if (t && t.visible && t.enabled !== false)
            t.forceActiveFocus()
    }
    function _activate(entry) {
        const id = entry.id !== undefined ? String(entry.id)
                                          : String(entry.label)
        root.close()
        root.buttonClicked(id)
        if (entry.role === "primary")
            root.confirmed()
        else
            root.cancelled()
    }
    function doConfirm() {
        for (let i = 0; i < root._model.length; ++i)
            if (root._model[i].role === "primary") {
                root._activate(root._model[i]); return
            }
        root.close(); root.confirmed()
    }
    function doCancel() {
        for (let i = root._model.length - 1; i >= 0; --i)
            if (root._model[i].role !== "primary") {
                root._activate(root._model[i]); return
            }
        root.close(); root.cancelled()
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
                if (root.destructive) {
                    for (let i = 0; i < root._model.length; ++i)
                        if (root._model[i].role !== "primary"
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
            function cycleFocus(dir) {
                const n = root._model.length
                let cur = -1
                for (let i = 0; i < n; ++i)
                    if (surface._btn(i) && surface._btn(i).activeFocus)
                        cur = i
                const next = surface._btn((cur + dir + n) % n)
                if (next) next.forceActiveFocus()
            }
            readonly property real _panelW:
                Math.max(280, Math.min(400, root.width - 40))
            readonly property real _panelH:
                Math.min(col.implicitHeight + 44,
                         Math.max(160, root.height - 40))

            Rectangle { anchors.fill: parent; color: Theme.backdrop
                        opacity: surface._in ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs : Theme.backdropMs } }
                        MouseArea { anchors.fill: parent; enabled: root._shown
                                    cursorShape: Qt.ArrowCursor
                                    onClicked: surface.focusDefault() } }
            // No dialog/sheet shadow (Pratik Dec 24):
            // backdrop wash + hairline only.
            Rectangle {
                id: panel
                anchors.centerIn: parent
                width: surface._panelW
                height: surface._panelH; radius: Theme.radiusDialog
                color: root.panelColor
                border.color: Theme.hairline; border.width: 1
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
                Column { id: col; anchors.fill: parent; anchors.margins: 22
                         spacing: 8
                    GlassIcon { visible: root._hasIcon
                                anchors.horizontalCenter: root.centered
                                    ? parent.horizontalCenter : undefined
                                name: root._hasIcon ? root.icon : ""
                                width: 40; height: 40
                                color: Theme.appAccentText }
                    // Title may embed untrusted names
                    // (batch706): PlainText, never AutoText.
                    Text { textFormat: Text.PlainText; visible: root._hasTitle
                           textFormat: Text.PlainText
                           width: parent.width; wrapMode: Text.Wrap
                           text: root._hasTitle ? root.title : ""
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.title3
                           font.weight: Font.DemiBold
                           horizontalAlignment: root.centered
                               ? Text.AlignHCenter : Text.AlignLeft }
                    Text { textFormat: Text.PlainText; visible: root._hasMessage
                           textFormat: Text.PlainText
                           width: parent.width; wrapMode: Text.Wrap
                           text: root._hasMessage ? root.message : ""
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize
                           lineHeight: Theme.lineHeightBody
                           horizontalAlignment: root.centered
                               ? Text.AlignHCenter : Text.AlignLeft }
                    Item { width: 1; height: 6 }
                    // Stacked full-width pills (default) or the
                    // auth-style side-by-side pair. One Repeater;
                    // geometry switches, model does not.
                    Grid {
                        id: btnGrid
                        width: parent.width
                        columns: root.sideBySide
                                 ? Math.max(1, root._model.length) : 1
                        // Auth grammar (round1 21:30/22:12): model
                        // is primary-first, but the pair paints
                        // Cancel LEFT, primary RIGHT.
                        layoutDirection: root.sideBySide
                                         ? Qt.RightToLeft : Qt.LeftToRight
                        spacing: 8
                        Repeater {
                            id: btnRepeater
                            model: root._model
                            delegate: GlassButton {
                                id: btn
                                required property var modelData
                                required property int index
                                label: String(btn.modelData.label)
                                primary: btn.modelData.role === "primary"
                                // Destructive secondary: grey pill,
                                // red text via danger=false + label
                                // colour override below.
                                danger: false
                                labelColor: btn.modelData.role === "destructive"
                                            ? Theme.danger : "transparent"
                                width: root.sideBySide
                                    ? (btnGrid.width
                                       - btnGrid.spacing
                                         * (root._model.length - 1))
                                      / root._model.length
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
            }
            Shortcut { sequence: "Escape"; enabled: root._shown
                       onActivated: root.doCancel() }
            Shortcut { sequences: ["Return", "Enter"]; enabled: root._shown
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
    Accessible.role: Accessible.Dialog; Accessible.name: root.title
}
