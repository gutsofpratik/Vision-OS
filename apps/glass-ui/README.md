# glass-ui — Vision OS design system

Status: **skeleton code, compile+smoke verified 2026-12-17** (Ubuntu
Qt 6.4.2, `../../scripts/check-compile.sh`: build + install + qmllint +
offscreen smoke of every consumer app). Arch/VM session test still pending.

One shared Qt6/QML design-system library so glass material, 13px
density, springs, and control grammar exist exactly once (contract:
`../../docs/GLASS_APPS_PACKAGING.md`). Original tokens/components,
macOS-first feel, no Apple/Microsoft assets.

Contents: `Theme` singleton (dark/light, accent, Clear/Tinted alpha,
Reduce Transparency/Motion), GlassWindow (frameless first-party window:
no KWin server-side titlebar above the app's own toolbar -- drag strip,
resize edges/corners, double-click maximise; see its header comment and
`profile/airootfs/etc/xdg/kwinrulesrc`), GlassPanel/Button/Toggle/
Slider/TextField, TrafficLights, GroupedSection + SettingsRow (grouped
inset lists), SidebarItem, EmptyState, GlassDisclosure
(accordion section on GlassSpring; About tree is its call site); C++ `GlassPreferences`
(QSettings persistence). Every app's root is `GlassWindow`, never a
plain `Window` (that reintroduces double chrome under KWin).

Window/dialogs (Dec 18, 2026): green maximise fills the work area and
restores the exact prior rect (never centre-only); a separate fullscreen
disc after the traffic lights enters true fullscreen (menu bar + Dock
covered), Esc/F11/disc exits to the exact prior state, top/bottom edge
hover emits `GlassWindow.edgeRevealRequested(edge)` for the shell to
slide its menu bar/Dock in (shell integration point). Rounded corners
(12px, square when maximised/fullscreen) + hairline + inner-edge shade;
true outer shadow still needs compositor support. Dialog family, all
mac glass dark+light: `GlassDialog`/`GlassAlert` (centred floating
card, grey desaturating wash in light, left-aligned, stacked
full-width pills, primary = `Theme.appAccent`, destructive is a
role not a red fill, no "!" disc, buttons model for 3+ actions,
Esc/Enter, Tab cycle), `GlassSheet` (centred floating card,
scale+fade), `GlassPopover` (anchored, arrowless by default,
flips/clamps), `GlassContextMenu` (frosted `Theme.menuGlass`,
checkmarks, shortcuts, danger, separators, why-disabled, keyboard +
type-select, long menus scroll), `GlassPopupButton` (double-chevron
popup field), `GlassTooltip` (icon-button hover labels),
`GlassScrollBar` (overlay thumb for app lists). Focus rings are
keyboard-only (`Theme.keyboardNavigation`); segmented selection is
a grey pill, never blue. C++ `IconTint` recolours MacTahoe symbolic glyphs
(the old JS XHR-to-qrc tint always failed and fell back to white,
invisible in light; failure is now a loud magenta "?"). C++
`Leading` applies proportional line height to `TextEdit` documents
(TextEdit has no `lineHeight` property -- assigning it was fatal
and killed Notes/Terminal/Text/Translate at launch).

Known gaps: shell still carries its own `shell/qml/Theme.qml` copy —
migrate shell to `import GlassUI` after first compile, then delete the
duplicate. No live cross-process theme propagation yet (D-Bus TODO in
`glasspreferences.h`). Icon runtime (original icon set) not packaged yet.

Optimization (Dec 19, 2026): hidden surfaces are Loader-built on
demand and destroyed after use — GlassDialog's whole backdrop/panel/
button tree (first open), GlassWindow fullscreen edge-reveal strips
and the eight resize MouseAreas (only while resizing is possible),
GlassSlider value bubble, sheet/popover/menu shadows, and per-control
focus rings, badges, placeholders, detail/subtitle lines and specular
strips. GlassIcon tinting is a cached SVG text swap (no shader:
MultiEffect rendered nothing under the software RHI backend);
GlassChevron uses the shared cached SVG caret instead of a per-instance Canvas FBO. Next batch:
dead Team8Motion type removed from the module (zero consumers; its
spring lives on as GlassSpring), GlassSpring's FrameAnimation clock
is created only while a spring runs, GlassWindow entrance/exit
animations are built per transition and destroyed after, segmented
selection moves restyle only the old/new cells, context-menu rows
Loader-build separator/check/glyph/shortcut parts only when present,
slider detent Repeater and the traffic-light zoom menu exist
only when used, and GlassPreferences reuses one QSettings object.
Next batch: GlassContextMenu's whole surface (catcher/shadow/panel/
rows) Loader-builds on first open like GlassDialog, menu metrics
compute in one cached model walk, popover click-away/swallow areas
and the window Escape shortcut exist only while used, the traffic-
light expand glyph is the shared cached SVG (no Canvas FBO),
GlassSpring clocks come from one shared Theme Component, SettingsRow
drops its Column layout object, GlassPanel drops its wrapper Item,
the text-field placeholder no longer churns a Loader per clear, a
segmented theme flip restyles only disabled controls, unknown-icon
warnings fire once per name, and resignFocused is a no-op when
nothing was published.
Next batch: GlassSpring integrates the exact analytic damped-
oscillator solution (one evaluation per frame, frame-rate exact,
was <=4 ms Euler substeps), always-visible parts drop their
Loader wrapper (button rims, specular strips, row separators,
section/title/subtitle/badge texts, sidebar icon, popover
shadow/arrow, sheet title/strip, menu row highlight/label),
GroupedSection cards skip GlassPanel edge overlays, segmented
hit-testing is O(1) arithmetic for equal widths, slider a11y
text is cached, and the F11 shortcut exists only where
fullscreen is possible.

Round2 frame-direct pass (per-second frames, both videos):
dialogs are centred floating cards over a grey desaturating wash
(round1 8:04 sheet, 21:30/22:12 auth -- Cancel left, primary
right; stacked accent-top pills for alerts), menus carry a drawn
leading glyph on every row with app-accent hover (round2 2:22,
round1 7:52), the new GlassSharePopover is the round1 7:48 Share
grammar (arrow nub, header, hairlines, grey row hover), sidebars
sit darker than content with grey selection + accent label
(round2 7:41; blue slab is Settings-only, round1 2:50), dark
surfaces are charcoal steps, and keyboard focus is a neutral
ring everywhere (no blue focus). Round1 public tokens/APIs
(focusRing, shadows, small button, toolTip/toolTipAbove) are
preserved on top of the design system.
