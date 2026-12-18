# Polish8 Team7 — Window / Dialog / Menu compat adoption (Dec 18, 2026)

NO ISO. Screenshots: `screenshots/polish8/team7/`. Pratik correction
applied: sub-dialogs only where macOS grammar needs them (destructive
confirms, genuine details/specimen), never forced into every app.

## Core (glass-ui + shell) — benefits ALL 37 apps, zero per-app edits

- **Window motion everywhere, not calculator-only.** Entrance on open
  and on restore-from-minimise; minimise/close animate via
  `TrafficLights` auto actions (`autoWindowActions`, default on:
  discs call `closeWindow()/minimiseWindow()/toggleMaximised()`
  themselves and suppress the boilerplate signals every app wired to
  raw `win.close()/showMinimized()/showMaximized()`, which would have
  pre-empted the motion / double-toggled zoom). Any other `close()`
  path is intercepted in `GlassWindow.onClosing`, animated, then
  really closed. Reduce Motion = instant, as before. Genie-to-Dock
  and outer shadow remain compositor/shell jobs, not faked.
- **Traffic lights + fullscreen disc.** Unchanged placement/glyphs;
  zoom/fullscreen discs now grey out automatically when
  `win.resizable === false` (Calculator question from APPS8 audit
  closed without per-app wiring; explicit bindings still win).
- **Menu-bar compat wiring fixed.** `shell/qml/MenuBar.qml run()`
  never dispatched `app:*` actions — every File/Edit/View/Window/Help
  click from a focused app did nothing. Now routed via
  `FocusedApp.invokeAction(action, dbusId)` (dbusmenu ids included,
  Return-key path too).
- **Standard actions in GlassWindow:** close/minimise/zoom/
  fullscreen/back, built-in About dialog (Help > About <app> works in
  every app), Edit fallback (undo/redo/cut/copy/paste/select-all act
  on the focused text item when the app has no own undo), rest arrive
  as `menuAction(id)`. `appMenus` items must use `action:"app:<id>"`.
- **Live republish:** `canBack/canUndo/appMenus/appName/title`
  changes republish to the shell while active (was activation-only).
  `canRedo` added (defaults to `canUndo`); redo capsule honours it.
- **`closeGuard` hook:** return false to veto close. Preferred over
  overriding `onClosing` (which replaces motion interception).
- **SidebarItem.rightClicked(x,y)** (window coords) so list rows get
  `GlassContextMenu` without per-app MouseAreas. Left click unchanged.

## 12 apps lacking the dialog family — minimal call sites

Chosen: the 12 not under active redesign at audit time (browser,
contacts, mail, books, dictionary, fonts, help, passwords, recorder,
stickies, maps, podcasts). Honest scope: these are in the 17-app
eliminated set (20 shipped, Pratik Dec 18) -- the call sites prove
the compat layer and are ready if any app is reinstated, but the
shipped-set value of this pass is the core above, which all 20
shipped apps inherit with no edit and no collision. Shipped apps
still lacking an explicit dialog-family call site at last check:
about, archive, clock, settings, terminal, translate, weather
(store/text gained one from their own teams during this pass);
adding surfaces there belongs to their redesign teams, only where
mac grammar needs them. Each gained `appId/appName/appMenus` +
`onMenuAction` (per-app File/Edit/Window/Help) and only the surface
macOS grammar calls for:

| App | Surface | Why |
|---|---|---|
| Browser | GlassAlert clear-history | destructive, Safari-style confirm |
| Contacts | GlassAlert delete + context menu | Contacts confirms delete |
| Mail | context menu on drafts, real canBack | Mail deletes without confirming — no alert forced |
| Books | GlassSheet Get Info + context menu | details are the task |
| Dictionary | context menu only | definition pane already exists |
| Font Book | GlassPopover specimen + context menu | transient preview anchored to control |
| Help | context menu only | reading pane already exists |
| Passwords | GlassAlert delete entry | destructive; reveal already passphrase-gated |
| Voice Memos | GlassAlert delete + context menu | Voice Memos confirms delete |
| Stickies | context menu only | mac Stickies: no delete confirm |
| Maps | context menu only | pin removal: no confirm grammar |
| Podcasts | GlassAlert unsubscribe + context menu | Podcasts confirms unsubscribe |

`GlassPopover` adoption was 0; now Font Book specimen (+ harness).
Back/undo: Mail declares real `canBack` (compose/account → drafts);
no app here has a real undo stack, so none declares `canUndo` —
generic Edit undo falls back to the focused text field instead of
pretending.

## Conflicts / not touched (collision avoidance)

- Shipped apps under active redesign (settings, store, files, text,
  terminal, screenshot, clock, calendar, music, photos, camera,
  translate, weather, about, archive, calculator…) were NOT edited:
  they inherit window motion, traffic/fullscreen behaviour, About,
  Edit fallback and menu dispatch from core automatically. Their
  explicit dialog call sites remain their redesign teams' call.
- `glass-text` overrides `onClosing` (unsaved-changes guard): QML
  runs the derived handler, so it keeps its guard and closes
  unanimated until migrated to `closeGuard` — one-line integration
  step, noted here rather than colliding with its redesign.
- Remaining apps with no explicit dialog-family call site:
  messages, code, writer, presentation, spreadsheet (archived set)
  plus shipped set above. Core About/context-menu primitives are
  available; add surfaces only where grammar needs them.
- Shell Team7 surfaces (Dock menus, Restart/ShutDown confirm,
  reduce-motion tokens) untouched except MenuBar dispatch fix.
- Foreign-app limits unchanged (see MENU_COMPAT_LAYER.md): profile
  menus + decoration, no in-window overlay possible on Wayland.

## Verification

- glass-ui compile OK; qmllint warnings in this pass's files: 0
  (175 warnings in Team8Controls/GlassToggle/GlassSlider/
  GlassSegmented from the concurrent Team8 integration, not Team7).
- All 12 apps: build OK, qmllint 0 warnings each.
- Logic harness PASS: GlassAppMenu defined (self-import fix),
  Edit fallback copy, closeGuard veto, animated minimise +
  completion, close interception (process exit after = completed).
- Dark+light screenshots in `screenshots/polish8/team7/` (37 PNGs:
  harness window/about/alert/sheet/popover/menu + all 12 apps,
  both themes) + `team7-contact-sheet.png`. Capsule bottom-right
  verified in retaken shots; 12 app titles moved 84->104 so they
  clear the fullscreen disc, rebuilt + reshot.
- VM rebooted mid-pass (Qt/ninja wiped, apt replay ~15 min);
  toolchain returned and final rebuild/shots completed after.
  Shell MenuBar: qmlformat parse OK, no qmllint warnings on the
  changed lines (full shell qmllint needs the shell team's build
  with the GlassShell module). No ISO built.
