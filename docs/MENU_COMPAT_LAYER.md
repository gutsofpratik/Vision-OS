# Menu-Bar Compatibility Layer

Pratik (Dec 18, 2026): the top navigation/menu bar changes per focused
app like macOS — app name plus its File/Edit/View/Window/Help menus and
settings — and Glass custom things (tri-colour discs, traffic lights +
fullscreen disc, back/undo/redo, glass chrome) integrate automatically
into every app on first run, without editing each app's own style.

## How it works

```
KWin script (focus) ──SetFocusedWindow──┐
Glass app (glass-ui) ─SetFocusedApp─────┼─> shell FocusedApp ─> MenuBar.qml
Foreign app (dbusmenu) ─Registrar───────┘        │
Menu click ──ActionInvoked / dbusmenu Event──────┘
```

1. **Focus** — Wayland clients cannot see other windows, so the
   compositor reports it: `shell/data/kwin/glass-focus-reporter`
   (KWin script, `workspace.windowActivated` → D-Bus
   `org.glassos.ShellMenu.SetFocusedWindow(caption, resourceClass,
   resourceName, pid)`). Glass apps also self-report on activation, so
   menus work even before the script is enabled.
2. **Menu sources** (shell `FocusedApp`, `shell/src/focusedapp.*`):
   - `glass` — first-party apps publish via glass-ui `GlassAppMenu`
     (`apps/glass-ui/src/glassappmenu.*`). `GlassWindow` does this
     automatically on activation with zero per-app wiring; apps
     customise via `appId` / `appName` / `appMenus` / `canBack` /
     `canUndo`. Standard actions (close/minimise/zoom/fullscreen/
     back/undo/redo) are handled by `GlassWindow` itself; the rest
     arrive as `menuAction(actionId)`.
   - `dbusmenu` — foreign Qt/KDE apps exporting
     `com.canonical.dbusmenu` register with
     `com.canonical.AppMenu.Registrar` (implemented in the shell);
     the shell fetches `GetLayout`, renders the real menus, and
     dispatches `Event(id, "clicked", …)`.
   - `profile` — first-run auto profile for any other window class:
     generic File/Edit/View/Window/Help with real shell actions and
     honest disabled items ("In the app") where the shell cannot
     inject commands. Profile written once to
     `~/.config/glassos/app-profiles/<appId>.json` (origin,
     decoration, shadow, glassKind, traffic lights, fullscreen
     disc, custom controls, windowActions). Pre-origin profiles are
     migrated once; a profile already carrying `origin` is never
     rewritten.
   - **Origin classification** (`FocusedApp::classifyOrigin`, QML
     `FocusedApp.origin` / `isForeign`): `glass` / `linux` /
     `windows-wine` (.exe class, Wine/Proton, `steam_app_*`,
     gamescope) / `android-waydroid` (`waydroid.<package>`,
     `com.android.*`) / `macos-darling` / `desktop`, from
     resourceClass/resourceName, caption only for weak identity (a
     browser tab titled "foo.exe" must not reclassify Firefox).
     Policy per origin: glass = glass decoration + soft shadow +
     Clear glass; foreign = KWin server decoration with 3 traffic
     lights + KWin shadow + `glassKind:"none"` (glass not forced);
     desktop = none. Foreign Window-menu verbs (Minimise / Zoom /
     Full Screen / Close Window) are REAL via one-shot KWin scripts
     (`shell/data/kwin/glass-window-action/*.js`, installed to
     `share/glassos/kwin/glass-window-action/`) loaded/run/unloaded
     per click through `org.kde.kwin.Scripting`; Edit items stay
     honestly disabled ("In the app").
3. **Menu bar** (`shell/qml/MenuBar.qml`) — tri-colour discs, Vision OS
   system menu, **focused app name menu** (About <app>, <app>
   Settings…, Hide, Quit <app>), then the app's own menus, then the
   injected back/undo/redo capsule when the app declares them.
   Tracking/hover/keyboard grammar unchanged.
4. **Injected chrome in Glass apps** — `GlassWindow` already owns
   traffic lights + fullscreen disc; it now also injects a glass
   back/undo/redo capsule top-right when `canBack`/`canUndo`
   (`glassControls: false` opts out).

## Foreign apps: honest limits

- **Linux (Wayland/XWayland)** — decoration policy via KWin rules
  (buttons-left, glass frame; see `kwinrulesrc`), menus only if the
  app exports dbusmenu; otherwise profile menus. No client can overlay
  controls inside another app's window on Wayland — that needs a KWin
  decoration plugin (future), not faked here.
- **Windows (Wine/Proton), Android (Waydroid), macOS (Darling)** —
  these appear as host windows with a window class, so they get the
  first-run profile, app-name menu and glass decoration automatically;
  their in-app menus stay inside the app (the host protocol does not
  expose them). Per-app settings entry opens Glass Settings.
- **Per-app settings** — the app-name menu's "<app> Settings…" opens
  Glass Settings today; deep-linking to a per-app pane is the
  integration step once Settings exposes `--pane=Apps/<id>`.

## Enable (ISO integration, on Pratik's go)

- Install `glass-focus-reporter` to `share/kwin/scripts/` and set
  `[Plugins] glass-focus-reporterEnabled=true` in kwinrc.
- Shell claims `org.glassos.ShellMenu` and, if free,
  `com.canonical.AppMenu.Registrar` (KDE's own registrar wins if
  already running; profile menus still apply).
- QA fixtures: `GLASS_QA_FOCUSED=files|settings|terminal|foreign|wine|waydroid|darling`
  drives the same code paths for screenshots.

## Team7 polish8 update (Dec 18, 2026)

- MenuBar `run()` now actually dispatches `app:*` actions (it
  previously dropped them; File/Edit/Window clicks did nothing),
  including dbusmenu ids and the Return-key path.
- `GlassWindow` handles standard actions itself: window actions,
  back/undo/redo, built-in About dialog, Edit fallback to the
  focused text item. Custom `appMenus` items use `action:"app:<id>"`
  and arrive as `menuAction("<id>")`.
- `canBack/canUndo/appMenus/appName/title` republish live while
  active; `canRedo` added. Window open/restore/minimise/close motion
  is inherited by every app (TrafficLights auto actions +
  `onClosing` interception; `closeGuard` veto hook). Detail:
  `docs/POLISH8_TEAM7.md`.
