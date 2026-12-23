# Dialog inventory — Vision glass grammar everywhere

Audit Dec 23 2026 (Pratik: "work on the multiple other
dialogues and the thing that appeared"). Every dialog that can
appear, its code path, and its status. Rule: no raw stock
GTK/Qt/KDE dialog anywhere; foreign dialogs get VisionGlass
chrome, first-party dialogs are GlassSheet/GlassAlert/
GlassDialog/GlassPopover/GlassContextMenu (Inter, Theme
tokens, radiusDialog 20 / radiusSheet 18 / radiusMenu 14,
Cancel grey + primary accent bottom-right, Esc cancels,
Enter accepts, disabled fades).

## System

| Dialog | Path | Status |
|---|---|---|
| Auth / polkit | `shell/src/polkitagent.cpp` glass-polkit-agent (Widgets, glass stylesheet, dark/light, retry on wrong password, KDE agent fallback only if registration fails) | designed |
| Update | Store System Update + Settings Software Update sheets; auto-update never blocks manual, no Confirm button | designed |
| Crash / shell restart | supervisor + BannerToasts; no stock crash dialog | designed |
| Lock / greeter | SDDM Vision theme, no stock prompt | designed |
| Notifications | shell notification server, glass banners | designed |
| Permission (portal) | KDE portal backend for non-file interfaces (camera/screencast/settings) under VisionGlass decoration; a Vision permission backend does not exist yet | gap named |
| Print (system) | CUPS queues via app print sheets / foreign print dialogs under VisionGlass decoration | designed/gap below |

## File open/save (all apps + foreign)

| Dialog | Path | Status |
|---|---|---|
| Foreign Open/Save/Save Image As | `glass-file-portal` (`apps/glass-files/src/portalmain.cpp` + `qml/PortalPicker.qml`), portals.conf `FileChooser=glass;kde`, Firefox policy `widget.use-xdg-desktop-portal.file-picker=1` | fixed Dec 23 |
| First-party FileDialog (archive, notes export/attach, settings proof/profile/wallpaper, text open/save/PDF, translate image/import/export, screenshot, mirroring send-file) | QtQuick.Dialogs → xdg-desktop-portal → Vision picker above | fixed by portal |
| Overwrite confirm | inline Replace state in the picker, not a second dialog | designed |
| Print (Text Editor) | GlassSheet print UI (real CUPS queues, copies, Cancel/Print) replacing stock QPrintDialog in the UI path | fixed Dec 23 |
| Print (other first-party apps) | no print entry point yet | gap named |

## App dialogs (20-app shipped set + rest)

Confirmation, error, about, preferences sheets, popovers and
context menus across apps/shell use the shared GlassUI
components (GlassSheet 15 files, GlassDialog 18, GlassAlert 9,
GlassPopover 8, GlassContextMenu 27 at audit time) — one
grammar, dark/light from Theme. No QMessageBox/QFileDialog/
QColorDialog/QFontDialog/QInputDialog anywhere in apps/shell
(grep-verified Dec 23); the only stock Widgets dialog left in
code is QPrintDialog as a non-UI fallback in glass-text.

## Compat / foreign

| Dialog | Path | Status |
|---|---|---|
| Foreign normal/dialog/utility windows | kwinrulesrc `types=289` force server decoration (VisionGlass, 3 traffic lights, shadow/corners) | fixed Dec 23 (dialogs were excluded) |
| First-party dialog windows | kwinrulesrc `types=33` force none (no double titlebar over sheets/picker) | fixed Dec 23 |
| Browser context menu | Firefox renders its own menu — no KWin/portal surface to restyle; GTK glass menu tokens (`/etc/xdg/gtk-{3,4}.0/gtk.css`) govern GTK menus/dialogs + Firefox's GTK-derived colours | gap named, best available shipped |
| Browser site/permission prompts | Firefox in-content prompts, app-rendered | gap named |
| GTK/Qt foreign dialogs | VisionGlass decoration + GTK glass CSS (dialog/filechooser/buttons/entry) | designed |
| Wine/Proton dialogs | XWayland dialog/utility types under the foreign rule; Wine not in current package closure, in-guest proof owed | gap named |
| Waydroid dialogs | Android-rendered inside one host surface; only host window takes Vision chrome; Waydroid not in current closure | gap named |
| KDE fallback apps (konsole/gwenview/okular/spectacle) | foreign rule chrome; their internal dialogs are Qt/KDE-styled under that chrome | gap named |
| Splash/menu/dock/popup | deliberately undecorated (not windows) | designed |

## Honest limits

- Portal picker has no xdg-foreign transient parent: centred
  dialog, parent not dimmed by us, no sheet attachment.
- Portal "choices" options are not rendered (empty result).
- A Vision permission-portal backend (camera/mic/location
  prompts in glass grammar) is future work; KDE backend serves
  those interfaces meanwhile under VisionGlass chrome.

## Shell system dialog (Dec 23, dialogs+fonts lane)

Restart / Shut Down / Log Out were an inline "Confirm Restart"
menu row; now `shell/qml/SystemDialog.qml`: full-output
pale-grey wash Light / black dim Dark, centred near-opaque
card radius 20, Vision mark, left-aligned Inter 15 DemiBold
heading + 13 muted body, stacked full-width 34px pills
(primary accent with Mac 60 s countdown, Cancel grey), Esc
cancels, backdrop click swallowed, Exclusive keys,
automatic-login caveat on Log Out, lock-first checked
`System.sessionAction` on confirm. Sleep/Lock immediate.
Archive extract-conflict + password dialogs restacked to the
same grammar; deprecated `glyph: "!"` removed (Calculator/
Disks/Translate). Guard: `scripts/dialog-audit-test.py`.
