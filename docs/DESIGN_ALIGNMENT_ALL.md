# Vision OS — Design Alignment + Motion System (Team 8, all apps + shell)

**Date:** 2026-12-18 IST · **Owner:** Team 8 (animation / smoothness / alignment /
design-system polish) · **Scope:** all 38 `glass-*` apps, `shell/`, `glass-ui`
(read-only audit) · **Deliverables:** `iso/docs/team8/Team8Motion.qml`,
`iso/docs/team8/Team8Controls.qml`, this file, demo screenshots in
`iso/screenshots/apps8/team8/`. No ISO built, no existing file edited.

**Why the components live in `docs/team8/`:** `glass-ui/CMakeLists.txt` lists
`QML_FILES` explicitly — there is **no glob/auto-include**, and Team 8 ownership
is new-files-only (Team 6 owns dialog/window in glass-ui). §9 gives the exact
coordinator wiring to register them. Until then they load as directory types
and are qmllint-clean standalone (see §10 for the exact command + a Qt 6.4
inline-component heap bug every future editor must know about).

**Sources:** `deep-parts/27-animation-sound-haptics.md` (rows 27-A01/A02,
27-C04/C05/C08–C12/C20/C21, RM classes, I2575 protocol),
`deep-parts/08-settings-tree.md` §1 (sidebar 232, column 560–640, groups r12,
rows 38 — reconciled with shipped code in §2), `glass-ui/qml/Theme.qml`
(tokens), measured audit of every app's QML (2026-12-18 ~13:10 IST snapshot;
other teams were landing pane files concurrently, so counts will drift —
the *deviations* are the durable part).

---

## 1. Motion tokens (Team8Motion / Team8Controls)

One spring engine (`Team8Motion.SpringValue`, duplicated verbatim inside
Team8Controls so each file is self-contained pre-registration — coordinator
dedupes on registration, §9):

- **Critically damped, ζ = 1.0, no bounce, no overshoot — ever, on chrome.**
  `dampingRatio` is clamped to ≥ 1 unless a data surface (gauge/chart,
  deep-27 `needle`) explicitly sets `allowOvershoot`.
- **Response R** maps to ω = 2π/R, so a step settles ≈99 % at t = R.
- **Interruptible at any frame:** `setTarget()` touches only the target;
  value + velocity are preserved, so the interrupt-frame jump is **0 px by
  construction** (deep-27 I2575 tolerance is ≤ 0.5 px). Reversing, retargeting
  to a third pane, or spamming 10 switches is one continuous retarget chain —
  nothing queues, nothing sticks, end state is pixel-exact (spring snaps to
  target inside epsilon).
- **Velocity inheritance:** gesture release passes px/s via
  `setTarget(target, velocity)`; flick momentum carries before returning.
- **Input is never delayed:** state commits and the incoming pane/panel is
  `enabled` on frame 1; animation is a cosmetic tail (deep-27 `Y*`).
  Outgoing panes are disabled immediately so they never eat clicks.
- **Reduce Motion** (`Theme.reduceMotion`, read live): spatial travel → 0,
  transitions become a **100 ms opacity fade in final geometry** (RM1);
  controls commit instantly (RM0) with an 80 ms colour fade so the change is
  perceivable. Direct manipulation (thumb drag) still tracks 1:1 — that is
  input, not animation. RM toggled mid-flight shortens in-flight springs to a
  ≤120 ms fade-complete with no new travel initiated (27-R09; the ≤12 px of
  already-started pane travel decelerates rather than snapping — a snap would
  itself be a jump).
- **Transform/opacity only.** Nothing animates layout except `Disclosure`
  height, which is the accordion's point (27-C21). dt is clamped to 33 ms
  (27-X07 spiral guard); substeps ≤ 4 ms keep the fastest token stable.
  Idle springs stop their `FrameAnimation` — 0 repaints at rest.

| Token | R / duration | Used for | Deep-27 row |
|---|---|---|---|
| `micro` | R 0.12 s | press settle, knob stretch, thumb grab scale | C01 |
| `snap` | R 0.18 s | toggle thumb, segmented pill, selection pill, chevron | C04/C08/C20/C21 |
| `control` | R 0.24 s | disclosure, panel morph | C19/C21 |
| `window` | R 0.32 s | window/panel enter (scale .96–.98→1, rise 8 px) | S01/C38 |
| `page` | R 0.42 s | card expand with mass | A04 |
| pane | 200 ms, 12 px | Settings sidebar pane switch, direction-aware | A01 |
| subpage | 200 ms, 28 px | push/pop inside a pane (deeper than pane) | A01 ext. |
| fade | 140 ms | track/label/hover colour | C04/C08 |
| RM fade | 100 ms | Reduce-Motion opacity-only path | RM1 |
| exit | 0.65 × enter | all exits (panel R .32 → .21) | Part 6 rule |

Existing tokens reconciled: `Theme.springMs` 320 ≈ `window`, `Theme.fadeMs`
180 is slower than the 140 colour fade and is currently (mis)used for
everything from sidebar selection to panel colour — see audit §7. Shell
`Theme.qml` has its own `panelInMs 280 / panelOutMs 220 / popInMs 180 /
popOutMs 130` with **no Reduce-Motion handling at all** (shell Theme has no
`reduceMotion` property) — §8.

### Components

**`Team8Motion` (root = pane-transition host).** Children are full-size
panes in sidebar order; do not anchor them or bind `visible/x/opacity` — the
host owns geometry. `show(index, direction)`, `push(index)`, `pop(index)`,
bindable `currentIndex` (direction inferred from index order), `mode:
"pane" | "subpage"`, `transitioning`, `settled(index)`. Each pane has its
own x + opacity spring, which is what makes third-pane retargets and
mid-flight reversals jump-free. Incoming pane stages off-position *before*
first paint when entering from hidden. Search-results swap stays 0 ms
(27-A01) — do not route search through the host.

Inline components (usage `Team8Motion.PanelTransition { … }` etc.):

- **`SpringValue`** — the engine above; `value/target/velocity/response/
  dampingRatio/epsilon/reduceMotion`, `setTarget(t, v?)`, `jumpTo(v)`,
  `step(dt)` (deterministic QA), `settled()`.
- **`PanelTransition`** — popover/panel/sheet/dialog content: enter
  scale .96→1 + rise 8 px + fade, window spring; exit 0.65×, input off
  immediately, visible until settled; reopening mid-close retargets with no
  jump. Caller owns x/y/width/height (anchors welcome); scale/rise apply to
  inner content so they never fight layout. RM1 fade-only.
- **`WindowTransition`** — gentler preset (scale .98) for window content
  enter/exit (27-S01/S03). Wrap the content item; the Window frame itself is
  the compositor's business.
- **`SelectionPill`** — sidebar/tab highlight that slides (27-C20): set
  `targetX/Y/Width/Height`, pill springs there; first placement is exact
  (never slides from 0,0); arrow-key repeat retargets continuously without
  lagging selection. Radius 9 = sidebar row radius.
- **`Disclosure`** — accordion (27-C21): height springs at control response,
  content fades + rises 8 px, chevron rotation is caller's binding
  `rotation: progress * 90`. RM: final height frame 1, fade only.

**`Team8Controls.Team8Toggle`** — drop-in for `GlassToggle` (same `on` /
`toggled(bool)`): 44×26, knob 20 inset 3, thumb snap spring, track colour
140 ms (80 RM), knob stretches to 24 while pressed (micro), **drag 1:1 with
flick-velocity commit** (27-C05: >300 px/s beats position), click commits on
release, signal emitted before the spring moves (frame-1 commit; if the
parent declines the write-back the thumb springs home — no stuck state),
keyboard Space/Return, instant focus ring, disabled 0.45 opacity.

**`Team8Controls.Team8Slider`** — drop-in for `GlassSlider` (`from/to/value/
moved`): track 6 r3, thumb 20, **thumb centre inset 10 px so it is flush
with the control edge at min/max** (GlassSlider overflows the row edge by
10 px — audit §7), fill ends at thumb centre, value bubble fades 100/140 ms
