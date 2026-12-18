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
