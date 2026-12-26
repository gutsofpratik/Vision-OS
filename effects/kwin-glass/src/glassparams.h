// Vision KWin effect — per-surface glass parameters. Original code.
// Pure C++ (no Qt/KWin dependency) so the preset table can be syntax- and
// logic-checked anywhere; the effect plugin is the only KWin-coupled part.
//
// Values are the study's per-surface recipe (GITHUB_LIQUID_GLASS_STUDY.md,
// "Winning refraction recipe" table), translated from the browser lens to
// compositor pixels, recalibrated by the Dec 19 video study (reports
// 08/27/28 + cross-A R3), then Dec 24 against the same frames
// (Pratik on VMware: "refraction is not like mac"): mac Clear is
// centre near-sharp, SATURATED wallpaper colour through the glass,
// strong rim-only lensing, bright specular top rim, minimal
// shadow -- the heavy-frost reading (blur 24, hatch erased) was
// the defect, in QML tokens and here alike. The veil is counted
// ONCE in QML at the per-class total, so the compositor tint here
// is ~0.02-0.03 -- it must never stack a second veil into milk.
// Blur classes (Kawase-equivalent px, ~3.5x the QML sigma of the
// same class so both renderers land alike): Dock 5, CC 11,
// Search/Launcher plates 13, menu/capsule 8-9, generic frost 12.
// Saturation enriches everywhere (1.18-1.26, frag clamps >=1);
// rimCurve 1.4-1.6 spreads the bend across the bezel (2.6 buried
// it in the outer 2-4px under frost).
#pragma once

#include <algorithm>
#include <cmath>
#include <string_view>

namespace Glass {

enum class SurfaceKind {
    Dock,
    ToolbarCapsule, // glass buttons, segmented controls
    Menu,           // menus / context menus / popovers
    Search,         // universal search overlay
    ControlCentre,
    LockCapsule,    // lock clock capsule (hero moment)
    GenericWindow,  // third-party / unknown: plain blur, no displacement
    MenuBar,        // transparent strip; dropdowns refract per-rect
    Launcher,       // app launcher plate (Search recipe, own rects)
    Widgets,        // floating widget cards (own rects)
    Notifications,  // panel-less centre, cards float (own rects)
    Accessibility,  // panel plate (own rects)
    Banners,        // toast cards (own rects)
    Stage,          // Stage strip (own rects, glass-rects-stage.json)
    Count,          // sentinel: diag counter arrays size from this
};

struct GlassParams {
    float bezelPx;
    float rimShiftPx;
    float blurPx;        // Kawase-equivalent frost radius (heavy interior)
    float saturation;    // 1.0 = neutral
    float tintStrength;  // 0..1, light theme; host raises for dark
    float dispersionPx;  // <= 1, rim only
    bool displaced;      // false = Tier A frosted fallback for this surface
    float specular;      // rim arc strength; legibility surfaces gentler
    // OverShifted exponent. Dec 24: 1.4 (Dock/CC) / 1.6
    // (plates/menus/capsules) so the bend spreads across
    // the bezel instead of dying in the outer 2-4px under
    // frost (batch11 Dock kink; panel 2.6 bend invisible).
    // Mirrors Theme dockRimExponent/ccRimCurve/
    // panelRimExponent.
    float rimCurve = 1.6f;
};

inline GlassParams presetFor(SurfaceKind kind)
{
    switch (kind) {
    case SurfaceKind::Dock:
        // Measured on Pratik's video f-0010, same wallpaper
        // (Dec 20): stripe edge 10-90% ~6px outside -> ~8-9px
        // inside (added sigma ~2-3px -- stripes stay readable,
        // NOT the heavy plate frost), rim boundary displaced
        // ~+9px, interior washed/desaturated. blurPx 7 is the
        // Kawase chain nearest that sigma; saturation neutral
        // (the QML veil does the washing, counted once).
        // Same recipe as Theme.dock* / GlassBackdrop in-scene.
        // Bezel/shift 16 (Dec 20 batch10), raised bezel 22 /
        // rimShift 20 batch13: at 16/16 the same-wallpaper
        // retest diff was mean 0.071/max 22, kink faint at
        // 1x vs f-0010 (visible rim strip ~11px, gradient
        // too weak); 22/20 + in-scene rimSharp 0.85 reads
        // at 1x (diff mean 0.195/max 69). Caps below raised
        // 16 -> 24 so this preset is not silently clamped;
        // bezelEff (half*0.75) still protects small pills.
        // rimCurve 1.4 (batch11): matches Theme.dockRimExponent.
        // Dec 24: blur 6->5, saturation 1.0->1.18,
        // specular 0.55->0.65 -- mirrors Theme dock*
        // (sigma 2.2 / saturation 1.18, f-0010 saturated
        // stripes + bright top rim).
        return {22.0f, 20.0f, 5.0f, 1.18f, 0.02f, 0.0f, true, 0.0f, 1.4f};
    case SurfaceKind::ToolbarCapsule:
        // Dec 24: capsule = small Spotlight pill (f-0053):
        // near-sharp saturated centre, rim lens + bright
        // top arc. Blur 12->8, bezel/rim 8/7.5->10/9,
        // saturation 1.32->1.26 (veil lands it pastel),
        // specular 0.50->0.60, curve 1.6.
        return {10.0f, 9.0f, 8.0f, 1.26f, 0.02f, 0.0f, true, 0.0f, 1.6f};
    case SurfaceKind::Menu:
        // Legibility beats lens at 13px: menu veil lives in
        // QML (menuGlass, milky rule), gentler shift here.
        // Dec 24: blur 12->9 (menu over wallpaper keeps
        // colour/bands traceable, f-0208 class), bezel/rim
        // 8/7->10/8, saturation 1.32->1.24, specular
        // 0.40->0.48 (still gentlest: 13px legibility).
        return {10.0f, 8.0f, 9.0f, 1.24f, 0.03f, 0.0f, true, 0.0f, 1.6f};
    case SurfaceKind::Search:
        // Exclusive surfaces: never both displaced at once (perf budget).
        // Dec 24 plate recipe = Theme panel* (sigma 3.6 /
        // bezel 18 / rim 16 / saturation 1.24 / curve 1.6,
        // f-0053+f-0208): blur 24->13, bezel/rim 12/8->
        // 18/16, saturation 1.38->1.24, specular 0.55->0.68.
        return {18.0f, 16.0f, 13.0f, 1.24f, 0.025f, 0.0f, true, 0.0f, 1.6f};
    case SurfaceKind::ControlCentre:
        // Batch10 retest P1: rim bend not visible vs video
        // (stripes/bands bend at pill rims, frost inside).
        // Rim 8 under blur 24 erased the bend; rim 16
        // (Dock-measured class) and blur 18 so
        // band edges stay traceable through the frost.
        // Same recipe as Theme.cc* in-scene (sigma 3.8 /
        // bezel 12 / rimShift 16, profile peak ~13px).
        // Batch12: hatch ghosts erased inside pills vs
        // f-0057 (in-scene root cause was stale plate
        // sampling in GlassBackdrop); frost lowered with
        // in-scene sigma 3.8->3.4 -- blur 18->16.
        // Batch15: ghosts stronger/darker than f-0057's
        // faint frost; in-scene sigma 3.4->4.2 + veil up
        // a touch, so blur 16->18. Rim shift/curve kept,
        // so the rim bend still reads.
        // Batch17: ghosts still sharper/darker than
        // f-0057; in-scene sigma 4.2->5.0 + veil up a
        // touch, so blur 18->20. Rim shift/curve kept.
        // Batch20: ghosts stronger + blocky tap stepping
        // vs f-0057; in-scene sigma 5.0->6.0 with a
        // separable smooth kernel, veil/rim untouched,
        // so blur 20->24.
        // Dec 24: = Theme cc* (sigma 3.2 / bezel 14 / rim
        // 16 / saturation 1.22 / curve 1.4, f-0057): blur
        // 24->11, bezel 12->14, saturation 1.38->1.22,
        // specular 0.55->0.68.
        return {14.0f, 16.0f, 11.0f, 1.22f, 0.025f, 0.0f, true, 0.0f, 1.4f};
    case SurfaceKind::LockCapsule:
        // Hero capsule, Dec 24: blur 14->10, bezel/rim
        // 12/10->14/12, saturation 1.32->1.24, specular
        // 0.65->0.72 (strongest rim, still under the
        // specularFor 0.75 displaced cap), curve 1.6.
        return {14.0f, 12.0f, 10.0f, 1.24f, 0.02f, 0.0f, true, 0.0f, 1.6f};
    case SurfaceKind::MenuBar:
        // Clear bar itself: NO glass at all (fully transparent strip,
        // text on wallpaper). Effect bails while height <= 40; when a
        // dropdown expands the surface these Menu-like values apply to
        // the published menu rects only.
        return {10.0f, 8.0f, 9.0f, 1.24f, 0.03f, 0.0f, true, 0.0f, 1.6f}; // = Menu
    case SurfaceKind::Launcher:
    case SurfaceKind::Widgets:
    case SurfaceKind::Notifications:
    case SurfaceKind::Accessibility:
    case SurfaceKind::Banners:
    case SurfaceKind::Stage:
        return {18.0f, 16.0f, 13.0f, 1.24f, 0.025f, 0.0f, true, 0.0f, 1.6f}; // = Search plate
    case SurfaceKind::GenericWindow:
        // ext-background-effect-v1 carries only an integer region — no
        // radius/SDF/light metadata — so third parties get honest plain
        // blur until/unless a private Glass protocol exists. Never fake
        // refraction we cannot shape correctly.
        // Plain frost + a fallback rim arc (~0.35): Tier A
        // surfaces still need a top edge, not a flat slab.
        // Dec 24: blur 20->12, saturation 1.28->1.18 --
        // generic windows are mostly solid content
        // (f-0232 Finder); heavy frost behind them only
        // greys the wallpaper at the edges. Still plain
        // blur, no displacement, fallback arc 0.35.
        return {0.0f, 0.0f, 12.0f, 1.18f, 0.03f, 0.0f, false, 0.0f};
    case SurfaceKind::Count:
        break; // sentinel, never a real surface
    }
    return presetFor(SurfaceKind::GenericWindow);
}

// Accessibility / power overrides, applied after the preset. These mirror
// the prototype's separate toggles; they are not quality settings.
struct GlassOverrides {
    bool reduceTransparency = false; // -> solid, no displacement
    bool increaseContrast = false;   // -> stronger tint + rim
    bool lowPower = false;           // -> Tier A frosted (blur only)
};

inline GlassParams applyOverrides(GlassParams p, const GlassOverrides &o)
{
    // Non-finite preset fields (a future preset typo, a config-fed
    // value) must never reach a uniform: std::clamp(NaN, lo, hi)
    // propagates NaN, and a NaN bezel/saturation blanks or
    // un-masks the whole surface in the shader. Sanitise first,
    // to neutral values, then apply overrides/caps as usual.
    auto finiteOr = [](float v, float fallback) {
        return std::isfinite(v) ? v : fallback;
    };
    p.bezelPx = finiteOr(p.bezelPx, 0.0f);
    p.rimShiftPx = finiteOr(p.rimShiftPx, 0.0f);
    p.blurPx = finiteOr(p.blurPx, 0.0f);
    p.saturation = finiteOr(p.saturation, 1.0f);
    p.tintStrength = finiteOr(p.tintStrength, 0.0f);
    p.dispersionPx = finiteOr(p.dispersionPx, 0.0f);
    p.specular = finiteOr(p.specular, 0.0f);
    p.rimCurve = std::clamp(finiteOr(p.rimCurve, 1.6f), 0.5f, 4.0f);
    if (o.reduceTransparency) {
        p.displaced = false;
        p.rimShiftPx = 0.0f;
        p.dispersionPx = 0.0f;
        p.specular = 0.0f; // solid surface, no rim arc / inner shadow
        p.tintStrength = 1.0f; // solid surface, host picks the colour
        p.saturation = 1.0f;
    } else if (o.lowPower) {
        // Automatic degradation target: finished frosted Tier A, never a
        // broken half-lens. Blur is CAPPED, not raised: forcing 12px
        // made the low-power path the most expensive blur on screen.
        p.displaced = false;
        p.rimShiftPx = 0.0f;
        p.dispersionPx = 0.0f;
        // Tier A keeps a fallback rim arc (~0.35 max): frost
        // with no edge light reads as a flat grey slab.
        p.specular = std::min(p.specular * 0.6f, 0.35f);
        // Floor 4, not 6: Dec 24 Dock blur is 5 -- low
        // power must never RAISE blur (cost + frost).
        p.blurPx = std::clamp(p.blurPx, 4.0f, 10.0f);
        p.saturation = std::min(p.saturation, 1.25f); // frosted, not vivid
    }
    if (o.increaseContrast) {
        p.tintStrength = std::min(1.0f, p.tintStrength + 0.25f);
        p.saturation = std::min(p.saturation, 1.15f); // legibility over colour
        if (p.displaced)
            p.specular = std::min(0.95f, p.specular + 0.15f); // firmer rim
    }
    // Dec 26 (Pratik: fake forced refraction border + blue
    // sweep -- remove, make it real): painted specular arc,
    // angular glow, inner shade and dispersion are OFF for
    // every surface, whatever a preset/config asks. The
    // lens is displacement of the real backdrop only.
    p.specular = 0.0f;
    p.dispersionPx = 0.0f;
    // Hard caps from the study, whatever the caller asked for.
    p.dispersionPx = std::clamp(p.dispersionPx, 0.0f, 1.0f);
    p.bezelPx = std::clamp(p.bezelPx, 0.0f, 24.0f); // Dock 22 batch13
    p.rimShiftPx = std::clamp(p.rimShiftPx, 0.0f, 24.0f); // Dock 20 batch13
    p.saturation = std::clamp(p.saturation, 1.0f, 1.40f);
    p.tintStrength = std::clamp(p.tintStrength, 0.0f, 1.0f);
    p.specular = std::clamp(p.specular, 0.0f, 1.0f);
    p.blurPx = std::clamp(p.blurPx, 0.0f, 30.0f); // frost ceiling
    return p;
}

// Effective bezel / rim travel for a shape whose smaller
// half-dimension is minHalfPx (winning pill or whole surface).
// The shader mirrors these clamps; they live here so the rule
// is logic-tested, not just GLSL. Rim travel must clamp to the
// EFFECTIVE bezel: clamping only to the preset bezel let a
// 16px-tall pill (effective bezel 6) displace 8px, past its
// own centre, inverting the bend mid-pill.
inline float bezelEffPx(float bezelPx, float minHalfPx)
{
    // Mirror the shader exactly: bezel is floored at 1 there
    // (inset/bezelEff must never divide by zero), so a 0-bezel
    // preset (GenericWindow) has effective bezel 1, not 0 --
    // the pure rule used to disagree with the GLSL it claims
    // to mirror. Non-finite inputs land on the same floor.
    const float bezel = std::isfinite(bezelPx)
        ? std::max(bezelPx, 1.0f) : 1.0f;
    const float half = std::isfinite(minHalfPx)
        ? std::max(minHalfPx, 0.0f) : 0.0f;
    return std::max(std::min(bezel, std::max(half * 0.75f, 1.0f)),
                    1.0f);
}

inline float rimShiftEffPx(float rimShiftPx, float bezelPx,
                           float minHalfPx)
{
    const float rim = std::isfinite(rimShiftPx)
        ? std::max(rimShiftPx, 0.0f) : 0.0f;
    return std::min(rim, bezelEffPx(bezelPx, minHalfPx));
}

// WindowPaintData transform gate. drawWindow receives the paint
// data AFTER earlier effects' paintWindow transforms (scale /
// translation / rotation from minimize, present-windows, open
// animations), but the composite quad, capture rect, pill rects
// and scissor are all built from the untransformed frameGeometry.
// Rendering anyway painted a full-size glass slab at the resting
// position while the window content animated scaled/translated
// away from it -- a detached ghost plate, worst exactly during
// the hero animations. Until the transform is applied to every
// quantity (origin semantics need VM proof), non-identity paint
// data degrades to the QML veil for those frames: the surface
// stays translucent glass, just without the compositor lens.
// Epsilon, not equality: animation springs settle asymptotically
// and a 1.0000001 scale must not lose the lens forever.
inline bool paintTransformIsIdentity(double xScale, double yScale,
                                     double xTranslation,
                                     double yTranslation,
                                     double rotationAngle)
{
    if (!std::isfinite(xScale) || !std::isfinite(yScale)
        || !std::isfinite(xTranslation)
        || !std::isfinite(yTranslation)
        || !std::isfinite(rotationAngle))
        return false;
    return std::abs(xScale - 1.0) < 0.001
        && std::abs(yScale - 1.0) < 0.001
        && std::abs(xTranslation) < 0.5
        && std::abs(yTranslation) < 0.5
        && std::abs(rotationAngle) < 0.01;
}

// Dither exists to break up the tint gradient; a solid tint
// (Reduce Transparency) has no gradient and must stay a clean
// solid, and a fading surface's dither sparkles against the
// wallpaper at full amplitude -- scale it with opacity.
inline float ditherFor(bool solidTint, float opacity)
{
    if (solidTint || !std::isfinite(opacity))
        return 0.0f;
    return std::clamp(opacity, 0.0f, 1.0f);
}

// Repaint-coverage gate for the backdrop capture. The host used
// the covered region's BOUNDING RECT: an L-shaped / holed region
// (a window above occluding the middle) passed while its interior
// still held last frame's final composite, and covered pixels near
// the hole sampled that stale glass through the blur/displacement
// -- feedback smear. Area is the honest measure: allow the same
// 1px border trim the bounding gate allowed ((w-2)*(h-2)), but a
// hole of any real size now fails and the frame degrades to the
// QML veil instead of feeding back.
inline bool coverageSufficient(double coveredAreaPx, double windowWidthPx,
                               double windowHeightPx)
{
    if (!std::isfinite(coveredAreaPx) || !std::isfinite(windowWidthPx)
        || !std::isfinite(windowHeightPx) || windowWidthPx <= 0.0
        || windowHeightPx <= 0.0)
        return false;
    // A sliver of a surface on this output (mostly offscreen /
    // spanning outputs, 1-2px visible) made the trimmed need
    // zero, so ZERO covered area passed and the capture sampled
    // last frame's composite around the sliver. Thin dimensions
    // get no border allowance: require them in full.
    const double needW = windowWidthPx <= 2.0
        ? windowWidthPx : windowWidthPx - 2.0;
    const double needH = windowHeightPx <= 2.0
        ? windowHeightPx : windowHeightPx - 2.0;
    return coveredAreaPx >= needW * needH;
}

// Capture downscale for the pixel cap. Over-cap surfaces used to
// degrade to frost but STILL captured+blurred the full unbounded
// area (a 2x Launcher is ~2.3Mpx against the 2M cap), so the cap
// bounded nothing. Capturing at sqrt(cap/area) keeps the pixel
// count at the cap and the lens stays on -- the bend samples a
// slightly softer backdrop, which the Kawase chain was going to
// soften anyway. 1.0 = capture at device resolution.
inline double captureDownscaleFor(double areaPx, double capPx)
{
    if (!std::isfinite(areaPx) || !std::isfinite(capPx)
        || areaPx <= 0.0 || capPx <= 0.0 || areaPx <= capPx)
        return 1.0;
    // Floor at 0.1: the shader's deviceScale band floor and the
    // Kawase offset floor both stop there, so a deeper downscale
    // (8K surface, minimum 100k cap config) made capture-space
    // bands wider than the logical widths every other uniform
    // assumed. The cap is a perf bound; past 0.1 correctness of
    // the rim bands wins and the capture simply exceeds it.
    return std::max(std::sqrt(capPx / areaPx), 0.1);
}

// One shell-published rect vs the surface it claims to belong to
// (fit slack scales with the surface, rectFitSlackPx below).
// Pure so the host can cache the raw published set and re-filter
// on resize without re-reading/re-parsing the file: Search height
// springs with results, and the old (mtime, geometry) cache key
// re-parsed the JSON on every spring frame.
inline bool rectFitsSurface(double x, double y, double w, double h,
                            double geoWidth, double geoHeight);

// Tier A frost for ONE frame (displaced-surface budget spent, or
// capture over the pixel cap): lens/specular/dispersion off, but
// blur stays at the preset -- raising it to 12px (the old budget
// path) made degradation cost MORE capture+blur than the lens it
// replaced. The mask/veil/saturation still read as finished glass.
inline GlassParams frostFallback(GlassParams p)
{
    p.displaced = false;
    p.rimShiftPx = 0.0f;
    p.dispersionPx = 0.0f;
    // Fallback rim arc ~0.35 (08-C8): Tier A had NO rim at
    // all. Blur capped at 16 so degradation is not the most
    // expensive frost on screen; still finished frost.
    p.specular = std::min(std::max(p.specular, 0.0f) * 0.65f, 0.35f);
    if (std::isfinite(p.blurPx))
        p.blurPx = std::min(p.blurPx, 12.0f); // Dec 24 plate blur 13
    return p;
}

// Dual-Kawase chain shape, one source for the host passes and
// the margin below: levels halve each step, tap offset walks
// DEVICE texels (blurPx is logical, so scale it or HiDPI frost
// halves). These were open-coded in the host; the margin used
// its own blur guess and the two could drift apart.
inline int kawaseLevelsFor(float blurPx)
{
    if (!std::isfinite(blurPx) || blurPx < 2.0f)
        return 2;
    return blurPx < 6.0f ? 3 : 4;
}

// Levels for a capture already downscaled by the pixel cap.
// Each halving doubles a capture texel's logical footprint, so
// keeping the full level count on a half-resolution capture
// over-blurs exactly the huge surfaces the cap downscaled --
// the wallpaper colour/detail Clear exists to show was washed
// out twice (once by the downscale, once by the extra level).
// Drop one level when the capture is materially downscaled;
// the offset below already walks capture texels.
inline int kawaseLevelsForCapture(float blurPx, float geoScale)
{
    const int levels = kawaseLevelsFor(blurPx);
    if (std::isfinite(geoScale) && geoScale < 0.75f && levels > 2)
        return levels - 1;
    return levels;
}

inline float kawaseOffsetPx(float blurPx, float scale)
{
    // Lower clamp matches the shader's deviceScale floor: an
    // extreme downscale (geoScale ~0.4) clamped to 0.5 here
    // walked the taps farther than the capture-space blur the
    // margin/uniforms assumed.
    const float s = std::isfinite(scale)
        ? std::clamp(scale, 0.1f, 4.0f) : 1.0f;
    const float b = std::isfinite(blurPx)
        ? std::clamp(blurPx, 0.0f, 30.0f) : 0.0f;
    return 1.0f + b * s * 0.25f;
}

// Backdrop capture / repaint-expansion margin (logical px), one
// formula for scene registration, prePaint expansion and capture:
// rim travel + blur reach + slack. The old blur*2+4 under-shot
// the Kawase support (offset taps at every halved level, up taps
// at +-2 offset): near the capture edge the chain sampled
// clamp-to-edge streaks, biasing frost inside the surface border
// wherever the wallpaper kept changing past the margin -- worst
// on GenericWindow (blur 12, margin was 28). blur*3+8 keeps the
// residual weight at the capture edge negligible; capped so a
// wild preset cannot balloon every capture.
inline float marginFor(const GlassParams &p)
{
    // Solid tint (Reduce Transparency) samples no backdrop, so
    // there is no margin to capture or repaint-expand into:
    // damage in the old 14px ring around the Dock (a window
    // moving nearby) forced a full Dock repaint+composite for
    // a surface whose pixels cannot change from below.
    if (std::isfinite(p.tintStrength) && p.tintStrength >= 0.999f)
        return 0.0f;
    const float blur = std::isfinite(p.blurPx)
        ? std::clamp(p.blurPx, 0.0f, 30.0f) : 0.0f;
    // Rim clamp matches the applyOverrides hard cap (24, batch13
    // Dock rim 20 / CC rim 16): the old 12 under-captured vs the
    // stated rim+blur*3+8 formula (batch19 INFO) -- harmless
    // while displacement samples inward, silently wrong if
    // sampling ever turns outward.
    const float rim = std::isfinite(p.rimShiftPx)
        ? std::clamp(p.rimShiftPx, 0.0f, 24.0f) : 0.0f;
    // Cap 96: worst plate (rim 16 + blur 13*3 + 8 = 63)
    // fits with headroom; cap only binds wild presets.
    return std::min(rim + blur * 3.0f + 8.0f, 96.0f);
}

// A tint at (near) 1.0 hides the backdrop completely: the
// composite colour is the tint whatever was captured, so the
// host skips capture+blur entirely (Reduce Transparency paid a
// full backdrop capture per surface per frame for pixels the
// mix discarded). One predicate so host and tests agree.
inline bool isSolidTint(float tint)
{
    return std::isfinite(tint) && tint >= 0.999f;
}

// Fit slack for shell-published rects vs the surface geometry.
// Rects are transform-true, and entrance springs overshoot
// (scale past 1.0) -- a fixed 4px slack dropped the plate rect
// of a wide surface mid-overshoot (896px Launcher at 1.01 scale
// is ~4.5px per side), blanking its backdrop for a frame.
// Slack scales with the surface, floored at the old 4px; a
// foreign set (CC pills in a banner surface) still misses by
// hundreds of px and is rejected.
inline float rectFitSlackPx(float geoWidth, float geoHeight)
{
    const float m = std::max(
        std::isfinite(geoWidth) ? geoWidth : 0.0f,
        std::isfinite(geoHeight) ? geoHeight : 0.0f);
    return std::clamp(m * 0.02f, 4.0f, 24.0f);
}

inline bool rectFitsSurface(double x, double y, double w, double h,
                            double geoWidth, double geoHeight)
{
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(w)
        || !std::isfinite(h) || w <= 4.0 || h <= 4.0
        || w > 10000.0 || h > 10000.0
        || !std::isfinite(geoWidth) || !std::isfinite(geoHeight)
        || geoWidth <= 0.0 || geoHeight <= 0.0)
        return false;
    const double slack = rectFitSlackPx(float(geoWidth), float(geoHeight));
    return x >= -slack && y >= -slack
        && x + w <= geoWidth + slack && y + h <= geoHeight + slack;
}

// Tint actually composited: the Clear<->Tinted slider scales the
// preset veil, but accessibility floors are not slider-negotiable.
// Reduce Transparency is solid at ANY slider position (a Clear
// slider used to scale its 1.0 tint back to a translucent veil);
// Increase Contrast keeps at least its firmed preset tint.
inline float effectiveTint(const GlassParams &p, const GlassOverrides &o,
                           float tintScale, bool darkAppearance = true)
{
    if (o.reduceTransparency)
        return 1.0f;
    // The veil total lives in QML (milky rule: Clear plate
    // 0.34 light / 0.36 dark, menu 0.46/0.48, Dock 0.18/0.30;
    // Tinted firms to milky white in light, dark tint in
    // dark); this compositor tint is only the ~0.02-0.03
    // remainder, firmed 1.25x in light where the QML veil is
    // white. It must never grow back into a second stacked
    // veil (08-C2).
    const float veil = p.tintStrength * (darkAppearance ? 1.0f : 1.25f);
    const float scale = std::isfinite(tintScale) ? tintScale : 1.0f;
    const float scaled = std::clamp(veil * scale, 0.0f, 1.0f);
    // The IC floor is the firmed veil itself, which in light
    // mode is tintStrength * 1.25 and can exceed 1 for a wild
    // preset: the return is a mix factor, clamp it like one.
    return std::clamp(o.increaseContrast ? std::max(scaled, veil)
                                         : scaled,
                      0.0f, 1.0f);
}

// The Clear<->Tinted slider drives the whole material, not just
// the veil: Tinted is firmer frost with muted colour (milky
// white in light, dark tint in dark -- milky rule),
// clearer-than-Clear is thinner frost with the colour
// left vivid. The slider used to scale only tintStrength, so a
// Tinted surface kept Clear's 1.38 saturation lift and 3px Dock
// blur under a firmer white veil -- washed, not frosted.
// Applied after applyOverrides; accessibility caps re-asserted
// here so the slider can never undo them.
inline GlassParams applyTintScale(GlassParams p, float tintScale,
                                  const GlassOverrides &o)
{
    const float s = std::isfinite(tintScale)
        ? std::clamp(tintScale, 0.0f, 2.0f) : 1.0f;
    if (o.reduceTransparency) {
        // Solid surface: the backdrop is invisible except the
        // 1px AA mask edge, so blur beyond a token amount is
        // pure capture cost. Saturation is already 1.
        p.blurPx = std::min(p.blurPx, 2.0f);
        return p;
    }
    if (s > 1.0f) { // toward Tinted (scale caps at 2.0)
        const float t = std::min(s - 1.0f, 1.0f);
        p.saturation = std::min(p.saturation, 1.38f - 0.23f * t);
        p.blurPx = std::min(p.blurPx * (1.0f + 0.5f * t), 30.0f);
        // Tinted material (milky in light, dark tint in dark)
        // scatters the rim arc too: a full-strength specular
        // over Tinted frost read as a hard outline on a soft
        // surface. Soften toward
        // Tinted; Increase Contrast keeps its firmed rim (the
        // a11y floor is not the slider's to spend).
        if (!o.increaseContrast)
            p.specular *= 1.0f - 0.25f * t;
    } else if (s < 1.0f) { // clearer than the Clear preset
        p.blurPx *= 0.7f + 0.3f * s;
        // Clearer than Clear is thinner frost AND more vivid
        // colour (the wallpaper is the material); blur alone
        // thinning left the colour at the preset lift. Small
        // step, still under the 1.40 study cap below.
        p.saturation += 0.05f * (1.0f - s);
    }
    if (o.lowPower) { // Tier A caps are not slider-negotiable
        p.blurPx = std::clamp(p.blurPx, 4.0f, 10.0f);
        p.saturation = std::min(p.saturation, 1.25f);
    }
    if (o.increaseContrast)
        p.saturation = std::min(p.saturation, 1.15f);
    p.saturation = std::clamp(p.saturation, 1.0f, 1.40f);
    p.blurPx = std::clamp(p.blurPx, 0.0f, 30.0f);
    return p;
}

// Displaced-surface budget exemption. Draw order is bottom-up,
// so the always-on Dock (and banners) consumed the budget first
// and the surface the user just opened -- dropdown, Search, CC
// -- degraded to frost exactly when it was most visible. User-
// opened foreground panels/menus never lose the lens to
// background surfaces; the budget still caps the counted kinds
// (Dock, banners, capsules, generic), and the shell's mutual
// exclusion bounds how many exempt panels coexist (one panel +
// dropdown + banners + Dock is the realistic worst frame).
// Hard ceiling on budget-exempt displaced surfaces per frame
// (batch19 LOW). Kind identity is client-supplied (app_id/role/
// tag, unauthenticated), so exemption cannot be unbounded: N
// spoofed glass-search/launcher/controlcentre/lock windows each
// forced a per-frame backdrop capture + Kawase chain with no
// count limit. Real shell coexistence is bounded by mutual
// exclusion (menubar + menu + one panel + notifications +
// lock capsule ~= 5), so 6 never binds the real shell; beyond
// it the host skips glass entirely (no capture -- frost
// fallback would still capture+blur). Residual: identity is
// still unauthenticated within the ceiling (a spoofed surface
// drawn earlier can consume a slot / present as shell), and
// non-exempt kinds still frost-capture past MaxDisplaced --
// binding kind to the shell pid/exe (or a private protocol)
// is the follow-up; not done here because EffectWindow pid
// API could not be compile-verified in this environment and a
// wrong guess breaks the effect build / real shell.
inline constexpr int kMaxExemptDisplacedSurfaces = 6;
inline bool exemptCeilingReached(int exemptDisplacedThisFrame)
{
    return exemptDisplacedThisFrame >= kMaxExemptDisplacedSurfaces;
}

inline bool budgetExemptKind(SurfaceKind kind)
{
    switch (kind) {
    case SurfaceKind::Menu:
    case SurfaceKind::MenuBar:
    case SurfaceKind::Search:
    case SurfaceKind::Launcher:
    case SurfaceKind::ControlCentre:
    case SurfaceKind::Widgets:
    case SurfaceKind::Notifications:
    case SurfaceKind::Accessibility:
    case SurfaceKind::LockCapsule:
        return true;
    default:
        return false;
    }
}

// Tint veil colour -- milky rule (Pratik Dec 19: milky white
// ONLY in light mode with Tinted on). The compositor veil
// follows appearance at EVERY setting, not just the solid
// legibility surfaces: dark appearance gets a DARK veil
// (Clear = dark translucent, Tinted = dark tint, RT/IC =
// dark solid -- a white veil in Dark read as milky slab over
// bright wallpaper and fringed AA edges white); light
// appearance keeps white (Clear = whisper, Tinted = milky,
// RT/IC = white solid). Wallpaper supplies the colour
// through the low Clear alpha either way.
struct TintColour { float r, g, b; };
inline TintColour tintColourFor(const GlassOverrides &o,
                                bool darkAppearance)
{
    (void)o; // RT/IC solid takes the same appearance colour
    if (darkAppearance)
        return {0.08f, 0.09f, 0.11f};
    return {1.0f, 1.0f, 1.0f};
}

// Edge light follows appearance, mirroring the QML tokens:
// specular alpha 0.55 light vs 0.30 dark -- a top arc wrapping
// the corners, never a uniform chalk outline (08-C4/C8).
// Presets carry the LIGHT strength; dark scales to ~0.55x.
// Non-displaced Tier A / generic surfaces keep their fallback
// arc (preset/frostFallback already capped it ~0.35); solid
// Reduce Transparency arrives with specular 0 and stays 0.
inline float specularFor(const GlassParams &p, bool darkAppearance)
{
    if (!std::isfinite(p.specular) || p.specular <= 0.0f)
        return 0.0f;
    const float s = darkAppearance ? p.specular * 0.55f : p.specular;
    return std::min(s, p.displaced ? 0.75f : 0.35f);
}

inline float innerShadowFor(const GlassParams &p, bool darkAppearance)
{
    if (!std::isfinite(p.specular) || p.specular <= 0.0f)
        return 0.0f; // solid: no dark rim band
    // Shade follows the surface's edge-light budget: Menu's
    // gentler specular (0.55, legibility at 13px) carried the
    // same inner shade as the Lock capsule (0.90), darkening
    // menu rims past what their arc balances. Full shade at
    // the CC/Dock specular level, proportionally less below.
    const float budget = std::min(p.specular / 0.55f, 1.0f);
    return (darkAppearance ? 0.06f : 0.045f) * budget;
}

// Config sanity: kwinrc values are user-editable, and a NaN /
// out-of-range entry must never reach a uniform (NaN light angle
// blanks the specular arc; a negative corner radius inverts the
// SDF). Non-finite falls back to the shipped default.
inline float clampCornerRadiusPx(double v)
{
    if (!std::isfinite(v) || v <= 0.0)
        return 0.0f; // 0 = per-kind default
    return float(std::min(v, 64.0));
}

inline float lightAngleRadFor(double degrees)
{
    if (!std::isfinite(degrees))
        degrees = -135.0; // shipped top-left light
    double wrapped = std::fmod(degrees, 360.0);
    if (wrapped > 180.0)
        wrapped -= 360.0;
    if (wrapped < -180.0)
        wrapped += 360.0;
    return float(wrapped * 3.141592653589793 / 180.0);
}

inline float clampTintScale(double v)
{
    if (!std::isfinite(v))
        return 1.0f;
    return float(std::clamp(v, 0.0, 2.0));
}

// Which published pill owns a pixel, from per-pill SDF values
// (negative inside). Rects NEST: Search/Launcher publish the
// plate AND the search capsule inside it, MenuBar a dropdown
// and its submenu. The shader used to take the SMALLEST SDF
// (deepest inside), so inside the capsule the plate always won
// and the capsule edge -- the visible pill -- got no bend, no
// specular, no inner shadow; its rim was plate-interior flat.
// The owner is the pill whose EDGE is nearest: among pills
// containing the pixel, the largest SDF (closest to its edge);
// outside all of them, the smallest (closest pill, mask
// feather). Pure so the rule is logic-tested; the shader
// mirrors it. Returns -1 for no pills / all non-finite.
inline int pillWinnerIndex(const float *distances, int count)
{
    int inside = -1;
    int outside = -1;
    for (int i = 0; i < count; ++i) {
        const float d = distances[i];
        if (!std::isfinite(d))
            continue;
        if (d < 0.0f) {
            if (inside < 0 || d > distances[inside])
                inside = i;
        } else if (outside < 0 || d < distances[outside]) {
            outside = i;
        }
    }
    return inside >= 0 ? inside : outside;
}

// Kinds whose glass shape is defined by shell-published rects
// (panel-less pills/cards, Dock plate inside its taller surface,
// menubar dropdowns, inset Search/Launcher plates). For these a
// whole-surface fallback paints a ghost slab over transparent
// areas, so no valid rects means no backdrop pass at all -- the
// QML veil carries the surface until rects land.
inline bool rectDefinedKind(SurfaceKind kind)
{
    switch (kind) {
    case SurfaceKind::Dock:
    case SurfaceKind::MenuBar:
    case SurfaceKind::Search:
    case SurfaceKind::Launcher:
    case SurfaceKind::ControlCentre:
    case SurfaceKind::Widgets:
    case SurfaceKind::Notifications:
    case SurfaceKind::Accessibility:
    case SurfaceKind::Banners:
    case SurfaceKind::Stage:
        return true;
    default:
        return false;
    }
}

// Geometry identity for the shared "glass-shell" class (the
// layer-shell scope is invisible to the public EffectWindow
// API). Pure so the multi-output cases are logic-tested: the
// side-Dock check used an ABSOLUTE y > 40 to exclude top-right
// panels, so on a lower output (screen y offset 1080) a
// Control Centre at that output's top edge passed y > 40,
// matched the side-strip width/height, and classified as Dock
// before the overlay check ever ran. All anchors are relative
// to the surface's own output here.
struct GeoRect { double x, y, w, h; };

inline bool isMenuBarGeometry(const GeoRect &geo, const GeoRect &out)
{
    // Top-anchored full-width strip; height grows for dropdowns.
    if (out.w > 0.0 && geo.y <= out.y + 2.0
        && geo.w >= out.w * 0.95 && geo.h < out.h * 0.95)
        return true;
    return geo.h <= 40.0 && geo.w > geo.h * 4.0;
}

inline bool isDockGeometry(const GeoRect &geo, const GeoRect &out)
{
    // Bottom Dock: 124px surface (plate + tooltip room), grows
    // to 244+ for the context menu, always bottom-anchored.
    const bool bottomAnchored = out.h > 0.0
        && geo.y + geo.h >= out.y + out.h - 2.0;
    if (bottomAnchored && geo.w >= 280.0 && geo.w <= 1400.0
        && geo.h >= 100.0 && geo.h <= 420.0)
        return true;
    // Side Dock: 124-wide strip at the left/right edge, below
    // the menu bar. Relative y excludes this output's top-right
    // panels (widgets/NC/banners sit at the output's top edge).
    const bool sideAnchored = out.w > 0.0
        && (geo.x <= out.x + 2.0
            || geo.x + geo.w >= out.x + out.w - 2.0);
    if (sideAnchored && geo.y > out.y + 40.0 && geo.w >= 100.0
        && geo.w <= 420.0 && geo.h >= 280.0)
        return true;
    // Fallback when anchoring is unavailable/unsettled; y is
    // relative to the output so a top panel on a lower output
    // (global y in the thousands) cannot match it.
    return geo.h >= 48.0 && geo.h <= 140.0
        && geo.w >= 280.0 && geo.w <= 1400.0
        && geo.y > out.y + 320.0;
}

// Dedicated Stage strip surface (the shell's strip is 84 wide at
// a 12px left margin, vertically centred, height capped at
// output-128). The width band sits BELOW the side-Dock minimum
// (100) so this can never steal a Dock, and the fullscreen
// wallpaper surface the strip currently lives inside never
// matches: compositing under its opaque image would be invisible
// (the composite draws under window content), so Stage refracts
// only once it is its own surface above the wallpaper -- via
// this geometry or the glass-stage role. Rects are then
// surface-local and the fit filter rejects the wallpaper-local
// set published today, so nothing paints a ghost slab meanwhile.
inline bool isStageGeometry(const GeoRect &geo, const GeoRect &out)
{
    if (out.w <= 0.0 || out.h <= 0.0)
        return false;
    return geo.x >= out.x - 2.0 && geo.x <= out.x + 24.0
        && geo.w >= 64.0 && geo.w < 100.0
        && geo.y > out.y + 40.0
        && geo.h >= 160.0 && geo.h < out.h * 0.95;
}

inline bool isTopRightOverlayGeometry(const GeoRect &geo,
                                      const GeoRect &out)
{
    const bool rightAnchored = out.w > 0.0
        && geo.x + geo.w >= out.x + out.w - 2.0;
    return rightAnchored && geo.y <= out.y + 2.0
        && geo.w >= 320.0 && geo.w <= 440.0 && geo.h >= 48.0;
}

// Map a shell surface role to a preset. glass-shell sets layer-shell
// scope "glass-<objectName>" (dock/menubar/search/launcher/controlcentre/
// lock), but KWin 6.8.4's public EffectWindow API does not expose the
// layer-shell namespace/scope, so the effect matches these strings
// against windowClass()/windowRole()/tag() and falls back to heuristics
// for the plain "glass-shell" class. Unknown roles -> GenericWindow.
inline SurfaceKind surfaceKindForRole(std::string_view role)
{
    if (role == "glass-dock")
        return SurfaceKind::Dock;
    if (role == "glass-menubar")
        return SurfaceKind::MenuBar;
    if (role == "glass-launcher")
        return SurfaceKind::Launcher;
    if (role == "glass-controlcentre")
        return SurfaceKind::ControlCentre;
    if (role == "glass-menu")
        return SurfaceKind::Menu;
    if (role == "glass-search")
        return SurfaceKind::Search;
    if (role == "glass-control-centre")
        return SurfaceKind::ControlCentre;
    if (role == "glass-lock")
        return SurfaceKind::LockCapsule;
    if (role == "glass-capsule")
        return SurfaceKind::ToolbarCapsule;
    if (role == "glass-widgets")
        return SurfaceKind::Widgets;
    if (role == "glass-notifications")
        return SurfaceKind::Notifications;
    if (role == "glass-accessibility")
        return SurfaceKind::Accessibility;
    if (role == "glass-banners")
        return SurfaceKind::Banners;
    if (role == "glass-stage")
        return SurfaceKind::Stage;
    return SurfaceKind::GenericWindow;
}

// Shell-published per-pill rect file stem per kind ("" = the kind
// publishes no rects and refracts whole-surface). One table: the
// effect's refresh path and any test read the same names the shell
// writes (glass-rects-<stem>.json).
inline std::string_view rectFileStemFor(SurfaceKind kind)
{
    switch (kind) {
    case SurfaceKind::Dock: return "dock";
    case SurfaceKind::ControlCentre: return "controlcentre";
    case SurfaceKind::Search: return "search";
    case SurfaceKind::Launcher: return "launcher";
    case SurfaceKind::MenuBar: return "menubar";
    case SurfaceKind::Widgets: return "widgets";
    case SurfaceKind::Notifications: return "notifications";
    case SurfaceKind::Accessibility: return "accessibility";
    case SurfaceKind::Banners: return "banners";
    case SurfaceKind::Stage: return "stage";
    default: return {};
    }
}

// Identity markers the shell claims in publishGlassRects. Whitelist
// parse: a stale/foreign marker must never invent a kind.
inline SurfaceKind overlayKindForMarker(std::string_view name)
{
    if (name == "controlcentre")
        return SurfaceKind::ControlCentre;
    if (name == "widgets")
        return SurfaceKind::Widgets;
    if (name == "notifications")
        return SurfaceKind::Notifications;
    if (name == "accessibility")
        return SurfaceKind::Accessibility;
    if (name == "banners")
        return SurfaceKind::Banners;
    return SurfaceKind::GenericWindow;
}

inline SurfaceKind centreKindForMarker(std::string_view name)
{
    if (name == "search")
        return SurfaceKind::Search;
    if (name == "launcher")
        return SurfaceKind::Launcher;
    return SurfaceKind::GenericWindow;
}

} // namespace Glass
