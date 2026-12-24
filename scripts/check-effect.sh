#!/usr/bin/env bash
# Check the kwin-glass effect skeleton as far as this machine allows.
# Honest scope: structural shader lint + host-compiled parameter logic.
# GLSL compilation needs glslangValidator; plugin compilation needs an
# Arch host with KWin headers. Neither is faked here.
set -euo pipefail
cd "$(dirname "$0")/.."

echo "==> shader structural lint (not GLSL compilation)"
python3 scripts/shader_structural_lint.py
if command -v glslangValidator >/dev/null; then
  echo "==> glslangValidator found: real GLSL compile check"
  for s in effects/kwin-glass/shaders/*.frag effects/kwin-glass/shaders/*.vert; do
    glslangValidator "$s"
  done
  # Link vertex+fragment together: catches varying mismatches a
  # per-file compile cannot see.
  for s in effects/kwin-glass/shaders/*.frag; do
    glslangValidator -l effects/kwin-glass/shaders/glass.vert "$s" >/dev/null
    echo "    linked glass.vert + $(basename "$s") ok"
  done
else
  echo "    glslangValidator absent: GLSL NOT compiled (Arch: pacman -S glslang)"
fi

echo "==> glassparams.h logic check (host g++)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
cat > "$tmp/test_params.cpp" <<'EOF'
#include "glassparams.h"
#include <cassert>
#include <cmath>
using namespace Glass;
int main() {
    // Current recipe (Dec 20 measured): Dock bezel 12 / rim 12.
    // These assertions once pinned the pre-Clear 18/12 values
    // and a >=12px Tier A blur, so the script failed against
    // the shipped presets -- keep them on the live recipe.
    auto dock = presetFor(SurfaceKind::Dock);
    assert(dock.displaced && dock.bezelPx == 22.0f && dock.rimShiftPx == 20.0f); // batch13
    auto generic = presetFor(SurfaceKind::GenericWindow);
    assert(!generic.displaced && generic.rimShiftPx == 0.0f);
    GlassOverrides rt; rt.reduceTransparency = true;
    auto solid = applyOverrides(dock, rt);
    assert(!solid.displaced && solid.tintStrength == 1.0f);
    GlassOverrides lp; lp.lowPower = true;
    auto tierA = applyOverrides(dock, lp);
    assert(!tierA.displaced && tierA.blurPx >= 4.0f && tierA.blurPx <= 10.0f); // Dec 24 floor 4
    // Material classes (Dec 24 mac recalibration): centre
    // near-sharp, saturated colour, rim-only lens, bright
    // top rim; veil counted once in QML so the compositor
    // tint remainder stays ~0.02-0.03. Presets mirror the
    // Theme.qml dock/panel/cc recipes (blur ~3.5x sigma).
    assert(dock.blurPx == 5.0f && dock.saturation == 1.18f);
    assert(dock.specular == 0.65f && dock.rimCurve == 1.4f);
    auto search = presetFor(SurfaceKind::Search);
    assert(search.blurPx == 13.0f && search.bezelPx == 18.0f
           && search.rimShiftPx == 16.0f && search.saturation == 1.24f
           && search.specular == 0.68f && search.rimCurve == 1.6f);
    auto cc = presetFor(SurfaceKind::ControlCentre);
    assert(cc.blurPx == 11.0f && cc.bezelPx == 14.0f
           && cc.rimShiftPx == 16.0f && cc.saturation == 1.22f
           && cc.specular == 0.68f && cc.rimCurve == 1.4f);
    assert(presetFor(SurfaceKind::Launcher).blurPx == search.blurPx);
    assert(presetFor(SurfaceKind::Menu).blurPx >= 8.0f && presetFor(SurfaceKind::Menu).blurPx <= 12.0f);
    assert(presetFor(SurfaceKind::GenericWindow).blurPx == 12.0f);
    for (int k = 0; k < int(SurfaceKind::Count); ++k) {
        auto p = presetFor(SurfaceKind(k));
        assert(p.tintStrength <= 0.03f + 1e-6f);
        assert(p.blurPx >= 5.0f && p.blurPx <= 13.0f); // Dec 24 light frost
        assert(p.saturation >= 1.18f && p.saturation <= 1.26f); // enrich, never desaturate
        assert(p.specular <= 0.72f + 1e-6f); // Dec 24 bright rim (Lock hero)
    }
    // Tier A / generic fallback rim arc exists but stays ~0.35.
    assert(specularFor(tierA, false) > 0.0f
           && specularFor(tierA, false) <= 0.35f + 1e-6f);
    assert(specularFor(generic, false) > 0.0f
           && specularFor(generic, false) <= 0.35f + 1e-6f);
    assert(specularFor(dock, true) < specularFor(dock, false));
    GlassParams wild = dock; wild.dispersionPx = 9.0f; wild.rimShiftPx = 99.0f;
    auto capped = applyOverrides(wild, GlassOverrides{});
    assert(capped.dispersionPx <= 1.0f && capped.rimShiftPx == 24.0f && capped.bezelPx <= 24.0f); // batch13 cap
    assert(surfaceKindForRole("glass-dock") == SurfaceKind::Dock);
    assert(surfaceKindForRole("something-else") == SurfaceKind::GenericWindow);
    // Foreground panels keep the lens; background kinds count.
    assert(budgetExemptKind(SurfaceKind::ControlCentre));
    assert(budgetExemptKind(SurfaceKind::Search));
    assert(!budgetExemptKind(SurfaceKind::Dock));
    assert(!budgetExemptKind(SurfaceKind::Banners));
    // Batch19: exempt kinds have a separate hard ceiling --
    // kind identity is client-supplied, exemption is not
    // unbounded. Real shell coexistence (~5) stays under it.
    assert(kMaxExemptDisplacedSurfaces == 6);
    assert(!exemptCeilingReached(0));
    assert(!exemptCeilingReached(kMaxExemptDisplacedSurfaces - 1));
    assert(exemptCeilingReached(kMaxExemptDisplacedSurfaces));
    assert(exemptCeilingReached(1000));
    // Slider drives material: Tinted milkier + firmer frost,
    // clearer thins frost, a11y caps survive the slider.
    GlassOverrides none{}, ic{};
    ic.increaseContrast = true;
    auto tinted = applyTintScale(dock, 2.0f, none);
    assert(tinted.saturation <= 1.15f + 1e-6f && tinted.blurPx > dock.blurPx);
    auto clearer = applyTintScale(dock, 0.8f, none);
    assert(clearer.blurPx < dock.blurPx
           && clearer.saturation > dock.saturation
           && clearer.saturation <= 1.40f);
    // Tinted softens the rim arc; IC keeps its firmed rim.
    assert(tinted.specular < dock.specular);
    assert(applyTintScale(applyOverrides(dock, ic), 2.0f, ic).specular
           >= dock.specular);
    // Inner shade follows the edge-light budget (Menu gentler).
    auto menu = presetFor(SurfaceKind::Menu);
    assert(innerShadowFor(menu, true) < innerShadowFor(dock, true));
    assert(innerShadowFor(menu, true) > 0.0f);
    // Paint-data transform gate: identity + spring epsilon pass,
    // animation scale/translation/rotation/NaN degrade to veil.
    assert(paintTransformIsIdentity(1.0, 1.0, 0.0, 0.0, 0.0));
    assert(paintTransformIsIdentity(1.0000001, 0.9999999, 0.1, -0.1, 0.0));
    assert(!paintTransformIsIdentity(0.9, 0.9, 0.0, 0.0, 0.0));
    assert(!paintTransformIsIdentity(1.0, 1.0, 40.0, 0.0, 0.0));
    assert(!paintTransformIsIdentity(1.0, 1.0, 0.0, 0.0, 15.0));
    assert(!paintTransformIsIdentity(NAN, 1.0, 0.0, 0.0, 0.0));
    // Bezel floor mirrors the shader (0-bezel preset -> 1).
    assert(bezelEffPx(0.0f, 100.0f) == 1.0f);
    assert(bezelEffPx(NAN, NAN) == 1.0f);
    assert(rimShiftEffPx(NAN, 12.0f, 100.0f) == 0.0f);
    // Coverage sliver: thin dimension gets no border allowance.
    assert(!coverageSufficient(0.0, 1.0, 600.0));
    assert(coverageSufficient(600.0, 1.0, 600.0));
    assert(!coverageSufficient(500.0, 2.0, 600.0));
    // Downscale floor matches shader/Kawase band floors.
    assert(captureDownscaleFor(33000000.0, 100000.0) == 0.1);
    assert(!rectFitsSurface(0.0, 0.0, 100.0, 40.0, NAN, 600.0));
    assert(!rectFitsSurface(0.0, 0.0, 100.0, 40.0, -10.0, 600.0));
    assert(applyTintScale(solid, 2.0f, rt).blurPx <= 2.0f);
    assert(applyTintScale(tierA, 0.8f, lp).blurPx >= 4.0f);
    assert(applyTintScale(applyOverrides(dock, ic), 2.0f, ic).saturation
           <= 1.15f + 1e-6f);
    assert(applyTintScale(dock, NAN, none).blurPx == dock.blurPx);
    // Veil floors + appearance direction.
    assert(effectiveTint(dock, rt, 0.5f) == 1.0f);
    assert(effectiveTint(dock, ic, 0.1f, true) >= dock.tintStrength);
    assert(effectiveTint(dock, none, 1.0f, false)
           > effectiveTint(dock, none, 1.0f, true));
    // Edge light follows appearance; Tier A/solid stay zero.
    assert(specularFor(dock, false) > specularFor(dock, true));
    assert(specularFor(tierA, true) > 0.0f); // fallback rim
    assert(innerShadowFor(dock, true) > innerShadowFor(dock, false));
    assert(innerShadowFor(solid, true) == 0.0f);
    // Tint colour: solid/firmed follows appearance, Clear neutral.
    assert(tintColourFor(rt, true).r < 0.5f);
    assert(tintColourFor(rt, false).r == 1.0f);
    // Milky rule: dark veil is DARK at every setting (Clear
    // none / IC / RT), white only in light appearance.
    assert(tintColourFor(none, true).r < 0.5f);
    assert(tintColourFor(ic, true).r < 0.5f);
    assert(tintColourFor(none, false).r == 1.0f);
    assert(tintColourFor(ic, false).r == 1.0f);
    // Identity tables + config sanity.
    assert(rectDefinedKind(SurfaceKind::Dock));
    assert(!rectDefinedKind(SurfaceKind::GenericWindow));
    assert(rectFileStemFor(SurfaceKind::ControlCentre) == "controlcentre");
    assert(rectFileStemFor(SurfaceKind::GenericWindow).empty());
    assert(overlayKindForMarker("widgets") == SurfaceKind::Widgets);
    assert(overlayKindForMarker("bogus") == SurfaceKind::GenericWindow);
    assert(centreKindForMarker("launcher") == SurfaceKind::Launcher);
    assert(clampTintScale(NAN) == 1.0f && clampTintScale(9.0) == 2.0f);
    assert(clampCornerRadiusPx(-3.0) == 0.0f);
    assert(std::isfinite(lightAngleRadFor(NAN)));
    // Margin covers Kawase support reach, not just blur*2:
    // clamp-to-edge streaks biased frost inside the border.
    assert(marginFor(dock) == dock.rimShiftPx + dock.blurPx * 3.0f + 8.0f);
    assert(marginFor(generic) > 28.0f); // was 28 at blur 12
    GlassParams wildBlur = dock; wildBlur.blurPx = 99.0f;
    assert(marginFor(wildBlur) <= 96.0f); // plate frost margin
    wildBlur.blurPx = NAN;
    assert(std::isfinite(marginFor(wildBlur)));
    // Kawase chain shape: one source for host + margin.
    assert(kawaseLevelsFor(2.0f) == 3 && kawaseLevelsFor(5.0f) == 3);
    assert(kawaseLevelsFor(12.0f) == 4 && kawaseLevelsFor(0.0f) == 2);
    assert(kawaseLevelsFor(NAN) == 2);
    // Downscaled capture drops a level (over-blur guard);
    // full-resolution capture keeps the chain.
    assert(kawaseLevelsForCapture(5.0f, 1.0f) == 3);
    assert(kawaseLevelsForCapture(5.0f, 0.5f) == 2);
    assert(kawaseLevelsForCapture(12.0f, 0.5f) == 3);
    assert(kawaseLevelsForCapture(0.0f, 0.5f) == 2);
    assert(kawaseLevelsForCapture(5.0f, NAN) == 3);
    assert(kawaseOffsetPx(4.0f, 1.0f) == 2.0f);
    assert(kawaseOffsetPx(4.0f, 2.0f) == 3.0f);
    assert(kawaseOffsetPx(4.0f, NAN) == 2.0f);
    // Extreme downscale: offset floor is 0.1, not 0.5.
    assert(kawaseOffsetPx(4.0f, 0.4f) < kawaseOffsetPx(4.0f, 0.5f));
    // Solid tint needs no capture/repaint margin at all.
    assert(marginFor(solid) == 0.0f);
    // Geometry identity is output-relative: a top-right panel
    // on a LOWER output (global y=1080) is an overlay, never a
    // side Dock (the old absolute y>40 check misclassified it).
    const GeoRect lower{0.0, 1080.0, 1920.0, 1080.0};
    const GeoRect ccLower{1920.0 - 356.0, 1080.0, 356.0, 600.0};
    assert(isTopRightOverlayGeometry(ccLower, lower));
    assert(!isDockGeometry(ccLower, lower));
    const GeoRect sideDock{0.0, 1080.0 + 100.0, 124.0, 900.0};
    assert(isDockGeometry(sideDock, lower));
    const GeoRect bottomDock{500.0, 1080.0 + 1080.0 - 124.0, 900.0, 124.0};
    assert(isDockGeometry(bottomDock, lower));
    const GeoRect barLower{0.0, 1080.0, 1920.0, 28.0};
    assert(isMenuBarGeometry(barLower, lower));
    const GeoRect dropdown{0.0, 1080.0, 1920.0, 500.0};
    assert(isMenuBarGeometry(dropdown, lower));
    const GeoRect bannerLower{1920.0 - 384.0, 1080.0, 384.0, 100.0};
    assert(!isDockGeometry(bannerLower, lower));
    // Solid tint predicate + rect fit slack scaling.
    assert(isSolidTint(1.0f) && isSolidTint(0.999f));
    assert(!isSolidTint(0.99f) && !isSolidTint(NAN));
    assert(rectFitSlackPx(356.0f, 600.0f) == 12.0f);
    assert(rectFitSlackPx(100.0f, 40.0f) == 4.0f);
    assert(rectFitSlackPx(896.0f, 648.0f) > 4.5f); // overshoot
    assert(rectFitSlackPx(NAN, NAN) == 4.0f);
    // Small-pill rim travel never crosses the pill centre.
    assert(bezelEffPx(12.0f, 8.0f) == 6.0f);
    assert(rimShiftEffPx(8.0f, 12.0f, 8.0f) == 6.0f);
    assert(rimShiftEffPx(10.0f, 12.0f, 100.0f) == 10.0f);
    // Dither: solid stays clean, fade scales it down.
    assert(ditherFor(true, 1.0f) == 0.0f);
    assert(ditherFor(false, 1.0f) == 1.0f);
    assert(ditherFor(false, 0.25f) == 0.25f);
    assert(ditherFor(false, NAN) == 0.0f);
    // Coverage gate is area-based: holed region fails even when
    // its bounding rect spans the window; 1px border trim passes.
    assert(coverageSufficient(896.0 * 648.0, 896.0, 648.0));
    assert(coverageSufficient(894.0 * 646.0, 896.0, 648.0));
    assert(!coverageSufficient(896.0 * 648.0 * 0.9, 896.0, 648.0));
    assert(!coverageSufficient(NAN, 896.0, 648.0));
    assert(!coverageSufficient(100.0, 0.0, 648.0));
    // Capture cap downscales to the cap, lens stays on.
    assert(captureDownscaleFor(1000000.0, 2000000.0) == 1.0);
    assert(captureDownscaleFor(8000000.0, 2000000.0) == 0.5);
    assert(captureDownscaleFor(NAN, 2000000.0) == 1.0);
    assert(captureDownscaleFor(8000000.0, 0.0) == 1.0);
    // Rect fit: foreign set rejected, overshoot slack accepted,
    // degenerate/NaN never reaches the shader.
    assert(rectFitsSurface(10.0, 10.0, 100.0, 40.0, 356.0, 600.0));
    assert(!rectFitsSurface(10.0, 10.0, 100.0, 600.0, 384.0, 120.0));
    assert(rectFitsSurface(-4.0, 0.0, 904.0, 648.0, 896.0, 648.0));
    assert(!rectFitsSurface(NAN, 0.0, 100.0, 40.0, 356.0, 600.0));
    assert(!rectFitsSurface(0.0, 0.0, 4.0, 40.0, 356.0, 600.0));
    // Nested pills: capsule edge wins inside the capsule, plate
    // wins in plate-only area, nearest pill wins outside both.
    const float nested[2] = {-30.0f, -5.0f}; // plate, capsule
    assert(pillWinnerIndex(nested, 2) == 1);
    const float plateOnly[2] = {-5.0f, 20.0f};
    assert(pillWinnerIndex(plateOnly, 2) == 0);
    const float outsideBoth[2] = {30.0f, 5.0f};
    assert(pillWinnerIndex(outsideBoth, 2) == 1);
    const float overlap[2] = {-20.0f, 3.0f}; // inside A, near B
    assert(pillWinnerIndex(overlap, 2) == 0);
    const float junk[2] = {NAN, -2.0f};
    assert(pillWinnerIndex(junk, 2) == 1);
    assert(pillWinnerIndex(nested, 0) == -1);
    // Non-finite preset fields sanitise, never reach a uniform.
    GlassParams nanP = dock;
    nanP.bezelPx = NAN; nanP.saturation = NAN; nanP.specular = NAN;
    auto sane = applyOverrides(nanP, GlassOverrides{});
    assert(std::isfinite(sane.bezelPx)
           && std::isfinite(sane.saturation)
           && std::isfinite(sane.specular));
    assert(specularFor(nanP, true) == 0.0f);
    assert(innerShadowFor(nanP, true) == 0.0f);
    // Veil return is a mix factor: IC floor + NaN scale clamp.
    GlassParams firm = dock; firm.tintStrength = 1.0f;
    assert(effectiveTint(firm, ic, 1.0f, false) == 1.0f);
    assert(std::isfinite(effectiveTint(dock, none, NAN, true)));
    auto frost = frostFallback(dock);
    assert(!frost.displaced && frost.blurPx == dock.blurPx
           && frost.specular > 0.0f && frost.specular <= 0.35f);
    return 0;
}
EOF
g++ -std=c++20 -Wall -Wextra -I effects/kwin-glass/src \
    "$tmp/test_params.cpp" -o "$tmp/test_params"
"$tmp/test_params"
echo "    glassparams logic ok"

echo "==> PKGBUILD shell syntax"
bash -n packaging/kwin-effect-glass/PKGBUILD
echo "    ok"
echo "NOTE: shaders GLSL-compiled+linked when glslangValidator present;"
echo "plugin C++ not compiled (no KWin headers here). Arch host required."
