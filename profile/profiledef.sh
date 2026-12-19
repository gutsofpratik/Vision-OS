#!/usr/bin/env bash
# Vision OS Archiso profile definition.
# Based on the structure of Arch's official releng profile (archiso package).
# shellcheck disable=SC2034  # variables are consumed by mkarchiso

iso_name="visionos"
iso_label="VISIONOS_$(date +%Y%m)"
iso_publisher="Vision OS <https://openhorizonlab.org>"
iso_application="Vision OS Live/Rescue CD"
iso_version="$(date +%Y.%m.%d)"
install_dir="glassos"
buildmodes=('iso')
bootmodes=('bios.syslinux.mbr' 'bios.syslinux.eltorito'
           'uefi-x64.systemd-boot.esp' 'uefi-x64.systemd-boot.eltorito')
arch="x86_64"
pacman_conf="pacman.conf"
airootfs_image_type="squashfs"
# zstd: xz took ~60min on capped build CPU; zstd builds in minutes, ISO slightly larger
airootfs_image_tool_options=('-comp' 'zstd' '-Xcompression-level' '15' '-b' '1M')
file_permissions=(
  ["/etc/shadow"]="0:0:400"
  ["/root"]="0:0:750"
  ["/root/customize_airootfs.sh"]="0:0:755"
  ["/usr/local/bin/glass-session"]="0:0:755"
  ["/usr/local/bin/glass-session-shell"]="0:0:755"
  ["/usr/local/bin/glass-installer-autostart"]="0:0:755"
  ["/usr/local/bin/glass-installer-root"]="0:0:755"
)
