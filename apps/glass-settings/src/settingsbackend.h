#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <functional>
// Pane registry + search index + real system backends, one per pane:
//   Wi-Fi     -> nmcli        (NetworkManager, in the ISO package list)
//   Bluetooth -> bluetoothctl (bluez-utils, in the ISO package list)
//   Sound     -> wpctl        (WirePlumber, in the ISO package list)
//                + pactl for left/right balance (PulseAudio compat)
//   Energy    -> powerprofilesctl (profile), upower + /sys battery
//                (health), logind.conf read-only (sleep policy;
//                changing it is privileged and stays labelled)
//   Users     -> getent passwd/group + id (read-only; creating or
//                changing accounts is privileged, stays labelled)
//   Printers  -> lpstat (list/default) + lpoptions -d/-o media
//   Network   -> nmcli (airplane, addressing incl. IPv4/IPv6 method,
//                MTU, DNS-over-TLS, metered, private MAC, VPN list +
//                autoconnect/all-traffic aggregates, hotspot,
//                Wake-on-LAN, global auto-join, service order)
//                + systemctl (SSH, Bluetooth OBEX user service)
//                + cupsctl (printer sharing) + resolvectl (DNSSEC)
//   Wired     -> timedatectl (NTP/time zone), pactl (mono remap),
//                systemd user units (sleep inhibitor, trash/update
//                timers), sysfs charge limit, kcminputrc/kwinrc
//                (keyboard/trackpad/mouse/Night Shift, KWin reconfigure)
//   Display   -> /sys/class/backlight (+ brightnessctl if installed;
//                it is NOT in the ISO package list yet) and QScreen
//   General   -> QSysInfo / environment, read-only facts
//   Known Wi-Fi -> nmcli connection profiles (forget / auto-join)
//   Defaults  -> xdg-settings (browser) + xdg-mime (mail, files)
//   Login     -> ~/.config/autostart (+ /etc/xdg/autostart, read-only)
// No fake state: every toggle/slider shows only what the backend
// confirmed by re-reading after a change, and every failure surfaces
// the tool's exact stderr (or "tool not installed") in the pane.
//   Focus     -> shared focus/* store, enforced by the shell
//                notification server (banners, schedule, allowed apps)
//   Firewall  -> firewalld (firewall-cmd --state) / ufw / nftables
//                service state; toggle via pkexec systemctl/ufw,
//                confirmed by re-read. No tool installed is an
//                honest error, never a fake on/off. Block-all is
//                the firewalld default-zone target (DROP) or the
//                ufw default incoming policy, likewise re-read.
//   Sharing   -> Samba smb/nmb (file) and the Rygel user service
//                (media, DLNA) via systemctl; a unit that does not
//                exist is an honest "not installed", never a fake
//                off. Hotspot clients come from `ip neigh` on the
//                hotspot interface. Wi-Fi administrator checks are
//                a polkit rules file (49-vision-network.rules)
//                installed/removed with one pkexec, re-read after.
//   VPN add   -> nmcli connection add (OpenVPN/IKEv2/L2TP plugin
//                profiles) and nmcli connection import (WireGuard
//                is built into NetworkManager; OpenVPN import needs
//                its plugin). 802.1X writes the joined Wi-Fi
//                profile's 802-1x.* fields through nmcli.
//   Proxies   -> KDE kioslaverc [Proxy Settings] (ProxyType +
//                per-protocol servers + PAC + bypass) mirrored to
//                ~/.config/environment.d for non-KDE apps at next
//                sign-in; re-read confirms every write.
//   Help      -> launches the offline Vision Help app (glass-help);
//                a missing binary surfaces as an exact error.
//   Privacy   -> flatpak permission ledger (portal PermissionStore)
//   Display   -> kscreen-doctor -j (modes/scale/rotation/HDR/mirror)
// Users/Energy/Printers read real state; account create/password
// go through one pkexec (useradd/chpasswd, secret in a 0600 temp
// file, never argv) and settle on a getent re-read. Connect/System
// extras below: known-Wi-Fi password copy (nmcli -s -> clipboard,
// status only, never the secret), Samba shared-folder list
// (testparm), hotspot idle-off + energy power schedule (systemd
// user timers), RTC wake alarm (pkexec rtcwake, wakealarm re-read),
// rotational-disk runtime sleep (sysfs power/control), per-app
// firewall ports (ss listeners x firewalld zone ports), VPN kill
// switch (nftables output table + boot unit, endpoints baked in),
// background updates (system timer: snapper + pacman), admin
// polkit rules (49-vision-admin.rules), USB accessory default
// (authorized_default sysfs). Every write settles on a re-read.
class SettingsBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Backend)
    QML_SINGLETON
    Q_PROPERTY(bool wifiBusy READ wifiBusy NOTIFY wifiChanged)
    Q_PROPERTY(bool wifiStateKnown READ wifiStateKnown NOTIFY wifiChanged)
    Q_PROPERTY(bool wifiEnabled READ wifiEnabled NOTIFY wifiChanged)
    Q_PROPERTY(QString wifiError READ wifiError NOTIFY wifiChanged)
    Q_PROPERTY(QVariantList wifiNetworks READ wifiNetworks NOTIFY wifiChanged)
    Q_PROPERTY(bool bluetoothBusy READ bluetoothBusy NOTIFY bluetoothChanged)
    Q_PROPERTY(bool bluetoothPowerKnown READ bluetoothPowerKnown NOTIFY bluetoothChanged)
    Q_PROPERTY(bool bluetoothPowered READ bluetoothPowered NOTIFY bluetoothChanged)
    Q_PROPERTY(bool bluetoothDiscoverable READ bluetoothDiscoverable NOTIFY bluetoothChanged)
    // BlueZ Pairable (bluetoothctl show); Known=false until read.
    Q_PROPERTY(bool bluetoothPairable READ bluetoothPairable NOTIFY bluetoothChanged)
    Q_PROPERTY(bool bluetoothPairableKnown READ bluetoothPairableKnown NOTIFY bluetoothChanged)
    Q_PROPERTY(QString bluetoothAddress READ bluetoothAddress NOTIFY bluetoothChanged)
    Q_PROPERTY(QString bluetoothController READ bluetoothController NOTIFY bluetoothChanged)
    Q_PROPERTY(QString bluetoothError READ bluetoothError NOTIFY bluetoothChanged)
    Q_PROPERTY(QVariantList bluetoothDevices READ bluetoothDevices NOTIFY bluetoothChanged)
    // Seconds, -1 = unknown, 0 = no timeout (always discoverable).
    Q_PROPERTY(int bluetoothDiscoverableTimeout READ bluetoothDiscoverableTimeout NOTIFY bluetoothChanged)
    // Last bluetoothctl info read: {address,name,paired,bonded,trusted,
    // connected,batteryPercent (-1 = not reported)}; empty until read.
    Q_PROPERTY(QVariantMap bluetoothDeviceDetails READ bluetoothDeviceDetails NOTIFY bluetoothChanged)
    // PipeWire card profile of the last-read device, as a display
    // label ("High quality (A2DP)" / "Calls (HFP)"), "" = no audio
    // card for that device (not connected, or not an audio device).
    Q_PROPERTY(QString bluetoothAudioProfile READ bluetoothAudioProfile NOTIFY bluetoothChanged)
    // Adapter wake-from-suspend (sysfs power/wakeup on hci* devices).
    // Known=false when no adapter exposes the file — never a fake off.
    Q_PROPERTY(bool bluetoothWakeKnown READ bluetoothWakeKnown NOTIFY bluetoothChanged)
    Q_PROPERTY(bool bluetoothWakeEnabled READ bluetoothWakeEnabled NOTIFY bluetoothChanged)
    // Volumes are 0..1, -1 = unknown / not read yet.
    Q_PROPERTY(bool soundBusy READ soundBusy NOTIFY soundChanged)
    Q_PROPERTY(QString soundError READ soundError NOTIFY soundChanged)
    Q_PROPERTY(double outputVolume READ outputVolume NOTIFY soundChanged)
    Q_PROPERTY(bool outputMuted READ outputMuted NOTIFY soundChanged)
    Q_PROPERTY(double inputVolume READ inputVolume NOTIFY soundChanged)
    Q_PROPERTY(bool inputMuted READ inputMuted NOTIFY soundChanged)
    Q_PROPERTY(QVariantList soundSinks READ soundSinks NOTIFY soundChanged)
    Q_PROPERTY(QVariantList soundSources READ soundSources NOTIFY soundChanged)
    // Left(0)..right(1) balance via pactl, -1 = unknown. Its error is
    // separate so a missing pactl never masks working wpctl volume.
    Q_PROPERTY(double outputBalance READ outputBalance NOTIFY soundChanged)
    Q_PROPERTY(QString soundBalanceError READ soundBalanceError NOTIFY soundChanged)
    // Spatial audio = PipeWire/Pulse module-virtual-surround-sink
    // loaded as the glass-spatial sink; known=false until pactl reads.
    Q_PROPERTY(bool spatialAudioKnown READ spatialAudioKnown NOTIFY soundChanged)
    Q_PROPERTY(bool spatialAudio READ spatialAudio NOTIFY soundChanged)
    // Last sampled microphone peak ("-23 dB peak" / "Silent" / why
    // not); sampled only while the Sound pane asks (sampleInputLevel).
    Q_PROPERTY(QString inputLevel READ inputLevel NOTIFY soundChanged)
    Q_PROPERTY(bool displayBusy READ displayBusy NOTIFY displayChanged)
    Q_PROPERTY(QString displayError READ displayError NOTIFY displayChanged)
    Q_PROPERTY(QVariantList backlights READ backlights NOTIFY displayChanged)
    Q_PROPERTY(QVariantList screens READ screens NOTIFY displayChanged)
    Q_PROPERTY(QString hostName READ hostName NOTIFY networkChanged)
    Q_PROPERTY(QString osName READ osName CONSTANT)
    Q_PROPERTY(QString kernel READ kernel CONSTANT)
    Q_PROPERTY(QString cpuArch READ cpuArch CONSTANT)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)
    Q_PROPERTY(QString userName READ userName CONSTANT)
    Q_PROPERTY(QString userDisplayName READ userDisplayName CONSTANT)
    Q_PROPERTY(QString homePath READ homePath CONSTANT)
    Q_PROPERTY(QString initialPane READ initialPane CONSTANT)
    // QA deep links (screenshot proof of subpages/sheets):
    // GLASS_SETTINGS_SUB=<subpage-id> GLASS_SETTINGS_SHEET=<id>,
    // or --sub=<id> / --sheet=<id>. Inert when unset.
    Q_PROPERTY(QString initialSub READ initialSub CONSTANT)
    Q_PROPERTY(QString initialSheet READ initialSheet CONSTANT)
    Q_PROPERTY(QString initialSubTitle READ initialSubTitle CONSTANT)
    Q_PROPERTY(QString uptime READ uptime CONSTANT)
    Q_PROPERTY(QString memory READ memory CONSTANT)
    // General / About / Network / Energy real facts (read live).
    Q_PROPERTY(QString processor READ processor CONSTANT)
    Q_PROPERTY(QString graphics READ graphics CONSTANT)
    Q_PROPERTY(QString displaySummary READ displaySummary CONSTANT)
    Q_PROPERTY(QString storageSummary READ storageSummary CONSTANT)
    Q_PROPERTY(QString dateTime READ dateTime CONSTANT)
    Q_PROPERTY(QString timeZone READ timeZone CONSTANT)
    Q_PROPERTY(QString language READ language CONSTANT)
    Q_PROPERTY(QVariantList networkInterfaces READ networkInterfaces CONSTANT)
    Q_PROPERTY(QString firewallStatus READ firewallStatus NOTIFY connectChanged)
    // Detected tool: "firewalld"|"ufw"|"nftables"|"" (none installed).
    // Known=false until a read lands or when no tool exists — the
    // toggle is never shown as a guessed off.
    Q_PROPERTY(bool firewallEnabled READ firewallEnabled NOTIFY connectChanged)
    Q_PROPERTY(bool firewallKnown READ firewallKnown NOTIFY connectChanged)
    Q_PROPERTY(bool firewallBusy READ firewallBusy NOTIFY connectChanged)
    Q_PROPERTY(QString firewallTool READ firewallTool NOTIFY connectChanged)
    Q_PROPERTY(QString firewallError READ firewallError NOTIFY connectChanged)
    // Stealth = IPv4+IPv6 echo-ignore sysctls, read from /proc.
    Q_PROPERTY(bool stealthKnown READ stealthKnown NOTIFY connectChanged)
    Q_PROPERTY(bool stealthEnabled READ stealthEnabled NOTIFY connectChanged)
    // Block all incoming: firewalld default-zone target == DROP,
    // or ufw DEFAULT_INPUT_POLICY DROP/REJECT in /etc/default/ufw.
    // Known=false when neither can be read (no tool, firewalld
    // stopped, nftables hand-managed) — never a guessed off.
    Q_PROPERTY(bool blockAllKnown READ blockAllKnown NOTIFY connectChanged)
    Q_PROPERTY(bool blockAllEnabled READ blockAllEnabled NOTIFY connectChanged)
    // {mode, http, https, socks, pacUrl, noProxy} read live from
    // kioslaverc; servers display as host:port ("" = unset).
    Q_PROPERTY(QVariantMap proxySettings READ proxySettings NOTIFY connectChanged)
    Q_PROPERTY(QString proxyError READ proxyError NOTIFY connectChanged)
    Q_PROPERTY(QString helpError READ helpError NOTIFY connectChanged)
    Q_PROPERTY(QString energyStatus READ energyStatus CONSTANT)
    Q_PROPERTY(QString cpuGovernor READ cpuGovernor NOTIFY powerChanged)
    Q_PROPERTY(QStringList cpuGovernorOptions READ cpuGovernorOptions NOTIFY powerChanged)
    Q_PROPERTY(double storageUsedFraction READ storageUsedFraction NOTIFY wiredChanged)
    Q_PROPERTY(QVariantList storageCategories READ storageCategories NOTIFY wiredChanged)
    Q_PROPERTY(QString trashSize READ trashSize NOTIFY wiredChanged)
    Q_PROPERTY(QString defaultBrowser READ defaultBrowser NOTIFY defaultsChanged)
    // Known Wi-Fi networks: saved NetworkManager profiles
    // [{name, uuid, ssid, autoconnect, active, device}].
    Q_PROPERTY(bool knownWifiBusy READ knownWifiBusy NOTIFY knownWifiChanged)
    Q_PROPERTY(QString knownWifiError READ knownWifiError NOTIFY knownWifiChanged)
    Q_PROPERTY(QVariantList knownWifiNetworks READ knownWifiNetworks NOTIFY knownWifiChanged)
    // Known-network order derived from the saved profiles'
    // autoconnect priorities + timestamps on every known-list
    // read: "Strongest signal" (all priorities equal, NM chooses)
    // | "Most recent" (priority follows last-joined time) |
    // "Manual order" (priorities differ some other way). Empty
    // until the first read lands.
    Q_PROPERTY(QString knownWifiOrder READ knownWifiOrder NOTIFY knownWifiChanged)
    // Default apps (xdg): current id + display name per role and the
    // candidate .desktop apps for that role [{id, name}].
    Q_PROPERTY(bool defaultsBusy READ defaultsBusy NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultsError READ defaultsError NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultBrowserId READ defaultBrowserId NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultMailId READ defaultMailId NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultMail READ defaultMail NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultFileManagerId READ defaultFileManagerId NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultFileManager READ defaultFileManager NOTIFY defaultsChanged)
    Q_PROPERTY(QVariantList browserApps READ browserApps NOTIFY defaultsChanged)
    Q_PROPERTY(QVariantList mailApps READ mailApps NOTIFY defaultsChanged)
    Q_PROPERTY(QVariantList fileManagerApps READ fileManagerApps NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultCalendarId READ defaultCalendarId NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultCalendar READ defaultCalendar NOTIFY defaultsChanged)
    Q_PROPERTY(QVariantList calendarApps READ calendarApps NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultMusicId READ defaultMusicId NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultMusic READ defaultMusic NOTIFY defaultsChanged)
    Q_PROPERTY(QVariantList musicApps READ musicApps NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultPhotosId READ defaultPhotosId NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultPhotos READ defaultPhotos NOTIFY defaultsChanged)
    Q_PROPERTY(QVariantList photosApps READ photosApps NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultTerminalId READ defaultTerminalId NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultTerminal READ defaultTerminal NOTIFY defaultsChanged)
    Q_PROPERTY(QVariantList terminalApps READ terminalApps NOTIFY defaultsChanged)
    // Login items: [{name, exec, fileName, scope ("user"|"system"),
    // enabled}] plus installed apps that can be added [{id, name}].
    Q_PROPERTY(QString loginError READ loginError NOTIFY loginChanged)
    Q_PROPERTY(QVariantList loginItems READ loginItems NOTIFY loginChanged)
    Q_PROPERTY(QVariantList loginApps READ loginApps NOTIFY loginChanged)
    // System Update: real Arch updates (checkupdates / pacman -Qu,
    // read-only), snapshot-then-update apply (never blocked;
    // a missing/failed snapshot is said out loud). Never a fake count.
    Q_PROPERTY(bool systemUpdateBusy READ systemUpdateBusy NOTIFY systemUpdateChanged)
    // One-button state machine (Pratik Dec 22): checking is its
    // own state (neither button), distinct from applying.
    Q_PROPERTY(bool systemUpdateChecking READ systemUpdateChecking NOTIFY systemUpdateChanged)
    Q_PROPERTY(bool systemUpdateCheckFailed READ systemUpdateCheckFailed NOTIFY systemUpdateChanged)
    Q_PROPERTY(bool systemUpdateChecked READ systemUpdateChecked NOTIFY systemUpdateChanged)
    Q_PROPERTY(QString systemUpdateStatus READ systemUpdateStatus NOTIFY systemUpdateChanged)
    Q_PROPERTY(QVariantList systemUpdates READ systemUpdates NOTIFY systemUpdateChanged)
    Q_PROPERTY(QString snapshotStatus READ snapshotStatus NOTIFY systemUpdateChanged)
    // Energy: profile from powerprofilesctl ("" = unknown), battery
    // health from upower/sysfs, sleep policy read from logind config.
    Q_PROPERTY(bool powerBusy READ powerBusy NOTIFY powerChanged)
    Q_PROPERTY(QString powerError READ powerError NOTIFY powerChanged)
    Q_PROPERTY(QString powerProfile READ powerProfile NOTIFY powerChanged)
    Q_PROPERTY(QStringList powerProfiles READ powerProfiles NOTIFY powerChanged)
    Q_PROPERTY(QVariantMap batteryInfo READ batteryInfo NOTIFY powerChanged)
    Q_PROPERTY(QVariantMap sleepSettings READ sleepSettings NOTIFY powerChanged)
    // UPower charge-history summary ("N readings · latest <date>"),
    // read from /var/lib/upower/history-charge-*.dat; honest empty
    // state when UPower has recorded nothing.
    Q_PROPERTY(QString batteryHistory READ batteryHistory NOTIFY powerChanged)
    // Users: human accounts from getent, admin via wheel/sudo/admin.
    Q_PROPERTY(bool usersBusy READ usersBusy NOTIFY usersChanged)
    Q_PROPERTY(QString usersError READ usersError NOTIFY usersChanged)
    Q_PROPERTY(QVariantList userAccounts READ userAccounts NOTIFY usersChanged)
    Q_PROPERTY(QVariantMap currentUserInfo READ currentUserInfo NOTIFY usersChanged)
    // Printers: CUPS via lpstat; default is the user default
    // (lpoptions), settable without administrator rights.
    Q_PROPERTY(bool printersBusy READ printersBusy NOTIFY printersChanged)
    Q_PROPERTY(QString printersError READ printersError NOTIFY printersChanged)
    Q_PROPERTY(QVariantList printers READ printers NOTIFY printersChanged)
    Q_PROPERTY(QString defaultPrinter READ defaultPrinter NOTIFY printersChanged)
    // Network detail (nmcli): active addressing + profile switches,
    // VPN profiles, hotspot, airplane radios, SSH service state.
    Q_PROPERTY(bool networkBusy READ networkBusy NOTIFY networkChanged)
    Q_PROPERTY(QString networkError READ networkError NOTIFY networkChanged)
    Q_PROPERTY(QVariantMap networkInfo READ networkInfo NOTIFY networkChanged)
    Q_PROPERTY(bool airplaneMode READ airplaneMode NOTIFY networkChanged)
    Q_PROPERTY(bool airplaneKnown READ airplaneKnown NOTIFY networkChanged)
    Q_PROPERTY(QVariantList vpnConnections READ vpnConnections NOTIFY networkChanged)
    Q_PROPERTY(bool hotspotActive READ hotspotActive NOTIFY networkChanged)
    Q_PROPERTY(QString hotspotSsid READ hotspotSsid NOTIFY networkChanged)
    Q_PROPERTY(QString hotspotPassword READ hotspotPassword NOTIFY networkChanged)
    Q_PROPERTY(QString hotspotBand READ hotspotBand NOTIFY networkChanged)
    Q_PROPERTY(bool sshActive READ sshActive NOTIFY networkChanged)
    Q_PROPERTY(bool sshKnown READ sshKnown NOTIFY networkChanged)
    // Global auto-join aggregate over saved Wi-Fi profiles (Hotspot
    // excluded): wifiAutoJoinAll is true only when every saved
    // profile has connection.autoconnect=yes; counts let the pane
    // show a mixed state honestly instead of a bare off.
    Q_PROPERTY(bool wifiAutoJoinAll READ wifiAutoJoinAll NOTIFY networkChanged)
    Q_PROPERTY(bool wifiAutoJoinKnown READ wifiAutoJoinKnown NOTIFY networkChanged)
    Q_PROPERTY(int wifiAutoJoinCount READ wifiAutoJoinCount NOTIFY networkChanged)
    Q_PROPERTY(int wifiAutoJoinTotal READ wifiAutoJoinTotal NOTIFY networkChanged)
    // Service order from connection.autoconnect-priority across
    // saved Ethernet/Wi-Fi profiles: "Ethernet first" | "Wi-Fi
    // first" | "Manual order", "" when not read / nmcli absent.
    Q_PROPERTY(QString serviceOrder READ serviceOrder NOTIFY networkChanged)
    // VPN aggregates over saved VPN/WireGuard profiles, same honesty
    // rules as wifiAutoJoin: All is true only when every profile
    // matches; counts expose a mixed state instead of a bare off.
    Q_PROPERTY(bool vpnAutoJoinAll READ vpnAutoJoinAll NOTIFY networkChanged)
    Q_PROPERTY(bool vpnAutoJoinKnown READ vpnAutoJoinKnown NOTIFY networkChanged)
    Q_PROPERTY(int vpnAutoJoinCount READ vpnAutoJoinCount NOTIFY networkChanged)
    Q_PROPERTY(int vpnAutoJoinTotal READ vpnAutoJoinTotal NOTIFY networkChanged)
    // Send-all-traffic: ipv4+ipv6 never-default=no on every profile.
    Q_PROPERTY(bool vpnAllTraffic READ vpnAllTraffic NOTIFY networkChanged)
    Q_PROPERTY(bool vpnAllTrafficKnown READ vpnAllTrafficKnown NOTIFY networkChanged)
    Q_PROPERTY(int vpnAllTrafficCount READ vpnAllTrafficCount NOTIFY networkChanged)
    // Sharing: CUPS _share_printers via cupsctl; Bluetooth file
    // receiving via the obex user service. Known=false when the
    // tool/service cannot be read — never shown as a bare off.
    Q_PROPERTY(bool printerSharing READ printerSharing NOTIFY networkChanged)
    Q_PROPERTY(bool printerSharingKnown READ printerSharingKnown NOTIFY networkChanged)
    // CUPS _remote_admin via cupsctl, same known rules as above.
    Q_PROPERTY(bool cupsRemoteAdmin READ cupsRemoteAdmin NOTIFY networkChanged)
    Q_PROPERTY(bool cupsRemoteAdminKnown READ cupsRemoteAdminKnown NOTIFY networkChanged)
    Q_PROPERTY(bool cupsRemoteAny READ cupsRemoteAny NOTIFY networkChanged)
    Q_PROPERTY(bool cupsRemoteAnyKnown READ cupsRemoteAnyKnown NOTIFY networkChanged)
    // CUPS _debug_logging / _user_cancel_any via cupsctl, same
    // known rules (batch 3).
    Q_PROPERTY(bool cupsDebugLogging READ cupsDebugLogging NOTIFY networkChanged)
    Q_PROPERTY(bool cupsDebugLoggingKnown READ cupsDebugLoggingKnown NOTIFY networkChanged)
    Q_PROPERTY(bool cupsUserCancelAny READ cupsUserCancelAny NOTIFY networkChanged)
    Q_PROPERTY(bool cupsUserCancelAnyKnown READ cupsUserCancelAnyKnown NOTIFY networkChanged)
    Q_PROPERTY(bool bluetoothSharing READ bluetoothSharing NOTIFY networkChanged)
    Q_PROPERTY(bool bluetoothSharingKnown READ bluetoothSharingKnown NOTIFY networkChanged)
    // File sharing = Samba smb.service active; media sharing =
    // rygel.service (user, DLNA) active. Known=false when the unit
    // does not exist (package not installed) or cannot be read.
    Q_PROPERTY(bool fileSharing READ fileSharing NOTIFY networkChanged)
    Q_PROPERTY(bool fileSharingKnown READ fileSharingKnown NOTIFY networkChanged)
    Q_PROPERTY(bool mediaSharing READ mediaSharing NOTIFY networkChanged)
    Q_PROPERTY(bool mediaSharingKnown READ mediaSharingKnown NOTIFY networkChanged)
    // Hotspot clients from `ip neigh` on the hotspot interface:
    // "2 device(s) · 10.42.0.23, …", "No devices connected",
    // "Hotspot is off", or the exact read failure.
    Q_PROPERTY(QString hotspotClients READ hotspotClients NOTIFY networkChanged)
    // Wi-Fi administrator requirements, parsed from our polkit
    // rules file: {known, create, change, toggle}. Absent file =
    // all unchecked (system defaults apply), known=true.
    Q_PROPERTY(QVariantMap wifiAdminChecks READ wifiAdminChecks NOTIFY networkChanged)
    // Wired rows: timedatectl / pactl mono / lpoptions paper / sysfs
    // charge limit / systemd user units / kcminputrc / kwinrc.
    Q_PROPERTY(bool wiredBusy READ wiredBusy NOTIFY wiredChanged)
    Q_PROPERTY(QString wiredError READ wiredError NOTIFY wiredChanged)
    Q_PROPERTY(bool ntpEnabled READ ntpEnabled NOTIFY wiredChanged)
    Q_PROPERTY(bool ntpKnown READ ntpKnown NOTIFY wiredChanged)
    Q_PROPERTY(QString timeSource READ timeSource NOTIFY wiredChanged)
    Q_PROPERTY(QString timeZoneName READ timeZoneName NOTIFY wiredChanged)
    Q_PROPERTY(bool monoAudio READ monoAudio NOTIFY wiredChanged)
    Q_PROPERTY(bool monoKnown READ monoKnown NOTIFY wiredChanged)
    Q_PROPERTY(QString paperSize READ paperSize NOTIFY wiredChanged)
    Q_PROPERTY(double chargeLimit READ chargeLimit NOTIFY wiredChanged)
    Q_PROPERTY(bool chargeLimitKnown READ chargeLimitKnown NOTIFY wiredChanged)
    Q_PROPERTY(bool preventSleep READ preventSleep NOTIFY wiredChanged)
    Q_PROPERTY(bool autoEmptyTrash READ autoEmptyTrash NOTIFY wiredChanged)
    Q_PROPERTY(bool autoUpdateCheck READ autoUpdateCheck NOTIFY wiredChanged)
    // Automatic-update rows: download = daily system timer
    // (pacman -Syuw, download only); install system = daily
    // system timer (snapper snapshot, then pacman -Syu);
    // install apps = daily user timer (flatpak update --user).
    // History is parsed from the pacman log, never invented.
    Q_PROPERTY(bool updateDownload READ updateDownload NOTIFY wiredChanged)
    Q_PROPERTY(bool updateInstallSystem READ updateInstallSystem NOTIFY wiredChanged)
    Q_PROPERTY(bool updateInstallApps READ updateInstallApps NOTIFY wiredChanged)
    // Security responses = daily system timer installing
    // firmware security updates (fwupdmgr); Arch packages have
    // no security-only channel and stay with install system.
    // Beta updates = Arch testing repositories in pacman.conf
    // (core-testing/extra-testing), read back from the file;
    // a hand-edited partial state reads verbatim.
    Q_PROPERTY(bool updateSecurityResponses
               READ updateSecurityResponses NOTIFY wiredChanged)
    Q_PROPERTY(QString betaUpdates READ betaUpdates
               NOTIFY wiredChanged)
    Q_PROPERTY(QString updateHistory READ updateHistory NOTIFY wiredChanged)
    // Last automatic-update run, from the status file the
    // glass-auto-update script writes (Lane A Dec 22): a failed
    // daily install must be visible here, never silent.
    Q_PROPERTY(QString autoUpdateStatus READ autoUpdateStatus
               NOTIFY wiredChanged)
    Q_PROPERTY(bool autoUpdateFailed READ autoUpdateFailed
               NOTIFY wiredChanged)
    Q_PROPERTY(QString exportStatus READ exportStatus NOTIFY wiredChanged)
    // Settings history (Advanced): every prefSet/sharedSet change
    // recorded locally (key, old/new, time; slider drags coalesce;
    // password/hint/secret keys never recorded). Summary is the
    // last change; undoLastSettingChange restores it for real.
    Q_PROPERTY(QString settingsHistorySummary
               READ settingsHistorySummary NOTIFY wiredChanged)
    // Diagnostics payload (Advanced): exactly what would be sent.
    // No sender ships, so the payload is the opt-in flag only and
    // nothing is collected -- stated, not implied.
    Q_PROPERTY(QString diagnosticsSummary
               READ diagnosticsSummary NOTIFY wiredChanged)
    Q_PROPERTY(QString serialNumber READ serialNumber CONSTANT)
    Q_PROPERTY(QString diskEncryption READ diskEncryption CONSTANT)
    Q_PROPERTY(QString secureBoot READ secureBoot CONSTANT)
    Q_PROPERTY(QString inputLayout READ inputLayout NOTIFY wiredChanged)
    Q_PROPERTY(double keyRepeatRate READ keyRepeatRate NOTIFY wiredChanged)
    Q_PROPERTY(double keyRepeatDelay READ keyRepeatDelay NOTIFY wiredChanged)
    Q_PROPERTY(QString capsLockAction READ capsLockAction NOTIFY wiredChanged)
    Q_PROPERTY(bool trackpadTap READ trackpadTap NOTIFY wiredChanged)
    Q_PROPERTY(bool trackpadNatural READ trackpadNatural NOTIFY wiredChanged)
    Q_PROPERTY(double trackpadSpeed READ trackpadSpeed NOTIFY wiredChanged)
    Q_PROPERTY(bool mouseNatural READ mouseNatural NOTIFY wiredChanged)
    Q_PROPERTY(double mouseSpeed READ mouseSpeed NOTIFY wiredChanged)
    Q_PROPERTY(double mouseScrollSpeed READ mouseScrollSpeed NOTIFY wiredChanged)
    Q_PROPERTY(double doubleClickSpeed READ doubleClickSpeed NOTIFY wiredChanged)
    Q_PROPERTY(bool pointerPrecision READ pointerPrecision NOTIFY wiredChanged)
    Q_PROPERTY(QString nightShiftSchedule READ nightShiftSchedule NOTIFY wiredChanged)
    Q_PROPERTY(double nightShiftTemp READ nightShiftTemp NOTIFY wiredChanged)
    Q_PROPERTY(bool nightShiftUntilTomorrow READ nightShiftUntilTomorrow NOTIFY wiredChanged)
    Q_PROPERTY(double pointerSize READ pointerSize NOTIFY wiredChanged)
    // Lock/display idle (kscreenlockerrc [Daemon] + powerdevilrc
    // [AC|Battery][Display], the stores the KDE locker and
    // PowerDevil read). Labels: "Never" | "5 minutes" | ... ;
    // requirePasswordAfter: "Immediately" | "5 seconds" |
    // "1 minute" | "5 minutes" | "Never" (LockGrace/LockOnResume).
    Q_PROPERTY(QString screenSaverIdle READ screenSaverIdle NOTIFY wiredChanged)
    Q_PROPERTY(QString displayOffBattery READ displayOffBattery NOTIFY wiredChanged)
    Q_PROPERTY(QString displayOffAc READ displayOffAc NOTIFY wiredChanged)
    Q_PROPERTY(QString requirePasswordAfter READ requirePasswordAfter NOTIFY wiredChanged)
    // Dim on battery: powerdevilrc [Battery][Display]
    // DimDisplayIdleTimeoutSec > 0. Auto-login: SDDM [Autologin] User
    // label (Off | Current user | other name verbatim). Idle logout:
    // logind IdleAction=logout label (Never | 30 minutes | 1 hour).
    Q_PROPERTY(bool dimOnBattery READ dimOnBattery NOTIFY wiredChanged)
    Q_PROPERTY(QString autoLogin READ autoLogin NOTIFY wiredChanged)
    Q_PROPERTY(QString idleLogout READ idleLogout NOTIFY wiredChanged)
    // Focus: modes + active mode from the shared focus/* store the
    // shell enforces. focusModes: [{id,name,active,custom}]
    Q_PROPERTY(QString focusActiveMode READ focusActiveMode NOTIFY focusChanged)
    Q_PROPERTY(QVariantList focusModes READ focusModes NOTIFY focusChanged)
    Q_PROPERTY(QString focusError READ focusError NOTIFY focusChanged)
    // Privacy: portal permission ledger via flatpak permission-list
    // [{table,object,app,permissions,effective,saved,masterOn}] +
    // exact error surface. effective is Deny while the capability
    // master switch is off; saved is the per-app choice that returns
    // when the master goes back on. privacyMasters maps every
    // capability title the Privacy pane serves to
    // {on, mediated, table, object} — mediated=false means the
    // portal permission store has no ledger for it on Vision, so
    // its master switch is a saved choice only (labelled as such).
    Q_PROPERTY(bool privacyBusy READ privacyBusy NOTIFY privacyChanged)
    Q_PROPERTY(QString privacyError READ privacyError NOTIFY privacyChanged)
    Q_PROPERTY(QVariantList privacyPermissions READ privacyPermissions NOTIFY privacyChanged)
    Q_PROPERTY(QVariantMap privacyMasters READ privacyMasters NOTIFY privacyChanged)
    // KScreen outputs [{name,connected,enabled,primary,scale,rotation,
    // hdr,modes:[{id,width,height,refresh,current}],currentMode,
    // posX,posY}] from kscreen-doctor -j; empty + displayError when
    // kscreen-doctor is absent (never invented outputs).
    Q_PROPERTY(QVariantList kscreenOutputs READ kscreenOutputs NOTIFY displayChanged)
    // Connect/System extras (see top comment). Known=false means
    // the state could not be read — never a guessed off.
    Q_PROPERTY(QString knownWifiPasswordStatus READ knownWifiPasswordStatus NOTIFY knownWifiChanged)
    Q_PROPERTY(QString sharedFolders READ sharedFolders NOTIFY networkChanged)
    Q_PROPERTY(bool hotspotPowerSaving READ hotspotPowerSaving NOTIFY networkChanged)
    Q_PROPERTY(bool hotspotPowerSavingKnown READ hotspotPowerSavingKnown NOTIFY networkChanged)
    Q_PROPERTY(bool vpnKillSwitch READ vpnKillSwitch NOTIFY networkChanged)
    Q_PROPERTY(bool vpnKillSwitchKnown READ vpnKillSwitchKnown NOTIFY networkChanged)
    // Ask-to-join mode read back from the glass-ask-join timer +
    // its unit file marker: "Notify" / "Ask" / "Off", "" unknown.
    Q_PROPERTY(QString askToJoinNetworks READ askToJoinNetworks NOTIFY networkChanged)
    // Ask-to-join-hotspots mode, same timer+marker read-back:
    // "Never" / "Ask" / "Automatic", "" unknown.
    Q_PROPERTY(QString askToJoinHotspots READ askToJoinHotspots NOTIFY networkChanged)
    // Allow VPN over metered: on = no watcher; off = the
    // glass-vpn-metered timer is enabled and downs VPNs on
    // metered connections. Known=false when systemctl cannot say.
    Q_PROPERTY(bool vpnOverMetered READ vpnOverMetered NOTIFY networkChanged)
    Q_PROPERTY(bool vpnOverMeteredKnown READ vpnOverMeteredKnown NOTIFY networkChanged)
    // Bluetooth internet sharing = the "Vision Bluetooth Sharing"
    // NetworkManager NAP profile being active.
    Q_PROPERTY(bool bluetoothInternetSharing READ bluetoothInternetSharing NOTIFY networkChanged)
    Q_PROPERTY(bool bluetoothInternetSharingKnown READ bluetoothInternetSharingKnown NOTIFY networkChanged)
    // Audio auto-switch = module-switch-on-connect loaded in the
    // PulseAudio/PipeWire-pulse server (pactl list short modules).
    Q_PROPERTY(bool btAudioAutoSwitch READ btAudioAutoSwitch NOTIFY networkChanged)
    Q_PROPERTY(bool btAudioAutoSwitchKnown READ btAudioAutoSwitchKnown NOTIFY networkChanged)
    // Optimise video on battery = glass-video-battery timer on.
    Q_PROPERTY(bool videoStreamingOnBattery READ videoStreamingOnBattery NOTIFY networkChanged)
    Q_PROPERTY(bool videoStreamingOnBatteryKnown READ videoStreamingOnBatteryKnown NOTIFY networkChanged)
    // Firmware power settings from /sys/class/firmware-attributes;
    // known=false when the firmware exposes no matching setting
    // (then the setter says so, it never fakes a toggle).
    Q_PROPERTY(bool restartAfterPowerFailure READ restartAfterPowerFailure NOTIFY networkChanged)
    Q_PROPERTY(bool restartAfterPowerFailureKnown READ restartAfterPowerFailureKnown NOTIFY networkChanged)
    Q_PROPERTY(bool startUpOnLidOpen READ startUpOnLidOpen NOTIFY networkChanged)
    Q_PROPERTY(bool startUpOnLidOpenKnown READ startUpOnLidOpenKnown NOTIFY networkChanged)
    Q_PROPERTY(bool vpnDisconnectOnSwitch READ vpnDisconnectOnSwitch NOTIFY networkChanged)
    Q_PROPERTY(bool vpnDisconnectOnSwitchKnown READ vpnDisconnectOnSwitchKnown NOTIFY networkChanged)
    Q_PROPERTY(bool screenSharing READ screenSharing NOTIFY networkChanged)
    Q_PROPERTY(bool screenSharingKnown READ screenSharingKnown NOTIFY networkChanged)
    Q_PROPERTY(QString screenSharingPassword READ screenSharingPassword NOTIFY networkChanged)
    Q_PROPERTY(bool remoteManagement READ remoteManagement NOTIFY networkChanged)
    Q_PROPERTY(bool remoteManagementKnown READ remoteManagementKnown NOTIFY networkChanged)
    Q_PROPERTY(bool diskSleep READ diskSleep NOTIFY wiredChanged)
    Q_PROPERTY(bool diskSleepKnown READ diskSleepKnown NOTIFY wiredChanged)
    Q_PROPERTY(QString wakeSchedule READ wakeSchedule NOTIFY wiredChanged)
    Q_PROPERTY(bool wakeScheduleOn READ wakeScheduleOn NOTIFY wiredChanged)
    Q_PROPERTY(QString wakeScheduleDays READ wakeScheduleDays NOTIFY wiredChanged)
    Q_PROPERTY(QString wakeScheduleTime READ wakeScheduleTime NOTIFY wiredChanged)
    Q_PROPERTY(QString powerScheduleAction READ powerScheduleAction NOTIFY wiredChanged)
    Q_PROPERTY(QString powerScheduleTime READ powerScheduleTime NOTIFY wiredChanged)
    // [{app, port, proto, allowed}] listening sockets x firewalld
    // default-zone open ports; empty + firewallError when unreadable.
    Q_PROPERTY(QVariantList firewallAppRules READ firewallAppRules NOTIFY connectChanged)
    Q_PROPERTY(bool backgroundUpdates READ backgroundUpdates NOTIFY wiredChanged)
    Q_PROPERTY(bool backgroundUpdatesKnown READ backgroundUpdatesKnown NOTIFY wiredChanged)
    // {known, prefs, updates} from 49-vision-admin.rules markers.
    Q_PROPERTY(QVariantMap adminChecks READ adminChecks NOTIFY wiredChanged)
    Q_PROPERTY(QString usbAccessories READ usbAccessories NOTIFY wiredChanged)
    Q_PROPERTY(QString usersStatus READ usersStatus NOTIFY usersChanged)
    // Guest user: a real passwordless `guest` account (GECOS
    // "Vision Guest") shown at the SDDM sign-in; known=false
    // until getent answers. Off deletes account + home.
    Q_PROPERTY(bool guestUser READ guestUser NOTIFY usersChanged)
    Q_PROPERTY(bool guestUserKnown READ guestUserKnown NOTIFY usersChanged)
    // Connect/System pending pass: hotspot uplink from saved
    // profiles' ipv4.route-metric ("" = mixed/unreadable, never a
    // guessed uplink); per-app energy is CPU time from /proc
    // (no per-app watt meter exists, the pane says so); guest
    // shared folders from testparm's effective "map to guest";
    // downtime {known,on,days,from,to,block} from the user timer
    // unit files + is-enabled; restrictions {known,on,
    // allowAccount,allowPasscode} from the polkit rules markers.
    Q_PROPERTY(QString hotspotShareFrom READ hotspotShareFrom NOTIFY networkChanged)
    Q_PROPERTY(QString energyByApp READ energyByApp NOTIFY networkChanged)
    Q_PROPERTY(bool guestSharedFolders READ guestSharedFolders NOTIFY usersChanged)
    Q_PROPERTY(bool guestSharedFoldersKnown READ guestSharedFoldersKnown NOTIFY usersChanged)
    Q_PROPERTY(QVariantMap downtimeSettings READ downtimeSettings NOTIFY wiredChanged)
    Q_PROPERTY(QVariantMap restrictions READ restrictions NOTIFY wiredChanged)
    Q_PROPERTY(QString diskPasswordRequired READ diskPasswordRequired CONSTANT)
    // Signed-software auto-allow (system timer opening firewalld
    // ports for pacman-owned listeners), tracker-domain hosts
    // block, web-content DNS filter on the active profile,
    // Screen Time passcode/lock, LUKS key-slot status. Known
    // flags stay false until the real state has been read.
    Q_PROPERTY(bool signedAutoAllow READ signedAutoAllow NOTIFY wiredChanged)
    Q_PROPERTY(bool signedAutoAllowKnown READ signedAutoAllowKnown NOTIFY wiredChanged)
    Q_PROPERTY(bool trackerBlock READ trackerBlock NOTIFY networkChanged)
    Q_PROPERTY(bool trackerBlockKnown READ trackerBlockKnown NOTIFY networkChanged)
    Q_PROPERTY(QString webContentFilter READ webContentFilter NOTIFY networkChanged)
    Q_PROPERTY(bool screenTimePasscodeSet READ screenTimePasscodeSet NOTIFY wiredChanged)
    Q_PROPERTY(bool screenTimeLocked READ screenTimeLocked NOTIFY wiredChanged)
    Q_PROPERTY(bool screenTimeUnlocked READ screenTimeUnlocked NOTIFY wiredChanged)
    Q_PROPERTY(QString screenTimeStatus READ screenTimeStatus NOTIFY wiredChanged)
    Q_PROPERTY(QString luksRecovery READ luksRecovery NOTIFY wiredChanged)
    // Connect/System pending pass 2: app source = pacman SigLevel
    // label; lockdown = USB-Deny + stealth composite (known=false
    // until both halves read); store content = Flatpak-install
    // polkit deny marker; app limit {known,on,limit,block,
    // usageToday} from the glass-app-limit user timer marker +
    // its usage state file; login accessibility / device
    // profiles / enrolment are live filesystem+tool reads;
    // btPairingAgent = pairing-agent process + BlueZ Pairable;
    // vpnAppsStatus = live tunnel state (per-app routing itself
    // has no cgroup backend and the pane says so);
    // privacySystemServices maps capability title -> mediating
    // service state read with systemctl.
    Q_PROPERTY(QString appSource READ appSource NOTIFY wiredChanged)
    Q_PROPERTY(bool lockdown READ lockdown NOTIFY wiredChanged)
    Q_PROPERTY(bool lockdownKnown READ lockdownKnown NOTIFY wiredChanged)
    Q_PROPERTY(QString storeContent READ storeContent NOTIFY wiredChanged)
    Q_PROPERTY(QVariantMap appLimit READ appLimit NOTIFY wiredChanged)
    Q_PROPERTY(QString loginAccessibility READ loginAccessibility NOTIFY wiredChanged)
    Q_PROPERTY(QString deviceProfiles READ deviceProfiles NOTIFY wiredChanged)
    Q_PROPERTY(QString enrolmentStatus READ enrolmentStatus NOTIFY wiredChanged)
    Q_PROPERTY(QString btPairingAgent READ btPairingAgent NOTIFY bluetoothChanged)
    Q_PROPERTY(QString vpnAppsStatus READ vpnAppsStatus NOTIFY networkChanged)
    Q_PROPERTY(QVariantMap privacySystemServices READ privacySystemServices NOTIFY privacyChanged)
    // Pending-reduction pass: BlueZ adapter alias (Discoverable
    // as), ask-to-buy (polkit rule demanding administrator
    // authentication for PackageKit installs and pacman via
    // pkexec) and crash-report retention (systemd-coredump
    // Storage drop-in; kept on this computer, never uploaded —
    // no sender ships). Known flags stay false until read.
    Q_PROPERTY(QString bluetoothAlias READ bluetoothAlias NOTIFY bluetoothChanged)
    Q_PROPERTY(bool askToBuy READ askToBuy NOTIFY wiredChanged)
    Q_PROPERTY(bool askToBuyKnown READ askToBuyKnown NOTIFY wiredChanged)
    Q_PROPERTY(bool crashReports READ crashReports NOTIFY wiredChanged)
    Q_PROPERTY(bool crashReportsKnown READ crashReportsKnown NOTIFY wiredChanged)
    // System log storage: journald Storage= drop-in label
    // (Automatic|Persistent|Volatile, other values verbatim).
    Q_PROPERTY(QString journalStorage READ journalStorage NOTIFY wiredChanged)
    // Communication limits + Always Allowed: {known,on,
    // duringScreenTime,duringDowntime,alwaysAllowed,
    // specificApps} from the glass-comm-limits user timer
    // marker + is-enabled. The watcher freezes (SIGSTOP) known
    // communication apps that are not exempt for the current
    // level and resumes (SIGCONT) what it froze when the level
    // allows them again; it cannot tell people apart inside an
    // app, and the pane says so.
    Q_PROPERTY(QVariantMap commLimits READ commLimits NOTIFY wiredChanged)
    // Bluetooth-device audio processing on this computer (the
    // headset's own ANC/wear detection stays firmware): noise
    // control = PipeWire echo-cancel source as default input,
    // microphone channel = remap-source left/right, pause on
    // disconnect = user watcher pausing MPRIS players when the
    // last Bluetooth sink goes away. Labels settle on pactl /
    // systemctl re-reads; known=false until pactl answers.
    Q_PROPERTY(QString btNoiseControl READ btNoiseControl NOTIFY bluetoothChanged)
    Q_PROPERTY(bool btNoiseKnown READ btNoiseKnown NOTIFY bluetoothChanged)
    Q_PROPERTY(QString btMicChannel READ btMicChannel NOTIFY bluetoothChanged)
    Q_PROPERTY(bool btPauseOnDisconnect READ btPauseOnDisconnect NOTIFY bluetoothChanged)
    Q_PROPERTY(bool btPauseKnown READ btPauseKnown NOTIFY bluetoothChanged)
public:
    explicit SettingsBackend(QObject* parent = nullptr);
    Q_INVOKABLE QVariant prefGet(const QString& category, const QString& key,
                                 const QVariant& fallback) const;
    Q_INVOKABLE void prefSet(const QString& category, const QString& key,
                             const QVariant& value);
    // Shared personalisation store (~/.config/GlassOS/glass-ui.conf,
    // common/glasswallpaper.h): wallpaper/* and customize/* keys the
    // shell actually renders. prefGet/prefSet above stay Settings-local.
    // sharedGet falls back to the legacy glass-settings-team1 value for
    // customize/* so choices saved before the shared store carry over.
    Q_INVOKABLE QVariant sharedGet(const QString& key,
                                   const QVariant& fallback) const;
    Q_INVOKABLE void sharedSet(const QString& key, const QVariant& value);
    // Built-in wallpapers: [{id, name, darkUrl, lightUrl, exists}]
    Q_INVOKABLE QVariantList wallpaperBuiltins() const;
    // Copy a user-picked picture into ~/.local/share/GlassOS/wallpapers
    // (so moving/deleting the original can't break desktop/lock) after
    // verifying it really decodes as an image. Returns
    // {ok: bool, path: stored path, error: exact failure text}.
    Q_INVOKABLE QVariantMap importWallpaper(const QString& url);
    // Full apply (common/glasswallpaper.h applyCustomWallpaper):
    // target "desktop" | "lock", copies + writes wallpaper/* in
    // one sync (lock also clears lockSame) + greeter mirror.
    // Same return map, plus warning for a non-fatal mirror miss.
    Q_INVOKABLE QVariantMap applyWallpaper(const QString& target,
                                           const QString& url);
    // After a built-in/lockSame pick written via sharedSet, keep
    // the SDDM greeter mirror on the effective lock picture.
    Q_INVOKABLE void syncGreeterWallpaper();
    Q_INVOKABLE QStringList panes() const;
    // Sidebar groups: [{title, panes:[...]}] in display order.
    Q_INVOKABLE QVariantList paneGroups() const;
    Q_INVOKABLE QString paneSubtitle(const QString& pane) const;
    // Search-to-row: "Pane › Row" hits (synonyms incl. Hinglish basics,
    // e.g. "awaz" -> Sound, as in the B2 prototype).
    Q_INVOKABLE QStringList search(const QString& query) const;

    bool wifiBusy() const { return m_wifiBusy; }
    bool wifiStateKnown() const { return m_wifiStateKnown; }
    bool wifiEnabled() const { return m_wifiEnabled; }
    QString wifiError() const { return m_wifiError; }
    QVariantList wifiNetworks() const { return m_wifiNetworks; }
    Q_INVOKABLE void refreshWifi(bool rescan = false);
    Q_INVOKABLE void setWifiEnabled(bool on);
    // NOTE: nmcli takes the password as an argument, so it is briefly
    // visible in the process list. Documented in README; the real fix
    // is a NetworkManager D-Bus secret agent, not a shell trick.
    Q_INVOKABLE void connectWifi(const QString& ssid, const QString& password);
    // Join Other Network: security label (WPA2/WPA3 Personal | WEP |
    // None; Enterprise is an honest error — it needs an identity and
    // certificate from the 802.1X page), remember -> profile
    // autoconnect, hidden -> profile 802-11-wireless.hidden, both
    // written to the joined profile and re-read via refreshWifi.
    Q_INVOKABLE void connectWifiOptions(const QString& ssid,
        const QString& password, const QString& security,
        bool remember, bool hidden);
    Q_INVOKABLE void disconnectWifi();
    // Saved profiles, re-read from nmcli after every change; a change
    // that does not re-read as requested surfaces the exact error.
    bool knownWifiBusy() const { return m_knownWifiBusy; }
    QString knownWifiError() const { return m_knownWifiError; }
    QVariantList knownWifiNetworks() const { return m_knownWifi; }
    QString knownWifiOrder() const { return m_knownWifiOrder; }
    Q_INVOKABLE void refreshKnownWifi();
    Q_INVOKABLE void forgetKnownWifi(const QString& uuid);
    Q_INVOKABLE void setKnownWifiAutoJoin(const QString& uuid, bool on);
    // Known-network order (Wi-Fi > Known Networks > Preferred
    // order, and Advanced > Known-network order — one setting):
    // writes connection.autoconnect-priority on every saved Wi-Fi
    // profile (Hotspot excluded), centred on the current median
    // priority so Service order's Ethernet/Wi-Fi separation is
    // preserved. Strongest signal = all equal; Most recent =
    // newer profile timestamp, higher priority; Manual order =
    // freeze the Known Networks list order (by name) as
    // priorities. Settled on the listKnownWifi re-read; no saved
    // networks is an honest error, never a silent no-op.
    Q_INVOKABLE void setKnownWifiOrder(const QString& label);

    bool defaultsBusy() const { return m_defaultsBusy; }
    QString defaultsError() const { return m_defaultsError; }
    QString defaultBrowserId() const { return m_defaultBrowserId; }
    QString defaultMailId() const { return m_defaultMailId; }
    QString defaultMail() const { return m_defaultMailName; }
    QString defaultFileManagerId() const { return m_defaultFileManagerId; }
    QString defaultFileManager() const { return m_defaultFileManagerName; }
    QVariantList browserApps() const { return m_browserApps; }
    QVariantList mailApps() const { return m_mailApps; }
    QVariantList fileManagerApps() const { return m_fileManagerApps; }
    QString defaultCalendarId() const { return m_defaultCalendarId; }
    QString defaultCalendar() const { return m_defaultCalendarName; }
    QVariantList calendarApps() const { return m_calendarApps; }
    QString defaultMusicId() const { return m_defaultMusicId; }
    QString defaultMusic() const { return m_defaultMusicName; }
    QVariantList musicApps() const { return m_musicApps; }
    QString defaultPhotosId() const { return m_defaultPhotosId; }
    QString defaultPhotos() const { return m_defaultPhotosName; }
    QVariantList photosApps() const { return m_photosApps; }
    QString defaultTerminalId() const { return m_defaultTerminalId; }
    QString defaultTerminal() const { return m_defaultTerminalName; }
    QVariantList terminalApps() const { return m_terminalApps; }
    Q_INVOKABLE void refreshDefaultApps();
    // role: browser|mail|fileManager|calendar|music|photos|terminal;
    // desktopId must be one
    // of that role's candidate .desktop ids. Re-reads to confirm.
    Q_INVOKABLE void setDefaultApp(const QString& role,
                                   const QString& desktopId);

    QString loginError() const { return m_loginError; }
    QVariantList loginItems() const { return m_loginItems; }
    QVariantList loginApps() const { return m_loginApps; }
    Q_INVOKABLE void refreshLoginItems();
    // User items only; system items (/etc/xdg/autostart) are read-only.
    Q_INVOKABLE void setLoginItemEnabled(const QString& fileName, bool on);
    Q_INVOKABLE void removeLoginItem(const QString& fileName);
    // Copy an installed app's .desktop into ~/.config/autostart.
    Q_INVOKABLE void addLoginItem(const QString& desktopId);

    bool bluetoothBusy() const { return m_btBusy; }
    bool bluetoothPowerKnown() const { return m_btPowerKnown; }
    bool bluetoothPowered() const { return m_btPowered; }
    bool bluetoothDiscoverable() const { return m_btDiscoverable; }
    bool bluetoothPairable() const {
        return m_btPairable == QStringLiteral("yes"); }
    bool bluetoothPairableKnown() const { return !m_btPairable.isEmpty(); }
    QString bluetoothAddress() const { return m_btAddress; }
    QString bluetoothController() const { return m_btController; }
    QString bluetoothError() const { return m_btError; }
    QVariantList bluetoothDevices() const { return m_btDevices; }
    Q_INVOKABLE void refreshBluetooth();
    Q_INVOKABLE void setBluetoothPowered(bool on);
    Q_INVOKABLE void setBluetoothDiscoverable(bool on);
    // bluetoothctl pairable on|off; refreshBluetooth re-read settles.
    Q_INVOKABLE void setBluetoothPairable(bool on);
    Q_INVOKABLE void scanBluetooth(); // 10s discovery, then re-list
    // verb: connect|disconnect|pair|remove|trust|untrust. Every verb
    // is confirmed by re-reading `bluetoothctl info` afterwards; a
    // state that does not match the verb surfaces as the error.
    Q_INVOKABLE void bluetoothDeviceAction(const QString& verb, const QString& address);
    int bluetoothDiscoverableTimeout() const { return m_btDiscTimeout; }
    QVariantMap bluetoothDeviceDetails() const { return m_btDetails; }
    Q_INVOKABLE void setBluetoothDiscoverableTimeout(int seconds);
    Q_INVOKABLE void refreshBluetoothDevice(const QString& address);
    QString bluetoothAudioProfile() const { return m_btAudioProfile; }
    // label: High quality (A2DP) | Calls (HFP) -> pactl card profile
    // a2dp-sink | headset-head-unit; confirmed by pactl re-read.
    Q_INVOKABLE void setBluetoothAudioProfile(const QString& address,
                                              const QString& label);
    bool bluetoothWakeKnown() const { return m_btWakeKnown; }
    bool bluetoothWakeEnabled() const { return m_btWake; }
    // pkexec writes enabled/disabled to every hci* power/wakeup
    // file; sysfs re-read confirms.
    Q_INVOKABLE void setBluetoothWake(bool on);

    bool soundBusy() const { return m_soundBusy; }
    QString soundError() const { return m_soundError; }
    double outputVolume() const { return m_outputVolume; }
    bool outputMuted() const { return m_outputMuted; }
    double inputVolume() const { return m_inputVolume; }
    bool inputMuted() const { return m_inputMuted; }
    QVariantList soundSinks() const { return m_sinks; }
    QVariantList soundSources() const { return m_sources; }
    Q_INVOKABLE void refreshSound();
    Q_INVOKABLE void setOutputVolume(double v); // coalesced while busy
    Q_INVOKABLE void setInputVolume(double v);
    Q_INVOKABLE void setOutputMuted(bool muted);
    Q_INVOKABLE void setInputMuted(bool muted);
    Q_INVOKABLE void setDefaultSoundDevice(int id);
    double outputBalance() const { return m_outputBalance; }
    QString soundBalanceError() const { return m_balanceError; }
    // Preserves total channel volume; confirmed by pactl re-read.
    Q_INVOKABLE void setOutputBalance(double v);
    bool spatialAudioKnown() const { return m_spatialKnown; }
    bool spatialAudio() const { return m_spatial; }
    QString inputLevel() const { return m_inputLevel; }
    // Load/unload module-virtual-surround-sink via pactl and make
    // glass-spatial the default sink (previous default restored on
    // off); pactl module list re-read confirms.
    Q_INVOKABLE void setSpatialAudio(bool on);
    // Sample the default source for ~0.7s (parecord raw s16le) and
    // publish the peak. No-op while a sample is already running.
    Q_INVOKABLE void sampleInputLevel();

    bool displayBusy() const { return m_displayBusy; }
    QString displayError() const { return m_displayError; }
    QVariantList backlights() const { return m_backlights; }
    QVariantList screens() const { return m_screens; }
    Q_INVOKABLE void refreshDisplay();
    Q_INVOKABLE void setBrightness(const QString& name, int percent);

    QString hostName() const;
    QString osName() const;
    QString kernel() const;
    QString cpuArch() const;
    QString qtVersion() const;
    QString userName() const;
    QString userDisplayName() const;
    QString homePath() const;
    QString initialPane() const;
    QString initialSub() const;
    QString initialSheet() const;
    QString initialSubTitle() const;
    QString uptime() const;
    QString memory() const;
    QString processor() const;
    QString graphics() const;
    QString displaySummary() const;
    QString storageSummary() const;
    QString dateTime() const;
    QString timeZone() const;
    QString language() const;
    QVariantList networkInterfaces() const;
    QString firewallStatus() const;
    bool firewallEnabled() const { return m_firewallEnabled; }
    bool firewallKnown() const { return m_firewallKnown; }
    bool firewallBusy() const { return m_firewallBusy; }
    QString firewallTool() const { return m_firewallTool; }
    QString firewallError() const { return m_firewallError; }
    Q_INVOKABLE void refreshFirewall();
    // pkexec systemctl enable/disable --now (firewalld/nftables) or
    // pkexec ufw --force enable/disable; administrator approval may
    // be asked and a dismissed prompt surfaces verbatim. Settles on
    // the re-read state, never on the command's word alone.
    Q_INVOKABLE void setFirewallEnabled(bool on);
    bool stealthKnown() const { return m_stealthKnown; }
    bool stealthEnabled() const { return m_stealth; }
    // pkexec sets the IPv4+IPv6 echo-ignore sysctls now and
    // persists both in /etc/sysctl.d/99-vision-stealth.conf;
    // /proc re-read confirms (batch1105).
    Q_INVOKABLE void setStealthMode(bool on);
    bool blockAllKnown() const { return m_blockAllKnown; }
    bool blockAllEnabled() const { return m_blockAll; }
    // firewalld: --set-target DROP|default on the default zone,
    // runtime + permanent (polkit may ask). ufw: pkexec ufw
    // default deny|allow incoming. nftables/none: honest error.
    // Settles on the readFirewall re-read.
    Q_INVOKABLE void setBlockAllIncoming(bool on);
    QVariantMap proxySettings() const;
    QString proxyError() const { return m_proxyError; }
    Q_INVOKABLE void refreshProxy();
    // label: Off|Manual|Automatic (PAC)|Auto-discovery (WPAD)|
    // Environment variables -> kioslaverc ProxyType 0..4.
    Q_INVOKABLE void setProxyMode(const QString& label);
    // Servers are host:port ("" clears). Writing manual servers
    // selects Manual mode; a PAC URL alone selects Automatic.
    // Mirrors manual values into environment.d (next sign-in for
    // non-KDE apps) and removes that file in every other mode.
    Q_INVOKABLE void applyProxy(const QString& http, const QString& https,
                                const QString& socks, const QString& pacUrl,
                                const QString& noProxy);
    QString helpError() const { return m_helpError; }
    // Launch Vision Help (glass-help, offline handbook). The app
    // takes no topic argument today, so this opens its home page.
    Q_INVOKABLE void openHelp();
    Q_INVOKABLE void openDeviceTool(const QString& tool);
    QString energyStatus() const;
    QString cpuGovernor() const;
    double storageUsedFraction() const;
    QVariantList storageCategories() const;
    QString trashSize() const;
    QString defaultBrowser() const;
    bool systemUpdateBusy() const { return m_sysBusy; }
    bool systemUpdateChecking() const { return m_sysChecking; }
    bool systemUpdateCheckFailed() const { return m_sysCheckFailed; }
    bool systemUpdateChecked() const { return m_sysChecked; }
    QString systemUpdateStatus() const { return m_sysStatus; }
    QVariantList systemUpdates() const { return m_sysUpdates; }
    QString snapshotStatus() const;
    Q_INVOKABLE void checkSystemUpdates();
    Q_INVOKABLE void applySystemUpdates(); // snapshot if possible, then -Syu

    bool powerBusy() const { return m_powerBusy; }
    QString powerError() const { return m_powerError; }
    QString powerProfile() const { return m_powerProfile; }
    QStringList powerProfiles() const { return m_powerProfiles; }
    QVariantMap batteryInfo() const { return m_battery; }
    QVariantMap sleepSettings() const { return m_sleep; }
    QString batteryHistory() const { return m_batteryHistory; }
    Q_INVOKABLE void refreshPower();
    // name must be one powerProfiles() reported; re-read confirms.
    Q_INVOKABLE void setPowerProfile(const QString& name);

    bool usersBusy() const { return m_usersBusy; }
    QString usersError() const { return m_usersError; }
    QVariantList userAccounts() const { return m_users; }
    QVariantMap currentUserInfo() const { return m_currentUser; }
    Q_INVOKABLE void refreshUsers();

    bool printersBusy() const { return m_printersBusy; }
    QString printersError() const { return m_printersError; }
    QVariantList printers() const { return m_printers; }
    QString defaultPrinter() const { return m_defaultPrinter; }
    Q_INVOKABLE void refreshPrinters();
    // User default via lpoptions -d; re-read via lpstat -d confirms.
    Q_INVOKABLE void setDefaultPrinter(const QString& name);

    bool networkBusy() const { return m_networkBusy; }
    QString networkError() const { return m_networkError; }
    QVariantMap networkInfo() const { return m_networkInfo; }
    bool airplaneMode() const { return m_airplane; }
    bool airplaneKnown() const { return m_airplaneKnown; }
    QVariantList vpnConnections() const { return m_vpns; }
    bool hotspotActive() const { return m_hotspotActive; }
    QString hotspotSsid() const { return m_hotspotSsid; }
    QString hotspotPassword() const { return m_hotspotPassword; }
    QString hotspotBand() const { return m_hotspotBand; }
    bool sshActive() const { return m_sshActive; }
    bool sshKnown() const { return m_sshKnown; }
    bool wifiAutoJoinAll() const { return m_wifiAutoJoinAll; }
    bool wifiAutoJoinKnown() const { return m_wifiAutoJoinKnown; }
    int wifiAutoJoinCount() const { return m_wifiAutoJoinCount; }
    int wifiAutoJoinTotal() const { return m_wifiAutoJoinTotal; }
    QString serviceOrder() const { return m_serviceOrder; }
    Q_INVOKABLE void refreshNetwork();
    // Sets connection.autoconnect on every saved Wi-Fi profile
    // (Hotspot excluded), then re-reads the aggregate to confirm.
    Q_INVOKABLE void setWifiAutoJoinKnown(bool on);
    // label: Ethernet first|Wi-Fi first|Manual order. Writes
    // connection.autoconnect-priority (+10/-10, or 0 for manual)
    // on every saved Ethernet/Wi-Fi profile, then re-reads.
    Q_INVOKABLE void setServiceOrder(const QString& label);
    Q_INVOKABLE void setAirplaneMode(bool on);
    // Metered + private address act on the active connection /
    // active Wi-Fi profile; confirmed by nmcli re-read.
    Q_INVOKABLE void setMetered(bool on);
    Q_INVOKABLE void setPrivateWifiAddress(const QString& label);
    Q_INVOKABLE void setWakeOnLan(const QString& label);
    Q_INVOKABLE void setVpnActive(const QString& uuid, bool on);
    Q_INVOKABLE void setHotspot(bool on);
    Q_INVOKABLE void setHotspotBand(const QString& label);
    // systemctl start/stop sshd (polkit may ask); is-active confirms.
    Q_INVOKABLE void setSshActive(bool on);
    bool vpnAutoJoinAll() const { return m_vpnAutoJoinAll; }
    bool vpnAutoJoinKnown() const { return m_vpnAutoJoinKnown; }
    int vpnAutoJoinCount() const { return m_vpnAutoJoinCount; }
    int vpnAutoJoinTotal() const { return m_vpnAutoJoinTotal; }
    bool vpnAllTraffic() const { return m_vpnAllTraffic; }
    bool vpnAllTrafficKnown() const { return m_vpnAllTrafficKnown; }
    int vpnAllTrafficCount() const { return m_vpnAllTrafficCount; }
    bool printerSharing() const { return m_printerSharing; }
    bool printerSharingKnown() const { return m_printerSharingKnown; }
    bool cupsRemoteAdmin() const { return m_cupsRemoteAdmin; }
    bool cupsRemoteAdminKnown() const { return m_cupsRemoteAdminKnown; }
    bool cupsRemoteAny() const { return m_cupsRemoteAny; }
    bool cupsRemoteAnyKnown() const { return m_cupsRemoteAnyKnown; }
    bool cupsDebugLogging() const { return m_cupsDebugLogging; }
    bool cupsDebugLoggingKnown() const {
        return m_cupsDebugLoggingKnown; }
    bool cupsUserCancelAny() const { return m_cupsUserCancelAny; }
    bool cupsUserCancelAnyKnown() const {
        return m_cupsUserCancelAnyKnown; }
    bool bluetoothSharing() const { return m_bluetoothSharing; }
    bool bluetoothSharingKnown() const { return m_bluetoothSharingKnown; }
    // Addressing on the active connection profile (networkInfo keys
    // ipv4Method/ipv6Method/mtu/dnsOverTls carry the re-read labels;
    // dnssec/dnssecKnown come from resolvectl on the primary device).
    // Labels are the pane's picker text; unknown raw NM values are
    // shown verbatim rather than snapped to a picker entry.
    Q_INVOKABLE void setIpv4Method(const QString& label);
    Q_INVOKABLE void setIpv6Method(const QString& label);
    Q_INVOKABLE void setMtu(const QString& label);
    Q_INVOKABLE void setDnsOverTls(const QString& label);
    Q_INVOKABLE void setDnssec(bool on);
    // Connect pending pass: more active-profile fields, all
    // nmcli modify + readNetwork re-read (networkInfo labels).
    // ignoreAutoDns is ipv4+ipv6.ignore-auto-dns, On only
    // when both ignore auto DNS (batch1065; manual DNS sets
    // both too); ipv6Privacy is ipv6.ip6-privacy;
    // autoPriority is
    // connection.autoconnect-priority; reconnectRetries is
    // connection.autoconnect-retries. Wi-Fi band/power saving
    // act on the joined Wi-Fi profile (802-11-wireless.band /
    // .powersave), not the primary when that is Ethernet.
    Q_INVOKABLE void setIgnoreAutoDns(bool on);
    Q_INVOKABLE void setIpv6Privacy(const QString& label);
    Q_INVOKABLE void setAutoConnectPriority(const QString& label);
    Q_INVOKABLE void setReconnectRetries(const QString& label);
    Q_INVOKABLE void setWifiBand(const QString& label);
    Q_INVOKABLE void setWifiPowersave(const QString& label);
    // Connect batch 2: hidden-SSID flag on the joined Wi-Fi
    // profile (802-11-wireless.hidden), local-only default route
    // (ipv4+ipv6.never-default on the active profile), hotspot
    // client isolation (802-11-wireless.ap-isolation on the
    // Hotspot profile). All settle on the readNetwork re-read
    // (networkInfo wifiHidden/neverDefault/hotspotIsolation).
    Q_INVOKABLE void setWifiHidden(bool on);
    Q_INVOKABLE void setNeverDefault(bool on);
    Q_INVOKABLE void setHotspotIsolation(bool on);
    // Connect batch 3: more active-profile fields, nmcli modify
    // + readNetwork re-read (networkInfo labels +Known flags).
    // dhcpHostname/dhcp6Hostname are ipv4/ipv6.dhcp-send-hostname,
    // ignoreAutoRoutes/ignoreAutoRoutes6 are
    // ipv4/ipv6.ignore-auto-routes, ipv6AddrGen is
    // ipv6.addr-gen-mode, dhcpTimeout is ipv4.dhcp-timeout,
    // authRetries is connection.auth-retries (802.1X), and
    // wifiScanRandMac is 802-11-wireless.scan-rand-mac-address
    // on the joined Wi-Fi profile.
    Q_INVOKABLE void setDhcpHostname(bool on);
    Q_INVOKABLE void setDhcp6Hostname(bool on);
    Q_INVOKABLE void setIgnoreAutoRoutes(bool on);
    Q_INVOKABLE void setIgnoreAutoRoutes6(bool on);
    Q_INVOKABLE void setIpv6AddrGen(const QString& label);
    Q_INVOKABLE void setDhcpTimeout(const QString& label);
    Q_INVOKABLE void setAuthRetries(const QString& label);
    Q_INVOKABLE void setWifiScanRandMac(bool on);
    // resolvectl mdns/llmnr on the primary device, like DNSSEC;
    // networkInfo mdns/llmnr (+Known) settle on the re-read.
    Q_INVOKABLE void setMdns(bool on);
    Q_INVOKABLE void setLlmnr(bool on);
    // Aggregates over every saved VPN/WireGuard profile; no saved
    // profile is an honest error, never a silent no-op.
    Q_INVOKABLE void setVpnAutoJoin(bool on);
    Q_INVOKABLE void setVpnSendAllTraffic(bool on);
    // cupsctl --share-printers / --no-share-printers (CUPS admin
    // approval may be asked); _share_printers re-read confirms.
    Q_INVOKABLE void setPrinterSharing(bool on);
    // cupsctl --remote-admin / --no-remote-admin; _remote_admin
    // re-read confirms. Remote admin lets other machines open
    // the CUPS web interface as administrator.
    Q_INVOKABLE void setCupsRemoteAdmin(bool on);
    // cupsctl --remote-any / --no-remote-any; _remote_any re-read
    // confirms. Lets other machines print from the internet side.
    Q_INVOKABLE void setCupsRemoteAny(bool on);
    // cupsctl --[no-]debug-logging / --[no-]user-cancel-any;
    // _debug_logging / _user_cancel_any re-reads confirm.
    Q_INVOKABLE void setCupsDebugLogging(bool on);
    Q_INVOKABLE void setCupsUserCancelAny(bool on);
    // systemctl --user enable/disable --now obex (batch1085:
    // running + sign-in enablement, never runtime-only).
    Q_INVOKABLE void setBluetoothSharing(bool on);
    bool fileSharing() const { return m_fileSharing; }
    bool fileSharingKnown() const { return m_fileSharingKnown; }
    bool mediaSharing() const { return m_mediaSharing; }
    bool mediaSharingKnown() const { return m_mediaSharingKnown; }
    QString hotspotClients() const { return m_hotspotClients; }
    QVariantMap wifiAdminChecks() const { return m_wifiAdminChecks; }
    // pkexec systemctl enable/disable --now smb nmb (Samba);
    // a missing unit is reported before any password prompt.
    Q_INVOKABLE void setFileSharing(bool on);
    // systemctl --user enable/disable --now rygel (DLNA media).
    Q_INVOKABLE void setMediaSharing(bool on);
    // key: create|change|toggle. Rewrites the polkit rules file
    // with exactly the checked actions requiring AUTH_ADMIN_KEEP
    // (one pkexec install, or rm when none are checked), then
    // re-reads the file to confirm.
    Q_INVOKABLE void setWifiAdminCheck(const QString& key, bool on);
    // VPN creation through NetworkManager. type is the pane label
    // (WireGuard|OpenVPN|IKEv2|L2TP/IPsec (legacy)); auth is
    // Password|Certificate|Shared secret. WireGuard cannot be
    // created from a server address (it needs keys) and says so;
    // OpenVPN/IKEv2/L2TP need their NetworkManager plugin and
    // surface nmcli's exact error when it is missing. Confirmed
    // by the new profile appearing in the re-read VPN list.
    Q_INVOKABLE void createVpn(const QString& type, const QString& name,
                               const QString& server,
                               const QString& account,
                               const QString& auth);
    // nmcli connection import type wireguard|openvpn file <path>;
    // confirmed by the VPN list growing on re-read.
    Q_INVOKABLE void importVpn(const QString& type, const QString& path);
    // 802.1X on the joined Wi-Fi profile: label PEAP|TLS
    // (certificate)|TTLS|LEAP -> 802-1x.eap (+ key-mgmt wpa-eap);
    // identity/CA-cert path ("" clears, a named file must exist);
    // auto-join is the profile's connection.autoconnect. All
    // settle on the readNetwork re-read (networkInfo dot1x*).
    Q_INVOKABLE void setDot1xAuth(const QString& label);
    Q_INVOKABLE void applyDot1xIdentity(const QString& username,
                                        const QString& caCertPath);
    Q_INVOKABLE void setDot1xAutoJoin(bool on);
    // Active-service actions (nmcli connection up/down/delete on the
    // primary profile). Renew = re-activate, which renegotiates
    // DHCP; the pane says the connection drops briefly. Each settles
    // on the readNetwork re-read, never the command's word alone.
    Q_INVOKABLE void renewDhcpLease();
    Q_INVOKABLE void deactivatePrimaryService();
    Q_INVOKABLE void deletePrimaryService();
    // Manual DNS on the active profile: comma-separated servers
    // (validated IP addresses, "" clears back to automatic).
    // Writes ipv4/ipv6.dns (split by family) + both
    // ignore-auto-dns flags (batch1065), reapplies the
    // device, and settles on networkInfo[manualDns/6].
    Q_INVOKABLE void setDnsServers(const QString& csv);
    // Search domains on the active profile: comma-separated
    // domains (validated, "" clears). Writes ipv4.dns-search,
    // reapplies the device, settles on networkInfo
    // [manualSearchDomains] from the re-read.
    Q_INVOKABLE void setDnsSearchDomains(const QString& csv);
    // label: Private|Public -> connection.zone home|public on the
    // active profile (firewalld enforces the zone when it runs).
    Q_INVOKABLE void setNetworkProfile(const QString& label);
    // label: Wi-Fi|Ethernet|Bridge|Bond|VLAN -> nmcli connection
    // add; VPN is an honest error pointing at the VPN page (a tunnel
    // needs server/keys this form does not collect).
    Q_INVOKABLE void addNetworkService(const QString& label);

    bool wiredBusy() const { return m_wiredBusy; }
    QString wiredError() const { return m_wiredError; }
    bool ntpEnabled() const { return m_ntp; }
    bool ntpKnown() const { return m_ntpKnown; }
    QString timeSource() const { return m_timeSource; }
    QString timeZoneName() const { return m_tzName; }
    bool monoAudio() const { return m_mono; }
    bool monoKnown() const { return m_monoKnown; }
    QString paperSize() const { return m_paperSize; }
    double chargeLimit() const { return m_chargeLimit; }
    bool chargeLimitKnown() const { return m_chargeKnown; }
    bool preventSleep() const { return m_preventSleep; }
    bool autoEmptyTrash() const { return m_autoTrash; }
    bool autoUpdateCheck() const { return m_autoUpdate; }
    bool updateDownload() const { return m_updateDownload; }
    bool updateInstallSystem() const { return m_updateInstallSystem; }
    bool updateInstallApps() const { return m_updateInstallApps; }
    bool updateSecurityResponses() const {
        return m_updateSecurityResponses;
    }
    QString betaUpdates() const { return m_betaUpdates; }
    QString updateHistory() const { return m_updateHistory; }
    QString autoUpdateStatus() const { return m_autoUpdateStatus; }
    bool autoUpdateFailed() const { return m_autoUpdateFailed; }
    QString exportStatus() const { return m_exportStatus; }
    QString settingsHistorySummary() const;
    QString diagnosticsSummary() const;
    QString serialNumber() const;
    QString diskEncryption() const;
    QString secureBoot() const;
    QString inputLayout() const;
    double keyRepeatRate() const { return m_keyRate; }
    double keyRepeatDelay() const { return m_keyDelay; }
    QString capsLockAction() const { return m_capsAction; }
    bool trackpadTap() const { return m_tpTap; }
    bool trackpadNatural() const { return m_tpNatural; }
    double trackpadSpeed() const { return m_tpSpeed; }
    bool mouseNatural() const { return m_mouseNatural; }
    double mouseSpeed() const { return m_mouseSpeed; }
    double mouseScrollSpeed() const { return m_mouseScroll; }
    double doubleClickSpeed() const { return m_dblClick; }
    bool pointerPrecision() const { return m_precision; }
    QString nightShiftSchedule() const { return m_nightSchedule; }
    double nightShiftTemp() const { return m_nightTemp; }
    bool nightShiftUntilTomorrow() const { return m_nightUntil; }
    Q_INVOKABLE void refreshWired();
    Q_INVOKABLE void setNtpEnabled(bool on);
    Q_INVOKABLE void setTimeZone(const QString& zone);
    Q_INVOKABLE void setMonoAudio(bool on);
    Q_INVOKABLE void setPaperSize(const QString& size);
    Q_INVOKABLE void setChargeLimit(double v);
    Q_INVOKABLE void setPreventSleep(bool on);
    Q_INVOKABLE void setAutoEmptyTrash(bool on);
    Q_INVOKABLE void setAutoUpdateCheck(bool on);
    // kind: download|installSystem|installApps|
    // securityResponses (timers above); one pkexec for the
    // system timers, is-enabled re-read confirms every one.
    Q_INVOKABLE void setUpdateAutomation(const QString& kind,
                                         bool on);
    // label: Off | Arch testing repositories (pacman.conf
    // core-testing/extra-testing, one pkexec, re-read confirms).
    Q_INVOKABLE void setBetaUpdates(const QString& label);
    // Retry a failed automatic install now (pkexec systemctl
    // start --no-block glass-update-install.service).
    Q_INVOKABLE void retryAutoUpdate();
    Q_INVOKABLE void emptyTrash();
    Q_INVOKABLE void exportSettings();
    Q_INVOKABLE void undoLastSettingChange();
    Q_INVOKABLE void setKeyRepeatRate(double v);
    Q_INVOKABLE void setKeyRepeatDelay(double v);
    Q_INVOKABLE void setCapsLockAction(const QString& label);
    Q_INVOKABLE void setTrackpadTap(bool on);
    Q_INVOKABLE void setTrackpadNatural(bool on);
    Q_INVOKABLE void setTrackpadSpeed(double v);
    Q_INVOKABLE void setMouseNatural(bool on);
    Q_INVOKABLE void setMouseSpeed(double v);
    Q_INVOKABLE void setMouseScrollSpeed(double v);
    Q_INVOKABLE void setDoubleClickSpeed(double v);
    Q_INVOKABLE void setPointerPrecision(bool on);
    Q_INVOKABLE void setScrollDirection(const QString& label);
    Q_INVOKABLE void setNightShiftSchedule(const QString& label);
    Q_INVOKABLE void setNightShiftTemp(double v);
    Q_INVOKABLE void setNightShiftUntilTomorrow(bool on);
    double pointerSize() const { return m_pointerSize; }
    Q_INVOKABLE void setPointerSize(double v);
    QString screenSaverIdle() const { return m_screenSaverIdle; }
    QString displayOffBattery() const { return m_displayOffBattery; }
    QString displayOffAc() const { return m_displayOffAc; }
    QString requirePasswordAfter() const { return m_requirePassword; }
    // Each writes its config store and settles on the re-read
    // label; a mismatch surfaces in wiredError, never a fake set.
    Q_INVOKABLE void setScreenSaverIdle(const QString& label);
    Q_INVOKABLE void setDisplayOffBattery(const QString& label);
    Q_INVOKABLE void setDisplayOffAc(const QString& label);
    Q_INVOKABLE void setRequirePasswordAfter(const QString& label);
    bool dimOnBattery() const { return m_dimOnBattery; }
    QString autoLogin() const { return m_autoLogin; }
    QString idleLogout() const { return m_idleLogout; }
    // powerdevilrc DimDisplayIdleTimeoutSec 120 (on) / -1 (off) on
    // the Battery profile; file re-read confirms.
    Q_INVOKABLE void setDimOnBattery(bool on);
    // label: Off|Current user. pkexec writes/removes the SDDM
    // drop-in /etc/sddm.conf.d/99-vision-autologin.conf (session =
    // first glass/vision/plasma wayland session installed); the
    // drop-in re-read confirms. Applies at next sign-in screen.
    Q_INVOKABLE void setAutoLogin(const QString& label);
    // label: Never|30 minutes|1 hour. pkexec writes/removes the
    // logind drop-in and SIGHUPs systemd-logind to reload it; the
    // drop-in re-read confirms.
    Q_INVOKABLE void setIdleLogout(const QString& label);
    QString focusActiveMode() const;
    QVariantList focusModes() const;
    QString focusError() const { return m_focusError; }
    Q_INVOKABLE void refreshFocus();
    // mode: dnd|work|personal|sleep|<custom slug>; on=false clears.
    Q_INVOKABLE void setFocusActive(const QString& mode, bool on);
    Q_INVOKABLE bool addFocusMode(const QString& name);
    Q_INVOKABLE void removeFocusMode(const QString& mode);
    // key whitelist: scheduleEnabled,scheduleStart,scheduleEnd,
    // scheduleDays,timeSensitive,hideBadges,dimLockScreen,shareStatus
    Q_INVOKABLE QVariant focusOption(const QString& mode, const QString& key,
                                     const QVariant& fallback) const;
    Q_INVOKABLE void setFocusOption(const QString& mode, const QString& key,
                                    const QVariant& value);
    Q_INVOKABLE QStringList focusAllowedApps(const QString& mode) const;
    Q_INVOKABLE void setFocusAllowedApps(const QString& mode,
                                         const QStringList& apps);
    bool privacyBusy() const { return m_privacyBusy; }
    QString privacyError() const { return m_privacyError; }
    QVariantList privacyPermissions() const { return m_privacyPerms; }
    QVariantMap privacyMasters() const;
    // {table, object} for a portal-mediated capability title,
    // empty list when the portal store does not mediate it.
    Q_INVOKABLE QStringList privacyTableFor(const QString& title) const;
    Q_INVOKABLE void refreshPrivacy();
    // Master switch for one capability (title as shown in the
    // Privacy pane). Mediated: OFF snapshots every per-app choice
    // to the shared store, then writes "no" into the portal ledger
    // for each recorded app; ON restores the snapshot verbatim.
    // Non-mediated: records the choice only (no ledger exists).
    Q_INVOKABLE void setPrivacyMaster(const QString& title, bool on);
    // label: Allow|Ask|Deny -> flatpak yes|unset(removed)|no, re-read.
    // While the capability master is OFF the choice is saved to the
    // snapshot instead and the ledger entry is forced to "no", so
    // no Settings write path can re-allow a blocked capability.
    Q_INVOKABLE void setPrivacyPermission(const QString& table,
        const QString& object, const QString& app, const QString& label);
    Q_INVOKABLE void removePrivacyPermission(const QString& table,
        const QString& object, const QString& app);
    QVariantList kscreenOutputs() const { return m_kscreen; }
    Q_INVOKABLE void refreshKScreen();
    // verb: mode|scale|rotation|enable|disable|primary|hdr|mirror
    // value: mode id / scale / normal|left|right|inverted / on|off /
    //        "" / on|off / target output name ("" = unmirror)
    Q_INVOKABLE void setKScreen(const QString& output, const QString& verb,
                                const QString& value);
    // --- Connect/System extras -------------------------------------
    QString knownWifiPasswordStatus() const { return m_knownWifiPwStatus; }
    // nmcli -s reads the saved secret (NetworkManager/polkit may
    // ask); it goes straight to the clipboard and is confirmed by
    // reading the clipboard back. The secret itself is never put
    // in a property, log or error — only the status line is.
    Q_INVOKABLE void copyKnownWifiPassword(const QString& uuid,
                                           const QString& name);
    QString sharedFolders() const { return m_sharedFolders; }
    bool hotspotPowerSaving() const { return m_hotspotPowerSaving; }
    bool hotspotPowerSavingKnown() const { return m_hotspotPowerSavingKnown; }
    bool vpnKillSwitch() const { return m_vpnKillSwitch; }
    bool vpnKillSwitchKnown() const { return m_vpnKillSwitchKnown; }
    // Samba share list (testparm) + hotspot idle-off timer +
    // kill-switch unit state. Unknowns stay unknown, no banner.
    Q_INVOKABLE void refreshSharingExtras();
    // User timer (5 min) that downs the Hotspot profile when its
    // neighbour table is empty; is-enabled re-read confirms.
    Q_INVOKABLE void setHotspotPowerSaving(bool on);
    // nftables inet vision_killswitch output chain: loopback,
    // DHCP and the VPN server endpoints (read from the saved
    // profiles, resolved at enable time) may leave on physical
    // interfaces; everything else must use a tunnel interface
    // (tun*/wg*/ppp*/tailscale*) or is dropped. Installed as a
    // boot unit + rules file with one pkexec; the unit state is
    // the re-read. No endpoint found = honest refusal, because
    // enabling would lock the VPN itself out.
    Q_INVOKABLE void setVpnKillSwitch(bool on);
    QString askToJoinNetworks() const { return m_askToJoin; }
    // User timer (5 min): when Wi-Fi is on but not joined, scan
    // for networks with no saved profile. Notify posts one
    // notification per changed set of unknown SSIDs; Ask adds a
    // Join action for the strongest open unknown network (or
    // opens Wi-Fi settings for a secured one). Off disables the
    // timer. Mode settles on is-enabled + the unit-file marker.
    Q_INVOKABLE void setAskToJoinNetworks(const QString& mode);
    QString askToJoinHotspots() const { return m_askHotspots; }
    // User timer (5 min), only while Wi-Fi is on and not joined:
    // unknown networks whose SSID looks like a personal hotspot
    // (phones do not broadcast a hotspot flag, so this is a name
    // match and the pane says so). Ask notifies with a Join
    // action for open ones / Wi-Fi settings for secured ones;
    // Automatic joins open ones without asking and notifies for
    // secured ones (their password cannot be invented). Never
    // disables the timer.
    Q_INVOKABLE void setAskToJoinHotspots(const QString& mode);
    bool vpnOverMetered() const { return m_vpnMetered; }
    bool vpnOverMeteredKnown() const { return m_vpnMeteredKnown; }
    // Off installs a 1-minute user timer that downs every active
    // VPN/WireGuard profile while an underlying connection is
    // metered (connection.metered=yes or the device reports
    // metered). On disables the timer. No reconnect is promised.
    Q_INVOKABLE void setVpnOverMetered(bool allow);
    bool bluetoothInternetSharing() const { return m_btShare; }
    bool bluetoothInternetSharingKnown() const {
        return m_btShareKnown; }
    // NetworkManager Bluetooth NAP hotspot profile ("Vision
    // Bluetooth Sharing", btnap0, ipv4/ipv6 method shared — the
    // documented nmcli-examples recipe; shared addressing needs
    // dnsmasq and NetworkManager's error surfaces if it is
    // absent). On creates (once) and activates it, off downs it;
    // the active-profile list is the re-read.
    Q_INVOKABLE void setBluetoothInternetSharing(bool on);
    bool btAudioAutoSwitch() const { return m_btAutoSwitch; }
    bool btAudioAutoSwitchKnown() const {
        return m_btAutoSwitchKnown; }
    // module-switch-on-connect in the audio server: newly
    // connected devices (Bluetooth included) become the output.
    // On loads it now and enables a login service that loads it
    // (idempotently); off unloads it and disables the service.
    // pactl's module list is the re-read; a server without the
    // module errors honestly.
    Q_INVOKABLE void setBtAudioAutoSwitch(bool on);
    bool videoStreamingOnBattery() const { return m_videoBattery; }
    bool videoStreamingOnBatteryKnown() const {
        return m_videoBatteryKnown; }
    // User timer (2 min): on battery it switches the power
    // profile to power-saver (lower CPU/GPU clocks for video
    // decode/display), remembering the previous profile; on AC
    // it restores that profile if power-saver is still active.
    // It does not change streaming quality inside apps, and the
    // pane says so. No powerprofilesctl = honest install error.
    Q_INVOKABLE void setVideoStreamingOnBattery(bool on);
    bool restartAfterPowerFailure() const { return m_fwAc; }
    bool restartAfterPowerFailureKnown() const {
        return m_fwAcKnown; }
    bool startUpOnLidOpen() const { return m_fwLid; }
    bool startUpOnLidOpenKnown() const { return m_fwLidKnown; }
    // Firmware settings via /sys/class/firmware-attributes
    // (Wake-on-AC / AC-recovery and Flip-to-Boot style names,
    // matched on the attribute and display names). Writing
    // current_value needs one pkexec; the re-read confirms, and
    // firmware that exposes no such setting is an honest error
    // naming firmware setup as the only place, never a fake on.
    Q_INVOKABLE void setRestartAfterPowerFailure(bool on);
    Q_INVOKABLE void setStartUpOnLidOpen(bool on);
    bool vpnDisconnectOnSwitch() const { return m_vpnDiscSwitch; }
    bool vpnDisconnectOnSwitchKnown() const {
        return m_vpnDiscSwitchKnown; }
    // User service watching logind's Session Lock signal (user
    // switching locks the session): on Lock it downs every
    // active VPN/WireGuard profile via nmcli. is-enabled
    // re-read confirms; no reconnect is promised on unlock.
    Q_INVOKABLE void setVpnDisconnectOnSwitch(bool on);
    bool screenSharing() const { return m_screenSharing; }
    bool screenSharingKnown() const { return m_screenSharingKnown; }
    // Generated wayvnc password (batch621), read back from the
    // owner-only config so the Sharing row can show it like the
    // hotspot password; empty until Screen Sharing first runs
    // on the wayvnc fallback.
    QString screenSharingPassword() const {
        return m_screenSharingPassword; }
    // gnome-remote-desktop user service when installed, else a
    // Vision user unit running wayvnc when that binary exists;
    // neither present = honest install error, never a fake on.
    // batch1090: the toggle covers BOTH servers -- a leftover
    // fallback reads ON and OFF disables both (screensharing.h).
    Q_INVOKABLE void setScreenSharing(bool on);
    bool remoteManagement() const { return m_remoteMgmt; }
    bool remoteManagementKnown() const { return m_remoteMgmtKnown; }
    // Cockpit web console socket (cockpit.socket) via one
    // pkexec systemctl enable/disable --now; absent package =
    // honest install error. (Remote login/SSH is its own row.)
    Q_INVOKABLE void setRemoteManagement(bool on);
    // Optimised charging = charge_control_end_threshold capped
    // at 80 (on) / restored to 100 (off), written now and
    // persisted across reboots with a udev rule, one pkexec;
    // sysfs re-read confirms. No threshold file = honest error.
    // No routine learning is claimed.
    Q_INVOKABLE void setOptimisedCharging(bool on);
    bool diskSleep() const { return m_diskSleep; }
    bool diskSleepKnown() const { return m_diskSleepKnown; }
    // Rotational disks: device/power/control auto (on) / on (off)
    // + autosuspend delay, one pkexec; sysfs re-read confirms.
    // No rotational disk = honest error, never a fake toggle.
    Q_INVOKABLE void setDiskSleep(bool on);
    QString wakeSchedule() const { return m_wakeSchedule; }
    bool wakeScheduleOn() const { return m_wakeOn; }
    QString wakeScheduleDays() const { return m_wakeDays; }
    QString wakeScheduleTime() const { return m_wakeTime; }
    QString powerScheduleAction() const { return m_powerAction; }
    QString powerScheduleTime() const { return m_powerTime; }
    Q_INVOKABLE void refreshEnergySchedule();
    // Days/time are the pane labels; stored as the schedule spec,
    // and when the wake toggle is on the RTC alarm is re-armed to
    // the next matching day/time (one-shot hardware alarm).
    Q_INVOKABLE void setWakeScheduleDays(const QString& label);
    Q_INVOKABLE void setWakeScheduleTime(const QString& label);
    // pkexec rtcwake -m no -t <epoch> (or clears wakealarm);
    // /sys/class/rtc/rtc0/wakealarm re-read confirms.
    Q_INVOKABLE void setWakeSchedule(bool on);
    // action: Off|Sleep|Restart|Shut Down at a daily time, via a
    // systemd user timer calling systemctl suspend/reboot/poweroff
    // (logind/polkit may refuse at fire time; the journal says so).
    Q_INVOKABLE void setPowerScheduleAction(const QString& label);
    Q_INVOKABLE void setPowerScheduleTime(const QString& label);
    QVariantList firewallAppRules() const { return m_fwAppRules; }
    Q_INVOKABLE void refreshFirewallApps();
    // firewalld default zone: --add-port/--remove-port runtime +
    // permanent (polkit may ask); the port list re-read confirms.
    // The rule is per listening port, labelled with the app ss
    // reports for it — Linux has no per-app incoming ACL here.
    Q_INVOKABLE void setFirewallAppAllowed(int port,
                                           const QString& proto,
                                           bool on);
    bool backgroundUpdates() const { return m_bgUpdates; }
    bool backgroundUpdatesKnown() const { return m_bgUpdatesKnown; }
    QVariantMap adminChecks() const { return m_adminChecks; }
    QString usbAccessories() const { return m_usbAccessories; }
    Q_INVOKABLE void refreshSecurityExtras();
    // System timer (weekly): snapper snapshot, then pacman -Syu
    // --noconfirm. Arch has no security-only channel, so this is
    // a full update — the pane detail says so. One pkexec installs
    // or removes the units; is-enabled re-read confirms.
    Q_INVOKABLE void setBackgroundUpdates(bool on);
    // key: prefs|updates. Polkit rules requiring AUTH_ADMIN_KEEP
    // for system-preference actions / pkexec pacman; off removes
    // the rule and restores the system default (which may still
    // ask). Re-read of the rules file confirms.
    Q_INVOKABLE void setAdminCheck(const QString& key, bool on);
    // label: Allow|Deny -> usb*/authorized_default 1|0 (new USB
    // devices only; already-connected devices are untouched).
    // Deny also installs 99-vision-usb-accessories.rules so it
    // survives a restart (sysfs resets to 1 at boot); Allow
    // removes it. Settle verifies rule + live value.
    Q_INVOKABLE void setUsbAccessories(const QString& label);
    QString usersStatus() const { return m_usersStatus; }
    // One pkexec: useradd -m -c <full name> <account>, then
    // chpasswd from a 0600 temp file (deleted either way).
    // Confirmed by the account appearing in the getent re-read.
    Q_INVOKABLE void addUser(const QString& fullName,
                             const QString& account,
                             const QString& password);
    // One pkexec chpasswd for the signed-in user (administrator
    // approval replaces the current-password check; the sheet
    // says so). chpasswd exit + getent re-read confirm.
    Q_INVOKABLE void changePassword(const QString& password);
    bool guestUser() const { return m_guestUser; }
    bool guestUserKnown() const { return m_guestKnown; }
    // One pkexec: useradd -m -c 'Vision Guest' guest +
    // passwd -d guest (empty password; Arch PAM nullok lets
    // it sign in), or userdel -r guest. A pre-existing guest
    // account without our GECOS is refused, never adopted or
    // deleted. getent re-read confirms.
    Q_INVOKABLE void setGuestUser(bool on);
    QString hotspotShareFrom() const { return m_hotspotShareFrom; }
    // label: Ethernet|Wi-Fi. Writes ipv4/ipv6.route-metric 50 on
    // every saved profile of that type and 600 on the other type
    // (Hotspot excluded), so NetworkManager's shared hotspot
    // NATs via the chosen uplink and it is the preferred default
    // route. No saved profile of the chosen type = honest error.
    // Settles on the route-metric re-read in readNetwork.
    Q_INVOKABLE void setHotspotShareFrom(const QString& label);
    QString energyByApp() const { return m_energyByApp; }
    bool guestSharedFolders() const { return m_guestFolders; }
    bool guestSharedFoldersKnown() const {
        return m_guestFoldersKnown; }
    // One pkexec: installs/removes /etc/samba/vision-guest.conf
    // (map to guest = Bad User, guest ok, usershare allow
    // guests) plus its include line in smb.conf, then reloads
    // smb when it runs. No smb.conf/testparm = honest error
    // before any password prompt. testparm re-read confirms.
    Q_INVOKABLE void setGuestSharedFolders(bool on);
    QVariantMap downtimeSettings() const { return m_downtime; }
    // Downtime = glass-downtime user timer: at the start time it
    // notifies and, when block is on, locks the session
    // (loginctl lock-session; the password still unlocks — there
    // is no Screen Time passcode backend and the pane says so).
    // A second timer notifies at the end time. Days/from/to/block
    // live in the unit-file marker, so edits while off persist
    // disabled; every write settles on is-enabled + marker.
    Q_INVOKABLE void setDowntime(bool on);
    Q_INVOKABLE void setDowntimeDays(const QString& label);
    Q_INVOKABLE void setDowntimeFrom(const QString& label);
    Q_INVOKABLE void setDowntimeTo(const QString& label);
    Q_INVOKABLE void setDowntimeBlock(bool on);
    QVariantMap restrictions() const { return m_restrictions; }
    // Restrictions = 48-vision-restrictions.rules polkit rule:
    // while on, a disallowed account change denies
    // org.freedesktop.accounts.user-administration and a
    // disallowed passcode change denies
    // org.freedesktop.accounts.change-own-password (terminal
    // passwd bypasses polkit; the pane says so). One pkexec per
    // change; the rules-file markers are the re-read.
    Q_INVOKABLE void setRestrictions(bool on);
    // key: account|passcode
    Q_INVOKABLE void setRestrictionAllow(const QString& key,
                                         bool allow);
    QString diskPasswordRequired() const;
    bool signedAutoAllow() const { return m_signedAutoAllow; }
    bool signedAutoAllowKnown() const { return m_signedAutoAllowKnown; }
    // System timer (2 min) + /etc/vision/signed-auto-allow.sh:
    // listening sockets whose executable is owned by a pacman
    // package ("signed" = distro-packaged, the pane says so)
    // get their port opened in firewalld (runtime+permanent);
    // ports this watcher opened are closed again when the
    // listener goes away. One pkexec installs/removes it;
    // is-enabled re-read confirms. No firewalld/pacman/ss =
    // honest error before any prompt.
    Q_INVOKABLE void setSignedAutoAllow(bool on);
    bool trackerBlock() const { return m_trackerBlock; }
    bool trackerBlockKnown() const { return m_trackerBlockKnown; }
    // Marker block in /etc/hosts mapping a curated list of
    // tracker/ad domains to 0.0.0.0 (one pkexec; hosts re-read
    // confirms). It blocks those domains system-wide; it does
    // not hide the IP address — no relay exists, pane says so.
    Q_INVOKABLE void setTrackerBlock(bool on);
    // Derived from the active profile's manual DNS, both
    // families (batch1065): family resolvers + auto DNS
    // ignored on IPv4 AND IPv6 = "Limit adult websites",
    // no manual DNS = "Unrestricted", anything else
    // (incl. a legacy IPv4-only family profile) =
    // "Custom DNS".
    QString webContentFilter() const;
    // label: Unrestricted|Limit adult websites|Allowed
    // websites only. Limit writes the family resolvers as the
    // active profile's manual DNS (reapply + re-read confirm);
    // Unrestricted clears them only when they are the family
    // resolvers (a custom manual DNS is never silently wiped);
    // Allowed-only needs an allowlist proxy and errors honestly.
    Q_INVOKABLE void setWebContentFilter(const QString& label);
    bool screenTimePasscodeSet() const { return m_stPasscodeSet; }
    bool screenTimeLocked() const { return m_stLocked; }
    bool screenTimeUnlocked() const { return m_stUnlocked; }
    QString screenTimeStatus() const { return m_stStatus; }
    // Salted SHA-256 in a 0600 file under the config dir; the
    // code itself is never stored. current must match when a
    // passcode is already set. Empty newCode removes it (and
    // the lock). Returns false + wiredError on any refusal.
    Q_INVOKABLE bool setScreenTimePasscode(const QString& current,
                                           const QString& newCode);
    // Correct code unlocks Screen Time changes for this
    // Settings session only; wrong code changes nothing.
    Q_INVOKABLE bool verifyScreenTimePasscode(const QString& code);
    // Locking needs a passcode; unlocking the toggle needs the
    // session unlocked first. While locked and not unlocked,
    // downtime/restrictions/web-content writes are refused.
    Q_INVOKABLE void setScreenTimeLocked(bool on);
    QString luksRecovery() const { return m_luksRecovery; }
    QString appSource() const { return m_appSource; }
    // label: Store & known developers|Store only|Anywhere ->
    // pacman.conf [options] SigLevel Required DatabaseOptional |
    // Required TrustedOnly | Never (one pkexec; the SigLevel
    // re-read confirms). A per-repository SigLevel overrides
    // [options] in pacman, so appSource() qualifies the label
    // with any weaker repository as exempt (today the unsigned
    // [visionos] Optional) instead of claiming "Store only"
    // for packages pacman does not signature-check; the
    // [visionos] line itself is not flipped before signed
    // Vision packages exist. This gates package signatures
    // only; it does not gate running downloaded apps — the
    // pane says so.
    Q_INVOKABLE void setAppSource(const QString& label);
    bool lockdown() const { return m_lockdown; }
    bool lockdownKnown() const { return m_lockdownKnown; }
    // Composite: on = new USB accessories held unauthorised
    // (authorized_default=0) + stealth (IPv4+IPv6 echo-ignore
    // =1, persisted) in one pkexec, plus Bluetooth
    // discoverable off.
    // (authorized_default=0, kept across restarts by the same
    // udev rule as accessories Deny) + stealth
    // (icmp_echo_ignore_all=1, persisted) in one pkexec, plus
    // Bluetooth discoverable off.
    // Off restores USB Allow + ping replies; discoverable stays
    // off. State is derived from the two halves on every read,
    // so changing either half alone turns lockdown off here too.
    Q_INVOKABLE void setLockdown(bool on);
    QString storeContent() const { return m_storeContent; }
    // label: All|None|Age-appropriate. None installs a polkit
    // rule denying Flatpak app/runtime installs (terminal pacman
    // is not gated; the pane says so). Age-appropriate has no
    // age-rating enforcement in Flatpak/pacman here and is
    // refused honestly. Rules-file marker is the re-read.
    Q_INVOKABLE void setStoreContent(const QString& label);
    QVariantMap appLimit() const { return m_appLimit; }
    // Daily total active-time limit (no per-app foreground meter
    // exists; the pane says so): glass-app-limit user timer
    // counts one minute per tick while loginctl IdleHint is not
    // yes, notifies at the limit and, with block on, locks the
    // session (and again within a minute of unlocking, until
    // midnight). label: Off|2 hours|4 hours|6 hours|8 hours.
    Q_INVOKABLE void setAppLimit(const QString& label);
    Q_INVOKABLE void setAppLimitBlock(bool on);
    QString loginAccessibility() const { return m_loginAccessibility; }
    QString deviceProfiles() const { return m_deviceProfiles; }
    QString enrolmentStatus() const { return m_enrolmentStatus; }
    QString btPairingAgent() const { return m_btPairingAgent; }
    QString vpnAppsStatus() const { return m_vpnAppsStatus; }
    QVariantMap privacySystemServices() const {
        return m_privacyServices; }
    QStringList cpuGovernorOptions() const {
        return m_governorOptions; }
    QString bluetoothAlias() const { return m_btAlias; }
    bool askToBuy() const { return m_askToBuy; }
    bool askToBuyKnown() const { return m_askToBuyKnown; }
    bool crashReports() const { return m_crashReports; }
    bool crashReportsKnown() const { return m_crashReportsKnown; }
    QString journalStorage() const { return m_journalStorage; }
    // Logind lid/power-key policy (98-vision-energy.conf drop-in,
    // HUP reload, config re-read); key: lid|powerKey, label:
    // Sleep|Hibernate|Lock|Do nothing|Shut down.
    Q_INVOKABLE void setSleepPolicy(const QString& key,
                                    const QString& label);
    // scaling_governor on every CPU (pkexec) + /etc/default/
    // cpupower governor= for boot; sysfs re-read settles it.
    Q_INVOKABLE void setCpuGovernor(const QString& label);
    // BlueZ Device1/Adapter1 Alias via busctl, info/show re-read.
    Q_INVOKABLE void renameBluetoothDevice(const QString& address,
                                           const QString& name);
    Q_INVOKABLE void setBluetoothAlias(const QString& name);
    // hostnamectl set-hostname via pkexec; gethostname re-read.
    Q_INVOKABLE void setHostName(const QString& name);
    Q_INVOKABLE void setAskToBuy(bool on);
    Q_INVOKABLE void setCrashReports(bool on);
    // journald Storage= drop-in (pkexec install + journald
    // restart in one approval); config re-read settles it.
    Q_INVOKABLE void setJournalStorage(const QString& label);
    QVariantMap commLimits() const { return m_commLimits; }
    // Master toggle + levels. duringScreenTime label:
    // Everyone|Contacts Only|Specific Contacts;
    // duringDowntime: Specific Contacts|Contacts Only|No One.
    // Contacts Only exempts Always Allowed communication apps,
    // Specific Contacts also exempts the specific-apps list,
    // No One exempts nothing. Turning the master toggle off
    // resumes every app the watcher froze before the timer is
    // disabled. Screen Time passcode lock gates these writes.
    Q_INVOKABLE void setCommLimits(bool on);
    Q_INVOKABLE void setCommLimitLevel(const QString& which,
                                       const QString& label);
    // Comma-separated process names (letters, digits, . _ + -);
    // anything else is refused, never written into the script.
    Q_INVOKABLE void setCommLimitApps(const QString& which,
                                      const QStringList& apps);
    QString btNoiseControl() const { return m_btNoise; }
    bool btNoiseKnown() const { return m_btNoiseKnown; }
    QString btMicChannel() const { return m_btMicChannel; }
    bool btPauseOnDisconnect() const { return m_btPause; }
    bool btPauseKnown() const { return m_btPauseKnown; }
    // label: Off|Noise cancelling (echo-cancel source).
    Q_INVOKABLE void setBtNoiseControl(const QString& label);
    // label: Automatic|Left|Right (remap-source channel).
    Q_INVOKABLE void setBtMicChannel(const QString& label);
    Q_INVOKABLE void setBtPauseOnDisconnect(bool on);
signals:
    void connectChanged();
    void focusChanged();
    void privacyChanged();
    void wifiChanged();
    void knownWifiChanged();
    void defaultsChanged();
    void loginChanged();
    void bluetoothChanged();
    void soundChanged();
    void displayChanged();
    void systemUpdateChanged();
    void powerChanged();
    void usersChanged();
    void printersChanged();
    void networkChanged();
    void wiredChanged();
private:
    struct CmdResult {
        bool ok = false; // exit 0, no timeout, tool present
        int exitCode = -1; // process exit code, -1 = never ran/timeout
        QString out, err;
        QString error;   // exact failure text, empty when ok
    };
    using CmdCallback = std::function<void(const CmdResult&)>;
    // Async, timeout-guarded, never through a shell (args stay args, so
    // SSIDs/device names cannot inject). missingHint names the package
    // to install when the tool is absent.
    // One pkexec prompt at a time across both backends:
    // GlassWallpaper::adminPromptInFlight() (Dec 23 freeze).
    void run(const QString& program, const QStringList& args, int timeoutMs,
             const QString& missingHint, CmdCallback cb,
             const QByteArray& stdinData = {});
    void listWifiNetworks();
    void listKnownWifi(std::function<void()> done = {});
    void readDefaultApps(std::function<void()> done);
    void refreshVolumes(bool fullStatus);
    void readBalance(std::function<void()> done);
    void readSpatial(std::function<void()> done);
    void readBluetoothWake(); // sync sysfs read into m_btWake*
    void readPowerProfile(std::function<void()> done);
    void readBattery(std::function<void()> done);
    void listPrinters(std::function<void()> done);
    void readNetwork(std::function<void()> done);
    void readWired(std::function<void()> done);
    // Wired user-unit switch (prevent-sleep / auto-empty-trash /
    // auto-update-check): daemon-reload + enable/disable --now,
    // then is-active must agree and readWired's is-enabled must
    // match -- exit codes alone read clean on for a unit that
    // died at once and clean off for one still running.
    void switchWiredUnitVerified(bool on, const QString& unit,
        bool SettingsBackend::*state, const QString& label,
        const QString& noun, const QString& onFail,
        const QString& offFail);
    void wiredFail(const QString& error);
    void nmModify(const QString& uuid, const QString& field,
                  const QString& value,
                  std::function<void(const QString&)> done);
    // Sequential nmModify over {uuid, field, value} jobs; done gets
    // every failure joined ("" when all landed) — a partial write is
    // reported, never silently half-applied.
    void nmModifyMany(const QVector<QStringList>& jobs,
                      std::function<void(const QString&)> done);
    void networkFail(const QString& error);
    void readFirewall(std::function<void()> done);
    // systemctl show LoadState/ActiveState for one unit (user=true
    // adds --user): done(known, active); known=false when the unit
    // does not exist or systemctl cannot answer.
    void readUnitState(const QString& unit, bool user,
                       std::function<void(bool, bool)> done);
    // One nmModify on the active profile + readNetwork settle check
    // against networkInfo[infoKey] == label. Shared by the
    // addressing pickers so their honesty rules cannot drift.
    // Shared VPN aggregate write: fresh profile list, nmModify per
    // profile/field, settle on the re-read aggregate.
    void vpnAggregateWrite(bool on, const QString& what,
        const std::function<QVector<QStringList>(const QString&)>&
            makeJobs,
        const std::function<bool()>& settled,
        const std::function<QString()>& report);
    // uuidKey names the networkInfo uuid to modify ("primaryUuid"
    // default, "wifiUuid" for joined-Wi-Fi-only fields).
    void setPrimaryProfileField(const QString& field,
                                const QString& value,
                                const QString& infoKey,
                                const QString& label,
                                const QString& what,
                                const QString& uuidKey = QString());
    // resolvectl <setting> <device> yes|no + re-read settle;
    // setting: dnssec|mdns|llmnr, infoKey likewise in networkInfo.
    void setResolvedToggle(const QString& setting, bool on,
                           const QString& what);
    // cupsctl <onFlag|offFlag> + readNetwork settle against the
    // given known/value members (printer sharing, remote admin).
    void setCupsToggle(const QString& onFlag,
                       const QString& offFlag, bool on,
                       const QString& what,
                       bool SettingsBackend::*known,
                       bool SettingsBackend::*value);
    void applyVolume(bool output, double v);

    bool m_wifiBusy = false, m_wifiStateKnown = false, m_wifiEnabled = false;
    QString m_wifiError;
    QVariantList m_wifiNetworks;

    bool m_knownWifiBusy = false;
    QString m_knownWifiError;
    QVariantList m_knownWifi;
    QString m_knownWifiOrder;
    bool m_defaultsBusy = false;
    QString m_defaultsError;
    QString m_defaultBrowserId, m_defaultBrowserName;
    QString m_defaultMailId, m_defaultMailName;
    QString m_defaultFileManagerId, m_defaultFileManagerName;
    QVariantList m_browserApps, m_mailApps, m_fileManagerApps;
    QString m_defaultCalendarId, m_defaultCalendarName;
    QString m_defaultMusicId, m_defaultMusicName;
    QString m_defaultPhotosId, m_defaultPhotosName;
    QString m_defaultTerminalId, m_defaultTerminalName;
    QVariantList m_calendarApps, m_musicApps, m_photosApps, m_terminalApps;
    QString m_loginError;
    QVariantList m_loginItems, m_loginApps;

    bool m_btBusy = false, m_btPowerKnown = false, m_btPowered = false, m_btDiscoverable = false;
    QString m_btController, m_btError, m_btAddress;
    QVariantList m_btDevices;
    int m_btDiscTimeout = -1;
    QVariantMap m_btDetails;
    QString m_btAudioProfile;
    bool m_btWakeKnown = false, m_btWake = false;

    bool m_soundBusy = false;
    QString m_soundError;
    double m_outputVolume = -1, m_inputVolume = -1;
    bool m_outputMuted = false, m_inputMuted = false;
    QVariantList m_sinks, m_sources;
    double m_pendingOutputVolume = -1, m_pendingInputVolume = -1;
    double m_outputBalance = -1;
    QString m_balanceError;
    bool m_spatialKnown = false, m_spatial = false;
    QString m_spatialModule, m_prevSink;
    QString m_inputLevel = QStringLiteral("Not sampled yet");
    bool m_inputSampling = false;

    bool m_displayBusy = false;
    QString m_displayError;
    QVariantList m_backlights, m_screens;
    bool m_sysBusy = false, m_sysChecked = false;
    bool m_sysChecking = false, m_sysCheckFailed = false;
    QString m_sysStatus;
    QVariantList m_sysUpdates;
    bool m_powerBusy = false;
    QString m_powerError, m_powerProfile;
    QStringList m_powerProfiles;
    QVariantMap m_battery, m_sleep;
    QString m_batteryHistory;
    bool m_usersBusy = false;
    QString m_usersError;
    QVariantList m_users;
    QVariantMap m_currentUser;
    bool m_printersBusy = false;
    QString m_printersError, m_defaultPrinter;
    QVariantList m_printers;
    bool m_networkBusy = false;
    QString m_networkError;
    QVariantMap m_networkInfo;
    bool m_airplane = false, m_airplaneKnown = false;
    QVariantList m_vpns;
    bool m_hotspotActive = false, m_hotspotProfile = false;
    QString m_hotspotSsid, m_hotspotPassword;
    QString m_hotspotBand = QStringLiteral("Automatic");
    QString m_hotspotUuid, m_wifiDevice;
    bool m_sshActive = false, m_sshKnown = false;
    // batch1080: both sshd dimensions (running now, enabled
    // at boot); m_sshActive is their OR for the toggle.
    bool m_sshRunning = false, m_sshBootEnabled = false;
    bool m_wifiAutoJoinAll = false, m_wifiAutoJoinKnown = false;
    int m_wifiAutoJoinCount = 0, m_wifiAutoJoinTotal = 0;
    QString m_serviceOrder;
    bool m_vpnAutoJoinAll = false, m_vpnAutoJoinKnown = false;
    int m_vpnAutoJoinCount = 0, m_vpnAutoJoinTotal = 0;
    bool m_vpnAllTraffic = false, m_vpnAllTrafficKnown = false;
    int m_vpnAllTrafficCount = 0;
    bool m_printerSharing = false, m_printerSharingKnown = false;
    bool m_cupsRemoteAdmin = false, m_cupsRemoteAdminKnown = false;
    bool m_cupsRemoteAny = false, m_cupsRemoteAnyKnown = false;
    bool m_cupsDebugLogging = false, m_cupsDebugLoggingKnown = false;
    bool m_cupsUserCancelAny = false, m_cupsUserCancelAnyKnown = false;
    bool m_bluetoothSharing = false, m_bluetoothSharingKnown = false;
    // batch1085: both obex dimensions (running now, enabled
    // at sign-in); m_bluetoothSharing is their OR.
    bool m_bluetoothSharingRunning = false;
    bool m_bluetoothSharingBootEnabled = false;
    bool m_fileSharing = false, m_fileSharingKnown = false;
    bool m_mediaSharing = false, m_mediaSharingKnown = false;
    QString m_hotspotClients = QStringLiteral("Hotspot is off");
    QVariantMap m_wifiAdminChecks{
        {QStringLiteral("known"), false},
        {QStringLiteral("create"), false},
        {QStringLiteral("change"), false},
        {QStringLiteral("toggle"), false}};
    bool m_wiredBusy = false;
    QString m_wiredError, m_timeSource, m_tzName, m_paperSize;
    QString m_exportStatus, m_capsAction = QStringLiteral("Caps Lock");
    bool m_historySuppress = false; // undo writes are not re-recorded
    // One cached QSettings for the Settings-local store, re-synced
    // only when the file stamp moves (ShellPrefs recipe): a fresh
    // QSettings per prefGet re-parsed the whole store and prefSet
    // paid parse+write+sync twice (own sync + history sync) --
    // the Settings select freeze on the VM (bench Dec 20: fresh
    // 27.6 ms/read, 124 ms/unchanged write under load vs cached
    // 0.25 ms/read, unchanged write skipped entirely).
    mutable class QSettings* m_localSettings = nullptr;
    mutable QString m_localFile;
    mutable qint64 m_localStamp = -1;
    QSettings& localSettings() const;
    void noteLocalWritten() const;
    void recordSettingChange(const QString& store, const QString& key,
                             const QVariant& from, bool fromValid,
                             const QVariant& to,
                             bool syncAfter = true);
    QString m_nightSchedule = QStringLiteral("Off");
    bool m_ntp = false, m_ntpKnown = false;
    bool m_mono = false, m_monoKnown = false;
    double m_chargeLimit = 0.8;
    bool m_chargeKnown = false;
    bool m_preventSleep = false, m_autoTrash = false, m_autoUpdate = false;
    bool m_updateDownload = false, m_updateInstallSystem = false;
    bool m_updateInstallApps = false;
    bool m_updateSecurityResponses = false;
    QString m_betaUpdates = QStringLiteral("Off");
    QString m_updateHistory = QStringLiteral("Not read yet");
    QString m_autoUpdateStatus;
    bool m_autoUpdateFailed = false;
    double m_keyRate = 0.48, m_keyDelay = 0.5;
    bool m_tpTap = false, m_tpNatural = false, m_mouseNatural = false;
    double m_tpSpeed = 0.5, m_mouseSpeed = 0.5, m_mouseScroll = 0.29;
    double m_dblClick = 0.75;
    bool m_precision = true, m_nightUntil = false;
    double m_nightTemp = 0.5, m_pointerSize = 0.17;
    QString m_screenSaverIdle = QStringLiteral("Never");
    QString m_displayOffBattery = QStringLiteral("Never");
    QString m_displayOffAc = QStringLiteral("Never");
    QString m_requirePassword = QStringLiteral("Immediately");
    bool m_dimOnBattery = false;
    QString m_autoLogin = QStringLiteral("Off");
    QString m_idleLogout = QStringLiteral("Never");
    QString m_focusError;
    bool m_privacyBusy = false;
    bool m_privacyHealing = false; // one self-heal pass per refresh
    QString m_privacyError;
    QVariantList m_privacyPerms;
    QVariantList m_kscreen;
    bool m_firewallEnabled = false, m_firewallKnown = false;
    bool m_firewallBusy = false;
    QString m_firewallTool, m_firewallStatus, m_firewallError;
    QString m_proxyError, m_helpError;
    bool m_stealthKnown = false, m_stealth = false;
    bool m_blockAllKnown = false, m_blockAll = false;
    QString m_firewallZone; // firewalld default zone, when read
    QString m_knownWifiPwStatus;
    QString m_sharedFolders = QStringLiteral("Not read yet");
    bool m_hotspotPowerSaving = false, m_hotspotPowerSavingKnown = false;
    bool m_vpnKillSwitch = false, m_vpnKillSwitchKnown = false;
    QString m_askToJoin; // "" unknown, else Notify/Ask/Off
    QString m_askHotspots; // "" unknown, else Never/Ask/Automatic
    bool m_vpnMetered = true, m_vpnMeteredKnown = false;
    bool m_btShare = false, m_btShareKnown = false;
    bool m_btAutoSwitch = false, m_btAutoSwitchKnown = false;
    bool m_videoBattery = false, m_videoBatteryKnown = false;
    bool m_fwAc = false, m_fwAcKnown = false;
    bool m_fwLid = false, m_fwLidKnown = false;
    bool m_vpnDiscSwitch = false, m_vpnDiscSwitchKnown = false;
    bool m_screenSharing = false, m_screenSharingKnown = false;
    QString m_screenSharingPassword;
    // batch1090: per-server on-state behind the one toggle
    // (gnome-remote-desktop / wayvnc fallback), for settle.
    bool m_screenSharingGnomeOn = false;
    bool m_screenSharingFallbackOn = false;
    bool m_remoteMgmt = false, m_remoteMgmtKnown = false;
    bool m_diskSleep = false, m_diskSleepKnown = false;
    QString m_wakeSchedule = QStringLiteral("Not read yet");
    bool m_wakeOn = false;
    QString m_wakeDays = QStringLiteral("Weekdays");
    QString m_wakeTime = QStringLiteral("07:00");
    QString m_powerAction = QStringLiteral("Off");
    QString m_powerTime = QStringLiteral("23:00");
    QVariantList m_fwAppRules;
    bool m_bgUpdates = false, m_bgUpdatesKnown = false;
    QVariantMap m_adminChecks{
        {QStringLiteral("known"), false},
        {QStringLiteral("prefs"), false},
        {QStringLiteral("updates"), false}};
    QString m_usbAccessories = QStringLiteral("Unknown");
    QString m_usersStatus;
    bool m_guestUser = false, m_guestKnown = false;
    QString m_hotspotShareFrom;
    QString m_energyByApp = QStringLiteral("Not read yet");
    bool m_guestFolders = false, m_guestFoldersKnown = false;
    QVariantMap m_downtime{
        {QStringLiteral("known"), false},
        {QStringLiteral("on"), false},
        {QStringLiteral("days"), QStringLiteral("Every day")},
        {QStringLiteral("from"), QStringLiteral("22:00")},
        {QStringLiteral("to"), QStringLiteral("07:00")},
        {QStringLiteral("block"), true}};
    QVariantMap m_restrictions{
        {QStringLiteral("known"), false},
        {QStringLiteral("on"), false},
        {QStringLiteral("allowAccount"), true},
        {QStringLiteral("allowPasscode"), true}};
    // Latest spec queued while a downtime/restrictions write is
    // in flight, applied on settle instead of being dropped.
    bool m_downtimePending = false, m_downtimePendingOn = false;
    QVariantMap m_downtimePendingSpec;
    QVariantMap m_restrictionsPending;
    QString m_restrictionsPendingWhat;
    void readSharingExtras(std::function<void()> done);
    void readFirmwarePower(); // sync firmware-attributes scan
    void setFirmwarePower(bool lid, bool on);
    // systemctl is-enabled: done(known, on); a missing unit is
    // known-off, systemctl missing is unknown.
    void readUnitEnabled(const QString& unit, bool user,
                         std::function<void(bool, bool)> done);
    void readFirewallApps(std::function<void()> done);
    // After enable/disable --now exit 0, is-active must agree
    // (on = active only, off = inactive/failed only, anything
    // else = could-not-be-confirmed); done("") or the honest
    // did-not-stay-running / is-still-running error. The
    // persisted enable/disable choice is kept either way.
    void verifyUserUnitSwitch(
        const QString& unit, bool on, const QString& label,
        std::function<void(const QString&)> done);
    // Same is-active verification for a system unit (no
    // --user), after its pkexec install/remove (batch76).
    void verifySystemUnitSwitch(
        const QString& unit, bool on, const QString& label,
        std::function<void(const QString&)> done);
    void verifyUnitSwitch(
        const QString& unit, bool on, const QString& label,
        bool user, std::function<void(const QString&)> done);
    // A saved setting whose daemon was restarted/reloaded to
    // apply it (journald storage, logind idle/sleep policy):
    // is-active must still agree afterwards, else the config
    // reads clean while the running daemon never took it.
    // done("") or the honest did-not-stay-running /
    // could-not-be-confirmed error (batch78).
    void verifySystemUnitRunning(
        const QString& unit, const QString& subject,
        std::function<void(const QString&)> done);
    // Write service+timer units, daemon-reload, enable/disable
    // --now the timer, verify is-active; done("") or the exact
    // systemctl / honest unconfirmed error.
    void setUserUnitTimer(const QString& timerUnit,
                          const QString& service,
                          const QString& timer, bool on,
                          std::function<void(const QString&)> done,
                          const QString& label = QString());
    // Same for one long-running user service unit.
    void setUserService(const QString& unit,
                        const QString& content, bool on,
                        std::function<void(const QString&)> done,
                        const QString& label = QString());
    void armWakeSchedule(); // pkexec rtcwake to next matching slot
    void readDiskSleepState(); // sync sysfs rotational-disk state
    void readSecurityExtras(std::function<void()> done);
    // Install/remove a system service+timer via one pkexec,
    // then verify system is-active; done("") or the exact /
    // honest unconfirmed error. Unit base has no suffix.
    void setSystemTimer(const QString& base,
                        const QString& service,
                        const QString& timer, bool on,
                        std::function<void(const QString&)> done,
                        const QString& label = QString());
    void readGuestUser(std::function<void()> done);
    void readEnergySchedule(); // sync sysfs + pref spec
    void applyPowerSchedule(const QString& action,
                            const QString& time);
    void readGuestSharedFolders(std::function<void()> done);
    void readDowntimeSpec(); // sync unit-file marker parse
    void readRestrictions(); // sync polkit rules marker parse
    void readEnergyByApp(); // sync /proc CPU-time aggregate
    // Rewrite both downtime timers from m_downtime + on, then
    // settle on the is-enabled/marker re-read.
    void applyDowntime(bool on);
    // Rewrite the restrictions rules file from m_restrictions
    // with one field changed, then settle on the marker re-read.
    void applyRestrictions(const QVariantMap& want,
                           const QString& what);
    bool m_signedAutoAllow = false, m_signedAutoAllowKnown = false;
    bool m_trackerBlock = false, m_trackerBlockKnown = false;
    bool m_stPasscodeSet = false, m_stLocked = false;
    bool m_stUnlocked = false; // session-only, never persisted
    QString m_stStatus;
    QString m_luksRecovery = QStringLiteral("Not read yet");
    void readTrackerBlock(); // sync /etc/hosts marker parse
    void readScreenTimeLock(); // sync passcode-file parse
    void readLuksRecovery(std::function<void()> done);
    // True (with wiredError set) when a Screen Time write must
    // be refused because settings are locked this session.
    bool screenTimeWriteRefused(const QString& what);
    // Pending-pass-2 sync reads (called from readSecurityExtras /
    // refreshBluetooth / readNetwork) + async service-state read.
    void readAppSource();
    void readStoreContent();
    void readAppLimitSpec(); // marker + usage state file
    void applyAppLimit();
    void readLoginAccessibility();
    void readDeviceProfiles();
    void readLockdownState(); // usb + stealth halves -> composite
    void readBtPairingAgent(); // /proc agent scan; Pairable in show
    void readPrivacySystemServices();
    QString m_appSource = QStringLiteral("Unknown");
    bool m_lockdown = false, m_lockdownKnown = false;
    int m_usbBusCount = 0;
    QString m_storeContent = QStringLiteral("Unknown");
    QVariantMap m_appLimit{
        {QStringLiteral("known"), false},
        {QStringLiteral("on"), false},
        {QStringLiteral("limit"), QStringLiteral("Off")},
        {QStringLiteral("block"), true},
        {QStringLiteral("usageToday"),
         QStringLiteral("Not counted yet today")}};
    QString m_loginAccessibility = QStringLiteral("Not read yet");
    QString m_deviceProfiles = QStringLiteral("Not read yet");
    QString m_enrolmentStatus = QStringLiteral("Not read yet");
    QString m_btPairingAgent = QStringLiteral("Not read yet");
    QString m_btPairable; // yes|no|"" unknown, from bluetoothctl show
    QString m_btAlias;
    QString m_governor;
    QStringList m_governorOptions;
    bool m_askToBuy = false, m_askToBuyKnown = false;
    bool m_crashReports = false, m_crashReportsKnown = false;
    QString m_journalStorage = QStringLiteral("Automatic");
    void readCpuGovernor(); // sync cpufreq sysfs read
    void readAskToBuy();    // sync polkit rules marker parse
    void readCrashReports(); // sync coredump drop-in parse
    void readJournalStorage(); // sync journald drop-in parse
    // busctl set-property Alias on each adapter until one
    // accepts; done("") or the last exact error.
    void setBluezAlias(const QString& suffix, const QString& iface,
                       const QString& name,
                       std::function<void(const QString&)> done);
    QString m_vpnAppsStatus = QStringLiteral("Not read yet");
    QVariantMap m_privacyServices;
    QVariantMap m_commLimits{
        {QStringLiteral("known"), false},
        {QStringLiteral("on"), false},
        {QStringLiteral("duringScreenTime"),
         QStringLiteral("Everyone")},
        {QStringLiteral("duringDowntime"),
         QStringLiteral("Specific Contacts")},
        {QStringLiteral("alwaysAllowed"), QStringList()},
        {QStringLiteral("specificApps"), QStringList()}};
    void readCommLimitsSpec(); // sync timer-marker parse
    void applyCommLimits(bool on);
    QString m_btNoise = QStringLiteral("Off");
    bool m_btNoiseKnown = false;
    QString m_btMicChannel = QStringLiteral("Automatic");
    bool m_btPause = false, m_btPauseKnown = false;
    QString m_prevSource; // default input before our modules
    QString m_btNoiseModule, m_btMicModule, m_btMicMaster;
    void readBtAudio(std::function<void()> done = {});
};
