pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
// macOS-first alert/dialog: dim backdrop, centred glass panel, hairline,
// soft shadow, optional glyph disc, blue default button (red when
// destructive), Esc cancels, Enter confirms, Tab cycles only between
// the dialog buttons (focus trapped while shown).
// Motion spec (whole dialog family): `shown` drives the animation and
// `visible` stays true until the panel has faded out, so BOTH entrance
// and exit animate (fade + scale 0.94->1, springMs, OutCubic, no
// bounce) and either can be interrupted/reversed mid-flight by calling
// open()/close() again. Reduce Motion collapses durations via Theme.
// The whole backdrop/panel/button tree is Loader-built on first open
// and destroyed after the exit fade: every app window used to carry a
// full dialog (texts, two GlassButtons, three Shortcuts) from startup
// for a surface most sessions never show.
// No Windows dialog look. Original component.
Item {
    id: root
    property string title: ""
    property string message: ""
    property string glyph: ""
    // Drawn MacTahoe symbolic glyph for the disc (GlassIcon name);
    // wins over the text glyph when set. Alert/About used
    // unicode "!" / "◉" text, which renders per-font.
    property string icon: ""
    readonly property bool _hasIcon: root.icon.length > 0
    property string confirmLabel: qsTr("OK")
    property string cancelLabel: qsTr("Cancel")
    property bool showCancel: true
    property bool destructive: false
    // Near-opaque panel: Theme.glassStrong alpha (~0.69) lets window
    // content ghost through dialog text; mac alerts are solid.
    readonly property color panelColor: Theme.panelColor
    readonly property bool shown: _shown
    property bool _shown: false
    readonly property bool _hasGlyph: root.glyph.length > 0
                                      || root._hasIcon
    readonly property bool _hasTitle: root.title.length > 0
    readonly property bool _hasMessage: root.message.length > 0
    signal confirmed(); signal cancelled()
    // Panel opacity lives inside the Loader; mirror it so `visible`
    // (and the Loader itself) outlive the exit fade, then destroy.
    readonly property real _panelOpacity:
        dialogLoader.item ? dialogLoader.item.panelOpacity : 0
    // Shared alive gate: visible + Loader active each re-ran the
    // same shown/opacity test per fade frame.
    readonly property bool _alive: root._shown || root._panelOpacity > 0.01
    visible: root._alive
    anchors.fill: parent
    z: 20000

    property var _returnFocus: null
    function open() {
        // Re-open while shown must not steal focus back to
        // Confirm from a user who tabbed to Cancel.
        const wasShown = root._shown
        if (!wasShown && Window.window)
            root._returnFocus = Window.window.activeFocusItem
        root._shown = true
        // Default button takes focus without a ring (focus-
        // visible): clear any stale keyboard modality first.
        if (!wasShown)
            Theme.keyboardFocus = false
        if (wasShown)
            return
        // Loader activation is synchronous; focus confirm now, with a
        // callLater fallback if the item lands a frame later.
        if (dialogLoader.item)
            dialogLoader.item.focusConfirm()
        else
            Qt.callLater(root._focusConfirmLater) // named, no closure
    }
    function _focusConfirmLater() {
        if (root._shown && dialogLoader.item)
            dialogLoader.item.focusConfirm()
    }
    function close() {
        if (!root._shown)
            return // never steal focus for a dialog that is not up
        root._shown = false
        // Restore focus to the invoker (mac grammar); guard a
        // destroyed/hidden invoker instead of stranding focus.
        var t = root._returnFocus; root._returnFocus = null
        if (t && t.visible && t.enabled !== false)
            t.forceActiveFocus()
    }
    // Guarded: a second confirm/cancel (double Enter, shortcut
    // racing the button) emitted confirmed() twice.
    function doConfirm() {
        if (!root._shown) return
        root.close(); root.confirmed()
    }
    function doCancel() {
        if (!root._shown) return
        root.close(); root.cancelled()
    }

    Loader {
        id: dialogLoader
        width: parent.width; height: parent.height
        active: root._alive
        sourceComponent: Item {
            id: surface
            readonly property real panelOpacity: panel.opacity
            // Entrance from a freshly built tree: start hidden, flip
            // _entered next frame so opacity/scale Behaviors run.
            property bool _entered: false
            // Shared in gate for backdrop/panel opacity + scale.
            readonly property bool _in: root._shown && surface._entered
            function _enter() { surface._entered = true }
            Component.onCompleted: Qt.callLater(surface._enter)
            function focusConfirm() { confirmBtn.forceActiveFocus() }
            // Equal button width computed once (both buttons bound
            // the identical Math.max over both implicit widths).
            readonly property real _btnWidth: Math.max(0, Math.min(
                Math.max(96, cancelBtn.implicitWidth,
                         confirmBtn.implicitWidth),
                (surface._panelW - 44 - (root.showCancel ? 10 : 0))
                    / (root.showCancel ? 2 : 1)))
            // Panel clamp cached (shadow + panel bindings each
            // re-ran the same Math.min/max on window resize).
            readonly property real _panelW: Math.max(0,
                Math.min(400, Math.max(200, root.width - 40),
                         Math.max(0, root.width - 40)))
            readonly property real _panelH: Math.max(0,
                Math.min(col.implicitHeight + 44,
                         Math.max(160, root.height - 40),
                         Math.max(0, root.height - 40)))

            Rectangle { width: parent.width; height: parent.height
                        color: Theme.backdrop
                        opacity: surface._in ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs : Theme.backdropMs } }
                        MouseArea { width: parent.width
                                    height: parent.height
                                    enabled: root._shown
                                    onPressed: Theme.keyboardFocus = false
                                    onClicked: confirmBtn.forceActiveFocus() } }
            Rectangle { x: panel.x; y: panel.y + Theme.shadowCentredY
                        width: panel.width
                        height: panel.height; radius: Theme.radiusDialog
                        color: Theme.shadowSoft; opacity: panel.opacity }
            Rectangle {
                id: panel
                x: (parent.width - width) / 2
                y: (parent.height - height) / 2
                width: surface._panelW
                height: surface._panelH; radius: Theme.radiusDialog
                clip: true // short window: buttons clip, not spill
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
                    duration: root._shown ? Theme.dialogInMs : Theme.dialogOutMs
                    easing.type: Easing.OutCubic } }
                Column { id: col; x: 22; y: 22
                         width: Math.max(0, parent.width - 44)
                         height: Math.max(0, parent.height - 44)
                         spacing: 10
                    // Direct parts (visible toggles; Column ignores
                    // invisible children): the dialog tree is already
                    // built on first open, so inner Loaders for the
                    // almost-always-present glyph/title/message were
                    // three extra objects per dialog.
                    Rectangle { visible: root._hasGlyph
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 52; height: 52; radius: Theme.radiusCard
                            color: root.destructive ? Theme.dangerFill
                                                    : Theme.accentFill
                            border.color: Theme.hairline; border.width: 1
                            GlassIcon { visible: root._hasIcon
                                   x: (parent.width - 28) / 2
                                   y: (parent.height - 28) / 2
                                   width: 28; height: 28
                                   name: root._hasIcon ? root.icon : ""
                                   weight: "fill"
                                   color: root.destructive ? "white"
                                                           : Theme.accentInk }
                            Text { visible: !root._hasIcon
                                   x: (parent.width - width) / 2
                                   y: (parent.height - height) / 2
                                   text: !root._hasIcon && root._hasGlyph
                                         ? root.glyph : ""
                                   // accentInk: white vanished on a
                                   // pale-yellow accent disc.
                                   color: root.destructive ? "white"
                                                           : Theme.accentInk
                                   font.family: Theme.font
                                   font.pixelSize: 24; font.bold: true } }
                    Text { visible: root._hasTitle
                           width: parent.width; wrapMode: Text.Wrap
                           // Long title/message clipped the
                           // buttons out of the clamped panel.
                           maximumLineCount: 2; elide: Text.ElideRight
                           text: root._hasTitle ? root.title : ""
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.title3; font.bold: true
                           horizontalAlignment: Text.AlignHCenter }
                    Text { visible: root._hasMessage
                           width: parent.width; wrapMode: Text.Wrap
                           maximumLineCount: 8; elide: Text.ElideRight
                           text: root._hasMessage ? root.message : ""
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize
                           lineHeight: Theme.lineHeightBody
                           horizontalAlignment: Text.AlignHCenter }
                    Item { width: 1; height: 4 }
                    // Equal-width buttons, centred as one group (mac alert grammar).
                    Row { anchors.horizontalCenter: parent.horizontalCenter; spacing: 10
                        GlassButton { id: cancelBtn
                                      label: root.cancelLabel.length > 0
                                             ? root.cancelLabel : qsTr("Cancel")
                                      visible: root.showCancel
                                      width: surface._btnWidth
                                      KeyNavigation.tab: confirmBtn
                                      KeyNavigation.backtab: confirmBtn
                                      onClicked: root.doCancel() }
                        GlassButton { id: confirmBtn
                                      label: root.confirmLabel.length > 0
                                             ? root.confirmLabel : qsTr("OK")
                                      primary: !root.destructive
                                      danger: root.destructive
                                      width: surface._btnWidth
                                      KeyNavigation.tab: root.showCancel ? cancelBtn : confirmBtn
                                      KeyNavigation.backtab: root.showCancel ? cancelBtn : confirmBtn
                                      onClicked: root.doConfirm() } } } }
            Shortcut { sequence: "Escape"; enabled: root._shown
                       onActivated: root.doCancel() }
            // Focused button's own Return handler normally wins; if focus was
            // lost, Enter confirms -- but never overrides a focused Cancel.
            // One Shortcut, both sequences (was two objects).
            Shortcut { sequences: ["Return", "Enter"]; enabled: root._shown
                       onActivated: root.showCancel && cancelBtn.activeFocus
                                    ? root.doCancel() : root.doConfirm() }
        }
    }
    Accessible.role: Accessible.Dialog
    Accessible.name: root._hasTitle ? root.title : root.message
    Accessible.description: root._hasTitle ? root.message : ""
}
