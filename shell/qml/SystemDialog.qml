// NO pragma ComponentBehavior: Bound here (hover segfault class).
import QtQuick
import QtQml
import QtQuick.Window
import GlassShell
import GlassUI as GlassUI
// System dialog (Pratik Dec 23: "all dialogue redesigned Mac"):
// Restart / Shut Down / Log Out get the real Mac alert instead
// of the old inline "Confirm Restart" menu row. Same grammar
// as GlassDialog in the apps (Tahoe video 07:34): full-output
// pale-grey wash in Light / black dim in Dark, centred
// near-opaque card (radius 20, hairline, no shadow),
// left-aligned Inter title/message, STACKED full-width pill
// buttons (primary accent on top, Cancel grey below), plain
// Vision mark at top-left -- no "!" disc, no stock dialog.
// Mac countdown: the primary action fires after 60 s unless
// Cancel/Esc; the remaining seconds ride the primary label.
// Confirm keeps the batch25 lock-first contract: raise the
// lock, one beat for it to paint, then the checked
// System.sessionAction -- a failed action surfaces on the
// lock, never a silent unlocked desktop.
// Persistent surface instantiated in Main.qml and driven
// imperatively (Dec 23 panel lesson: Loader/binding-only
// surfaces never mapped in the VM).
Window {
    id: win
    objectName: "systemdialog"
    readonly property string action: ShellState.systemDialogAction
    // Unknown actions never show (batch372 F10): a direct
    // systemDialogAction write bypassing requestSystemDialog
    // must not render a self-contradicting power dialog.
    readonly property bool open: action === "restart"
        || action === "shutdown" || action === "logout"
    visible: open
    color: "transparent"; flags: Qt.FramelessWindowHint
    width: Screen.width; height: Screen.height
    title: qsTr("Vision")

    readonly property string user: ShellPrefs.userFullName() !== ""
        ? ShellPrefs.userFullName() : System.userName
    readonly property string heading: action === "restart"
        ? qsTr("Are you sure you want to restart your computer now?")
        : action === "shutdown"
        ? qsTr("Are you sure you want to shut down your computer now?")
        : qsTr("Are you sure you want to quit all applications and log out %1 now?").arg(user)
    // Fallthrough is logout, matching heading/primaryLabel
    // (batch372 F10; was shutdown, mixing three actions).
    readonly property string body: action === "restart"
        ? qsTr("If you do nothing, the computer will restart automatically in 60 seconds.")
        : action === "shutdown"
        ? qsTr("If you do nothing, the computer will shut down automatically in 60 seconds.")
        : (System.autoLoginUser() !== ""
           ? qsTr("If you do nothing, you will be logged out automatically in 60 seconds. Automatic login is on, so you may be signed straight back in.")
           : qsTr("If you do nothing, you will be logged out automatically in 60 seconds."))
    readonly property string primaryLabel: action === "restart"
        ? qsTr("Restart") : action === "shutdown"
        ? qsTr("Shut Down") : qsTr("Log Out")

    property int secondsLeft: 60
    property string pendingAction: ""
    onOpenChanged: {
        if (open) {
            secondsLeft = 60
            primaryBtn.forceActiveFocus()
        }
    }
    // QA screenshot surface holds the countdown at 60 so a
    // proof shot can never auto-restart the guest; the pref
    // is never set live (qa/* grammar, Main.qml).
    readonly property bool qaHold:
        ShellPrefs.getString("qa/surface", "")
            .startsWith("systemdialog")
    Timer { id: countdown; interval: 1000; repeat: true
            running: win.open && !win.qaHold
            onTriggered: {
                // Clamp at 0: a lock-refused confirm (F1)
                // stays open, never counts into negatives.
                if (--win.secondsLeft <= 0) {
                    win.secondsLeft = 0; win.confirm() }
            } }
    // Lock-first execution (batch25 P1-A), deferred one beat
    // so the lock paints before sessionAction blocks on D-Bus.
    Timer { id: powerTimer; interval: 400
            onTriggered: {
                var a = win.pendingAction
                win.pendingAction = ""
                if (a !== "") System.sessionAction(a) } }
    function confirm() {
        if (!open) return
        var a = action
        // Lock-first means lock-or-nothing (batch372 F1):
        // without PAM requestLock refuses, and firing anyway
        // left a failed action on a silent unlocked desktop.
        // Stay open (Cancel/Esc still answer) instead.
        if (!ShellState.requestLock()) return
        ShellState.closeSystemDialog()
        pendingAction = a
        powerTimer.restart()
    }
    function cancel() { ShellState.closeSystemDialog() }

    // Modal wash: Light lightens (pale grey), Dark dims --
    // GlassUI Theme.backdrop values, mirrored like other
    // shell tokens. Clicks are swallowed, never dismiss:
    // a power dialog must be answered, not clicked away.
    Rectangle { anchors.fill: parent
                // Reduce Transparency / Increase Contrast
                // flatten the wash solid (batch372 F9).
                color: Theme.light
                    ? Qt.rgba(0.92, 0.92, 0.94, Theme._solid ? 1 : 0.55)
                    : Qt.rgba(0, 0, 0, Theme._solid ? 1 : 0.45)
                MouseArea { anchors.fill: parent
                            cursorShape: Qt.ArrowCursor
                            // Outside click never moves focus
                            // off Cancel (batch372 F4: the next
                            // Return confirmed the destructive
                            // action); refocus only if lost.
                            onClicked: if (!primaryBtn.activeFocus
                                           && !cancelBtn.activeFocus)
                                           primaryBtn.forceActiveFocus() } }
    // No drop shadow (Dec 24): hairline + backdrop wash only;
    // no fake shadow band (batch372 F11).
    Rectangle {
        id: panel
        anchors.centerIn: parent
        width: Math.min(380, Math.max(0, win.width - 40))
        height: col.implicitHeight + 44
        radius: 20
        color: Theme.light
            ? Qt.rgba(0.97, 0.97, 0.97, Theme._solid ? 1 : 0.97)
            : Qt.rgba(0.14, 0.14, 0.14, Theme._solid ? 1 : 0.97)
        border.color: Theme.hairline; border.width: 1
        Accessible.role: Accessible.Dialog
        Accessible.name: win.heading
        Accessible.description: win.body
        Column { id: col; anchors.fill: parent; anchors.margins: 22
                 spacing: 8
            GlassUI.VisionLogo { width: 40; height: 40
                                 dark: !Theme.light
                                 Accessible.ignored: true }
            Text { width: parent.width; wrapMode: Text.Wrap
                   text: win.heading; color: Theme.text
                   font.family: Theme.font; font.pixelSize: 15
                   font.weight: Font.DemiBold }
            Text { width: parent.width; wrapMode: Text.Wrap
                   text: win.body; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: 13
                   lineHeight: 1.25 }
            Item { width: 1; height: 6 }
            // Stacked full-width pills, GlassDialog grammar:
            // primary accent on top, Cancel grey below.
            component DialogPill: Rectangle {
                id: pill
                property string label: ""
                // Stable AT name: the visible primary label
                // carries the ticking "(N)" countdown, which
                // must not mutate the button name (F6).
                property string accessibleName: ""
                property bool primary: false
                // Space arms on key-down, fires on key-up
                // (batch372 F3, GlassButton grammar); Esc or
                // focus loss cancels the arm.
                property bool spaceHeld: false
                signal clicked()
                width: col.width; height: 34; radius: 17
                readonly property bool _pressed:
                    (pillArea.pressed && pillArea.containsMouse)
                    || pill.spaceHeld
                // Mac push button (batch372 F7): no hover
                // state, arrow cursor, pressed shade only
                // while held inside (drag-off un-highlights,
                // drag-back re-highlights).
                color: pill.primary
                    ? (pill._pressed
                       ? Qt.darker(Theme.accent, 1.18)
                       : Theme.accent)
                    : (pill._pressed
                       ? Qt.rgba(Theme.light ? 0 : 1,
                                 Theme.light ? 0 : 1,
                                 Theme.light ? 0 : 1,
                                 Theme.light ? 0.18 : 0.28)
                       : Theme.off)
                // Focus ring only under Keyboard navigation
                // (batch372 F8, like other shell surfaces).
                border.color: pill.activeFocus
                              && Theme.keyboardNavigation
                    ? (pill.primary
                       ? (Theme.light ? "#1c1c20" : "white")
                       : Theme.focusRing)
                    : Theme.hairline
                border.width: pill.activeFocus
                              && Theme.keyboardNavigation ? 2 : 1
                activeFocusOnTab: Theme.keyboardNavigation
                onActiveFocusChanged:
                    if (!pill.activeFocus) pill.spaceHeld = false
                Accessible.role: Accessible.Button
                Accessible.name: pill.accessibleName !== ""
                    ? pill.accessibleName : pill.label
                Accessible.onPressAction: pill.clicked()
                Text { anchors.centerIn: parent; text: pill.label
                       color: pill.primary ? "white" : Theme.text
                       font.family: Theme.font; font.pixelSize: 13
                       font.weight: Font.DemiBold
                       Accessible.ignored: true }
                MouseArea { id: pillArea; anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.ArrowCursor
                            onClicked: pill.clicked() }
                // Unmodified Return/Enter only (batch372
                // F2): Ctrl/Alt/Super+Return must never
                // confirm a power action.
                Keys.onReturnPressed: event => {
                    if (event.modifiers === Qt.NoModifier)
                        pill.clicked() }
                Keys.onEnterPressed: event => {
                    if (event.modifiers === Qt.NoModifier)
                        pill.clicked() }
                Keys.onSpacePressed: event => {
                    if (event.modifiers === Qt.NoModifier
                            && !event.isAutoRepeat)
                        pill.spaceHeld = true
                    event.accepted = true }
                Keys.onReleased: event => {
                    if (event.key !== Qt.Key_Space) return
                    if (pill.spaceHeld) pill.clicked()
                    pill.spaceHeld = false
                    event.accepted = true }
                Keys.onEscapePressed: event => {
                    if (pill.spaceHeld) {
                        pill.spaceHeld = false
                        event.accepted = true } }
            }
            DialogPill { id: primaryBtn; primary: true
                         accessibleName: win.primaryLabel
                         label: win.primaryLabel + " (" + win.secondsLeft + ")"
                         KeyNavigation.tab: cancelBtn
                         KeyNavigation.backtab: cancelBtn
                         onClicked: win.confirm() }
            DialogPill { id: cancelBtn; label: qsTr("Cancel")
                         KeyNavigation.tab: primaryBtn
                         KeyNavigation.backtab: primaryBtn
                         onClicked: win.cancel() }
        }
    }
    // Esc cancels, unless it is aborting a held Space arm
    // on a pill (batch372 F3). No Return Shortcut: it matched
    // modified Return (F2); the focused pill's Keys handlers
    // own unmodified Return/Enter, and focus always rests
    // on a pill (open + wash-click refocus-if-lost).
    Shortcut { sequence: "Escape"
               enabled: win.open && !primaryBtn.spaceHeld
                        && !cancelBtn.spaceHeld
               onActivated: win.cancel() }
}
