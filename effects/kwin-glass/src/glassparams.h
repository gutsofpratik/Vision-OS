// Vision KWin effect — per-surface glass parameters. Original code.
// Pure C++ (no Qt/KWin dependency) so the preset table can be syntax- and
// logic-checked anywhere; the effect plugin is the only KWin-coupled part.
//
// Values are the study's per-surface recipe (GITHUB_LIQUID_GLASS_STUDY.md,
// "Winning refraction recipe" table), translated from the browser lens to
// compositor pixels. They are starting points for Pratik's eye on real
// hardware, not measured truths.
#pragma once

#include <algorithm>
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
    Count,          // sentinel: diag counter arrays size from this
};

struct GlassParams {
    float bezelPx;
    float rimShiftPx;
    float blurPx;        // Kawase-equivalent radius; LOW where displaced
    float saturation;    // 1.0 = neutral
    float tintStrength;  // 0..1, light theme; host raises for dark
    float dispersionPx;  // <= 1, rim only
    bool displaced;      // false = Tier A frosted fallback for this surface
};

inline GlassParams presetFor(SurfaceKind kind)
{
    switch (kind) {
    case SurfaceKind::Dock:
        return {12.0f, 10.0f, 3.0f, 1.35f, 0.05f, 0.8f, true}; // Clear Dock: wallpaper colour, near-zero tint
    case SurfaceKind::ToolbarCapsule:
        return {8.0f, 7.5f, 2.0f, 1.32f, 0.06f, 0.6f, true}; // Clear capsule
    case SurfaceKind::Menu:
        // Legibility beats lens at 13px: higher tint, gentler shift.
        return {8.0f, 7.0f, 4.0f, 1.32f, 0.10f, 0.5f, true};
    case SurfaceKind::Search:
    case SurfaceKind::ControlCentre:
        // Exclusive surfaces: never both displaced at once (perf budget).
        return {12.0f, 8.0f, 5.0f, 1.38f, 0.07f, 0.6f, true}; // Clear CC/Search pills
    case SurfaceKind::LockCapsule:
        return {12.0f, 10.0f, 2.0f, 1.32f, 0.06f, 0.8f, true}; // Clear lock capsule
    case SurfaceKind::MenuBar:
        // Clear bar itself: NO glass at all (fully transparent strip,
        // text on wallpaper). Effect bails while height <= 40; when a
        // dropdown expands the surface these Menu-like values apply to
        // the published menu rects only.
        return {8.0f, 7.0f, 4.0f, 1.32f, 0.10f, 0.5f, true};
    case SurfaceKind::Launcher:
    case SurfaceKind::Widgets:
    case SurfaceKind::Notifications:
    case SurfaceKind::Accessibility:
    case SurfaceKind::Banners:
        return {12.0f, 8.0f, 5.0f, 1.38f, 0.07f, 0.6f, true}; // Clear overlay
    case SurfaceKind::GenericWindow:
        // ext-background-effect-v1 carries only an integer region — no
        // radius/SDF/light metadata — so third parties get honest plain
        // blur until/unless a private Glass protocol exists. Never fake
        // refraction we cannot shape correctly.
        return {0.0f, 0.0f, 12.0f, 1.28f, 0.07f, 0.0f, false}; // Clear frost, wallpaper colour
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
    if (o.reduceTransparency) {
        p.displaced = false;
        p.rimShiftPx = 0.0f;
        p.tintStrength = 1.0f; // solid surface, host picks the colour
        p.saturation = 1.0f;
    } else if (o.lowPower) {
        // Automatic degradation target: finished frosted Tier A, never a
        // broken half-lens.
        p.displaced = false;
        p.rimShiftPx = 0.0f;
        p.blurPx = std::max(p.blurPx, 12.0f);
        p.saturation = std::min(p.saturation, 1.25f); // frosted, not vivid
    }
    if (o.increaseContrast) {
        p.tintStrength = std::min(1.0f, p.tintStrength + 0.25f);
        p.saturation = std::min(p.saturation, 1.15f); // legibility over colour
    }
    // Hard caps from the study, whatever the caller asked for.
    p.dispersionPx = std::clamp(p.dispersionPx, 0.0f, 1.0f);
    p.bezelPx = std::clamp(p.bezelPx, 0.0f, 12.0f);
    p.rimShiftPx = std::clamp(p.rimShiftPx, 0.0f, 10.0f);
    p.saturation = std::clamp(p.saturation, 1.0f, 1.40f);
    p.tintStrength = std::clamp(p.tintStrength, 0.0f, 1.0f);
    return p;
}

// Tint actually composited: the Clear<->Tinted slider scales the
// preset veil, but accessibility floors are not slider-negotiable.
// Reduce Transparency is solid at ANY slider position (a Clear
// slider used to scale its 1.0 tint back to a translucent veil);
// Increase Contrast keeps at least its firmed preset tint.
inline float effectiveTint(const GlassParams &p, const GlassOverrides &o,
                           float tintScale)
{
    if (o.reduceTransparency)
        return 1.0f;
    const float scaled = std::clamp(p.tintStrength * tintScale, 0.0f, 1.0f);
    return o.increaseContrast ? std::max(scaled, p.tintStrength) : scaled;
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
        return true;
    default:
        return false;
    }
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
    return SurfaceKind::GenericWindow;
}

} // namespace Glass
