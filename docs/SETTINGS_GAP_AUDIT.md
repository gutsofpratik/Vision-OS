# Settings completeness audit (Dec 18, 2026)
Vs deep-parts/08-settings-tree.md + Pratik refs. NO ISO.
## Was missing, now implemented (UI + persisted prefs, honest backend labels)
- Panes absent entirely: VPN, Family, Apps (installed/defaults/startup/removable), Passwords & Keys, Trackpad, Devices (continuity/cameras), Security (Firewall/stealth/LUKS/recovery/app-source/USB/lockdown), Advanced (developer/diagnostics/export/import/history/profiles/reset).
- General dead NavRows expanded: Date & Time, Language & Region, Login Items, Sharing (file/screen/SSH/media/printer/internet, all off), Startup Disk, Backup (Time-Machine-class), + Nearby Sharing, Transfer or Reset, Device Management.
- Search-to-row: +21 rows (vpn/family/apps/passwords/trackpad/devices/security/advanced/sharing/backup/datetime/language/login/startup/privacy-camera/notifications/keyboard/printers), Hinglish keys included.
- Sidebar 23 -> 31 panes, ref order kept.
## Still backend-pending (labelled in UI, not faked)
VPN import/tunnel+kill-switch enforcement, Family accounts, per-app page/permissions/defaults enforcement, keyring vault, libinput trackpad, continuity pairing, firewalld/LUKS status, diagnostics/export/reset, Sharing services, scheduled backup, login-items list.
## Conscious omissions
Wallet/payment, Game Center (no payment/social account v1); fax/dial-up legacy.
## Verify
Compile OK Qt6.4.2, qmllint 0 warnings, 18 screenshots dark+light screenshots/settings-missing/.

## Landed Dec 19, 2026 (Personal/Input/System pending reduction)
- Menu Bar controls live in the shell: Focus name, Display
  (brightness), Now Playing (MPRIS, click play/pause),
  Accessibility shortcuts, input-menu layout code (Keyboard),
  fast-user menu (Icon/Full name/Account name/Off + Show when
  active; one unified key across Menu Bar/Lock Screen/Users).
- Lock Screen: custom lock message text (editable row, shell
  renders it under the clock; empty = default notice).
- Advanced: settings history recorded locally on every
  pref/shared change (coalesced, secret-named keys excluded)
  with Undo last change; diagnostics payload row shows exactly
  what would be sent (opt-in flag only, nothing collected, no
  sender yet).
- "Backend pending" mentions in the three panes: 282 -> 269.
  Still pending there, honestly labelled: a11y hover/voice/
  switch/type-to-speak, appearance icon/folder/scrollbar,
  Nearby/Stage/Mirroring/Backup menu items, Dock recents/
  Stage/Spaces, Search categories, notification summary/
  sharing previews, keyring vault, continuity pairing,
  trackpad/mouse gestures, dictation, Screen Time limits,
  Family accounts, privacy-cap portal, firewall block-all/
  per-app, screensaver style, sound-effects output device,
  reset/transfer. No faking.

## Landed Dec 19, 2026 (1653 chunk: Connect/Personal/Input + Monitor)
- Connect (pending mentions 25 -> 19): Ask-to-join networks
  (systemd user timer + notify/Join action), VPN disconnect
  on lock/switch (logind Lock watch), optimised charging
  80% cap (sysfs + udev persist), screen sharing
  (gnome-remote-desktop/wayvnc unit), remote management
  (Cockpit socket). Absent packages/hardware error honestly.
- Personal/Input (90+63 -> 81+54): hover text, sidebar icon
  size, scroll bars (new GlassScrollBar), click-wallpaper
  reveal, animated-image autoplay gate, related/web search,
  encrypted-volume search, auto brightness (IIO), summary
  schedule delivery; keyboard nav, capitalise/double-space/
  smart punctuation, text replacements editor+expansion,
  cast discovery, automation counts, vault-manager open.
- Activity Monitor: per-tab column chooser + persistence,
  new State/Parent PID/Errors/Dropped/MTU/Link columns,
  numeric sorting everywhere.
- Verified: glass-settings + glass-shell full builds clean,
  monitor build + columns harness 94/94, qmllint import-path
  noise only. Hardware/ISO proof still owed; remaining
  pending rows stay labelled, nothing faked.
