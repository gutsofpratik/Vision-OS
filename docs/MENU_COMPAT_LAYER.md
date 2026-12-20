# Menu-Bar Compatibility Layer

Pratik (Dec 18, 2026): the top navigation/menu bar changes per focused
app like macOS — app name plus its File/Edit/View/Window/Help menus and
settings — and Glass custom things (tri-colour discs, traffic lights +
fullscreen disc, back/undo/redo, glass chrome) integrate automatically
into every app on first run, without editing each app's own style.

**"Every app" defined** (Dec 19, 2026): every window the compositor
can focus, in exactly one lane — first-party Glass apps, Linux apps
(native Wayland or XWayland, dbusmenu-exporting or not), Windows apps
hosted by Wine/Proton, Android apps hosted by Waydroid, and macOS
apps hosted by Darling (experimental lane). For every one of them the
menu bar shows, with no per-app work: the bold app name (derived from
the window class, runtime decoration stripped — `notepad.exe` is
Notepad, `waydroid.com.whatsapp` is WhatsApp, `com.apple.TextEdit` is
TextEdit), an app menu (About / Settings… / Hide / Quit, honestly
disabled where the shell cannot inject), File/Edit/View/Window/Help
titles, a first-run profile under `~/.config/glassos/app-profiles/`
(carrying both its `origin` — `glass|linux|windows-wine|
android-waydroid|macos-darling|desktop` — and the short `runtime`
alias `glass|linux|wine|waydroid|darling|desktop`; `FocusedApp.origin`
/ `isForeign` / `runtime` expose the same single classification),
3 traffic lights and a shadow. Glass material is NOT forced onto
foreign apps: they keep their own material under the KWin server
decoration. What varies by lane is only menu *fidelity*: Glass and
dbusmenu apps publish real menus; the rest get profile menus whose
in-app commands stay in the app, labelled as such — while the
foreign Window verbs (Minimise / Zoom / Full Screen / Close Window)
are real for every lane (one-shot KWin scripts, below). No lane is
faked as another, and no focused window is left with the previous
app's name or menus.

## How it works

```
KWin script (focus) ──SetFocusedWindow──┐
Glass app (glass-ui) ─SetFocusedApp─────┼─> shell FocusedApp ─> MenuBar.qml
Foreign app (dbusmenu) ─Registrar───────┘        │
Menu click ──ActionInvoked / dbusmenu Event──────┘
```

1. **Focus** — Wayland clients cannot see other windows, so the
   compositor reports it: `shell/data/kwin/glass-focus-reporter`
   (KWin script → D-Bus `org.glassos.ShellMenu.SetFocusedWindow(
   caption, resourceClass, resourceName, pid, fullScreen,
   minimized)`). It reports on `windowActivated`, on the *active*
   window's `captionChanged` (live title: browser tabs, document
   names), `fullScreenChanged` and `minimizedChanged` (the Window
   menu shows Exit Full Screen / Minimised from real state, exposed
   as `FocusedApp.windowFullScreen` / `windowMinimized`), and
   re-reports on `windowAdded` (already-active opens; per-window
   hooks are attached there and to pre-existing windows at load) and
   `windowRemoved` (closing the last window clears to Desktop
   instead of leaving a dead app's menus). Background windows
   retitling themselves never steal the bar: per-window hooks only
   report while their window is the active one. The original
   4-arg `SetFocusedWindow(caption, resourceClass, resourceName,
   pid)` slot stays as the backward-compatible form (D-Bus tells
   the overloads apart by signature): an older reporter against a
   newer shell keeps working, minus window state; reporter and
   shell ship in the same `glass-shell` package. Glass apps also
   self-report on activation, so menus work even before the script
   is enabled.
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
     app name + the real Window menu only -- no invented
     File/Edit/View/Help rows for commands the shell cannot
     inject. Profile written once to
     `~/.config/glassos/app-profiles/<appId>.json` (origin, runtime,
     decoration, shadow, glassKind, traffic lights, fullscreen
     disc, custom controls, windowActions). Pre-origin profiles are
     migrated once; a profile already carrying `origin` is never
     rewritten (a missing `runtime` alias key is added from its own
     origin, nothing else touched).
   - **Origin classification** (`FocusedApp::classifyOrigin`, QML
     `FocusedApp.origin` / `isForeign`, short lane alias
     `FocusedApp.runtime` = wine/waydroid/darling): `glass` /
     `linux` / `windows-wine` (.exe class, Wine/Proton,
     `steam_app_*`, gamescope) / `android-waydroid`
     (`waydroid.<package>`, `com.android.*`) / `macos-darling`
     (`darling.*`, `com.apple.*`) / `desktop`, from
     resourceClass/resourceName, caption only for weak identity (a
     browser tab titled "foo.exe" must not reclassify Firefox).
     Policy per origin: glass = glass decoration + soft shadow +
     Clear glass; foreign = KWin server decoration with 3 traffic
     lights + KWin shadow + `glassKind:"none"` (glass not forced);
     desktop = none. Foreign Window-menu verbs (Minimise / Zoom /
     Full Screen / Close Window) are REAL via one-shot KWin scripts
     (`shell/data/kwin/glass-window-action/*.js`, installed to
     `share/glassos/kwin/glass-window-action/`) loaded/run/unloaded
     per click through `org.kde.kwin.Scripting`.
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
- QA fixtures: `GLASS_QA_FOCUSED=files|settings|terminal|linux|
  wine|waydroid|darling` (`foreign` = linux alias) drives the same
  code paths for screenshots — the four foreign fixtures use
  representative host-window classes (`org.mozilla.firefox`,
  `notepad.exe`, `waydroid.com.whatsapp`, `com.apple.TextEdit`), so
  app-name/origin/runtime/profile derivation is the real one. The
  desktop proof mirrors them: `GLASS_QA_FOCUSED=wine
  GLASS_QA_OPEN_MENU=Notepad sh shell/tests/run-desktop-proof.sh`
  renders the real MenuBar/Dock QML with that app focused and its
  app menu open.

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

## Compat menus: only what exists (Dec 20, Pratik)

"Ye unnecessary option build mat kro jo hai wahi kro" — the top
bar shows **only menus an app actually exports**. The invented
app-category grammar (browser History/Bookmarks/Tabs/Develop,
editor Selection/Go/Run, media Playback/Audio/Video/Subtitle,
office Insert/Format/Tools, chat/mail/image/game profiles) and
its wtype shortcut dispatch were removed the same day they were
flagged; do not re-add fabricated options for apps that never
published them.

- **Native Vision apps** publish their real menus (`appMenus`
  via glass-ui); the default File/Edit/Window/Help set is only
  actions glass-ui genuinely handles (close, edit fallback on
  the focused text item, minimise/zoom/fullscreen, About).
- **Foreign apps** (Linux/Wine/Waydroid/Darling) show their real
  exported menus when they publish dbusmenu — recursive parsing
  (depth 4) keeps submenus, shortcuts, checkmarks, icons and
  hidden rows exactly as published.
- **Foreign apps exporting nothing** get the honest minimum:
  app name in the bar + the real Window menu (Minimise / Zoom /
  Full Screen / Close Window via KWin).
  No fake File/Edit/View/Help, no placeholder rows.
- **Tray**: `TrayHost` owns `org.kde.StatusNotifierWatcher`
  (when free), renders items as menu-bar extras, dispatches
  Activate/SecondaryActivate/Scroll. Notifications ride the
  shell notification server, clipboard/drag-drop are Wayland
  shared, HiDPI is compositor scale, file associations are the
  mimeapps defaults — recorded per app in its first-run profile
  (`menuGrammar: published|exported-only`, `shortcutDispatch`,
  `notifications`, `tray`, `clipboard`, `dragDrop`, `hidpi`,
  `fileAssociations`).

## Foreign window chrome: traffic lights (Dec 20, Pratik VM)

"Firefox foreign window me close/minimise/maximise buttons hi
nahi, compatibility layer kaam hi nahi kar rahi." Three stacked
causes, all fixed:

1. **Config was live-ISO-only.** `/etc/xdg/kwinrc` (VisionGlass
   decoration selection, XIA buttons, focus-reporter enable) and
   `kwinrulesrc` existed only in `profile/airootfs`; the installer
   pacstraps packages and never copied them, and no package
   shipped them. Installed systems therefore ran stock KWin
   defaults and the menu bar never followed foreign windows.
   `glass-shell` now installs the same files (single source in
   `profile/airootfs/etc/...`) to `/etc/xdg/` on installed
   systems, with `backup=` so local edits survive upgrades.
2. **CSD apps opted out.** Firefox asks for client-side
   decoration (tabs in its own titlebar), so KWin drew no
   server titlebar at all. `kwinrulesrc` now forces
   `decorationpolicy=server` (KWin 6.8 "window manager draws
   titlebar, frame, and shadows"; choices none /
   client-preference / server / shadow per kwin 6.8.2
   `rulesettings.kcfg`) for every normal window whose class is
   not `org.glassos.*` — Linux, Wine, Waydroid and Darling host
   windows alike. First-party apps keep `decorationpolicy=none`
   (own toolbar). Fullscreen still drops the decoration.
   Duplicate in-window buttons are removed where the platform
   allows: `gtk-decoration-layout=:` (GTK headerbars) and a
   Firefox policy default `browser.tabs.inTitlebar=0`
   (`/etc/firefox/policies/policies.json`, user-overridable).
   Electron/Chromium frames that draw their own buttons and
   ignore both still get the three discs + shadow, possibly
   beside their own controls — honest remaining gap.
3. **Maximised = borderless.** `BorderlessMaximizedWindows=true`
   removed the whole titlebar (discs included) from maximised
   foreign windows; macOS zoom keeps them. Now `false`.

Aurorae plugin id on KWin 6.8 is `org.kde.kwin.aurorae.v2`
(KWin migrates the old id itself); kwinrc names it directly.
If Aurorae fails to load, KWin falls back to Breeze with the
same XIA buttons — never to no chrome. Menus are unchanged:
real dbusmenu where exported, otherwise app name + real Window
menu only; Firefox exports no dbusmenu, so it gets exactly that.
