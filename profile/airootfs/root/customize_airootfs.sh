#!/usr/bin/env bash
# Runs inside the airootfs chroot during mkarchiso (archiso hook).
set -euo pipefail

# Live user: passwordless autologin via SDDM, sudo for rescue/testing.
# This is a live session only — the future installer creates the real user.
# render: /dev/dri/renderD* for VAAPI/Vulkan compute (Camera/Music
# ffmpeg backend, Store/Wine lanes) without relying on seat ACLs.
# No "input" group (security batch29 P2): persistent evdev
# keylog surface. KWin input comes from logind seat control;
# shell evdev readers use the seat ACL (uaccess) of the active
# session and degrade honestly without it.
for g in wheel audio video render storage network bluetooth lp lpadmin scanner; do
  getent group "$g" >/dev/null || groupadd "$g"
done
if ! id glass >/dev/null 2>&1; then
  useradd -m -G wheel,audio,video,render,storage,network,bluetooth,lp,lpadmin,scanner -s /bin/bash glass
fi
passwd -d glass
# Lock root: empty root password = passwordless TTY root login.
passwd -l root
sed -i 's/^# %wheel ALL=(ALL:ALL) ALL/%wheel ALL=(ALL:ALL) ALL/' /etc/sudoers
grep -Eq '^%wheel ALL=' /etc/sudoers
visudo -c >/dev/null

# Locale + timezone defaults (India-first, matching the prototype).
# locale.gen lists en_IN without the codeset suffix ("#en_IN UTF-8"),
# unlike en_US.UTF-8 — a sed anchored on "en_IN.UTF-8" matches
# nothing, locale-gen then never builds the LANG=en_IN.UTF-8 that
# airootfs/etc/locale.conf asks for, and the session silently falls
# back to C. Uncomment either spelling, then prove both generated.
sed -i -E 's/^#(en_IN(\.UTF-8)?[[:space:]])/\1/' /etc/locale.gen
sed -i -E 's/^#(en_US\.UTF-8[[:space:]])/\1/' /etc/locale.gen
grep -Eq '^en_IN(\.UTF-8)?[[:space:]]+UTF-8' /etc/locale.gen
grep -Eq '^en_US\.UTF-8[[:space:]]+UTF-8' /etc/locale.gen
locale-gen
ln -sf /usr/share/zoneinfo/Asia/Kolkata /etc/localtime

# Services for the live session.
systemctl enable NetworkManager.service
systemctl enable bluetooth.service
systemctl enable sddm.service
# Settings firewall rows drive firewalld; enable it so they work
# live. The installed system does NOT inherit this (pacstrapped
# target): the installer pacstraps + enables firewalld itself.
systemctl enable firewalld.service
# KDE Connect pairing + mDNS/AirPrint discovery are first-party
# features; the public zone would otherwise block both silently.
firewall-offline-cmd --zone=public --add-service=kdeconnect >/dev/null
firewall-offline-cmd --zone=public --add-service=mdns >/dev/null
# Printers pane expects cups.service running; power profiles pane
# expects power-profiles-daemon (both socket/dbus activated otherwise
# only on first use, which the panes report as not running).
systemctl enable cups.service
systemctl enable power-profiles-daemon.service
systemctl enable cpupower.service
# .local/mDNS + AirPrint/cast discovery; resolved for resolvectl rows.
systemctl enable avahi-daemon.service
# WWAN + disks + user accounts: packages are installed for Settings
# rows (modemmanager/accountsservice/udisks2 in packages.x86_64) but
# nothing enabled them, so the panes read them as not running until
# a D-Bus call happened to activate them. All three units ship an
# [Install] section (udisks2/accounts-daemon want graphical.target),
# so enable is safe under set -e. geoclue stays D-Bus-activated only
# (its unit has no [Install]; enabling it would fail the build).
systemctl enable ModemManager.service
systemctl enable udisks2.service
systemctl enable accounts-daemon.service
systemctl enable systemd-resolved.service
# Live pacman keyring if the image lacks one (Store update checks).
systemctl enable pacman-init.service
# Keep the shipped mirrorlist fresh; without this the live system
# keeps the single geo mirror forever.
systemctl enable reflector.timer
# Correct clock for TLS/pacman signatures even if the RTC drifted;
# weekly SSD TRIM and pacman cache pruning on the installed system
# (enablement is inherited from the live image). All three are
# stock systemd/pacman-contrib units, no custom code.
systemctl enable systemd-timesyncd.service
systemctl enable fstrim.timer
systemctl enable paccache.timer
# resolved stub so resolvectl rows and NM DNS agree.
# In container/CI builds /etc/resolv.conf is a bind mount (ln: Device
# or resource busy) and set -e would kill mkarchiso; tmpfiles.d
# creates the stub symlink at boot instead (vision-resolv.conf).
ln -sf /run/systemd/resolve/stub-resolv.conf /etc/resolv.conf || true
# First-party user daemons (Calendar alerts, Clock alarm/timer ring,
# Reminders notifications): their packages ship user presets for new
# accounts, but the live user is created here in the chroot, so enable
# explicitly for that account (per-user symlink: `systemctl --user
# disable` still opts out). Guarded: unit absent = app not in ISO.
if id glass >/dev/null 2>&1; then
  wants=/home/glass/.config/systemd/user/default.target.wants
  mkdir -p "$wants"
  for unit in glass-calendard.service glass-alarmd.service glass-remindd.service \
              pipewire.socket pipewire-pulse.socket wireplumber.service \
              gnome-keyring-daemon.socket xdg-user-dirs-update.service; do
    if [ -f "/usr/lib/systemd/user/$unit" ]; then
      ln -sf "/usr/lib/systemd/user/$unit" "$wants/$unit"
    fi
  done
  chown -R glass:glass /home/glass/.config
fi
# VM guest agents (guarded: unit absent = package dropped).
for unit in vmtoolsd.service qemu-guest-agent.service; do
  if [ -f "/usr/lib/systemd/system/$unit" ]; then
    systemctl enable "$unit"
  fi
done
systemctl set-default graphical.target
# Firmware metadata refresh (LVFS); applying updates stays a
# deliberate user action in Settings/Store, never silent.
if command -v fwupdmgr >/dev/null 2>&1; then
  systemctl enable fwupd-refresh.timer
fi

# Snapper root config + timeline/pre-post.
# The "root" config ships statically (airootfs/etc/snapper/configs/root,
# registered in airootfs/etc/conf.d/snapper, pre/post via snap-pac +
# airootfs/etc/snap-pac.ini). Do NOT run `snapper -c root create-config /`
# unconditionally here: this chroot's "/" is the mkarchiso build tree,
# not the installed Btrfs "@" subvolume, so create-config would fail the
# build (set -e) or create a stray .snapshots subvolume in the tree.
# Only create it if the shipped config is missing AND "/" really is
# Btrfs (e.g. this script reused on an installed system).
if command -v snapper >/dev/null 2>&1; then
  mkdir -p /etc/snapper/configs /etc/conf.d
  if [ ! -f /etc/snapper/configs/root ] \
     && [ "$(stat -f -c %T / 2>/dev/null || true)" = "btrfs" ]; then
    snapper --no-dbus -c root create-config /
  fi
  # Register "root" for snap-pac + timeline/cleanup if not already listed
  # (create-config does this itself; the shipped conf.d already has it).
  if ! grep -Eq '^SNAPPER_CONFIGS="[^"]*\broot\b' /etc/conf.d/snapper 2>/dev/null; then
    printf 'SNAPPER_CONFIGS="root"\n' >> /etc/conf.d/snapper
  fi
  # Mountpoint for the installer's "@snapshots" subvolume; on the live
  # ISO it stays an empty directory and the conditioned timeline/
  # cleanup units skip (see etc/systemd/system/snapper-*.service.d/).
  mkdir -p /.snapshots
  chmod 750 /.snapshots
  # Hourly timeline snapshots + retention cleanup. Enabled here so the
  # installed system inherits them; harmless on live (conditioned off).
  systemctl enable snapper-timeline.timer
  systemctl enable snapper-cleanup.timer
fi

# Flathub remote pre-registered (apps install in-session, not baked in).
# The Store works in --user scope, so the remote must exist for the
# live user, not just system-wide: this script runs as root in the
# mkarchiso chroot, where a bare `--user` add would register Flathub
# for root (invisible to the Store) and a `--system` add without the
# repo URL fails outright under `set -e`. Register both properly.
if command -v flatpak >/dev/null 2>&1; then
  flatpak remote-add --system --if-not-exists flathub \
    https://dl.flathub.org/repo/flathub.flatpakrepo
  if id glass >/dev/null 2>&1; then
    runuser -u glass -- env HOME=/home/glass flatpak remote-add \
      --user --if-not-exists flathub \
      https://dl.flathub.org/repo/flathub.flatpakrepo
  fi
fi
