
import QtQuick
import QtQuick.Window
import QtQuick.Shapes
import GlassUI
import GlassSettings
// Team1 Input & Accounts: Internet Accounts, Passwords & Keys, Apps, Devices, Keyboard, Trackpad, Mouse, Printers & Scanners, Advanced.
// Grouped inset mac grammar: hero card, floating grouped cards,
// 13px Inter, hairline separators, blue-ON toggles, pickers,
// subpages with interruptible slide. Real backend rows call
// Backend / PersonalInput invokables; everything else persists via
// Backend.prefGet/prefSet and is labelled backend-pending in its
// detail — no row fakes an effect.
Flickable {
    id: root
    property string pane: "Keyboard"
    property string sub: ""
    property int prefRev: 0
    property double _lastRefreshMs: 0 // bumped on prefSet so row values re-read
    property string subTitle: ""
    property var stack: []
    property string pendingReset: "" // reset-all-settings | network-reset
    // batch1012 (Testing1009 F2/F3/F4/F5): deferred refresh,
    // destructive confirm, focus restore, pane-scoped error/status.
    property bool _pendingRefresh: false
    property string pendingAction: ""
    property string pendingActionTitle: ""
    property string _restoreFocusLabel: ""
    property string _errorPane: ""; property string _errorSub: ""
    property string _statusPane: ""; property string _statusSub: ""
    readonly property bool _hasPendingRows: {
        for (var i = 0; i < root.sections.length; ++i)
            for (var j = 0; j < root.sections[i][1].length; ++j)
                if (String(root.sections[i][1][j][1] || "")
                        .indexOf("backend pending") >= 0) return true
        return false }
    contentHeight: col.implicitHeight + 48; clip: true

    // Tabbing rows walked focus below the Flickable fold, clipped
    // and invisible; reveal the focused control (Clock grammar).
    Connections { target: root.Window.window
        function onActiveFocusItemChanged() {
            var item = root.Window.window
                       ? root.Window.window.activeFocusItem : null
            if (!item || !root.visible) return
            for (var n = item; n; n = n.parent)
                if (n === col) {
                    var y = item.mapToItem(col, 0, 0).y
                    if (y < root.contentY)
                        root.contentY = Math.max(0, y - 8)
                    else if (y + item.height
                             > root.contentY + root.height)
                        root.contentY = y + item.height
                                        - root.height + 8
                    return
                }
        } }
    boundsBehavior: Flickable.StopAtBounds
    flickDeceleration: 6000; maximumFlickVelocity: 1400
    // Native scroll (Pratik, told 3x -- Dec 22): interactive
    // Flickable like Files, wheel + drag + flick from Qt itself.
    // The old interactive:false + custom WheelHandler killed drag
    // scroll by design and its delta maths clamped dead on
    // Wayland/VMware. pressDelay lets a drag steal from rows
    // before they press; a plain tap still clicks the row.
    flickableDirection: Flickable.VerticalFlick
    pressDelay: 50

    readonly property var pages: {"Internet Accounts": [["Accounts", [["Accounts on this computer", "Mail and Calendar accounts the apps have on file", "realInfo", "accountSummary", "", ""], ["Add Account…", "Mail, calendar, contacts, notes and files", "nav", "", "", "acct-add"]]]], "Passwords & Keys": [["Vault", [["Secret service", "org.freedesktop.secrets owner on the session bus · nothing is read or stored here", "realInfo", "secretService", "", ""], ["All passwords", "Collections in the system keyring · counts only, nothing unlocked or read", "realInfo", "secretCollections", "", ""], ["Passkeys", "None yet", "info", "", "", ""], ["Verification codes", "TOTP codes live in Passwords · count only, no secret is read here", "realInfo", "verificationCodes", "", ""], ["Wi-Fi passwords", "Saved Wi-Fi profiles in NetworkManager · secrets are not read here", "realInfo", "wifiProfiles", "", ""], ["Deleted", "Recently deleted entries in Passwords — restore or delete permanently there", "realInfo", "deletedPasswords", "", ""]]], ["Safety", [["Security recommendations", "Opens the vault manager, where weak or reused passwords are checked after unlock · Settings never reads passwords", "action", "", "", "password-manager"], ["AutoFill passwords", "KDE Wallet subsystem apps read saved passwords from · kwalletrc; already-open wallets stay open until sign-out", "realToggle", "walletFill", "", ""], ["AutoFill verification codes", "A code in a notification is copied to the clipboard for pasting · enforced by the shell (see AutoFill & Passwords for delete-after-use)", "toggle", "passwords-keys-autofill-verification-codes", true, ""], ["Share passwords with family / groups", "The vault is per-user · passwords are not shared with family or groups, and other local accounts have their own vault", "realInfo", "passwordSharing", "", ""], ["Import / Export", "Opens your vault manager · encrypted export only", "action", "", "", "password-manager"]]]], "Apps": [["Installed", [["Installed applications", "Full list lives in the Store › Installed", "info", "", "", ""], ["Sort by", "Launcher and Search app order, applied live", "picker", "apps-sort-by", ["Name", "Size", "Recently added"], ""], ["Archive unused apps", "Monthly timer removes unused Flatpak runtimes (flatpak uninstall --user --unused)", "realToggle", "archiveUnused", "", ""], ["Offload unused apps automatically", "Weekly timer removes unused Flatpak runtimes only (flatpak uninstall --unused --user) · apps are never removed · Store keeps the timer in step", "toggle", "apps-offload-unused-apps-automatically", false, ""]]], ["Default Apps", [["Web browser", "Links open in this browser · xdg-settings", "defaultApp", "browser", "", ""], ["Mail", "Mail links open in this app · xdg-mime", "defaultApp", "mail", "", ""], ["File manager", "Folders open in this app · xdg-mime", "defaultApp", "fileManager", "", ""], ["Music", "Audio files open in this app · xdg-mime", "defaultApp", "music", "", ""], ["Photos", "Images open in this app · xdg-mime", "defaultApp", "photos", "", ""], ["Terminal", "Default terminal · xdg-terminals.list and KDE TerminalApplication", "defaultApp", "terminal", "", ""], ["Reset all defaults…", "Remove pinned defaults from mimeapps.list; system defaults apply again", "action", "", "", "reset-defaults"]]], ["Startup & Background", [["Open at Login…", "Login items", "nav", "", "", "login-items2"], ["Allow apps in background", "User background services · ~/.config/systemd/user", "realInfo", "backgroundServices", "", ""], ["Removable media action", "When a removable volume mounts · enforced by the shell", "picker", "apps-removable-media-action", ["Ask", "Open in Files", "Do nothing"], ""], ["Download apps over metered connections", "Off: Store queues installs and updates while NetworkManager reports a metered connection, then retries unmetered", "toggle", "apps-download-apps-over-metered-connections", false, ""]]]], "Devices": [["Nearby Devices", [["Paired devices", "Bluetooth paired devices · bluetoothctl, read-only", "realInfo", "pairedDevices", "", ""], ["Pair a device…", "Opens Bluetooth settings, where pairing happens", "action", "", "", "pair-device"]]], ["Continuity", [["Shared clipboard", "KDE Connect clipboard plugin for each paired device · pair your phone first in KDE Connect (KDE Connect app on the phone); the plugin must also be on there", "realToggle", "sharedClipboard", "", ""], ["Notifications from phone", "KDE Connect notifications plugin for each paired device · pair your phone first in KDE Connect; the plugin must also be on in KDE Connect on the phone", "realToggle", "phoneNotifications", "", ""], ["File transfer", "Receive files over Bluetooth · BlueZ OBEX user service", "realToggle", "btFileTransfer", "", ""], ["Handoff", "Share files and links to a paired device via the KDE Connect share plugin — not app-state handoff · pair your phone first in KDE Connect", "realToggle", "handoffShare", "", ""], ["Cast / mirror targets", "Discovered on this network (AirPlay / Cast), read-only", "realInfo", "castTargets", "", ""]]], ["Cameras & USB", [["Cameras", "Per-camera controls appear when a camera is connected", "info", "", "", ""], ["USB connection notifications", "Notify when a USB device connects · enforced by the shell", "toggle", "devices-usb-connection-notifications", true, ""], ["Notify if a device has issues charging", "Low-battery warning in the menu bar at 20% or below · enforced by the shell", "toggle", "devices-notify-if-a-device-has-issues-charging", true, ""]]]], "Keyboard": [["Keyboard", [["Key repeat rate", "How fast a held key repeats · KWin applies it, next sign-in if KWin is not running", "realSlider", "keyRate", "", ""], ["Delay until repeat", "Pause before a held key repeats · KWin applies it, next sign-in if KWin is not running", "realSlider", "keyDelay", "", ""], ["Press fn key to", "Emoji opens Search emoji results (Enter copies), input source switches the KWin layout, dictation starts the mic · needs a readable keyboard device (input group) · enforced by the shell", "picker", "keyboard-press-fn-key-to", ["Show Emoji & Symbols", "Change input source", "Start dictation", "Do Nothing"], ""], ["Keyboard navigation", "Tab and Shift-Tab move through Search and Launcher results · enforced by the shell", "toggle", "keyboard-keyboard-navigation", false, ""], ["Use F1, F2, etc. as standard function keys", "Apple keyboards · hid_apple fnmode, administrator approval may be asked", "realToggle", "fnStandard", "", ""], ["Modifier Keys…", "Remap Caps Lock, Control, Option and Command", "nav", "", "", "modifier-keys"]]], ["Input Sources", [["Input sources", "Keyboard layouts configured in kcminputrc", "realInfo", "inputLayout", "", ""], ["Add input source…", "Append a keyboard layout · kcminputrc LayoutList, KWin applies it", "realPicker", "addLayout", ["English (US)", "English (UK)", "English (India)", "German", "French", "Spanish", "Italian", "Japanese"], ""], ["Show input menu in menu bar", "First configured layout code in the menu bar · click opens Keyboard settings, applied live", "toggle", "keyboard-show-input-menu-in-menu-bar", true, ""], ["Automatically switch to a document's input source", "Separate layout per application · kcminputrc SwitchingPolicy", "realToggle", "autoLayout", "", ""], ["Text Replacements…", "Shortcuts that expand as you type", "nav", "", "", "text-replacements"], ["Correct spelling automatically", "Common typos are corrected in shell text fields (Search, Launcher) as you type · applied live", "toggle", "keyboard-correct-spelling-automatically", true, ""], ["Capitalise words automatically", "First letter of a sentence is capitalised in shell text fields, applied live", "toggle", "keyboard-capitalise-words-automatically", true, ""], ["Add full stop with double-space", "Double-space ends a sentence in shell text fields, applied live", "toggle", "keyboard-add-full-stop-with-double-space", true, ""], ["Use smart quotes and dashes", "Straight quotes, double hyphens and ellipses become typographic in shell text fields, applied live", "toggle", "keyboard-use-smart-quotes-and-dashes", true, ""]]], ["Dictation", [["Dictation", "Type with your voice from the menu-bar mic · whisper.cpp transcribes on this computer and types or copies the text · needs whisper-cli and a ggml model, the mic names what is missing", "toggle", "keyboard-dictation", false, ""], ["Language", "Language dictation transcribes in · read by the shell mic each time you dictate", "picker", "keyboard-language", ["English (India)", "हिन्दी", "मराठी"], ""], ["Microphone", "Default input device for dictation (wpctl)", "realPicker", "dictationMic", "", ""], ["Shortcut", "Double-press starts or stops dictation (the Dictation row above must be on) · needs a readable keyboard device (input group) · enforced by the shell", "picker", "keyboard-shortcut", ["Press fn Twice", "Press Control Twice", "Off"], ""]]], ["Shortcuts", [["Keyboard Shortcuts…", "Launcher, Mission Control, screenshots and more", "nav", "", "", "shortcuts"]]]], "Trackpad": [["Point & Click", [["Tracking speed", "Pointer speed on detected trackpads · libinput via kcminputrc, KWin applies it", "realSlider", "tpSpeed", "", ""], ["Click pressure", "How firm a press-and-hold (force click) on a Dock icon must be · firmer opens its menu sooner · enforced by the shell", "slider", "trackpad-click-pressure", 0.5, ""], ["Force click and haptic feedback", "Press and hold a Dock icon to open its menu · this trackpad has no haptic motor to buzz · enforced by the shell", "toggle", "trackpad-force-click-and-haptic-feedback", true, ""], ["Tap to click", "Tap the trackpad to click · libinput via kcminputrc, KWin applies it", "realToggle", "tpTap", "", ""], ["Look up & data detectors", "In shell text fields: three-finger tap (middle click) or press-and-hold for force click looks the word up in Search · enforced by the shell", "picker", "trackpad-look-up-data-detectors", ["Force click with one finger", "Tap with three fingers", "Off"], ""], ["Secondary click", "Click method on detected trackpads · libinput via kcminputrc, KWin applies it", "realPicker", "tpSecondary", ["Click or tap with two fingers", "Click in bottom-right corner", "Off"], ""]]], ["Scroll & Zoom", [["Natural scrolling", "Content follows your fingers · libinput via kcminputrc, KWin applies it", "realToggle", "tpNatural", "", ""], ["Zoom in or out (pinch)", "Three-finger pinch zooms · KWin zoom effect; off also turns off keyboard zoom", "realToggle", "pinchZoom", "", ""], ["Smart zoom (double-tap with two fingers)", "Double-tap the desktop to zoom the picture · enforced by the shell", "toggle", "trackpad-smart-zoom-double-tap-with-two-fingers", true, ""], ["Rotate", "Two-finger rotate turns the desktop picture · enforced by the shell", "toggle", "trackpad-rotate", true, ""]]], ["More Gestures", [["Swipe between pages", "Horizontal scrolling in shell panels switches panels · shared with Mouse swipe between pages, applied live", "picker", "trackpad-swipe-between-pages", ["Scroll left or right with two fingers", "Off"], ""], ["Swipe between full-screen apps", "Horizontal swipe on the desktop switches Space (KWin) · shared with Mouse, finger count is not reported to the shell · enforced by the shell", "picker", "trackpad-swipe-between-full-screen-apps", ["Swipe with three fingers", "Swipe with four fingers", "Off"], ""], ["Notification Centre", "Two-finger swipe in from the right edge of the desktop opens Notification Centre · enforced by the shell", "picker", "trackpad-notification-centre", ["Swipe left from the right edge with two fingers", "Off"], ""], ["Mission Control", "Four-finger swipe up opens Mission Control · kwinrc [Effect-glass-mission-control]; Off disables the gesture only", "realPicker", "overviewGesture", ["Swipe up with four fingers", "Off"], ""], ["App Exposé", "Four-finger swipe down shows all windows · KWin Present Windows effect, kwinrc [Plugins]; Off disables the effect", "realPicker", "appExpose", ["Swipe down with four fingers", "Off"], ""], ["Launcher", "Pinch on the desktop opens the Launcher · enforced by the shell", "picker", "trackpad-launchpad", ["Pinch with thumb and three fingers", "Off"], ""], ["Show Desktop", "Spread on the desktop shows the desktop (KWin) · enforced by the shell", "picker", "trackpad-show-desktop", ["Spread with thumb and three fingers", "Off"], ""], ["Dragging style", "Tap-and-drag / drag lock on detected trackpads · libinput via kcminputrc", "realPicker", "dragStyle", ["Standard", "Three-finger drag", "Drag lock"], ""]]]], "Mouse": [["Mouse", [["Tracking speed", "Pointer speed on detected mice · libinput via kcminputrc, KWin applies it", "realSlider", "mouseSpeed", "", ""], ["Natural scrolling", "Content follows the wheel · libinput via kcminputrc, KWin applies it", "realToggle", "mouseNatural", "", ""], ["Secondary click", "Primary button side on detected mice · libinput LeftHanded via kcminputrc", "realPicker", "mouseSide", ["Click on left side", "Click on right side"], ""], ["Smart zoom", "Double-click the desktop to zoom the picture · enforced by the shell", "toggle", "mouse-smart-zoom", true, ""], ["Swipe between pages", "Horizontal scrolling in shell panels switches panels · shared with Trackpad swipe between pages, applied live", "picker", "mouse-swipe-between-pages", ["Scroll left or right with one finger", "Off"], ""], ["Swipe between full-screen apps", "Horizontal scroll on the desktop switches Space (KWin) · shared with Trackpad · enforced by the shell", "picker", "mouse-swipe-between-full-screen-apps", ["Swipe with two fingers", "Off"], ""]]], ["Buttons & Pointer", [["Double-click speed", "How quickly two clicks count as one · kdeglobals DoubleClickInterval", "realSlider", "dblClick", "", ""], ["Scrolling speed", "Wheel scroll factor on detected mice · libinput via kcminputrc", "realSlider", "mouseScroll", "", ""], ["Buttons and DPI", "Detected mice · per-device DPI needs vendor tooling", "realInfo", "mouseDevices", "", ""], ["Set Up Bluetooth Mouse…", "Pair a Bluetooth mouse in Bluetooth settings", "info", "", "", ""], ["Advanced…", "Pointer precision and scrolling behaviour", "nav", "", "", "mouse-advanced"]]]], "Printers & Scanners": [["Printers & Scanners", [["Printers", "Printers reported by CUPS", "realInfo", "printerCount", "", ""], ["Add Printer, Scanner or Fax…", "Opens the CUPS admin page · administrator sign-in there", "action", "", "", "add-printer"]]], ["Defaults", [["Default printer", "Your user default — click a printer above to change it", "realInfo", "defaultPrinter", "", ""], ["Default paper size", "Default media for the default printer · lpoptions", "realPicker", "paperSize", "", ""], ["Share printers on this network", "CUPS printer sharing · cupsctl, confirmed by re-reading", "realToggle", "printerSharing", "", ""], ["Let the system manage my default printer", "Off pins your default in ~/.cups/lpoptions; on lets CUPS manage it", "realToggle", "managePrinter", "", ""]]]], "Advanced": [["Developer", [["Developer mode", "Let debuggers inspect your apps · kernel.yama.ptrace_scope, administrator approval may be asked", "realToggle", "developerMode", "", ""], ["Diagnostics & usage data", "Weekly local report in Documents/Vision Diagnostics for you to review or share by hand · nothing is uploaded", "realToggle", "diagnosticsReport", false, ""], ["Diagnostics payload", "Exactly what would be sent", "realInfo", "diagnosticsSummary", "", ""], ["Automation", "User units, service menus and login items on this computer", "realInfo", "automationSummary", "", ""]]], ["Settings Data", [["Export settings", "Human-readable file in Documents, secrets excluded", "action", "", "", "export-settings"], ["Last export", "Where the last export was written", "realInfo", "exportStatus", "", ""], ["Import settings…", "Applies vision-settings-export.txt from Documents", "action", "", "", "import-settings"], ["Settings history", "Changes recorded locally in Settings, newest last", "realInfo", "settingsHistory", "", ""], ["Undo last change…", "Restore the previous value of the last recorded change", "action", "", "", "undo-last-change"], ["Device management profiles", "None installed", "info", "", "", ""]]], ["Reset", [["Reset all settings…", "Clears Vision Settings + shared personalisation · KDE/system config and your files are untouched", "action", "", "", "reset-all-settings"], ["Transfer or reset this computer", "Opens the Vision OS installer, where migration and erase live", "action", "", "", "open-installer"], ["Network reset…", "Forget every saved NetworkManager profile", "action", "", "", "network-reset"]]]]}
    readonly property var subpages: {"acct-add": [["Add Account", [["Provider", "Mail and Calendar are written into those apps below · Contacts, Reminders and Notes use the Calendar (CalDAV) provider's DAV server · Google, Microsoft and Other sign in through the system account manager", "picker", "acct-add-provider", ["Mail (IMAP)", "Calendar (CalDAV)", "Google", "Microsoft", "Other"], ""], ["Email address", "Account sign-in name, written when you add the account · no password is collected here", "formText", "acct-add-email", "", ""], ["Server", "IMAP host, or CalDAV address (https) · written when you add the account", "formText", "acct-add-server", "", ""], ["Mail", "Writes the account into Glass Mail · it has no IMAP transport yet, so no mail syncs until that lands", "check", "acct-add-mail", true, ""], ["Contacts", "CardDAV sync through vdirsyncer to a local folder, hourly · Glass Contacts does not read it yet", "check", "acct-add-contacts", false, ""], ["Calendars", "Writes the CalDAV account into Glass Calendar · enter the password in Calendar Accounts there, then calendars sync", "check", "acct-add-calendars", true, ""], ["Reminders", "Syncs as VTODO with the Calendar account in Glass Calendar · Glass Reminders does not read them yet", "check", "acct-add-reminders", false, ""], ["Notes", "CalDAV notes (VJOURNAL) sync through vdirsyncer to a local folder, hourly · Glass Notes uses its own folder sync", "check", "acct-add-notes", false, ""], ["Add account", "Writes the checked Mail or Calendar account above · Google, Microsoft and Other open the system account manager", "action", "", "", "add-account"]]]], "login-items2": [], "modifier-keys": [["Modifier Keys", [["Caps Lock", "What Caps Lock does · xkb option in kcminputrc, KWin applies it", "realPicker", "capsLock", "", ""], ["Control", "Swap modifier keys · xkb option in kcminputrc, KWin applies it", "realPicker", "modControl", ["Control", "Command (swap)", "Option (swap)"], ""], ["Option", "Swap modifier keys · xkb option in kcminputrc, KWin applies it", "realPicker", "modOption", ["Option", "Command (swap)", "Control (swap)"], ""], ["Command", "Swap modifier keys · xkb option in kcminputrc, KWin applies it", "realPicker", "modCommand", ["Command", "Option (swap)", "Control (swap)"], ""], ["Function (fn)", "Remapped system-wide by keyd · administrator approval may be asked · keyboards whose fn never reaches the OS are unaffected", "realPicker", "fnKey", ["Function", "Control", "No Action"], ""]]]], "text-replacements": [["Text Replacements", [["How it works", "Type a shortcut then a space in Search or Launcher and it expands · enforced by the shell", "info", "", "", ""]]]], "shortcuts": [["Keyboard Shortcuts", [["Launcher & Dock", "", "nav", "", "", "shortcut-cat"], ["Mission Control", "", "nav", "", "", "shortcut-cat"], ["Keyboard", "", "nav", "", "", "shortcut-cat"], ["Input Sources", "", "nav", "", "", "shortcut-cat"], ["Screenshots", "", "nav", "", "", "shortcut-cat"], ["Search", "", "nav", "", "", "shortcut-cat"], ["Accessibility", "", "nav", "", "", "shortcut-cat"], ["App Shortcuts", "", "nav", "", "", "shortcut-cat"], ["Function Keys", "", "nav", "", "", "shortcut-cat"]]]], "shortcut-cat": [["{app}", [["Shortcuts", "Custom bindings in kglobalshortcutsrc", "realInfo", "shortcutSummary-{app}", "", ""], ["Restore defaults…", "Remove custom bindings · system defaults apply again", "action", "", "", "restore-shortcuts"]]]], "mouse-advanced": [["Advanced", [["Pointer precision", "Adaptive acceleration on, flat 1:1 movement off · libinput profile", "realToggle", "precision", "", ""], ["Scroll direction", "Wheel direction on detected mice · libinput via kcminputrc", "realPicker", "scrollDir", "", ""], ["Middle-button emulation", "Press left and right together for a middle click · libinput via kcminputrc", "realToggle", "middleEmulation", "", ""]]]]}
    readonly property var sections: root.sub.length > 0
        ? (root.subpages[root.sub] || []) : (root.pages[root.pane] || [])
    property real slide: 0
    property real fade: 1
    Behavior on slide { NumberAnimation { duration: Theme.springMs
                                           easing.type: Easing.OutCubic } }
    Behavior on fade { NumberAnimation { duration: Theme.fadeMs
                                          easing.type: Easing.OutCubic } }
    // Sheets are opened by the owning pane file (only where macOS
    // grammar calls for one); goSub routes "sheet:<id>" targets here.
    signal sheetRequested(string id, string title)
    function goSub(title, target) {
        if (target.indexOf("sheet:") === 0) {
            root.sheetRequested(target.slice(6), title); return }
        if (root.subpages[target] === undefined) return // F9 unknown: never strand on blank
        root.stack = root.stack.concat([{ sub: root.sub, title: root.subTitle }])
        root.slide = 22; root.fade = 0.25
        root.subTitle = title; root.sub = target
        root.contentY = 0; root.slide = 0; root.fade = 1
        root.refreshReal()
        Qt.callLater(function() { subHeading.forceActiveFocus() })
    }
    function resetSub() {
        root.stack = []; root.sub = ""; root.subTitle = ""
        root.contentY = 0; root.refreshReal() }
    function goBack() {
        // Empty stack with a sub open = deep link / openSub entry
        // (Software Update): pop to the pane root, never strand.
        if (root.stack.length === 0) {
            if (root.sub.length > 0) {
                root._restoreFocusLabel = root.subTitle
                root.resetSub() }
            return }
        var prev = root.stack[root.stack.length - 1]
        root._restoreFocusLabel = root.subTitle
        root.stack = root.stack.slice(0, -1)
        root.slide = -22; root.fade = 0.25
        root.sub = prev.sub; root.subTitle = prev.title
        root.contentY = 0; root.slide = 0; root.fade = 1
        root.refreshReal()
    }
    onPaneChanged: { root.sub = ""; root.subTitle = ""; root.stack = []
                     root.contentY = 0; root.slide = 14; root.slide = 0
                     root.refreshReal() }
    onVisibleChanged: if (visible) root.refreshReal()
    Connections { target: PersonalInput
        function onErrorChanged() {
            root._errorPane = root.pane; root._errorSub = root.sub }
        function onStatusChanged() {
            root._statusPane = root.pane; root._statusSub = root.sub } }
    Component.onCompleted: {
        if (Backend.initialSub.length > 0
                && root.subpages[Backend.initialSub]) {
            root.sub = Backend.initialSub
            root.subTitle = Backend.initialSubTitle.length > 0
                ? Backend.initialSubTitle : Backend.initialSub }
        root._errorPane = root.pane; root._errorSub = root.sub
        root._statusPane = root.pane; root._statusSub = root.sub
        root.refreshReal() }
    // Default apps (xdg-settings/xdg-mime via Backend): role is the
    // row key — "browser" | "mail" | "fileManager".
    function defaultAppsFor(role) {
        return role === "browser" ? Backend.browserApps
             : role === "mail" ? Backend.mailApps
             : role === "calendar" ? Backend.calendarApps
             : role === "music" ? Backend.musicApps
             : role === "photos" ? Backend.photosApps
             : role === "terminal" ? Backend.terminalApps
             : Backend.fileManagerApps
    }
    function defaultAppId(role) {
        return role === "browser" ? Backend.defaultBrowserId
             : role === "mail" ? Backend.defaultMailId
             : role === "calendar" ? Backend.defaultCalendarId
             : role === "music" ? Backend.defaultMusicId
             : role === "photos" ? Backend.defaultPhotosId
             : role === "terminal" ? Backend.defaultTerminalId
             : Backend.defaultFileManagerId
    }
    function defaultAppName(role) {
        var n = role === "browser" ? Backend.defaultBrowser
              : role === "mail" ? Backend.defaultMail
              : role === "calendar" ? Backend.defaultCalendar
              : role === "music" ? Backend.defaultMusic
              : role === "photos" ? Backend.defaultPhotos
              : role === "terminal" ? Backend.defaultTerminal
              : Backend.defaultFileManager
        return n.length > 0 ? n : qsTr("Not set")
    }
    function handleNav(title, target) {
        if (target === "export-settings") Backend.exportSettings()
        else if (target === "undo-last-change"
                 || target === "import-settings"
                 || target === "restore-shortcuts"
                 || target === "reset-defaults") {
            root.pendingAction = target
            root.pendingActionTitle = root.subTitle
            confirmDialog.open() }
        else if (target === "add-printer")
            PersonalInput.openPrinterAdmin()
        else if (target === "password-manager")
            PersonalInput.openPasswordManager()
        else if (target === "open-installer")
            PersonalInput.openInstaller()
        else if (target === "pair-device")
            PersonalInput.openPairDevice()
        else if (target === "add-account") {
            PersonalInput.addInternetAccount(
                Backend.prefGet("glass-settings-team1",
                    "acct-add-provider", "Mail (IMAP)"),
                Backend.prefGet("glass-settings-team1",
                    "acct-add-email", ""),
                Backend.prefGet("glass-settings-team1",
                    "acct-add-server", ""),
                Backend.prefGet("glass-settings-team1",
                    "acct-add-mail", true),
                Backend.prefGet("glass-settings-team1",
                    "acct-add-calendars", true),
                Backend.prefGet("glass-settings-team1",
                    "acct-add-contacts", false),
                Backend.prefGet("glass-settings-team1",
                    "acct-add-reminders", false),
                Backend.prefGet("glass-settings-team1",
                    "acct-add-notes", false))
            root.prefRev++ }
        else if (target === "reset-all-settings"
                 || target === "network-reset") {
            root.pendingReset = target; resetDialog.open()
        } else root.goSub(title, target)
    }
    function inList(v, list) { return list.indexOf(v) >= 0 }
    // Dictation microphone = live default input device (wpctl).
    function micNames() {
        var out = []
        for (var i = 0; i < Backend.soundSources.length; ++i)
            out.push(Backend.soundSources[i].name)
        return out
    }
    function micIds() {
        var out = []
        for (var i = 0; i < Backend.soundSources.length; ++i)
            out.push(String(Backend.soundSources[i].id))
        return out
    }
    function micDefault(field) {
        for (var i = 0; i < Backend.soundSources.length; ++i)
            if (Backend.soundSources[i].isDefault)
                return String(Backend.soundSources[i][field])
        return ""
    }
    // First paint before probes: refreshReal spawns subprocess
    // chains that starve QML incubation/layout on slow CPUs and
    // the pane sat blank (Dec 23 VM: General blank >3 min TCG).
    // Defer until the column has real height, then refresh once;
    // values update live via changed() when probes land.
    property bool _firstPaintDone: false
    // Real first frame, not contentHeight: height flips during
    // incubation, before paint, and probes then competed with
    // first paint (Dec 23 audit). frameSwapped = painted.
    Connections { target: root.Window.window
        function onFrameSwapped() {
            if (!root._firstPaintDone && root.visible) {
                root._firstPaintDone = true
                root.refreshReal() } } }
    Timer { id: firstPaintFallback; interval: 600
            running: root.visible && !root._firstPaintDone
            onTriggered: { root._firstPaintDone = true
                           root.refreshReal() } }
    Timer { id: refreshRetry; interval: 130
            onTriggered: if (root._pendingRefresh) {
                root._pendingRefresh = false; root.refreshReal() } }
    function refreshReal() {
        if (!root.visible) return
        if (!root._firstPaintDone) {
            root._pendingRefresh = true; return }
        // onPaneChanged + onVisibleChanged both fire on a
        // cross-group select; without this guard every select
        // spawned the backend refresh set twice (Dec 20 2026
        // select lag). One refresh per 120 ms is plenty: the
        // pane/sub it reads cannot legitimately change faster.
        var nowMs = Date.now()
        if (nowMs - root._lastRefreshMs < 120) {
            root._pendingRefresh = true; refreshRetry.restart(); return }
        root._pendingRefresh = false
        root._lastRefreshMs = nowMs
        PersonalInput.refresh()
        if (root.sub === "login-items2") Backend.refreshLoginItems()
        if (root.pane === "Apps" || root.pane === "Internet Accounts")
            Backend.refreshDefaultApps()
        if (root.pane === "Devices") Backend.refreshNetwork()
        if (root.pane === "Printers & Scanners") {
            Backend.refreshPrinters(); Backend.refreshWired()
            Backend.refreshNetwork() }
        if (root.inList(root.pane, ["Keyboard", "Trackpad", "Mouse", "Advanced"])
                || root.inList(root.sub, ["modifier-keys", "mouse-advanced"]))
            Backend.refreshWired()
        // Dictation microphone is the live default input device.
        if (root.pane === "Keyboard") Backend.refreshSound()
    }

    // macOS Settings popup: plain label + circular double-chevron badge (video f-1145); click opens a real
    // popover menu (GlassContextMenu: checkmark on the current
    // value, hover, Up/Down/Home/End, type-select, Esc/click-away
    // dismiss). It never cycles values on click.
    component Picker: Rectangle {
        id: pk
        property var options: []
        // Optional parallel ids (default-app / login pickers): the
        // menu shows option labels but picked() carries the id, so
        // two apps with the same name cannot be confused.
        property var optionIds: []
        property string value: ""
        property string valueId: ""
        property bool enabled: true
        // Add-style pickers (no current value, batch442 F1):
        // arrows must open the menu, never instantly pick.
        property bool pickOnArrow: true
        // Row-label context for AT: the value alone ("On",
        // "100%") does not say which setting this is.
        property string label: ""
        // No options = nothing to pick: read as
        // disabled, not as a live capsule that
        // swallows clicks and Tab stops.
        readonly property bool _usable: pk.options.length > 0
        signal picked(string v)
        implicitWidth: Math.min(pkText.implicitWidth + 38, 264,
            pk.Window ? pk.Window.width * 0.45 : 264)
        implicitHeight: 28
        // Video Settings grammar (f-1145 Wi-Fi): plain label +
        // circular double-chevron badge, NO grey pill/border/
        // shadow at rest. Sheet popups (f-0484) are the grey
        // soft-rect GlassPopupButton shape, not this row control.
        radius: Theme.radiusField
        color: "transparent"
        border.width: 1
        border.color: pk.activeFocus ? Theme.focusRing : "transparent"
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        Behavior on border.color {
            ColorAnimation { duration: Theme.fadeMs } }
        Text { textFormat: Text.PlainText; id: pkText
               anchors.left: parent.left; anchors.leftMargin: 4
               anchors.right: pkChev.left; anchors.rightMargin: 8
               anchors.verticalCenter: parent.verticalCenter
               text: pk.value; elide: Text.ElideRight
                color: pk.enabled && pk._usable ? Theme.text
                                        : Theme.disabledText
               font.family: Theme.font; font.pixelSize: Theme.fontSize }
        Rectangle { id: pkChev
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 22; height: 22; radius: 11
                    color: !(pk.enabled && pk._usable) ? Theme.disabledCapsule
                         : pkArea.pressed ? Theme.selection
                         : pkArea.containsMouse || pk.activeFocus
                           ? Theme.capsuleHover : Theme.capsule
                    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                    GlassIcon { anchors.horizontalCenter: parent.horizontalCenter
                                y: 3; name: "chevron-up"; width: 9; height: 9
                                color: pk.enabled && pk._usable ? Theme.muted
                                                  : Theme.disabledText }
                    GlassIcon { anchors.horizontalCenter: parent.horizontalCenter
                                y: 10; name: "chevron-down"; width: 9; height: 9
                                color: pk.enabled && pk._usable ? Theme.muted
                                                  : Theme.disabledText } }
        function currentIndex() {
            var list = pk.optionIds.length > 0 ? pk.optionIds : pk.options
            var want = pk.optionIds.length > 0 ? pk.valueId : pk.value
            for (var i = 0; i < list.length; ++i)
                if (String(list[i]) === want) return i
            return -1
        }
        // Live gate (batch442 F5): custom `enabled` shadows
        // Item.enabled, so ancestor disabled/hidden/opacity-0
        // must be walked explicitly for mouse/keys/AT.
        function _live() {
            if (!pk.enabled || !pk.visible || pk.opacity <= 0)
                return false
            for (var n = pk.parent; n; n = n.parent) {
                if (n.visible === false || n.opacity === 0)
                    return false
                if (n.enabled === false) return false
            }
            return true
        }
        onEnabledChanged: if (!pk.enabled && pk.activeFocus)
                              pk.focus = false
        onVisibleChanged: if (!pk.visible && pk.activeFocus)
                              pk.focus = false
        onOpacityChanged: if (pk.opacity <= 0 && pk.activeFocus)
                              pk.focus = false
        function pickAt(i) {
            if (!pk._live() || pk.options.length === 0) return
            var n = pk.options.length
            var idx = ((i % n) + n) % n
            pk.picked(pk.optionIds.length > idx
                      ? String(pk.optionIds[idx])
                      : String(pk.options[idx]))
        }
        function openMenu() {
            if (!pk._live() || pk.options.length === 0) return
            menu.model = pk.options.map((o, i) => ({
                label: String(o),
                id: pk.optionIds.length > i ? String(pk.optionIds[i])
                                             : String(o),
                checked: pk.optionIds.length > i
                    ? String(pk.optionIds[i]) === pk.valueId
                    : String(o) === pk.value }))
            var p = pk.mapToItem(pk.Window.contentItem, 0, pk.height + 4)
            menu.openAt(p.x, p.y)
        }
        GlassContextMenu { id: menu
            onTriggered: (index, id) => pk.picked(id)
            // Overlay must cover the window, not this 28px capsule:
            // reparent to the window content item once laid out.
            Component.onCompleted: {
                menu.parent = pk.Window.contentItem
                menu.anchors.fill = menu.parent } }
        MouseArea { id: pkArea; anchors.fill: parent
                    hoverEnabled: pk.enabled && pk._usable
                    enabled: pk.enabled && pk._usable
                    cursorShape: Qt.ArrowCursor
                    onClicked: pk.openMenu() }
        activeFocusOnTab: pk.enabled && pk._usable
        Keys.onSpacePressed: (event) => { if (!event.isAutoRepeat) pk.openMenu() }
        Keys.onReturnPressed: (event) => { if (!event.isAutoRepeat) pk.openMenu() }
        Keys.onEnterPressed: (event) => { if (!event.isAutoRepeat) pk.openMenu() }
        scale: pkArea.pressed && !Theme.reduceMotion
               ? Theme.pressScale : 1
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.pressMs
            easing.type: Easing.OutCubic } }
        Keys.onDownPressed: {
            if (!pk.pickOnArrow || pk.currentIndex() < 0)
                pk.openMenu()
            else pk.pickAt(pk.currentIndex() + 1) }
        Keys.onUpPressed: {
            if (!pk.pickOnArrow || pk.currentIndex() < 0)
                pk.openMenu()
            else pk.pickAt(pk.currentIndex() - 1) }
        Accessible.role: Accessible.ComboBox
        Accessible.name: pk.label.length > 0
            ? qsTr("%1, %2").arg(pk.label).arg(pk.value) : pk.value
        Accessible.onPressAction: pk.openMenu()
    }

    component T1Row: Item {
        id: rw
        property var row: []
        property bool last: false
        property string ctx: ""
        signal navClicked(string title, string target)
        readonly property string label: (rw.row[0] || "").split("{app}").join(rw.ctx)
        readonly property string detail: (rw.row[1] || "").split("{app}").join(rw.ctx)
        readonly property string kind: rw.row[2] || "info"
        readonly property string key: (rw.row[3] || "").split("{app}").join(rw.ctxSlug())
        readonly property var def: rw.row[4]
        readonly property string target: rw.row[5] || ""
        // batch832 (Testing829 F3/F7/F8/F10): RTL mirror, empty/
        // unknown fallback, double-activation dedupe, {app} slug
        // hash so non-ASCII app names never share one pref key.
        readonly property bool rtl:
            Qt.application.layoutDirection === Qt.RightToLeft
        readonly property bool emptyRow: rw.row.length === 0
                                         || rw.label.length === 0
        readonly property bool knownKind: ["nav", "action", "toggle",
            "realToggle", "sharedToggle", "focusToggle",
            "privacyMaster", "picker", "realPicker", "sharedPicker",
            "focusPicker", "defaultApp", "slider", "realSlider",
            "check", "realCheck", "info", "realInfo", "text",
            "realText", "formText"].indexOf(rw.kind) >= 0
        property real _lastNav: 0
        function ctxSlug() {
            var s = rw.ctx.toLowerCase().replace(/[^a-z0-9]+/g, "-")
            if (/[a-z0-9]/.test(s)) return s
            var h = 0
            for (var i = 0; i < rw.ctx.length; ++i)
                h = (h * 31 + rw.ctx.charCodeAt(i)) >>> 0
            return rw.ctx.length > 0 ? "app-" + h.toString(36) : s }
        function activateNav() {
            var now = Date.now()
            if (now - rw._lastNav < 350) return
            rw._lastNav = now
            rw.navClicked(rw.label, rw.target) }
        width: parent ? parent.width : 520
        visible: !rw.emptyRow
        LayoutMirroring.enabled: rw.rtl
        LayoutMirroring.childrenInherit: true
        implicitHeight: rw.emptyRow ? 0
            : Math.max(44, rwText.implicitHeight + 16)
        readonly property bool navRow: rw.kind === "nav"
                                       || rw.kind === "action"
        activeFocusOnTab: rw.navRow
        readonly property bool _wantFocus: root._restoreFocusLabel.length > 0
            && root._restoreFocusLabel === rw.label
        on_WantFocusChanged: if (rw._wantFocus) Qt.callLater(function() {
            rw.forceActiveFocus(); root._restoreFocusLabel = "" })
        Keys.onSpacePressed: (event) => { if (!event.isAutoRepeat && rw.navRow) rw.activateNav() }
        Keys.onReturnPressed: (event) => { if (!event.isAutoRepeat && rw.navRow) rw.activateNav() }
        Keys.onEnterPressed: (event) => { if (!event.isAutoRepeat && rw.navRow) rw.activateNav() }
        Rectangle { anchors.fill: parent; radius: Theme.radiusRow
                    color: rwArea.pressed && rwArea.containsMouse ? Theme.selection
                         : rwArea.containsMouse ? Theme.hover
                                                : "transparent"
                    border.width: rw.activeFocus ? Theme.focusRingWidth : 0
                    border.color: Theme.focusRing
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } } }
        // Prefix families live in the shared customize/* store so
        // the shell/apps can enforce them; rows with no consumer
        // yet keep their honest "backend pending" detail. A few
        // rows duplicate Personal rows and write those keys.
        // Add-account form choices stay Settings-local.
        readonly property string sharedKey:
            rw.key === "passwords-keys-autofill-passwords"
                ? "autofill-passwords"
            : rw.hasSharedPrefix(["trackpad-", "keyboard-", "devices-", "apps-",
               "mouse-", "advanced-", "modifier-keys-",
               "passwords-keys-",
               ]) ? rw.key : ""
                function hasSharedPrefix(prefixes) {
            for (var i = 0; i < prefixes.length; ++i)
                if (rw.key.indexOf(prefixes[i]) === 0) return true
            return false
        }
        function getPref(fallback) {
            if (rw.sharedKey.length > 0)
                return Backend.sharedGet("customize/" + rw.sharedKey,
                                         fallback)
            return Backend.prefGet("glass-settings-team1", rw.key,
                                   fallback)
        }
        function setPref(value) {
            if (rw.sharedKey.length > 0)
                Backend.sharedSet("customize/" + rw.sharedKey, value)
            else Backend.prefSet("glass-settings-team1", rw.key, value)
            root.prefRev++
        }
        function realValue(k) {
            if (k === "firewall") return Backend.firewallStatus
            if (k === "energy") return Backend.energyStatus
            if (k === "governor") return Backend.cpuGovernor
            if (k === "hostname") return Backend.hostName
            if (k === "os") return Backend.osName
            if (k === "kernel") return Backend.kernel
            if (k === "arch") return Backend.cpuArch
            if (k === "qt") return Backend.qtVersion
            if (k === "user") return Backend.userName
            if (k === "home") return Backend.homePath
            if (k === "uptime") return Backend.uptime
            if (k === "memory") return Backend.memory
            if (k === "processor") return Backend.processor
            if (k === "graphics") return Backend.graphics
            if (k === "displaySummary") return Backend.displaySummary
            if (k === "storageSummary") return Backend.storageSummary
            if (k === "dateTime") return Backend.dateTime
            if (k === "language") return Backend.language
            if (k === "trash") return Backend.trashSize
            if (k === "browser") return Backend.defaultBrowser
            if (k === "printerCount")
                return Backend.printersBusy ? qsTr("Reading…")
                    : Backend.printers.length === 0
                      ? qsTr("No printers")
                      : Backend.printers.length === 1
                        ? qsTr("1 printer")
                        : qsTr("%1 printers").arg(
                              Backend.printers.length)
            if (k === "defaultPrinter")
                return Backend.defaultPrinter.length > 0
                    ? Backend.defaultPrinter : qsTr("Not set")
            if (k === "accountSummary")
                return PersonalInput.accountSummary
            if (k === "pairedDevices")
                return PersonalInput.pairedDevices
            if (k === "mouseDevices") return PersonalInput.mouseDevices
            if (k === "castTargets") return PersonalInput.castTargets
            if (k === "automationSummary")
                return PersonalInput.automationSummary
            if (k === "secretService") return PersonalInput.secretService
            if (k === "secretCollections")
                return PersonalInput.secretCollections
            if (k === "backgroundServices")
                return PersonalInput.backgroundServices
            if (k === "wifiProfiles") return PersonalInput.wifiProfiles
            if (k === "deletedPasswords")
                return PersonalInput.deletedPasswords
            if (k === "verificationCodes")
                return PersonalInput.verificationCodes
            if (k === "passwordSharing")
                return PersonalInput.passwordSharing
            if (k.indexOf("shortcutSummary-") === 0)
                return PersonalInput.shortcutSummary(rw.ctx)
            if (k === "inputLayout") return Backend.inputLayout
            if (k === "settingsHistory")
                return Backend.settingsHistorySummary
            if (k === "diagnosticsSummary")
                return Backend.diagnosticsSummary
            if (k === "exportStatus")
                return Backend.exportStatus.length > 0
                    ? Backend.exportStatus : qsTr("Not exported yet")
            if (k === "btController")
                return Backend.bluetoothController.length > 0
                    ? Backend.bluetoothController : qsTr("No controller found")
            if (k === "wifiState")
                return !Backend.wifiStateKnown ? qsTr("State unknown")
                    : Backend.wifiBusy ? qsTr("Working…")
                    : Backend.wifiEnabled
                      ? (Backend.wifiNetworks.length === 1
                         ? qsTr("1 network found")
                         : qsTr("%1 networks found")
                               .arg(Backend.wifiNetworks.length))
                      : qsTr("Wi-Fi is off")
            return ""
        }
        Column { id: rwText
            anchors.left: parent.left; anchors.leftMargin: 14
            anchors.right: rwControl.left; anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter; spacing: 1
            Text { textFormat: Text.PlainText; width: parent.width; text: rw.label; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   elide: Text.ElideRight }
            Text { textFormat: Text.PlainText; visible: rw.detail.length > 0; width: parent.width
                   text: rw.detail; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   wrapMode: Text.WordWrap; maximumLineCount: 3
                   lineHeight: 1.18
                   elide: Text.ElideRight } }
        Row { id: rwControl
            anchors.right: parent.right; anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter; spacing: 8
            Loader { active: rw.kind === "toggle"
                     sourceComponent: Component {
            GlassToggle { visible: rw.kind === "toggle"
                label: rw.label
                property bool val: { var rev = root.prefRev
                    return rw.kind === "toggle"
                    ? rw.getPref(rw.def) : false }
                on: val
                onToggled: v => {
                    rw.setPref(v) } }
                     } }
            Loader { active: rw.kind === "realToggle"
                     sourceComponent: Component {
            GlassToggle { visible: rw.kind === "realToggle"
                label: rw.label
                on: rw.key === "wifi" ? Backend.wifiEnabled
                  : rw.key === "bt" ? Backend.bluetoothPowered
                  : rw.key === "btdisc" ? Backend.bluetoothDiscoverable
                  : rw.key === "tpTap" ? Backend.trackpadTap
                  : rw.key === "tpNatural" ? Backend.trackpadNatural
                  : rw.key === "mouseNatural" ? Backend.mouseNatural
                  : rw.key === "precision" ? Backend.pointerPrecision
                  : rw.key === "autoLayout"
                      ? PersonalInput.autoSwitchLayout
                  : rw.key === "printerSharing"
                      ? Backend.printerSharing
                  : rw.key === "managePrinter"
                      ? PersonalInput.manageDefaultPrinter
                  : rw.key === "middleEmulation"
                      ? PersonalInput.middleEmulation
                  : rw.key === "archiveUnused"
                      ? PersonalInput.archiveUnused
                  : rw.key === "fnStandard"
                      ? PersonalInput.fnStandardKeys
                  : rw.key === "pinchZoom" ? PersonalInput.zoomEffect
                  : rw.key === "walletFill" ? PersonalInput.walletFill
                  : rw.key === "sharedClipboard"
                      ? PersonalInput.sharedClipboard
                  : rw.key === "phoneNotifications"
                      ? PersonalInput.phoneNotifications
                  : rw.key === "handoffShare"
                      ? PersonalInput.handoffShare
                  : rw.key === "developerMode"
                      ? PersonalInput.developerMode
                  : rw.key === "diagnosticsReport"
                      ? PersonalInput.diagnosticsReport
                  : rw.key === "btFileTransfer"
                      ? Backend.bluetoothSharing
                  : rw.key === "soundOutMute" ? Backend.outputMuted
                  : rw.key === "reduceMotion" ? Prefs.reduceMotion
                  : rw.key === "reduceTransparency" ? Prefs.reduceTransparency
                  : rw.key === "soundInMute" ? Backend.inputMuted : false
                onToggled: v => {
                    if (rw.key === "wifi") Backend.setWifiEnabled(v)
                    else if (rw.key === "bt") Backend.setBluetoothPowered(v)
                    else if (rw.key === "btdisc") Backend.setBluetoothDiscoverable(v)
                    else if (rw.key === "tpTap") Backend.setTrackpadTap(v)
                    else if (rw.key === "tpNatural") Backend.setTrackpadNatural(v)
                    else if (rw.key === "mouseNatural") Backend.setMouseNatural(v)
                    else if (rw.key === "precision") Backend.setPointerPrecision(v)
                    else if (rw.key === "autoLayout")
                        PersonalInput.setAutoSwitchLayout(v)
                    else if (rw.key === "printerSharing")
                        Backend.setPrinterSharing(v)
                    else if (rw.key === "managePrinter")
                        PersonalInput.setManageDefaultPrinter(v)
                    else if (rw.key === "middleEmulation")
                        PersonalInput.setMiddleEmulation(v)
                    else if (rw.key === "archiveUnused")
                        PersonalInput.setArchiveUnused(v)
                    else if (rw.key === "fnStandard")
                        PersonalInput.setFnStandardKeys(v)
                    else if (rw.key === "pinchZoom")
                        PersonalInput.setA11yToggle("zoomEffect", v)
                    else if (rw.key === "walletFill")
                        PersonalInput.setWalletFill(v)
                    else if (rw.key === "sharedClipboard")
                        PersonalInput.setSharedClipboard(v)
                    else if (rw.key === "phoneNotifications")
                        PersonalInput.setPhoneNotifications(v)
                    else if (rw.key === "handoffShare")
                        PersonalInput.setHandoffShare(v)
                    else if (rw.key === "developerMode")
                        PersonalInput.setDeveloperMode(v)
                    else if (rw.key === "diagnosticsReport")
                        PersonalInput.setDiagnosticsReport(v)
                    else if (rw.key === "btFileTransfer")
                        Backend.setBluetoothSharing(v)
                    else if (rw.key === "soundOutMute") Backend.setOutputMuted(v)
                    else if (rw.key === "reduceMotion") {
                        Prefs.reduceMotion = v; Theme.reduceMotion = v }
                    else if (rw.key === "reduceTransparency") {
                        Prefs.reduceTransparency = v
                        Theme.reduceTransparency = v }
                    else if (rw.key === "soundInMute") Backend.setInputMuted(v) } }
                     } }
            Loader { active: rw.kind === "picker"
                     sourceComponent: Component {
            Picker { visible: rw.kind === "picker"
                label: rw.label
                options: rw.kind === "picker" ? rw.def : []
                property string val: { var rev = root.prefRev
                    return rw.kind === "picker"
                    ? rw.getPref(rw.def[0]) : "" }
                value: val
                onPicked: v => {
                    rw.setPref(v) } }
                     } }
            Loader { active: rw.kind === "defaultApp"
                     sourceComponent: Component {
            Picker { visible: rw.kind === "defaultApp"
                label: rw.label
                options: rw.kind === "defaultApp"
                    ? root.defaultAppsFor(rw.key).map(a => a.name) : []
                optionIds: rw.kind === "defaultApp"
                    ? root.defaultAppsFor(rw.key).map(a => a.id) : []
                value: rw.kind === "defaultApp"
                    ? root.defaultAppName(rw.key) : ""
                valueId: rw.kind === "defaultApp"
                    ? root.defaultAppId(rw.key) : ""
                enabled: !Backend.defaultsBusy
                onPicked: v => Backend.setDefaultApp(rw.key, v) }
                     } }
            Loader { active: rw.kind === "realPicker"
                     sourceComponent: Component {
            Picker { visible: rw.kind === "realPicker"
                label: rw.label
                options: rw.key === "dictationMic"
                    ? root.micNames()
                    : rw.key === "capsLock"
                    ? [qsTr("Caps Lock"), qsTr("Control"),
                       qsTr("Escape"), qsTr("No Action")]
                    : rw.key === "paperSize"
                      ? [qsTr("A4"), qsTr("Letter"), qsTr("Legal"),
                         qsTr("A5")]
                    : rw.key === "scrollDir" ? [qsTr("Natural"), qsTr("Traditional")]
                    : (rw.def && rw.def.length > 0) ? rw.def : []
                optionIds: rw.key === "dictationMic"
                    ? root.micIds() : []
                valueId: rw.key === "dictationMic"
                    ? root.micDefault("id") : ""
                enabled: rw.key !== "dictationMic"
                    || Backend.soundSources.length > 0
                value: rw.key === "dictationMic"
                    ? (root.micDefault("name").length > 0
                       ? root.micDefault("name")
                       : qsTr("No microphone found"))
                    : rw.key === "capsLock" ? Backend.capsLockAction
                    : rw.key === "paperSize"
                      ? (Backend.paperSize.length > 0
                         ? Backend.paperSize : qsTr("Unknown"))
                    : rw.key === "addLayout"
                        ? PersonalInput.inputLayouts
                    : rw.key === "modControl"
                        ? PersonalInput.modifierControl
                    : rw.key === "modOption"
                        ? PersonalInput.modifierOption
                    : rw.key === "modCommand"
                        ? PersonalInput.modifierCommand
                    : rw.key === "fnKey"
                        ? PersonalInput.fnKeyAction
                    : rw.key === "tpSecondary"
                        ? PersonalInput.trackpadSecondary
                    : rw.key === "mouseSide" ? PersonalInput.mouseSide
                    : rw.key === "dragStyle" ? PersonalInput.dragStyle
                    : rw.key === "overviewGesture"
                        ? PersonalInput.overviewGesture
                    : rw.key === "appExpose"
                        ? PersonalInput.appExpose
                    : rw.key === "scrollDir"
                        ? (Backend.mouseNatural ? qsTr("Natural")
                                               : qsTr("Traditional"))
                        : qsTr("Unknown")
                onPicked: v => {
                    if (rw.key === "dictationMic")
                        Backend.setDefaultSoundDevice(parseInt(v))
                    else if (rw.key === "capsLock")
                        Backend.setCapsLockAction(v)
                    else if (rw.key === "paperSize")
                        Backend.setPaperSize(v)
                    else if (rw.key === "addLayout")
                        PersonalInput.addInputLayout(v)
                    else if (rw.key === "modControl")
                        PersonalInput.setModifier("control", v)
                    else if (rw.key === "modOption")
                        PersonalInput.setModifier("option", v)
                    else if (rw.key === "modCommand")
                        PersonalInput.setModifier("command", v)
                    else if (rw.key === "fnKey")
                        PersonalInput.setFnKeyAction(v)
                    else if (rw.key === "tpSecondary")
                        PersonalInput.setTrackpadSecondary(v)
                    else if (rw.key === "mouseSide")
                        PersonalInput.setMouseSide(v)
                    else if (rw.key === "dragStyle")
                        PersonalInput.setDragStyle(v)
                    else if (rw.key === "overviewGesture")
                        PersonalInput.setOverviewGesture(v)
                    else if (rw.key === "appExpose")
                        PersonalInput.setAppExpose(v)
                    else if (rw.key === "scrollDir") Backend.setScrollDirection(v) } }
                     } }
            Loader { active: rw.kind === "slider"
                     sourceComponent: Component {
            GlassSlider { visible: rw.kind === "slider"
                width: Math.min(150, rw.width * 0.45)
                label: rw.label
                percentMode: "range"; defaultValue: rw.def
                from: 0; to: 1
                property real val: { var rev = root.prefRev
                    return rw.kind === "slider"
                    ? rw.getPref(rw.def) : 0 }
                Component.onCompleted: value = val
                onValChanged: value = val
                onMoved: v => {
                    rw.setPref(v) } }
                     } }
            Loader { active: rw.kind === "realSlider"
                     sourceComponent: Component {
            GlassSlider { visible: rw.kind === "realSlider"
                width: Math.min(150, rw.width * 0.45)
                label: rw.label
                percentMode: "range"
                from: 0; to: 1
                property real shown: rw.key === "soundOut"
                    ? Math.max(0, Backend.outputVolume)
                    : rw.key === "keyRate" ? Backend.keyRepeatRate
                    : rw.key === "keyDelay" ? Backend.keyRepeatDelay
                    : rw.key === "tpSpeed" ? Backend.trackpadSpeed
                    : rw.key === "mouseSpeed" ? Backend.mouseSpeed
                    : rw.key === "mouseScroll" ? Backend.mouseScrollSpeed
                    : rw.key === "dblClick" ? Backend.doubleClickSpeed
                    : rw.key === "soundIn" ? Math.max(0, Backend.inputVolume) : 0
                Component.onCompleted: value = shown
                onShownChanged: value = shown
                onMoved: v => { if (rw.key === "soundOut")
                                    Backend.setOutputVolume(v)
                                else if (rw.key === "keyRate")
                                    Backend.setKeyRepeatRate(v)
                                else if (rw.key === "keyDelay")
                                    Backend.setKeyRepeatDelay(v)
                                else if (rw.key === "tpSpeed")
                                    Backend.setTrackpadSpeed(v)
                                else if (rw.key === "mouseSpeed")
                                    Backend.setMouseSpeed(v)
                                else if (rw.key === "mouseScroll")
                                    Backend.setMouseScrollSpeed(v)
                                else if (rw.key === "dblClick")
                                    Backend.setDoubleClickSpeed(v)
                                else if (rw.key === "soundIn") Backend.setInputVolume(v) } }
                     } }
            Loader { active: rw.kind === "check"
                     sourceComponent: Component {
            Rectangle { visible: rw.kind === "check"
                activeFocusOnTab: visible
                Keys.onSpacePressed: (event) => { if (!event.isAutoRepeat) checkArea.clicked(null) }
                Keys.onReturnPressed: (event) => { if (!event.isAutoRepeat) checkArea.clicked(null) }
                Keys.onEnterPressed: (event) => { if (!event.isAutoRepeat) checkArea.clicked(null) }
                Accessible.role: Accessible.CheckBox
                Accessible.name: rw.label
                Accessible.checkable: true
                Accessible.checked: val
                Accessible.onPressAction: checkArea.clicked(null)
                width: 20; height: 20; radius: 6
                anchors.verticalCenter: parent.verticalCenter
                property bool val: { var rev = root.prefRev
                    return rw.kind === "check"
                    ? rw.getPref(rw.def) : false }
                color: val ? (checkArea.pressed ? Theme.selection : Theme.accent)
                       : checkArea.pressed ? Theme.selection
                       : checkArea.containsMouse || activeFocus
                         ? Theme.hover : "transparent"
                border.color: activeFocus || val ? Theme.focusRing
                                                 : Theme.hairline
                border.width: activeFocus ? Theme.focusRingWidth : 1
                Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                GlassIcon { anchors.centerIn: parent; name: "check"
                    width: 12; height: 12; color: Theme.accentInk
                    visible: parent.val }
                MouseArea { id: checkArea; anchors.fill: parent
                    hoverEnabled: true; cursorShape: Qt.ArrowCursor
                    onClicked: {
                        rw.setPref(!parent.val) } } }
                     } }
            // Form text (Add Account): the typed value is the
            // form field the Add action consumes; it is stored
            // like the other form choices and re-read on show.
            Loader { active: rw.kind === "formText"
                     sourceComponent: Component {
            Rectangle { visible: rw.kind === "formText"
                width: Math.min(230, rw.width * 0.45); height: 30; radius: 15
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.capsule; border.width: 1
                border.color: formInput.activeFocus
                              ? Theme.focusRing : Theme.hairline
                TextInput { id: formInput
                    anchors.fill: parent
                    anchors.leftMargin: 12; anchors.rightMargin: 12
                    verticalAlignment: TextInput.AlignVCenter
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.fontSize; clip: true
                    maximumLength: 254
                    selectByMouse: true
                    Accessible.role: Accessible.EditableText
                    Accessible.name: rw.label
                    Keys.onEscapePressed: { text = val; focus = false }
                    property string val: { var rev = root.prefRev
                        return rw.kind === "formText"
                            ? rw.getPref("") : "" }
                    onValChanged: if (!activeFocus) text = val
                    Component.onCompleted: text = val
                    onEditingFinished: rw.setPref(text.trim()) }
                Text { textFormat: Text.PlainText; visible: formInput.text.length === 0
                    anchors.left: parent.left
                    anchors.leftMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    text: rw.key === "acct-add-email"
                        ? qsTr("name@example.com")
                        : qsTr("mail.example.com")
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: Theme.fontSize } }
                     } }
            Loader { active: rw.kind === "info"
                     sourceComponent: Component {
            Rectangle { visible: rw.kind === "info"
                                 && rw.def === "Backend pending"
                anchors.verticalCenter: parent.verticalCenter
                implicitWidth: pendText.implicitWidth + 18
                implicitHeight: 22; radius: 11; color: Theme.capsule
                border.color: Theme.hairline; border.width: 1
                Text { textFormat: Text.PlainText; id: pendText; anchors.centerIn: parent
                       text: qsTr("Backend pending"); color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.subhead
                       font.weight: Font.DemiBold } }
                     } }
            Loader { active: rw.kind === "realInfo" || rw.kind === "info"
                     sourceComponent: Component {
            Text { textFormat: Text.PlainText; visible: rw.kind === "realInfo"
                            || (rw.kind === "info"
                                && rw.def !== "Backend pending")
                anchors.verticalCenter: parent.verticalCenter
                text: rw.kind === "realInfo" ? rw.realValue(rw.key)
                    : (typeof rw.def === "string" ? rw.def : "")
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.fontSize
                width: Math.min(implicitWidth, 280, rw.width * 0.45)
                elide: Text.ElideMiddle
                horizontalAlignment: rw.rtl ? Text.AlignLeft : Text.AlignRight }
                     } }
            Loader { active: !rw.knownKind
                     sourceComponent: Component {
            Text { textFormat: Text.PlainText; text: qsTr("Unknown")
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.fontSize } } }
            Loader { active: rw.kind === "nav" || rw.kind === "action"
                     sourceComponent: Component {
            GlassIcon { visible: rw.kind === "nav"
                                 || rw.kind === "action"
                anchors.verticalCenter: parent.verticalCenter
                name: rw.rtl ? "chevron-left" : "chevron-right"
                width: 13; height: 13
                color: Theme.muted
                // Translate, not x: the Row owns x positioning.
                transform: Translate {
                    x: rwArea.containsMouse && !Theme.reduceMotion
                       ? (rw.rtl ? -2 : 2) : 0
                    Behavior on x { NumberAnimation {
                        duration: Theme.reduceMotion ? 0
                                              : Theme.fadeMs
                        easing.type: Easing.OutCubic } } } } } } }
        Rectangle { visible: !rw.last; anchors.bottom: parent.bottom
            anchors.left: parent.left; anchors.leftMargin: 14
            anchors.right: parent.right; height: 1; color: Theme.separator }
        MouseArea { id: rwArea; anchors.fill: parent
            enabled: rw.kind === "nav" || rw.kind === "action"
            hoverEnabled: enabled
            cursorShape: Qt.ArrowCursor
            onClicked: rw.activateNav() }
        Accessible.role: rw.navRow ? Accessible.Button
                                   : Accessible.ListItem
        Accessible.name: rw.kind === "realInfo"
            ? rw.label + ", " + rw.realValue(rw.key)
            : rw.kind === "info" && typeof rw.def === "string"
              && rw.def.length > 0 ? rw.label + ", " + rw.def
                                    : rw.label
        Accessible.description: rw.detail
        Accessible.ignored: !rw.navRow && rw.kind !== "info"
            && rw.kind !== "realInfo" && rw.knownKind
        Accessible.onPressAction: if (rw.navRow) rw.activateNav()
    }

    // Login items (Backend: ~/.config/autostart, system items from
    // /etc/xdg/autostart read-only). Toggle/remove/add are confirmed
    // by re-reading the autostart files; errors show verbatim.
    component LoginItemsSection: Column {
        id: loginSec
        spacing: 6
        property string removeName: ""
        property string removeFile: ""
        property int removeIndex: -1
        // One live gate (batch442 F5): disabled/hidden/opacity-0
        // section is faded, inert to mouse/keys/AT, drops focus.
        readonly property bool _live: loginSec.enabled
            && loginSec.visible && loginSec.opacity > 0
        property bool _refreshBusy: false
        property string _pendingFocusKind: ""
        property string _pendingFocusFile: ""
        property int _pendingFocusIndex: -1
        readonly property var addable: {
            var have = {}
            var items = Backend.loginItems || []
            for (var i = 0; i < items.length; ++i)
                if (items[i] && items[i].fileName)
                    have[items[i].fileName] = true
            return (Backend.loginApps || []).filter(
                a => a && a.id && a.name && !have[a.id])
        }
        // Duplicate app names disambiguated by id (batch442 F7).
        readonly property var addableLabels: {
            var counts = {}
            for (var i = 0; i < loginSec.addable.length; ++i)
                counts[loginSec.addable[i].name] =
                    (counts[loginSec.addable[i].name] || 0) + 1
            return loginSec.addable.map(a => counts[a.name] > 1
                ? qsTr("%1 (%2)").arg(a.name).arg(a.id) : a.name)
        }
        function _queueFocus(kind, file, index) {
            loginSec._pendingFocusKind = kind
            loginSec._pendingFocusFile = file || ""
            loginSec._pendingFocusIndex = index === undefined
                ? -1 : index
            Qt.callLater(loginSec._applyFocus)
        }
        function _applyFocus() {
            var kind = loginSec._pendingFocusKind
            if (kind.length === 0 || !loginSec._live) return
            loginSec._pendingFocusKind = ""
            if (kind === "picker") { loginPicker.forceActiveFocus(); return }
            var fallback = null
            for (var i = 0; i < loginRepeater.count; ++i) {
                var row = loginRepeater.itemAt(i)
                if (!row) continue
                var ctl = kind === "remove" ? row.removeRef
                                            : row.toggleRef
                if (ctl && ctl.visible && !fallback) fallback = ctl
                if (row.fileKey === loginSec._pendingFocusFile
                        && ctl && ctl.visible) {
                    ctl.forceActiveFocus(); return
                }
            }
            // Removed row: same index if it exists, else first
            // control, else Add picker / Refresh (batch442 F3).
            var idx = Math.min(loginSec._pendingFocusIndex,
                               loginRepeater.count - 1)
            if (idx >= 0) {
                var r2 = loginRepeater.itemAt(idx)
                var c2 = r2 ? (r2.toggleRef && r2.toggleRef.visible
                               ? r2.toggleRef : r2.removeRef) : null
                if (c2 && c2.visible) { c2.forceActiveFocus(); return }
            }
            if (fallback) { fallback.forceActiveFocus(); return }
            if (loginPicker.enabled) loginPicker.forceActiveFocus()
            else loginRefresh.forceActiveFocus()
        }
        Connections { target: Backend
            function onLoginChanged() {
                if (loginSec._pendingFocusKind.length > 0)
                    Qt.callLater(loginSec._applyFocus) } }
        on_LiveChanged: {
            if (loginSec._live) return
            var w = loginSec.Window.window
            var item = w ? w.activeFocusItem : null
            for (var n = item; n; n = n.parent)
                if (n === loginSec) { item.focus = false; break }
        }
        Timer { id: loginRefreshLatch; interval: 600
                onTriggered: loginSec._refreshBusy = false }
        Row { width: parent.width
            Text { textFormat: Text.PlainText; text: qsTr("Open at Login")
                   color: loginSec._live ? Theme.muted
                                         : Theme.disabledText
                   width: parent.width - loginRefresh.width
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold; leftPadding: 14
                   anchors.verticalCenter: parent.verticalCenter }
            GlassButton { id: loginRefresh; label: qsTr("Refresh")
                          enabled: loginSec._live
                              && !loginSec._refreshBusy
                          onClicked: {
                              if (!loginSec._live
                                      || loginSec._refreshBusy) return
                              loginSec._refreshBusy = true
                              loginRefreshLatch.restart()
                              Backend.refreshLoginItems() } } }
        Rectangle { width: parent.width; radius: 12
            color: loginSec._live ? Theme.grouped
                                  : Theme.disabledCapsule
            border.color: Theme.separator; border.width: 1
            implicitHeight: loginCol.implicitHeight
            Column { id: loginCol; width: parent.width
                Text { textFormat: Text.PlainText; visible: (Backend.loginItems || []).length === 0
                    width: parent.width; leftPadding: 14; rightPadding: 14
                    topPadding: 14; bottomPadding: 14
                    wrapMode: Text.WordWrap
                    text: qsTr("No login items. Add an app below and it will open when you log in.")
                    color: loginSec._live ? Theme.muted
                                          : Theme.disabledText
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSize }
                Repeater { id: loginRepeater
                    model: Backend.loginItems || []
                    delegate: Item { id: li
                        required property var modelData
                        required property int index
                        // Malformed rows degrade labelled (F8):
                        // no exec deref, unknown scope gets no
                        // controls and no "System" label.
                        readonly property string itemName:
                            li.modelData && li.modelData.name
                                ? String(li.modelData.name)
                                : qsTr("Unknown app")
                        readonly property string fileKey:
                            li.modelData && li.modelData.fileName
                                ? String(li.modelData.fileName) : ""
                        readonly property bool isUser:
                            !!li.modelData
                            && li.modelData.scope === "user"
                        readonly property bool isSystem:
                            !!li.modelData
                            && li.modelData.scope === "system"
                        readonly property bool itemEnabled:
                            !!li.modelData
                            && li.modelData.enabled === true
                        property var toggleRef: liToggle
                        property var removeRef: liRemove
                        width: parent ? parent.width : 520
                        implicitHeight: 52
                        Accessible.role: Accessible.ListItem
                        Accessible.name: qsTr("%1, %2, %3")
                            .arg(li.itemName)
                            .arg(li.itemEnabled
                                 ? qsTr("opens at login")
                                 : qsTr("disabled"))
                            .arg(li.isSystem ? qsTr("system")
                                 : li.isUser ? qsTr("user")
                                 : qsTr("unknown scope"))
                        Rectangle { id: liIcon
                            anchors.left: parent.left
                            anchors.leftMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            width: 28; height: 28; radius: 7
                            color: loginSec._live ? Theme.capsule
                                                  : Theme.disabledCapsule
                            GlassIcon { anchors.centerIn: parent
                                name: "app-window"; width: 16; height: 16
                                color: loginSec._live ? Theme.muted
                                                      : Theme.disabledText } }
                        Column { anchors.left: liIcon.right
                            anchors.leftMargin: 10
                            anchors.right: liBtns.left
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 1
                            Text { textFormat: Text.PlainText; id: liName; width: parent.width
                                   elide: Text.ElideRight
                                   text: li.itemName
                                   color: loginSec._live ? Theme.text
                                                         : Theme.disabledText
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   Accessible.role: Accessible.ListItem
                                   Accessible.name: li.Accessible.name
                                   MouseArea { id: liNameHover
                                       anchors.fill: parent
                                       hoverEnabled: true
                                       acceptedButtons: Qt.NoButton }
                                   GlassTooltip { text: li.itemName
                                       shown: liNameHover.containsMouse
                                           && liName.truncated } }
                            // No raw exec/path subtitle (F6).
                            Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                   text: (li.itemEnabled
                                          ? qsTr("Opens at login")
                                          : qsTr("Disabled"))
                                       + (li.isSystem
                                           ? qsTr(" · System, read-only")
                                           : li.isUser ? ""
                                           : qsTr(" · Unknown scope"))
                                   color: loginSec._live ? Theme.muted
                                                         : Theme.disabledText
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead } }
                        Row { id: liBtns; spacing: 8
                            anchors.right: parent.right
                            anchors.rightMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            Text { textFormat: Text.PlainText; visible: !li.isUser
                                   text: li.isSystem ? qsTr("System")
                                                     : qsTr("Unknown")
                                   color: loginSec._live ? Theme.muted
                                                         : Theme.disabledText
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead
                                   font.weight: Font.DemiBold
                                   anchors.verticalCenter: parent.verticalCenter }
                            GlassToggle { id: liToggle
                                visible: li.isUser
                                enabled: loginSec._live && li.isUser
                                on: li.itemEnabled
                                label: qsTr("%1, open at login")
                                    .arg(li.itemName)
                                anchors.verticalCenter: parent.verticalCenter
                                onToggled: v => {
                                    if (!loginSec._live) return
                                    loginSec._queueFocus(
                                        "toggle", li.fileKey, li.index)
                                    Backend.setLoginItemEnabled(
                                        li.fileKey, v) } }
                            GlassButton { id: liRemove
                                visible: li.isUser
                                enabled: loginSec._live && li.isUser
                                label: loginSec.width < 380
                                    ? qsTr("−") : qsTr("Remove…")
                                anchors.verticalCenter: parent.verticalCenter
                                Accessible.name: qsTr(
                                    "Remove %1 from login items")
                                    .arg(li.itemName)
                                onClicked: {
                                    if (!loginSec._live) return
                                    loginSec.removeName = li.itemName
                                    loginSec.removeFile = li.fileKey
                                    loginSec.removeIndex = li.index
                                    loginRemoveDialog.open() } } }
                        Rectangle { anchors.bottom: parent.bottom
                            anchors.left: parent.left; anchors.leftMargin: 14
                            anchors.right: parent.right; height: 1
                            color: Theme.separator
                            visible: li.index
                                < (Backend.loginItems || []).length - 1 } } }
                Item { width: parent.width; implicitHeight: 52
                    Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 14
                           anchors.verticalCenter: parent.verticalCenter
                           text: qsTr("Add item")
                           color: loginSec._live ? Theme.text
                                                 : Theme.disabledText
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize }
                    Picker { id: loginPicker
                        anchors.right: parent.right
                        anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth,
                            Math.max(110, loginSec.width - 124))
                        label: qsTr("Add item")
                        pickOnArrow: false
                        options: loginSec.addableLabels
                        optionIds: loginSec.addable.map(a => a.id)
                        value: loginSec.addable.length > 0
                            ? qsTr("Choose an app…")
                            : qsTr("No more apps to add")
                        enabled: loginSec._live
                            && loginSec.addable.length > 0
                        onPicked: v => {
                            if (!loginSec._live) return
                            loginSec._queueFocus("picker", "", -1)
                            Backend.addLoginItem(v) } }
                    Rectangle { anchors.top: parent.top
                        anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.right: parent.right; height: 1
                        color: Theme.separator
                        visible: (Backend.loginItems || []).length > 0 } } } }
        BackendError { message: Backend.loginError }
        GlassDialog { id: loginRemoveDialog; destructive: true
            title: qsTr("Remove “%1” from login items?").arg(loginSec.removeName)
            message: qsTr("It will no longer open when you log in. The app itself is not removed, and you can add it again here.")
            confirmLabel: qsTr("Remove")
            Component.onCompleted: {
                loginRemoveDialog.parent = loginSec.Window.contentItem
                loginRemoveDialog.anchors.fill = loginRemoveDialog.parent }
            onConfirmed: {
                loginSec._queueFocus("toggle", "",
                                     loginSec.removeIndex)
                Backend.removeLoginItem(loginSec.removeFile) } }
    }

    // Text Replacements editor: shared customize/text-replacements
    // JSON [{from,to}], expanded by the shell text fields
    // (TextFieldLike) when a shortcut is typed + space.
    component TextReplacementsSection: Column {
        id: trSec
        spacing: 6
        // Live gate (batch437, testing434 F6): a disabled, hidden
        // or fully transparent section must be inert on every
        // path (mouse, keys, AT) and drop focus it holds.
        readonly property bool live: trSec.enabled && trSec.visible
                                     && trSec.opacity > 0
        // F7: only well-formed entries render -- a stored
        // {from:123} / "junk" / null row showed "undefined" and
        // crashed the consumer's toLowerCase(). Next save
        // rewrites the store cleaned.
        property var items: {
            var rev = root.prefRev
            try {
                var arr = JSON.parse(String(Backend.sharedGet(
                    "customize/text-replacements", "[]")))
                if (!Array.isArray(arr)) return []
                return arr.filter(x => x && typeof x === "object"
                    && typeof x.from === "string"
                    && typeof x.to === "string"
                    && x.from.trim().length > 0
                    && !/\s/.test(x.from.trim())
                    && x.to.trim().length > 0)
            } catch (e) { return [] }
        }
        function save(next) {
            Backend.sharedSet("customize/text-replacements",
                              JSON.stringify(next))
            root.prefRev++
        }
        // F4: validation mirrors the consumer (TextFieldLike
        // splits the typed word on /\s/ and matches
        // case-insensitively, first wins): any whitespace in
        // the shortcut can never expand, and a case-variant
        // duplicate would be silently dead.
        readonly property string fromTrim: trFrom.text.trim()
        readonly property bool fromHasSpace: /\s/.test(trSec.fromTrim)
        readonly property int dupIndex: {
            var f = trSec.fromTrim.toLowerCase()
            if (f.length === 0) return -1
            for (var i = 0; i < trSec.items.length; ++i)
                if (trSec.items[i].from.toLowerCase() === f)
                    return i
            return -1
        }
        readonly property bool canAdd: trSec.live
            && trSec.fromTrim.length > 0 && !trSec.fromHasSpace
            && trTo.text.trim().length > 0
        function addReplacement() {
            if (!trSec.canAdd) return
            var next = trSec.items.slice()
            var entry = { from: trSec.fromTrim,
                          to: trTo.text.trim() }
            // Duplicate (any case) replaces in place, keeping
            // its row position -- never silently moved to end.
            if (trSec.dupIndex >= 0) next[trSec.dupIndex] = entry
            else next.push(entry)
            trSec.save(next)
            trFrom.text = ""; trTo.text = ""
            // F2: focus stays usable for the next entry.
            trFrom.forceActiveFocus()
        }
        // F3: latch repeat Removes during relayout -- a
        // double-click slid the next row under the cursor and
        // deleted two replacements. One deliberate delete per
        // burst; focus lands on the next Remove (or Shortcut).
        property double _lastRemoveMs: 0
        function removeAt(idx) {
            if (!trSec.live) return
            var now = Date.now()
            if (now - trSec._lastRemoveMs < 400) return
            trSec._lastRemoveMs = now
            trSec.save(trSec.items.filter((x, i) => i !== idx))
            Qt.callLater(function() {
                if (!trSec.live) return
                var n = trRepeater.count
                if (n > 0) {
                    var row = trRepeater.itemAt(Math.min(idx, n - 1))
                    if (row && row.removeBtn)
                        row.removeBtn.forceActiveFocus()
                } else trFrom.forceActiveFocus()
            })
        }
        function dropHeldFocus() {
            if (trSec.live) return
            var item = trSec.Window.window
                ? trSec.Window.window.activeFocusItem : null
            for (var o = item; o; o = o.parent)
                if (o === trSec) { item.focus = false; return }
        }
        onEnabledChanged: trSec.dropHeldFocus()
        onVisibleChanged: trSec.dropHeldFocus()
        onOpacityChanged: trSec.dropHeldFocus()
        Text { textFormat: Text.PlainText; text: qsTr("Replacements")
               color: trSec.enabled ? Theme.muted : Theme.disabledText
               font.family: Theme.font; font.pixelSize: Theme.subhead
               font.weight: Font.DemiBold; leftPadding: 14 }
        Rectangle { width: parent.width; radius: 12
            color: trSec.enabled ? Theme.grouped
                                 : Theme.disabledCapsule
            border.color: Theme.separator
            border.width: 1
            implicitHeight: trCol.implicitHeight
            Column { id: trCol; width: parent.width
                Text { textFormat: Text.PlainText; visible: trSec.items.length === 0
                    width: parent.width; leftPadding: 14
                    rightPadding: 14; topPadding: 14; bottomPadding: 14
                    wrapMode: Text.WordWrap
                    text: qsTr("No replacements yet. For example, “omw” → “On my way!”")
                    color: trSec.enabled ? Theme.muted
                                         : Theme.disabledText
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSize }
                Repeater { id: trRepeater; model: trSec.items
                    delegate: Item { id: trRow
                        required property var modelData
                        required property int index
                        property var removeBtn: trRemove
                        width: parent ? parent.width : 520
                        implicitHeight: 48
                        Text { textFormat: Text.PlainText; id: trRowText
                            anchors.left: parent.left
                            anchors.leftMargin: 14
                            anchors.right: trRemove.left
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            elide: Text.ElideRight
                            text: trRow.modelData.from + "  →  "
                                  + trRow.modelData.to
                            color: trSec.enabled ? Theme.text
                                                 : Theme.disabledText
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize
                            Accessible.role: Accessible.StaticText
                            Accessible.name: qsTr("%1, expands to %2")
                                .arg(trRow.modelData.from)
                                .arg(trRow.modelData.to)
                            MouseArea { id: trRowHover
                                anchors.fill: parent
                                hoverEnabled: trSec.live
                                acceptedButtons: Qt.NoButton }
                            // F8: full pair on hover when elided.
                            GlassTooltip {
                                text: trRowText.text
                                shown: trRowHover.containsMouse
                                       && trRowText.truncated } }
                        GlassButton { id: trRemove
                            label: qsTr("Remove")
                            enabled: trSec.live
                            anchors.right: parent.right
                            anchors.rightMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            Accessible.name: qsTr("Remove %1")
                                .arg(trRow.modelData.from)
                            Accessible.description:
                                qsTr("Remove %1, expands to %2")
                                .arg(trRow.modelData.from)
                                .arg(trRow.modelData.to)
                            onClicked: trSec.removeAt(trRow.index) }
                        Rectangle { anchors.bottom: parent.bottom
                            anchors.left: parent.left
                            anchors.leftMargin: 14
                            anchors.right: parent.right; height: 1
                            color: Theme.separator } } }
                // F8: fields flex to the pane (Expands-to takes
                // the remainder) and stack full-width under
                // ~440 instead of spilling outside the card.
                Flow { id: trAddRow; width: parent.width; spacing: 8
                      leftPadding: 14; rightPadding: 14
                      topPadding: 10; bottomPadding: 10
                    readonly property bool narrow: trCol.width < 440
                    readonly property real avail: trCol.width - 28
                        - 14 - 24 - trAdd.implicitWidth
                    Rectangle { id: trFromRect
                        width: trAddRow.narrow ? trCol.width - 28
                            : Math.min(110, Math.max(72,
                                          trAddRow.avail * 0.33))
                        height: 32; radius: 9
                        color: trSec.enabled ? Theme.capsule
                                             : Theme.disabledCapsule
                        border.width: trFrom.activeFocus
                                      && Theme.keyboardNavigation ? 2 : 1
                        border.color: trFrom.activeFocus
                                      && Theme.keyboardNavigation
                                      ? Theme.focusRing : Theme.hairline
                        TextInput { id: trFrom; anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            verticalAlignment: TextInput.AlignVCenter
                            clip: true
                            enabled: trSec.live
                            activeFocusOnTab: true
                            color: trSec.enabled ? Theme.text
                                                 : Theme.disabledText
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize
                            Accessible.role: Accessible.EditableText
                            Accessible.name: qsTr("Shortcut")
                            onActiveFocusChanged:
                                if (trFrom.activeFocus)
                                    Theme.noteFocusArrival()
                            Keys.onPressed: Theme.noteKeyboard()
                            onAccepted: trTo.forceActiveFocus() }
                        Text { textFormat: Text.PlainText; anchors.left: parent.left
                            anchors.leftMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Shortcut")
                            visible: trFrom.text === ""
                            color: trSec.enabled ? Theme.muted
                                                 : Theme.disabledText
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize } }
                    Item { visible: !trAddRow.narrow
                           width: 14; height: 32
                        GlassIcon { name: "chevron-right"
                           width: 14; height: 14
                           anchors.centerIn: parent
                           color: trSec.enabled ? Theme.muted
                                                : Theme.disabledText } }
                    Rectangle { id: trToRect
                        width: trAddRow.narrow ? trCol.width - 28
                            : Math.max(72, trAddRow.avail
                                           - trFromRect.width)
                        height: 32; radius: 9
                        color: trSec.enabled ? Theme.capsule
                                             : Theme.disabledCapsule
                        border.width: trTo.activeFocus
                                      && Theme.keyboardNavigation ? 2 : 1
                        border.color: trTo.activeFocus
                                      && Theme.keyboardNavigation
                                      ? Theme.focusRing : Theme.hairline
                        TextInput { id: trTo; anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            verticalAlignment: TextInput.AlignVCenter
                            clip: true
                            enabled: trSec.live
                            activeFocusOnTab: true
                            color: trSec.enabled ? Theme.text
                                                 : Theme.disabledText
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize
                            Accessible.role: Accessible.EditableText
                            Accessible.name: qsTr("Expands to")
                            onActiveFocusChanged:
                                if (trTo.activeFocus)
                                    Theme.noteFocusArrival()
                            Keys.onPressed: Theme.noteKeyboard()
                            onAccepted: trSec.addReplacement() }
                        Text { textFormat: Text.PlainText; anchors.left: parent.left
                            anchors.leftMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Expands to")
                            visible: trTo.text === ""
                            color: trSec.enabled ? Theme.muted
                                                 : Theme.disabledText
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize } }
                    Item { width: trAdd.implicitWidth; height: 32
                        GlassButton { id: trAdd; label: qsTr("Add")
                            anchors.centerIn: parent
                            enabled: trSec.canAdd
                            onClicked: trSec.addReplacement() } } }
                // F4: say why Add is off / what a duplicate does.
                Text { visible: trSec.fromHasSpace
                                || trSec.dupIndex >= 0
                    width: parent.width; leftPadding: 14
                    rightPadding: 14; bottomPadding: 10
                    wrapMode: Text.WordWrap
                    text: trSec.fromHasSpace
                        ? qsTr("A shortcut can't contain spaces.")
                        : qsTr("“%1” will replace the existing “%2” replacement.")
                            .arg(trSec.fromTrim)
                            .arg(trSec.dupIndex >= 0
                                 ? trSec.items[trSec.dupIndex].from
                                 : "")
                    color: trSec.enabled ? Theme.muted
                                         : Theme.disabledText
                    font.family: Theme.font
                    font.pixelSize: Theme.callout } } }
    }

    component T1Section: Column {
        id: sec
        property string title: ""
        property var rows: []
        property string ctx: ""
        // Surface behind the card, for the corner cutouts that
        // keep row hover/pressed fill inside the card radius
        // (batch507 F2). Panes sit on contentSurface; the
        // Connect sheet passes Theme.panelColor.
        property color surfaceColor: Theme.contentSurface
        signal navClicked(string title, string target)
        width: parent ? parent.width : 520
        spacing: Theme.sectionHeaderGap
        Text { textFormat: Text.PlainText; visible: sec.title.length > 0
               // split/join: replace() substitutes only the
               // first {app} and expands $-patterns in ctx
               // (batch507 F3).
               text: sec.title.split("{app}").join(sec.ctx)
               color: sec.enabled ? Theme.text : Theme.disabledText
               font.family: Theme.font
               font.pixelSize: Theme.fontSize; font.weight: Font.DemiBold
               width: parent.width
               leftPadding: LayoutMirroring.enabled ? 14 : 2
               rightPadding: LayoutMirroring.enabled ? 2 : 14
               horizontalAlignment: LayoutMirroring.enabled
                   ? Text.AlignRight : Text.AlignLeft
               elide: LayoutMirroring.enabled ? Text.ElideLeft
                                              : Text.ElideRight
               Accessible.role: Accessible.Heading
               Accessible.name: text }
        Rectangle { width: parent.width; radius: 12
            color: sec.enabled ? Theme.grouped
                : Qt.rgba(Theme.grouped.r, Theme.grouped.g,
                          Theme.grouped.b, Theme.grouped.a * 0.5)
            border.color: sec.enabled ? Theme.separator
                                      : Theme.disabledGlyph
            border.width: 1
            implicitHeight: secCol.implicitHeight
            Accessible.ignored: true
            Column { id: secCol; width: parent.width
                Repeater { model: sec.rows
                    delegate: T1Row { id: r
                        required property var modelData
                        required property int index
                        row: r.modelData; ctx: sec.ctx
                        last: r.index === sec.rows.length - 1
                        onNavClicked: (t, tg) => sec.navClicked(t, tg) } } }
            // Corner cutouts + border overlay (batch507 F2): row
            // hover/pressed fill (radius Theme.radiusRow) poked
            // past the card's radius-12 corners and painted over
            // the hairline border. Cutouts repaint the surface
            // outside each corner arc; the overlay redraws the
            // border above the rows. No shader mask: MultiEffect
            // renders nothing under the software RHI backend
            // (GlassIcon.qml).
            Repeater { model: 4
                delegate: Shape {
                    required property int index
                    readonly property bool isRight: index % 2 === 1
                    readonly property bool isBottom: index >= 2
                    width: 12; height: 12; z: 2
                    x: isRight ? parent.width - width : 0
                    y: isBottom ? parent.height - height : 0
                    Accessible.ignored: true
                    ShapePath {
                        fillColor: sec.surfaceColor
                        strokeWidth: 0; strokeColor: "transparent"
                        startX: isRight ? 12 : 0
                        startY: isBottom ? 12 : 0
                        PathLine { x: isRight ? 0 : 12
                                   y: isBottom ? 12 : 0 }
                        PathArc { x: isRight ? 12 : 0
                                  y: isBottom ? 0 : 12
                                  radiusX: 12; radiusY: 12
                                  direction: (isRight === isBottom)
                                      ? PathArc.Counterclockwise
                                      : PathArc.Clockwise }
                        PathLine { x: isRight ? 12 : 0
                                   y: isBottom ? 12 : 0 } } } }
            Rectangle { anchors.fill: parent; radius: 12; z: 3
                color: "transparent"
                border.color: sec.enabled ? Theme.separator
                                          : Theme.disabledGlyph
                border.width: 1
                Accessible.ignored: true } }
    }

    Column { id: col
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: 20; anchors.rightMargin: 20
        opacity: root.fade
        y: 10; spacing: 22
        transform: Translate { x: root.slide }
        // Subpage title (mac grammar: no in-content back button;
        // top chevron / sidebar re-click pop the subpage)
        Row { visible: root.sub.length > 0; spacing: 10
            Text { id: subHeading; text: root.subTitle
                   textFormat: Text.PlainText; color: Theme.text
                   Accessible.role: Accessible.Heading
                   Accessible.name: root.subTitle
                   font.family: Theme.font; font.pixelSize: Theme.title3
                   font.weight: Font.DemiBold
                   anchors.verticalCenter: parent.verticalCenter } }

        // Printers empty state
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "Printers & Scanners" && root.sub.length === 0
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.pane === "Printers & Scanners"
                          && root.sub.length === 0
                 width: parent.width; spacing: 8
            EmptyState { anchors.horizontalCenter: parent.horizontalCenter
                visible: Backend.printers.length === 0
                         && !Backend.printersBusy
                icon: "printer"; title: qsTr("No printers")
                detail: qsTr("Printers and scanners on your network appear here.") } }
                 } }

        BackendError { messages: [
            root.sub.length === 0
                && (root.pane === "Apps"
                    || root.pane === "Internet Accounts")
                ? Backend.defaultsError : "",
            root.inList(root.pane, ["Keyboard", "Trackpad", "Mouse", "Advanced", "Printers & Scanners"])
                || root.inList(root.sub, ["modifier-keys", "mouse-advanced"])
                ? Backend.wiredError : "",
            root._errorPane === root.pane
                && root._errorSub === root.sub
                ? PersonalInput.error : "" ] }
        Text { visible: PersonalInput.status.length > 0
                        && root._statusPane === root.pane
                        && root._statusSub === root.sub
               textFormat: Text.PlainText
               width: parent.width; wrapMode: Text.WordWrap
               leftPadding: 14; rightPadding: 14
               text: PersonalInput.status; color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.callout }
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.sub === "login-items2"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        LoginItemsSection { width: parent.width
            visible: root.sub === "login-items2" }
                 } }
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.sub === "text-replacements"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        TextReplacementsSection { width: parent.width
            visible: root.sub === "text-replacements" }
                 } }
        // Printers: real CUPS list (lpstat via Backend); clicking a
        // printer sets your user default (lpoptions), confirmed by
        // re-reading lpstat -d. Adding printers stays labelled.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "Printers & Scanners" && root.sub.length === 0
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.pane === "Printers & Scanners"
                          && root.sub.length === 0
                 width: parent.width; spacing: 6
            Text { text: qsTr("Printers"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold; leftPadding: 14 }
            Rectangle { width: parent.width; radius: 14
                color: Theme.grouped; border.color: Theme.separator
                border.width: 1; implicitHeight: prnCol.implicitHeight
                Column { id: prnCol; width: parent.width
                    Text { visible: Backend.printers.length === 0
                                    && Backend.printersBusy
                        width: parent.width; leftPadding: 14
                        rightPadding: 14; wrapMode: Text.WordWrap
                        topPadding: 14; bottomPadding: 14
                        text: qsTr("Reading printers…")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    Repeater { model: Backend.printers
                        delegate: Item { id: prn
                            required property var modelData
                            required property int index
                            width: parent ? parent.width : 520
                            implicitHeight: 48
                            activeFocusOnTab: prn.index === 0
                            function focusAt(i) {
                                var rows = []
                                for (var k = 0; k < prn.parent.children.length; ++k) {
                                    var c = prn.parent.children[k]
                                    if (typeof c.activate === "function"
                                            && typeof c.focusAt === "function")
                                        rows.push(c) }
                                if (rows.length > 0)
                                    rows[Math.max(0, Math.min(rows.length - 1, i))]
                                        .forceActiveFocus() }
                            Keys.onDownPressed: prn.focusAt(prn.index + 1)
                            Keys.onUpPressed: prn.focusAt(prn.index - 1)
                            // No Keys.onHome/End/PageUp/PageDownPressed in
                            // QtQuick: any one fails the whole component
                            // load. Generic dispatch (shell-degraded fix).
                            Keys.onPressed: event => {
                                if (event.key === Qt.Key_Home) { prn.focusAt(0); event.accepted = true }
                                else if (event.key === Qt.Key_End) { prn.focusAt(9999); event.accepted = true }
                            }
                            property double _lastActivateMs: 0
                            Keys.onSpacePressed: prn.activate()
                            Keys.onReturnPressed: prn.activate()
                            Keys.onEnterPressed: prn.activate()
                            function activate() {
                                var nowMs = Date.now()
                                if (nowMs - prn._lastActivateMs < 500) return
                                prn._lastActivateMs = nowMs
                                if (!Backend.printersBusy
                                        && !prn.modelData.isDefault)
                                    Backend.setDefaultPrinter(
                                        prn.modelData.name) }
                            Accessible.role: Accessible.RadioButton
                            Accessible.name: qsTr("%1 printer, %2")
                                .arg(prn.modelData.name)
                                .arg(prn.modelData.isDefault
                                     ? qsTr("default")
                                     : qsTr("not default"))
                            Accessible.selected: prn.modelData.isDefault
                            Accessible.checkable: true
                            Accessible.checked: prn.modelData.isDefault
                            Accessible.onPressAction: prn.activate()
                            Rectangle { z: -1; anchors.fill: parent
                                anchors.margins: 3
                                radius: Theme.radiusRow
                                color: prnArea.pressed
                                       && !prn.modelData.isDefault
                                       ? Theme.selection
                                       : prnArea.containsMouse
                                       && !prn.modelData.isDefault
                                       ? Theme.hover : "transparent"
                                border.width: prn.activeFocus && Theme.keyboardNavigation ? 1 : 0
                                border.color: Theme.focusRing
                                Behavior on color { ColorAnimation {
                                    duration: Theme.fadeMs } } }
                            Column { anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: parent.right
                                anchors.rightMargin: 40
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 1
                                Text { width: parent.width
                                    elide: Text.ElideRight
                                    textFormat: Text.PlainText
                                    text: prn.modelData.name
                                    color: Theme.text
                                    font.family: Theme.font
                                    font.pixelSize: Theme.fontSize
                                    font.weight: prn.modelData.isDefault
                                        ? Font.DemiBold : Font.Normal }
                                Text { width: parent.width
                                    elide: Text.ElideRight
                                    textFormat: Text.PlainText
                                    text: prn.modelData.state
                                        + (prn.modelData.accepting
                                           ? " · " + qsTr("Accepting jobs")
                                           : " · " + qsTr("Not accepting"))
                                        + (prn.modelData.isDefault
                                           ? " · " + qsTr("Default")
                                           : " · " + qsTr(
                                                 "Click to make default"))
                                    color: Theme.muted
                                    font.family: Theme.font
                                    font.pixelSize: Theme.subhead } }
                            GlassIcon { anchors.right: parent.right
                                anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                name: prn.modelData.isDefault
                                    ? "check" : "chevron-right"
                                width: 14; height: 14
                                color: prn.modelData.isDefault
                                    ? Theme.accentText : Theme.muted }
                            Rectangle { anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: parent.right; height: 1
                                color: Theme.separator
                                visible: prn.index
                                    < Backend.printers.length - 1 }
                            MouseArea { id: prnArea; anchors.fill: parent
                                enabled: !Backend.printersBusy
                                hoverEnabled: enabled
                                acceptedButtons: Qt.LeftButton
                                    | Qt.RightButton | Qt.MiddleButton
                                cursorShape: prn.modelData.isDefault
                                    ? Qt.ArrowCursor
                                    : Qt.PointingHandCursor
                                onClicked: function(mouse) {
                                    prn.forceActiveFocus()
                                    if (mouse.button === Qt.LeftButton)
                                        prn.activate() }
                                onDoubleClicked: function(mouse) {} } } } } }
            BackendError { message: Backend.printersError }
            GlassButton { label: qsTr("Add or manage printers…")
                          onClicked: Backend.openDeviceTool("system-config-printer") }
            GlassButton { label: Backend.printersBusy
                              ? qsTr("Working…") : qsTr("Refresh")
                          enabled: !Backend.printersBusy
                          onClicked: Backend.refreshPrinters() } }
                 } }
        Repeater { model: root.sections
            delegate: T1Section { id: s
                required property var modelData
                title: s.modelData[0]; rows: s.modelData[1]
                ctx: root.subTitle
                onNavClicked: (t, tg) => root.handleNav(t, tg) } }
        Text { visible: root.sub.length > 0
                        && root.sections.length === 0
                        && root.sub !== "login-items2"
                        && root.sub !== "text-replacements"
               width: parent.width; wrapMode: Text.WordWrap
               leftPadding: 14; rightPadding: 14
               text: qsTr("Nothing here yet.")
               color: Theme.muted; font.family: Theme.font
               font.pixelSize: Theme.fontSize }
        GlassDialog { id: confirmDialog; destructive: true
            title: root.pendingAction === "restore-shortcuts"
                ? qsTr("Restore default shortcuts?")
                : root.pendingAction === "reset-defaults"
                ? qsTr("Reset all default apps?")
                : root.pendingAction === "import-settings"
                ? qsTr("Import settings?")
                : qsTr("Undo last change?")
            message: root.pendingAction === "restore-shortcuts"
                ? qsTr("Custom keyboard shortcuts are removed and system defaults apply again.")
                : root.pendingAction === "reset-defaults"
                ? qsTr("Pinned default apps are removed from mimeapps.list; system defaults apply again.")
                : root.pendingAction === "import-settings"
                ? qsTr("Settings from vision-settings-export.txt in Documents replace your current settings.")
                : qsTr("The previous value of the last recorded change is restored.")
            confirmLabel: root.pendingAction === "import-settings"
                ? qsTr("Import") : qsTr("Confirm")
            Component.onCompleted: {
                confirmDialog.parent = root.Window.contentItem
                confirmDialog.anchors.fill = confirmDialog.parent }
            onConfirmed: {
                if (root.pendingAction === "restore-shortcuts")
                    PersonalInput.restoreShortcuts(
                        root.pendingActionTitle)
                else if (root.pendingAction === "reset-defaults") {
                    PersonalInput.resetDefaultApps()
                    Backend.refreshDefaultApps() }
                else if (root.pendingAction === "import-settings")
                    PersonalInput.importSettings()
                else if (root.pendingAction === "undo-last-change") {
                    Backend.undoLastSettingChange(); root.prefRev++ }
                root.pendingAction = "" } }
        GlassDialog { id: resetDialog; destructive: true
            title: root.pendingReset === "network-reset"
                ? qsTr("Forget all network profiles?")
                : qsTr("Reset all Vision settings?")
            message: root.pendingReset === "network-reset"
                ? qsTr("Every saved NetworkManager profile (Wi-Fi, VPN, wired) is deleted. You will need passwords to join again.")
                : qsTr("Vision Settings and shared personalisation return to defaults. KDE/system configuration and your files are untouched.")
            confirmLabel: root.pendingReset === "network-reset"
                ? qsTr("Forget All") : qsTr("Reset")
            Component.onCompleted: {
                resetDialog.parent = root.Window.contentItem
                resetDialog.anchors.fill = resetDialog.parent }
            onConfirmed: {
                if (root.pendingReset === "network-reset")
                    PersonalInput.resetNetwork()
                else {
                    PersonalInput.resetAllSettings()
                    root.prefRev++ }
                root.pendingReset = "" } }
        Text { visible: root._hasPendingRows
               width: parent.width; wrapMode: Text.WordWrap
            text: qsTr("Rows marked “backend pending” save your choice and take effect when that backend lands. Nothing here fakes a result.")
            color: Theme.muted; font.family: Theme.font
            font.pixelSize: Theme.subhead; leftPadding: 14 }
    }
}
