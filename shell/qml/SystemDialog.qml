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
// near-opaque card (radius 20, hairline, soft shadow),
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
    readonly property bool open: action !== ""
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
    readonly property string body: action === "logout"
        ? (System.autoLoginUser() !== ""
           ? qsTr("If you do nothing, you will be logged out automatically in 60 seconds. Automatic login is on, so you may be signed straight back in.")
           : qsTr("If you do nothing, you will be logged out automatically in 60 seconds."))
        : action === "restart"
        ? qsTr("If you do nothing, the computer will restart automatically in 60 seconds.")
        : qsTr("If you do nothing, the computer will shut down automatically in 60 seconds.")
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
                if (--win.secondsLeft <= 0) win.confirm()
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
        ShellState.closeSystemDialog()
        ShellState.requestLock()
        pendingAction = a
        powerTimer.restart()
    }
    function cancel() { ShellState.closeSystemDialog() }

    // Modal wash: Light lightens (pale grey), Dark dims --
    // GlassUI Theme.backdrop values, mirrored like other
    // shell tokens. Clicks are swallowed, never dismiss:
    // a power dialog must be answered, not clicked away.
    Rectangle { anchors.fill: parent
                color: Theme.light ? Qt.rgba(0.92, 0.92, 0.94, 0.55)
                                   : Qt.rgba(0, 0, 0, 0.45)
                MouseArea { anchors.fill: parent
                            cursorShape: Qt.ArrowCursor
                            onClicked: primaryBtn.forceActiveFocus() } }
    Rectangle { x: panel.x - 2; y: panel.y + 10
                width: panel.width + 4; height: panel.height
                radius: 22; color: Theme.shadow; opacity: 0.55 }
    Rectangle {
        id: panel
        anchors.centerIn: parent
        width: Math.max(300, Math.min(380, win.width - 40))
        height: col.implicitHeight + 44
        radius: 20
        color: Theme.light ? Qt.rgba(0.97, 0.97, 0.97, 0.97)
                           : Qt.rgba(0.14, 0.14, 0.14, 0.97)
        border.color: Theme.hairline; border.width: 1
        Accessible.role: Accessible.Dialog
        Accessible.name: win.heading
        Column { id: col; anchors.fill: parent; anchors.margins: 22
                 spacing: 8
            GlassUI.VisionLogo { width: 40; height: 40
                                 dark: !Theme.light }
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
                property bool primary: false
                signal clicked()
                width: col.width; height: 34; radius: 17
                color: pill.primary
                    ? (pillArea.pressed
                       ? Qt.darker(Theme.accent, 1.18)
                       : pillArea.containsMouse
                         ? Qt.lighter(Theme.accent, 1.12)
                         : Theme.accent)
                    : (pillArea.pressed ? Theme.off
                       : pillArea.containsMouse
                         ? Qt.rgba(Theme.light ? 0 : 1,
                                   Theme.light ? 0 : 1,
                                   Theme.light ? 0 : 1, 0.14)
                         : Theme.off)
                border.color: pill.activeFocus
                    ? (pill.primary
                       ? (Theme.light ? "#1c1c20" : "white")
                       : Theme.focusRing)
                    : Theme.hairline
                border.width: pill.activeFocus ? 2 : 1
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: pill.label
                Accessible.onPressAction: pill.clicked()
                Text { anchors.centerIn: parent; text: pill.label
                       color: pill.primary ? "white" : Theme.text
                       font.family: Theme.font; font.pixelSize: 13
                       font.weight: Font.DemiBold }
                MouseArea { id: pillArea; anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: pill.clicked() }
                Keys.onReturnPressed: pill.clicked()
                Keys.onEnterPressed: pill.clicked()
                Keys.onSpacePressed: pill.clicked()
            }
            DialogPill { id: primaryBtn; primary: true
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
    Shortcut { sequence: "Escape"; enabled: win.open
               onActivated: win.cancel() }
    Shortcut { sequences: ["Return", "Enter"]; enabled: win.open
               onActivated: cancelBtn.activeFocus
                   ? win.cancel() : win.confirm() }
}
