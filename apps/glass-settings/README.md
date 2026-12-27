# glass-settings — Settings

Status: **real backends landed 2026-12-18, structural-lint verified
only this pass** (host Qt6 dev packages were rolled back by a VM
reboot, so `../../scripts/check-compile.sh` could not run — rerun it
before trusting this in the ISO). Previous skeleton was compile+smoke
verified 2026-12-17 (Qt 6.4.2). NOT in the ISO yet; joins
`packages.x86_64` only after the Arch/VM checklist.

System-Settings-like, macOS-first: grouped sidebar with profile
header (real signed-in user), quiet 13px grouped inset lists,
search-to-row (incl. Hinglish synonyms, "awaz" → Sound, from the B2
prototype). No Windows layout or naming. Original artwork only.

Real panes (async `QProcess`, never a shell, timeout-guarded; every
toggle/slider shows only state re-read from the backend after a
change, and failures surface the tool's exact stderr in the pane):

- **Appearance** — persisted `GlassPreferences` (dark, accent,
  Clear/Tinted glass alpha, Reduce Transparency/Motion), live repaint
  of this window. Accessibility sidebar entry shows this pane's
  accessibility section.
- **Wi-Fi** — `nmcli` (NetworkManager is in the ISO package list):
  radio on/off, rescan, network list (signal/security/connected,
  deduped by SSID), join with password (masked field), disconnect.
  The password goes to nmcli on stdin via `--ask`, never argv
  (world-readable in /proc/<pid>/cmdline), and stdin secrets are
  redacted from captured tool output before it reaches the pane.
- **Bluetooth** — `bluetoothctl` (bluez-utils in the ISO list):
  power, controller name, 10s scan, device list merged from
  all/paired/connected, connect/disconnect/pair/forget.
  `bluetoothctl` exits 0 on failure, so its "Failed to…" line is
  treated as the error, verbatim. Gap: no pairing agent UI, so
  confirmation-code pairing times out and says so.
- **Sound** — `wpctl` (WirePlumber in the ISO list): output/input
  volume (debounced + coalesced drags, confirmed by re-read), mute,
  default output/input device pickers parsed from `wpctl status`.
  No microphone = input unknown, labelled, not an error banner.
- **Display** — screens from `QScreen` (name, resolution, Hz, main),
  brightness per `/sys/class/backlight` device (1% floor so a write
  cannot black out the only screen). Writes go direct to sysfs when
  writable, else `brightnessctl` if installed, else the exact OS
  error plus the fix. **Gap: `brightnessctl` is not in
  `profile/packages.x86_64` yet** (packaging untouched this pass) and
  sysfs is usually root-writable only, so on the ISO as-is brightness
  will likely error exactly until brightnessctl is added or a logind
  `SetBrightness` backend lands. Resolution/arrangement needs the
  KWin output backend — labelled in the pane, not faked.
- **General** — read-only facts (`QSysInfo`: host, OS, kernel, arch,
  Qt; signed-in user, home). Language/date-time/updates labelled
  unwired.

Honest placeholders remaining: **Users** (accountsservice) and
**Privacy** (portal Permission Ledger) name their missing backend
instead of fake toggles. Permission Ledger, per-app page, Settings
history/Undo (B2 depth) land with the privacy backend. Live theme
propagation to running apps is a glass-ui TODO.

## Dec 18, 2026 — Settings team pass
Grouped sidebar (Personal/Connections/Devices/System) with original
icon chips, profile header, sidebar search with Hinglish + Devanagari
synonyms (awaz/aawaz/आवाज़ → Sound, roshni → Brightness, sheesha →
Liquid Glass, bhasha → Language), ranked results, Enter opens first
hit, Esc clears. Pane deep-link: `glass-settings --pane=Sound`
(or GLASS_SETTINGS_PANE, used for screenshot QA). Appearance gains
Light/Dark segmented control + Clear/Tinted presets over the slider.
Bluetooth gains real Discoverable toggle (bluetoothctl, re-read
confirmed). Display shows scale factor; General shows real memory
(/proc/meminfo) + uptime (/proc/uptime). Wi-Fi rows show signal bars;
backend errors render as a danger card, still verbatim.
Verification this pass: structural lint 10 QML, 0 errors. Full compile
+ screenshots blocked by VM reboot wiping Qt6 dev/ninja mid-build
(qmlcachegen had passed new Main.qml before the reboot; first build
attempt OOM-killed under parallel-team load). Main integrator must
compile in Arch chroot and screenshot --pane=Appearance/Sound/Wi-Fi.

## Dec 18, 2026 — debugging team 3 (Apps B + Settings)
The Team1 pane files (31 panes, 774 rows incl. subpages) existed on
disk but were NOT in CMakeLists QML_FILES and NOT routed from
Main.qml — the shipped window still showed the older
Extra/Missing/Wifi/Bluetooth/Sound/Display/Appearance panes. Now
wired: Team1Connect (Wi-Fi/Bluetooth/Network/VPN/Energy),
Team1Personal (Accessibility/Appearance/Menu Bar/Desktop & Dock/
Displays/Search/Wallpaper/Notifications), Team1System (Sound/
Focus/Screen Time/Lock Screen/Family/Users/Privacy/Security),
Team1Input (Internet Accounts/Passwords & Keys/Apps/Devices/
Keyboard/Trackpad/Mouse/Printers & Scanners/Advanced), and
GeneralPane kept for General (real Software Update check/apply +
snapshot status). Superseded pane files remain on disk, unshipped.
Also fixed: search labels were built with QString::fromLatin1,
mangling "›" and Devanagari keywords so search-result clicks could
open a blank pane (now fromUtf8, plus search rows for panes that had
none); sidebar Flickable contentHeight ignored its 46px offset
(last rows clipped); profile chevron was dead (now opens Users);
Team1 row delegates kept stale toggle/picker/slider/check state
after delegate reuse (prefRev re-read; slider driven imperatively
because GlassSlider sets value itself); picker keyboard support;
Apple-brand labels renamed (Nearby Sharing, Backup, Overview,
Stage, Launcher, Glass Music); General hardcoded timezone/language/
sharing values replaced with real or backend-pending values;
Update Now needs a confirm click; backend commands get stdin from
/dev/null; hidden SSIDs no longer blank rows; brightness name
validated; userName falls back to passwd; update apply requires
pacman before snapshot. Rows marked backend pending still only save
preferences — that gap is unchanged and labelled in the UI.
Correction to the note above: General now also routes to
Team1PersonalPane, which gained the real Software Update
check/confirm-apply section, so all 774 Team1 rows are live;
GeneralPane is superseded like the other older panes. Appearance
"Auto" was removed — it saved a preference nothing applied.

## Dec 18, 2026 — polish8 team2 (Settings only, no ISO)
Alignment/motion/dialog polish over the live 31 panes (801 data rows /
67 subpage keys counted in the Team1 files this pass; General keeps
its 15 reference-order subpages About → Dictionary). Dialogs only
where macOS grammar calls for one, not forced everywhere:
- Pickers are real popup buttons now: click opens a GlassContextMenu
  popover (checkmark on current value, keyboard, type-select,
  Esc/click-away) instead of cycling to the next value.
- Wi-Fi Join asks for the password in an attached GlassSheet
  (was an inline expanding row); Details stays a subpage.
- Bluetooth Forget (live, destructive) confirms in a GlassDialog.
- Users: Add User… / Change Password… open GlassSheets; the
  accounts backend is still pending, so password fields and the
  submit buttons are disabled and labelled — no secret is collected
  for an account that cannot be created yet.
- Privacy capabilities and General subpages stay subpages (macOS
  grammar); plain toggle/slider/picker rows got no dialogs.
Rows: hover wash + pointing cursor on nav/action rows, chevron
nudge, "Backend pending" pill on info rows, grouped cards radius
12, section headers aligned to row text, hero icon/text centred,
rubber-band scroll, slide+fade subpage transitions (Reduce Motion
collapses both via Theme). Sidebar: 32px rows, 24px chips aligned
with the Software Update chip, hairline group separators, profile
hover, search clear button + animated focus ring.
QA deep links for screenshot proof: `--pane=` (existing) plus
`--sub=<subpage-id>` / `GLASS_SETTINGS_SUB` (+
`GLASS_SETTINGS_SUB_TITLE`) and `--sheet=<id>` /
`GLASS_SETTINGS_SHEET` (add-user, change-password; wifi-join and
bt-forget only open over a real listed network/device). Inert
when unset. Screenshots: `screenshots/polish8/team2/`.

## Dec 18, 2026 — Tier-A wiring (known Wi-Fi, defaults, login items)
- **Desktop & Dock / Menu Bar / widgets**: audited shell consumers
  (Dock/MenuBar/WidgetsPanel) against Team1PersonalPane's shared
  flags — all 16 `customize/*` keys match exactly, defaults equal.
  The superseded, unshipped ExtraPanes copy of those rows was
  local-only; it now reads/writes the same shared store.
- **Wi-Fi › Known Networks** is live via nmcli: saved
  802-11-wireless profiles (real SSID read per profile), per-profile
  auto-join (`connection.autoconnect`, re-read confirmed), Forget
  (`connection delete` behind a confirm dialog, re-list confirmed).
  Preferred order / copy password stay labelled backend-pending.
- **Default apps** are live via xdg: browser read/set with
  `xdg-settings` (read falls back to the xdg-mime http handler),
  mail + file manager via `xdg-mime` (`x-scheme-handler/mailto`,
  `inode/directory`). Candidates come from installed `.desktop`
  files (MimeType/Categories); every set is confirmed by re-reading,
  mismatches and tool stderr surface verbatim. Wired in Apps,
  Internet Accounts, General, Appearance and Desktop & Dock rows.
- **Login Items** (General, and Apps › Open at Login) are live:
  `~/.config/autostart` user items list/enable/disable/remove/add
  (add copies an installed app's `.desktop` from a picker);
  `/etc/xdg/autostart` system items list read-only, user files
  shadow system files of the same name. Disable writes both
  `Hidden=true` and `X-GNOME-Autostart-enabled=false`; every change
  is confirmed by re-reading the files.
Verification: glass-ui + glass-settings compile, qmllint warning
count unchanged vs HEAD (11, all pre-existing FileDialog-module /
indexOf in this sandbox), offscreen smoke of Wi-Fi/known, Apps,
General/login-items, Appearance, Internet Accounts, Desktop & Dock
and Menu Bar (QtQuick.Dialogs stubbed in /tmp — the module is
missing in this sandbox, pre-existing), and a C++ harness against
fake nmcli/xdg tools + temp XDG dirs: 35/35 checks pass (defaults
read/set/confirm + invalid candidate, login list/disable/enable/
system-read-only/add/duplicate/remove, known list/auto-join
off/on/forget/bad-uuid).

## Dec 18, 2026 — Tier-B wiring (Bluetooth/brightness/audio/power/users/printers/accessibility)
- **Bluetooth** (already power/scan/pair/connect/disconnect/forget):
  discoverable timeout is a real picker (`bluetoothctl
  discoverable-timeout`, re-read from `show`, mismatch named);
  device Details reads `bluetoothctl info` for the selected device
  (name/address/paired/connected/trusted/battery — absent battery
  is "Not reported", never 0%); Trust/Untrust are real verbs; every
  device verb is confirmed by re-reading `info`, and power/
  discoverable require bluetoothctl's "succeeded" line, else its
  exact output is the error. Pairing-agent UI and device rename
  remain labelled gaps.
- **Brightness**: sysfs/brightnessctl writes now verify by re-read
  and name a mismatch ("Brightness is X%, not the Y% requested").
  Resolution/arrangement/Night Shift/True Tone stay labelled.
- **Audio**: volume/mute/devices stay wpctl; left–right **balance**
  is real via `pactl get/set-sink-volume @DEFAULT_SINK@`
  (total channel volume preserved, re-read confirmed, separate
  error so missing pactl never masks wpctl). Wired in Sound and
  Accessibility. Mono audio, alert sounds, input meter stay
  labelled (mono needs a remap-module lifecycle).
- **Energy**: power profile picker via `powerprofilesctl list/set`
  (only profiles the daemon reports, re-read confirmed); battery
  health/cycles/condition from `/sys/class/power_supply` refined
  by `upower -i` when present (absent = "Not reported"); sleep
  policy (IdleAction/IdleActionSec, lid, power key) read from
  logind.conf + drop-ins with documented defaults — changing it is
  privileged and labelled as such. Charge limit/optimised
  charging/schedule/usage history stay labelled.
- **Users**: real account list via `getent passwd` (human uids +
  signed-in user), administrator from wheel/sudo/admin membership
  (`getent group` + `id` groups). Add User / Change Password
  sheets stay disabled and labelled — privileged, no secret
  collected. Guest/automatic-login/login-window rows stay labelled.
- **Printers & Scanners**: real CUPS list via `lpstat -p/-a/-d`
  (state, accepting, default; "No destinations" is an empty list,
  not an error); clicking a printer sets the per-user default via
  `lpoptions -d`, confirmed by re-reading `lpstat -d`. Adding a
  printer (CUPS admin/discovery) and sharing stay labelled.
- **Accessibility**: all `accessibility-*`/`a11y-*` rows now
  persist to the shared `a11y/<key>` store (glass-ui.conf, same
  store the shell/lock read for reduce motion/transparency, which
  remain live) with fallback to the old Settings-local value;
  detail text says "shell integration pending" where nothing
  consumes the key yet — persisted, not faked. Balance is the live
  audio balance above.
Verification: glass-settings compiled clean and qmllint was at the
pre-existing 11 warnings + 2 new QVariantMap-access warnings
(fixed by untyped-var access) before a VM reboot wiped Qt6 dev
mid-pass; after the reboot only structural lint could rerun
(16 QML, 9 pre-existing superseded-file errors, no balance
errors). Coordinator must rerun compile+qmllint and screenshot
Energy/Users/Printers/Bluetooth-device/Accessibility. No fake-tool
harness this pass (Qt wiped before it could build) — parsers are
written against documented tool output formats above.

## Dec 18, 2026 — dead-pane resolution
The 9 superseded pane files that remained on disk unshipped
(Appearance/Bluetooth/Display/Extra/General/Missing/Placeholder/
Sound/Wifi) are deleted; the Team1 set is the one live set, and
`qml/` now contains exactly the 7 files in CMake `QML_FILES`.
Verified before deleting: none was referenced by live QML/C++/CMake,
and no `Backend.*` member was used only by a dead file except two
read-only state flags (`bluetoothPowerKnown`, `systemUpdateChecked`,
still defined in the backend). Audit of the live set: sidebar
`paneGroups()` = `panes()` = Main.qml routing = Team1 `pages` keys
= 31 panes, each exactly once; every nav/action row target resolves
to a subpage in the same file or a handled `sheet:` id; every
subpage is reachable (nav row or programmatic `goSub`) except
`wallpaper-col`, which had no opener — now wired via a
Wallpaper › Collection… row, and its stale "wallpaper backend
lands" text replaced (the picker is live). Search labels all land
on sidebar panes; subtitles cover all 31. Historical notes above
that mention the superseded files describe earlier passes.

## Dec 18, 2026 — remaining-backends pass (Task C)
Pending rows 573 → 512 by the row counter (detail/value mentions
"pending"); the rest stay labelled. Newly wired, all re-read
confirmed with verbatim tool errors:
- **Network (nmcli)**: airplane mode (`radio all`), active
  addressing (IP/subnet/router/MAC/DNS/search domains in Wi-Fi
  details, interface, TCP/IP and DNS pages), metered toggle and
  private Wi-Fi address (cloned-mac-address) on the active profile,
  Wake-on-LAN on the Ethernet profile, VPN profile list with
  connect/disconnect, hotspot on/off + SSID/password read-back +
  band. Importing a VPN profile still goes through
  `nmcli connection import` (the add form stays labelled).
- **Sharing**: Remote login (SSH) really starts/stops `sshd` via
  systemctl (polkit may ask), confirmed by `is-active`, in both
  Sharing pages. Other sharing toggles stay labelled (no server
  packages in the ISO list).
- **Energy**: charge-limit slider writes
  `charge_control_end_threshold` when the battery exposes it
  (error names the admin/udev fix when not writable); Prevent
  automatic sleeping holds a systemd sleep inhibitor via a user
  unit (also on battery — the row says so).
- **Date & Time**: automatic time is `timedatectl set-ntp`, time
  source is read from `timesync-status`, and the closest-city
  picker became a real time-zone picker (`set-timezone`).
- **Default apps**: calendar/music/photos via xdg-mime families,
  terminal via `xdg-terminals.list` + KDE `TerminalApplication`.
- **Input (kcminputrc/kdeglobals, KWin reconfigure via busctl)**:
  key repeat rate/delay (Keyboard + Accessibility), Caps Lock
  xkb option, trackpad tap/natural/tracking and mouse
  natural/tracking/scroll/precision/scroll-direction written to
  per-device `[Libinput][vendor][product][name]` sections for
  detected devices (no device = honest error), double-click
  interval, pointer size. If KWin is not running the stored value
  applies at next sign-in; rows say so.
- **Displays**: Night Shift schedule/until-tomorrow/temperature
  via kwinrc `[NightColor]` + KWin reconfigure.
- **Accessibility**: Mono audio via pactl `module-remap-sink`
  (previous default sink remembered and restored; module unloaded
  on off).
- **Printers**: default paper size via `lpoptions -o media=`.
- **Storage/General/Advanced**: Empty Trash now (confirm dialog),
  automatic 30-day Trash emptying and automatic update checks as
  systemd user timers, Export settings writes a secrets-free text
  file to Documents, serial number from DMI, LUKS + Secure Boot
  status in Security, Bluetooth connect-automatically = BlueZ
  trust.
Verification: glass-ui + glass-settings compile clean (one
pre-existing capture warning in bluetooth list code); structural
lint 7 QML 0 errors; pages/subpages JSON parse; every `Backend.*`
QML reference resolves to a declared property/invokable and every
real-row key has a delegate handler; C++ harness against fake
nmcli/systemctl/timedatectl/pactl/lpoptions/xdg tools + temp
XDG/sysfs/input fixtures: 72/72 checks pass (network addressing/
metered/private/WoL/VPN/SSH/hotspot/airplane, NTP/time zone, mono
on/off, paper, charge limit, user units, trash, export, keyboard/
trackpad/mouse config, Night Shift, default calendar/music/
photos/terminal). qmllint: 4 warnings, all pre-existing
(Bluetooth trusted-map access x2, shared-keys indexOf, FileDialog
selectedFile.toString). Offscreen smoke with fake tools: 13 panes
+ 10 wired subpages stay running, only missing-wallpaper-asset
lines (shell package not installed in the sandbox). Screenshot QA
on the ISO/VM is still the coordinator's step. Test hooks (inert when unset): `GLASS_SETTINGS_SYS_ROOT`,
`GLASS_SETTINGS_PROC_INPUT` (batch501: harness-temp regular
file only under `GLASS_SETTINGS_TEST_HARNESS=1`, else the real
`/proc/bus/input/devices`).

## Dec 19, 2026 — Connect/System pending pass (chunk A)
Connect pending rows 34 → 21, System 47 → 41 (detail/value
mentions "pending"; the rest stay labelled). Newly wired, all
re-read confirmed with verbatim tool errors:
- **Wi-Fi**: Copy password beside each known network
  (`nmcli -s` secret straight to the clipboard, confirmed by
  clipboard re-read; the secret never enters a property or log).
- **VPN kill switch**: nftables `inet vision_killswitch` output
  chain (policy drop; loopback, DHCP and the VPN server
  endpoints read from the saved profiles and resolved at enable
  time may leave physically, everything else must use a
  tun/wg/ppp/tailscale interface), installed with a boot unit
  via one pkexec. No endpoint readable = honest refusal, since
  enabling would block the VPN handshake itself. Server
  addresses are baked in — cycle the toggle if the server moves.
  Not leak-tested on hardware yet; the mechanism is exactly as
  described in the row detail.
- **Hotspot power saving**: systemd user timer (5 min) downs
  the Hotspot profile when its neighbour table is empty.
  **Shared folders** lists Samba shares from `testparm` +
  `net usershare list`.
- **Energy**: rotational-disk sleep via sysfs runtime power
  management (`device/power/control=auto` + autosuspend delay,
  one pkexec; no rotational disk = honest error); Schedule is
  real — RTC wake alarm (`pkexec rtcwake -m no`, wakealarm
  re-read, one-shot for the next matching day/time) plus a
  daily Sleep/Restart/Shut Down user timer (`systemctl`
  suspend/reboot/poweroff; logind may refuse at fire time).
- **Per-app firewall rules** (Connect + System): listening
  apps from `ss -tulnp` (loopback-only excluded) crossed with
  the firewalld default zone's open ports; Allow/Block writes
  that port runtime + permanent and settles on the re-read.
  The rule is per listening port, labelled with the app — no
  per-app incoming ACL is claimed.
- **Security**: Background security updates is a weekly system
  timer (snapper snapshot, then full `pacman -Syu` — Arch has
  no security-only channel, the row says so); Require
  administrator password rows are polkit rules
  (49-vision-admin.rules: system-preference action families /
  pkexec pacman, AUTH_ADMIN_KEEP; off restores defaults);
  Allow accessories writes USB `authorized_default` (new
  devices only); Deny (and Lockdown's USB half) also installs
  `99-vision-usb-accessories.rules` so it survives a restart
  instead of resetting to Allow at boot.
- **Users**: Add User / Change Password sheets are live — one
  pkexec (`useradd`/`chpasswd`, secret in a 0600 temp file,
  never argv, deleted either way), confirmed by `getent`
  re-read. Administrator approval replaces the current-password
  check; the sheet says so. No password hint is collected.
Still honestly pending: ask-to-join, Limit IP tracking (no
relay), VPN disconnect-on-switch/metered, video-streaming
optimisation, power-failure/lid firmware rows, per-app energy
usage, Bluetooth internet sharing + device audio rows, signed-
software auto-allow, optimised charging, screen sharing /
remote management (no server packages in the ISO list),
Screen Time/Family, guest user, login-window style, app-source
gatekeeping, lockdown mode, LUKS recovery key, privacy master
switch + system-services ledger.
Test hook (inert when unset): `GLASS_SETTINGS_ETC_ROOT` points
the new /etc writes at a temp tree for the fake-tool harness.
Verification: glass-settings compiles clean (one pre-existing
capture warning); qmllint 7 warnings, all pre-existing
(filter/trusted/callLater/toString/join — none from this pass);
structural lint 7 QML 0 errors; C++ harness against fake
nmcli/testparm/net/systemctl/pkexec/firewall-cmd/ss/getent/
useradd/chpasswd/rtcwake/snapper/pacman/nft + temp sysfs/etc
fixtures: 42/42 checks pass (copy password + secret hygiene,
shared folders, hotspot timer, kill switch rules/on/off, disk
sleep, wake alarm arm/clear, power schedule, per-app firewall
allow/block, USB policy, admin rules, background updates,
add user / change password / invalid account). Offscreen smoke
of VPN/Energy/Network/Security/Users + fw-apps/energy-schedule/
sharing/hotspot/wifi-known subpages: stays running, only the
known missing-wallpaper-asset lines. Screenshot QA and the
kill-switch leak test on hardware remain the coordinator's step.

## Dec 19, 2026 — Personal/Input pending pass (chunk B)
Personal pending rows 115 → 102, Input 62 → 56 (detail/value
mentions "pending"; the rest stay labelled). Newly wired, all
re-read confirmed with verbatim tool errors:
- **Personal config stores**: Calendar system (kdeglobals
  [Locale] CalendarSystem), KRunner search shortcut read from
  kglobalshortcutsrc, Look up in Dictionary now writes the
  `search-dictionary-definitions` shared key SearchOverlay
  consumes, Added extensions counts user kio servicemenus,
  Tiled windows have margins writes kwinrc [Tiling] padding.
  Personal pane now shows PersonalInput.status like Input did.
- **Search (Baloo)**: Private folders toggles a folder in
  baloofilerc exclude folders via a folder dialog; Rebuild
  search index runs `balooctl6 purge` + status. Rows say plainly
  this is the Baloo/Dolphin index — Vision Search walks the
  filesystem and does not use it.
- **Backup (snapper)**: Last/Oldest from `snapper --csvout -c
  root list`, Back up now is one pkexec `snapper create
  --print-number` confirmed by re-listing, Back up automatically
  installs/removes a `glass-backup` system timer (hourly/daily/
  manually, one pkexec, confirmed by timer file + is-enabled),
  Backup disk / Boot volume show the root volume from
  /proc/mounts.
- **Startup disk**: Restart from another disk is a picker over
  efibootmgr entries setting BootNext for the next boot only
  (one pkexec, re-read confirmed; Default clears it; missing
  efibootmgr / non-EFI shows Not available with the tool error).
  Startup security shows the EFI Secure Boot state.
- **Input**: All passwords shows secret-service collection/item
  counts via busctl get-property (nothing unlocked or read);
  Allow apps in background shows the systemd user service count;
  Archive unused apps is a monthly user timer running
  `flatpak uninstall --user --unused`; Standard function keys
  writes hid_apple fnmode (sysfs + modprobe.d, one pkexec) and
  fails honestly when the driver is absent.
- **Reset** (confirm dialog first): Reset all settings clears
  the Settings-local + shared personalisation QSettings stores
  (KDE/system config untouched, row and dialog say so),
  confirmed empty by re-read; Network reset deletes every
  NetworkManager profile via nmcli, confirmed by re-listing,
  mid-way refusals report the count deleted + nmcli's error.
Still honestly pending: Stage/Spaces arrangement, AutoFill and
password vault contents, Handoff/AirPlay/screen sharing (no
server packages), dictation and trackpad/mouse gestures (no
consumer), text replacements, account sign-in, warranty/
profiles/transfer (no backend), summary schedule and
screen-sharing notification holds (shell does not read them).
Test hooks (inert when unset): `GLASS_SETTINGS_ETC_ROOT`,
`GLASS_SETTINGS_SYS_ROOT`, `GLASS_SETTINGS_PROC_MOUNTS`.
Verification: glass-ui + glass-settings compile clean; qmllint
7 warnings, identical to the pre-pass baseline (all
pre-existing); structural lint 7 QML 0 errors; C++ harness
against fake snapper/efibootmgr/pkexec/systemctl/nmcli/
balooctl6/busctl/flatpak + temp config/etc/sys fixtures: 32/32
checks pass (calendar, tiled margins, shortcut, extensions,
private folders add/remove/bad path, index rebuild, backup
list/now/auto hourly/daily/manually, EFI set/clear/unknown,
secret collections, archive timer on/off, fnmode on/off,
network reset + empty, reset all). Offscreen smoke of Search,
Desktop & Dock, Keyboard, Apps, Advanced, Passwords & Keys and
the backup/startup-disk/language/dictionary/login-items
subpages: stays running, only the known missing-wallpaper-asset
lines. Screenshot QA and hardware checks (snapper config,
BootNext, hid_apple) remain the coordinator's step.

## Dec 19, 2026 — 1675 chunk (Connect + Personal pending, Weather depth)
Connect pending mentions 20 → 13, Personal 110 → 103. Newly
wired, all re-read confirmed, never faked: Ask to join hotspots
(5-min user timer, SSID name match stated honestly, Ask/Automatic),
Allow VPN over metered (timer downs VPNs on metered links when
off), Bluetooth internet sharing (NetworkManager NAP profile),
Bluetooth audio automatic switching (module-switch-on-connect),
Optimise video streaming on battery (timer), Restart after power
failure + Start up on lid open (firmware-attributes sysfs, honest
unknown when firmware exposes neither). Personal/shell: Hide
previews while screen sharing + When mirroring/sharing (shell
detects PipeWire screencast, mirrored outputs, remote-desktop
servers; holds non-critical banners, blanks previews), Speak
typing feedback (shell text fields → gated speech). Weather:
saved-place reorder (chevrons, menu, Ctrl+Shift+Up/Down,
selection follows, persisted). Still honestly pending: Limit IP
tracking (no relay), ear detection/mic side/noise control (no
device API), Stage/Spaces, AutoFill, Handoff/AirPlay servers,
dictation/gestures. VM/Arch session proof still owed.

## Dec 19, 2026 — backup / update-automation / guest / spelling pass
Pending rows 137 → 128 (row counter: detail/value mentions
"pending"; the rest stay labelled). Newly wired, all re-read
confirmed with verbatim tool errors:
- **Backup on battery**: an `ExecCondition` in
  `glass-backup.service` (power_supply Mains/Battery check;
  desktops/VMs with no battery pass, battery-only skips the
  run). The marker comment is the read-back; a pre-existing
  service without it honestly reads as on. Manually now
  removes only the timer, so the policy survives in the
  service; Back up now is unaffected.
- **Notify after old backups are deleted**: hourly user
  timer (`glass-backup-watch`) whose script diffs the
  snapper snapshot list against its state file and
  notify-sends when numbers disappear. Seeded at enable, so
  only later deletions report; a snapper failure touches no
  state and never reads as a mass deletion.
- **Encrypt backups** is now a status row, not a toggle:
  snapshots inherit the root volume's encryption (read from
  /proc/mounts + crypttab); there is no per-backup password
  to toggle, and the row says encrypting is an installer
  choice.
- **Automatic updates**: Download = daily system timer
  `pacman -Syuw` (download only, installs nothing); Install
  system = daily system timer, snapper snapshot then full
  `pacman -Syu`; Install apps = daily user timer
  `flatpak update --user`. One pkexec for the system timers,
  is-enabled re-read confirms. Update history is parsed
  from the pacman log (last upgrade date + package count).
  Install security responses and Beta updates stay pending:
  Arch has no security-only channel and no distinct
  developer/public beta channel to map honestly.
- **Guest user**: a real passwordless `guest` account
  (GECOS "Vision Guest", `passwd -d`; Arch PAM nullok lets
  it sign in at SDDM). Off deletes the account and its
  home — files persist until then, the row says so. A
  pre-existing `guest` account without our GECOS is refused
  in both directions, never adopted or deleted.
- **Correct spelling automatically** (Input): the shell
  text fields (Search, Launcher) now correct a 41-entry
  common-typo list as you type, gated on the shared key,
  first-letter case preserved. Shell fields only, not a
  system-wide spellchecker — the row says so.
Still honestly pending: security-responses/beta updates
(above), login-window display style (SDDM theme behaviour
unverified; hiding the user list risks a sign-in screen
with no name field), guests-to-shared-folders (Samba guest
mapping), dictation/gestures/AutoFill/Handoff (no consumer).
Test hooks (harness-gated, batch526: `GLASS_SETTINGS_TEST_HARNESS=1` + temp path only): `GLASS_SETTINGS_PACMAN_LOG`, `GLASS_SETTINGS_UFW_DEFAULT`, `GLASS_SETTINGS_UPOWER_HISTORY_DIR`,
plus the existing ETC/SYS/PROC_MOUNTS hooks (disk-encryption
read now honours the last two).
Verification: glass-settings compiles clean (one
pre-existing capture warning); qmllint 24 warnings, none on
the new rows/keys (FileDialog-unresolved/callLater/join,
pre-existing in this sandbox); C++ harness against fake
pkexec/systemctl/snapper/notify-send/getent/useradd/
userdel/passwd/pacman/flatpak + temp etc/sys/config/state
fixtures: 31/31 checks pass (on-battery on/off + the exact
ExecCondition run against fake power_supply on battery and
mains, policy preserved across Daily/Manually, watch
seed/notify/quiet/off, update history + LUKS status, three
update timers on/off + bogus kind refused, guest
create/delete + foreign guest refused both ways). Typo
correction logic exercised in node against the shipped map
(41 entries). Offscreen smoke blocked by the sandbox Qt
missing QtQuick.Dialogs (pre-existing, before any pane
loads); screenshot QA and the SDDM guest sign-in on
hardware remain the coordinator's step.

Personal/Input pending pass (Dec 19, 2026): 14 rows wired,
pending rows Personal 74→63, Input 44→41. KWin kwinrc
consumers (reconfigure requested, applies next sign-in if
KWin is absent): Colour filters (Plugins
colorblindnesscorrectionEnabled; filter type/intensity stay
pending — mode enum unverified), Follow keyboard focus
(Effect-zoom EnableFocusTracking), scroll-gesture zoom
(Effect-zoom ScrollGestureModKeys Meta+Ctrl/empty), Zoom
style Full screen/Magnify region/Off (zoom+magnifier
effects, exclusive; split/picture-in-picture dropped, KWin
has neither), Maximum zoom renamed Zoom step (Effect-zoom
ZoomFactor 1.05–2.0x; KWin has no maximum), Group windows
by application (Windows AutogroupSimilarWindows — tabbed
grouping, labelled as such), Displays have separate Spaces
(per-output virtual desktops, both key spellings; KWin
6.7+, older KWin ignores), Overview four-finger swipe/Off
(Plugins overviewEnabled; Off disables Overview), pinch
zoom (the zoom effect itself; off also ends keyboard zoom,
labelled). Per-app settings now reads the real kwinrulesrc
rule count. Ignore built-in trackpad installs a real
consumer: glass-trackpad-guard systemd user timer (20s)
running a script under ~/.local/share/vision-os/ that sets
the trackpad's kcminputrc Enabled=false while a mouse is
present and restores true otherwise/on switch-off; refused
honestly with no trackpad or no python3. Transfer/erase
rows (Personal ×2, Input Advanced ×1) open glass-installer
and say so — nothing is transferred or erased from
Settings. Stage rows stay pending: the shell only gates
wallpaper-click reveal on that key, no window strip exists.
Verification: pending-row counter over pages/subpages JSON
(74→63, 44→41); qmllint both panes 21 warnings, all the
pre-existing QtQuick.Dialogs sandbox set, none on new
rows/keys; C++ harness (fake systemctl/busctl/glass-
installer, fixture /proc input + temp config) 28/28,
including guard script flipping kcminputrc Enabled
false with a mouse and true without. Full glass-settings
rebuild in build/tmp-personal (ninja absent in sandbox,
Unix Makefiles).

## Dec 19, 2026 — Connect/System pending pass (chunk C)
Newly wired, all re-read confirmed: hotspot Share-from (saved
Ethernet/Wi-Fi profiles' ipv4/ipv6.route-metric 50 vs 600,
mixed order reads Unknown, no saved profile of the chosen type
errors), Bluetooth Discoverable-as (computer name), Energy
usage by app (top CPU time from /proc, labelled CPU time not
watts), guest access to shared folders (Samba vision-guest.conf
include + map to guest = Bad User, testparm re-read, absent
Samba errors before any prompt), Screen Time Downtime/Days/
From/To/Block (glass-downtime user timers: notify at start/end,
loginctl lock-session at start when Block is on; password still
unlocks, no passcode backend), Content Restrictions + Allow
account/passcode changes (48-vision-restrictions.rules polkit
deny for accounts.user-administration / change-own-password,
markers re-read; terminal passwd bypasses polkit, row says so),
and Require password to unlock the disk (LUKS read, not a fake
toggle). Rapid downtime/restrictions edits queue instead of
dropping while a write is in flight. Still labelled pending:
Bluetooth ear/noise/mic (device firmware, no BlueZ/PipeWire
switch), Limit IP tracking (no tracker relay), signed-software
auto-allow, pairing confirmation, per-app VPN, Family/Screen
Time account rows, login-window style (stock SDDM greeter has
no toggle), app-source gatekeeping, lockdown mode, web/store/
communication limits.
Verification: glass-settings full build clean in
build/tmp-connect (Unix Makefiles, ninja absent; one
pre-existing capture warning in settingsbackend.cpp:848);
qmllint Connect+System 5 warnings, identical count to HEAD
baseline (filter/trusted/callLater/join, none new); pages/
subpages JSON parse and every Backend.* reference resolves;
C++ harness against fake nmcli/systemctl/pkexec/testparm +
fixture /proc/mounts/etc: 31/31 checks pass (share-from
default/set both ways, energy ranking, guest include on/off,
downtime on/days/from/block/off with unit-file contents,
restrictions deny/allow with rules-file contents, LUKS read).
Offscreen smoke (QtQuick.Dialogs stubbed in build/tmp-connect,
module missing in sandbox): Wi-Fi/Network/Energy/Users/Security
+ st-downtime/st-restrictions stay running, only missing-
wallpaper-asset lines. Test hooks (inert when unset):
GLASS_SETTINGS_ETC_ROOT, GLASS_SETTINGS_PROC_ROOT,
GLASS_SETTINGS_PROC_MOUNTS.

## Dec 19, 2026 — Connect/System pending pass (chunk D)
11 rows wired (pending-mention rows Connect 6 → 5, System
30 → 22; the rest stay labelled). Newly wired, all re-read
confirmed with verbatim tool errors:
- **Automatically allow signed software** (Connect firewall,
  System Security + firewall — one setting): system timer
  (2 min) running `/etc/vision/signed-auto-allow.sh`; a
  listening socket whose executable is owned by a pacman
  package (distro packaging is the signature here, row says
  so) gets its port opened in firewalld runtime+permanent,
  and ports the watcher opened close again when the listener
  goes away (tracked in `/var/lib/vision-signed-auto-allow/`;
  a port opened by hand is never adopted or removed). One
  pkexec installs/removes script+units, is-enabled re-read
  confirms; missing firewalld/pacman/ss errors before any
  prompt.
- **Limit IP address tracking** (Wi-Fi + network details):
  marker block in `/etc/hosts` mapping a curated tracker/ad
  domain list to 0.0.0.0 (one pkexec, hosts re-read). It
  blocks those domains system-wide; it does not hide the IP
  address — no relay exists, the row says so.
- **Screen Time passcode + Lock Screen Time settings**: 4–8
  digit code stored only as a salted SHA-256 in a 0600 file
  (`~/.config/vision-screentime.json`); set/change/remove in
  a sheet (current code required once set), lock toggle
  refuses without a passcode and needs the code to turn off.
  While locked and not unlocked this session, Downtime,
  Content & Privacy Restrictions and web-content writes are
  refused in the backend. It gates Settings changes only —
  it does not lock the computer, and the sheet says so.
- **Web content** (Content & Privacy Restrictions): Limit
  adult websites writes Cloudflare family DNS (1.1.1.3 /
  1.0.0.3) as the active profile's manual DNS (reapply +
  re-read); Unrestricted clears it only when it is the
  family resolvers (custom manual DNS is never wiped);
  Allowed websites only errors honestly (no allowlist
  proxy). Value derives from the profile's manual DNS;
  unknown before the first network read.
- **Usage graphs** shows top programs by CPU time since boot
  (/proc, same read as Energy usage by app; no per-app
  screen-time history is recorded, row says so). **Recovery
  key** reads LUKS key slots via `cryptsetup luksDump` on
  the first crypttab device and names the `luksAddKey`
  command. **Family Add Member** opens the real local-account
  sheet (purchase/location sharing stay pending).
Still honestly pending: Bluetooth ear/mic/noise (firmware),
pairing confirmation (no agent), per-app VPN, Focus allowed
people/filters, app/communication limits, always-allowed
apps, store-content and communication pickers, Family
sharing/ask-to-buy, login-window style + accessibility
options, app-source gatekeeping, lockdown mode, privacy
system-services ledger, share-across-devices.
Verification: glass-settings builds clean in a fresh build dir
(one pre-existing capture warning at settingsbackend.cpp:848);
qmllint Connect+System 5 warnings, all pre-existing
(filter/trusted/callLater/join, none on new rows/keys);
structural lint 7 QML 0 errors; pages/subpages JSON parse and
every Backend.* reference resolves; C++ harness against fake
pkexec/systemctl/cryptsetup + temp etc/config fixtures:
31/31 checks pass (tracker block on/idempotent/off, signed
watcher install/remove, LUKS slot count, usage read, web
filter unknown/allowed-only refusal, passcode
set/change-refusal/lock/gates/unlock/remove + hash-only
storage). The signed-auto-allow shell script itself was run
against fake ss/pacman/firewall-cmd: opens pacman-owned
listeners, closes departed ones, never adopts/removes a
hand-opened port, cleanup closes only tracked ports.
Offscreen smoke of Screen Time/Security/Wi-Fi/Family +
st-restrictions + passcode sheet: stays running, only known
missing-wallpaper-asset lines. Screenshot QA and hardware
checks (firewalld watcher, family DNS on a real profile,
LUKS slots) remain the coordinator's step. Test hooks (inert
when unset): GLASS_SETTINGS_ETC_ROOT.

## Dec 19, 2026 — Personal pending pass (shell consumers)
Personal pending rows 63 → 61 (detail/value mentions "pending";
Position on screen also wired, its detail said "not available
yet" so the counter never counted it). Input untouched (41);
Connect/System pane files untouched. Three Personal rows now
have real shell consumers, all live via the shared customize/*
store:
- **Desktop & Dock > Position on screen** (bottom/left/right):
  Dock.qml transposes one delegate set along whichever edge is
  chosen (plate, magnification inward, tooltip/context inward,
  running dot + dwell bar in the edge gap, auto-hide reveal
  strip on that edge); shell/src/main.cpp anchors the layer
  surface to the same edge and re-anchors live on shared-store
  changes. Unknown values fall back to bottom in both.
- **Displays > Allow resolution changes from the menu bar**:
  the menu-bar Display icon lists the primary output's modes
  (System.displayModes: kscreen-doctor -j, deduped by size,
  current mode checked) and applies one (output.<name>.mode.
  <id>, confirmed by re-reading currentModeId; failure stays
  open and says so). The gate lives in SystemController: row
  off (default) refuses list and apply, icon opens Control
  Centre as before. Row detail says the icon itself is shown
  from Menu Bar settings.
- **Accessibility Shortcut > Colour filters**: shell
  Accessibility panel tile over kwinrc [Plugins]
  colorblindnesscorrectionEnabled — the same store the
  Settings Colour filters row writes — re-read after write,
  KWin reconfigure requested.
Verification: glass-shell + glass-settings build clean in
fresh /tmp build dirs; all_qmllint shell 6 warnings and
settings 7, all pre-existing lines, none on new code (one new
MenuBar push warning found and fixed during the pass);
structural lint shell 22 QML + settings 7 QML, 0 errors;
consumer harness 52/52 (new: colour-filters store on/off +
kwinrc contents; resolution gate off lists/refuses/never
calls apply, on dedupes by size with current winning its
size, invalid output/mode refused, apply confirmed by
re-read with checkmark moving, row off again refuses);
offscreen smoke bottom/left/right stays running with only
missing-icon lines, and GLASS_SCREENSHOT dock captures show
the plate horizontal on bottom and vertical on left/right
with separator + running dot on the correct edge (letter
tiles: MacTahoe icons not installed in the sandbox).
Screenshot QA on a real KWin session (layer anchoring,
exclusive zone on side edges) and kscreen mode switching on
hardware remain the coordinator's step.

## Dec 19, 2026 — General subpages pending pass (chunk A)
Personal pending-mention rows 40 → 34 (pages/subpages JSON
counter: detail/value mentions "pending"; Profiles/Enrolment
also wired, they were static text and never counted). Newly
wired, all re-read confirmed with verbatim tool errors:
- **Set time zone automatically using location**: system
  timer `glass-autotz` (boot + every 6h) running a root
  script in `/etc/vision/` that asks ipapi.co for the
  network (IP) location's zone, validates it against the
  zoneinfo tree, and `timedatectl set-timezone`s it. The row
  says the IP address is sent to ipapi.co; offline/lookup
  failure changes nothing. One pkexec installs/removes
  script+units, is-enabled re-read confirms.
- **Set date and time manually…**: sheet (yyyy-MM-dd HH:mm),
  one pkexec `timedatectl set-ntp false` + `set-time`,
  confirmed by NTP re-reading off.
- **Download dictionaries**: pkexec `pacman -S --needed`
  hunspell-en_GB / mythes-en for whichever files are
  missing, re-read from disk. Hindi/Marathi have no
  official Arch package (AUR only) and are reported in the
  status, not faked.
- **Device Management**: Profiles/Enrolment/Managed-by read
  `/etc/vision/profiles` (+ `/var/lib/vision/profiles`)
  live, organisation parsed from PayloadOrganization;
  Add profile… validates the file carries a
  PayloadType/PayloadOrganization and installs it there
  (one pkexec). No enrolment agent applies payloads yet —
  rows and status say so.
- **Restore…** (Backup): picker of snapper snapshots
  (newest first) with a destructive confirm, then pkexec
  `snapper -c root rollback N`, effective at next restart.
  Exclude folders stays honestly pending: snapper
  snapshots the whole root volume, per-folder exclusion
  would need subvolumes.
Verification: glass-settings builds clean in a fresh build
dir (one pre-existing capture warning in
settingsbackend.cpp); qmllint Team1PersonalPane 2 warnings,
both pre-existing (callLater, importWallpaper toString),
none on new rows/keys; pages/subpages JSON parse; C++
harness against fake pkexec/systemctl/timedatectl/curl/
pacman/snapper + temp etc/share/zoneinfo fixtures: 20/20
checks pass, including the installed autotz script itself
running under the fake service start and setting the zone
to Asia/Kolkata, manual clock + NTP-off re-read, dictionary
install + Indic gap report, profile reject/install/
organisation read, and rollback of snapshot 3. Offscreen
smoke stays running, only known missing-wallpaper-asset
lines. Test hook (inert when unset):
GLASS_SETTINGS_ZONEINFO_ROOT. Screenshot QA and hardware
checks (autotz on a real network, snapper rollback,
pacman dictionary install) remain the coordinator's step.

## Dec 19, 2026 — Connect pending pass (chunk E)
Connect had no "Backend pending" pill rows left: its remaining
pref-backed rows all have real consumers (shell menu-bar/notify
store, join/add/VPN form fields, inactive-services filter,
known-network order via nmcli priorities). Nine new real rows
were added instead of relabelling anything, all re-read
confirmed: Ignore automatic DNS (`ipv4.ignore-auto-dns`),
IPv6 privacy (`ipv6.ip6-privacy`), Auto-connect priority
(`connection.autoconnect-priority`) and Reconnect retries
(`connection.autoconnect-retries`) on the active profile;
Preferred band (`802-11-wireless.band`) and Wi-Fi power
saving (`802-11-wireless.powersave`) on the joined Wi-Fi
profile; Multicast DNS and LLMNR (`resolvectl mdns/llmnr` on
the primary device, parsed from the same status read as
DNSSEC; "resolve" counts as on); Allow remote administration
(`cupsctl --remote-admin`, `_remote_admin` re-read).
Unrecognised raw values (e.g. retries 0 = forever, a 6 GHz
band) stay verbatim instead of snapping to a picker entry.
Still honestly not wired: logind Idle action stays read-only
in Energy — the idle-logout drop-in (99-…) lexically
overrides the energy drop-in (98-…), so a picker there would
fight that setting; per-app VPN selection still needs a
cgroup tunnel backend.
Verification: fresh build dir compiles (one pre-existing
capture warning); qmllint 10 warnings total across the app,
none on the new rows/keys (pre-existing QVariantMap/callLater
patterns); `tests/connect-rows-test.py` passes (row/dispatch/
invokable/re-read contract, QML↔backend label parity, sample
resolvectl/cupsctl parsing). Hardware checks (real NM
profile, resolved, CUPS) remain the coordinator's step.

## Dec 19, 2026 — Personal/Input/System pending pass (shell consumers)
10 rows wired; pending-mention rows Personal 34 → 33, Input
30 → 23, System 8 → 6 (pages/subpages JSON counter; Connect
and General subpages untouched). All consumers are real and
the rows state their limits:
- **System > Focus > Allowed people / Focus filters**: editors
  write focus/<mode>/allowedPeople + filteredApps to the shared
  store; the shell notification server breaks through
  notifications naming a listed person (summary/body) and holds
  filtered apps even when time-sensitive or from an allowed
  person (critical urgency still banners).
- **Input > Trackpad/Mouse gestures**: the desktop (Wallpaper)
  surface consumes Notification Centre (right-edge horizontal
  swipe), Launcher (pinch), Show Desktop (spread, KWin) and
  Swipe between full-screen apps (horizontal swipe switches
  Space via kglobalaccel; Trackpad+Mouse share one switch,
  wheel events report no finger count, rows say so). App
  windows receive their own scroll/pinch; KWin's built-in
  desktop swipes are not configurable.
- **Input > Trackpad > Look up & data detectors**: three-finger
  tap (middle click) or press-and-hold (force-click choice; no
  pressure channel reaches Qt) on a word in shell text fields
  looks it up in Search (Dictionary row, Results From gate
  applies).
- **Input > Passwords & Keys > Deleted**: glass-passwords now
  moves removed entries to deleted.json (deletedAt, 0600) with
  restore/purge in its sidebar; Settings shows the live count
  only, contents never read there.
- **Personal > Displays > True Tone**: shell poll maps IIO lux
  to a 3800–6500K KWin NightColor Constant temperature
  (hysteresis, re-read confirmed), overriding Night Shift while
  on and restoring the prior NightColor state when turned off;
  no sensor = no change.
Still honestly pending: Desktop & Dock minimise-into-icon /
hold-Option tiling / Spaces MRU reorder (no KWin config or
window-list protocol in the shell), dictation + fn-key rows
(no STT/fn consumer), click pressure/force click/rotate/smart
zoom (no libinput/Qt channel), account sign-in, Family/Screen
Time sharing + login-window style (no account backend / stock
SDDM greeter), AutoFill/Handoff/warranty (General subpages).
Verification: glass-shell + glass-settings + glass-passwords
build clean; qmllint shell 7 / settings 9 warnings, all
pre-existing lines, none on new code; consumer harness 62/62
(new: allowed-person breakthrough, filtered-app hold vs
person+time-sensitive, critical bypass, unlisted held; True
Tone 10 lux → 4737K written, hysteresis, off restores prior
NightColor, no-sensor inert). Gesture/look-up paths are QML
consumers over the same shared keys (build + qmllint verified;
trackpad hardware proof on a real KWin session still owed).

## Dec 19, 2026 — Accounts / updates / warranty pending pass
10 pending rows wired (row counter: detail/value mentions
"pending"; Personal 35 → 30, Input 23 → 18, total 64 → 54).
All re-read confirmed, limits stated in the rows:
- **Internet Accounts › Add Account**: Provider/Email/Server
  form fields (new formText row kind) + Mail/Calendars checks
  now write the account files the apps read — Glass Mail
  `account.json` (identity + IMAP host; Mail has no IMAP
  transport yet, row says so) and Glass Calendar
  `caldav.json` (https-validated like Calendar's own sheet,
  sync state preserved, password entered in Calendar Accounts,
  then calendars sync). Changing an existing Calendar identity
  is refused here because Calendar detaches synced events
  safely itself. Google/Microsoft/Other open the system
  account manager. Accounts summary row reads both files live.
  Contacts/Reminders/Notes checks stay labelled pending (no
  sync backend in those apps; Notes syncs by folder).
- **Software Update**: Install security responses is a daily
  system timer (`glass-security-responses`) running fwupd
  firmware security updates — Arch packages have no
  security-only channel and stay with Install system updates.
  Beta updates is a real picker over the Arch testing
  repositories: core-testing/extra-testing sections in
  pacman.conf uncommented/commented via one pkexec, re-read
  from the file (a hand-edited single-repo state reads
  verbatim). Developer/Public beta labels are gone; Arch has
  the one testing channel.
- **Vision Care & Warranty**: Add a proof of purchase copies
  the chosen file into ~/Documents/Vision Care/ and Coverage
  status reads it back (no cover record exists, nothing
  claims cover). Remind me is a monthly user timer
  (glass-warranty-remind) notifying 30 days before the proof
  date's yearly anniversary, once per year; cover length is
  not recorded and the row/notice say so. Enabling without a
  proof on file fails honestly. Check coverage / Repair
  options stay pending (no Vision Care backend).
Still honestly pending: AutoFill/Handoff/AirPlay (no
consumer/server), dictation/voice/switch/head-pointer/live
captions (no STT or input consumer), trackpad click
pressure/force click/smart zoom/rotate (no libinput/Qt
channel), Desktop & Dock minimise-into-icon/hold-Option
tiling/Spaces MRU, Family/Screen Time sharing, login-window
style (stock SDDM greeter), snapper exclude folders, target
disk mode.
Verification: glass-settings builds clean in
build/tmp-a/task-a/build (one pre-existing capture warning);
qmllint Input+Personal 2 warnings, identical to HEAD
baseline (callLater, importWallpaper toString), none new;
C++ harness against fake systemctl/pkexec/fwupdmgr/
notify-send + temp XDG/etc fixtures: 26/26 checks pass
(mail write/summary/mismatch/bad-email, caldav write with
sync-state preservation, identity-change/http/embedded-creds
refusals, proof copy/coverage, remind on/off + no-proof
refusal, beta off/on/off pacman.conf edits, security timer
on/off + fwupdmgr service). Warranty script itself run near
an anniversary: notifies once, second run silent. Existing
tests/connect-rows-test.py still passes. Offscreen smoke of
Internet Accounts + General stays running, only known
missing-wallpaper-asset lines. Screenshot QA and hardware
checks (real CalDAV server, fwupd firmware offer, testing
repos on a real pacman.conf) remain the coordinator's step.

## Dec 19, 2026 — Accessibility pending pass (captions/descriptions/switch)
3 pending rows wired to real consumers, each detail stating its
limit (shared a11y/* store read via common/glassa11y.h, incl. the
Settings-local migration fallback):
- **Accessibility > Audio descriptions**: Photos speaks a photo's
  embedded EXIF description on open, or its name/date/dimensions/
  camera when it has none (spd-say/espeak; GPS never spoken; no
  scene recognition claimed).
- **Accessibility > Captions > Prefer closed captions and
  subtitles**: Music opens the lyrics panel by itself when a track
  with lyrics starts (live-watched pref; closing by hand sticks
  for that track).
- **Accessibility > Switch control**: the shell Accessibility
  panel scans its visible controls every 1.6 s while open; Space
  presses the highlighted control. Panel-scoped, not system-wide
  switch access, and the row says so.
Still honestly pending: voice control / head pointer / live
captions / dictation (no STT or tracking consumer), headphone
accommodations (no EQ path), fn-key rows, AutoFill/Handoff/
AirPlay, Desktop & Dock minimise-into-icon/hold-Option tiling/
Spaces MRU, Family/Screen Time sharing, snapper exclude folders.
Verification: audiodescription harness 13/13 (spoken-text builder
+ a11y store reader), glass-photos/glass-clock/glass-settings/
shell builds, qmllint no new warning class on touched QML
(Music backend syntax-checked only -- no QtMultimedia in this
sandbox; Arch build still owed for that TU).

## Dec 19, 2026 — KDE Connect continuity rows (clipboard/notifications/Handoff)
5 pending rows wired to KDE Connect per-device plugin switches
(`PersonalInput` sharedClipboard / phoneNotifications /
handoffShare):
- **Devices > Continuity**: Shared clipboard, Notifications from
  phone, Handoff.
- **General > Nearby Sharing & Continuity**: Handoff, Shared
  clipboard (same backend keys as the Devices rows).
Backend: paired devices are the subdirs of
`~/.config/kdeconnect/` carrying a `config` or `certificate.pem`;
each toggle writes `[Plugins] kdeconnect_clipboardEnabled` /
`kdeconnect_notificationsEnabled` / `kdeconnect_shareEnabled` in
every paired device's config (absent key = enabled, KDE Connect's
default; the row reads on when any paired device has the plugin
on), re-reads to confirm, and restarts
`app-org.kde.kdeconnect.daemon@autostart.service` best-effort
only when kdeconnectd is already running. `kdeconnect` added to
profile/packages.x86_64 (daemon-backed, like snapper — not a
glass-settings PKGBUILD depends).
Limits, stated in the row details: a paired device is required
(no paired device fails honestly, naming pairing in KDE Connect
with the phone app first); the same plugin must also be on in
KDE Connect on the phone; Handoff is file/link sharing to a
paired device via the share plugin, not app-state handoff; a
failed/absent daemon restart leaves the written config to apply
at KDE Connect's next start.
Still honestly pending: Use watch/phone to unlock, AirPlay
receiver rows, AutoFill passkeys/cards/contact/verification
codes, dictation/voice/switch/head-pointer/live captions,
trackpad click pressure/force click, snapper exclude folders,
app-state handoff (no consumer).
Verification: tests/run-kdeconnect-test.sh 24/24 (temp
XDG_CONFIG_HOME, stubbed pgrep/systemctl: no-device refusal,
absent-key defaults, off/on per plugin, other keys preserved,
non-device folder ignored, certificate-only device, 2-device
aggregate + write-all, restart attempted only while kdeconnectd
runs); glass-settings builds clean (one pre-existing
settingsbackend capture warning); qmllint Input+Personal 2
warnings, identical to the known baseline (callLater,
importWallpaper toString), none new. Not verified against a real
paired phone/kdeconnectd in this sandbox — plugin key names
follow KDE Connect's `<plugin>Enabled` convention and still owe
a real-device check.

AirPlay receiver pass: the three AirPlay rows are real over a
systemd user unit (glass-airplay) running UxPlay. Allow-from
maps to UxPlay -restrict (only device IDs with allow lines in
~/.uxplayrc; empty list blocks everyone) vs unrestricted on
this network (UxPlay has no peer-to-peer "Everyone" mode, so
that option is gone rather than faked). Require-password maps
to -pin, a one-time PIN printed to the service journal.
UxPlay is AUR-only on Arch (profile carries a commented note,
mkarchiso cannot pull it), so enabling without it installed
fails honestly naming that. The unit file stores allow/PIN
while off; changing them while on restarts the service.
Verification codes row now counts TOTP entries in the
Passwords vault (count only). Still honestly pending: Use
watch/phone to unlock, AutoFill passkeys/cards/contact/
verification-code filling, dictation, trackpad click
pressure/force click, snapper exclude folders.
Verification: tests/run-airplay-test.sh 23/23 (stub systemctl
state + stub uxplay removed/restored); syntax-only compile
clean; qmlformat parse ok on touched panes, qmllint only
pre-existing missing-import noise. Not verified against a
real iPhone/Mac AirPlay client or a real uxplay install —
that check is still owed on hardware.

## Dec 19, 2026 — pending info rows become real detection (Task A)

Six of the seven `def="Backend pending"` info rows in
Team1PersonalPane/Team1InputPane are now `realInfo` backed by
`PersonalInput` (pending info rows: 7 → 1). No fakes: each row
reports what is actually on this computer and names what does
not exist.

- **General > Startup Disk > Target disk mode** reads
  `/sys/class/udc`: absent/empty says no USB gadget controller
  and the disk cannot be shared; a present controller is named
  and explicitly not claimed as a working/configured target
  disk mode (no gadget is configured here).
- **General > Vision Care & Warranty > Check coverage… /
  Repair & service options** read the same proof-of-purchase
  file in `Documents/Vision Care` as the coverage row, plus
  hostname and the DMI serial, and state that no Vision Care
  backend or service network exists — cover is not verified,
  and repair goes through the seller/manufacturer with the
  proof + serial.
- **General > AutoFill & Passwords > Set up AutoFill…** is a
  summary read back from the shared store
  (`customize/autofill-*`: manager, passkeys/cards/contact,
  verification-code policy, plus the real kwalletrc passwords
  toggle); changing a toggle/picker re-reads it immediately.
  The **Password manager** picker is now respected by
  **Open Passwords…** (and the Passwords & Keys
  import/export/security rows sharing that action): Glass
  Passwords launches `glass-passwords` when installed and
  fails honestly, with no silent fallback, when it is not;
  System keyring opens kwalletmanager/seahorse/gnome-secrets
  as before. Passkey/card/contact filling still has no
  consumer and per-app AutoFill choices are not implemented —
  the row detail says so.
- **Passwords & Keys > Share passwords with family / groups**
  states the vault is per-user and nothing is shared, and
  counts other local accounts from `/etc/passwd`
  (uid ≥ 1000, nobody and the current user excluded).
- **Accessibility > Accessibility Shortcut > Shortcut**
  describes the mechanism the shell actually implements:
  Search › "Open Accessibility Shortcuts", plus the menu-bar
  Accessibility icon when that Menu Bar row is on (read from
  the shared store). No triple-press power key or
  Option–Command–F5 binding exists, and the row says so
  instead of claiming one.

Still honestly pending: the last pending info row, Backup >
Exclude folders… (snapper snapshots the whole root volume),
plus the labelled pending toggles/pickers (AutoFill
passkeys/cards/contact/verification-code filling, voice
control/head pointer/live captions/dictation, headphone
accommodations, fn-key rows, watch/phone unlock, trackpad
click pressure/force click, Spaces MRU, minimise-into-icon /
hold-Option tiling, Contacts/Reminders/Notes sync checks).
Verification: tests/run-pending-info-test.sh 22/22 (fixture
UDC/DMI/passwd/proof trees, shared-store edits re-read,
stub glass-passwords/kwalletmanager6 markers incl. absent-
binary and unknown-manager honest failures with no fallback);
glass-settings builds clean in build/glass-settings (no
compiler warnings); qmllint on Team1PersonalPane +
Team1InputPane shows only the 2 known baseline warnings
(Qt.callLater, QUrl toString), none new. Not verified on
hardware with a real USB gadget controller — presence
detection is fixture-tested only, and no target-disk gadget
is configured by this pass.

## Dec 19, 2026 — pending toggles/checks wired (10 rows)

Pending-detail rows 14 → 5 (detail mentions "backend pending"
or "shell integration pending"). No fakes: missing tools fail
with their names, writes settle on a re-read, and every row
states what its backend does not do.

- **Internet Accounts > Contacts / Notes checks** write a
  vdirsyncer pair (CardDAV / CalDAV VJOURNAL) into
  `~/.config/vdirsyncer/config` plus an hourly
  `glass-dav-sync` user timer. The password is fetched from
  the system keyring via secret-tool (never collected here);
  first-run `vdirsyncer discover` is the user's, and the
  status says so. Glass Contacts/Notes do not read the synced
  folder yet — rows say that too. Missing vdirsyncer or
  secret-tool fails before anything is written.
- **Internet Accounts > Reminders check** writes the Glass
  Calendar account: Calendar syncs VTODO with VEVENT, so
  reminders sync there. Glass Reminders does not read them
  yet and the row/status say so.
- **Accessibility > Live captions** is a user service
  (`glass-live-captions`) recording the default sink's
  monitor in ~6s chunks with parec, transcribing on-device
  with whisper-cli + a ggml model (shell dictation
  convention) and showing each chunk as a replacing
  notification. Captions lag by a chunk; missing
  whisper-cli/model/parec/pactl/notify-send fails honestly.
- **Accessibility > Head pointer** is eviacam autostart +
  immediate launch; absent eviacam or no camera fails
  honestly.
- **AutoFill > Credit cards** writes the browser's own
  switch: Firefox `extensions.formautofill.creditCards.enabled`
  in each profile's user.js and Chromium/Chrome
  `autofill.credit_card_enabled` in Preferences. No profile
  found fails honestly; applies at next browser start. The
  AutoFill summary now reads cards from the profiles.
  Passkeys still have no consumer and stay pending.
- **Backup > Exclude folders** is real detection: only
  folders on their own Btrfs subvolume are left out of a
  snapper root snapshot; the row lists the subvolume
  mountpoints `/proc/mounts` reports. This was the last
  `def="Backend pending"` info row.
- **Advanced > Diagnostics & usage data** installs a weekly
  timer writing a local report (system, failed units, recent
  journal errors, disk/memory) to Documents/Vision
  Diagnostics, first report immediately. Nothing is
  uploaded; no sender exists and the row/summary say so.
- **Family > Location sharing** (both rows) installs a
  15-minute timer asking GeoClue (`geoclue-where-am-i`) for
  a fix and writing `/var/lib/vision/family/<user>/location.json`
  (shared directory created once via pkexec, file
  world-readable) so other local accounts can read it. No
  cloud family service; turning it off deletes the file.
- **Family > Purchase / Subscription sharing** are daily
  timers writing `purchases.json` (user Flatpak app library)
  / `subscriptions.json` (user Flatpak remotes) beside the
  location file; Store's Installed page lists other
  accounts' shared entries (Find / Add source). Vision apps
  are free and no paid subscription service exists; the
  rows say so. Off deletes the shared file; no flatpak
  fails honestly.
- **AutoFill > Passkeys** writes Firefox's WebAuthn switch
  (`security.webauth.webauthn` in each profile's user.js);
  off also stops security-key sign-in in Firefox and the
  row says so. Chromium has no equivalent profile switch,
  so Chromium-only fails honestly. The AutoFill summary
  reads passkeys from the profiles now.
- **Keyboard > Modifier Keys > Function (fn)** is a managed
  keyd config (`/etc/keyd/vision-fn.conf` via pkexec):
  Control = `fn = leftcontrol`, No Action = `fn = noop`,
  Function removes the file. keyd ships in the profile and
  is enabled only when a mapping is chosen; absent
  keyd/pkexec fails honestly. Firmware-only fn keys are
  unaffected and the row says so.
- **Desktop & Dock > Hold Option while dragging to tile**
  is shell-enforced: the user's KWin edge-tiling choice is
  parked and `ElectricBorderTiling` follows Option held/
  released on a readable evdev keyboard (input group);
  row off restores the parked choice. Default changed to
  off so edge tiling keeps working as before until chosen.

Still honestly pending: none — the last five
"backend pending" rows are wired above.
Verification: tests/run-pending-wired-test.sh 47/47 (fixture
profiles/mounts/camera/var/etc tree, stateful systemctl
stub, stub tools removed for absent-tool failures,
vdirsyncer config + timer contents, shared family files,
first diagnostics report, passkey/fn writes);
tests/run-pending-info-test.sh 30/30; shell
tests/run-consumer-test.sh 109 checks (hold-Option
park/hold/release/restore); glass-store builds; qmllint on
the touched panes shows only baseline missing-import
noise. Not verified on hardware with a real DAV server,
camera, GeoClue fix, whisper model, keyd grab or KWin
drag — those paths are stub/fixture-tested only.

Security batch561: the GLASS_SETTINGS_*_ROOT fixture roots
(etc/sys/proc/dev/var/share/zoneinfo) and
GLASS_SETTINGS_PROC_MOUNTS are harness-only — honoured only
with GLASS_SETTINGS_TEST_HARNESS=1 (plus the existing
temp/home allowance), inert from leaked session env in
production. Proof: tests/run-rootgate-test.sh.
