# kwin-effect-glass — SDF liquid-glass refraction for KWin

Status: **0.1.0-10 root-cause fix for "paintWindow never called"
(Dec 18 2026), unproven until next VM boot.** 0.1.0-9 loaded, shaders
compiled, surfaces tracked, isActive true, yet the Dock never routed
through the effect. Libkwin 6.8.4 call-graph study: BackgroundEffectItem
bounds are window-local (global bounds -> empty item for the Dock), the
WindowItem itself needs an ItemEffect, layer/direct-scanout views
(ItemView::paint) bypass effects entirely, and rendering belongs in
drawWindow. All fixed + per-stage diag counters (debug() / journal
"glass.effect"). Earlier: shipped in ISO as 0.1.0-3, but KWin refused
to load it in the VM —
`metadata.json` installed under `share/kwin/effects/glass/` shadowed the
C++ plugin as a scripted package ("invalid X-Plasma-API field";
listOfEffects showed "glass", isEffectSupported/loadEffect = false).
Fixed in 0.1.0-4: no share/kwin/effects install, no KPackageStructure,
isActive chicken-and-egg, per-frame kind, wallpaper/lock exclusion.
Enabled by `/etc/xdg/kwinrc` (glassEnabled=true). Rim-bend screenshot
verification: see screenshots/qemu-glass* + build-logs/qemu-boot/.

Original code throughout. Technique follows
`../../GITHUB_LIQUID_GLASS_STUDY.md` (ISO direction): community effects
proved KWin can do this; we write our own, we do not ship a fork. No
Apple/Microsoft assets, no copied GPL shader code.

## Pipeline

```
glass surface (Dock / menu / search / control centre / lock capsule)
  1. capture backdrop with expanded margin (rimShift + blur reach,
     so edges never smear transparent black)
  2. dual-Kawase blur, heavy interior frost (plates/CC 24px,
     Dock 15, menu/capsule 12-14 Kawase-equivalent — hatch
     detail erased inside, bend concentrated at the rim)
  3. glass_composite.frag:
       rounded-rect SDF -> gradient normal
       bezel band only: t = 1 - inset/bezel, strength = t^2.2
       sample toward centre by strength * rimShift (centre neutral)
       <=1px dispersion along normal, rim only
       saturation 1.32-1.38 -> tint remainder ~0.02-0.03 (the
       veil total lives in QML, counted once per surface class)
       inner shadow -> top specular arc wrapping the corners,
       fading down colour-catching sides, 12% counter-arc
       ~1/255 dither -> AA SDF mask
  4. composite drawn under the window's own content
```

Per-surface presets live in `src/glassparams.h` (Dock bezel 12/shift 10,
capsules 8/7.5, menus 8/7, search/control centre 12/8 exclusive,
lock capsule 12/10; blur/tint/specular per the video-study
material classes above). Unknown/third-party
windows get `GenericWindow`: honest plain blur, no displacement —
`ext-background-effect-v1` carries only an integer region, so shaping
refraction for strangers would be faking it. A private Glass protocol
(kind/radius/light from glass-shell) is the planned metadata channel.

Accessibility/power overrides mirror the prototype: Reduce Transparency
→ solid; low power / frame pressure → Tier A frosted; Increase Contrast
→ stronger tint. Hard caps in code: dispersion ≤1px, rim shift ≤10px,
blur ≤30px. Tier A / low-power frost keeps a fallback rim arc (~0.35).

## Files

```
CMakeLists.txt          ECM/KDEInstallDirs build (unverified paths marked)
metadata.json           KPlugin metadata, EnabledByDefault=false
src/glassparams.h       presets + overrides + role mapping (pure C++)
src/glasseffect.h/.cpp  KWin::Effect skeleton, TODOs where headers needed
shaders/glass.vert      passthrough vertex stage
shaders/kawase_down.frag / kawase_up.frag   dual-Kawase chain
shaders/glass_composite.frag                SDF displacement composite
../../packaging/kwin-effect-glass/          PKGBUILD + .SRCINFO
../../scripts/check-effect.sh               structural lint (see below)
```

## Verify in this sandbox (what was actually run)

`scripts/check-effect.sh`: shader structural lint (balanced delimiters,
`#version`, every declared uniform used, no Apple/MS asset references),
`glassparams.h` compiled + unit-checked with host g++ (preset values,
override behaviour, caps, role mapping), `bash -n` on the PKGBUILD.
That proves the logic and shader *shape* — not GLSL compilation, not
KWin API correctness, not visuals. Nothing here has bent a single pixel
on screen yet.

## First Arch build checklist

1. Pin versions: record `pacman -Q kwin qt6-base extra-cmake-modules`.
2. `pacman -S extra-cmake-modules cmake ninja qt6-base kwin`
3. Reconcile `CMakeLists.txt` (KWin package/target, plugin install dir)
   and `glasseffect.h/.cpp` signatures against installed headers.
4. Compile shaders with `glslangValidator` (pacman: `glslang`) — fix any
   GLSL errors the structural lint cannot see.
5. `cd packaging/kwin-effect-glass && makepkg -f`, install in VM only.
6. Enable in a VM KWin session; striped/edge wallpaper test: wallpaper
   line visibly bends at Dock rim, centre sharp, no dark smear.
7. Only then: add `kwin-effect-glass` to `profile/packages.x86_64`
   (currently commented out) and to `scripts/build-local-repo.sh`.
8. Perf on RTX 5070 hardware (USB live, after VM pass): frame times
   dock sweep / menu tracking / search typing; ≤3 displaced surfaces;
   cursor latency, suspend, multi-monitor — measure, never assume.

## Status Dec 18 2026 (effect team) — renders>0, bend NOT yet proven

- renders>0 PROVEN in VM: round5 renders=217, round5c=332, round5d=299
  (serial-round5*.log), transformKind=6 (FlipY gate fix worked).
- Pixel bend NOT proven: round5d stripes on/off diff = 1,779px, of which
  1,776 in clock area (x>900,y<28), dock band diff = 0
  (tools/pixel-diff.py). Composite quad was not landing visibly.
- Root-cause fix applied (unbuilt, main integrates): explicitly
  pushFramebuffer(renderTarget.framebuffer()) for the composite — Kawase
  push/pop restored the default framebuffer, not KWin's scanout FBO.
  Also MVP uniform via Mat4Uniform enum, renamed saturation->glassSaturation
  and offset->kawaseOffset (KWin reserved uniform names), per-kind
  render/bail counters in debug(), MaxCapturePixels perf cap (default
  2,000,000; above -> Tier A frosted).
- Shell integration requirement: Dock/menubar plate must be translucent;
  composite draws UNDER window content, an opaque plate hides the bend.
- Stage strip: shell publishes `glass-rects-stage.json`; effect now has
  a Stage kind (stem `stage`, plate preset, rect-defined so empty rects
  paint nothing, `glass-stage` role + narrow left-strip geometry below
  the side-Dock width band). The strip still lives inside the opaque
  fullscreen wallpaper surface, which stays excluded — compositing
  under the wallpaper image would be invisible. Stage refracts once
  the shell gives it its own surface above the wallpaper and publishes
  surface-local rects (the fit filter rejects wallpaper-local rects,
  so no ghost slab meanwhile).

## Enable-by-default criteria (all required, in order)

1. DebugSolid=true VM shot: magenta pixels in dock+menubar bands
   (pixel-diff.py magenta_pixels_on > 0 in both bands).
2. Stripes on/off: dock_band_diff > 0 along rim, centre sharp,
   diff not confined to clock area; screenshot eyeballed.
3. Perf: <=3 displaced surfaces, frame time measured dock sweep +
   menu tracking on RTX 5070 (USB live), no cursor latency regression.
4. Fallbacks verified: Reduce Transparency solid, low-power Tier A,
   shader-fail inactive, rotated output plain painting.
5. Only then EnabledByDefault=true in metadata.json.
