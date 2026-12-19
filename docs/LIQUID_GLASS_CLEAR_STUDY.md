# Liquid Glass Clear — material study (Dec 19, 2026)

Source: Pratik's macOS screenshot (Clear setting, not Tinted).
Studied behaviour only; no wallpaper/assets copied.

- **Colour is the wallpaper.** CC pills read blue because the art
  behind them is blue; the Dock reads green over green art. The
  material itself is neutral: near-transparent white veil
  (~0.06-0.17 alpha) + blur + saturation lift (~1.35) in the
  compositor. A charcoal/blue-grey fill is Tinted, not Clear.
- **Menu bar is fully transparent.** No fill, no strip, no
  hairline; white text/icons directly on wallpaper. Only the
  open Control Centre glyph gets a soft pill highlight.
- **Control Centre has no panel.** Pills/cards float directly on
  wallpaper with ~10px gaps; toggle pills are full capsules
  (radius = height/2), cards radius ~26, icon circles a lighter
  white step, sliders white track. Each pill carries its own
  specular hairline (white ~35-40% top) and soft diffuse shadow.
- **Dock is a clear plate**, radius ~28, hairline white ~35%,
  icons saturated against the bled-through colour, separator a
  faint white line.
- **Shadows are soft and low**: wide falloff, low opacity, no
  hard dark band under translucent bodies.
- Legibility comes from blur+saturation+white text, not from
  darkening the fill. Reduce Transparency / Increase Contrast
  still restore solid surfaces.

Implemented: shell + glass-ui Theme Clear fills, transparent
menu bar, panel-less CC, Dock radius 28, softer shadow stack,
KWin effect presets (tint 0.05-0.07 Dock/CC, saturation to
1.38). Per-pill refraction: shell publishes CC pill/card rects
(~/.config/GlassOS/glass-rects-controlcentre.json via
ShellPrefs.publishGlassRects); effect mtime-caches them and the
composite shader takes the nearest pill SDF (max 24), so
displacement/specular/mask bend at each pill edge. Menu text
carries a soft halo instead of a bar fill. VM screenshot is
still the verdict (uniform-array + rect timing unproven live).

Batch Dec 19 (next): effect kinds split so Clear recipes reach
every shell surface -- MenuBar (strip renders NO glass while
<=40px; dropdowns refract via glass-rects-menubar.json),
Launcher (own rect file), Overlay (widgets/notifications/
accessibility/banners, was GenericWindow tint). Search publishes
panel+capsule rects. Corner radii synced QML<->effect (Dock 28,
panel 24, CC card 26, menu 14). Notification Centre panel-less
like CC (cards float, radius 22). Remaining blue-charcoal solids
neutralised (shell/glass-ui Theme, lock scrim): material holds
no colour anywhere, wallpaper is the colour. VM verdict owed.
Default material is Clear: glassAlpha defaults to 0.2 (the
Settings Clear preset) in shell, glass-ui and preferences,
with a one-time migration off the old 0.55 default, which read
as Tinted. Remaining blue-charcoal solids (Reduce Transparency
fills, dialog panel, window body, shadows, Clear icon plate)
are neutral grey/white -- the material holds no colour.
Batch Dec 19 (next): compositor veil is neutral too -- profile
shipped DarkTint=true, so the effect greyed the backdrop under
the QML white veil; DarkTint now only darkens under Reduce
Transparency / Increase Contrast and profile defaults it off.
Card/capsule/grouped/style-plate/lock veils follow the
Clear<->Tinted slider (fixed alphas left Clear cards on Tinted
panels) and flatten under Reduce Transparency; shell glassStrong
honours Increase Contrast like glass/chrome. Clear (0.2) values
unchanged. VM verdict owed.
Batch Dec 19 (next): Clear<->Tinted slider + Reduce Transparency /
Increase Contrast now reach the compositor, not just the QML veil.
Shell mirrors shared prefs into kwinrc [Effect-glass] (TintScale
from glassAlpha: Clear 0.2 = 1.0 shipped recipe, Tinted firms to
cap; DarkTint pinned off; RT/IC bools) and asks KWin to
reconfigure, write-on-change only. Glass-ui gains Increase
Contrast (solid glass, stronger rims/hairline/muted, mirroring
shell) fed from the same shared-store key via Prefs into every
app. VM verdict owed (slider drag -> Dock/CC tint live).
Batch Dec 19 (next): compositor Clear refinement -- menu/
menubar/foreign-window tint 0.12-0.16 -> 0.10 with saturation
1.30-1.32 (wallpaper colour carries menus too, legibility from
blur+halo), capsule tint 0.06; shader saturation cap aligned to
host 1.40, inner shadow softened (0.10/6px -> 0.06/8px, no dark
band under Clear pills), specular arc wider/softer (cap 0.75,
host strength 0.8, fresnel 0.20); LowPower frost caps saturation
1.25, Increase Contrast caps 1.15; lock clock light tint neutral
grey (was blue). VM/video verdict owed.
Batch Dec 19 (next): Overlay kind split into Widgets /
Notifications / Accessibility / Banners (same Clear preset,
own corner radii 22 card / 24 plate) so each surface gets its
own rect file; Notification Centre cards, widget cards and
banner toasts now publish per-card rects (glassPill walk, cap
24) and Accessibility publishes its plate rect -- refraction
bends at every floating card edge, no surface left refracting
at the window edge. VM/video verdict owed.
Batch Dec 19 (next): Dock joins per-rect refraction. The Dock
surface is 124px thick (64 plate + tooltip room, 244+ with the
context menu) but published no rects, so whole-surface glass
veiled/blurred the transparent band above the plate and bent at
the surface edge. Dock now publishes plate (+ tooltip/context
panel while shown, auto-hide sliver as-is) to glass-rects-dock.json
and the effect loads it: Clear glass lives only on the plate.
Kind heuristics fixed to match real geometry: the old Dock range
(height 48-110) never matched the 124px surface, so the Dock
silently got GenericWindow frost with no lens; bottom-anchored
124-420px and side-anchored (y>40, excludes top-right panels)
strips are Dock now, and top-anchored full-width is MenuBar at
any height (tall dropdowns were falling into Search and losing
their menubar rects). Honest limit unchanged: CC/widgets/NC/
banners/accessibility are all top-right overlays of similar size,
geometry cannot tell them apart -- their per-card rects need the
private Glass protocol / exposed surface identity. VM verdict owed.
Batch Dec 19 (next): per-rect refraction hygiene. Overlays now
publish an empty rect set on close (CC/widgets/notifications/
accessibility/search/launcher/banners) so stale pill rects cannot
bend the next surface; shell validates rects (finite, sane size,
radius clamped to the pill, cap 24) and writes only on change.
Effect rect cache key is (surface, mtime) -- mtime alone let one
overlay's rects apply to another sharing a timestamp -- empty
sets cache too, and the effect re-validates before the shader.
VM/video verdict owed.
Batch Dec 19 (next): top-right overlay identity. CC/widgets/NC/
accessibility/banners are all right-anchored ~356-392px surfaces
geometry cannot tell apart, so they fell through to Search/Generic
and refracted at the window edge with the wrong rect file. The
shell now claims glass-active-overlay.txt in publishGlassRects
(non-empty rects claim, empty releases only if owned) and the
effect trusts the whitelisted marker only for right-anchored
320-440px top geometry, mtime-cached. Each overlay now gets its
own Clear preset + per-card rects. VM/video verdict owed.
Batch Dec 19 (next): Increase Contrast completeness. It solidified
glass/glassStrong but shell cards and glass-ui body/sidebar/content/
capsule/grouped/segmented tokens stayed translucent, so light-mode
cards vanished on the solid panel and app bodies ghosted. Every
RT-solid token is now IC-solid too, shell + glass-ui. Lock clock
refraction ghost was fixed pink (light) / blue (dark) and the date
ink blue-charcoal -- both neutral now; Dock graphite wash neutral.
Material holds no colour anywhere. VM/video verdict owed.
Batch Dec 19 (next): panel-less means no material at all.
Notification Centre's transparent backing panel still drew the
GlassPanel sheen/glow/rims (material was left on, unlike Control
Centre), so a ghost rectangle floated behind the cards; it is
material:false now and GlassPanel itself draws no border when
material is off (Reduce Transparency could resurrect one).
Light-mode hairline firmed (0.10 -> 0.16 black) so Clear pill
edges read on bright wallpaper, generic-window frost tint
0.10 -> 0.07, and the desktop proof harness stub now follows
--variant=light (CC onCompleted was resetting the light proof
to dark ink). VM/video verdict owed.
Batch Dec 19 (next): identity + degradation correctness. Search
and Launcher share large-centred geometry, so the Launcher
classified as Search and loaded Search's rect file -- its own
plate/capsule rects never applied. The shell now claims a
separate glass-active-centre.txt marker (separate file so an
independent banner cannot steal centre identity), whitelisted
and geometry-guarded like the top-right marker. Rects define
the glass mask even when displacement is off: Tier A budget/
low-power/capture-cap and Reduce Transparency used to drop the
pill count to zero and paint a whole-surface frost/solid slab
behind panel-less pills -- the ghost panel, back under
degradation. Rect-defined kinds with no valid rects render no
backdrop instead of a ghost slab, rects that do not fit the
surface are rejected (another surface's stale set), overlays
publish rects immediately on open plus the settle re-publish,
dispersion/inner-shadow no longer fringe/band Tier A or solid
surfaces, the shader bezel clamps to the winning pill so small
pills keep a neutral centre, Reduce Transparency tint is solid
at any Clear/Tinted slider position (Increase Contrast keeps
its floor), diag counter arrays size from the kind enum (the
fixed [10] was out-of-bounds for NC/accessibility/banners),
GlassPanel material:false enforces no fill/shadow itself, lock
capsules honour Increase Contrast, and light grouped cards are
Clear (0.46) not Tinted (0.66). VM/video verdict owed.
Batch Dec 19 (next): scale-true bands + cheaper frost. Shader
band widths (mask feather, specular rim band, inner shadow,
SDF gradient epsilon) were fixed device px while surface/pill
rects arrive scaled, so HiDPI got half-width rims; a deviceScale
uniform now scales them, and the Kawase offset scales with the
viewport (blurPx is logical). Specular is per-kind in the preset
(Menu/MenuBar 0.55 legibility, Lock 0.90 hero, Dock 0.80,
CC/overlays 0.75, capsule 0.70) instead of one 0.8 for all;
Increase Contrast firms it, Reduce Transparency/low-power zero
it with dispersion. Inner shadow is directional (shaded inner
wall away from the light) and 6px. Budget/capture-cap frost
keeps preset blur -- raising it to 12px made degradation pricier
than the lens -- and low-power blur is capped 6-10, not forced
12. One marginFor() formula for registration/expansion/capture.
Glass-ui Theme tokens re-mirrored to shell (hairline dark,
muted, off, separator/sidebarSelection under Increase
Contrast, windowSheen off under Reduce Transparency).
VM/video verdict owed.
Batch Dec 19 (next): compositor steady-state + appearance tint.
Per-kind rect cache (single-slot cache re-read + JSON-parsed the
rect file every frame whenever Dock+CC rendered together); FBO
target pool keyed by size (shared capture/blurred/level targets
reallocated GL textures per surface per frame at differing
sizes); prePaint expansion skipped for the transparent menubar
strip and closed rect-defined overlays (empty cached rects);
cached kind refreshed from drawWindow. Reduce Transparency /
Increase Contrast tint colour now follows appearance (shell
syncs DarkAppearance into kwinrc): RT in dark mode composited
solid white behind pills because the dark-tint gate also
required legacy DarkTint, which ships off for Clear. VM/video
verdict owed.
Batch Dec 19 (next): appearance-true edge light + hue-safe
saturation. Effect specular/inner-shadow were appearance-blind
while QML tokens firm the white arc in light (0.85 vs 0.38) and
soften rim shade (0.10 vs 0.32): light rims washed out on bright
wallpaper. specularFor/innerShadowFor mirror that direction
(dark values unchanged). Saturation lift rescaled per pixel so
vivid channels touch the gamut edge instead of clipping hue
(blue art under CC). Dispersion clamp is scale-true (flat 1.0
halved the fringe at 2x). Config sanitised (NaN angle/radius/
tint never reach uniforms), marker/rect paths + pill uniform
names cached/static (per-frame QString allocs on the compositor
thread gone), marker/rect-stem tables pure + logic-tested.
VM/video verdict owed.
Batch Dec 19 (next): foreground keeps the lens, slider drives
material, stale identity hygiene. Draw order is bottom-up, so
the always-on Dock consumed the displaced budget first and the
dropdown/Search/CC the user just opened degraded to frost;
user-opened panels/menus are now budget-exempt (budget still
caps Dock/banners/capsules). The Clear<->Tinted slider scaled
only the veil -- Tinted kept Clear saturation/blur under a
firmer white wash; applyTintScale now mutes saturation toward
1.15 and firms frost toward Tinted, thins frost clearer than
Clear, and drops blur under Reduce Transparency (solid hides
the backdrop; the Kawase chain is skipped entirely at solid
tint, and a fully faded surface captures nothing). Light-mode
veil firms 1.25x in the effect, mirroring the QML light veil.
Shell clears stale glass-rects/marker files at startup (a
crashed previous session bent/masked the first frame), centre
marker cached like overlay, rect JSON cached only after a
successful commit, NaN glassAlpha cannot poison kwinrc.
Effect rect/marker cache keys gained file size (ms mtime hid
fast switches), scene margin follows current kind/slider.
scripts/check-effect.sh assertions were stale (pre-Clear
bezel/rim, old Tier A blur) and failed against shipped
presets; fixed and expanded to the new pure functions.
VM/video verdict owed.
Batch Dec 19 (next): rects track the springs. Published pill
rects were captured once at open (entrance scale 0.96 /
translate -14 still applied, size unscaled) and once at a
350ms settle timer, so the bend/mask sat offset from the QML
pills for the whole entrance, menu-switch glide, Dock
auto-hide slide, Search height spring and widget FLIP; closing
published empty immediately, dropping the backdrop under the
still-visible exit fade. Every rect surface now re-publishes
every 33ms for a bounded 16 ticks (Theme.rectTrackMs/Ticks,
2 under Reduce Motion), geometry is transform-true (opposite
corner via mapToItem, radius scaled), and the final empty
publish lands after the exit. Exit publishes pass
claimIdentity=false so a closing overlay cannot steal the
identity marker back from its replacement; rect values
quantise to half px in ShellPrefs so spring-epsilon jitter
does not churn the effect mtime cache after settle.
VM/video verdict owed.
Batch Dec 19 (next): centre/transparent fast paths, small-pill
rim clamp, hue-safe specular. The composite shader paid the
24-pill SDF loop for every transparent pixel of panel-less
overlays (host now publishes pill union bounds; outside them
the mask is 0 and the shader exits), the SDF gradient (4 extra
evals) deep in the neutral centre, and three dispersion
fetches sampling one texel where strength is 0 -- all gated
now, with a bbox lower-bound skip inside the pill loop (box
SDF <= rounded SDF, numeric-proven). Rim travel clamps to the
effective bezel: a 16px pill displaced 8px past its own centre
and inverted the bend. Specular screen-blends instead of
adding white, which clipped the vivid channel and shifted hue
along the rim. Dither is off for a solid tint (Reduce
Transparency stays a clean solid) and scales with opacity so
fades do not sparkle. Host: rect cache refreshed once per
render (was two stats), marker kind parsed once per file
change (was a toStdString alloc per surface per frame), quad
uploaded once per composite instead of per scissor rect.
VM/video verdict owed.
Batch Dec 19 (next): damage-gated repaint, solid capture skip,
margin reach. prePaintScreen expanded the repaint region for
every glass surface on every frame anywhere on screen, so a
video far from the Dock kept the Dock/CC/menubar capture+blur
pipeline hot at frame rate; expansion now happens only when
the frame damage intersects the surface or its backdrop margin
(damage under/on/near the surface all intersect, so the sampled
backdrop cannot go stale). Reduce Transparency paid a full
backdrop capture per surface per frame for pixels the solid
mix discarded; solid tint now binds a 1x1 dummy, skips capture
and blur, and composites partial-coverage scissor rects instead
of dropping the backdrop when another window overlaps part of
the surface. Capture margin under-shot the Kawase support
(blur*2+4; GenericWindow blur 12 had margin 28) and the chain
sampled clamp-to-edge streaks inside the border; margin is
rim+blur*3+8 capped 64, chain shape (levels/offset) is pure
glassparams shared by host and margin. Rect/marker caches
committed their key before reading, so one transient open
failure froze bend geometry / overlay identity until the file
changed again; keys now commit only after a successful read
(parse errors keep the last good rect set). Rect fit slack
scales with surface size (entrance spring overshoot dropped
wide plates at fixed 4px). GL state restore now covers blend
alpha factors/equations, scissor box and active texture unit.
Shader: dither anchored surface-relative (capture-margin
changes during the Clear<->Tinted drag made it jump), alpha
early-exit, bezel floor local. NaN opacity/scale bail host-side.
VM/video verdict owed.
Batch Dec 19 (next): coverage area gate, capture downscale cap,
rect raw-cache. The repaint-coverage gate read the covered
region's bounding rect, so an L-shaped/holed region (window above
occluding the middle) passed while its interior held last frame's
final composite -- covered pixels near the hole sampled stale
glass through blur+displacement (feedback smear); the gate is now
covered AREA vs the same 1px-border-trim allowance. Over-cap
surfaces degraded to frost but still captured+blurred the full
unbounded area (2x Launcher ~2.3Mpx vs the 2M cap), so the cap
bounded nothing; capture now downscales by sqrt(cap/area), every
capture-space uniform scales by geoScale (capture px per logical
px), Kawase offset walks capture texels, quad UV denominators are
the device capture rect, and the lens stays on over the cap.
Rect cache keeps the raw published set and re-filters on resize:
Search height springs re-read+JSON-parsed the rect file every
spring frame under the old (mtime, geometry) key. Marker/rect
stats are frame-stamped (once per frame at most), prePaint
re-stats an empty rect cache when damage touches the surface so
the first open frame is not veil-only, scene margin recomputes
only on kind/slider/config change, and the FBO pool trims to a
16Mpx working set (24 retained cap-sized targets were ~192MB
VRAM). DarkAppearance defaults dark (shipped appearance) until
the shell syncs, and legacy DarkTint is only a fallback when
DarkAppearance is absent -- OR-ing it forever forced dark veil
in light mode on old profiles. VM/video verdict owed (scaled
blit on a 2x output especially).
Batch Dec 19 (next): visible-output coverage, output-relative
identity, downscale truth. The coverage gate judged repaint
area against the FULL window rect, so a surface spanning two
outputs (or partly offscreen) could never pass on either
output and never got glass; it now judges the part on this
output. Geometry identity is pure glassparams and
output-relative: the side-Dock check used absolute y > 40, so
a top-right panel on a lower output classified as Dock before
the overlay check ran. DarkAppearance with no kwinrc key now
defaults to the shipped dark (the legacy DarkTint fallback
shipped off for Clear, so fresh profiles rendered light veil
on the dark desktop until first shell sync). Downscaled
captures drop one Kawase level and the offset/deviceScale
floors match geoScale truth (0.1, not 0.5), so over-cap
surfaces are not over-blurred past Clear. Solid tint margin
is 0 (no backdrop sampled; nearby damage no longer forces a
full Dock repaint). Rect/marker files are read bounded, rect
values must be JSON numbers, duplicates drop, and the 24
shader slots go to the largest cards. Shader: specular/inner
block gated to its 6px band, deep-inside pill loop breaks,
light direction is a host vec2 uniform. Host: fullscreen
quad uploaded once per chain, depth/stencil/cull/color-mask
saved+restored, registration/bail logs one-shot (spring-frame
journal spam), prePaint margin reuses the cached value,
wallpaper-only surface set no longer blocks direct scanout.
VM/video verdict owed.
Batch Dec 19 (next): nested-pill winner. Search/Launcher
publish plate + capsule-inside-plate (dropdown + submenu
likewise), but the shader took the smallest SDF -- deepest
inside -- so the plate won everywhere inside the capsule and
the capsule rim got no bend/specular/inner shadow. Winner is
now nearest edge (largest containing SDF, else smallest
outside; pure pillWinnerIndex, logic-tested), bbox skip and
the deep-inside break reworked to match. Finite guards on
every composite/Kawase uniform (clamp(NaN) propagates) and
on preset fields in applyOverrides; effectiveTint clamps its
IC floor and NaN scale. Host: dead FBO pool slot forgets its
size (was retried first every frame), draw/read FBO + unit-0
texture binding saved/restored (popFramebuffer only restores
KWin's push stack, its scanout FBO is bound directly), raw
capture composites when every Kawase level/blurred target
fails instead of a full-res up pass or no glass, and a
scissor-disjoint frame counts no render/budget. Shell Theme
glassAlpha clamped like glass-ui (corrupt value poisoned
shell veils only) + NaN colour-filter intensity guard.
VM/video verdict owed, capsule rim bend especially.
Batch Dec 19 (next): paint-transform gate. drawWindow ignored
WindowPaintData scale/translation/rotation, so during KWin
animations (minimize, present-windows, open scale) the composite
painted a resting-position glass slab while the window content
animated away from it -- a detached ghost plate. Non-identity
paint data (pure paintTransformIsIdentity, spring-epsilon
tolerant) now degrades to the QML veil for those frames until
transform origin semantics are VM-proven. Coverage gate: a 1-2px
visible sliver (mostly-offscreen surface) made the trimmed need
zero, so zero covered area passed and the capture sampled last
frame's composite; thin dimensions now require full coverage.
Capture downscale floors at 0.1, matching the shader deviceScale
and Kawase offset floors (deeper downscale widened capture-space
rim bands past their logical widths). Slider material: Tinted
softens the specular arc (milky surface, hard outline before;
IC rim exempt), clearer-than-Clear lifts saturation a step
under the 1.40 cap instead of only thinning blur. Inner shadow
scales with the surface specular budget (Menu 0.55 no longer
carries Lock-capsule shade). Pure bezelEffPx now mirrors the
shader's 1px floor + NaN guards (0-bezel preset disagreed).
Shader: NaN surface/texture rect bails transparent, NaN pill
rect/radius/bounds guarded explicitly (max/clamp of NaN is
undefined). Host also skips invisible windows in drawWindow.
VM/video verdict owed, animation frames especially.
