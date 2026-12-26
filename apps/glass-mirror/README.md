# Mirroring (glass-mirror)

KDE Connect redesigned as the Vision OS phone-mirroring app
(Pratik, Dec 23, 2026): macOS iPhone-Mirroring grammar —
flush frosted sidebar device list (paired / nearby, battery,
status), pure content surface, phone hero, grouped controls.

The stock KDE Connect windows never surface: this package
installs `NoDisplay` overrides for
`org.kde.kdeconnect.app/nonplasma/sms` into
`/usr/local/share/applications` (XDG order shadows
`/usr/share` without a pacman file conflict). The daemon
autostart and `kdeconnect://` handler are untouched.

Backend (`src/backend.cpp`) is real end to end:
`kdeconnect-cli` from trusted dirs only for device lists,
pair/unpair, ping, ring, share file/text; per-device plugin
config (`~/.config/kdeconnect/<id>/config`) for
notifications/clipboard/share toggles, re-read after write;
battery from the daemon's D-Bus battery plugin, unknown
(-1) when absent — never invented.

Honest limits: KDE Connect cannot mirror the phone screen.
The Screen Mirroring pane says so and only starts a real
mirror when `scrcpy` is installed (Android over USB).
No daemon / no device states say exactly that; nothing is
ever shown fake-connected.

Harness hooks (only under `GLASS_MIRROR_TEST_HARNESS=1`, temp paths only):
`GLASS_MIRROR_KDECONNECT_CLI`, `GLASS_MIRROR_CONFIG_DIR`.

Tests: `tests/mirror-test.py` (guard, 50+ checks).
