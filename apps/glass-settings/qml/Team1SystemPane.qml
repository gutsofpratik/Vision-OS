
import QtQuick
import QtQuick.Window
import QtQuick.Shapes
import GlassUI
import GlassSettings
// Team1 System: Sound, Focus, Screen Time, Lock Screen, Family, Users, Privacy, Security.
// Real here: background updates (weekly snapper+pacman system
// timer), administrator polkit rules, USB accessory default,
// per-app firewall ports, and local accounts (pkexec
// useradd/chpasswd, secret in a 0600 file, getent re-read).
// Also real: guest access to shared folders (Samba guest
// include, testparm re-read), Screen Time Downtime/Days/From/To/
// Block (user timers that notify and lock the session; password
// still unlocks), Content Restrictions + account/passcode
// switches (polkit deny rules, markers re-read) and Require
// password to unlock the disk (LUKS read, not a fake toggle).
// Also real: app source (pacman SigLevel), lockdown composite
// (USB default + stealth + Bluetooth discoverable), store
// content (Flatpak-install polkit deny; Age-appropriate refused
// honestly), daily screen limit (user timer counting non-idle
// minutes, notify/lock), login-window accessibility + device
// profiles/enrolment live reads, and privacy mediating-service
// states (systemctl).
// Also real: signed-software auto-allow (firewalld watcher for
// pacman-owned listeners), Screen Time passcode + lock (salted
// hash; gates downtime/restrictions/web-content writes), web
// content filter (family DNS on the active profile), usage
// summary (CPU time from /proc), LUKS key-slot status, and
// Family Add Member (the real local-account sheet).
// Also real: Ask to buy (polkit rule: PackageKit installs and
// pacman via pkexec demand administrator authentication) and
// Share crash reports (systemd-coredump Storage drop-in: dumps
// kept on this computer or discarded; nothing is uploaded).
// Also real: Communication Limits + Always Allowed (user
// timer freezing known communication apps with SIGSTOP at the
// chosen level, resuming what it froze; people inside an app
// cannot be told apart, the rows say so) and the child
// Screen Time / communication summaries (live reads of this
// account's settings; no per-child backend yet).
// Grouped inset mac grammar: hero card, floating grouped cards,
// 13px Inter, hairline separators, blue-ON toggles, pickers,
// subpages with interruptible slide. Real backend rows call only
// existing Backend invokables; everything else persists via
// Backend.prefGet/prefSet and is labelled backend-pending in its
// detail — no row fakes an effect.
Flickable {
    id: root
    property string pane: "Sound"
    property string sub: ""
    property int prefRev: 0
    property double _lastRefreshMs: 0 // bumped on prefSet so row values re-read
    property string subTitle: ""
    property var stack: []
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

readonly property var pages: {"Sound": [["Sound Effects", [["Alert sound", "Alert earcon the shell plays, applied live", "picker", "sound-alert-sound", ["Glass", "Chime", "None"], ""], ["Alert volume", "Alert earcon loudness, applied live", "slider", "sound-alert-volume", 0.7, ""], ["Play sound effects through", "Shell earcons play on this device · enforced by the shell", "picker", "sound-play-sound-effects-through", ["Selected sound output device", "Internal speakers"], ""], ["Play user interface sound effects", "Shell interface earcons on or off, applied live", "toggle", "sound-play-user-interface-sound-effects", true, ""], ["Play feedback when volume is changed", "Tick when the volume changes, applied live", "toggle", "sound-play-feedback-when-volume-is-changed", true, ""], ["Play sound on startup", "Play the startup earcon when the shell starts", "toggle", "sound-play-sound-on-startup", false, ""]]], ["Output", [["Output volume", "Live output level", "realSlider", "soundOut", "", ""], ["Mute output", "", "realToggle", "soundOutMute", "", ""]]], ["Input", [["Input volume", "Live microphone level", "realSlider", "soundIn", "", ""], ["Mute input", "", "realToggle", "soundInMute", "", ""], ["Input level meter", "Microphone peak, sampled while this page is open", "realInfo", "inputLevel", "", ""]]], ["More", [["Balance", "Left–right output balance, confirmed by the audio server", "realSlider", "soundBalance", "", ""], ["Spatial audio", "Virtual-surround sink for headphones (PipeWire module-virtual-surround-sink) · not head-tracked", "realToggle", "spatial", "", ""]]]], "Focus": [["Across Devices", [["Share across devices", "No paired devices — Focus applies to this computer only", "info", "", "", ""], ["Focus status", "Apps can read the shared Focus status while a mode is on", "realInfo", "focusStatus", "", ""]]]], "Screen Time": [["Usage", [["Usage graphs", "Top programs by CPU time since boot (from /proc) · no per-app screen-time history is recorded yet", "realInfo", "energyByApp", "", ""], ["Share across devices", "A weekly summary of your top programs is sent to your paired phone (KDE Connect) when it is reachable", "realToggle", "screenTimeShare", "", ""]]], ["Limits", [["Downtime…", "Time away from the screen", "nav", "", "", "st-downtime"], ["App Limits…", "Daily limits per app or category", "nav", "", "", "st-limits"], ["Communication Limits…", "Who can be contacted, and when", "nav", "", "", "st-comms"], ["Always Allowed…", "Apps available even during Downtime", "nav", "", "", "st-always"], ["Content & Privacy Restrictions…", "Store, web and feature restrictions", "nav", "", "", "st-restrictions"]]], ["Lock", [["Screen Time passcode", "4–8 digit code, stored only as a salted hash · gates Downtime, restrictions and web-content changes in Settings", "action", "", "", "sheet:screen-time-passcode"], ["Lock Screen Time settings", "While locked, Downtime, Content & Privacy Restrictions and web-content changes need the passcode · set a passcode first", "realToggle", "screenTimeLock", "", ""]]]], "Lock Screen": [["Display", [["Screen Saver…", "Saver style and clock", "nav", "", "", "screensaver2"], ["Start screen saver when inactive", "KDE screen locker (kscreenlockerrc) · Never disables automatic locking", "realPicker", "screenSaverIdle", ["Never", "5 minutes", "10 minutes", "20 minutes"], ""], ["Turn display off on battery when inactive", "PowerDevil display timeout on battery (powerdevilrc)", "realPicker", "displayOffBattery", ["Never", "5 minutes", "10 minutes", "20 minutes"], ""], ["Turn display off on power adapter when inactive", "PowerDevil display timeout on power adapter (powerdevilrc)", "realPicker", "displayOffAc", ["Never", "10 minutes", "20 minutes", "60 minutes"], ""]]], ["Password", [["Require password after screen saver begins or display is turned off", "Grace period before the locker asks for your password (kscreenlockerrc)", "realPicker", "requirePasswordAfter", ["Immediately", "5 seconds", "1 minute", "5 minutes", "Never"], ""], ["Show password hints", "Show your saved hint after a failed attempt", "toggle", "lock-screen-show-password-hints", false, ""], ["Show a message when locked", "Show the lock message under the clock, applied live", "toggle", "lock-screen-show-a-message-when-locked", false, ""], ["Lock message", "Text shown on the Lock Screen · empty shows the default notice", "text", "lock-screen-lock-message", "", ""]]], ["Login Window", [["Show user name and photo", "What the lock screen shows above the password field, applied live", "picker", "lock-screen-show-user-name-and-photo", ["Name and photo", "Name only", "Hidden"], ""], ["Show the Sleep, Restart and Shut Down buttons", "Power actions in the lock screen corner menu", "toggle", "lock-screen-show-the-sleep-restart-and-shut-down-buttons", true, ""], ["Show password hints at login", "Password hint on the lock screen after a failed attempt, applied live by the shell", "toggle", "lock-screen-show-password-hints-at-login", false, ""], ["Fast user switching menu", "User menu at the right of the menu bar · click for lock, sleep and shut down, applied live", "picker", "lock-screen-fast-user-switching-menu", ["Icon", "Full name", "Account name", "Off"], ""], ["Show fast user switching menu", "Show the user menu in the menu bar, applied live", "toggle", "lock-screen-show-fast-user-switching-menu", true, ""], ["Accessibility Options…", "Stock SDDM greeter has no accessibility menu · screen-reader state is read from this computer", "realInfo", "loginAccessibility", "", ""], ["Clock appearance", "Glass, bold or thin lock clock, applied live", "picker", "lock-screen-clock-appearance", ["Glass", "Bold", "Thin"], ""]]]], "Family": [["Family", [["No family members yet", "Invite people to share purchases, location and Screen Time", "info", "", "", ""], ["Add Member…", "Creates a local account on this computer (administrator approval may be asked) · purchase and location sharing have no account backend yet", "action", "", "", "sheet:add-user"], ["Purchase sharing", "Other accounts on this computer can read your app library in Store · Vision apps are free, no payment account · no cloud family service", "realToggle", "familyPurchaseSharing", false, ""], ["Location sharing", "Other accounts on this computer can read your location (GeoClue, updated every 15 minutes) · no cloud family service", "realToggle", "familyLocationSharing", false, ""], ["Subscription sharing", "Other accounts on this computer can read the app sources (Flatpak remotes) you follow, in Store · no paid subscription service", "realToggle", "familySubscriptionSharing", false, ""]]], ["Children", [["Child Account Controls…", "Screen Time, communication limits and ask-to-buy", "nav", "", "", "family-child"], ["Ask to buy", "Installing software asks for administrator approval (polkit rule) · no store purchase service exists", "realToggle", "askToBuy", "", ""]]]], "Users": [["Current User", [["Signed in as", "", "realInfo", "user", "", ""], ["Home folder", "", "realInfo", "home", "", ""], ["Change Password…", "Administrator approval may be asked", "action", "", "", "sheet:change-password"], ["Administrator", "wheel/sudo group membership · changing it needs an administrator", "realInfo", "adminStatus", "", ""]]], ["Other Users", [["Accounts on this computer", "Human accounts reported by the system", "realInfo", "userCount", "", ""], ["Add User…", "Name, account name and password · administrator approval may be asked", "action", "", "", "sheet:add-user"], ["Guest user", "Anyone at the keyboard can sign in as Guest with no password · Guest files stay until this is turned off, which deletes the account and its files · administrator approval may be asked", "realToggle", "guestUser", "", ""], ["Allow guests to connect to shared folders", "Samba guest access (map to guest = Bad User) only to folders shared for guests, never every share · for new connections · needs file sharing on · administrator approval may be asked", "realToggle", "guestSharedFolders", "", ""]]], ["Login Options", [["Automatic login", "SDDM signs this user in at startup · administrator approval may be asked · applies at the next sign-in screen", "realPicker", "autoLogin", ["Off", "Current user"], ""], ["Display login window as", "Lock screen shows your photo and name, or asks for name and password · applied live by the shell", "picker", "users-display-login-window-as", ["List of users", "Name and password"], ""], ["Show password hints", "Password hint on the lock screen after a failed attempt, applied live by the shell", "toggle", "users-show-password-hints", false, ""], ["Show fast user switching menu as", "User menu at the right of the menu bar, applied live", "picker", "users-show-fast-user-switching-menu-as", ["Icon", "Full name", "Account name", "Off"], ""], ["Show the Sleep, Restart and Shut Down buttons", "Power buttons on the lock screen, applied live by the shell", "toggle", "users-show-the-sleep-restart-and-shut-down-buttons", true, ""]]]], "Privacy": [["Privacy", [["App permissions", "Choose a capability — every capability gets the identical page", "info", "", "", ""], ["Location Services", "Which apps may use your location", "nav", "", "", "privacy-cap"], ["Contacts", "", "nav", "", "", "privacy-cap"], ["Calendars", "", "nav", "", "", "privacy-cap"], ["Reminders", "", "nav", "", "", "privacy-cap"], ["Photos", "", "nav", "", "", "privacy-cap"], ["Bluetooth", "", "nav", "", "", "privacy-cap"], ["Microphone", "", "nav", "", "", "privacy-cap"], ["Camera", "", "nav", "", "", "privacy-cap"], ["Home", "", "nav", "", "", "privacy-cap"], ["Media & Music", "", "nav", "", "", "privacy-cap"], ["Files and Folders", "", "nav", "", "", "privacy-cap"], ["Full Disk Access", "", "nav", "", "", "privacy-cap"], ["Screen & System Audio Recording", "", "nav", "", "", "privacy-cap"], ["Accessibility (control)", "", "nav", "", "", "privacy-cap"], ["Input Monitoring", "", "nav", "", "", "privacy-cap"], ["Automation", "", "nav", "", "", "privacy-cap"], ["App Management", "", "nav", "", "", "privacy-cap"], ["Developer Tools", "", "nav", "", "", "privacy-cap"], ["Focus", "", "nav", "", "", "privacy-cap"], ["Passkeys", "", "nav", "", "", "privacy-cap"], ["Local Network", "", "nav", "", "", "privacy-cap"], ["Clipboard", "", "nav", "", "", "privacy-cap"]]], ["Analytics & Advertising", [["Share analytics", "Opt-in recorded in the shared privacy store · no telemetry sender ships yet", "sharedToggle", "privacy-share-analytics", false, ""], ["Share crash reports", "On keeps crash dumps on this computer (systemd-coredump), off discards them · nothing is uploaded, no sender ships · administrator approval may be asked", "realToggle", "crashReports", "", ""], ["System log storage", "Persistent keeps the system journal across restarts, Volatile keeps it in memory only, Automatic lets systemd decide · journald restarts to apply · administrator approval may be asked", "realPicker", "journalStorage", ["Automatic", "Persistent", "Volatile"], ""], ["Personalised advertising", "Off means no ad personalisation anywhere in Vision", "sharedToggle", "privacy-personalised-advertising", false, ""], ["Sensitive content warning", "Shared privacy preference for Vision apps", "sharedToggle", "privacy-sensitive-content-warning", true, ""]]]], "Security": [["Firewall", [["Firewall", "Current firewall state", "realInfo", "firewall", "", ""], ["Firewall Options…", "Block all, stealth mode and per-app rules", "nav", "", "", "firewall"], ["Automatically allow signed software", "A watcher checks every 2 minutes and opens firewalld ports for listening software installed from system packages (pacman ownership is the signature here) · ports it opened close again when the app stops · administrator approval may be asked", "realToggle", "signedAutoAllow", "", ""]]], ["Disk Encryption", [["Encryption (LUKS)", "Root volume encryption, read from the mount table", "realInfo", "diskEncryption", "", ""], ["Secure Boot", "Firmware Secure Boot state, read from EFI variables", "realInfo", "secureBoot", "", ""], ["Recovery key", "LUKS key slots on the encrypted volume, read with cryptsetup · each slot is a passphrase that unlocks the disk", "realInfo", "luksRecovery", "", ""], ["Require password to unlock the disk", "Read from the root mount/crypttab · changing it means re-encrypting or adding a keyfile, not a toggle", "realInfo", "diskPassword", "", ""]]], ["Protection", [["Allow applications from", "Package signature checking (pacman SigLevel) · Store only trusts only official keys, Anywhere allows unsigned packages · a repository's own SigLevel overrides this choice: while the Vision repo is unsigned, its [visionos] SigLevel = Optional exempts Vision packages from signature checking, and the current value names any such exemption · does not gate running downloaded apps · administrator approval may be asked", "realPicker", "appSource", ["Store & known developers", "Store only", "Anywhere"], ""], ["Allow accessories to connect", "New Deny is kept across restarts (udev rule) · USB devices are authorised automatically, or held unauthorised · already-connected devices are untouched · kept across restarts · administrator approval may be asked", "realPicker", "usbAccessories", ["Allow", "Deny"], ""], ["Lockdown mode", "New USB accessories held unauthorised, ping probes ignored and Bluetooth discoverable turned off · turning it off restores USB Allow and ping replies (discoverable stays off) · administrator approval may be asked", "realToggle", "lockdown", "", ""], ["Background security updates", "Weekly system timer: snapshot first, then a full pacman update (Arch has no security-only channel) · administrator approval may be asked to enable", "realToggle", "backgroundUpdates", "", ""], ["Find this device", "Off — no account, nothing leaves this computer", "info", "", "", ""], ["Require administrator password for system-wide preferences", "Polkit rule requiring administrator authentication for network, login, time, hostname, locale and disk actions · off restores system defaults", "realToggle", "adminPrefs", "", ""], ["Log out automatically after inactivity", "logind idle action · administrator approval may be asked", "realPicker", "idleLogout", ["Never", "30 minutes", "1 hour"], ""], ["Require password for software updates", "Polkit rule requiring administrator authentication when pacman runs via pkexec · off restores the system default, which may still ask", "realToggle", "adminUpdates", "", ""], ["Device Management…", "Profiles installed by an organisation", "nav", "", "", "profiles2"]]]]}
readonly property var subpages: {"focus-mode": [["{app}", [["Turn on automatically", "Turns on at the schedule below · enforced by the shell", "focusToggle", "scheduleEnabled", false, ""], ["Schedule days", "Days the schedule runs · enforced by the shell", "focusPicker", "scheduleDays", ["everyday", "weekdays", "weekends"], ""], ["Schedule starts", "Time this Focus turns on · enforced by the shell", "focusPicker", "scheduleStart", ["20:00", "21:00", "22:00", "23:00", "00:00"], ""], ["Schedule ends", "Time this Focus turns off · enforced by the shell", "focusPicker", "scheduleEnd", ["05:00", "06:00", "07:00", "08:00", "09:00"], ""], ["Allowed people", "Edit the list below — notifications naming these people break through this Focus · enforced by the shell", "info", "", "", ""], ["Allowed apps", "Edit the list below — those apps break through this Focus", "info", "", "", ""], ["Time sensitive notifications", "Allow urgent notifications to break through · enforced by the shell", "focusToggle", "timeSensitive", true, ""], ["Share Focus status", "Apps that read the shared store can see this Focus is on · enforced by the shell", "focusToggle", "shareStatus", true, ""], ["Dim Lock Screen", "Extra dimming on the Lock Screen while this Focus is on · enforced by the shell", "focusToggle", "dimLockScreen", false, ""], ["Hide notification badges", "Hides the menu-bar notification count while this Focus is on · enforced by the shell", "focusToggle", "hideBadges", false, ""], ["Focus filters", "Edit the list below — these apps are held while this Focus is on, even when time-sensitive · enforced by the shell", "info", "", "", ""]]]], "st-downtime": [["Downtime", [["Downtime", "At the start time a notification posts and, with Block on, the session locks (your password still unlocks the session; the Screen Time passcode gates changing these settings)", "realToggle", "downtime", "", ""], ["Days", "Days the downtime timer runs (systemd user timer)", "realPicker", "downtimeDays", ["Every day", "Weekdays", "Weekends"], ""], ["From", "Downtime start time", "realPicker", "downtimeFrom", ["18:00", "19:00", "20:00", "21:00", "22:00", "23:00", "00:00"], ""], ["To", "Downtime end time · a notification posts then", "realPicker", "downtimeTo", ["05:00", "06:00", "07:00", "08:00", "09:00"], ""], ["Block at Downtime", "Lock the session at downtime start · off only notifies", "realToggle", "downtimeBlock", "", ""]]]], "st-limits": [["App Limits", [["Usage today", "Active time counted each minute while you are not idle (loginctl IdleHint) · total screen time, not per-app — no per-app foreground meter exists", "realInfo", "appLimitUsage", "", ""], ["Daily screen limit", "A user timer counts active minutes and notifies you at the limit · resets at midnight", "realPicker", "appLimit", ["Off", "2 hours", "4 hours", "6 hours", "8 hours"], ""], ["Block at end of limit", "Lock the session at the limit, and again within a minute of unlocking until midnight · your password still unlocks", "realToggle", "appLimitBlock", "", ""]]]], "st-comms": [["Communication Limits", [["Communication limits", "Freezes known communication apps that are not exempt at the level below (user timer, every minute; resumed when allowed again) · it cannot tell people apart inside an app — Contacts Only and Specific Contacts exempt apps, listed below and in Always Allowed", "realToggle", "commLimits", "", ""], ["During Screen Time", "Outside Downtime · Contacts Only exempts Always Allowed apps, Specific Contacts also exempts the specific apps below", "realPicker", "commScreen", ["Everyone", "Contacts Only", "Specific Contacts"], ""], ["During Downtime", "Inside the Downtime window · No One freezes even Always Allowed communication apps", "realPicker", "commDowntime", ["Specific Contacts", "Contacts Only", "No One"], ""]]]], "st-always": [["Always Allowed", [["Always Allowed apps", "Exempt from Communication Limits, except No One during Downtime · Downtime Block still locks the whole session · edit the process names below", "realInfo", "alwaysAllowedApps", "", ""]]]], "st-restrictions": [["Content & Privacy Restrictions", [["Restrictions", "Enforces the two switches below through a polkit rule · administrator approval may be asked", "realToggle", "restrictions", "", ""], ["Allowed store content", "None denies Flatpak installs through polkit · Age-appropriate has no age-rating enforcement in Flatpak/pacman here and is refused · pacman in a terminal is not gated · administrator approval may be asked", "realPicker", "storeContent", ["All", "Age-appropriate", "None"], ""], ["Web content", "Limit adult websites sets family-filter DNS (1.1.1.3) on the joined network · Allowed websites only needs an allowlist proxy and says so", "realPicker", "webContent", ["Unrestricted", "Limit adult websites", "Allowed websites only"], ""], ["Allow account changes", "Off (with Restrictions on) denies account administration in polkit (org.freedesktop.accounts.user-administration)", "realToggle", "restrictAccount", "", ""], ["Allow passcode changes", "Off (with Restrictions on) denies password changes in polkit · terminal passwd bypasses polkit", "realToggle", "restrictPasscode", "", ""]]]], "screensaver2": [["Screen Saver", [["Style", "Lock-screen saver style · enforced by the shell", "picker", "screensaver2-style", ["Photos", "Glass Drift", "Aerials", "Clock"], ""], ["Show clock on screen saver", "Date and time on the Lock Screen · enforced by the shell", "toggle", "screensaver2-show-clock-on-screen-saver", true, ""]]]], "family-child": [["Child Controls", [["Screen Time", "This account's Downtime and daily limit · child accounts have no separate Screen Time backend yet", "realInfo", "childScreenTime", "", ""], ["Communication limits", "This account's communication limits · child accounts have no separate backend yet", "realInfo", "childCommLimits", "", ""], ["Ask to buy", "Approve installs before they complete · administrator approval is asked (polkit rule)", "realToggle", "askToBuy", "", ""], ["Location sharing", "Other accounts on this computer can read this location (GeoClue, updated every 15 minutes) · no cloud family service", "realToggle", "familyLocationSharing", false, ""]]]], "privacy-cap": [["{app}", [["Allow apps to request {app}", "Master switch for this capability", "privacyMaster", "privacy-cap-allow-apps-to-request-app-{app}", true, ""], ["Per-app choices", "Allow / Ask / Deny choices are listed above when apps have requested access · while the master switch is off every app shows Deny (blocked) and its saved choice returns when the switch goes back on", "info", "", "", ""], ["System services", "Service that mediates this capability on Vision, read with systemctl", "realInfo", "privacyServices", "", ""]]]], "profiles2": [["Device Management", [["Profiles", "Profile files in /etc/vision/profiles, read live", "realInfo", "deviceProfiles", "", ""], ["Enrolment status", "Whether an organisation manages this computer", "realInfo", "enrolmentStatus", "", ""]]]], "firewall": [["Firewall", [["Status", "Current firewall state", "realInfo", "firewall", "", ""], ["Block all incoming connections", "Default-deny incoming via ufw · administrator approval may be asked", "realToggle", "firewallBlockAll", "", ""], ["Stealth mode", "Do not respond to ping probes, IPv4 or IPv6 (echo-ignore sysctls, persisted) · administrator approval may be asked", "realToggle", "stealth", "", ""], ["Automatically allow signed software", "A watcher checks every 2 minutes and opens firewalld ports for listening software installed from system packages (pacman ownership is the signature here) · ports it opened close again when the app stops · administrator approval may be asked", "realToggle", "signedAutoAllow", "", ""], ["Per-app Rules…", "Allow or block incoming connections per app", "nav", "", "", "fw-apps"]]]], "fw-apps": [["Per-app Rules", [["Listening apps", "Listed below — Allow opens that app's port in the firewalld default zone, Block closes it", "info", "", "", ""]]]]}
    readonly property var sections: root.sub.length > 0
        ? (root.subpages[root.sub] || []) : (root.pages[root.pane] || [])
    property real slide: 0
    property real fade: 1
    Behavior on slide { id: slideBehavior
        NumberAnimation { duration: Theme.paneMs
                          easing.type: Easing.OutCubic } }
    Behavior on fade { id: fadeBehavior
        NumberAnimation { duration: Theme.fadeMs
                          easing.type: Easing.OutCubic } }
    // Sheets are opened by the owning pane file (only where macOS
    // grammar calls for one); goSub routes "sheet:<id>" targets here.
    signal sheetRequested(string id, string title)
    // Enter offset is painted for one frame, then settles; setting
    // slide/fade and resetting them in the same tick (the old code)
    // retargeted the Behaviors from their start values, so pane and
    // subpage changes were hard cuts. Reduce Motion: no travel,
    // opacity only (Theme.fadeMs is already the 100 ms RM fade).
    function enterFrom(dir, travel) {
        // Behaviors off for the offset assignment itself, or they
        // animate from the settled value and there is no offset
        // frame to settle from.
        slideBehavior.enabled = false; fadeBehavior.enabled = false
        root.slide = Theme.reduceMotion ? 0 : dir * travel
        root.fade = 0.35
        slideBehavior.enabled = true; fadeBehavior.enabled = true
        Qt.callLater(function() { root.slide = 0; root.fade = 1 })
    }
    function goSub(title, target) {
        if (target.indexOf("sheet:") === 0) {
            root.sheetRequested(target.slice(6), title); return }
        root.stack = root.stack.concat([{ sub: root.sub, title: root.subTitle }])
        root.subTitle = title; root.sub = target
        root.contentY = 0
        root.enterFrom(1, Theme.subpageTravel)
    }
    function resetSub() {
        root.stack = []; root.sub = ""; root.subTitle = ""
        root.contentY = 0; root.refreshReal() }
    function goBack() {
        // Empty stack with a sub open = deep link / openSub entry
        // (Software Update): pop to the pane root, never strand.
        if (root.stack.length === 0) {
            if (root.sub.length > 0) root.resetSub()
            return }
        var prev = root.stack[root.stack.length - 1]
        root.stack = root.stack.slice(0, -1)
        root.sub = prev.sub; root.subTitle = prev.title
        root.contentY = 0
        root.enterFrom(-1, Theme.subpageTravel)
    }
    onPaneChanged: { root.sub = ""; root.subTitle = ""; root.stack = []
                     root.contentY = 0
                     root.enterFrom(1, Theme.paneTravel)
                     root.refreshReal() }
    onVisibleChanged: if (visible) root.refreshReal()
    Component.onCompleted: {
        if (Backend.initialSub.length > 0
                && root.subpages[Backend.initialSub]) {
            root.sub = Backend.initialSub
            root.subTitle = Backend.initialSubTitle.length > 0
                ? Backend.initialSubTitle : Backend.initialSub }
        root.refreshReal() }
    onSheetRequested: (id, title) => {
        if (id === "add-user") addUserSheet.open()
        else if (id === "change-password") changePwSheet.open()
        else if (id === "screen-time-passcode") {
            passcodeSheet.mode = "set"
            passcodeSheet.unlockThenDisable = false
            passcodeSheet.open() } }
    // Lock toggle turned off while locked: prove the passcode
    // in the sheet, then the lock actually comes off.
    function requestScreenTimeUnlock() {
        passcodeSheet.mode = "unlock"
        passcodeSheet.unlockThenDisable = true
        passcodeSheet.open() }
    Timer { interval: 400; running: Backend.initialSheet.length > 0
        onTriggered: root.sheetRequested(Backend.initialSheet, "") }
    // Input meter: sample only while the Sound page is on screen.
    Timer { interval: 1500
        running: root.visible && root.pane === "Sound"
                 && root.sub.length === 0
        onTriggered: Backend.sampleInputLevel() }
    function focusId(name) {
        var modes = Backend.focusModes
        for (var i = 0; i < modes.length; i++)
            if (modes[i].name === name) return modes[i].id
        return "dnd" }
    // Focus Allowed people / Focus filters lists live in the
    // shared focus/<mode>/* store the shell notification server
    // reads (allowedPeople / filteredApps, QStringList).
    function focusListText(key) {
        var rev = root.prefRev
        var v = Backend.sharedGet(
            "focus/" + root.focusId(root.subTitle) + "/" + key, [])
        return Array.from(v || []).join(", ") }
    function saveFocusList(key, text) {
        var seen = {}, clean = ""
        var parts = String(text).split(",")
        for (var i = 0; i < parts.length; i++) {
            var s = parts[i].trim().substring(0, 80)
            if (s.length > 0 && !seen[s.toLowerCase()]) {
                seen[s.toLowerCase()] = true
                clean += (clean.length > 0 ? "\n" : "") + s } }
        Backend.sharedSet(
            "focus/" + root.focusId(root.subTitle) + "/" + key,
            clean.length > 0 ? clean.split("\n") : [])
        root.prefRev++ }
    // [table, object] for portal-mediated capabilities, [] when the
    // portal permission store does not mediate the capability.
    // The mapping lives in the backend (setPrivacyMaster enforces
    // against the same table) so the two can never drift.
    function commAppsText() {
        var m = Backend.commLimits
        var list = m[root.sub === "st-always"
                     ? "alwaysAllowed" : "specificApps"] || []
        return Array.from(list).join(", ") }
    function privacyTable(ctx) { return Backend.privacyTableFor(ctx) }
    function privacyMaster(ctx) {
        var m = Backend.privacyMasters[ctx]
        return m !== undefined ? m : { on: true, mediated: false } }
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
            if (!root._firstPaintDone && root.visible
                    && root.contentHeight > 200) {
                root._firstPaintDone = true
                root.refreshReal() } } }
    function refreshReal() {
        if (!root.visible) return
        if (!root._firstPaintDone && root.contentHeight <= 200)
            return
        if (!root._firstPaintDone) return
        // onPaneChanged + onVisibleChanged both fire on a
        // cross-group select; without this guard every select
        // spawned the backend refresh set twice (Dec 20 2026
        // select lag). One refresh per 120 ms is plenty: the
        // pane/sub it reads cannot legitimately change faster.
        var nowMs = Date.now()
        if (nowMs - root._lastRefreshMs < 120) return
        root._lastRefreshMs = nowMs
        if (root.pane === "Wi-Fi") Backend.refreshWifi(false)
        else if (root.pane === "Bluetooth") Backend.refreshBluetooth()
        else if (root.pane === "Sound") {
            Backend.refreshSound(); Backend.sampleInputLevel() }
        else if (root.pane === "Users") Backend.refreshUsers()
        else if (root.pane === "Focus") Backend.refreshFocus()
        else if (root.pane === "Privacy") {
            Backend.refreshPrivacy()
            Backend.refreshSecurityExtras() }
        else if (root.pane === "Displays") Backend.refreshDisplay()
        else if (root.pane === "Lock Screen"
                 || root.pane === "Security"
                 || root.pane === "Users") Backend.refreshWired()
        if (root.sub === "firewall") {
            Backend.refreshFirewall(); PersonalInput.refresh() }
        if (root.sub === "fw-apps") Backend.refreshFirewallApps()
        if (root.pane === "Security"
                || root.pane === "Screen Time"
                || root.pane === "Lock Screen"
                || root.pane === "Users") {
            PersonalInput.refresh(); Backend.refreshSecurityExtras() }
        if (root.pane === "Security") Backend.refreshFirewall()
        // Web-content filter derives from the active profile's
        // manual DNS; usage summary rides security extras.
        if (root.pane === "Screen Time") Backend.refreshNetwork()
        if (root.pane === "Family") {
            Backend.refreshUsers()
            Backend.refreshSecurityExtras() }
    }

    // macOS Settings popup: plain label + circular double-chevron badge (video f-1145); click opens a real
    // popover menu (GlassContextMenu: checkmark on the current
    // value, hover, Up/Down/Home/End, type-select, Esc/click-away
    // dismiss). It never cycles values on click.
    component Picker: Rectangle {
        id: pk
        property var options: []
        property string value: ""
        // Row-label context for AT: the value alone ("On",
        // "100%") does not say which setting this is.
        property string label: ""
        // Why this picker is disabled (blocked/busy), spoken
        // by AT instead of presenting a live combo box.
        property string disabledReason: ""
        // No options / disabled = nothing to pick: read as
        // disabled, not as a live capsule that
        // swallows clicks and Tab stops (batch1032 F10).
        readonly property bool _usable: pk.enabled
                                        && pk.options.length > 0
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
               color: pk._usable ? Theme.text : Theme.disabledText
               font.family: Theme.font; font.pixelSize: Theme.fontSize }
        Rectangle { id: pkChev
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 22; height: 22; radius: 11
                    color: !(pk._usable) ? Theme.disabledCapsule
                         : pkArea.pressed ? Theme.selection
                         : pkArea.containsMouse || pk.activeFocus
                           ? Theme.capsuleHover : Theme.capsule
                    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                    GlassIcon { anchors.horizontalCenter: parent.horizontalCenter
                                y: 3; name: "chevron-up"; width: 9; height: 9
                                color: pk._usable ? Theme.muted
                                                  : Theme.disabledText }
                    GlassIcon { anchors.horizontalCenter: parent.horizontalCenter
                                y: 10; name: "chevron-down"; width: 9; height: 9
                                color: pk._usable ? Theme.muted
                                                  : Theme.disabledText } }
        function openMenu() {
            if (!pk._usable) return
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
        MouseArea { id: pkArea; anchors.fill: parent
                    hoverEnabled: pk._usable
                    enabled: pk._usable
                    cursorShape: Qt.ArrowCursor
                    onClicked: pk.openMenu() }
        activeFocusOnTab: pk._usable
        Keys.onSpacePressed: (event) => { if (!event.isAutoRepeat) pk.openMenu() }
        Keys.onReturnPressed: (event) => { if (!event.isAutoRepeat) pk.openMenu() }
        Keys.onEnterPressed: (event) => { if (!event.isAutoRepeat) pk.openMenu() }
        scale: pkArea.pressed && !Theme.reduceMotion
               ? Theme.pressScale : 1
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.pressMs
            easing.type: Easing.OutCubic } }
        Keys.onDownPressed: if (pk._usable)
            pk.picked(pk.options[
                (pk.options.indexOf(pk.value) + 1) % pk.options.length])
        Keys.onUpPressed: if (pk._usable)
            pk.picked(pk.options[
                (pk.options.indexOf(pk.value) - 1 + pk.options.length)
                % pk.options.length])
        Accessible.role: Accessible.ComboBox
        Accessible.name: (pk.label.length > 0
            ? qsTr("%1, %2").arg(pk.label).arg(pk.value) : pk.value)
            + (!pk.enabled && pk.disabledReason.length > 0
               ? ", " + pk.disabledReason : "")
        Accessible.onPressAction: pk.openMenu()
    }

    component T1Row: Item {
        id: rw
        property var row: []
        property bool last: false
        property string ctx: ""
        signal navClicked(string title, string target)
        readonly property string label: (rw.row[0] || "").split("{app}").join(rw.ctx)
        readonly property string detail: rw.kind === "privacyMaster"
            ? (root.privacyMaster(rw.ctx).mediated
               ? (root.privacyMaster(rw.ctx).on
                  ? qsTr("On — per-app Allow / Ask / Deny choices above apply in the portal permission ledger")
                  : qsTr("Off — every recorded app is denied in the portal permission ledger; saved per-app choices return when you turn this back on"))
               : qsTr("Not portal-mediated on Vision — this choice is saved to shared settings, but there is no per-app ledger to enforce yet"))
            : (rw.row[1] || "").split("{app}").join(rw.ctx)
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
        // Rows the shell consumes live in the shared store
        // (customize/<key>); the rest stay Settings-local. A few
        // Users rows duplicate Lock Screen rows the shell already
        // renders (LockScreen.qml), so they write those keys.
        readonly property string sharedKey:
            rw.key === "users-show-password-hints"
                || rw.key === "lock-screen-show-password-hints-at-login"
                ? "lock-screen-show-password-hints"
            : rw.key === "users-show-the-sleep-restart-and-shut-down-buttons"
                ? "lock-screen-show-the-sleep-restart-and-shut-down-buttons"
            : rw.key === "screensaver2-style" ? "screensaver-style"
            : rw.key === "screensaver2-show-clock-on-screen-saver"
                ? "screensaver-show-clock-on-screen-saver"
            : rw.key === "users-show-fast-user-switching-menu-as"
                ? "lock-screen-fast-user-switching-menu"
            : rw.key === "family-child-ask-to-buy"
                ? "family-ask-to-buy"
            : rw.key === "family-child-location-sharing"
                ? "family-location-sharing"
            : rw.shared ? rw.key : ""
        // Prefix families live in the shared customize/* store so
        // the shell/apps can enforce them without a Settings-local
        // copy; rows with no consumer yet keep their honest
        // "backend pending" detail. Sound/lock keys above the
        // prefixes are the ones the shell already renders/plays.
        readonly property bool shared: rw.hasSharedPrefix([
            "sound-", "screen-time-", "st-", "family-", "users-",
            "security-", "firewall-", "lock-screen-", "privacy-cap-",
            "screensaver-",
            ])
                function hasSharedPrefix(prefixes) {
            for (var i = 0; i < prefixes.length; ++i)
                if (rw.key.indexOf(prefixes[i]) === 0) return true
            return false
        }
        function getPref(fallback) {
            if (rw.sharedKey.length > 0) {
                var v = Backend.sharedGet("customize/" + rw.sharedKey,
                                          null)
                return v === null || v === undefined
                    ? Backend.prefGet("glass-settings-team1", rw.key,
                                      fallback) : v
            }
            return Backend.prefGet("glass-settings-team1", rw.key,
                                   fallback)
        }
        function setPref(value) {
            if (rw.sharedKey.length > 0)
                Backend.sharedSet("customize/" + rw.sharedKey, value)
            else Backend.prefSet("glass-settings-team1", rw.key, value)
            root.prefRev++
        }
        function adminOn(key) {
            var m = Backend.adminChecks; return m[key] === true }
        function downtimeVal(key) {
            var m = Backend.downtimeSettings; return m[key] }
        function appLimitVal(key) {
            var m = Backend.appLimit; return m[key] }
        function commVal(key) {
            var m = Backend.commLimits; return m[key] }
        function restrictionVal(key) {
            var m = Backend.restrictions; return m[key] === true }
        function realValue(k) {
            if (k === "firewall") return Backend.firewallStatus
            if (k === "inputLevel") return Backend.inputLevel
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
            if (k === "userCount")
                return Backend.usersBusy ? qsTr("Reading…")
                    : Backend.userAccounts.length === 1
                      ? qsTr("1 account")
                      : qsTr("%1 accounts").arg(
                            Backend.userAccounts.length)
            if (k === "adminStatus")
                return Backend.currentUserInfo.admin
                    ? qsTr("Administrator") : qsTr("Standard")
            if (k === "energyByApp") return Backend.energyByApp
            if (k === "luksRecovery") return Backend.luksRecovery
            if (k === "appLimitUsage")
                return rw.appLimitVal("usageToday")
            if (k === "alwaysAllowedApps") {
                var aa = rw.commVal("alwaysAllowed") || []
                return aa.length > 0 ? aa.join(", ")
                                     : qsTr("None listed") }
            if (k === "childScreenTime") {
                var dt = Backend.downtimeSettings
                var al = Backend.appLimit
                return (dt.on ? qsTr("Downtime %1–%2")
                                    .arg(dt.from).arg(dt.to)
                              : qsTr("Downtime off"))
                    + " · "
                    + (al.limit && al.limit !== "Off"
                       ? qsTr("limit %1").arg(al.limit)
                       : qsTr("no daily limit")) }
            if (k === "childCommLimits") {
                var cl = Backend.commLimits
                return cl.on
                    ? qsTr("Downtime: %1 · otherwise %2")
                          .arg(cl.duringDowntime)
                          .arg(cl.duringScreenTime)
                    : qsTr("Off") }
            if (k === "loginAccessibility")
                return Backend.loginAccessibility
            if (k === "deviceProfiles")
                return Backend.deviceProfiles
            if (k === "enrolmentStatus")
                return Backend.enrolmentStatus
            if (k === "privacyServices")
                return Backend.privacySystemServices[rw.ctx]
                    || qsTr("Reading…")
            if (k === "diskEncryption") return Backend.diskEncryption
            if (k === "diskPassword")
                return Backend.diskPasswordRequired
            if (k === "secureBoot") return Backend.secureBoot
            if (k === "focusStatus")
                return Backend.focusActiveMode.length > 0
                    ? qsTr("On — %1").arg(Backend.focusActiveMode)
                    : qsTr("Off")
            if (k === "privacyCount") {
                var tbl = root.privacyTable(rw.ctx)
                if (tbl.length === 0) return qsTr("Not portal-mediated")
                var n = 0
                for (var i = 0; i < Backend.privacyPermissions.length; i++) {
                    var e = Backend.privacyPermissions[i]
                    if (e.table === tbl[0] && e.object === tbl[1]) n++ }
                return Backend.privacyBusy ? qsTr("Reading…")
                    : n === 1 ? qsTr("1 app recorded")
                              : qsTr("%1 apps recorded").arg(n) }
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
                   lineHeight: Theme.lineHeightBody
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
            Loader { active: rw.kind === "privacyMaster"
                     sourceComponent: Component {
            GlassToggle { visible: rw.kind === "privacyMaster"
                label: rw.label
                on: rw.kind === "privacyMaster"
                    ? root.privacyMaster(rw.ctx).on : true
                enabled: !Backend.privacyBusy
                onToggled: v => { Backend.setPrivacyMaster(rw.ctx, v)
                                  root.prefRev++ } }
                     } }
            Loader { active: rw.kind === "realToggle"
                     sourceComponent: Component {
            GlassToggle { visible: rw.kind === "realToggle"
                label: rw.label
                on: rw.key === "wifi" ? Backend.wifiEnabled
                  : rw.key === "bt" ? Backend.bluetoothPowered
                  : rw.key === "btdisc" ? Backend.bluetoothDiscoverable
                  : rw.key === "soundOutMute" ? Backend.outputMuted
                  : rw.key === "spatial" ? Backend.spatialAudio
                  : rw.key === "stealth" ? Backend.stealthEnabled
                  : rw.key === "firewallBlockAll"
                      ? Backend.blockAllEnabled
                  : rw.key === "screenTimeShare"
                      ? PersonalInput.screenTimeShare
                  : rw.key === "familyLocationSharing"
                      ? PersonalInput.familyLocationSharing
                  : rw.key === "familyPurchaseSharing"
                      ? PersonalInput.familyPurchaseSharing
                  : rw.key === "familySubscriptionSharing"
                      ? PersonalInput.familySubscriptionSharing
                  : rw.key === "backgroundUpdates"
                      ? Backend.backgroundUpdates
                  : rw.key === "signedAutoAllow"
                      ? Backend.signedAutoAllow
                  : rw.key === "askToBuy" ? Backend.askToBuy
                  : rw.key === "crashReports"
                      ? Backend.crashReports
                  : rw.key === "screenTimeLock"
                      ? Backend.screenTimeLocked
                  : rw.key === "guestUser" ? Backend.guestUser
                  : rw.key === "guestSharedFolders"
                      ? Backend.guestSharedFolders
                  : rw.key === "downtime"
                      ? rw.downtimeVal("on") === true
                  : rw.key === "downtimeBlock"
                      ? rw.downtimeVal("block") === true
                  : rw.key === "restrictions"
                      ? rw.restrictionVal("on")
                  : rw.key === "restrictAccount"
                      ? rw.restrictionVal("allowAccount")
                  : rw.key === "restrictPasscode"
                      ? rw.restrictionVal("allowPasscode")
                  : rw.key === "adminPrefs"
                      ? rw.adminOn("prefs")
                  : rw.key === "adminUpdates"
                      ? rw.adminOn("updates")
                  : rw.key === "lockdown" ? Backend.lockdown
                  : rw.key === "appLimitBlock"
                      ? rw.appLimitVal("block") === true
                  : rw.key === "commLimits"
                      ? rw.commVal("on") === true
                  : rw.key === "reduceMotion" ? Prefs.reduceMotion
                  : rw.key === "reduceTransparency" ? Prefs.reduceTransparency
                  : rw.key === "soundInMute" ? Backend.inputMuted : false
                onToggled: v => {
                    if (rw.key === "wifi") Backend.setWifiEnabled(v)
                    else if (rw.key === "bt") Backend.setBluetoothPowered(v)
                    else if (rw.key === "btdisc") Backend.setBluetoothDiscoverable(v)
                    else if (rw.key === "soundOutMute") Backend.setOutputMuted(v)
                    else if (rw.key === "spatial") Backend.setSpatialAudio(v)
                    else if (rw.key === "stealth") Backend.setStealthMode(v)
                    else if (rw.key === "firewallBlockAll")
                        Backend.setBlockAllIncoming(v)
                    else if (rw.key === "screenTimeShare")
                        PersonalInput.setScreenTimeShare(v)
                    else if (rw.key === "familyLocationSharing")
                        PersonalInput.setFamilyLocationSharing(v)
                    else if (rw.key === "familyPurchaseSharing")
                        PersonalInput.setFamilyPurchaseSharing(v)
                    else if (rw.key === "familySubscriptionSharing")
                        PersonalInput.setFamilySubscriptionSharing(v)
                    else if (rw.key === "backgroundUpdates")
                        Backend.setBackgroundUpdates(v)
                    else if (rw.key === "signedAutoAllow")
                        Backend.setSignedAutoAllow(v)
                    else if (rw.key === "askToBuy")
                        Backend.setAskToBuy(v)
                    else if (rw.key === "crashReports")
                        Backend.setCrashReports(v)
                    else if (rw.key === "screenTimeLock") {
                        if (!v && Backend.screenTimeLocked
                                && !Backend.screenTimeUnlocked)
                            root.requestScreenTimeUnlock()
                        else Backend.setScreenTimeLocked(v) }
                    else if (rw.key === "guestUser")
                        Backend.setGuestUser(v)
                    else if (rw.key === "guestSharedFolders")
                        Backend.setGuestSharedFolders(v)
                    else if (rw.key === "downtime")
                        Backend.setDowntime(v)
                    else if (rw.key === "downtimeBlock")
                        Backend.setDowntimeBlock(v)
                    else if (rw.key === "restrictions")
                        Backend.setRestrictions(v)
                    else if (rw.key === "restrictAccount")
                        Backend.setRestrictionAllow("account", v)
                    else if (rw.key === "restrictPasscode")
                        Backend.setRestrictionAllow("passcode", v)
                    else if (rw.key === "adminPrefs")
                        Backend.setAdminCheck("prefs", v)
                    else if (rw.key === "adminUpdates")
                        Backend.setAdminCheck("updates", v)
                    else if (rw.key === "lockdown")
                        Backend.setLockdown(v)
                    else if (rw.key === "appLimitBlock")
                        Backend.setAppLimitBlock(v)
                    else if (rw.key === "commLimits")
                        Backend.setCommLimits(v)
                    else if (rw.key === "reduceMotion") {
                        Prefs.reduceMotion = v; Theme.reduceMotion = v }
                    else if (rw.key === "reduceTransparency") {
                        Prefs.reduceTransparency = v
                        Theme.reduceTransparency = v }
                    else if (rw.key === "soundInMute") Backend.setInputMuted(v) } }
                     } }
            Loader { active: rw.kind === "focusToggle"
                     sourceComponent: Component {
            GlassToggle { visible: rw.kind === "focusToggle"
                label: rw.label
                on: rw.kind === "focusToggle"
                    ? Backend.focusOption(root.focusId(rw.ctx), rw.key,
                                          rw.def) : false
                onToggled: v => Backend.setFocusOption(
                    root.focusId(rw.ctx), rw.key, v) }
                     } }
            Loader { active: rw.kind === "sharedToggle"
                     sourceComponent: Component {
            GlassToggle { visible: rw.kind === "sharedToggle"
                label: rw.label
                on: rw.kind === "sharedToggle"
                    ? Backend.sharedGet("privacy/" + rw.key, rw.def) : false
                onToggled: v => { Backend.sharedSet("privacy/" + rw.key, v)
                                  root.prefRev++ } }
                     } }
            Loader { active: rw.kind === "focusPicker"
                     sourceComponent: Component {
            Picker { visible: rw.kind === "focusPicker"
                label: rw.label
                options: rw.kind === "focusPicker" ? rw.def : []
                value: rw.kind === "focusPicker"
                    ? Backend.focusOption(root.focusId(rw.ctx), rw.key,
                        rw.key === "scheduleDays" ? "everyday"
                        : rw.key === "scheduleStart" ? "22:00" : "07:00")
                    : ""
                onPicked: v => Backend.setFocusOption(
                    root.focusId(rw.ctx), rw.key, v) }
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
            Loader { active: rw.kind === "text"
                     sourceComponent: Component {
            Rectangle { visible: rw.kind === "text"
                width: Math.min(230, rw.width * 0.45); height: 30; radius: 15
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.capsule; border.width: 1
                border.color: lockMsgInput.activeFocus
                              ? Theme.focusRing : Theme.hairline
                TextInput { id: lockMsgInput
                    anchors.fill: parent
                    anchors.leftMargin: 12; anchors.rightMargin: 12
                    verticalAlignment: TextInput.AlignVCenter
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.fontSize; clip: true
                    maximumLength: 120
                    selectByMouse: true
                    Accessible.role: Accessible.EditableText
                    Accessible.name: rw.label
                    Keys.onEscapePressed: { text = val; focus = false }
                    property string val: { var rev = root.prefRev
                        return rw.kind === "text"
                        ? String(rw.getPref("")) : "" }
                    onValChanged: if (!activeFocus) text = val
                    Component.onCompleted: text = val
                    onEditingFinished: rw.setPref(text.trim()) } }
                     } }
            Loader { active: rw.kind === "realPicker"
                     sourceComponent: Component {
            Picker { visible: rw.kind === "realPicker"
                label: rw.label
                options: rw.kind === "realPicker" ? rw.def : []
                value: rw.key === "journalStorage"
                    ? Backend.journalStorage
                  : rw.key === "appSource" ? Backend.appSource
                  : rw.key === "storeContent"
                      ? Backend.storeContent
                  : rw.key === "appLimit"
                      ? rw.appLimitVal("limit")
                  : rw.key === "webContent"
                    ? Backend.webContentFilter
                  : rw.key === "usbAccessories"
                    ? Backend.usbAccessories
                  : rw.key === "screenSaverIdle"
                    ? Backend.screenSaverIdle
                  : rw.key === "displayOffBattery"
                    ? Backend.displayOffBattery
                  : rw.key === "displayOffAc" ? Backend.displayOffAc
                  : rw.key === "autoLogin" ? Backend.autoLogin
                  : rw.key === "idleLogout" ? Backend.idleLogout
                  : rw.key === "downtimeDays"
                      ? rw.downtimeVal("days")
                  : rw.key === "downtimeFrom"
                      ? rw.downtimeVal("from")
                  : rw.key === "downtimeTo"
                      ? rw.downtimeVal("to")
                  : rw.key === "commScreen"
                      ? rw.commVal("duringScreenTime")
                  : rw.key === "commDowntime"
                      ? rw.commVal("duringDowntime")
                  : rw.key === "requirePasswordAfter" ? Backend.requirePasswordAfter
                  : qsTr("Unknown")
                onPicked: v => {
                    if (rw.key === "journalStorage")
                        Backend.setJournalStorage(v)
                    else if (rw.key === "appSource")
                        Backend.setAppSource(v)
                    else if (rw.key === "storeContent")
                        Backend.setStoreContent(v)
                    else if (rw.key === "appLimit")
                        Backend.setAppLimit(v)
                    else if (rw.key === "webContent")
                        Backend.setWebContentFilter(v)
                    else if (rw.key === "usbAccessories")
                        Backend.setUsbAccessories(v)
                    else if (rw.key === "screenSaverIdle")
                        Backend.setScreenSaverIdle(v)
                    else if (rw.key === "displayOffBattery")
                        Backend.setDisplayOffBattery(v)
                    else if (rw.key === "displayOffAc")
                        Backend.setDisplayOffAc(v)
                    else if (rw.key === "autoLogin")
                        Backend.setAutoLogin(v)
                    else if (rw.key === "idleLogout")
                        Backend.setIdleLogout(v)
                    else if (rw.key === "downtimeDays")
                        Backend.setDowntimeDays(v)
                    else if (rw.key === "downtimeFrom")
                        Backend.setDowntimeFrom(v)
                    else if (rw.key === "downtimeTo")
                        Backend.setDowntimeTo(v)
                    else if (rw.key === "commScreen")
                        Backend.setCommLimitLevel("screen", v)
                    else if (rw.key === "commDowntime")
                        Backend.setCommLimitLevel("downtime", v)
                    else if (rw.key === "requirePasswordAfter") Backend.setRequirePasswordAfter(v) } }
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
                    : rw.key === "soundBalance"
                      ? (Backend.outputBalance >= 0
                         ? Backend.outputBalance : 0.5)
                      : rw.key === "soundIn" ? Math.max(0, Backend.inputVolume) : 0
                Component.onCompleted: value = shown
                onShownChanged: value = shown
                onMoved: v => { if (rw.key === "soundOut")
                                    Backend.setOutputVolume(v)
                                else if (rw.key === "soundBalance")
                                    Backend.setOutputBalance(v)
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
        // Translate, not x: left+right anchors own x, so the old
        // x: root.slide binding was silently overridden.
        transform: Translate { x: root.slide }
        // Subpage title (mac grammar: no in-content back button;
        // top chevron / sidebar re-click pop the subpage)
        Row { visible: root.sub.length > 0; spacing: 10
            Text { text: root.subTitle; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.title3
                   font.weight: Font.DemiBold
                   width: Math.min(implicitWidth, root.width - 240)
                   elide: Text.ElideRight
                   anchors.verticalCenter: parent.verticalCenter } }

        // Sound: live devices (wpctl via Backend)
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "Sound" && root.sub.length === 0
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.pane === "Sound" && root.sub.length === 0
                 width: parent.width; spacing: 22
            Repeater { model: [
                    { title: qsTr("Output Device"), out: true },
                    { title: qsTr("Input Device"), out: false } ]
                delegate: Column { id: sndSec
                    required property var modelData
                    width: parent ? parent.width : 520; spacing: 6
                    Text { text: sndSec.modelData.title; color: Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           font.weight: Font.DemiBold; leftPadding: 14 }
                    Rectangle { width: parent.width; radius: 14
                        color: Theme.grouped; border.color: Theme.separator
                        border.width: 1; implicitHeight: sndCol.implicitHeight
                        Column { id: sndCol; width: parent.width
                            Text { visible: (sndSec.modelData.out
                                        ? Backend.soundSinks
                                        : Backend.soundSources).length === 0
                                width: parent.width; leftPadding: 14
                                rightPadding: 14; wrapMode: Text.WordWrap
                                topPadding: 14; bottomPadding: 14
                                text: qsTr("No devices found — see error below.")
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.fontSize }
                            Repeater { model: sndSec.modelData.out
                                    ? Backend.soundSinks : Backend.soundSources
                                delegate: Item { id: dev
                                    required property var modelData
                                    required property int index
                                    width: parent ? parent.width : 520
                                    implicitHeight: 48
                                    // Radio group = one Tab stop
                                    // (the default device, else the
                                    // first); arrows move+select
                                    // (batch1032 F8, macOS grammar).
                                    readonly property var _group:
                                        sndSec.modelData.out
                                        ? Backend.soundSinks
                                        : Backend.soundSources
                                    readonly property bool isTabStop:
                                        dev.modelData.isDefault
                                        || (!dev._group.some(
                                                d => d.isDefault)
                                            && dev.index === 0)
                                    activeFocusOnTab: dev.isTabStop
                                    Keys.onDownPressed: dev.moveSelection(1)
                                    Keys.onUpPressed: dev.moveSelection(-1)
                                    function moveSelection(dir) {
                                        var kids = []
                                        for (var i = 0;
                                             i < dev.parent.children.length;
                                             i++) {
                                            var c = dev.parent.children[i]
                                            if (c.moveSelection !== undefined)
                                                kids.push(c) }
                                        if (kids.length === 0) return
                                        var t = kids[(dev.index + dir
                                            + kids.length) % kids.length]
                                        t.forceActiveFocus()
                                        t.activate() }
                                    Keys.onSpacePressed: dev.activate()
                                    Keys.onReturnPressed: dev.activate()
                                    Keys.onEnterPressed: dev.activate()
                                    function activate() {
                                        if (!dev.modelData.isDefault)
                                            Backend.setDefaultSoundDevice(
                                                dev.modelData.id) }
                                    Accessible.role:
                                        Accessible.RadioButton
                                    Accessible.name: qsTr(
                                        "%1, sound %2, %3")
                                        .arg(dev.modelData.name)
                                        .arg(sndSec.modelData.out
                                             ? qsTr("output")
                                             : qsTr("input"))
                                        .arg(dev.modelData.isDefault
                                             ? qsTr("default")
                                             : qsTr("not default"))
                                    Accessible.selected:
                                        dev.modelData.isDefault
                                    Accessible.checkable: true
                                    Accessible.checked:
                                        dev.modelData.isDefault
                                    Accessible.onPressAction:
                                        dev.activate()
                                    Rectangle { z: -1
                                        anchors.fill: parent
                                        anchors.margins: 3
                                        radius: Theme.radiusRow
                                        color: devArea.pressed
                                               && !dev.modelData.isDefault
                                               ? Theme.selection
                                               : devArea.containsMouse
                                               && !dev.modelData.isDefault
                                               ? Theme.hover
                                               : "transparent"
                                        border.width:
                                            dev.activeFocus ? 2 : 0
                                        border.color: Theme.focusRing
                                        Behavior on color {
                                            ColorAnimation {
                                                duration:
                                                    Theme.fadeMs } } }
                                    Column { anchors.left: parent.left
                                        anchors.leftMargin: 14
                                        anchors.right: parent.right
                                        anchors.rightMargin: 40
                                        anchors.verticalCenter: parent.verticalCenter
                                        spacing: 1
                                        Text { width: parent.width
                                            elide: Text.ElideRight
                                            text: dev.modelData.name
                                            color: Theme.text
                                            font.family: Theme.font
                                            font.pixelSize: Theme.fontSize }
                                        Text { text: dev.modelData.isDefault
                                                ? qsTr("Default")
                                                : qsTr("Click to make default")
                                            color: Theme.muted
                                            font.family: Theme.font
                                            font.pixelSize: Theme.subhead } }
                                    GlassIcon { anchors.right: parent.right
                                        anchors.rightMargin: 14
                                        anchors.verticalCenter: parent.verticalCenter
                                        name: dev.modelData.isDefault
                                            ? "check" : "chevron-right"
                                        width: 14; height: 14
                                        color: dev.modelData.isDefault
                                            ? Theme.accentText : Theme.muted }
                                    Rectangle { anchors.bottom: parent.bottom
                                        anchors.left: parent.left
                                        anchors.leftMargin: 14
                                        anchors.right: parent.right; height: 1
                                        color: Theme.separator
                                        visible: dev.index < (sndSec.modelData.out
                                            ? Backend.soundSinks
                                            : Backend.soundSources).length - 1 }
                                    MouseArea { id: devArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape:
                                            dev.modelData.isDefault
                                            ? Qt.ArrowCursor
                                            : Qt.PointingHandCursor
                                        onClicked: dev.activate()
                                    } } } } } } }
            BackendError { messages: [Backend.soundError,
                                      Backend.soundBalanceError] }
            Flow { width: parent.width; spacing: 8
                GlassButton { label: qsTr("Audio routing…")
                              onClicked: Backend.openDeviceTool("qpwgraph") }
                GlassButton { label: qsTr("App volume and devices…")
                              onClicked: Backend.openDeviceTool("pavucontrol") }
                GlassButton { label: Backend.soundBusy ? qsTr("Working…") : qsTr("Refresh")
                              enabled: !Backend.soundBusy
                              onClicked: Backend.refreshSound() } }
            Text { width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.callout
                   text: qsTr("In Audio routing, connect an app to multiple speakers or route microphones to recording apps. Save a patchbay to reuse the connections.") } }
                 } }

        // Users: real accounts (getent + id via Backend). The
        // sheets below create accounts / change the password via
        // one pkexec each; status and exact errors land here.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "Users" && root.sub.length === 0
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.pane === "Users" && root.sub.length === 0
                 width: parent.width; spacing: 6
            Text { text: qsTr("Accounts"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold; leftPadding: 14 }
            Rectangle { width: parent.width; radius: 14
                color: Theme.grouped; border.color: Theme.separator
                border.width: 1; implicitHeight: usersCol.implicitHeight
                Column { id: usersCol; width: parent.width
                    Text { visible: Backend.userAccounts.length === 0
                        width: parent.width; leftPadding: 14
                        rightPadding: 14; wrapMode: Text.WordWrap
                        topPadding: 14; bottomPadding: 14
                        text: Backend.usersBusy
                            ? qsTr("Reading accounts…")
                            : qsTr("No accounts read — see error below.")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    Repeater { model: Backend.userAccounts
                        delegate: Item { id: acct
                            required property var modelData
                            required property int index
                            width: parent ? parent.width : 520
                            implicitHeight: 48
                            activeFocusOnTab: true
                            Accessible.role: Accessible.ListItem
                            Accessible.name: qsTr("%1, account %2, %3%4")
                                .arg(acct.modelData.fullName.length > 0
                                     ? acct.modelData.fullName
                                     : acct.modelData.name)
                                .arg(acct.modelData.name)
                                .arg(acct.modelData.admin
                                     ? qsTr("Administrator")
                                     : qsTr("Standard"))
                                .arg(acct.modelData.current
                                     ? ", " + qsTr("Signed in") : "")
                            Rectangle { z: -1; anchors.fill: parent
                                anchors.margins: 3
                                radius: Theme.radiusRow
                                color: "transparent"
                                border.width: acct.activeFocus ? 1 : 0
                                border.color: Theme.focusRing }
                            Column { anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: parent.right
                                anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 1
                                Text { width: parent.width
                                    elide: Text.ElideRight
                                    text: acct.modelData.fullName.length > 0
                                        ? acct.modelData.fullName
                                        : acct.modelData.name
                                    color: Theme.text
                                    font.family: Theme.font
                                    font.pixelSize: Theme.fontSize
                                    font.weight: acct.modelData.current
                                        ? Font.DemiBold : Font.Normal }
                                Text { width: parent.width
                                    elide: Text.ElideRight
                                    text: acct.modelData.name
                                        + " · uid " + acct.modelData.uid
                                        + (acct.modelData.admin
                                           ? " · " + qsTr("Administrator")
                                           : " · " + qsTr("Standard"))
                                        + (acct.modelData.current
                                           ? " · " + qsTr("Signed in")
                                           : "")
                                        + " · " + acct.modelData.home
                                    color: Theme.muted
                                    font.family: Theme.font
                                    font.pixelSize: Theme.subhead } }
                            Rectangle { anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: parent.right; height: 1
                                color: Theme.separator
                                visible: acct.index
                                    < Backend.userAccounts.length - 1 } } } } }
            Text { visible: Backend.usersStatus.length > 0
                   width: parent.width; leftPadding: 14
                   rightPadding: 14; wrapMode: Text.WordWrap
                   text: Backend.usersStatus
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead }
            BackendError { message: Backend.usersError }
            GlassButton { label: Backend.usersBusy ? qsTr("Working…")
                                                   : qsTr("Refresh")
                          enabled: !Backend.usersBusy
                          onClicked: Backend.refreshUsers() } }
                 } }

        // Focus: live modes from the shared store the shell enforces.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "Focus" && root.sub.length === 0
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.pane === "Focus" && root.sub.length === 0
                 width: parent.width; spacing: 6
            Text { text: qsTr("Focus Modes"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold; leftPadding: 14 }
            Rectangle { width: parent.width; radius: 14
                color: Theme.grouped; border.color: Theme.separator
                border.width: 1; implicitHeight: focusCol.implicitHeight
                Column { id: focusCol; width: parent.width
                    Repeater { model: Backend.focusModes
                        delegate: Item { id: fm
                            required property var modelData
                            required property int index
                            width: parent ? parent.width : 520
                            implicitHeight: 52
                            activeFocusOnTab: true
                            Keys.onSpacePressed: fm.activate()
                            Keys.onReturnPressed: fm.activate()
                            Keys.onEnterPressed: fm.activate()
                            function activate() { root.goSub(
                                fm.modelData.name, "focus-mode") }
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr(
                                "Open %1 focus mode settings, %2%3")
                                .arg(fm.modelData.name)
                                .arg(fm.modelData.active
                                     ? qsTr("on") : qsTr("off"))
                                .arg(fm.modelData.custom
                                     ? ", " + qsTr("custom, right-click to delete")
                                     : "")
                            Accessible.onPressAction: fm.activate()
                            Rectangle { z: -1; anchors.fill: parent
                                anchors.margins: 3; radius: Theme.radiusRow
                                color: fmArea.pressed ? Theme.capsuleHover
                                       : fmArea.containsMouse ? Theme.hover
                                       : "transparent"
                                border.width: fm.activeFocus ? 1 : 0
                                border.color: Theme.focusRing
                                Behavior on color { ColorAnimation {
                                    duration: Theme.fadeMs } } }
                            Column { anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: fmToggle.left
                                anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 1
                                Text { text: fm.modelData.name
                                       width: parent.width
                                       elide: Text.ElideRight
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.weight: fm.modelData.active
                                           ? Font.DemiBold : Font.Normal }
                                Text { text: fm.modelData.active
                                           ? qsTr("On — banners held")
                                           : qsTr("Tap for schedule & allowed apps")
                                       width: parent.width
                                       elide: Text.ElideRight
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.subhead } }
                            GlassToggle { id: fmToggle
                                anchors.right: parent.right
                                anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                on: fm.modelData.active
                                onToggled: v => Backend.setFocusActive(
                                    fm.modelData.id, v) }
                            MouseArea { id: fmArea; anchors.fill: parent
                                anchors.rightMargin: 64; hoverEnabled: true
                                acceptedButtons: Qt.LeftButton
                                                 | Qt.RightButton
                                cursorShape: Qt.PointingHandCursor
                                onClicked: mouse => {
                                    // Custom modes only: built-in
                                    // modes have no Delete entry
                                    // at all (removed, never
                                    // faded; batch1032 F5).
                                    if (mouse.button === Qt.RightButton) {
                                        if (fm.modelData.custom) {
                                            var p = fm.mapToItem(
                                                fm.Window.contentItem,
                                                mouse.x, mouse.y)
                                            fmMenu.openAt(p.x, p.y) }
                                    } else fm.activate() } }
                            GlassContextMenu { id: fmMenu
                                model: [{ label: qsTr("Delete Focus"),
                                          id: "delete", danger: true }]
                                onTriggered: Backend.removeFocusMode(fm.modelData.id)
                                Component.onCompleted: {
                                    fmMenu.parent = fm.Window.contentItem
                                    fmMenu.anchors.fill = fmMenu.parent } }
                            Rectangle { anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: parent.right; height: 1
                                color: Theme.separator
                                visible: fm.index
                                    < Backend.focusModes.length - 1 } } } } }
            Row { spacing: 10
                Rectangle { width: 240; height: Theme.fieldH
                    radius: Theme.radiusRow
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.capsule; border.width: 1
                    border.color: newFocusName.activeFocus
                                  ? Theme.focusRing : Theme.hairline
                    Behavior on border.color { ColorAnimation {
                        duration: Theme.fadeMs } }
                    TextInput { id: newFocusName; anchors.fill: parent
                        anchors.leftMargin: 12; anchors.rightMargin: 12
                        verticalAlignment: TextInput.AlignVCenter
                        // Backend truncates at 40; cap visibly
                        // here, Return commits (batch1032 F6).
                        maximumLength: 40
                        Keys.onReturnPressed: if (Backend.addFocusMode(newFocusName.text)) newFocusName.text = ""
                        Keys.onEnterPressed: if (Backend.addFocusMode(newFocusName.text)) newFocusName.text = ""
                        clip: true; color: Theme.text
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        Text { visible: newFocusName.text.length === 0
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            elide: Text.ElideRight
                            text: qsTr("New Focus name…")
                            color: Theme.muted; font.family: Theme.font
                            font.pixelSize: Theme.fontSize } } }
                GlassButton { label: qsTr("Add Focus")
                    anchors.verticalCenter: parent.verticalCenter
                    onClicked: if (Backend.addFocusMode(newFocusName.text))
                                   newFocusName.text = "" } }
            BackendError { message: Backend.focusError } }
                 } }

        // Focus mode detail: allowed apps editor (comma-separated
        // app names / desktop-entry fragments the shell matches).
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.sub === "focus-mode"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.sub === "focus-mode"
                 width: parent.width; spacing: 6
            // Kept Loader + typing breaks text bindings, so
            // re-seed every editor from THIS mode on entry;
            // otherwise Save writes one mode's list into
            // another (batch1032 F1).
            function reseedFocusEditors() {
                allowedInput.text = Backend.focusAllowedApps(
                    root.focusId(root.subTitle)).join(", ")
                peopleInput.text = root.focusListText("allowedPeople")
                filterInput.text = root.focusListText("filteredApps") }
            onVisibleChanged: if (visible) reseedFocusEditors()
            Connections { target: root
                function onSubTitleChanged() {
                    if (root.sub === "focus-mode")
                        reseedFocusEditors() } }
            Text { text: qsTr("Allowed Apps"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold; leftPadding: 14 }
            Rectangle { width: parent.width; radius: 14
                color: Theme.grouped; border.color: Theme.separator
                border.width: 1; implicitHeight: allowedCol.implicitHeight
                Column { id: allowedCol; width: parent.width
                         spacing: 10
                    Text { width: parent.width; leftPadding: 14
                        rightPadding: 14; topPadding: 12
                        wrapMode: Text.WordWrap
                        text: qsTr("Notifications from these apps break through this Focus. Separate names with commas.")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.subhead
                        lineHeight: Theme.lineHeightBody }
                    Rectangle { anchors.left: parent.left
                        anchors.leftMargin: 14; anchors.right: parent.right
                        anchors.rightMargin: 14; height: Theme.fieldH
                        radius: Theme.radiusRow
                        color: Theme.capsule; border.width: 1
                        border.color: allowedInput.activeFocus
                                      ? Theme.focusRing : Theme.hairline
                        Behavior on border.color { ColorAnimation {
                            duration: Theme.fadeMs } }
                        TextInput { id: allowedInput
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            verticalAlignment: TextInput.AlignVCenter
                            clip: true; color: Theme.text
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize
                            text: Backend.focusAllowedApps(
                                root.focusId(root.subTitle)).join(", ") } }
                    GlassButton { anchors.left: parent.left
                        anchors.leftMargin: 14
                        label: qsTr("Save Allowed Apps")
                        onClicked: Backend.setFocusAllowedApps(
                            root.focusId(root.subTitle),
                            allowedInput.text.split(",")) }
                    Item { width: 1; height: 2 } } }

            Text { text: qsTr("Allowed People"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold; leftPadding: 14
                   topPadding: 8 }
            Rectangle { width: parent.width; radius: 14
                color: Theme.grouped; border.color: Theme.separator
                border.width: 1; implicitHeight: peopleCol.implicitHeight
                Column { id: peopleCol; width: parent.width; spacing: 10
                    Text { width: parent.width; leftPadding: 14
                        rightPadding: 14; topPadding: 12
                        wrapMode: Text.WordWrap
                        text: qsTr("Notifications whose summary or body names one of these people break through this Focus. Separate names with commas.")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.subhead
                        lineHeight: Theme.lineHeightBody }
                    Rectangle { anchors.left: parent.left
                        anchors.leftMargin: 14; anchors.right: parent.right
                        anchors.rightMargin: 14; height: Theme.fieldH
                        radius: Theme.radiusRow
                        color: Theme.capsule; border.width: 1
                        border.color: peopleInput.activeFocus
                                      ? Theme.focusRing : Theme.hairline
                        TextInput { id: peopleInput
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            verticalAlignment: TextInput.AlignVCenter
                            clip: true; color: Theme.text
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize
                            text: root.focusListText("allowedPeople") } }
                    GlassButton { anchors.left: parent.left
                        anchors.leftMargin: 14
                        label: qsTr("Save Allowed People")
                        onClicked: root.saveFocusList(
                            "allowedPeople", peopleInput.text) }
                    Item { width: 1; height: 2 } } }
            Text { text: qsTr("Focus Filters"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold; leftPadding: 14
                   topPadding: 8 }
            Rectangle { width: parent.width; radius: 14
                color: Theme.grouped; border.color: Theme.separator
                border.width: 1; implicitHeight: filterCol.implicitHeight
                Column { id: filterCol; width: parent.width; spacing: 10
                    Text { width: parent.width; leftPadding: 14
                        rightPadding: 14; topPadding: 12
                        wrapMode: Text.WordWrap
                        text: qsTr("Notifications from these apps are held while this Focus is on, even when time-sensitive or from an allowed person. Critical alerts still break through. Separate names with commas.")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.subhead
                        lineHeight: Theme.lineHeightBody }
                    Rectangle { anchors.left: parent.left
                        anchors.leftMargin: 14; anchors.right: parent.right
                        anchors.rightMargin: 14; height: Theme.fieldH
                        radius: Theme.radiusRow
                        color: Theme.capsule; border.width: 1
                        border.color: filterInput.activeFocus
                                      ? Theme.focusRing : Theme.hairline
                        TextInput { id: filterInput
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            verticalAlignment: TextInput.AlignVCenter
                            clip: true; color: Theme.text
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize
                            text: root.focusListText("filteredApps") } }
                    GlassButton { anchors.left: parent.left
                        anchors.leftMargin: 14
                        label: qsTr("Save Focus Filters")
                        onClicked: root.saveFocusList(
                            "filteredApps", filterInput.text) }
                    Item { width: 1; height: 2 } } }
            BackendError { message: Backend.focusError } }
                 } }

        // Communication Limits / Always Allowed editors:
        // comma-separated process names the watcher exempts.
        // Names are validated in the backend before they are
        // written into the timer script.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.sub === "st-comms" || root.sub === "st-always"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.sub === "st-comms"
                          || root.sub === "st-always"
                 width: parent.width; spacing: 6
            // One kept Loader serves both buckets; re-seed on
            // bucket entry so Save never writes the Specific
            // list into Always Allowed (batch1032 F2).
            function reseedCommEditor() {
                commAppsInput.text = root.commAppsText() }
            onVisibleChanged: if (visible) reseedCommEditor()
            Connections { target: root
                function onSubChanged() {
                    if (root.sub === "st-comms"
                            || root.sub === "st-always")
                        reseedCommEditor() } }
            Text { text: root.sub === "st-always"
                             ? qsTr("Always Allowed Apps")
                             : qsTr("Specific Contact Apps")
                   color: Theme.muted
                   font.family: Theme.font
                   font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold; leftPadding: 14 }
            Rectangle { width: parent.width; radius: 14
                color: Theme.grouped; border.color: Theme.separator
                border.width: 1
                implicitHeight: commAppsCol.implicitHeight
                Column { id: commAppsCol; width: parent.width
                         spacing: 10
                    Text { width: parent.width; leftPadding: 14
                        rightPadding: 14; topPadding: 12
                        wrapMode: Text.WordWrap
                        text: root.sub === "st-always"
                            ? qsTr("Communication apps listed here stay usable under Communication Limits, except No One during Downtime. Use process names (for example telegram-desktop, thunderbird), separated by commas.")
                            : qsTr("Communication apps listed here stay usable at the Specific Contacts level. Use process names (for example signal-desktop, thunderbird), separated by commas.")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.subhead
                        lineHeight: Theme.lineHeightBody }
                    Rectangle { anchors.left: parent.left
                        anchors.leftMargin: 14
                        anchors.right: parent.right
                        anchors.rightMargin: 14
                        height: Theme.fieldH
                        radius: Theme.radiusRow
                        color: Theme.capsule; border.width: 1
                        border.color: commAppsInput.activeFocus
                                      ? Theme.focusRing
                                      : Theme.hairline
                        Behavior on border.color { ColorAnimation {
                            duration: Theme.fadeMs } }
                        TextInput { id: commAppsInput
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            verticalAlignment: TextInput.AlignVCenter
                            clip: true; color: Theme.text
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize
                            text: root.commAppsText() } }
                    GlassButton { anchors.left: parent.left
                        anchors.leftMargin: 14
                        label: qsTr("Save Apps")
                        onClicked: Backend.setCommLimitApps(
                            root.sub === "st-always"
                                ? "always" : "specific",
                            commAppsInput.text.split(",")) }
                    Item { width: 1; height: 2 } } }
            BackendError { message: Backend.wiredError } }
                 } }

        // Privacy capability: portal ledger entries for this table.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.sub === "privacy-cap"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.sub === "privacy-cap"
                 width: parent.width; spacing: 6
            Text { text: qsTr("Apps"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold; leftPadding: 14 }
            Rectangle { width: parent.width; radius: 14
                color: Theme.grouped; border.color: Theme.separator
                border.width: 1; implicitHeight: privCol.implicitHeight
                Column { id: privCol; width: parent.width
                    Text { width: parent.width; leftPadding: 14
                        rightPadding: 14; topPadding: 14
                        bottomPadding: 14; wrapMode: Text.WordWrap
                        visible: {
                            var tbl = root.privacyTable(root.subTitle)
                            if (tbl.length === 0) return true
                            for (var i = 0;
                                 i < Backend.privacyPermissions.length; i++) {
                                var e = Backend.privacyPermissions[i]
                                if (e.table === tbl[0]
                                    && e.object === tbl[1]) return false }
                            return true }
                        text: root.privacyTable(root.subTitle).length === 0
                            ? qsTr("This capability is not mediated by the portal permission store on Vision, so there is no per-app ledger to show and the master switch below is a saved choice only — nothing is faked.")
                            : !root.privacyMaster(root.subTitle).on
                            ? qsTr("The master switch is off, so recorded apps are denied in the portal ledger. No app has a recorded choice for this capability yet; an app that asks for the first time can still be prompted by the portal, and any grant is re-denied here on refresh.")
                            : qsTr("No apps have requested this yet. When an app asks, its Allow / Ask / Deny choice is recorded here.")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        lineHeight: Theme.lineHeightBody }
                    Repeater { model: Backend.privacyPermissions
                        delegate: Item { id: pe
                            required property var modelData
                            required property int index
                            readonly property var tbl:
                                root.privacyTable(root.subTitle)
                            visible: tbl.length > 0
                                && pe.modelData.table === tbl[0]
                                && pe.modelData.object === tbl[1]
                            readonly property bool blocked:
                                pe.modelData.masterOn === false
                            width: parent ? parent.width : 520
                            implicitHeight: visible ? 52 : 0
                            Column { anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: pePicker.left
                                anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 1
                                Text { text: pe.modelData.app
                                       width: parent.width
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       elide: Text.ElideRight }
                                Text { text: pe.blocked
                                           ? qsTr("Blocked by master switch · saved choice: %1 · %2 · %3")
                                                 .arg(pe.modelData.saved)
                                                 .arg(pe.modelData.table)
                                                 .arg(pe.modelData.object)
                                           : pe.modelData.table + " · "
                                                 + pe.modelData.object
                                       width: parent.width
                                       elide: Text.ElideRight
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.subhead } }
                            Picker { id: pePicker
                                anchors.right: parent.right
                                anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                label: pe.modelData.app
                                options: ["Allow", "Ask", "Deny"]
                                // Effective choice: Deny while the
                                // master switch blocks this capability,
                                // whatever the saved choice is.
                                value: pe.modelData.effective
                                enabled: !pe.blocked && !Backend.privacyBusy
                                disabledReason: pe.blocked
                                    ? qsTr("blocked by master switch")
                                    : Backend.privacyBusy
                                      ? qsTr("working") : ""
                                opacity: pe.blocked ? 0.45 : 1
                                onPicked: v => Backend.setPrivacyPermission(
                                    pe.modelData.table, pe.modelData.object,
                                    pe.modelData.app, v) } } } } }
            BackendError { message: Backend.privacyError }
            GlassButton { label: Backend.privacyBusy
                              ? qsTr("Working…") : qsTr("Refresh")
                          enabled: !Backend.privacyBusy
                          onClicked: Backend.refreshPrivacy() } }
                 } }

        // Per-app firewall rules: listening apps (ss) crossed with
        // the firewalld default zone's open ports.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.sub === "fw-apps"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.sub === "fw-apps"
                 width: parent.width; spacing: 6
            Row { width: parent.width
                Text { text: qsTr("Listening Apps"); color: Theme.muted
                       width: parent.width - fwRefresh.width
                       font.family: Theme.font
                       font.pixelSize: Theme.subhead
                       font.weight: Font.DemiBold; leftPadding: 14
                       anchors.verticalCenter: parent.verticalCenter }
                GlassButton { id: fwRefresh
                    label: Backend.firewallBusy ? qsTr("Working…")
                                                : qsTr("Refresh")
                    enabled: !Backend.firewallBusy
                    onClicked: Backend.refreshFirewallApps() } }
            Rectangle { width: parent.width; radius: 14
                color: Theme.grouped; border.color: Theme.separator
                border.width: 1; implicitHeight: fwCol.implicitHeight
                Column { id: fwCol; width: parent.width
                    Text { visible: Backend.firewallAppRules.length === 0
                        width: parent.width; leftPadding: 14
                        rightPadding: 14; topPadding: 14
                        bottomPadding: 14; wrapMode: Text.WordWrap
                        text: Backend.firewallBusy
                            ? qsTr("Reading listening apps and firewalld ports…")
                            : Backend.firewallError.length > 0
                              ? qsTr("Per-app rules could not be read — see the error below.")
                              : qsTr("No apps are listening for incoming connections.")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    Repeater { model: Backend.firewallAppRules
                        delegate: Item { id: fwApp
                            required property var modelData
                            required property int index
                            width: parent ? parent.width : 520
                            implicitHeight: 52
                            Column { anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: fwBtns.left
                                anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 1
                                Text { width: parent.width
                                       elide: Text.ElideRight
                                       text: fwApp.modelData.app
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize }
                                Text { width: parent.width
                                       elide: Text.ElideRight
                                       text: qsTr("Port %1/%2 · %3")
                                           .arg(fwApp.modelData.port)
                                           .arg(fwApp.modelData.proto)
                                           .arg(fwApp.modelData.allowed
                                               ? qsTr("Allowed")
                                               : qsTr("Blocked"))
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.subhead } }
                            Row { id: fwBtns; spacing: 8
                                anchors.right: parent.right
                                anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                Text { text: qsTr("Allow")
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.subhead
                                       anchors.verticalCenter: parent.verticalCenter }
                                GlassToggle {
                                    on: fwApp.modelData.allowed
                                    enabled: !Backend.firewallBusy
                                    label: qsTr("Allow %1 port %2/%3, currently %4")
                                        .arg(fwApp.modelData.app)
                                        .arg(fwApp.modelData.port)
                                        .arg(fwApp.modelData.proto)
                                        .arg(fwApp.modelData.allowed
                                             ? qsTr("Allowed")
                                             : qsTr("Blocked"))
                                    anchors.verticalCenter: parent.verticalCenter
                                    onToggled: v =>
                                        Backend.setFirewallAppAllowed(
                                            fwApp.modelData.port,
                                            fwApp.modelData.proto, v) } }
                            Rectangle { anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: parent.right; height: 1
                                color: Theme.separator
                                visible: fwApp.index
                                    < Backend.firewallAppRules.length - 1 } } } } }
            BackendError { message: Backend.firewallError } }
                 } }

        BackendError { messages: [
            root.pane === "Lock Screen"
                || root.pane === "Security"
                || root.pane === "Screen Time"
                || root.pane === "Users"
                || root.pane === "Family"
                || root.pane === "Privacy"
                ? Backend.wiredError : "",
            root.pane === "Security"
                || root.sub === "firewall"
                ? PersonalInput.error : "" ] }
        Repeater { model: root.sections
            delegate: T1Section { id: s
                required property var modelData
                title: s.modelData[0]; rows: s.modelData[1]
                ctx: root.subTitle
                onNavClicked: (t, tg) => root.goSub(t, tg) } }
        Text { width: parent.width; wrapMode: Text.WordWrap
            text: qsTr("Rows marked “backend pending” save your choice and take effect when that backend lands. Nothing here fakes a result.")
            color: Theme.muted; font.family: Theme.font
            font.pixelSize: Theme.subhead; leftPadding: 14
            rightPadding: 14; lineHeight: Theme.lineHeightBody }
    }
    // Screen Time passcode sheet: set/change/remove (current
    // code required once one exists) or unlock-then-disable
    // from the lock toggle. The code goes to the backend's
    // salted hash and is cleared from the fields either way.
    // PassField (batch367, testing364 F1-F7): same three fields,
    // GlassTextField grammar (soft-rect radiusField/fieldH, 2px
    // appAccent ring+glow, Theme.selection, accent caret, hover
    // step, disabled tokens) with the AT identity on the focused
    // input itself. Digits-only is enforced (validator + filter),
    // never hint-only; hidden/disabled/empty-label rows are inert
    // and cannot hold focus; Return emits accepted for the sheet's
    // primary button; width shrinks with its container.
    component PassField: Row {
        id: pf
        property string label: ""
        property alias text: pfInput.text
        signal accepted()
        spacing: 12
        width: parent && parent.width > 0
               ? Math.min(362, parent.width) : 362
        readonly property bool _ancestorsVisible: {
            var p = pf
            while (p) { if (!p.visible) return false; p = p.parent }
            return true }
        readonly property bool _live: pf.label.length > 0
            && pf._ancestorsVisible && pf.enabled
        readonly property real _labelW: pf.width >= 362 ? 118
            : Math.max(64, Math.round(pf.width * 0.32))
        readonly property real _fieldW:
            Math.max(80, pf.width - pf._labelW - pf.spacing)
        function _focusFromMouse() {
            if (!pf._live) return
            Theme.noteMouseFocus(); pfInput.forceActiveFocus() }
        Text { text: pf.label; width: pf._labelW
               color: pf._live ? Theme.text : Theme.disabledText
               elide: Text.ElideRight
               horizontalAlignment: Text.AlignRight
               anchors.verticalCenter: parent.verticalCenter
               font.family: Theme.font
               font.pixelSize: Theme.fontSize
               MouseArea { anchors.fill: parent
                   cursorShape: pf._live ? Qt.IBeamCursor
                                         : Qt.ArrowCursor
                   onClicked: pf._focusFromMouse() } }
        Rectangle { id: pfField; width: pf._fieldW
            height: Theme.fieldH; radius: Theme.radiusField
            color: !pf._live ? Theme.disabledCapsule
                 : pfInput.activeFocus ? Theme.content
                 : pfHover.containsMouse ? Theme.capsuleHover
                 : Theme.capsule
            border.width: pfInput.activeFocus && pf._live ? 2 : 1
            border.color: pfInput.activeFocus && pf._live
                          ? Theme.appAccent
                        : pfHover.containsMouse && pf._live
                          ? Theme.separator : Theme.hairline
            Behavior on color {
                ColorAnimation { duration: Theme.hoverMs } }
            Behavior on border.color {
                ColorAnimation { duration: Theme.hoverMs } }
            Rectangle { anchors.fill: parent; anchors.margins: -3
                radius: pfField.radius + 3; color: "transparent"
                border.width: 3
                border.color: Qt.rgba(Theme.appAccent.r,
                    Theme.appAccent.g, Theme.appAccent.b, 0.28)
                visible: pfInput.activeFocus && pf._live; z: -1 }
            MouseArea { anchors.fill: parent
                cursorShape: pf._live ? Qt.IBeamCursor
                                      : Qt.ArrowCursor
                onClicked: function(m) {
                    pf._focusFromMouse()
                    if (pf._live)
                        pfInput.cursorPosition =
                            m.x < pfField.width / 2
                            ? 0 : pfInput.text.length } }
            TextInput { id: pfInput; anchors.fill: parent
                anchors.leftMargin: Theme.space10
                anchors.rightMargin: Theme.space10
                verticalAlignment: TextInput.AlignVCenter
                clip: true; echoMode: TextInput.Password
                inputMethodHints: Qt.ImhDigitsOnly
                maximumLength: 8
                validator: RegularExpressionValidator {
                    regularExpression: /^[0-9]{0,8}$/ }
                enabled: pf._live
                activeFocusOnTab: pf._live
                color: pf._live ? Theme.text : Theme.disabledText
                selectionColor: Theme.selection
                selectedTextColor: Theme.text
                font.family: Theme.font
                font.pixelSize: Theme.fontSize
                cursorDelegate: Rectangle { width: 2
                    color: Theme.appAccent
                    visible: pfInput.activeFocus }
                Accessible.role: Accessible.EditableText
                Accessible.name: pf.label
                Accessible.description:
                    qsTr("Passcode, 4 to 8 digits")
                Accessible.focusable: pf._live
                property bool _filtering: false
                onTextChanged: {
                    if (pfInput._filtering) return
                    var c = pfInput.text.replace(/[^0-9]/g, "")
                    if (c.length > 8) c = c.slice(0, 8)
                    if (c !== pfInput.text) {
                        pfInput._filtering = true
                        pfInput.text = c
                        pfInput._filtering = false } }
                onAccepted: if (pf._live) pf.accepted() }
            Text { visible: pfInput.text.length === 0
                x: Theme.space10
                width: pfField.width - 2 * Theme.space10
                anchors.verticalCenter: parent.verticalCenter
                elide: Text.ElideRight
                text: qsTr("4\u20138 digits")
                color: pf._live ? Theme.muted : Theme.disabledText
                font.family: Theme.font
                font.pixelSize: Theme.fontSize }
            MouseArea { id: pfHover; anchors.fill: parent
                hoverEnabled: true; acceptedButtons: Qt.NoButton
                cursorShape: pf._live ? Qt.IBeamCursor
                                      : Qt.ArrowCursor } } }
    GlassSheet { id: passcodeSheet
        title: passcodeSheet.mode === "unlock"
               ? qsTr("Unlock Screen Time")
               : Backend.screenTimePasscodeSet
                 ? qsTr("Change Screen Time Passcode")
                 : qsTr("Set Screen Time Passcode")
        sheetWidth: 460; sheetHeight: 330
        property string mode: "set" // set | unlock
        property bool unlockThenDisable: false
        Component.onCompleted: {
            passcodeSheet.parent = root.Window.contentItem
            passcodeSheet.anchors.fill = passcodeSheet.parent }
        function clearFields() {
            stCurrent.text = ""; stNew.text = ""; stNew2.text = "" }
        Column { anchors.fill: parent; spacing: 12
            PassField { id: stCurrent
                visible: Backend.screenTimePasscodeSet
                label: passcodeSheet.mode === "unlock"
                       ? qsTr("Passcode") : qsTr("Current")
                onAccepted: if (passPrimary.enabled)
                                passPrimary.clicked() }
            PassField { id: stNew
                visible: passcodeSheet.mode === "set"
                label: qsTr("New passcode")
                onAccepted: if (passPrimary.enabled)
                                passPrimary.clicked() }
            PassField { id: stNew2
                visible: passcodeSheet.mode === "set"
                label: qsTr("Verify")
                onAccepted: if (passPrimary.enabled)
                                passPrimary.clicked() }
            Text { width: parent.width; wrapMode: Text.WordWrap
                   text: passcodeSheet.mode === "unlock"
                       ? qsTr("Enter the passcode to turn the lock off. While locked, Downtime, restrictions and web-content changes are refused.")
                       : qsTr("Stored only as a salted hash. The passcode gates Downtime, Content & Privacy Restrictions and web-content changes in Settings; it does not lock the computer itself.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout; lineHeight: 1.18 }
            BackendError { message: Backend.wiredError }
            Text { visible: Backend.screenTimeStatus.length > 0
                   width: parent.width; wrapMode: Text.WordWrap
                   text: Backend.screenTimeStatus
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout; lineHeight: 1.18 }
            Row { anchors.right: parent.right; spacing: 10
                GlassButton { label: qsTr("Cancel")
                    onClicked: { passcodeSheet.clearFields()
                                 passcodeSheet.close() } }
                GlassButton { label: qsTr("Remove Passcode")
                    visible: passcodeSheet.mode === "set"
                             && Backend.screenTimePasscodeSet
                    enabled: stCurrent.text.length >= 4
                    onClicked: {
                        if (Backend.setScreenTimePasscode(
                                stCurrent.text, "")) {
                            passcodeSheet.clearFields()
                            passcodeSheet.close() } } }
                GlassButton { id: passPrimary; primary: true
                    label: passcodeSheet.mode === "unlock"
                           ? qsTr("Unlock")
                           : Backend.screenTimePasscodeSet
                             ? qsTr("Change Passcode")
                             : qsTr("Set Passcode")
                    enabled: passcodeSheet.mode === "unlock"
                        ? stCurrent.text.length >= 4
                        : stNew.text.length >= 4
                          && stNew.text === stNew2.text
                          && (!Backend.screenTimePasscodeSet
                              || stCurrent.text.length >= 4)
                    onClicked: {
                        var ok = passcodeSheet.mode === "unlock"
                            ? Backend.verifyScreenTimePasscode(
                                  stCurrent.text)
                            : Backend.setScreenTimePasscode(
                                  stCurrent.text, stNew.text)
                        passcodeSheet.clearFields()
                        if (ok) {
                            if (passcodeSheet.unlockThenDisable)
                                Backend.setScreenTimeLocked(false)
                            passcodeSheet.close() } } } } } }
    // macOS Add User sheet. Create runs one pkexec (useradd +
    // chpasswd from a 0600 file); the secret is cleared from the
    // fields on submit and never stored by Settings.
    GlassSheet { id: addUserSheet; title: qsTr("Add User")
        sheetWidth: 460; sheetHeight: 356
        // Stay open until the backend settles: success closes,
        // failure keeps the sheet + error in-sheet (F3);
        // Cancel/Esc discards the typed password (F4).
        property bool _submitted: false
        function clearPasswords() {
            auPw.text = ""; auPw2.text = "" }
        onCancelled: { addUserSheet._submitted = false
                       addUserSheet.clearPasswords() }
        Connections { target: Backend
            function onUsersChanged() {
                if (addUserSheet._submitted
                        && !Backend.usersBusy) {
                    addUserSheet._submitted = false
                    if (Backend.usersError.length === 0) {
                        addUserSheet.clearPasswords()
                        addUserSheet.close() } } } }
        Component.onCompleted: {
            addUserSheet.parent = root.Window.contentItem
            addUserSheet.anchors.fill = addUserSheet.parent }
        Column { anchors.fill: parent; spacing: 12
                Row { spacing: 12
                    Text { text: qsTr("Full name"); color: Theme.text; width: 118
                           horizontalAlignment: Text.AlignRight
                           anchors.verticalCenter: parent.verticalCenter
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize }
                    Rectangle { width: 232; height: 30; radius: 15
                        color: Theme.capsule; border.width: 1
                        border.color: auName.activeFocus ? Theme.focusRing
                                                      : Theme.hairline
                        opacity: 1
                        TextInput { id: auName; anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            verticalAlignment: TextInput.AlignVCenter
                            clip: true; enabled: true
                            echoMode: TextInput.Normal
                            color: Theme.text; font.family: Theme.font
                            font.pixelSize: Theme.fontSize }
                        Text { visible: auName.text.length === 0
                            anchors.left: parent.left
                            anchors.leftMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Full name"); color: Theme.muted
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize } } }
                Row { spacing: 12
                    Text { text: qsTr("Account name"); color: Theme.text; width: 118
                           horizontalAlignment: Text.AlignRight
                           anchors.verticalCenter: parent.verticalCenter
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize }
                    Rectangle { width: 232; height: 30; radius: 15
                        color: Theme.capsule; border.width: 1
                        border.color: auAcct.activeFocus ? Theme.focusRing
                                                      : Theme.hairline
                        opacity: 1
                        TextInput { id: auAcct; anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            verticalAlignment: TextInput.AlignVCenter
                            clip: true; enabled: true
                            echoMode: TextInput.Normal
                            color: Theme.text; font.family: Theme.font
                            font.pixelSize: Theme.fontSize }
                        Text { visible: auAcct.text.length === 0
                            anchors.left: parent.left
                            anchors.leftMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Account name"); color: Theme.muted
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize } } }
                Row { spacing: 12
                    Text { text: qsTr("Password"); color: Theme.text; width: 118
                           horizontalAlignment: Text.AlignRight
                           anchors.verticalCenter: parent.verticalCenter
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize }
                    Rectangle { width: 232; height: 30; radius: 15
                        color: Theme.capsule; border.width: 1
                        border.color: auPw.activeFocus ? Theme.focusRing
                                                      : Theme.hairline
                        opacity: 1
                        TextInput { id: auPw; anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            verticalAlignment: TextInput.AlignVCenter
                            clip: true; enabled: true
                            echoMode: TextInput.Password
                            color: Theme.text; font.family: Theme.font
                            font.pixelSize: Theme.fontSize }
                        Text { visible: auPw.text.length === 0
                            anchors.left: parent.left
                            anchors.leftMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Password"); color: Theme.muted
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize } } }
                Row { spacing: 12
                    Text { text: qsTr("Verify"); color: Theme.text; width: 118
                           horizontalAlignment: Text.AlignRight
                           anchors.verticalCenter: parent.verticalCenter
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize }
                    Rectangle { width: 232; height: 30; radius: 15
                        color: Theme.capsule; border.width: 1
                        border.color: auPw2.activeFocus ? Theme.focusRing
                                                      : Theme.hairline
                        opacity: 1
                        TextInput { id: auPw2; anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            verticalAlignment: TextInput.AlignVCenter
                            clip: true; enabled: true
                            echoMode: TextInput.Password
                            color: Theme.text; font.family: Theme.font
                            font.pixelSize: Theme.fontSize }
                        Text { visible: auPw2.text.length === 0
                            anchors.left: parent.left
                            anchors.leftMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Password"); color: Theme.muted
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize } } }
            Text { width: parent.width; wrapMode: Text.WordWrap
                   text: qsTr("Administrator approval may be asked. The password is passed to chpasswd in a private file and is not saved by Settings.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout; lineHeight: 1.18 }
            BackendError { message: Backend.usersError }
            Row { anchors.right: parent.right; spacing: 10
                GlassButton { label: qsTr("Cancel")
                              onClicked: {
                                  addUserSheet._submitted = false
                                  auPw.text = ""; auPw2.text = ""
                                  addUserSheet.close() } }
                GlassButton { label: Backend.usersBusy
                                     && addUserSheet._submitted
                                     ? qsTr("Working…")
                                     : qsTr("Create User")
                              primary: true
                              enabled: auAcct.text.length > 0
                                       && auPw.text.length > 0
                                       && auPw.text === auPw2.text
                                       && !Backend.usersBusy
                              onClicked: {
                                  addUserSheet._submitted = true
                                  Backend.addUser(auName.text.trim(),
                                                  auAcct.text.trim(),
                                                  auPw.text) } } } } }
    GlassSheet { id: changePwSheet; title: qsTr("Change Password")
        sheetWidth: 460; sheetHeight: 316
        property bool _submitted: false
        function clearPasswords() {
            cpNew.text = ""; cpNew2.text = "" }
        onCancelled: { changePwSheet._submitted = false
                       changePwSheet.clearPasswords() }
        Connections { target: Backend
            function onUsersChanged() {
                if (changePwSheet._submitted
                        && !Backend.usersBusy) {
                    changePwSheet._submitted = false
                    if (Backend.usersError.length === 0) {
                        changePwSheet.clearPasswords()
                        changePwSheet.close() } } } }
        Component.onCompleted: {
            changePwSheet.parent = root.Window.contentItem
            changePwSheet.anchors.fill = changePwSheet.parent }
        Column { anchors.fill: parent; spacing: 12
                Row { spacing: 12
                    Text { text: qsTr("New password"); color: Theme.text; width: 118
                           horizontalAlignment: Text.AlignRight
                           anchors.verticalCenter: parent.verticalCenter
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize }
                    Rectangle { width: 232; height: 30; radius: 15
                        color: Theme.capsule; border.width: 1
                        border.color: cpNew.activeFocus ? Theme.focusRing
                                                      : Theme.hairline
                        opacity: 1
                        TextInput { id: cpNew; anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            verticalAlignment: TextInput.AlignVCenter
                            clip: true; enabled: true
                            echoMode: TextInput.Password
                            color: Theme.text; font.family: Theme.font
                            font.pixelSize: Theme.fontSize }
                        Text { visible: cpNew.text.length === 0
                            anchors.left: parent.left
                            anchors.leftMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Password"); color: Theme.muted
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize } } }
                Row { spacing: 12
                    Text { text: qsTr("Verify"); color: Theme.text; width: 118
                           horizontalAlignment: Text.AlignRight
                           anchors.verticalCenter: parent.verticalCenter
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize }
                    Rectangle { width: 232; height: 30; radius: 15
                        color: Theme.capsule; border.width: 1
                        border.color: cpNew2.activeFocus ? Theme.focusRing
                                                      : Theme.hairline
                        opacity: 1
                        TextInput { id: cpNew2; anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            verticalAlignment: TextInput.AlignVCenter
                            clip: true; enabled: true
                            echoMode: TextInput.Password
                            color: Theme.text; font.family: Theme.font
                            font.pixelSize: Theme.fontSize }
                        Text { visible: cpNew2.text.length === 0
                            anchors.left: parent.left
                            anchors.leftMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Password"); color: Theme.muted
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize } } }
            Text { width: parent.width; wrapMode: Text.WordWrap
                   text: qsTr("Administrator approval replaces the current-password check. The new password is passed to chpasswd in a private file and is not saved by Settings.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout; lineHeight: 1.18 }
            BackendError { message: Backend.usersError }
            Row { anchors.right: parent.right; spacing: 10
                GlassButton { label: qsTr("Cancel")
                              onClicked: {
                                  changePwSheet._submitted = false
                                  cpNew.text = ""; cpNew2.text = ""
                                  changePwSheet.close() } }
                GlassButton { label: Backend.usersBusy
                                     && changePwSheet._submitted
                                     ? qsTr("Working…")
                                     : qsTr("Change Password")
                              primary: true
                              enabled: cpNew.text.length > 0
                                       && cpNew.text === cpNew2.text
                                       && !Backend.usersBusy
                              onClicked: {
                                  changePwSheet._submitted = true
                                  Backend.changePassword(cpNew.text) } } } } }
}
