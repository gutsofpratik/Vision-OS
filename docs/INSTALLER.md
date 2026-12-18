# Vision OS installer — custom macOS-style GUI (built)

Status: **custom installer built** (`apps/glass-installer`, NOT
Calamares/archinstall). Flow: Language → Welcome (privacy + license,
agree) → Disk Utility (erase/add/delete/resize/merge partitions,
guarded) → Account (name/username/password/hint/avatar) → Region
(timezone/language/keyboard) → Summary → Installing (percent +
remaining + step log) → Done. Dry-run is default; real operations
need root + typed ERASE; live/system disk is refused. VM-disk test
still required before any real target. Never Pratik's main drive
without explicit approval.

# Vision OS installer — design (not built)

Status: **design only. There is no installer in v0.1, by design.** The live
ISO is for VM testing, then USB live-boot. Nothing installs to any drive
until this design is implemented, VM-tested, and Pratik explicitly approves
an install target. **Never install to Pratik's main drive without that
explicit approval** — this rule outranks convenience, demos, and deadlines.

## Decision: Calamares first, custom later (maybe)

| | Calamares | Custom Qt/QML installer |
|---|---|---|
| Partitioning | battle-tested KPMCore, resize/alongside/erase/manual | we'd write disk code ourselves — highest-risk code in an OS |
| LUKS | supported, incl. alongside flows | must implement + audit |
| Bootloader | systemd-boot/GRUB modules exist | must implement per-firmware |
| Look | QML theming possible, but reads "Linux installer" | full macOS-first glass flow (welcome → disk → user → done) |
| Maintenance | upstream fixes disk edge cases | every new NVMe/controller quirk is ours |
| Risk | medium (theming limits) | high (data loss is the failure mode) |

**v0.2: Calamares**, themed with glass-ui tokens as far as its QML allows,
with our own welcome/finish pages. Disk operations are the one place
"original code" loses to "code that has survived a million installs."
Revisit a custom front-end only after Calamares installs are boringly
reliable in VM + USB tests; even then, keep Calamares/KPMCore as the
partitioning backend under a glass UI rather than writing disk code.

## Non-negotiable safety rules

1. **VM first, USB live second, install last.** `docs/TESTING_VM.md`
   checklist passes → USB live boot on target hardware → only then an
   install, and only to a target Pratik names explicitly.
2. **Erase is never the default.** Default = "Install alongside" when a
   resizable OS is detected, else manual. Erase requires typing the disk
   model/size confirmation and shows exactly what will be destroyed.
3. **Show the plan before touching anything:** a plain-language summary
   screen (disk, partitions created/resized, bootloader entry, encryption
   on/off) with a "copy this plan" button. No silent steps.
4. **Refuse ambiguous disks:** if a disk has partitions the installer
   cannot identify, or BitLocker/unknown encryption is present, stop and
   explain — never guess. Windows Fast Startup/hibernation detected →
   refuse resize until it's off, with instructions.
5. **No install from a session that failed hardware checks** (no network
   driver, no GPU modeset): warn loudly, offer live-only.
6. **Recovery path ships with the install:** the USB stays a rescue
   medium; installer writes a `glass-recovery` boot entry and documents
   snapshot rollback before first reboot.

## Disk layout (target)

- GPT, UEFI-first (systemd-boot). Legacy BIOS: best-effort, labelled.
- ESP 1 GiB FAT32 (shared with Windows when alongside — never reformatted
  in alongside mode; only a new boot entry is added).
- Root: **Btrfs** with subvolumes `@` (root), `@home`, `@snapshots`,
  `@var_log`, `@var_cache` — so snapshots roll back the system without
  touching user files.
- Swap: zram by default (32 GB RAM target hardware); swapfile only if
  hibernation is requested, sized and explained.
- **LUKS2** full-disk encryption offered on erase/manual, on by default
  for erase installs on laptops, optional-but-recommended on desktops.
  Passphrase strength meter, recovery-key generation printed/shown once
  with "store this offline" warning. No escrow, no cloud key upload —
  ever. Forgotten passphrase + no recovery key = data gone; say so
  plainly before encrypting.

## Snapshots & rollback

- snapper-style automatic snapshots: pre/post every package transaction,
  daily, and before system updates; keep policy (e.g. 5 hourly / 7 daily /
  4 weekly) with disk-usage cap shown in Settings → Backup.
- Boot menu lists snapshots; booting one offers "restore this snapshot"
  (the monthly restore-drill idea from the prototype Backup app applies
  to the real system too).
- Updates are atomic-ish: snapshot → update → health check on next boot
  (shell up, network up) → auto-offer rollback if the check fails.
- `@home` is never rolled back by a system restore. User-data backup is
  a separate, labelled thing (prototype Backup app → real backend later).

## Dual-boot safety (Windows alongside)

- Detect Windows (ESP + NTFS + BCD), never modify the Windows partition
  beyond a user-approved shrink done by KPMCore; recommend shrinking from
  inside Windows first and say why.
- systemd-boot chainloads Windows Boot Manager; Vision OS entry is added,
  Windows entry untouched. Uninstall = delete Glass partitions + boot
  entry; document it in the installer finish page.
- Clock: set RTC to UTC and tell Windows users about the
  `RealTimeIsUniversal` registry fix instead of silently flipping their
  clock.
- Secure Boot: plan is shim + signed kernel/modules (MOK enrolment flow
  explained in-installer). Until signing exists, installer must detect
  Secure Boot and explain the choice honestly — never "just disable it"
  without saying what that means. NVIDIA open modules + DKMS signing is
  part of this work, not an afterthought.

## First-run (OOBE) after install

macOS-first flow, original artwork: welcome/language (English / हिन्दी /
मराठी / Hinglish) → Wi-Fi → user account (no forced online account, ever)
→ appearance (dark/light, Clear/Tinted) → compatibility lanes explainer
(Flatpak/Waydroid/Wine/Darling with honest limits) → done. Skippable
steps stay skippable; no ads, no upsells, no dark patterns — the Windows
refusals from the mega-study apply to our own installer too.

## Milestones

1. v0.1 (now): live only, no installer. VM checklist.
2. v0.2: Calamares in ISO, VM installs (erase + alongside-Windows VM +
   LUKS) pass a written checklist; snapshot rollback proven in VM.
3. v0.3: USB live on Pratik's PC (i7-14700 / RTX 5070 / 1440p), hardware
   report; install only to a spare drive/partition he names.
4. Later: Secure Boot signing, custom glass front-end decision, recovery
   partition.

## Update Dec 18 2026 — custom installer built (Pratik's order)

Pratik ordered a custom macOS-style GUI installer, NOT Calamares/
archinstall. Built: `apps/glass-installer` (GlassWindow, Recovery
grammar: Welcome/language → Disk → Account → Time Zone → Summary →
Installing → Done), packaged `packaging/glass-installer`, in the ISO
profile with live-session autostart.

Engine (`src/backend.cpp`): lsblk disk enumeration with hard refusals
(live/system disk via /proc/mounts incl. /run/archiso, read-only,
<16 GiB), GPT 1 GiB ESP + Btrfs (@/@home/@snapshots/@var_log/
@var_cache, zstd), pacstrap from live config ([visionos] repo),
genfstab, locale/timezone/hostname, mkinitcpio systemd hooks, useradd
wheel + chpasswd via stdin (password never in argv/log), systemd-boot
Vision + Vision Recovery entries, enable sddm/NetworkManager/
timesyncd/fstrim.

Safety: dry-run default (simulates, logs exact commands, writes
nothing); real install requires root + typed `ERASE` + fresh disk
re-check. Erase-only in v1 — alongside/resize/LUKS are future work,
labelled, never faked. VM test gate still applies before any real
disk: install to a VM disk first, boot it, then USB live, then a
target Pratik names. Never his main drive without explicit approval.
