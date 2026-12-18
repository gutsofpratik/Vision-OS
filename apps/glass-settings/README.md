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
  Known gap: nmcli takes the password as an argument, briefly visible
  in the process list; the fix is a NetworkManager D-Bus secret agent.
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
