# glass-disks — Disk Utility

Status: **redesigned 2026-12-18 to Pratik's Disk Utility reference;
targeted compile (Qt 6.4.2, against `build/prefix` glass-ui) +
qmllint 0 warnings + offscreen screenshots dark/light
(`iso/screenshots/disk-utility-{dark,light}.png`) verified.
Arch/VM session test still pending; live mount/unmount/SMART depend
on udisksctl/smartctl being present and label themselves when not.**

Reference grammar, Glass naming: toolbar View + Disk Utility title +
circle actions with labels (Volume +/−, First Aid, Partition,
Erase, Restore, Unmount, Info); sidebar tree Internal/External →
physical disk → Volumes → volume rows with blue selected pill
(snapshot/data/installer/recovery roles shown only when the real
label/mount says so — never invented); content drive icon, bold
volume name, format/role/model subtitle, capacity box with
shared-by count, segmented Used/Other Volumes/Free usage bar with
legend, and a two-column details grid (mount point, type, capacity,
owners, available, connection, used, device, UUID/health when real).

Real data only: /proc/mounts + statvfs merged with lsblk
(parent disk, label, model, transport, UUID, unmounted filesystems).
Volume + mounts an unmounted volume for real; Unmount runs
udisksctl/gio/umount with verbatim errors; First Aid reads SMART via
smartctl only. Partition/Erase/Restore/Add/Delete Volume ask for
confirmation first and are then refused by the backend — system
volumes outright, others as not-available — so nothing destructive
is ever executed from this app.

Build order: `glass-ui` first, then this package
(`packaging/glass-disks/PKGBUILD`).

Polish only (2026-12-18, apps8 team5; approved layout untouched):
sidebar slide, Info grid expand/collapse, selection crossfade,
toolbar press/hover motion, both usage-bar segments animated.
Compile + qmllint 0; screenshots `apps8/team5/disks-{dark,light}.png`.
Team 3 audit (2026-12-18): bind-mount dedupe no longer drops Btrfs
subvolumes sharing a device (/ vs /home — subvol= is part of the
dedupe key); disk tools get stdin from /dev/null. Still missing:
lsblk refresh blocks the UI thread (5 s timeout), no cancel/timeout
on mount/unmount/SMART jobs, Partition/Erase/Restore/Add/Delete
Volume remain refused by design.

Async refresh + job control (2026-12-18, app-depth chunk): lsblk no
longer blocks the UI thread — refresh rebuilds instantly from
/proc/mounts with cached lsblk data, fresh lsblk merges in when it
lands (5 s kill timeout, last-good data kept on failure, quiet
"Refreshing…" in the status bar). Mount/unmount/eject jobs time out
at 120 s (SMART 30 s) and can be cancelled from the status bar; a
timed-out/cancelled job reports that the tool may already have
acted and refreshes state instead of claiming an outcome. Tool
start failure no longer leaves SMART stuck on "Reading…"; quitting
mid-job stops child processes. Verified:
tests/run-backend-test.sh 11/11 PASS (real /proc/mounts + lsblk,
fake sleeping smartctl for cancel). Still missing by design:
Partition/Erase/Restore/Add/Delete Volume remain refused.

Volume actions + keyboard (Dec 19, 2026, app-depth chunk):
right-click a sidebar volume for Open in Files (mounted only —
unmounted is disabled with the reason, never mounted implicitly),
Mount/Unmount, Eject (removable only; the backend eject path
previously had no UI), First Aid, and Copy Mount Point / Device /
Volume UUID / Volume Info (plain-text summary from the backend;
unreported fields are disabled with "Not reported", and a missing
clipboard is reported instead of claiming a copy). Up/Down walk
the volume selection, Return opens the selected mounted volume,
Ctrl+R refreshes, Ctrl+I toggles Info; shortcuts yield to the open
menu and focused toolbar actions. Sidebar volume rows carry
accessible names/selection. Harness: backend suite now also covers
reveal/copy/info refusals (15 checks). Still refused by design:
Partition/Erase/Restore/Add/Delete Volume.

Polish pass (Dec 19, 2026, team 2): sidebar selection is the quiet
grey pill (SidebarItem grammar) at canonical row height/radius,
Unmount uses a drawn eject glyph (was the download arrow), toolbar
actions desaturate when disabled with token press scale, title
elides before the action row, capacity/usage/detail geometry on
Theme tokens, dialog copy names Disk Utility.
