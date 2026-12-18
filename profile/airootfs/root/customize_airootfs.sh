#!/usr/bin/env bash
# Runs inside the airootfs chroot during mkarchiso (archiso hook).
set -euo pipefail

# Live user: passwordless autologin via SDDM, sudo for rescue/testing.
# This is a live session only — the future installer creates the real user.
for g in wheel audio video storage network bluetooth; do
  getent group "$g" >/dev/null || groupadd "$g"
done
if ! id glass >/dev/null 2>&1; then
  useradd -m -G wheel,audio,video,storage,network,bluetooth -s /bin/bash glass
fi
passwd -d glass
passwd -d root
sed -i 's/^# %wheel ALL=(ALL:ALL) ALL/%wheel ALL=(ALL:ALL) ALL/' /etc/sudoers

# Locale + timezone defaults (India-first, matching the prototype).
sed -i 's/^#en_IN.UTF-8/en_IN.UTF-8/' /etc/locale.gen
sed -i 's/^#en_US.UTF-8/en_US.UTF-8/' /etc/locale.gen
locale-gen
ln -sf /usr/share/zoneinfo/Asia/Kolkata /etc/localtime

# Services for the live session.
systemctl enable NetworkManager.service
systemctl enable bluetooth.service
systemctl enable sddm.service
systemctl set-default graphical.target

# Flathub remote pre-registered (apps install in-session, not baked in).
if command -v flatpak >/dev/null 2>&1; then
  flatpak remote-add --system --if-not-exists flathub
  flatpak remote-add --user --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo || true
fi
