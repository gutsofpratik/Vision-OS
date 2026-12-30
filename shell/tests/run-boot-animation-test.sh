#!/bin/sh
# Boot animation + hidden menu (Pratik, Dec 26 2026):
# glass-shell.install _sync_boot_animation migrates an
# EXISTING install (verbose cmdline, timeout 3 menus, no
# plymouth hook) to quiet+splash / timeout 0 / hidden GRUB,
# idempotently; recovery stays verbose; SystemDialog carries
# no Vision logo; the Plymouth logo slot is a transparent
# white eye mark (Pratik's file, Dec 26; never redesigned).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(dirname -- "$(dirname -- "$here")")
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
dest="$work/dest"; defaults="$work/defaults"
mkdir -p "$dest/etc/mkinitcpio.conf.d" "$dest/boot/loader/entries" \
         "$dest/boot/grub" "$defaults/etc/plymouth"
# Pre-Dec-26 installed state, verbatim shapes.
printf '%s\n' 'HOOKS=(base systemd microcode modconf kms keyboard sd-vconsole block filesystems fsck)' \
  > "$dest/etc/mkinitcpio.conf.d/vision.conf"
printf '%s\n' 'default vision.conf' 'timeout 3' 'console-mode keep' \
  > "$dest/boot/loader/loader.conf"
printf '%s\n' 'title Vision' 'linux /vmlinuz-linux' \
  'initrd /initramfs-linux.img' \
  'options root=PARTLABEL=VISION_ROOT rootflags=subvol=@ rw loglevel=3 systemd.show_status=true' \
  > "$dest/boot/loader/entries/vision.conf"
printf '%s\n' 'title Vision Recovery' 'linux /vmlinuz-linux' \
  'initrd /initramfs-linux-fallback.img' \
  'options root=PARTLABEL=VISION_ROOT rootflags=subvol=@ rw loglevel=3 systemd.show_status=true nomodeset' \
  > "$dest/boot/loader/entries/vision-recovery.conf"
printf '%s\n' 'set timeout=3' 'set default=0' 'insmod part_gpt' 'insmod fat' \
  'menuentry "Vision" {' \
  '    linux /vmlinuz-linux root=PARTLABEL=VISION_ROOT rootflags=subvol=@ rw loglevel=3 systemd.show_status=true' \
  '    initrd /initramfs-linux.img' '}' \
  'menuentry "Vision Recovery" {' \
  '    linux /vmlinuz-linux root=PARTLABEL=VISION_ROOT rootflags=subvol=@ rw loglevel=3 systemd.show_status=true nomodeset' \
  '    initrd /initramfs-linux-fallback.img' '}' \
  > "$dest/boot/grub/grub.cfg"
cp "$root/shell/data/plymouth/plymouthd.conf" \
   "$defaults/etc/plymouth/plymouthd.conf"

run_sync() {
  sh -c '. "$1"; _sync_boot_animation "$2" "$3"' _ \
    "$root/packaging/glass-shell/glass-shell.install" \
    "$dest" "$defaults"
}
run_sync
fail=0
check() { if eval "$2"; then echo "PASS $1"; else echo "FAIL $1"; fail=1; fi; }
check "plymouthd.conf synced, theme vision" \
  'grep -qx "Theme=vision" "$dest/etc/plymouth/plymouthd.conf"'
check "mkinitcpio plymouth hook before block" \
  'grep -q "sd-vconsole plymouth block" "$dest/etc/mkinitcpio.conf.d/vision.conf"'
check "loader.conf timeout 0 + editor no" \
  'grep -qx "timeout 0" "$dest/boot/loader/loader.conf" && grep -qx "editor no" "$dest/boot/loader/loader.conf" && ! grep -qx "timeout 3" "$dest/boot/loader/loader.conf"'
check "normal entry quiet+splash, root preserved" \
  'grep -q "^options root=PARTLABEL=VISION_ROOT rootflags=subvol=@ rw quiet splash loglevel=3 systemd.show_status=false" "$dest/boot/loader/entries/vision.conf"'
check "recovery entry verbose, no quiet/splash" \
  'grep -q "loglevel=7 systemd.show_status=true nomodeset" "$dest/boot/loader/entries/vision-recovery.conf" && ! grep -qw quiet "$dest/boot/loader/entries/vision-recovery.conf" && ! grep -qw splash "$dest/boot/loader/entries/vision-recovery.conf"'
check "grub hidden + hold-Shift reveal" \
  'grep -qx "set timeout=0" "$dest/boot/grub/grub.cfg" && grep -qx "set timeout_style=hidden" "$dest/boot/grub/grub.cfg" && grep -q "keystatus --shift" "$dest/boot/grub/grub.cfg" && ! grep -qx "set timeout=3" "$dest/boot/grub/grub.cfg"'
check "grub normal quiet+splash, recovery verbose" \
  '[ "$(grep -c "quiet splash" "$dest/boot/grub/grub.cfg")" = 1 ] && grep -q "loglevel=7 systemd.show_status=true nomodeset" "$dest/boot/grub/grub.cfg"'
# Idempotence: second run changes nothing.
find "$dest" -type f -exec md5sum {} + | sort > "$work/before"
run_sync
find "$dest" -type f -exec md5sum {} + | sort > "$work/after"
check "second sync is a no-op" 'cmp -s "$work/before" "$work/after"'
check "plymouth hook inserted once" \
  '[ "$(grep -ow plymouth "$dest/etc/mkinitcpio.conf.d/vision.conf" | wc -l)" = 1 ]'
# Non-installed system (live ISO shape): nothing touched.
mkdir -p "$work/live"
sh -c '. "$1"; _sync_boot_animation "$2" "$3"' _ \
  "$root/packaging/glass-shell/glass-shell.install" \
  "$work/live" "$defaults"
check "live/non-installed system untouched" \
  '[ -z "$(find "$work/live" -type f)" ]'
# Logo slot: transparent placeholder, theme + bar present.
check "boot logo is Pratik white mark 512x512 with alpha" \
  'python3 -c "from PIL import Image; im=Image.open(\"$root/shell/data/plymouth/themes/vision/logo.png\").convert(\"RGBA\"); assert im.size==(512,512); a=im.getchannel(\"A\"); assert a.getextrema()==(0,255)"'
check "theme script: logo + progress, quit hides logo" \
  'grep -q "Image(\"logo.png\")" "$root/shell/data/plymouth/themes/vision/vision.script" && grep -q SetBootProgressFunction "$root/shell/data/plymouth/themes/vision/vision.script" && grep -q "logo_sprite.SetOpacity(0)" "$root/shell/data/plymouth/themes/vision/vision.script"'
check "shutdown dialog has no Vision logo" \
  '! grep -q VisionLogo "$root/shell/qml/SystemDialog.qml"'
exit $fail
