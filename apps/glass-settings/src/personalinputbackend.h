#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QString>

class QQmlEngine;
class QJSEngine;

// Personal + Input rows that SettingsBackend does not cover yet,
// kept in their own file pair so the shared backend stays untouched
// while other pane work lands in it. Every row here is a real store
// another program reads, confirmed by re-reading after the write:
//
//   Desktop & Dock / Hot Corners -> kwinrc ([Plugins] minimise
//     effect, [Windows] titlebar double-click + electric-border
//     tiling, [ElectricBorders] corners); KWin is asked to
//     reconfigure over D-Bus, otherwise it applies at next sign-in.
//   Menu Bar recent count        -> kdeglobals [RecentDocuments]
//     MaxEntries (the KDE recent-documents store).
//   Overview shortcut            -> kglobalshortcutsrc [kwin]
//     Overview binding, read-only.
//   Language & Region            -> plasma-localerc [Formats]
//     (LANG / LC_MEASUREMENT / LC_NUMERIC) + kdeglobals [Locale]
//     WeekStartDay; applies to new sessions.
//   Dictionary                   -> hunspell/mythes files under
//     /usr/share, read-only presence check.
//   Modifier keys / input source -> kcminputrc [Keyboard] xkb
//     Options swaps, LayoutList, SwitchingPolicy; KWin reconfigures.
//   Trackpad / mouse             -> kcminputrc [Libinput] device
//     sections (ClickMethod*, LeftHanded, MiddleButtonEmulation),
//     the same store the existing tap/natural/speed rows use.
//   Default printer management   -> ~/.cups/lpoptions user default
//     (lpstat -d / lpoptions -d confirm it).
//   Reset all defaults           -> [Default Applications] removed
//     from mimeapps.list; system defaults apply again.
//   Accessibility                -> kaccessrc ([Keyboard]
//     StickyKeys/SlowKeys, [Mouse] MouseKeys, [Bell] VisibleBell,
//     [ScreenReader] Enabled + an XDG autostart entry that runs
//     Orca at sign-in; turning it on fails honestly when Orca is
//     not installed) and kwinrc [Plugins] zoom/invert effects.
//   Text highlight colour        -> kdeglobals [Colors:Selection]
//     BackgroundNormal (Automatic removes the override).
//   Preferred languages          -> plasma-localerc [Translations]
//     LANGUAGE, the gettext fallback list for new sessions.
//   Announce the time            -> a systemd user timer+service
//     (glass-announce-time) speaking the hour via spd-say/espeak;
//     fails honestly when no speech tool is installed.
//   Shared folders / background  -> read-only counts from the Samba
//     usershare dir and ~/.config/systemd/user.
//   Dragging style               -> kcminputrc libinput TapAndDrag /
//     TapAndDragLock on detected trackpads (three-finger drag is
//     not a libinput feature and is refused, not faked).
//   Add printer                  -> opens the CUPS admin page.
//   Keyboard shortcuts           -> kglobalshortcutsrc bindings per
//     category; restore removes the category's custom bindings so
//     system defaults apply again.
//   Firewall block-all           -> firewalld default zone
//     (drop/block vs public, firewall-cmd) or ufw
//     DEFAULT_INPUT_POLICY in /etc/default/ufw; one pkexec,
//     confirmed by re-reading the zone/policy afterwards.
//   Secret service / Wi-Fi       -> read-only: org.freedesktop.
//     secrets owner on the session bus (busctl GetNameOwner) and
//     saved 802-11-wireless profile count (nmcli); no secret is
//     ever read.
//   Calendar system              -> kdeglobals [Locale]
//     CalendarSystem (KDE calendar apps, new sessions).
//   Search shortcut              -> kglobalshortcutsrc KRunner
//     _launch binding, read-only.
//   Added extensions             -> Dolphin/Files service menus in
//     ~/.local/share/kio/servicemenus, read-only count.
//   Tiled window margins         -> kwinrc [Tiling] padding.
//   Search private folders       -> baloofilerc [General] exclude
//     folders (Baloo/Dolphin file search; Vision Search walks the
//     filesystem and does not use the Baloo index, rows say so).
//   Rebuild search index         -> balooctl6 purge + status.
//   Backup                       -> snapper root config: list for
//     last/oldest, pkexec create for Back up now, and a system
//     timer (glass-backup.timer, one pkexec) for automatic
//     hourly/daily snapshots. Root volume from /proc/mounts.
//     Back up on battery is an ExecCondition in glass-backup
//     .service (power_supply Mains/Battery check; the marker
//     comment is the read-back, Manually keeps the service so
//     the policy survives). Notify after old backups are
//     deleted is an hourly user timer (glass-backup-watch)
//     whose script diffs the snapshot list against its state
//     file and notify-sends when numbers disappear.
//   Startup disk                 -> efibootmgr BootNext (one-time
//     next boot, one pkexec, re-read confirmed); not-EFI or a
//     missing efibootmgr shows as Not available with its error.
//   All passwords                -> secret-service collection/item
//     counts over D-Bus (busctl); nothing is unlocked or read.
//   Archive unused apps          -> monthly systemd user timer
//     running flatpak uninstall --user --unused.
//   Standard function keys       -> hid_apple fnmode sysfs +
//     /etc/modprobe.d persistence (Apple keyboards only; absent
//     driver fails honestly).
//   Reset all settings           -> clears the two QSettings stores
//     Export/Import use (Settings-local + shared personalisation);
//     KDE/system config and files are untouched, row says so.
//   Network reset                -> nmcli connection delete for
//     every saved profile, confirmed by re-listing.
//   Cast / mirror targets        -> avahi-browse discovery of
//     _googlecast._tcp / _airplay._tcp services, read-only;
//     missing avahi-browse says so instead of "none found".
//   Automation                   -> read-only counts of systemd
//     user units, Files service menus and login items -- the
//     things that run or act without being opened by hand.
//   Import / Export passwords    -> opens the installed vault
//     manager (kwalletmanager / seahorse / gnome-secrets), where
//     encrypted export lives; none installed fails honestly.
//   Import settings              -> applies the file Export settings
//     writes (~/Documents/vision-settings-export.txt) back into
//     the two QSettings stores it was dumped from.
//   Colour filters / zoom style  -> kwinrc [Plugins]
//     colorblindnesscorrectionEnabled, zoomEnabled /
//     magnifierEnabled (mutually exclusive), [Effect-zoom]
//     EnableFocusTracking, ScrollGestureModKeys (Meta+Ctrl, empty
//     disables) and ZoomFactor (the per-press step, 1.05-2.0).
//   Group / separate Spaces      -> kwinrc [Windows]
//     AutogroupSimilarWindows; per-output virtual desktops
//     ([Desktops] perOutputVirtualDesktops + [Windows]
//     PerOutputVirtualDesktops, KWin 6.7+; older KWin ignores
//     both keys and the row says so).
//   Overview gesture / pinch     -> kwinrc [Plugins]
//     overviewEnabled (four-finger swipe up is KWin's binding;
//     off disables Overview) and zoomEnabled (three-finger
//     pinch is the zoom effect's gesture).
//   Per-app settings             -> read-only count of KWin
//     window rules in kwinrulesrc.
//   Ignore trackpad with mouse   -> a systemd user timer
//     (glass-trackpad-guard, 20s) whose script sets the
//     trackpad's kcminputrc [Libinput] Enabled=false while a
//     mouse is present in /proc/bus/input/devices, true
//     otherwise, then asks KWin to reconfigure. Off removes
//     the timer and restores Enabled=true.
//   Transfer / erase             -> opens glass-installer, where
//     migration and erase live; fails honestly when absent.
//   AutoFill passwords           -> kwalletrc [Wallet] Enabled,
//     the KDE Wallet subsystem apps read saved passwords from
//     (already-open wallets stay open until sign-out).
//   Paired devices / pair        -> bluetoothctl paired list,
//     read-only; pairing opens the Bluetooth wizard or this
//     app's Bluetooth pane, where pairing actually happens.
//   App Expose gesture           -> kwinrc [Plugins]
//     presentwindowsEnabled (four-finger swipe down is KWin's
//     Present Windows binding; off disables the effect).
//   Developer mode               -> kernel.yama.ptrace_scope
//     (0 = debuggers may inspect your apps, 1 = restricted),
//     live via pkexec plus /etc/sysctl.d persistence.
//   Account sign-in              -> opens the system account
//     manager (KAccounts / GNOME Online Accounts); no password
//     is collected here, absent manager fails honestly.
//   Show windows from an app     -> kwinrc [TabBox]
//     ApplicationsMode (0 = every window, 1 = one per app in
//     the window switcher).
//   Regulatory information       -> cfg80211 wireless region
//     from /sys/module/cfg80211, read-only.
//   Receive from (nearby)        -> BlueZ OBEX user service
//     plus controller discoverable/timeout (bluetoothctl):
//     Contacts Only = receiving on, not discoverable; Everyone
//     for 10 Minutes = discoverable with a 600s timeout; No
//     One = receiving off and not discoverable.
//   Translation languages        -> tesseract language data in
//     /usr/share/tessdata, read-only list.
//   Add backup disk              -> opens the Disks app, where
//     volumes are prepared; snapshots stay on the root volume.
//   Prefer tabs                  -> dolphinrc [General]
//     OpenExternallyCalledFolderInNewTab (Dolphin opens folders
//     requested by other apps in a tab of the existing window).
//   Close windows on quit        -> ksmserverrc [General]
//     loginMode (emptySession = windows are not restored at the
//     next sign-in; restorePreviousLogout = they are).
//   Auto time zone / manual time -> a system timer
//     (glass-autotz, 6h) whose root script asks ipapi.co for
//     the network (IP) location's zone, validates it against
//     the zoneinfo tree and timedatectl set-timezone's it;
//     manual set is timedatectl set-ntp false + set-time in
//     one pkexec, confirmed by NTP re-reading off.
//   Download dictionaries        -> pkexec pacman -S the
//     official English hunspell + mythes packages when the
//     files are missing (Hindi/Marathi have no official Arch
//     package and are reported, not faked).
//   Device profiles              -> profile files installed
//     into /etc/vision/profiles (validated as carrying a
//     PayloadType/PayloadOrganization, one pkexec); Profiles/
//     Enrolment/Managed-by read those files live. No
//     enrolment agent applies payloads yet, rows say so.
//   Restore a backup             -> pkexec snapper rollback
//     of the chosen snapshot; it takes effect at the next
//     restart. Exclude folders stays pending: snapper
//     snapshots the whole root volume.
//   Switch to a Space            -> kwinrc [TabBox] DesktopMode
//     (0 = window switcher includes windows from every Space and
//     switching to one switches to its Space; 1 = current Space
//     only).
//   Internet Accounts            -> the account files Glass Mail
//     (account.json) and Glass Calendar (caldav.json) read from
//     their app-data folders. Settings writes identity + server
//     only, never a password: Calendar asks for it in its own
//     Accounts sheet and then syncs; Mail has no IMAP transport
//     yet and the row says so. Changing an existing Calendar
//     identity is refused here (Calendar detaches synced events
//     safely when it does it). Reminders writes that same
//     Calendar account: Glass Calendar syncs VTODO with VEVENT,
//     so reminders sync there (Glass Reminders does not read
//     them yet and the row says so). Contacts/Notes write a
//     vdirsyncer pair (CardDAV / CalDAV VJOURNAL) into
//     ~/.config/vdirsyncer/config plus an hourly user timer;
//     the password is fetched from the system keyring with
//     secret-tool (never collected here), first-run collection
//     discovery is the user's `vdirsyncer discover`, and the
//     synced folder is not read by Glass Contacts/Notes yet --
//     rows and status say all of that. Missing vdirsyncer or
//     secret-tool fails honestly, nothing is written.
//   Shared clipboard / phone     -> KDE Connect per-device plugin
//     notifications / Handoff      switches in
//     ~/.config/kdeconnect/<device>/config [Plugins]
//     (kdeconnect_clipboardEnabled /
//     kdeconnect_notificationsEnabled / kdeconnect_shareEnabled;
//     absent = enabled, KDE Connect's default). Paired devices
//     are the subdirs carrying a config or certificate.pem; the
//     row reads on when any paired device has the plugin on and
//     a toggle writes every paired device, then restarts
//     kdeconnectd best-effort when it is running. No paired
//     device fails honestly (pair the phone in KDE Connect
//     first); the phone-side plugin must also be on. Handoff is
//     file/link sharing to a paired device, not app-state
//     handoff.
//   AirPlay receiver             -> a systemd user service
//     (glass-airplay) running UxPlay, the open-source AirPlay
//     mirror/audio receiver. Allow-from maps to UxPlay's
//     -restrict (only device IDs listed with allow lines in
//     ~/.uxplayrc may connect; an empty list blocks everyone)
//     vs no restriction (anyone on this network; UxPlay has no
//     peer-to-peer mode, so there is no "Everyone" beyond the
//     network). Require-password maps to -pin: a one-time PIN
//     UxPlay prints to its terminal output, i.e. the service
//     journal (journalctl --user -u glass-airplay). UxPlay is
//     AUR-only on Arch, so enabling without it installed fails
//     honestly; the unit file itself is the read-back store for
//     the allow/PIN choices while the receiver is off.
//   Warranty                     -> proof-of-purchase files the
//     user adds are copied to ~/Documents/Vision Care/ and read
//     back for the coverage row (no Vision Care cover record
//     exists, so nothing claims cover). The reminder is a
//     monthly user timer (glass-warranty-remind) that notifies
//     30 days before the proof date's yearly anniversary; cover
//     length is not recorded and the row says so. Check
//     coverage / Repair & service read that same proof file
//     plus hostname and the DMI serial, and state plainly that
//     no Vision Care backend or service network exists to look
//     anything up with -- the proof + serial are what a seller
//     or manufacturer would ask for.
//   Target disk mode             -> read-only USB gadget
//     controller detection in /sys/class/udc. A controller
//     being present is named, never claimed as a working
//     target-disk mode (no gadget is configured here).
//   AutoFill summary / manager   -> the shared customize/
//     autofill-* choices summarised for Set up AutoFill; the
//     autofill-manager picker is respected by Open Passwords
//     (glass-passwords when chosen and installed, honest
//     error when absent; system keyring opens kwalletmanager /
//     seahorse / gnome-secrets as before). Contact e-mail
//     completion and verification-code copying are enforced
//     by the shell (see shell consumers).
//   Share passwords              -> the vault is per-user and
//     nothing is shared; other local accounts are counted
//     from /etc/passwd (uid >= 1000, nobody excluded).
//   Headphone accommodations     -> a PipeWire filter-chain
//     sink ("Vision Headphones", presence-lift biquad EQ) in
//     ~/.config/pipewire/pipewire.conf.d; toggling restarts
//     the user audio stack and rolls the file back if PipeWire
//     does not come back active. The user selects the sink as
//     output; nothing reroutes audio behind their back.
//   Screen Time share            -> a weekly systemd user
//     timer (glass-screen-time-share) that sends the top
//     CPU-time programs (the same /proc source as the usage
//     graphs) to the first reachable paired phone via
//     kdeconnect-cli --ping-msg. No kdeconnect-cli = enabling
//     fails honestly; no reachable phone = the run sends
//     nothing.
//   Live captions                -> a user service
//     (glass-live-captions) recording the default sink's
//     monitor in ~6s chunks with parec, transcribing on-device
//     with whisper-cli + a ggml model (the shell dictation
//     convention) and showing each chunk as a replacing
//     notification. Missing whisper-cli/model/parec/pactl/
//     notify-send fails honestly; captions lag by a chunk and
//     the row says so.
//   Head pointer                 -> eviacam (head-tracking
//     pointer) autostart entry + immediate launch; absent
//     eviacam or no camera (/dev/video*) fails honestly.
//   AutoFill credit cards        -> the browser's own switch:
//     Firefox extensions.formautofill.creditCards.enabled in
//     each profile's user.js and Chromium/Chrome
//     autofill.credit_card_enabled in Preferences. No browser
//     profile found fails honestly; applies at next browser
//     start (Chromium rewrites Preferences on exit).
//   AutoFill passkeys            -> Firefox's WebAuthn switch
//     (security.webauth.webauthn in each profile's user.js);
//     off stops passkey prompts and security-key sign-in in
//     Firefox alike, and the row says so. Chromium exposes no
//     equivalent profile switch, so a Chromium-only computer
//     fails honestly instead of faking coverage.
//   Backup exclude folders       -> read-only detection: only
//     folders on their own Btrfs subvolume are left out of a
//     snapper root snapshot; the row lists the subvolume
//     mountpoints /proc/mounts actually reports.
//   Diagnostics & usage data     -> a weekly user timer
//     (glass-diagnostics) writing a local report (system,
//     failed units, recent journal errors, disk/memory) into
//     Documents/Vision Diagnostics for the user to review or
//     share by hand. Nothing is uploaded; no sender exists
//     and the row says so.
//   Family location sharing      -> a 15-minute user timer
//     (glass-family-location) asking GeoClue
//     (geoclue-where-am-i) for a fix and writing it to
//     /var/lib/vision/family/<user>/location.json (directory
//     created once via pkexec, file world-readable) so other
//     local accounts on this computer can read it. No cloud
//     family service exists and the row says so; turning it
//     off deletes the shared file.
//   Family purchase sharing      -> a daily user timer
//     (glass-family-purchases) writing the user Flatpak app
//     library (id/name/version) to purchases.json beside the
//     location file; Store shows other accounts' shared
//     libraries on Installed. Vision apps are free -- there
//     is no payment account to share, and the row says so.
//   Family subscription sharing  -> a daily user timer
//     (glass-family-subscriptions) writing the user Flatpak
//     remotes (name/url, the app sources this account
//     follows for updates) to subscriptions.json; Store
//     lists them beside shared libraries. No paid
//     subscription service exists on Vision.
//   Function (fn) modifier       -> a managed keyd config
//     (/etc/keyd/vision-fn.conf, written via pkexec): fn as
//     Control (leftcontrol) or No Action (noop); Function
//     removes the managed file. keyd is enabled/restarted
//     only when a mapping is chosen; absent keyd/pkexec
//     fails honestly. Keyboards whose fn never reaches the
//     OS (firmware-only) are unaffected, row says so.
//   Accessibility Shortcut       -> how the shell panel is
//     actually opened (Search "Open Accessibility Shortcuts",
//     plus the menu-bar icon when that Menu Bar row is on);
//     no triple-press power key or Option-Command-F5 binding
//     is implemented and the row says so.
//
// No fake state: a write that does not re-read as written, a device
// that is not present, or a tool that fails sets `error` verbatim
// and the row keeps showing the confirmed value.
class PersonalInputBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(PersonalInput)
    QML_SINGLETON
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    // Desktop & Dock / Menu Bar / Overview (kwinrc, kdeglobals,
    // kglobalshortcutsrc). Values are the pane's picker labels.
    Q_PROPERTY(QString minimiseEffect READ minimiseEffect NOTIFY changed)
    Q_PROPERTY(QString titlebarDoubleClick READ titlebarDoubleClick
               NOTIFY changed)
    Q_PROPERTY(bool tiling READ tiling NOTIFY changed)
    Q_PROPERTY(QString recentMax READ recentMax NOTIFY changed)
    Q_PROPERTY(QString overviewShortcut READ overviewShortcut
               NOTIFY changed)
    Q_PROPERTY(QString hotCornerTopLeft READ hotCornerTopLeft
               NOTIFY changed)
    Q_PROPERTY(QString hotCornerTopRight READ hotCornerTopRight
               NOTIFY changed)
    Q_PROPERTY(QString hotCornerBottomLeft READ hotCornerBottomLeft
               NOTIFY changed)
    Q_PROPERTY(QString hotCornerBottomRight READ hotCornerBottomRight
               NOTIFY changed)
    // Language & Region (plasma-localerc / kdeglobals [Locale]).
    Q_PROPERTY(QString localeRegion READ localeRegion NOTIFY changed)
    Q_PROPERTY(QString localeTemperature READ localeTemperature
               NOTIFY changed)
    Q_PROPERTY(QString localeMeasurement READ localeMeasurement
               NOTIFY changed)
    Q_PROPERTY(QString localeFirstDay READ localeFirstDay NOTIFY changed)
    Q_PROPERTY(QString localeNumberFormat READ localeNumberFormat
               NOTIFY changed)
    // Dictionary presence (hunspell / mythes on disk).
    Q_PROPERTY(QString dictEnglish READ dictEnglish NOTIFY changed)
    Q_PROPERTY(QString dictHindi READ dictHindi NOTIFY changed)
    Q_PROPERTY(QString dictMarathi READ dictMarathi NOTIFY changed)
    Q_PROPERTY(QString thesaurus READ thesaurus NOTIFY changed)
    // Keyboard (kcminputrc [Keyboard]).
    Q_PROPERTY(QString modifierControl READ modifierControl
               NOTIFY changed)
    Q_PROPERTY(QString modifierOption READ modifierOption NOTIFY changed)
    Q_PROPERTY(QString modifierCommand READ modifierCommand
               NOTIFY changed)
    Q_PROPERTY(bool autoSwitchLayout READ autoSwitchLayout
               NOTIFY changed)
    Q_PROPERTY(QString inputLayouts READ inputLayouts NOTIFY changed)
    // Trackpad / mouse (kcminputrc [Libinput] device sections).
    Q_PROPERTY(QString trackpadSecondary READ trackpadSecondary
               NOTIFY changed)
    Q_PROPERTY(QString mouseSide READ mouseSide NOTIFY changed)
    Q_PROPERTY(bool middleEmulation READ middleEmulation NOTIFY changed)
    // Printers (~/.cups/lpoptions user default).
    Q_PROPERTY(bool manageDefaultPrinter READ manageDefaultPrinter
               NOTIFY changed)
    // Accessibility (kaccessrc / kwinrc effects / Orca autostart).
    Q_PROPERTY(bool stickyKeys READ stickyKeys NOTIFY changed)
    Q_PROPERTY(bool slowKeys READ slowKeys NOTIFY changed)
    Q_PROPERTY(bool mouseKeys READ mouseKeys NOTIFY changed)
    Q_PROPERTY(bool flashAlerts READ flashAlerts NOTIFY changed)
    Q_PROPERTY(bool zoomEffect READ zoomEffect NOTIFY changed)
    Q_PROPERTY(bool invertColours READ invertColours NOTIFY changed)
    Q_PROPERTY(bool screenReader READ screenReader NOTIFY changed)
    Q_PROPERTY(bool announceTime READ announceTime NOTIFY changed)
    // Appearance / language / read-only system counts.
    Q_PROPERTY(QString textHighlight READ textHighlight NOTIFY changed)
    Q_PROPERTY(QString preferredLanguages READ preferredLanguages
               NOTIFY changed)
    Q_PROPERTY(QString sharedFolders READ sharedFolders NOTIFY changed)
    Q_PROPERTY(QString backgroundServices READ backgroundServices
               NOTIFY changed)
    // Input: dragging style + detected mice.
    Q_PROPERTY(bool firewallBlockAll READ firewallBlockAll
               NOTIFY changed)
    Q_PROPERTY(QString calendarSystem READ calendarSystem
               NOTIFY changed)
    Q_PROPERTY(QString searchShortcut READ searchShortcut
               NOTIFY changed)
    Q_PROPERTY(QString addedExtensions READ addedExtensions
               NOTIFY changed)
    Q_PROPERTY(bool tiledMargins READ tiledMargins NOTIFY changed)
    Q_PROPERTY(QString privateFolders READ privateFolders
               NOTIFY changed)
    Q_PROPERTY(QString backupAuto READ backupAuto NOTIFY changed)
    Q_PROPERTY(bool backupOnBattery READ backupOnBattery
               NOTIFY changed)
    Q_PROPERTY(bool backupNotifyOldDeleted
               READ backupNotifyOldDeleted NOTIFY changed)
    Q_PROPERTY(QString lastBackup READ lastBackup NOTIFY changed)
    Q_PROPERTY(QString oldestBackup READ oldestBackup
               NOTIFY changed)
    Q_PROPERTY(QString rootVolume READ rootVolume NOTIFY changed)
    Q_PROPERTY(QStringList efiBootOptions READ efiBootOptions
               NOTIFY changed)
    Q_PROPERTY(QString efiBootNext READ efiBootNext NOTIFY changed)
    Q_PROPERTY(QString secretCollections READ secretCollections
               NOTIFY changed)
    Q_PROPERTY(bool archiveUnused READ archiveUnused NOTIFY changed)
    Q_PROPERTY(bool fnStandardKeys READ fnStandardKeys
               NOTIFY changed)
    Q_PROPERTY(QString secretService READ secretService NOTIFY changed)
    Q_PROPERTY(QString wifiProfiles READ wifiProfiles NOTIFY changed)
    // Passwords & Keys > Deleted: count in glass-passwords'
    // deleted.json (titles/secrets are not read here).
    Q_PROPERTY(QString deletedPasswords READ deletedPasswords
               NOTIFY changed)
    Q_PROPERTY(QString dragStyle READ dragStyle NOTIFY changed)
    Q_PROPERTY(QString mouseDevices READ mouseDevices NOTIFY changed)
    Q_PROPERTY(QString castTargets READ castTargets NOTIFY changed)
    Q_PROPERTY(QString automationSummary READ automationSummary
               NOTIFY changed)
    // KWin effects / window behaviour (kwinrc) + trackpad guard.
    Q_PROPERTY(bool colourFilters READ colourFilters NOTIFY changed)
    Q_PROPERTY(bool zoomFocusTracking READ zoomFocusTracking
               NOTIFY changed)
    Q_PROPERTY(bool zoomScrollGesture READ zoomScrollGesture
               NOTIFY changed)
    Q_PROPERTY(QString zoomStyle READ zoomStyle NOTIFY changed)
    Q_PROPERTY(double zoomStep READ zoomStep NOTIFY changed)
    Q_PROPERTY(bool groupWindows READ groupWindows NOTIFY changed)
    Q_PROPERTY(bool separateSpaces READ separateSpaces NOTIFY changed)
    Q_PROPERTY(QString overviewGesture READ overviewGesture
               NOTIFY changed)
    Q_PROPERTY(QString perAppRules READ perAppRules NOTIFY changed)
    Q_PROPERTY(bool trackpadGuard READ trackpadGuard NOTIFY changed)
    // Wallet / Bluetooth / gestures / developer / nearby rows.
    Q_PROPERTY(bool walletFill READ walletFill NOTIFY changed)
    // KDE Connect plugins (per paired device, see header).
    Q_PROPERTY(bool sharedClipboard READ sharedClipboard
               NOTIFY changed)
    Q_PROPERTY(bool phoneNotifications READ phoneNotifications
               NOTIFY changed)
    Q_PROPERTY(bool handoffShare READ handoffShare NOTIFY changed)
    Q_PROPERTY(QString pairedDevices READ pairedDevices NOTIFY changed)
    Q_PROPERTY(QString appExpose READ appExpose NOTIFY changed)
    Q_PROPERTY(bool developerMode READ developerMode NOTIFY changed)
    Q_PROPERTY(QString showWindowsMode READ showWindowsMode
               NOTIFY changed)
    Q_PROPERTY(QString regulatoryInfo READ regulatoryInfo
               NOTIFY changed)
    Q_PROPERTY(QString translationLanguages
               READ translationLanguages NOTIFY changed)
    // Desktop & Dock windows/Spaces (dolphinrc / ksmserverrc /
    // kwinrc [TabBox], see header).
    Q_PROPERTY(bool preferTabs READ preferTabs NOTIFY changed)
    Q_PROPERTY(bool closeWindowsOnQuit READ closeWindowsOnQuit
               NOTIFY changed)
    Q_PROPERTY(bool switchToSpace READ switchToSpace NOTIFY changed)
    // General subpages (see header): auto time zone timer,
    // device profiles on disk, snapshot restore picker.
    Q_PROPERTY(bool autoTimeZone READ autoTimeZone NOTIFY changed)
    Q_PROPERTY(QString deviceProfiles READ deviceProfiles
               NOTIFY changed)
    Q_PROPERTY(QString enrolmentStatus READ enrolmentStatus
               NOTIFY changed)
    Q_PROPERTY(QString managedBy READ managedBy NOTIFY changed)
    Q_PROPERTY(QStringList snapshotOptions READ snapshotOptions
               NOTIFY changed)
    Q_PROPERTY(QString snapshotRestore READ snapshotRestore
               NOTIFY changed)
    // Internet Accounts summary + Warranty (see header).
    Q_PROPERTY(QString accountSummary READ accountSummary
               NOTIFY changed)
    Q_PROPERTY(QString warrantyCoverage READ warrantyCoverage
               NOTIFY changed)
    Q_PROPERTY(bool warrantyRemind READ warrantyRemind
               NOTIFY changed)
    // AirPlay receiver (glass-airplay user unit, see header).
    Q_PROPERTY(bool airplayReceiver READ airplayReceiver
               NOTIFY changed)
    Q_PROPERTY(QString airplayAllow READ airplayAllow
               NOTIFY changed)
    Q_PROPERTY(bool airplayRequirePin READ airplayRequirePin
               NOTIFY changed)
    Q_PROPERTY(QString verificationCodes READ verificationCodes
               NOTIFY changed)
    // Former "Backend pending" info rows, now real detection /
    // honest summaries (see header): target disk (UDC),
    // warranty check/repair, AutoFill summary, password
    // sharing, Accessibility Shortcut mechanism.
    Q_PROPERTY(QString targetDiskMode READ targetDiskMode
               NOTIFY changed)
    Q_PROPERTY(QString warrantyCheck READ warrantyCheck
               NOTIFY changed)
    Q_PROPERTY(QString warrantyRepair READ warrantyRepair
               NOTIFY changed)
    Q_PROPERTY(QString autofillSummary READ autofillSummary
               NOTIFY changed)
    Q_PROPERTY(QString passwordSharing READ passwordSharing
               NOTIFY changed)
    Q_PROPERTY(QString accessibilityShortcut
               READ accessibilityShortcut NOTIFY changed)
    Q_PROPERTY(bool headphoneAccommodations
               READ headphoneAccommodations NOTIFY changed)
    Q_PROPERTY(bool screenTimeShare READ screenTimeShare
               NOTIFY changed)
    // Pending-reduction pass (see header): live captions
    // service, eviacam head pointer, browser credit-card
    // AutoFill, backup subvolume detection, local diagnostics
    // report timer, family location file for local accounts.
    Q_PROPERTY(bool liveCaptions READ liveCaptions
               NOTIFY changed)
    Q_PROPERTY(bool headPointer READ headPointer NOTIFY changed)
    Q_PROPERTY(bool autofillCards READ autofillCards
               NOTIFY changed)
    Q_PROPERTY(QString backupExcludeFolders
               READ backupExcludeFolders NOTIFY changed)
    Q_PROPERTY(bool diagnosticsReport READ diagnosticsReport
               NOTIFY changed)
    Q_PROPERTY(bool familyLocationSharing
               READ familyLocationSharing NOTIFY changed)
    // Last pending rows, now wired (see header): Firefox
    // WebAuthn switch, family purchase/subscription files,
    // keyd fn remap. Hold-Option tiling is shell-enforced.
    Q_PROPERTY(bool autofillPasskeys READ autofillPasskeys
               NOTIFY changed)
    Q_PROPERTY(bool familyPurchaseSharing
               READ familyPurchaseSharing NOTIFY changed)
    Q_PROPERTY(bool familySubscriptionSharing
               READ familySubscriptionSharing NOTIFY changed)
    Q_PROPERTY(QString fnKeyAction READ fnKeyAction
               NOTIFY changed)
public:
    // Qt prefers a public default constructor over create(). Require a
    // parent argument on the synchronous path to keep it out of QML.
    explicit PersonalInputBackend(QObject* parent);
    // QML singleton factory: the pane-facing instance must NOT run
    // readAll()'s ~17 synchronous subprocess probes on the GUI
    // thread at first access -- that was the Settings open lag
    // (blank content while the ctor blocked first paint, Dec 23).
    // It starts empty and the existing worker-thread refresh()
    // delivers real state via changed(). Direct construction
    // (tests, worker snapshots) keeps the synchronous read.
    static PersonalInputBackend* create(QQmlEngine* engine,
                                        QJSEngine* scriptEngine);
private:
    struct DeferInitialRead {};
    explicit PersonalInputBackend(DeferInitialRead);
public:

    QString error() const { return m_error; }
    QString status() const { return m_status; }
    QString minimiseEffect() const { return m_minimiseEffect; }
    QString titlebarDoubleClick() const { return m_titlebarDoubleClick; }
    bool tiling() const { return m_tiling; }
    QString recentMax() const { return m_recentMax; }
    QString overviewShortcut() const { return m_overviewShortcut; }
    QString hotCornerTopLeft() const { return m_hotCorners[0]; }
    QString hotCornerTopRight() const { return m_hotCorners[1]; }
    QString hotCornerBottomLeft() const { return m_hotCorners[2]; }
    QString hotCornerBottomRight() const { return m_hotCorners[3]; }
    QString localeRegion() const { return m_localeRegion; }
    QString localeTemperature() const { return m_localeTemperature; }
    QString localeMeasurement() const { return m_localeMeasurement; }
    QString localeFirstDay() const { return m_localeFirstDay; }
    QString localeNumberFormat() const { return m_localeNumberFormat; }
    QString dictEnglish() const { return m_dictEnglish; }
    QString dictHindi() const { return m_dictHindi; }
    QString dictMarathi() const { return m_dictMarathi; }
    QString thesaurus() const { return m_thesaurus; }
    QString modifierControl() const { return m_modifierControl; }
    QString modifierOption() const { return m_modifierOption; }
    QString modifierCommand() const { return m_modifierCommand; }
    bool autoSwitchLayout() const { return m_autoSwitchLayout; }
    QString inputLayouts() const { return m_inputLayouts; }
    QString trackpadSecondary() const { return m_trackpadSecondary; }
    QString mouseSide() const { return m_mouseSide; }
    bool middleEmulation() const { return m_middleEmulation; }
    bool manageDefaultPrinter() const { return m_manageDefaultPrinter; }
    bool stickyKeys() const { return m_stickyKeys; }
    bool slowKeys() const { return m_slowKeys; }
    bool mouseKeys() const { return m_mouseKeys; }
    bool flashAlerts() const { return m_flashAlerts; }
    bool zoomEffect() const { return m_zoomEffect; }
    bool invertColours() const { return m_invertColours; }
    bool screenReader() const { return m_screenReader; }
    bool announceTime() const { return m_announceTime; }
    QString textHighlight() const { return m_textHighlight; }
    QString preferredLanguages() const { return m_preferredLanguages; }
    QString sharedFolders() const { return m_sharedFolders; }
    QString backgroundServices() const { return m_backgroundServices; }
    bool firewallBlockAll() const { return m_firewallBlockAll; }
    QString calendarSystem() const { return m_calendarSystem; }
    QString searchShortcut() const { return m_searchShortcut; }
    QString addedExtensions() const { return m_addedExtensions; }
    bool tiledMargins() const { return m_tiledMargins; }
    QString privateFolders() const { return m_privateFolders; }
    QString backupAuto() const { return m_backupAuto; }
    bool backupOnBattery() const { return m_backupOnBattery; }
    bool backupNotifyOldDeleted() const {
        return m_backupNotifyOldDeleted;
    }
    QString lastBackup() const { return m_lastBackup; }
    QString oldestBackup() const { return m_oldestBackup; }
    QString rootVolume() const { return m_rootVolume; }
    QStringList efiBootOptions() const { return m_efiBootOptions; }
    QString efiBootNext() const { return m_efiBootNext; }
    QString secretCollections() const { return m_secretCollections; }
    bool archiveUnused() const { return m_archiveUnused; }
    bool fnStandardKeys() const { return m_fnStandardKeys; }
    QString secretService() const { return m_secretService; }
    QString wifiProfiles() const { return m_wifiProfiles; }
    QString deletedPasswords() const { return m_deletedPasswords; }
    QString dragStyle() const { return m_dragStyle; }
    QString castTargets() const { return m_castTargets; }
    QString automationSummary() const { return m_automationSummary; }
    QString mouseDevices() const { return m_mouseDevices; }
    bool colourFilters() const { return m_colourFilters; }
    bool zoomFocusTracking() const { return m_zoomFocusTracking; }
    bool zoomScrollGesture() const { return m_zoomScrollGesture; }
    QString zoomStyle() const { return m_zoomStyle; }
    double zoomStep() const { return m_zoomStep; }
    bool groupWindows() const { return m_groupWindows; }
    bool separateSpaces() const { return m_separateSpaces; }
    QString overviewGesture() const { return m_overviewGesture; }
    QString perAppRules() const { return m_perAppRules; }
    bool trackpadGuard() const { return m_trackpadGuard; }
    bool walletFill() const { return m_walletFill; }
    bool sharedClipboard() const { return m_sharedClipboard; }
    bool phoneNotifications() const { return m_phoneNotifications; }
    bool handoffShare() const { return m_handoffShare; }
    QString pairedDevices() const { return m_pairedDevices; }
    QString appExpose() const { return m_appExpose; }
    bool developerMode() const { return m_developerMode; }
    QString showWindowsMode() const { return m_showWindowsMode; }
    QString regulatoryInfo() const { return m_regulatoryInfo; }
    QString translationLanguages() const {
        return m_translationLanguages;
    }
    bool preferTabs() const { return m_preferTabs; }
    bool closeWindowsOnQuit() const { return m_closeWindowsOnQuit; }
    bool switchToSpace() const { return m_switchToSpace; }
    bool autoTimeZone() const { return m_autoTimeZone; }
    QString deviceProfiles() const { return m_deviceProfiles; }
    QString enrolmentStatus() const { return m_enrolmentStatus; }
    QString managedBy() const { return m_managedBy; }
    QStringList snapshotOptions() const { return m_snapshotOptions; }
    QString snapshotRestore() const { return m_snapshotRestore; }
    QString accountSummary() const { return m_accountSummary; }
    QString warrantyCoverage() const { return m_warrantyCoverage; }
    bool warrantyRemind() const { return m_warrantyRemind; }
    bool airplayReceiver() const { return m_airplayReceiver; }
    QString airplayAllow() const { return m_airplayAllow; }
    bool airplayRequirePin() const { return m_airplayRequirePin; }
    QString verificationCodes() const {
        return m_verificationCodes;
    }
    QString targetDiskMode() const { return m_targetDiskMode; }
    QString warrantyCheck() const { return m_warrantyCheck; }
    QString warrantyRepair() const { return m_warrantyRepair; }
    QString autofillSummary() const { return m_autofillSummary; }
    QString passwordSharing() const { return m_passwordSharing; }
    QString accessibilityShortcut() const {
        return m_accessibilityShortcut;
    }
    bool headphoneAccommodations() const {
        return m_headphoneAccommodations;
    }
    bool screenTimeShare() const { return m_screenTimeShare; }
    bool liveCaptions() const { return m_liveCaptions; }
    bool headPointer() const { return m_headPointer; }
    bool autofillCards() const { return m_autofillCards; }
    QString backupExcludeFolders() const {
        return m_backupExcludeFolders;
    }
    bool diagnosticsReport() const { return m_diagnosticsReport; }
    bool familyLocationSharing() const {
        return m_familyLocationSharing;
    }
    bool autofillPasskeys() const { return m_autofillPasskeys; }
    bool familyPurchaseSharing() const {
        return m_familyPurchaseSharing;
    }
    bool familySubscriptionSharing() const {
        return m_familySubscriptionSharing;
    }
    QString fnKeyAction() const { return m_fnKeyAction; }

    // Re-read every store above. Cheap file reads; called when a
    // pane that shows these rows becomes visible.
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setMinimiseEffect(const QString& label);
    Q_INVOKABLE void setTitlebarDoubleClick(const QString& label);
    Q_INVOKABLE void setTiling(bool on);
    Q_INVOKABLE void setRecentMax(const QString& label);
    // corner: "topLeft" | "topRight" | "bottomLeft" | "bottomRight"
    Q_INVOKABLE void setHotCorner(const QString& corner,
                                  const QString& label);
    Q_INVOKABLE void setLocaleRegion(const QString& label);
    Q_INVOKABLE void setLocaleTemperature(const QString& label);
    Q_INVOKABLE void setLocaleMeasurement(const QString& label);
    Q_INVOKABLE void setLocaleFirstDay(const QString& label);
    Q_INVOKABLE void setLocaleNumberFormat(const QString& label);
    // which: "control" | "option" | "command"; label is the picker
    // text ("Control", "Command (swap)", ...). Swaps are xkb
    // Options; choosing one removes conflicting swaps.
    Q_INVOKABLE void setModifier(const QString& which,
                                 const QString& label);
    Q_INVOKABLE void setAutoSwitchLayout(bool on);
    // Append a layout (picker label) to LayoutList if absent.
    Q_INVOKABLE void addInputLayout(const QString& label);
    Q_INVOKABLE void setTrackpadSecondary(const QString& label);
    Q_INVOKABLE void setMouseSide(const QString& label);
    Q_INVOKABLE void setMiddleEmulation(bool on);
    Q_INVOKABLE void setManageDefaultPrinter(bool on);
    // Remove [Default Applications] from mimeapps.list.
    Q_INVOKABLE void resetDefaultApps();
    // key: stickyKeys | slowKeys | mouseKeys | flashAlerts |
    // zoomEffect | invertColours | screenReader | announceTime.
    Q_INVOKABLE void setA11yToggle(const QString& key, bool on);
    Q_INVOKABLE void setTextHighlight(const QString& label);
    // Append a language (picker label) to LANGUAGE if absent.
    Q_INVOKABLE void addPreferredLanguage(const QString& label);
    Q_INVOKABLE void setDragStyle(const QString& label);
    // Open the CUPS administration page in the default browser.
    Q_INVOKABLE void openPrinterAdmin();
    // Human summary of a shortcut category's custom bindings.
    Q_INVOKABLE QString shortcutSummary(const QString& category);
    // Remove a category's custom bindings (defaults apply again).
    Q_INVOKABLE void restoreShortcuts(const QString& category);
    // Default-deny incoming (firewalld zone / ufw policy, above).
    Q_INVOKABLE void setFirewallBlockAll(bool on);
    Q_INVOKABLE void setCalendarSystem(const QString& label);
    Q_INVOKABLE void setTiledMargins(bool on);
    // Add the folder to Baloo's exclude list, or remove it when
    // it is already excluded (folder-dialog toggle).
    Q_INVOKABLE void togglePrivateFolder(const QString& path);
    Q_INVOKABLE void rebuildSearchIndex();
    // label: Hourly | Daily | Manually (system timer, see header).
    Q_INVOKABLE void setBackupAuto(const QString& label);
    Q_INVOKABLE void backupNow();
    // Automatic snapshots on battery power (ExecCondition in
    // glass-backup.service; manual Back up now is unaffected).
    Q_INVOKABLE void setBackupOnBattery(bool on);
    // Hourly user timer diffing the snapshot list; notify-send
    // when a previously seen snapshot number disappears.
    Q_INVOKABLE void setBackupNotifyOldDeleted(bool on);
    // label from efiBootOptions ("Default (BootOrder)" clears
    // BootNext; "Boot0001 · Name" sets it for the next boot only).
    Q_INVOKABLE void setEfiBootNext(const QString& label);
    Q_INVOKABLE void setArchiveUnused(bool on);
    Q_INVOKABLE void setFnStandardKeys(bool on);
    Q_INVOKABLE void resetAllSettings();
    Q_INVOKABLE void resetNetwork();
    // Apply ~/Documents/vision-settings-export.txt (see header).
    Q_INVOKABLE void importSettings();
    // Open the chosen password manager (shared
    // customize/autofill-manager): glass-passwords, or the
    // installed system-keyring manager for import/export.
    Q_INVOKABLE void openPasswordManager();
    // key: colourFilters | zoomFocusTracking | zoomScrollGesture |
    // groupWindows | separateSpaces (kwinrc, see header).
    Q_INVOKABLE void setKwinToggle(const QString& key, bool on);
    void verifyKwinEffectStuck(const QString& key, bool on,
                               const QString& label);
    // label: Full screen | Magnify region | Off (zoom/magnifier).
    Q_INVOKABLE void setZoomStyle(const QString& label);
    // Slider 0..1 -> [Effect-zoom] ZoomFactor 1.05..2.0.
    Q_INVOKABLE void setZoomStep(double value);
    // label: Swipe up with four fingers | Off (overviewEnabled).
    Q_INVOKABLE void setOverviewGesture(const QString& label);
    // Ignore the built-in trackpad while a mouse is present
    // (glass-trackpad-guard user timer, see header).
    Q_INVOKABLE void setTrackpadGuard(bool on);
    // Open glass-installer (transfer / erase live there).
    Q_INVOKABLE void openInstaller();
    // KDE Wallet subsystem on/off (kwalletrc [Wallet] Enabled).
    Q_INVOKABLE void setWalletFill(bool on);
    // KDE Connect clipboard / notifications / share plugin for
    // every paired device (see header); no paired device fails.
    Q_INVOKABLE void setSharedClipboard(bool on);
    Q_INVOKABLE void setPhoneNotifications(bool on);
    Q_INVOKABLE void setHandoffShare(bool on);
    // label: Swipe down with four fingers | Off (presentwindows).
    Q_INVOKABLE void setAppExpose(const QString& label);
    // ptrace_scope 0/1 via pkexec + sysctl.d (see header).
    Q_INVOKABLE void setDeveloperMode(bool on);
    // Open the system account manager for sign-in.
    Q_INVOKABLE void openAccountManager();
    // Open the Bluetooth pairing wizard / Bluetooth pane.
    Q_INVOKABLE void openPairDevice();
    // label: All at Once | One at a Time ([TabBox] mode).
    Q_INVOKABLE void setShowWindowsMode(const QString& label);
    // label: Contacts Only | Everyone for 10 Minutes | No One
    // (OBEX receiving + discoverable, see header). Synchronous;
    // the pane refreshes Backend's Bluetooth state afterwards.
    Q_INVOKABLE void setReceiveFrom(const QString& label);
    // Open the Disks app to prepare another volume.
    Q_INVOKABLE void openDisks();
    // dolphinrc / ksmserverrc / kwinrc [TabBox] (see header);
    // each write is confirmed by re-reading the file.
    Q_INVOKABLE void setPreferTabs(bool on);
    Q_INVOKABLE void setCloseWindowsOnQuit(bool on);
    Q_INVOKABLE void setSwitchToSpace(bool on);
    // glass-autotz system timer (see header); one pkexec.
    Q_INVOKABLE void setAutoTimeZone(bool on);
    // text: "yyyy-MM-dd HH:mm" (seconds optional). Turns
    // network time off, then sets the clock (one pkexec).
    Q_INVOKABLE void setManualDateTime(const QString& text);
    // Install missing official dictionary packages (pacman).
    Q_INVOKABLE void downloadDictionaries();
    // Install a .mobileconfig/.plist profile file (one pkexec).
    Q_INVOKABLE void installProfile(const QString& path);
    // label from snapshotOptions ("#N · date"); snapper
    // rollback, effective at the next restart.
    Q_INVOKABLE void restoreSnapshot(const QString& label);
    // Add Account form (see header): provider is the picker
    // label; mail/calendars are the service checks. Writes the
    // matching app account file(s), confirmed by re-reading.
    // Google/Microsoft/Other open the system account manager.
    Q_INVOKABLE void addInternetAccount(const QString& provider,
                                        const QString& email,
                                        const QString& server,
                                        bool mail, bool calendars,
                                        bool contacts, bool reminders,
                                        bool notes);
    // Copy a proof-of-purchase file into ~/Documents/Vision
    // Care/, confirmed by re-reading the folder.
    Q_INVOKABLE void addProofOfPurchase(const QString& path);
    // Monthly anniversary reminder timer (see header); enabling
    // without a proof of purchase on file fails honestly.
    Q_INVOKABLE void setWarrantyRemind(bool on);
    // AirPlay receiver unit (see header). Allow label: "Anyone
    // on the Same Network" | "Only allowed devices".
    Q_INVOKABLE void setAirplayReceiver(bool on);
    Q_INVOKABLE void setAirplayAllow(const QString& label);
    Q_INVOKABLE void setAirplayRequirePin(bool on);
    Q_INVOKABLE void setHeadphoneAccommodations(bool on);
    Q_INVOKABLE void setScreenTimeShare(bool on);
    Q_INVOKABLE void setLiveCaptions(bool on);
    Q_INVOKABLE void setHeadPointer(bool on);
    Q_INVOKABLE void setAutofillCards(bool on);
    Q_INVOKABLE void setDiagnosticsReport(bool on);
    Q_INVOKABLE void setFamilyLocationSharing(bool on);
    Q_INVOKABLE void setAutofillPasskeys(bool on);
    Q_INVOKABLE void setFamilyPurchaseSharing(bool on);
    Q_INVOKABLE void setFamilySubscriptionSharing(bool on);
    // label: "Function" | "Control" | "No Action" (keyd).
    Q_INVOKABLE void setFnKeyAction(const QString& label);
signals:
    void changed();
private:
    void fail(const QString& message);
    // pluginKey is the [Plugins] key, label the row name used in
    // status/error text.
    void setKdeConnectPlugin(const QString& pluginKey,
                             const QString& label, bool on);
    // purchases=true: app library file; false: remotes file.
    void setFamilyLibrarySharing(bool purchases, bool on);
    void readAll();
    // Async refresh (pane-select path): readAll() spawns ~17
    // synchronous subprocesses (systemctl/busctl/nmcli/
    // avahi-browse/bluetoothctl/efibootmgr/firewall-cmd, 3-5 s
    // timeouts each). Running it on the UI thread on every pane
    // select froze Settings for seconds in the VM -- the
    // "Settings select karne par lag/crash" report (Dec 20
    // 2026). refresh() therefore snapshots on a worker thread
    // (a throwaway backend whose ctor runs readAll there) and
    // copies the state back on the UI thread; repeat calls
    // while one is in flight coalesce into one follow-up.
    // m_stateGen bumps on every synchronous readAll (ctor,
    // setters, fail) so a snapshot taken before a setter's
    // re-read can never overwrite the setter's newer state.
    void copyStateFrom(const PersonalInputBackend& other);
    bool m_refreshInFlight = false;
    bool m_refreshQueued = false;
    quint64 m_stateGen = 0;
    QString m_error, m_status;
    QString m_minimiseEffect, m_titlebarDoubleClick, m_recentMax;
    QString m_overviewShortcut;
    QString m_hotCorners[4];
    QString m_localeRegion, m_localeTemperature, m_localeMeasurement;
    QString m_localeFirstDay, m_localeNumberFormat;
    QString m_dictEnglish, m_dictHindi, m_dictMarathi, m_thesaurus;
    QString m_modifierControl, m_modifierOption, m_modifierCommand;
    QString m_inputLayouts, m_trackpadSecondary, m_mouseSide;
    bool m_tiling = true, m_autoSwitchLayout = false;
    bool m_middleEmulation = false, m_manageDefaultPrinter = true;
    bool m_stickyKeys = false, m_slowKeys = false, m_mouseKeys = false;
    bool m_flashAlerts = false, m_zoomEffect = false;
    bool m_invertColours = false, m_screenReader = false;
    bool m_announceTime = false;
    QString m_textHighlight, m_preferredLanguages, m_sharedFolders;
    QString m_backgroundServices, m_dragStyle, m_mouseDevices;
    QString m_castTargets, m_automationSummary;
    bool m_firewallBlockAll = false;
    QString m_secretService, m_wifiProfiles, m_deletedPasswords;
    QString m_calendarSystem, m_searchShortcut, m_addedExtensions;
    QString m_privateFolders;
    QString m_backupAuto, m_lastBackup, m_oldestBackup, m_rootVolume;
    bool m_backupOnBattery = false;
    bool m_backupNotifyOldDeleted = false;
    QStringList m_efiBootOptions;
    QString m_efiBootNext, m_efiError;
    QString m_secretCollections;
    bool m_archiveUnused = false, m_fnStandardKeys = false;
    bool m_tiledMargins = false;
    bool m_colourFilters = false, m_zoomFocusTracking = false;
    int m_kwinVerifyGen = 0; // stale effect-verify guard
    bool m_zoomScrollGesture = true, m_groupWindows = false;
    bool m_separateSpaces = false, m_trackpadGuard = false;
    QString m_zoomStyle, m_overviewGesture, m_perAppRules;
    bool m_walletFill = true, m_developerMode = false;
    bool m_sharedClipboard = false, m_phoneNotifications = false;
    bool m_handoffShare = false;
    QString m_pairedDevices, m_appExpose, m_showWindowsMode;
    QString m_regulatoryInfo, m_translationLanguages;
    double m_zoomStep = 0.16; // ZoomFactor 1.2 on the 1.05-2.0 map
    bool m_preferTabs = false, m_closeWindowsOnQuit = false;
    bool m_switchToSpace = true; // TabBox DesktopMode default: all
    bool m_autoTimeZone = false;
    QString m_deviceProfiles, m_enrolmentStatus, m_managedBy;
    QStringList m_snapshotOptions;
    QString m_snapshotRestore;
    QString m_accountSummary, m_warrantyCoverage;
    bool m_warrantyRemind = false;
    bool m_airplayReceiver = false;
    QString m_airplayAllow;
    QString m_verificationCodes;
    QString m_targetDiskMode, m_warrantyCheck, m_warrantyRepair;
    QString m_autofillSummary, m_passwordSharing;
    QString m_accessibilityShortcut;
    bool m_airplayRequirePin = false;
    bool m_headphoneAccommodations = false;
    bool m_screenTimeShare = false;
    bool m_liveCaptions = false, m_headPointer = false;
    bool m_autofillCards = false, m_diagnosticsReport = false;
    bool m_familyLocationSharing = false;
    bool m_autofillPasskeys = false;
    bool m_familyPurchaseSharing = false;
    bool m_familySubscriptionSharing = false;
    QString m_fnKeyAction;
    QString m_backupExcludeFolders;
    // Rewrite the glass-airplay unit from the current
    // allow/PIN members; false + error text on write failure.
    bool writeAirplayUnit(QString& error);
};
