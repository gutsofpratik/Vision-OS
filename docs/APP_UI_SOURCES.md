# App-UI reference sources (Pratik-supplied, 2026-12-19)

Rule: every change must move Vision OS closer to macOS, never
further. Screenshots/video of macOS remain the spec; these repos
are pattern references. No Apple assets, fonts, wallpapers or
trademark glyphs from any of them. Personal-use build (Pratik,
2026-12-19): licence filtering is not a gate — best resource wins
if it moves Vision closer to macOS; attribution kept where easy.

| Repo | Licence (verified 2026-12-19) | Verdict |
|---|---|---|
| rask-project/rask | MIT | **Patterns used.** Correction to first impression: it is NOT directly usable on Linux — `Rask.Platform`/`Rask.Window` build on macOS 14.4+ (AppKit `.mm`, native Liquid Glass, SF Symbols) and Android; other modules macOS-only. Its pure-QML `Rask.Controls` patterns port cleanly: HelpTag (mac help tag: no tail, r6, 11px, +16/+8) → `GlassTooltip`; FilledTextField (clear button only with focus/pointer) → `GlassTextField`; TabStrip concept → Files tabs. Native dialogs/blur/updater: not portable, Vision already has its own. |
| Ss168638/Liquid-Glass-Dock-QML | MIT | **Reference, not adopted.** Cosine-wave magnification (influence 170, max 1.75×, 220ms envelope) and ShaderEffectSource glass. Vision's Dock already matches the video better (Gaussian, 1.22× default, 2.5× max, warped-ruler neighbour shift, spring scale) and refraction belongs to the KWin effect, not a per-window backdrop capture that cannot see other windows. |
| DomiLuebben/macOS-Dock-Plasmoid-Plasma-6 | GPL-2.0-or-later | **Used (personal build).** Drag-to-reorder pinned Dock icons with persisted order + Downloads stack grid popover integrated into `shell/qml/Dock.qml`/`AppsModel` (attribution in code comments). Magnification/bounce/badge already matched the video; Plasma plasmoid integration itself does not apply to our shell. |
| gabrielbull/react-desktop | MIT (stale, 2022) | Reference only. Web window chrome/controls; Vision's traffic lights, toolbar capsules and segmented controls already follow the video, which outranks a 2022 web clone. |
| jordansinger/SwiftUI-Kit | MIT (2023) | Reference only. Native Apple component showcase; useful HIG spacing cross-check, no code (SwiftUI). |
| daveebbelaar/bama | MIT | Methodology reference: clone each native app from spec, one at a time. Matches our screenshot-direct frontend rounds; no code taken. |
| gelenmedya/rustyfiles | MIT | **Concept used.** Tabs + dual panes + Space preview: Vision already had dual pane and Quick Look; **tabs were the missing Finder piece and are now implemented** in Files (Ctrl+T/W, Ctrl+Tab cycle, per-tab folder/Recents/tag/saved-search/filter/view, tab bar only with 2+ tabs). Archives-as-folders remains a future candidate; its Rust engine/perf claims do not transfer to QML. |

## Landed from this batch

- Files tabs (above), plus New Tab / Close Tab in the background menu.
- `GlassTooltip`: mac help-tag grammar — tail removed, radius 6,
  11px label, +16/+8 padding, 480px elide cap.
- `GlassTextField`: clear button only while focused/hovered,
  space reserved so text does not jump.

## Per-app batch (2026-12-19, Pratik-supplied)

Personal build: licence never blocks using a resource; the only
gate is closer to macOS. Attribution kept where code/patterns are
adapted.

| App | Resource | Landed |
|---|---|---|
| Files | gelenmedya/rustyfiles archives-as-folders | **Browse Archive…** — list zip/tar contents in a sheet (tree indent, unsafe-path rows flagged, Extract from the sheet) without extracting first. Tabs/dual-pane/Quick Look already existed. |
| Activity Monitor | wieslawsoltes/ActivityMonitor layout | **CPU History** floating palette (View options) — live graph + current load, stays on top, mac Window-menu grammar. Tabs/columns/search/quit/sample already existed. |
| Calculator | nikolaeu/numi, torinkwok/Oh-My-Cal | **Date arithmetic** in Math Notes + expression: `today + 30 days`, `30 days from today`, `days between 2026-01-01 and 2026-02-01`, month/year calendar math. Natural percent/fractions/units already existed. |
| Menus/dialogs | gabrielbull/react-desktop | **Submenus in GlassContextMenu** — chevron rows, hover-intent/Right-arrow open, Left/Esc close level-first, flip at window edge, leaf fires existing triggered signal. |
| Terminal | lxqt/qterminal, Swordfish90/cool-retro-term | Viability only: Vision Terminal already has tabs/split/find/profiles/OSC 133 marks/clear-scrollback; nothing from either moves it closer to Terminal.app. |
| Shell | Finn-Technologies/FinnOS | Architecture reference only; Vision shell already layer-shell + own Dock/menu bar. |
| Settings / Spotlight / Calendar | thin on GitHub | Studied from Pratik's macOS frames (per-second screenshots), frontend rounds own these; no repo adopted. |
## Tahoe track (2026-12-19)

| Repo | Verdict |
|---|---|
| 0-ss/MacShell (MIT) | **Shader used.** liquidglass/dockglass/contourglow/genie shaders vendored in apps/glass-ui/shaders, qsb-compiled via qt_add_shaders; GlassSlab component + GlassCapsule on it. KWin effect keeps cross-window refraction (ShaderEffectSource cannot see other windows); slab is the in-scene layer. |
| lestercorderomurillo/macos-tahoe-liquid-kde | Water/Normal/Frosting preset grammar -> Theme.glassPreset (blur/tint/thickness). |
| jaxparrow07/liquidglass-kde-widgets, kelian-4/lickintosh, kayozxo ulauncher | Widget/Spotlight pattern references; Vision widgets/Search already screenshot-spec. |
| lgarron/folderify | Folder-icon geometry reference; MacTahoe folders already shipped. |

Exact KDE preset values (presets.json v0.116): BlurStrength Water 1.68 / Normal 4.24 / Frosted 8; refraction band narrow ~10px Dock/CC, wide 40-63px panel/Finder; transparency 37% base, 94-99% Dock/CC. Normal = Clear default, Water = clearest, Frosted = tinted end. Folderify: folder glyph 3:2 box (3/4 x 1/2 size), -4.7% optical lift, engraving #4A8DAC, bezels #3A98D0/#AEE1FD. Widgets: squircle exponent 7.5, IOR 1.7, diagonal-pair specular, Glass/Solid focus-following, blur power-gating.
## Per-app round (2026-12-19, later)

| Repo | Verdict |
|---|---|
| wieslawsoltes/ActivityMonitor | **Patterns used.** Five mac tabs, per-tab graph strip and footer grammar were already present; landed the missing mac pieces with real Linux data only: Memory footer (Physical/Memory Used/Cached Files · Swap Used/App Memory/Compressed), Disk Reads/Writes-per-sec, Network Packets In/Out-per-sec, Wake Ups /s column (Idle Wake Ups slot, honestly labelled — context-switch delta) and Swap column (Compressed Mem slot, VmSwap). Skipped Energy Impact/App Nap/per-process network/Wired: no honest Linux source, not faked. No GPU tab (mac has none; GPU stays opt-in columns). |
| numi / Oh-My-Cal (+ mac Calculator grammar) | **Mac grammar used; numi not cloned.** Modes/tape/RPN/conversion already present. Landed: C-vs-AC entry clearing, repeat-=, RPN in Scientific, paper-tape toggle (Ctrl+T) + copy-whole-tape, thousands separators while typing with View toggle, programmer-base paste. Skipped wide-0 (current mac/refs use equal circles — would move away), Speech/Print (no backend), numi free-form tape as primary UI (Math Notes already covers it; primary would leave mac grammar). |
| gelenmedya/rustyfiles | **Archives-as-folders landed.** Double-click browses zip/tar/tar.gz/tar.bz2/tar.xz/tar.zst read-only inside Files (breadcrumbs/Back/tabs/dual-pane/columns/search), Quick Look + open/copy-out via safe temp copies, nested archives, exact read-only refusals, no zip-slip (virtual paths, basename-only temp writes, ../ and absolute entries refused). Skipped: 7z/rar/jar browsing, encrypted-entry opening, folder copy-out — honest errors instead. |
