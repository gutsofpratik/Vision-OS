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
