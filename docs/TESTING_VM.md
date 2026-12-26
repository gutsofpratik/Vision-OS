# VM-first testing protocol

**Never install to Pratik's main drive.** v0.1 has no installer. Order is
fixed: VM → USB live boot → (much later, explicit approval) install target.

## 1. Build (Arch host/VM only)

```sh
sudo pacman -S archiso
cd ~/workspace/glass-os/iso
./scripts/check-prereqs.sh
sudo ./build.sh
sha256sum -c out/visionos-*.iso.sha256
```

## 2. Boot in QEMU (on the build machine or Pratik's PC)

```sh
qemu-system-x86_64 -enable-kvm -m 8192 -smp 4 \
  -cpu host -machine q35 \
  -device virtio-vga-gl -display gtk,gl=on \
  -drive file=out/visionos-YYYY.MM.DD-x86_64.iso,format=raw,if=ide,readonly=on \
  -boot d
```

UEFI variant: add `-bios /usr/share/edk2/x64/OVMF.4m.fd` (path varies).
VirtualBox/VMware: 8 GB RAM, 4 vCPU, 128 MB VRAM, EFI on, ISO attached.

## 3. VM checklist (all must pass before USB)

- [ ] Boot is hidden-menu + splash: straight into Vision (logo slot +
      progress bar, no text lines); holding a key at systemd-boot /
      Shift at GRUB reveals the menu incl. verbose Vision Recovery;
      Esc during the splash shows the details console. (F2/F11/F12
      are firmware keys.)
- [ ] Kernel + initramfs find the live medium (no archiso mount failure).
- [ ] SDDM autologins `glass`; KWin Wayland session starts on virtio/llvmpipe.
- [ ] Bare-KWin fallback message appears if `glass-shell` absent (skeleton),
      or menu bar + Dock paint if shell packaged.
- [ ] NetworkManager gets DHCP; `ping` works. Bluetooth service up.
- [ ] PipeWire: `wpctl status` lists a sink; test tone plays.
- [ ] Interim apps open (Dolphin, Konsole); Flatpak/Flathub reachable.
- [ ] Wine: `wine --version`; a known-good small .exe runs in a prefix.
- [ ] Shutdown/reboot from session works; no hang on poweroff.
- [ ] Safe-graphics entry (`nomodeset`) also reaches the session.

Record: ISO filename + sha256, VM software/version, pass/fail per item,
screenshots of desktop + any failure. A build that hasn't passed this list
is "scaffold", not "bootable".

## 4. USB live boot (only after VM pass)

Write ISO to a spare USB (`dd`/`balenaEtcher`/Ventoy), boot Pratik's PC from
USB **without touching the internal drive**. Verify: RTX 5070 modeset +
1440p, Intel iGPU presence (for Waydroid plan), Wi-Fi/Bluetooth/audio,
suspend/resume. Still no install.
