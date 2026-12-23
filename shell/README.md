# glass-shell — Qt 6/QML shell

Status: **compiled + offscreen-smoke-tested 2026-12-17** (Ubuntu Qt 6.4.2,
`../scripts/check-compile.sh`) in plain-window fallback mode: Ubuntu noble
ships only Qt5 LayerShellQt, so CMake warns loudly and surfaces stay plain
windows. Real layer-shell behaviour is Arch-only and still untested.
Not bootable-ISO proof; see `../README.md`.
The 2026-12-18 shell deepening (search grammar, launcher icons, brightness,
PAM lock) is **structural-lint only so far — not compiled, not booted**;
the next Arch build + QEMU boot is its proof gate.

Surfaces (layer-shell Windows configured in `src/main.cpp` by objectName;
keyboard policy in `src/surfaces.h`): menu bar and Dock take keyboard
focus only while a menu/context menu is open (arrows/Return/Enter/Escape
work, focus-loss closes, idle keys stay with the app — they were
previously `KeyboardInteractivityNone`, so the QML menu keyboard flow
could never receive a key), wallpaper/banners never, lock exclusive,
panels on demand. Menu bar (28px, exclusive zone, clock, battery only
if present, Search/Controls), Dock (fixed plate, icons magnify upward,
separator before
Downloads/Trash, real apps from XDG desktop entries; Downloads opens
the Downloads folder and Trash opens `trash://` in Files — both real
locations, never Files home; Trash shows empty/full from
`~/.local/share/Trash/files` with a count badge, and its context menu
offers Empty Trash behind a confirm step), launcher grid
(real resolved icon files, letter-tile fallback, type-to-filter, all
four arrow keys move the selection, Enter launches, Escape closes),
search (prefix grammar below), control centre (blue ON/grey
OFF, real nmcli/bluetoothctl/wpctl/brightnessctl via `SystemController`,
unavailable backends labelled and inert, failures shown not faked), lock
(desktop-style, date+time top-centre, PAM password verify when libpam was
present at build time; otherwise a labelled prototype unlock that is
explicitly not authentication; Caps Lock indicator reads the keyboard
LED via `/sys/class/leds` or evdev `EVIOCGLED`, falling back to
labelled typing inference only when no LED is readable), notification
centre (menu-bar clock click;
grouped by app, dismiss/snooze/clear, Focus quiet mode — critical only
banners — persisted in QSettings), banner toasts (top-right, spring entry,
sender timeout, click invokes the sender's default action — opens the
app — and only opens the centre when there is none; stack changes
animate via a stable id-diffed model, no delegate-recreation jump),
widgets panel (clock/calendar/
weather/battery; Edit — or long-press a card — drag-reorders via the
grip, removes, and resizes, layout persisted via
QSettings `ShellPrefs`; weather reads glass-weather's saved
snapshot — selected place, nickname-aware, its °C/°F pref, labelled
"as of" its updated stamp, never presented as live and never
invented, click opens Weather; battery only when present).
Dependency outside `shell/`: `glass-files` honours its argv
(`trash://` or a folder path), so the Dock stacks land on the
right location.

Notifications D-Bus: `src/notificationserver.cpp` is a real
`org.freedesktop.Notifications` server (adaptor: Notify incl. replaces_id,
CloseNotification, GetCapabilities = body+actions only, GetServerInformation,
NotificationClosed/ActionInvoked signals; markup stripped, not rendered; no
image-data/sound/inline-reply). It never steals the service name — if another
daemon owns it, the centre shows that plainly. Verified 2026-12-18 under
`dbus-run-session` + gdbus (Notify→id, replace, close) and offscreen
screenshots (`../screenshots/shell-notifications.png`, `shell-widgets.png`,
`shell-banners.png`; demo items seeded only via `GLASS_DEMO_NOTIFICATIONS=1`
and labelled "(demo)"). Compile + qmllint (0 warnings) + 3s offscreen smoke
passed on Ubuntu Qt 6.4.2 the same day; layer-shell anchoring of the new
top-right surfaces is Arch-only and still untested on a compositor.

Search grammar: `>` actions, `a:` apps, `f:` files (bounded filename walk
of the user's document folders, no content index claimed), `c:` controls &
settings panes, `=` calculator (recursive-descent parser, never `eval`;
Enter copies the result; postfix % takes macOS percent context —
`200 + 10%` = 220 — while `(10%)` or `2*10%` stay a plain /100). No prefix mixes apps/settings/actions/files and
detects expressions. Hinglish synonyms map to real targets: `awaz` →
Sound settings, `tasveer` → Photos, `hisaab` → Calculator, `roshni` →
Display. Settings rows launch the Settings app — pane deep-linking is not
wired in glass-settings yet and the row detail says so.

Lock/PAM: `SystemController::authenticate()` runs `pam_authenticate` +
`pam_acct_mgmt` on a worker thread against `/etc/pam.d/glass-shell` when
that service file exists, else the stock Arch `system-auth` stack
(pam_unix). Wrong passwords shake and stay locked; Escape never unlocks.
Packaging still owes: a `pam` build/runtime dependency and ideally an
`/etc/pam.d/glass-shell` service file (`auth include system-auth` etc.) —
both live outside `shell/` and are not done here.

C++: `AppsModel` scans .desktop files (incl. Flatpak exports), resolves
icon names to real hicolor/pixmaps files, exposes entries/keywords/
categories for search, bounded file search, launches via QProcess;
`SystemController` reads battery/backlight from /sys, radios/volume via
CLI (availability reported separately from on/off), brightness via
brightnessctl with a sysfs-write fallback (clamped 5–100%).
QML singletons `Theme`/`ShellState`; glass = translucent panel + hairline,
SDF refraction belongs in a KWin effect, not faked in QML.

Build (Arch): `sudo pacman -S qt6-base qt6-declarative layer-shell-qt pam cmake ninja`

```sh
cmake -B build -G Ninja && cmake --build build
./build/glass-shell   # needs KWin Wayland session
../scripts/check-shell.sh   # qmllint when available, structural lint otherwise
```

Package: `../packaging/glass-shell/PKGBUILD` (monorepo, builds this dir),
then `../scripts/build-local-repo.sh` → local `[glassos]` pacman repo that
the ISO profile consumes.

Design law: macOS-first, original artwork only, Inter + Noto Devanagari +
JetBrains Mono, 13px density, interruptible no-bounce motion.

Weather widget (Dec 19, 2026): the placeholder card now reads
`System.weatherWidget()` — a read-only view of glass-weather's
places.json (v1 array and v2 object formats, selected index
clamped, nickname shown). No place / no forecast yet keeps the
honest empty state with distinct wording; refreshes on panel
open and every 10 s while open. Consumer harness: 126 checks
(5 weather, 12 surface-keyboard policy). Shell build +
offscreen smoke verified; qmllint
7 pre-existing warnings, none in the weather card.

Keyboard/lock polish (Dec 19, 2026): locking is a ShellState
invariant — it closes every panel, menu-bar menu and Dock
context menu (cancelling dwell/tooltip), and panel toggles
refuse to open while locked, so nothing reappears focused
after unlock. Menus gain Home/End and type-ahead (decaying
buffer, repeated letter cycles); Dock context menu gains
Home/End; Launcher PageUp/PageDown jumps a screenful;
Notification Centre and Widgets scroll with arrows/Page/
Home/End (Widgets: not while editing); the notification
date refreshes while open; partial panel-swipe travel
decays after 800 ms instead of summing stray ticks.

Control Centre (Dec 23, 2026, Pratik): no press-and-hold
anywhere in the panel — clicking Wi-Fi/Bluetooth/Focus
toggles at once; hovering a pill reveals a chevron arrow
and clicking the arrow (or right-click / Right key when
focused) opens the available-devices list (Wi-Fi networks
/ Bluetooth devices / Focus detail) without toggling.
Connectivity is Wi-Fi + Bluetooth only: AirDrop and Screen
Mirroring tiles and every unavailable label are gone;
absent radios show honest On/Off and an empty device list
("No networks found"). Now Playing transport and the
Display/Sound detail chevrons were mouse-only despite their
Accessible.Button role: now Tab-focusable with a focus ring,
Space/Return/keypad-Enter and Accessible press, transport
keeping its honest unusable-status. Keypad Enter and
Accessible press also land on every other focusable shell
control (CircleBtn/Capsule/Edit/Back, PillButton,
ToggleTile). Sliders gain the macOS grammar — Option+arrow
fine-steps 1, PageUp/PageDown jump 25, Home/End hit the
ends, Accessible increase/decrease + a percent description
("No value" when the backend has none) — and stepping at an
end no longer re-fires moved/released, so holding an arrow
at 100% stops re-running the backend CLI/earcon. Press and
knob springs in these controls now honour Reduce Motion.

Reduce Motion spring sweep (Dec 19, 2026): magnification, bounce
and panel entrances already honoured Reduce Motion, but 17
springs still ran under it — Dock window-resize, auto-hide plate
slide, icon/stack shift and press-dip scale; Launcher cell and
Search chip press scale; Widgets slot height, card reflow/drag
scale and battery-bar width; banner displaced/height; lock
reveal and press scale. Every SpringAnimation in shell/qml is
now gated (audit: 0 ungated; banner displaced uses a
zero-duration move, Transitions have no enabled switch). The
search field also gains an Accessible name/description (ghost
suggestion announced with its Tab route), theme selection
colours (new Theme.selection token, glass-ui recipe), and a
Reduce Motion focus ring. Structural lint 0 errors; qmllint
parses with only pre-existing missing-import warnings in this
checkout.

Switch scan + notification card keyboard (Dec 19, 2026): the
Accessibility panel's switch-control scan missed the Listen
pill, the type-to-speak field and its Speak pill (they hide via
parent Row/Column, so gating on their own `visible` would have
scanned hidden controls — the scan now gates on the parents'
conditions, in panel order). Landing on the field holds the
scan so typing is not stolen every 1.6 s; Enter speaks and
resumes at Speak, leaving the field or closing the panel also
resumes, and the field's Accessible name is "Type to speak"
(new `TextFieldLike.accessibleName`, placeholder stays the
instruction). Notification cards were mouse-only for their own
click (the default action): in the centre they are now
Tab-focusable under Keyboard navigation with a focus ring
(white on the Classic caption plate), Space/Return/keypad-Enter
and Accessible press activate, the Accessible name carries
app + summary (plus "Critical" at urgency 2), and the
description only promises "Opens the app" when a default
action exists. Banners take no Tab focus, as before. The pill
keys inside a card do not double-fire the card (guarded on the
card's own activeFocus, since PillButton does not accept the
key event).

Lock/Dock/Widgets/MenuBar keyboard+a11y (Dec 19, 2026): the lock
screen's bottom-right cluster was mouse-only — the accessibility/
power circles, Sleep/Restart/Shut Down/Accessibility pills and
the Reduce Motion/Transparency toggles now Tab from the password
field (always tabbable at the lock, not gated on Keyboard
navigation), take Space/Return/keypad-Enter and Accessible press
through one activate() per control (confirm step and shared-pref
writes unchanged), show a focus ring, and Escape hands focus back
to the auth field instead of stranding it on a destroyed pill.
The no-PAM prototype Unlock is likewise keyboard/Accessible
reachable (its password field is hidden), and the show-password
eye / log-in button gain Accessible press (no extra Tab stops
inside the capsule). The confirm pill's width spring was the one
spring the Reduce Motion sweep missed — audit is now 84 springs,
0 ungated. The Dock context menu gains menu-bar type-ahead
(decaying buffer, repeated letter cycles, disabled rows skip,
buffer resets on open/close). In Widgets, the weather card
(click-to-open, Accessible.Button but mouse-only) is now
Tab-focusable under Keyboard navigation outside edit mode with
Space/Return/keypad-Enter + Accessible press and a focus ring;
the edit-mode remove badge and drag grip get the same treatment
(grip press moves one slot down and refocuses its recreated
delegate; the Up/Down pills remain the either-way route; badge
activation lands focus on Edit/Done). Menu-bar titles and status
items (back/undo/redo, Wi-Fi/Bluetooth/sound/battery with state,
Search, Control Centre, Widgets, Display, Now Playing,
Accessibility, Nearby/Stage/Mirroring/Backup, input source, fast
user, Focus, clock with its shown date/time) gain Accessible
Button names + press actions — the bar takes no keyboard while
idle, so press is the screen-reader route; dictation had a role/
name but no press action. Title/Display/Vision-menu toggles are
shared helpers so mouse and press cannot drift.
Also `SliderLike` used `Keys.onPageUp/PageDown/Home/EndPressed`,
which QtQuick does not provide — the shell failed to load at
all in the Ubuntu Qt 6.4 offscreen smoke; those four keys are
now handled via a generic `Keys.onPressed` guard.

Search prefix chips keyboard/a11y (Dec 19, 2026): the chips
(All / > Actions / a: Apps / f: Files / c: Controls / = Calc)
were mouse/typing-only. Under Keyboard navigation they now
join the field's Tab cycle — Tab walks results, then the
chips, then wraps back to the field with the selection reset
(Shift-Tab mirrors; with no results Tab goes straight to the
chips) — while typing and arrow selection never leave the
field. Space/Return/keypad-Enter and Accessible press run
the same activate() as a tap: the prefix is inserted, the
typed term kept, focus handed back to the field. Escape on a
chip returns to the field (Escape there still closes). Chips
are Accessible RadioButtons ("Apps only", description names
the inserted prefix, checked = current mode) with a focus
ring — white on the accent-filled active chip, where the
accent ring token would be invisible. The press scale spring
was already Reduce Motion-gated; the ring is instant.
Verified: structural lint 0 errors, qmllint parses (61
warnings, all the pre-existing unresolved-GlassShell-import
class; baseline 58, the delta is the new Theme references),
consumer harness 126 checks, shell build + 4 s offscreen
smoke with no Search QML errors, and a qmltestrunner
micro-test of the chip Tab walk/wrap + activation keys.
Not compositor-proven: layer-shell focus behaviour on Arch
still owed, as for the rest of the shell.

Search chips dwell route (Dec 19, 2026): the prefix chips were
the one Search control Dwell control could not reach (Dock,
PillButton and ToggleTile already dwell). Resting the pointer
on a chip now fills a 2px bar along its foot (white on the
accent-filled active chip) and activates after the same 1.2 s
pause through the same activate() as tap/keys/Accessible press;
moving >8px restarts, leaving cancels, once per entry. A pause
that outlives the overlay cannot fire into a closed Search
(win.open guard + cancel on hide, since hiding may not deliver
onExited). Springs audit re-run with this: 84 SpringAnimations
in shell/qml, all Reduce Motion-gated, 0 ungated. Verified:
qmllint against the built GlassShell module shows only the one
pre-existing warning (line 79 join), full shell build + 4 s
offscreen smoke clean. Not compositor-proven: real pointer
dwell on Arch still owed, as for the rest of the shell.

Dock/Launcher/scroll-bar Accessible (Dec 19, 2026): the Dock had no
Accessible roles at all — app icons (recent/running in the
name/description), Downloads/Trash stacks (Trash count in the name)
and context-menu rows (disabled status rows readable, inert) now
take Accessible press through the same activateEntry/activateStack/
contextAction as click; no Tab stops, the surface takes no keyboard
while idle (menu-bar grammar). Launcher cells are Accessible Buttons
(press selects + opens, description announces Selected), the search
field is named "Search applications", empty/status lines are
StaticText. GlassScrollBar reports as an Accessible ScrollBar with
percent-scrolled description and increase/decrease paging the target
by the track-click page size, ignored when content does not
overflow. Verified: structural lint 0 errors, qmllint no new
warnings (Dock 3 + Launcher accessibleName are pre-existing classes),
consumer harness 126 checks, shell build + 6 s offscreen smoke
clean. Not compositor-proven: real screen-reader traversal on Arch
still owed, as for the rest of the shell.

Menu-row Accessible (Dec 19, 2026): menu-bar titles and status
items gained Accessible names/press in an earlier chunk, but
the dropdown rows themselves — and submenu rows — were still
mouse/keyboard only, so a screen-reader user could open a menu
and not read or run anything in it. Rows are now Accessible
MenuItems: name is the label, checkable/checked mirror the
checkmark, the description carries Unavailable / Has submenu /
the row detail / Highlighted, and Accessible press runs the
same activate() as click (submenu opens, enabled row runs,
disabled row inert); separators stay role-less. No Tab stops:
the bar takes keyboard only while a menu is open and
arrows/type-ahead own it then, as before. Not
compositor-proven: real screen-reader traversal on Arch still
owed, as for the rest of the shell.

Search result Accessible (Dec 19, 2026): result rows were
mouse/keyboard only — focus stays in the field (arrows + Enter),
so a screen-reader user could not hear or run a result. Rows are
now Accessible ListItems (label; kind/detail/Selected in the
description; press selects and runs the same activate() as
click/Enter, no Tab stop added), and the empty/status lines are
StaticText. Verified: structural lint 0 errors, qmllint against
the built GlassShell module shows only the pre-existing line-79
join warning, consumer harness 126 checks, shell build + 6 s
offscreen smoke clean (pre-existing Dock icon warnings). Not
compositor-proven: real screen-reader traversal on Arch owed.

Contextual Accessible names + duplicate suppression (Dec 19, 2026):
repeated pills announced only their label, so tabbing Notification
Centre / Widgets edit mode / a notification card gave a screen
reader "Clear, Clear, Dismiss, Remove, Up" with no row context.
PillButton gains accessibleName/accessibleDescription (empty keeps
the label); NotificationCard action/Snooze/Dismiss pills name the
notification summary, NotificationCentre Clear names the app group
(and Clear all the count, Focus its held-banner state), Widgets
edit pills name the widget (Remove/Make small/Move up/Add). The
other half was duplication: inner label/subtitle/summary/body
texts announced again after the control's own name/description —
PillButton, ToggleTile, Control Centre Capsule, NotificationCard
and Widgets card inner texts are now Accessible.ignored, with the
card description carrying the actual reading (clock time+date,
calendar month+today, battery percent/no-battery, weather high/low/
as-of; the 49 calendar grid cells no longer announce singly).
Lock screen: name/password fields gain Accessible names (they had
none — only placeholder text), date/time/lock-message/display
name/error/hint/Caps Lock/lock-notification cards are explicit
StaticText, and the refraction-ghost/shadow date-time copies,
placeholders and avatar initial are ignored so nothing announces
twice. Lock still carries zero Vision text; menu bar still
"Vision" only. Notification Centre/Control Centre/Accessibility
panel titles, status/failure lines, group headers, empty and
snoozed lines, detail info rows (combined "key: value") are
explicit StaticText. Verified: structural lint 22 files 0 errors,
qmllint on touched files 1 pre-existing warning (WidgetsPanel
indexOf), full shell CMake build clean, 6 s offscreen smoke with
no QML errors in touched files (pre-existing Dock icon warnings).
Not compositor-proven: real screen-reader traversal on Arch owed,
as for the rest of the shell.

Dwell control completion (Dec 19, 2026): Dwell covered the Dock,
PillButton, ToggleTile and Search prefix chips, but not the
surfaces a dwell user actually opens things from. Launcher cells,
Search result rows, Control Centre circles/capsules and the
notification card body (centre + banner) now rest-to-click after
the same 1.2 s pause (bar along the foot; white on accent/Classic
plate), moving >8px restarts, leaving cancels, once per entry,
through the same activate()/clicked()/cardClicked() as click,
keys and Accessible press. Guards: a pause that outlives its
surface cannot fire into it (Launcher/Search open, Control Centre
open, centre-open for centre cards, never while locked); Launcher
and Search rows arm on entry but start only on real pointer
motion, so filtering/scrolling a fresh delegate under a stationary
cursor cannot dwell-activate while typing/keyboarding. Verified:
structural lint 22 files 0 errors, qmllint on touched files only
the pre-existing SearchOverlay join warning, consumer harness
126 checks 0 failures, full shell CMake build clean, 6 s offscreen
smoke with no QML errors in touched files (pre-existing Dock icon
warnings). Not compositor-proven: real pointer dwell on Arch still
owed, as for the rest of the shell. Remaining dwell gaps: menu-bar
titles/status items and menu rows, Widgets cards, Lock pills
(PillButton already dwells), sliders.

Dwell completion (Dec 19, 2026): those remaining gaps close.
MenuBar gains one shared DwellArea component (HoverHandler-driven,
so title tracking / row highlight / submenu hover-intent are
untouched) across titles, status items and menu/submenu rows,
each firing its click/Accessible function; per-site arming means
a title dwell only ever opens (hover tracking already switched
the open menu to the title under the pointer, so resting there
cannot toggle it shut), disabled/separator/submenu-already-open
rows are inert, and no row fires after its menu closes or while
locked. Widgets: only the weather card dwell-activates (the
panel's only click-activating card, same activate()); clock/
calendar/battery show no bar and fake nothing; closed/editing/
locked cancels mid-pause. SliderLike: resting on the track sets
the value at the pointer through setTo() (same moved+released
commit as keyboard steps), the leading-glyph zone dwells to
leadingClicked (mute) and never sets value, press/drag consumes
the pause so no dwell commit follows a drag, disabled/hidden
cancels. Verified: structural lint 22 files 0 errors, qmllint
MenuBar zero warnings with module import path (Widgets/Slider
only pre-existing unresolved-import class), SliderLike offscreen
qmltestrunner harness 11/11. Not compositor-proven: real pointer
dwell on Arch still owed, as for the rest of the shell. Known
edges: dwell cannot close an open menu by its title (by design);
confirm Restart/Shut Down needs leave + re-enter to dwell-confirm;
a slider under a stationary cursor when its panel opens starts
the pause (no motion-arm, same as Control Centre controls).

Liquid Glass material (Dec 19, 2026, dedicated team): one shared
material recipe now runs through every shell surface. Theme gains
edge tokens (specular / rimTop / rimBottom / innerGlow /
glassSheenTop / glassShadeBottom, mirrored in glass-ui Theme);
shell GlassPanel (Dock plate, menus, Control Centre, Search,
Launcher, Widgets, Notification Centre, Accessibility) renders
vertical light falloff + diagonal sheen + inner glow ring +
specular top rim and bottom rim shade fading before the corners
+ four-layer soft shadow. MenuBar bar, NotificationCard and lock
capsules read the same tokens/recipe. Dark + light covered;
Reduce Transparency flattens every edge (tokens transparent,
opaque panel, firmer hairline), Increase Contrast strengthens
rims, Reduce Motion untouched (material is static). KWin effect
shader: reversed smoothstep fixed (GLSL undefined), in-shader
safety caps (bezel/rim vs half-size, dispersion <=1px, specular
capped, UV half-texel clamp, final clamp), glslangValidator
clean. Screenshot proof harness:
shell/tests/run-liquid-glass-proof.sh (dark / light /
reduce-transparency, fresh filenames) -- needs a Qt6 qml tool;
sandbox had none runnable, so proof images are owed on Arch/VM,
as is real KWin refraction. Polishing-team handoff: judge rim
strength on Pratik's VM wallpaper; tokens are the single knob.

Shell polishing pass (Dec 19, 2026): Theme polishing tokens
(radiusDock/radiusMenu/radiusTooltip, controlSpecular/
controlShade/cardSheen/pressedShade/knobShadow) + reusable
GlassEdge (weaker control/card rim: sheen falloff, inner glow,
fading specular) applied to PillButton, ToggleTile,
TextFieldLike, SliderLike knob (+shadow), Dock tooltip
(radiusDock plate), MenuBar menus (radiusMenu), Control Centre
Now Playing/Display cards, Widgets cards, Launcher selection
plate, Search selection pill. Panels already share GlassPanel;
lock capsules already carry LockGlassSheen. Tune only via Theme
tokens. qmllint: only pre-existing unresolved-import warnings.
Proof screenshot still owed (sandbox qml loader broken).

Stage strip dwell (Dec 19, 2026): the desktop Stage strip was
the last click-only shell surface (recent apps, Downloads/Trash,
Widgets card) -- wallpaper never takes keyboard focus, so its
non-pointer routes are Accessible press and now dwell, same
1.2 s grammar as MenuBar (rest to click, >8px restarts, leave
cancels, once per entry, press supersedes, nothing while locked
or after Stage is switched off mid-pause). Cells gain a hover
highlight (Reduce-Motion-gated fade), Trash announces its item
count, Widgets announces clock + battery, inner cell texts are
ignored so nothing is read twice, the strip fade honours Reduce
Motion, and click-wallpaper-to-reveal no longer fires while
locked. Verified: structural lint 22 files 0 errors; qmllint
only the pre-existing unresolved-GlassShell-import warning
class. Not compositor-proven: real pointer dwell on Arch still
owed, as for the rest of the shell.

Shell polishing next (Dec 19, 2026): every-corner audit of
shadow/button/layout/broken icons. Broken-icon fixes: MenuBar
custom Back/Undo/Redo and menu checkmarks were unicode glyphs
(‹/↶/↷/✓, font-dependent, could render as tofu) -- now drawn
SystemIcon glyphs (new undo/redo; chevron-left/check existed)
with fixed 24x22 hit areas; Dock/Stack icon cells showed an
empty hole while loading (plate now shows until Image.Ready);
Wallpaper Stage recents had no broken-icon fallback at all
(initial plate, Launcher/Dock parity). Shadow/button/layout:
GlassPanel shadow layers now shrink their corner radius by
their side inset so shadow corners share the panel corner
centre; GlassEdge and NotificationCard gain the missing
bottom rim shade (GlassPanel parity); PillButton press uses
Theme.pressScale + pressedShade colour feedback; ToggleTile
glyph circle gains GlassEdge; radius literals that exactly
match tokens now read them (Dock radiusMedia, Search
radiusCard, Launcher windowRadius, ControlCentre radius/
radiusButton, Widgets radiusDock, NotificationCard
radiusCapsule/radiusMedia). Verified: structural lint 23
QML files 0 errors, no unicode glyphs left in shell/qml.
Not verified here: qmllint/CMake/consumer harness (no Qt6
moc/qmllint in sandbox) and compositor/VM look -- owed on
Arch/VM, as for the rest of the shell.

Shell polishing tokens 2 (Dec 19, 2026): Theme gains
radiusSmall (8), radiusControlCard (23, the Control Centre
large-card corner) and dwellMs (1200, the one dwell-to-click
rest time -- was a literal in 11 files). Exact-match radius
literals now read tokens: MenuBar/Dock radiusChip, Dock
context menu radiusMenu, Wallpaper windowRadius/radiusMedia,
Widgets radiusSmall, LockScreen cardRadius/radiusCard/
radiusCapsule, ControlCentre radiusControlCard/radiusSmall.
Real fix: Control Centre Sound and detail cards lacked the
GlassEdge rim the Display card already had -- added, so all
large cards share the same edge light. Capsule radii that are
exactly half their height stay literal geometry. Not verified
here: qmllint/compositor look (no Qt6 tool in sandbox) --
owed on Arch/VM, as for the rest of the shell.

Broken-icon polish (Dec 19, 2026): one resolver for every shell
icon -- Apps.resolveIconName covers all freedesktop contexts
(apps/places/devices/mimes/actions/categories/status/preferences/
emblems), XDG data dirs, MacTahoe -> hicolor/flatpak -> breeze,
scalable before fixed sizes. Notification app_icon names resolve
through it (bell only when truly unresolved); Dock Apps cell and
Downloads/Trash stacks use it instead of hard-coded theme paths.
Menu-bar semantics fixed: Display = monitor glyph (not brightness
sun), Nearby = broadcast arcs (not share nodes), VPN pill gains a
shield glyph, backup tooltip says Backup. Search calculator rows
get a calculator glyph; weather widget icon follows the saved
condition (storm/snow/rain/cloud/sun, cloud when empty). Unknown
SystemIcon names warn in dev and draw a warning glyph, never a
quiet ring. Gaps: Phosphor system-symbol adoption (research spec)
and real-session icon proof on Pratik's VM still owed; redo state
still has no canRedo backend signal.

Shell polishing press grammar (Dec 19, 2026): press depth was
scattered 0.90-0.98 across eight files; now one gel grammar --
Theme.pressScale 0.97 for controls (research spec), pressScaleIcon
0.92 for tiny round icon buttons, Dock/Launcher/Search/Lock/CC/
ToggleTile all read the tokens. Same pass tokenises the CC
hold-to-details ring (holdMs/holdResetMs), Dock launch bounce,
Widgets edit jiggle, app-tile corner (radiusTile), Dock letter
fallback size, and warning amber (caps-lock x3 was a literal;
lock keeps its own light snapshot via warningOnLight).
Notification urgency now uses Theme.danger instead of a second
red. Verified: brace balance 23 QML files, no pressed-scale
literals left. Not verified: qmllint/compositor look (no Qt6
tool in sandbox) -- owed on Arch/VM.
Shell polishing 3 (Dec 19, 2026): menu bar is now a clear glass
strip (Theme.menuBarGlass, fill alpha 0.18 dark / 0.32 light,
near-opaque under Reduce Transparency / Increase Contrast,
wallpaper tint applies) instead of the dark chrome slab the
research sampled; bottom hairline + top specular kept. Real
fix: menu-bar Redo was gated on canUndo (research-flagged) --
FocusedApp gains a canRedo property and a redo-aware
SetFocusedApp overload (7-arg; the 6-arg form stays for older
glass-ui senders and mirrors canUndo), Redo colour/enabled/
dwell/Accessible all read canRedo, and the custom-controls
capsule shows when only redo is available. Glass-ui sender
still needs to pass win.canRedo (outside shell scope).
Tokens: ToggleTile press reads Theme.pressScale and
BannerToasts stack-height reads panelInMs (holdMs/holdResetMs
and Dock letter size landed in a parallel chunk). Verified:
brace balance 23 QML files, no hold literals left, naming law
intact (menu bar Vision only, lock zero Vision text). Not
verified here: qmllint/CMake/compositor look (no Qt6 tool in
sandbox) -- menu-bar legibility over bright wallpaper and the
canRedo D-Bus overload are owed on Arch/VM, Pratik's screen
is the verdict.


Shell polishing tokens (Dec 19, 2026): on-accent/classic-caption
white is Theme.onAccent (MenuBar/NotificationCard literals gone);
GlassPanel shadow falloff is Theme.shadowOpacities; ghost text +
scroll thumb share ghostOpacity, Dock running indicator
dockIndicatorOpacity, slider knob shadow knobShadowOpacity;
keyboard focus ring weight focusBorderWidth (CC/Widgets);
Launcher fallback plate radiusLauncherPlate; lock capsules read
radiusControlCard. Verified: brace balance, no target literals
outside Theme. Not verified: qmllint/compositor look (no Qt6
tool in sandbox) -- owed on Arch/VM.
