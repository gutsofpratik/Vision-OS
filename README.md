# Vision OS

Vision OS by Open Horizon Lab — https://openhorizonlab.org

A Linux-based desktop OS with a Liquid Glass design language, macOS-first
grammar, 20 first-party apps, and a compatibility layer for Linux, Windows
(Wine/Proton), Android (Waydroid) and macOS (Darling, experimental) apps.

## Updates — no ISO rebuild

Installed systems get updates from the `[visionos]` pacman repository hosted
on GitHub Pages. GitHub Actions builds every package on push and publishes
the pacman repo database; the Store shows app updates and System Update
shows system updates automatically. The ISO is only occasional install media.

```ini
[visionos]
SigLevel = Optional TrustAll
Server = https://gutsofpratik.github.io/vision-os/repo/$arch
```

## Layout

- `shell/` — menu bar, Dock, Control Centre, lock screen, search
- `apps/` — first-party apps
- `packaging/` — PKGBUILDs for every package
- `profile/` — archiso profile (install media)
- `effects/` — KWin Liquid Glass refraction effect
