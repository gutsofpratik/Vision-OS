
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassSettings
// Team1 Input & Accounts: Internet Accounts, Passwords & Keys, Apps, Devices, Keyboard, Trackpad, Mouse, Printers & Scanners, Advanced.
// Grouped inset mac grammar: hero card, floating grouped cards,
// 13px Inter, hairline separators, blue-ON toggles, pickers,
// subpages with interruptible slide. Real backend rows call only
// existing Backend invokables; everything else persists via
// Backend.prefGet/prefSet and is labelled backend-pending in its
// detail — no row fakes an effect.
Flickable {
    id: root
    property string pane: "Keyboard"
    property string sub: ""
    property int prefRev: 0 // bumped on prefSet so row values re-read
    property string subTitle: ""
    property var stack: []
    contentHeight: col.implicitHeight + 48; clip: true
    boundsBehavior: Flickable.DragAndOvershootBounds
    flickDeceleration: 2200; maximumFlickVelocity: 4200
    readonly property var pages: {"Internet Accounts": [["Accounts", [["No accounts", "Add Mail, Calendar, Contacts and cloud accounts", "info", "", "", ""], ["Add Account…", "Mail, calendar, contacts, notes and files", "nav", "", "", "acct-add"]]], ["Defaults", [["Default web browser", "", "realInfo", "browser", "", ""], ["Default mail app", "Saved preference · backend pending", "picker", "internet-accounts-default-mail-app", ["System default", "None"], ""], ["Default calendar app", "Saved preference · backend pending", "picker", "internet-accounts-default-calendar-app", ["System default", "None"], ""]]]], "Passwords & Keys": [["Vault", [["Passwords are locked", "Unlock with your login password — keyring backend pending, nothing stored here", "info", "", "Backend pending", ""], ["All passwords", "", "info", "", "Backend pending", ""], ["Passkeys", "None yet", "info", "", "", ""], ["Verification codes", "None yet", "info", "", "", ""], ["Wi-Fi passwords", "Reveal needs authentication", "info", "", "Backend pending", ""], ["Deleted", "Recently deleted items", "info", "", "Backend pending", ""]]], ["Safety", [["Security recommendations", "Weak or reused passwords — checked only after unlock", "info", "", "Backend pending", ""], ["AutoFill passwords", "Saved preference · backend pending", "toggle", "passwords-keys-autofill-passwords", true, ""], ["AutoFill verification codes", "Saved preference · backend pending", "toggle", "passwords-keys-autofill-verification-codes", true, ""], ["Share passwords with family / groups", "", "info", "", "Backend pending", ""], ["Import / Export", "Encrypted export only", "info", "", "Backend pending", ""]]]], "Apps": [["Installed", [["Installed applications", "Full list lives in the Store › Installed", "info", "", "", ""], ["Sort by", "Saved preference · backend pending", "picker", "apps-sort-by", ["Name", "Size", "Recently added"], ""], ["Archive unused apps", "Saved preference · backend pending", "toggle", "apps-archive-unused-apps", false, ""], ["Offload unused apps automatically", "Saved preference · backend pending", "toggle", "apps-offload-unused-apps-automatically", false, ""]]], ["Default Apps", [["Web browser", "Current default", "realInfo", "browser", "", ""], ["Mail", "Saved preference · backend pending", "picker", "apps-mail", ["System default", "None"], ""], ["Music", "Saved preference · backend pending", "picker", "apps-music", ["Glass Music", "System default"], ""], ["Photos", "Saved preference · backend pending", "picker", "apps-photos", ["Glass Photos", "System default"], ""], ["Terminal", "Saved preference · backend pending", "picker", "apps-terminal", ["Glass Terminal", "System default"], ""], ["Reset all defaults", "", "info", "", "Backend pending", ""]]], ["Startup & Background", [["Open at Login…", "Login items", "nav", "", "", "login-items2"], ["Allow apps in background", "Per-app list", "info", "", "Backend pending", ""], ["Removable media action", "Saved preference · backend pending", "picker", "apps-removable-media-action", ["Ask", "Open in Files", "Do nothing"], ""], ["Download apps over metered connections", "Saved preference · backend pending", "toggle", "apps-download-apps-over-metered-connections", false, ""]]]], "Devices": [["Nearby Devices", [["No paired phone or tablet", "Pair by QR code — continuity backend pending", "info", "", "Backend pending", ""], ["Pair a device…", "Local network only, no cloud relay", "info", "", "Backend pending", ""]]], ["Continuity", [["Shared clipboard", "Off until a device is paired · Saved preference · backend pending", "toggle", "devices-shared-clipboard", false, ""], ["Notifications from phone", "Saved preference · backend pending", "toggle", "devices-notifications-from-phone", false, ""], ["File transfer", "Saved preference · backend pending", "toggle", "devices-file-transfer", false, ""], ["Handoff", "Saved preference · backend pending", "toggle", "devices-handoff", false, ""], ["Cast / mirror targets", "None found", "info", "", "Backend pending", ""]]], ["Cameras & USB", [["Cameras", "Per-camera controls appear when a camera is connected", "info", "", "", ""], ["USB connection notifications", "Saved preference · backend pending", "toggle", "devices-usb-connection-notifications", true, ""], ["Notify if a device has issues charging", "Saved preference · backend pending", "toggle", "devices-notify-if-a-device-has-issues-charging", true, ""]]]], "Keyboard": [["Keyboard", [["Key repeat rate", "Saved preference · backend pending", "slider", "keyboard-key-repeat-rate", 0.7, ""], ["Delay until repeat", "Saved preference · backend pending", "slider", "keyboard-delay-until-repeat", 0.4, ""], ["Press fn key to", "Saved preference · backend pending", "picker", "keyboard-press-fn-key-to", ["Show Emoji & Symbols", "Change input source", "Start dictation", "Do Nothing"], ""], ["Keyboard navigation", "Move focus with Tab · Saved preference · backend pending", "toggle", "keyboard-keyboard-navigation", false, ""], ["Use F1, F2, etc. as standard function keys", "Saved preference · backend pending", "toggle", "keyboard-use-f1-f2-etc-as-standard-function-keys", false, ""], ["Modifier Keys…", "Remap Caps Lock, Control, Option and Command", "nav", "", "", "modifier-keys"]]], ["Input Sources", [["Input sources", "English · हिन्दी · मराठी", "info", "", "", ""], ["Add input source…", "", "info", "", "Backend pending", ""], ["Show input menu in menu bar", "Saved preference · backend pending", "toggle", "keyboard-show-input-menu-in-menu-bar", true, ""], ["Automatically switch to a document's input source", "Saved preference · backend pending", "toggle", "keyboard-automatically-switch-to-a-document-s-input-source", false, ""], ["Text Replacements…", "Shortcuts that expand as you type", "nav", "", "", "text-replacements"], ["Correct spelling automatically", "Saved preference · backend pending", "toggle", "keyboard-correct-spelling-automatically", true, ""], ["Capitalise words automatically", "Saved preference · backend pending", "toggle", "keyboard-capitalise-words-automatically", true, ""], ["Add full stop with double-space", "Saved preference · backend pending", "toggle", "keyboard-add-full-stop-with-double-space", true, ""], ["Use smart quotes and dashes", "Saved preference · backend pending", "toggle", "keyboard-use-smart-quotes-and-dashes", true, ""]]], ["Dictation", [["Dictation", "Type with your voice · Saved preference · backend pending", "toggle", "keyboard-dictation", false, ""], ["Language", "Saved preference · backend pending", "picker", "keyboard-language", ["English (India)", "हिन्दी", "मराठी"], ""], ["Microphone", "Saved preference · backend pending", "picker", "keyboard-microphone", ["Automatic", "Internal microphone"], ""], ["Shortcut", "Saved preference · backend pending", "picker", "keyboard-shortcut", ["Press fn Twice", "Press Control Twice", "Off"], ""]]], ["Shortcuts", [["Keyboard Shortcuts…", "Launcher, Overview, screenshots and more", "nav", "", "", "shortcuts"]]]], "Trackpad": [["Point & Click", [["Tracking speed", "Saved preference; libinput backend pending", "slider", "trackpad-tracking-speed", 0.5, ""], ["Click pressure", "Saved preference · backend pending", "slider", "trackpad-click-pressure", 0.5, ""], ["Force click and haptic feedback", "Saved preference · backend pending", "toggle", "trackpad-force-click-and-haptic-feedback", true, ""], ["Tap to click", "Saved preference · backend pending", "toggle", "trackpad-tap-to-click", false, ""], ["Look up & data detectors", "Saved preference · backend pending", "picker", "trackpad-look-up-data-detectors", ["Force click with one finger", "Tap with three fingers", "Off"], ""], ["Secondary click", "Saved preference · backend pending", "picker", "trackpad-secondary-click", ["Click or tap with two fingers", "Click in bottom-right corner", "Off"], ""]]], ["Scroll & Zoom", [["Natural scrolling", "Saved preference · backend pending", "toggle", "trackpad-natural-scrolling", true, ""], ["Zoom in or out (pinch)", "Saved preference · backend pending", "toggle", "trackpad-zoom-in-or-out-pinch", true, ""], ["Smart zoom (double-tap with two fingers)", "Saved preference · backend pending", "toggle", "trackpad-smart-zoom-double-tap-with-two-fingers", true, ""], ["Rotate", "Saved preference · backend pending", "toggle", "trackpad-rotate", true, ""]]], ["More Gestures", [["Swipe between pages", "Saved preference · backend pending", "picker", "trackpad-swipe-between-pages", ["Scroll left or right with two fingers", "Swipe with three fingers", "Off"], ""], ["Swipe between full-screen apps", "Saved preference · backend pending", "picker", "trackpad-swipe-between-full-screen-apps", ["Swipe with three fingers", "Swipe with four fingers", "Off"], ""], ["Notification Centre", "Saved preference · backend pending", "picker", "trackpad-notification-centre", ["Swipe left from the right edge with two fingers", "Off"], ""], ["Overview", "Saved preference · backend pending", "picker", "trackpad-mission-control", ["Swipe up with three fingers", "Swipe up with four fingers", "Off"], ""], ["App Exposé", "Saved preference · backend pending", "picker", "trackpad-app-expos", ["Swipe down with three fingers", "Swipe down with four fingers", "Off"], ""], ["Launcher", "Saved preference · backend pending", "picker", "trackpad-launchpad", ["Pinch with thumb and three fingers", "Off"], ""], ["Show Desktop", "Saved preference · backend pending", "picker", "trackpad-show-desktop", ["Spread with thumb and three fingers", "Off"], ""], ["Dragging style", "Saved preference · backend pending", "picker", "trackpad-dragging-style", ["Standard", "Three-finger drag", "Drag lock"], ""]]]], "Mouse": [["Mouse", [["Tracking speed", "Saved preference · backend pending", "slider", "mouse-tracking-speed", 0.5, ""], ["Natural scrolling", "Saved preference · backend pending", "toggle", "mouse-natural-scrolling", true, ""], ["Secondary click", "Saved preference · backend pending", "picker", "mouse-secondary-click", ["Click on right side", "Click on left side", "Off"], ""], ["Smart zoom", "Saved preference · backend pending", "toggle", "mouse-smart-zoom", true, ""], ["Swipe between pages", "Saved preference · backend pending", "picker", "mouse-swipe-between-pages", ["Scroll left or right with one finger", "Off"], ""], ["Swipe between full-screen apps", "Saved preference · backend pending", "picker", "mouse-swipe-between-full-screen-apps", ["Swipe with two fingers", "Off"], ""]]], ["Buttons & Pointer", [["Double-click speed", "Saved preference · backend pending", "slider", "mouse-double-click-speed", 0.5, ""], ["Scrolling speed", "Saved preference · backend pending", "slider", "mouse-scrolling-speed", 0.5, ""], ["Pointer acceleration", "Saved preference · backend pending", "slider", "mouse-pointer-acceleration", 0.5, ""], ["Buttons and DPI", "Per-device options appear for supported mice", "info", "", "Backend pending", ""], ["Set Up Bluetooth Mouse…", "Pair a Bluetooth mouse in Bluetooth settings", "info", "", "", ""], ["Advanced…", "Pointer precision and scrolling behaviour", "nav", "", "", "mouse-advanced"]]]], "Printers & Scanners": [["Printers & Scanners", [["No printers", "Add a printer, scanner or fax below", "info", "", "", ""], ["Add Printer, Scanner or Fax…", "Nearby, by IP address, or shared", "info", "", "Backend pending", ""]]], ["Defaults", [["Default printer", "Saved preference · backend pending", "picker", "printers-scanners-default-printer", ["Last Printer Used", "None"], ""], ["Default paper size", "Saved preference · backend pending", "picker", "printers-scanners-default-paper-size", ["A4", "Letter", "Legal"], ""], ["Share printers on this network", "Saved preference · backend pending", "toggle", "printers-scanners-share-printers-on-this-network", false, ""], ["Let the system manage my default printer", "Saved preference · backend pending", "toggle", "printers-scanners-let-the-system-manage-my-default-printer", true, ""]]]], "Advanced": [["Developer", [["Developer mode", "Sideload and inspect apps · Saved preference · backend pending", "toggle", "advanced-developer-mode", false, ""], ["Diagnostics & usage data", "Off by default; payload is viewable before any send · Saved preference · backend pending", "toggle", "advanced-diagnostics-usage-data", false, ""], ["View diagnostics payload", "Nothing collected while diagnostics are off", "info", "", "", ""], ["Automation", "Scripts and shortcuts that control apps", "info", "", "Backend pending", ""]]], ["Settings Data", [["Export settings", "Human-readable file, secrets excluded", "info", "", "Backend pending", ""], ["Import settings", "Diff preview before applying", "info", "", "Backend pending", ""], ["Settings history", "Who changed what, with undo", "info", "", "Backend pending", ""], ["Device management profiles", "None installed", "info", "", "", ""]]], ["Reset", [["Reset all settings", "Keeps your files — nothing resets yet", "info", "", "Backend pending", ""], ["Transfer or reset this computer", "Migration and erase live in the installer", "info", "", "Backend pending", ""], ["Network reset", "Forget all network profiles", "info", "", "Backend pending", ""]]]]}
    readonly property var subpages: {"acct-add": [["Add Account", [["Provider", "Saved preference · backend pending", "picker", "acct-add-provider", ["Mail (IMAP)", "Calendar (CalDAV)", "Contacts (CardDAV)", "Google", "Microsoft", "Other"], ""], ["Email address", "", "info", "", "Backend pending", ""], ["Server", "", "info", "", "Backend pending", ""], ["Mail", "Saved preference · backend pending", "check", "acct-add-mail", true, ""], ["Contacts", "Saved preference · backend pending", "check", "acct-add-contacts", true, ""], ["Calendars", "Saved preference · backend pending", "check", "acct-add-calendars", true, ""], ["Reminders", "Saved preference · backend pending", "check", "acct-add-reminders", true, ""], ["Notes", "Saved preference · backend pending", "check", "acct-add-notes", true, ""], ["Sign in", "Account sign-in backend pending — no password is collected here", "info", "", "Backend pending", ""]]]], "login-items2": [["Open at Login", [["No login items", "Add apps to open when you log in", "info", "", "Backend pending", ""], ["Add item…", "", "info", "", "Backend pending", ""]]]], "modifier-keys": [["Modifier Keys", [["Caps Lock", "Saved preference · backend pending", "picker", "modifier-keys-caps-lock", ["Caps Lock", "Control", "Escape", "No Action"], ""], ["Control", "Saved preference · backend pending", "picker", "modifier-keys-control", ["Control", "Command", "Option", "No Action"], ""], ["Option", "Saved preference · backend pending", "picker", "modifier-keys-option", ["Option", "Command", "Control", "No Action"], ""], ["Command", "Saved preference · backend pending", "picker", "modifier-keys-command", ["Command", "Option", "Control", "No Action"], ""], ["Function (fn)", "Saved preference · backend pending", "picker", "modifier-keys-function-fn", ["Function", "Control", "No Action"], ""]]]], "text-replacements": [["Text Replacements", [["No replacements yet", "For example, “omw” → “On my way!”", "info", "", "Backend pending", ""], ["Add replacement…", "", "info", "", "Backend pending", ""]]]], "shortcuts": [["Keyboard Shortcuts", [["Launcher & Dock", "", "nav", "", "", "shortcut-cat"], ["Overview", "", "nav", "", "", "shortcut-cat"], ["Keyboard", "", "nav", "", "", "shortcut-cat"], ["Input Sources", "", "nav", "", "", "shortcut-cat"], ["Screenshots", "", "nav", "", "", "shortcut-cat"], ["Search", "", "nav", "", "", "shortcut-cat"], ["Accessibility", "", "nav", "", "", "shortcut-cat"], ["App Shortcuts", "", "nav", "", "", "shortcut-cat"], ["Function Keys", "", "nav", "", "", "shortcut-cat"]]]], "shortcut-cat": [["{app}", [["Shortcuts", "Bindings appear here — remapping backend pending", "info", "", "Backend pending", ""], ["Restore defaults", "", "info", "", "Backend pending", ""]]]], "mouse-advanced": [["Advanced", [["Pointer precision", "Saved preference · backend pending", "toggle", "mouse-advanced-pointer-precision", true, ""], ["Scroll direction", "Saved preference · backend pending", "picker", "mouse-advanced-scroll-direction", ["Natural", "Traditional"], ""], ["Middle-click paste", "Saved preference · backend pending", "toggle", "mouse-advanced-middle-click-paste", false, ""]]]]}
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
        root.stack = root.stack.concat([{ sub: root.sub, title: root.subTitle }])
        root.slide = 22; root.fade = 0.25
        root.subTitle = title; root.sub = target
        root.contentY = 0; root.slide = 0; root.fade = 1
    }
    function goBack() {
        if (root.stack.length === 0) return
        var prev = root.stack[root.stack.length - 1]
        root.stack = root.stack.slice(0, -1)
        root.slide = -22; root.fade = 0.25
        root.sub = prev.sub; root.subTitle = prev.title
        root.contentY = 0; root.slide = 0; root.fade = 1
    }
    onPaneChanged: { root.sub = ""; root.subTitle = ""; root.stack = []
                     root.contentY = 0; root.slide = 14; root.slide = 0
                     root.refreshReal() }
    onVisibleChanged: if (visible) root.refreshReal()
    Component.onCompleted: {
        if (Backend.initialSub.length > 0
                && root.subpages[Backend.initialSub]) {
            root.sub = Backend.initialSub
            root.subTitle = Backend.initialSubTitle.length > 0
                ? Backend.initialSubTitle : Backend.initialSub }
        root.refreshReal() }
    function refreshReal() {
        if (!root.visible) return
        if (root.pane === "Wi-Fi") Backend.refreshWifi(false)
        else if (root.pane === "Bluetooth") Backend.refreshBluetooth()
        else if (root.pane === "Sound") Backend.refreshSound()
        else if (root.pane === "Displays") Backend.refreshDisplay()
    }

    // macOS popup button: capsule + chevron; click opens a real
    // popover menu (GlassContextMenu: checkmark on the current
    // value, hover, Up/Down/Home/End, type-select, Esc/click-away
    // dismiss). It never cycles values on click.
    component Picker: Rectangle {
        id: pk
        property var options: []
        property string value: ""
        signal picked(string v)
        implicitWidth: pkText.implicitWidth + 40; implicitHeight: 28
        radius: 14
        color: pkArea.containsMouse || pk.activeFocus
               ? Theme.capsuleHover : Theme.capsule
        border.width: 1
        border.color: pk.activeFocus ? Theme.accent : Theme.hairline
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        Behavior on border.color {
            ColorAnimation { duration: Theme.fadeMs } }
        Text { id: pkText
               anchors.left: parent.left; anchors.leftMargin: 12
               anchors.right: pkChev.left; anchors.rightMargin: 4
               anchors.verticalCenter: parent.verticalCenter
               text: pk.value; color: Theme.text; elide: Text.ElideRight
               font.family: Theme.font; font.pixelSize: Theme.fontSize }
        GlassIcon { id: pkChev
                    anchors.right: parent.right; anchors.rightMargin: 9
                    anchors.verticalCenter: parent.verticalCenter
                    name: "chevron-down"; width: 11; height: 11
                    color: Theme.muted }
        function openMenu() {
            if (pk.options.length === 0) return
            menu.model = pk.options.map(o => ({
                label: String(o), id: String(o),
                checked: String(o) === pk.value }))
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
        MouseArea { id: pkArea; anchors.fill: parent; hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: pk.openMenu() }
        activeFocusOnTab: true
        Keys.onSpacePressed: pk.openMenu()
        Keys.onReturnPressed: pk.openMenu()
        Keys.onDownPressed: pk.picked(pk.options[
            (pk.options.indexOf(pk.value) + 1) % pk.options.length])
        Keys.onUpPressed: pk.picked(pk.options[
            (pk.options.indexOf(pk.value) - 1 + pk.options.length)
            % pk.options.length])
        Accessible.role: Accessible.ComboBox; Accessible.name: pk.value
        Accessible.onPressAction: pk.openMenu()
    }

    component T1Row: Item {
        id: rw
        property var row: []
        property bool last: false
        property string ctx: ""
        signal navClicked(string title, string target)
        readonly property string label: (rw.row[0] || "").replace("{app}", rw.ctx)
        readonly property string detail: (rw.row[1] || "").replace("{app}", rw.ctx)
        readonly property string kind: rw.row[2] || "info"
        readonly property string key: (rw.row[3] || "").replace("{app}",
            rw.ctx.toLowerCase().replace(/[^a-z0-9]+/g, "-"))
        readonly property var def: rw.row[4]
        readonly property string target: rw.row[5] || ""
        width: parent ? parent.width : 520
        implicitHeight: Math.max(44, rwText.implicitHeight + 16)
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
            if (k === "btController")
                return Backend.bluetoothController.length > 0
                    ? Backend.bluetoothController : qsTr("No controller found")
            if (k === "wifiState")
                return !Backend.wifiStateKnown ? qsTr("State unknown")
                    : Backend.wifiBusy ? qsTr("Working…")
                    : Backend.wifiEnabled
                      ? qsTr("%1 network(s) found").arg(Backend.wifiNetworks.length)
                      : qsTr("Wi-Fi is off")
            return ""
        }
        Rectangle { id: rwHover; z: -1
            anchors.fill: parent; anchors.margins: 3; radius: 9
            color: rwArea.pressed ? Theme.capsuleHover
                   : rwArea.containsMouse ? Theme.hover : "transparent"
            Behavior on color { ColorAnimation {
                duration: Theme.fadeMs } } }
        Column { id: rwText
            anchors.left: parent.left; anchors.leftMargin: 14
            anchors.right: rwControl.left; anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter; spacing: 1
            Text { width: parent.width; text: rw.label; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   elide: Text.ElideRight }
            Text { visible: rw.detail.length > 0; width: parent.width
                   text: rw.detail; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   wrapMode: Text.WordWrap; maximumLineCount: 3
                   lineHeight: 1.18
                   elide: Text.ElideRight } }
        Row { id: rwControl
            anchors.right: parent.right; anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassToggle { visible: rw.kind === "toggle"
                property bool val: { var rev = root.prefRev
                    return rw.kind === "toggle"
                    ? Backend.prefGet("glass-settings-team1", rw.key, rw.def) : false }
                on: val
                onToggled: v => {
                    Backend.prefSet("glass-settings-team1", rw.key, v)
                    root.prefRev++ } }
            GlassToggle { visible: rw.kind === "realToggle"
                on: rw.key === "wifi" ? Backend.wifiEnabled
                  : rw.key === "bt" ? Backend.bluetoothPowered
                  : rw.key === "btdisc" ? Backend.bluetoothDiscoverable
                  : rw.key === "soundOutMute" ? Backend.outputMuted
                  : rw.key === "reduceMotion" ? Prefs.reduceMotion
                  : rw.key === "reduceTransparency" ? Prefs.reduceTransparency
                  : Backend.inputMuted
                onToggled: v => {
                    if (rw.key === "wifi") Backend.setWifiEnabled(v)
                    else if (rw.key === "bt") Backend.setBluetoothPowered(v)
                    else if (rw.key === "btdisc") Backend.setBluetoothDiscoverable(v)
                    else if (rw.key === "soundOutMute") Backend.setOutputMuted(v)
                    else if (rw.key === "reduceMotion") {
                        Prefs.reduceMotion = v; Theme.reduceMotion = v }
                    else if (rw.key === "reduceTransparency") {
                        Prefs.reduceTransparency = v
                        Theme.reduceTransparency = v }
                    else Backend.setInputMuted(v) } }
            Picker { visible: rw.kind === "picker"
                options: rw.kind === "picker" ? rw.def : []
                property string val: { var rev = root.prefRev
                    return rw.kind === "picker"
                    ? Backend.prefGet("glass-settings-team1", rw.key, rw.def[0]) : "" }
                value: val
                onPicked: v => {
                    Backend.prefSet("glass-settings-team1", rw.key, v)
                    root.prefRev++ } }
            GlassSlider { visible: rw.kind === "slider"; width: 150
                from: 0; to: 1
                property real val: { var rev = root.prefRev
                    return rw.kind === "slider"
                    ? Backend.prefGet("glass-settings-team1", rw.key, rw.def) : 0 }
                Component.onCompleted: value = val
                onValChanged: value = val
                onMoved: v => {
                    Backend.prefSet("glass-settings-team1", rw.key, v)
                    root.prefRev++ } }
            GlassSlider { visible: rw.kind === "realSlider"; width: 150
                from: 0; to: 1
                property real shown: rw.key === "soundOut"
                    ? Math.max(0, Backend.outputVolume)
                    : Math.max(0, Backend.inputVolume)
                Component.onCompleted: value = shown
                onShownChanged: value = shown
                onMoved: v => { if (rw.key === "soundOut")
                                    Backend.setOutputVolume(v)
                                else Backend.setInputVolume(v) } }
            Rectangle { visible: rw.kind === "check"
                width: 20; height: 20; radius: 6
                anchors.verticalCenter: parent.verticalCenter
                property bool val: { var rev = root.prefRev
                    return rw.kind === "check"
                    ? Backend.prefGet("glass-settings-team1", rw.key, rw.def) : false }
                color: val ? Theme.accent : "transparent"
                border.color: val ? Theme.accent : Theme.hairline
                border.width: 1
                Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                GlassIcon { anchors.centerIn: parent; name: "check"
                    width: 12; height: 12; color: "white"
                    visible: parent.val }
                MouseArea { anchors.fill: parent
                    onClicked: {
                        Backend.prefSet("glass-settings-team1", rw.key, !parent.val)
                        root.prefRev++ } } }
            Rectangle { visible: rw.kind === "info"
                                 && rw.def === "Backend pending"
                anchors.verticalCenter: parent.verticalCenter
                implicitWidth: pendText.implicitWidth + 18
                implicitHeight: 22; radius: 11; color: Theme.capsule
                border.color: Theme.hairline; border.width: 1
                Text { id: pendText; anchors.centerIn: parent
                       text: qsTr("Backend pending"); color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.subhead
                       font.weight: Font.DemiBold } }
            Text { visible: rw.kind === "realInfo"
                            || (rw.kind === "info"
                                && rw.def !== "Backend pending")
                anchors.verticalCenter: parent.verticalCenter
                text: rw.kind === "realInfo" ? rw.realValue(rw.key)
                    : (typeof rw.def === "string" ? rw.def : "")
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.fontSize
                width: Math.min(implicitWidth, 280); elide: Text.ElideRight
                horizontalAlignment: Text.AlignRight }
            GlassIcon { visible: rw.kind === "nav"
                                 || rw.kind === "action"
                anchors.verticalCenter: parent.verticalCenter
                name: "chevron-right"; width: 13; height: 13
                color: Theme.muted
                x: rwArea.containsMouse ? 2 : 0
                Behavior on x { NumberAnimation {
                    duration: Theme.fadeMs; easing.type: Easing.OutCubic } } } }
        Rectangle { visible: !rw.last; anchors.bottom: parent.bottom
            anchors.left: parent.left; anchors.leftMargin: 14
            anchors.right: parent.right; height: 1; color: Theme.separator }
        MouseArea { id: rwArea; anchors.fill: parent
            enabled: rw.kind === "nav" || rw.kind === "action"
            hoverEnabled: enabled
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: rw.navClicked(rw.label, rw.target) }
        Accessible.role: Accessible.ListItem; Accessible.name: rw.label
    }

    component T1Section: Column {
        id: sec
        property string title: ""
        property var rows: []
        property string ctx: ""
        signal navClicked(string title, string target)
        width: parent ? parent.width : 520; spacing: 6
        Text { visible: sec.title.length > 0
               text: sec.title.replace("{app}", sec.ctx)
               color: Theme.muted; font.family: Theme.font
               font.pixelSize: Theme.subhead; font.weight: Font.DemiBold
               leftPadding: 14 }
        Rectangle { width: parent.width; radius: 12; color: Theme.grouped
            border.color: Theme.separator; border.width: 1
            implicitHeight: secCol.implicitHeight
            Column { id: secCol; width: parent.width
                Repeater { model: sec.rows
                    delegate: T1Row { id: r
                        required property var modelData
                        required property int index
                        row: r.modelData; ctx: sec.ctx
                        last: r.index === sec.rows.length - 1
                        onNavClicked: (t, tg) => sec.navClicked(t, tg) } } } }
    }

    Column { id: col
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: 28; anchors.rightMargin: 28
        opacity: root.fade
        y: 10; spacing: 22; x: root.slide
        // Back row (subpages only)
        Row { visible: root.sub.length > 0; spacing: 10
            GlassButton { label: qsTr("‹ %1").arg(root.pane)
                          onClicked: root.goBack() }
            Text { text: root.subTitle; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.title3
                   font.weight: Font.DemiBold
                   anchors.verticalCenter: parent.verticalCenter } }
        // Hero card
        Rectangle { visible: root.sub.length === 0
            width: parent.width; radius: 12; color: Theme.grouped
            border.color: Theme.separator; border.width: 1
            implicitHeight: Math.max(76, heroText.implicitHeight + 28)
            PaneIcon { pane: root.pane; width: 38; height: 38; radius: 10
                anchors.left: parent.left; anchors.leftMargin: 14
                anchors.verticalCenter: parent.verticalCenter }
            Column { id: heroText
                anchors.left: parent.left; anchors.leftMargin: 64
                anchors.right: parent.right; anchors.rightMargin: 14
                anchors.verticalCenter: parent.verticalCenter; spacing: 2
                Text { text: root.pane; color: Theme.text
                       font.family: Theme.font; font.pixelSize: Theme.title3
                       font.weight: Font.DemiBold }
                Text { width: parent.width; wrapMode: Text.WordWrap
                       text: Backend.paneSubtitle(root.pane)
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.callout } } }

        // Trackpad preview
        Column { visible: root.pane === "Trackpad" && root.sub.length === 0
                 width: parent.width; spacing: 8
            Rectangle { width: 340; height: 210; radius: 16
                anchors.horizontalCenter: parent.horizontalCenter
                color: Theme.grouped; border.color: Theme.hairline
                border.width: 1
                Rectangle { anchors.centerIn: parent; width: 120; height: 80
                    radius: 12; color: "transparent"
                    border.color: Theme.separator; border.width: 1 }
                Text { anchors.bottom: parent.bottom; anchors.bottomMargin: 12
                       anchors.horizontalCenter: parent.horizontalCenter
                       text: qsTr("Gesture previews need the libinput backend")
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.subhead } } }
        // Printers empty state
        Column { visible: root.pane === "Printers & Scanners"
                          && root.sub.length === 0
                 width: parent.width; spacing: 8
            EmptyState { anchors.horizontalCenter: parent.horizontalCenter
                icon: "printer"; title: qsTr("No printers")
                detail: qsTr("Printers and scanners on your network appear here when the printing backend lands.") } }

        Repeater { model: root.sections
            delegate: T1Section { id: s
                required property var modelData
                title: s.modelData[0]; rows: s.modelData[1]
                ctx: root.subTitle
                onNavClicked: (t, tg) => root.goSub(t, tg) } }
        Text { width: parent.width; wrapMode: Text.WordWrap
            text: qsTr("Rows marked “backend pending” save your choice and take effect when that backend lands. Nothing here fakes a result.")
            color: Theme.muted; font.family: Theme.font
            font.pixelSize: Theme.subhead; leftPadding: 14 }
    }
}
