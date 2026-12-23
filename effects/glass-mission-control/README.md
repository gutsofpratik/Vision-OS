# Mission Control (glass-mission-control)

Declarative KWin 6 effect replacing the stock KWin Overview on
Vision OS. Stock Overview paints Plasma's theme background over
Plasma's containment wallpaper; Vision OS has neither, so it
rendered as a white wash over a black void (Pratik's photo,
Dec 23 2026).

## What it does

- Blurred Vision wallpaper backdrop from kwinrc
  `[Effect-glass-mission-control] WallpaperPath` (schema default:
  the shipped dark First Light art). Never white, never black.
- Spaces strip at the top: live desktop previews with windows in
  place, current Space ringed, `+` tile creates a new Space,
  hover `×` removes a Space (when more than one exists).
- Selected Space's windows as large live thumbnails in a centred
  grid with captions; hover `×` / middle-click closes.
- Drag a thumbnail onto a Space to move the window there, onto
  `+` to move it to a new Space, or onto a snap zone to tile it.
- Click a Space to switch to it (click the current Space again
  to land), click a window to focus it, `Esc` / backdrop click
  exits, arrow keys + Enter pick a window, `1`–`9` jump Spaces.
- Snap-layout picker along the bottom: halves, quarters, thirds,
  two-thirds, centre, fill — applied to the hovered/active
  window (or the dragged one) inside KWin's maximize work area.
- Toggle: `Meta+W` or `Ctrl+Up` (`ShortcutHandler`
  "Mission Control"), four-finger swipe up, the shell
  hot-corner action (`System.missionControl()`, which invokes
  the shortcut by name with an `Effects.toggleEffect`
  fallback), or `qdbus org.kde.kglobalaccel /component/kwin
  invokeShortcut "Mission Control"`.

## Wiring

- Installed by the `glass-shell` package to
  `/usr/share/kwin/effects/glass-mission-control/`
  (`metadata.json` + `contents/ui/main.qml` +
  `contents/config/main.xml`).
- Enabled in `/etc/xdg/kwinrc` `[Plugins]`
  `glass-mission-controlEnabled=true`; stock
  `overviewEnabled=false` so Meta+W / swipe-up / electric
  borders have one owner. A user's `~/.config/kwinrc` still
  overrides per-key.
- No Plasma/Kirigami imports — only `QtQuick`,
  `QtQuick.Effects` (blur) and `org.kde.kwin`.

## Known gaps (VM verdict owed)

- Not yet run under KWin 6.8 in a VM: `Workspace.desktops /
  createDesktop / removeDesktop`, `WindowThumbnail.client`,
  `SwipeGestureHandler` and the Meta+W handover from the
  disabled stock Overview all need the real-VM click test.
- Hot corners set to Mission Control are registered by the
  shell lane's `glass-mission-control-edges` script (electric
  borders cannot name a custom effect); existing user kwinrc
  files are migrated by `System.applyMissionControlDefaults`.
- `WallpaperPath` is not yet synced from the shared wallpaper
  store: a custom picture / light appearance still blurs the
  default dark First Light art until the shell writes the
  resolved path into kwinrc `[Effect-glass-mission-control]`
  (follow-up for the shell lane; the effect already honours
  the key).
