# Vision OS — Motion + Sound spec & shell animation audit

Owner: Motion+Sound team. Scope: this doc, `assets/sounds/`,
`scripts/motion-audit.sh`. **No QML edited** — shell/glass-ui teams implement.
Audit snapshot: Dec 18, 2026 (tree changing under parallel teams; re-run
`scripts/motion-audit.sh` for current state).

Principles (from Liquid Glass study): springs mostly **no bounce**, preserve
velocity, **interruptible** (retarget mid-flight, never restart from zero),
dragging 1:1 with pointer, animation never delays input, glass deforms
1–3% on small controls and ~0 on windows. Sound: scarce, quiet, struck
glass, never Apple/Microsoft samples or melodies.

---

## 1. Audit findings (what exists today)

Run: `scripts/motion-audit.sh` (exit 1 = hard cuts/missing sounds).

| # | Finding | Evidence | Severity |
|---|---|---|---|
| A1 | Control Centre, Launcher, Search, Notification Centre, Widgets **hard-cut** in/out | `visible: ShellState.*Open` with no opacity/scale/offset Behavior in those files | P0 feel |
| A2 | **No menu tracking at all** — File/Edit/View/Window/Help are inert text | `MenuBar.qml` titles, no menu/popup/tracking code | P0 feel |
| A3 | Dock magnification: hovered icon scales 1.22 alone, **no neighbour falloff** (warped ruler missing); plate fixed, bottom origin, centred — good | `Dock.qml` Behavior on scale, `Theme.springMs` OutCubic | P1 |
| A4 | One token does everything: `springMs: 320` OutCubic for dock/dialog/sheet; `fadeMs: 180` in glass-ui only. Shell `Theme.qml` has **no fadeMs / reduceMotion** (glass-ui Theme has both, reduceMotion→0) | `shell/qml/Theme.qml:28`, `apps/glass-ui/qml/Theme.qml:41-42` | P1 |
| A5 | Lock: password reveal fades 220ms, wrong-password shake 50/80/70/60ms sequential — decent; **unlock itself hard-cuts** (lock surface `visible: ShellState.locked`, no exit transition into desktop) | `LockScreen.qml` | P1 |
| A6 | Banners: real `SpringAnimation spring:2.4 damping:0.32` + opacity — best motion in shell; keep, tune per §3 | `BannerToasts.qml:26` | ok |
| A7 | Dialog/sheet/popover/context-menu in glass-ui animate opacity+scale/y — good base; scale origin must be anchor point, not centre (verify) | `GlassDialog/Sheet/Popover/ContextMenu.qml` | P2 |
| A8 | Window open/close/minimise/maximise/fullscreen: **no shell/KWin animation spec wired** (KWin effects are glass refraction only) | no window animation code in shell | P1 |
| A9 | **No sound playback anywhere**; volume via wpctl only | grep pw-play/SoundEffect: none | P1 |
| A10 | Hard-coded durations scattered: 180 (toggle, banner), 220 (lock), shake steps | inventory in audit script output | P2 |

What is already right: Behavior-based retargeting (interruptible by
construction), dock plate never grows, bottom transform origin, blue-ON
toggle colour animation, glass-ui reduceMotion zeroes durations.

---

## 2. Motion tokens (implement in both Theme.qml files, identical)

Replace single `springMs` with named tokens. Values are original
recommendations, tuned for 60–185 Hz (Pratik's panel is 185 Hz; frame
budget 5.4 ms there, 16.7 ms at 60 Hz — animate transform/opacity only).

| Token | Use | Duration | Curve |
|---|---|---|---|
| `fadeMs` | colour/opacity micro | 160 ms | OutCubic |
| `popMs` | menus, popovers, context menus | 180 ms in / 130 ms out | cubic-bezier(0.2, 0.9, 0.25, 1) |
| `panelMs` | Control Centre, Widgets, Notification Centre | 280 ms in / 220 ms out | spring ζ=1.0, response 0.32 s |
| `searchMs` | Search overlay | 240 ms in / 180 ms out | spring ζ=0.95, response 0.30 s |
| `launcherMs` | Launcher grid | 320 ms in / 240 ms out | spring ζ=0.9, response 0.36 s |
| `windowMs` | window open/close/restore | 300 ms | spring ζ=0.92, response 0.34 s |
| `minimiseMs` | minimise to Dock / restore | 420 ms | spring ζ=0.95, response 0.45 s |
| `unlockMs` | lock → desktop | 450 ms | spring ζ=1.0, response 0.45 s |
| `dockMs` | dock magnification follow | continuous | spring ζ=0.85, response 0.22 s (pointer-tracked, not timed) |
| `shakeMs` | wrong password | 260 ms total | keyframes §5 |

Spring → QML mapping: prefer `SpringAnimation { spring: k; damping: c }`
with mass 1: response T ≈ 2π/√k, ζ = c/(2√k).
- ζ=1.0, T=0.32 → k≈386, c≈39 → QML `spring: 3.9; damping: 0.39` is **not**
  the same scale: Qt SpringAnimation spring/damping are unitless
  (spring 0–5 typical, damping 0–1, 1 = critical-ish). Calibrate in
  harness: start `spring: 3.0; damping: 0.85` for panel, `spring: 2.4;
  damping: 0.32` already used for banners is bouncy — banners may keep
  slight overshoot, panels must not.
- Where Behavior+NumberAnimation is used, retargeting preserves position
  but **not velocity**; acceptable ≤300 ms, not for dock/drag (use
  SpringAnimation or direct pointer mapping there).

Interruptibility rules (acceptance-testable):
1. Reverse any panel/menu/window animation at 25/50/75% — position jump
   ≤1 px, no restart-from-zero, no opacity flash.
2. Input during animation acts on final state immediately (clicking a
   toggle mid-panel-slide toggles it; Esc mid-open closes from current frame).
3. Dragging (window, slider, dock reorder) is 1:1, zero easing lag;
   release velocity feeds the settle spring.
4. Reduce Motion: durations → 0 or crossfade ≤80 ms, no scale/translate,
   no magnification (dock icons static size, highlight only), shake → red
   ring pulse once. Wire shell Theme like glass-ui (`reduceMotion ? 0 : …`)
   and persist from Settings > Accessibility.

---

## 3. Surface specs

### Dock magnification (warped ruler)
- Icon base 44 px in 64 px plate (current, centred 10/10 — keep).
- Scale by pointer distance: `s(d) = 1 + (Smax−1)·exp(−(d/σ)²)`,
  Smax = 1.45, σ = 1.6 icon pitches (pitch 54 px → σ≈86 px). Neighbours
  visibly swell; total dock width grows, plate height/top/bottom fixed,
  icons grow upward from bottom baseline (current origin — keep).
- Pointer-tracked spring (dockMs), not timed hover boolean; leaving dock
  settles with same spring, no snap. Running-dot stays on baseline.
- Tooltip: after 350 ms dwell, fade 120 ms, 8 px above icon top.
- Bounce on launch: icon hops −14 px, spring ζ=0.55, max 2 hops, stops
  the frame the window appears. Badge pop: scale 0.6→1, ζ=0.6, 220 ms.

### Menus (build tracking, A2)
- Click title → menu opens popMs, scale 0.96→1 + opacity, origin at title.
- While open, hovering sibling titles switches instantly (≤1 frame, no
  re-animation); press-drag-release selects (release over item activates).
- Submenu: 180 ms hover intent, safe-triangle corridor (diagonal move to
  submenu must not close it), opens 120 ms.
- Type-select with repeated-letter cycling; full keyboard nav; Alt shows
  alternates; disabled item explains why on hover (why-disabled + fix).
- Menu bar itself: auto-hide in fullscreen, reveal on top-edge hover
  200 ms slide, hide after 800 ms away.

### Panels (Control Centre / Widgets / Notification Centre / Search / Launcher)
- Enter from anchor edge: Control Centre from top-right (y −12→0, scale
  0.98→1, opacity), Widgets/Notification Centre slide from right
  (x +24→0), Search scale 0.97→1 + y −8→0 centred, Launcher fade+scale
  0.98→1 with icon stagger 12 ms/item capped 120 ms total.
- Exit is faster than enter (table §2), same path reversed, interruptible.
- Scrim: wallpaper dim 0→18% with panel, click-outside/Esc closes.
