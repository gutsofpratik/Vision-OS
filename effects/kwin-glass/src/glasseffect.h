// Vision KWin effect — SDF liquid-glass refraction. Original code,
// GPL-3.0-or-later. No copied KWin blur-effect code; built only on the
// public headers KWin 6.8.4 installs (effect/, opengl/, core/, scene/).
//
// STATUS (Dec 18 2026, 0.1.0-10): loads in VM, shaders compile, surfaces
// tracked, isActive() true — but paintWindow was never called for the
// Dock and dock pixels were identical on/off. Root-cause study against
// the installed libkwin 6.8.4 binary (call-graph disassembly, see
// glasseffect.cpp header) found the scene-registration defects fixed
// here; visual proof still needs the next VM boot (diag counters in
// debug() + one-shot logs per paint stage prove which stage runs).
//
// Architecture (one original effect owning corners+blur+rim, per study):
//   for each tracked glass-shell surface window, in drawWindow (the
//   final-draw hook, same stage blur-class effects use) BEFORE the
//   window's own content is drawn (renderTarget then holds exactly
//   the windows below it — paint order is bottom-up):
//     1. capture backdrop with expanded margin via
//        GLFramebuffer::blitFromRenderTarget (public, glframebuffer.h)
//     2. dual-Kawase down/up chain -> blurred backdrop texture
//     3. glass_composite.frag: SDF bezel displacement, saturation, tint,
//        specular, dither, AA mask, clipped to the repaint region
//     4. chain continues: window content paints over the composite
//   Non-glass windows: untouched.
//
// Scene registration (all three, blur-pattern API usage):
//   - BackgroundEffectItem with WINDOW-LOCAL effect bounds
//     (0,0,w,h) — updateGeometry() intersects the bounds with
//     windowContainer()->rect(), which is local; passing global
//     frameGeometry made the item empty for any surface not at the
//     screen origin (the Dock), so no repaint expansion ever happened.
//   - ItemEffect on the WindowItem itself, marking it hasEffects so
//     layer/direct-scanout candidacy and damage logic treat it as
//     effect-bearing (BackgroundEffectItem's addEffect is on itself).
//   - blocksDirectScanout() == true while loaded, so the compositor
//     cannot put the whole scene on hardware layers and skip the
//     effect chain (ItemView::paint renders items directly and never
//     calls Effect::paintWindow/drawWindow).
#pragma once

#include "glassparams.h"

#include <QHash>
#include <QDateTime>
#include <QSize>
#include <QSizeF>
#include <QRectF>
#include <QObject>
#include <QString>

#include <memory>
#include <vector>

#include <core/rect.h>
#include <effect/effect.h>

namespace KWin {
class BackgroundEffectItem;
class GLFramebuffer;
class GLShader;
class GLTexture;
class ItemEffect;
}

namespace Glass {

class GlassEffect : public KWin::Effect
{
    Q_OBJECT
public:
    GlassEffect();
    ~GlassEffect() override;

    bool isActive() const override;
    bool blocksDirectScanout() const override;
    void prePaintScreen(KWin::ScreenPrePaintData &data) override;
    void prePaintWindow(KWin::RenderView *view, KWin::EffectWindow *window,
                        KWin::WindowPrePaintData &data) override;
    bool paintWindow(const KWin::RenderTarget &renderTarget,
                     const KWin::RenderViewport &viewport,
                     KWin::EffectWindow *window, int mask,
                     const KWin::Region &deviceRegion,
                     KWin::WindowPaintData &data) override;
    bool drawWindow(const KWin::RenderTarget &renderTarget,
                    const KWin::RenderViewport &viewport,
                    KWin::EffectWindow *window, int mask,
                    const KWin::Region &deviceRegion,
                    KWin::WindowPaintData &data) override;
    void postPaintScreen() override;
    void reconfigure(KWin::Effect::ReconfigureFlags flags) override;
    QString debug(const QString &parameter) const override;

private:
    struct SurfaceState {
        SurfaceKind kind = SurfaceKind::GenericWindow;
        // shared_ptr: QHash values must be copyable. Destruction order
        // on erase: sceneItem first, then windowEffect (reverse decl).
        std::shared_ptr<KWin::BackgroundEffectItem> sceneItem;
        std::shared_ptr<KWin::ItemEffect> windowEffect;
        KWin::RectF localBounds; // last bounds given to sceneItem
        float lastMargin = -1.0f; // last repaint-expansion margin set
        // Margin inputs at last compute: ensureSceneRegistration
        // runs every prePaintWindow and rebuilt preset+overrides+
        // tint-scale params per surface per frame for a value that
        // only moves on kind/slider/config change.
        SurfaceKind lastMarginKind = SurfaceKind::Count;
        float lastMarginTint = -1.0f;
        int lastMarginOverrides = -1; // packed RT/IC/lowPower bits
        bool loggedNoWindowItem = false;
        // Registration log is one-shot per surface: bounds change
        // every spring frame (Search height), and logging each
        // change put qCInfo IO on the compositor thread at frame
        // rate for the whole animation.
        bool loggedRegistration = false;
    };

    // One render-target-sized texture + its FBO. Targets live in a
    // small pool keyed by size: Dock + CC + menubar dropdown render
    // in the same frame at different sizes, and the old single
    // shared capture/blurred/level targets reallocated their GL
    // textures on EVERY surface of EVERY frame whenever sizes
    // differed. The pool keeps each size's targets alive across
    // frames; acquire marks in-use for one render, release frees.
    struct Target {
        std::unique_ptr<KWin::GLTexture> texture;
        std::unique_ptr<KWin::GLFramebuffer> fbo;
        QSize size;
        bool inUse = false;
        quint64 lastUsed = 0;
        bool ensure(const QSize &wanted);
    };
    Target *acquireTarget(const QSize &size);
    void releaseTargets();
    // Bound pool memory: distinct sizes accumulate (Search height
    // springs mint a new capture size per frame) and 24 retained
    // cap-sized targets are ~192MB of VRAM nobody is using.
    void trimTargetPool();

    bool isGlassWindow(KWin::EffectWindow *window) const;
    bool isFullscreenShellSurface(KWin::EffectWindow *window) const;
    SurfaceKind kindForWindow(KWin::EffectWindow *window) const;
    void trackWindow(KWin::EffectWindow *window);
    // Create/refresh BackgroundEffectItem + ItemEffect for a tracked
    // surface. Safe to call every frame; no-op when already correct.
    void ensureSceneRegistration(KWin::EffectWindow *window,
                                 SurfaceState &state);
    void loadConfig();
    bool ensureShaders(); // lazy: needs a current GL context
    bool renderGlassBackdrop(const KWin::RenderTarget &renderTarget,
                             const KWin::RenderViewport &viewport,
                             KWin::EffectWindow *window, SurfaceKind kind,
                             const KWin::Region &deviceRegion,
                             float opacity);

    QHash<KWin::EffectWindow *, SurfaceState> m_surfaces;

    std::unique_ptr<KWin::GLShader> m_kawaseDown;
    std::unique_ptr<KWin::GLShader> m_kawaseUp;
    std::unique_ptr<KWin::GLShader> m_composite;
    bool m_shadersLoaded = false;
    bool m_shadersFailed = false; // latched: log once, stay inactive
    // VM/software GL (llvmpipe/softpipe/swrast/swiftshader/
    // vmwgfx/svga): backdrop capture composites BLACK and the
    // Kawase chain hangs KWin's main thread (gen644 QEMU:
    // Dock plate opaque black, heartbeat fresh so the shell's
    // clear Canvas backdrop stood down, kwin main-thread-hang
    // warnings; Pratik VMware Dec 22 panels dead/black).
    // Stand down entirely on these renderers -- no composite,
    // no heartbeat, no repaint expansion -- so the in-scene
    // Canvas clear+blur backdrop paints instead. Real GPUs
    // keep the compositor lens.
    bool m_vmRenderer = false;

    std::vector<std::unique_ptr<Target>> m_targetPool;
    quint64 m_poolClock = 0;

    GlassOverrides m_overrides;    // config: a11y + low-power state
    float m_tintScale = 1.0f;      // Clear/Tinted strength multiplier
    // Shell-synced appearance; shipped default is dark, so the
    // pre-sync value is dark too (loadConfig keeps it dark when
    // kwinrc has no DarkAppearance key yet).
    bool m_darkAppearance = true;
    float m_lightAngleRad = -2.356f; // global top-left light
    float m_cornerRadiusPx = 0.0f;   // 0 = per-kind default
    int m_maxDisplaced = 3;          // perf budget (study)
    int m_maxCapturePixels = 2000000; // perf cap: above -> Tier A
    bool m_flipBackdropY = true;
    bool m_debugSolid = false; // config DebugSolid: magenta composite (VM diag)     // VM-VERIFY: blit orientation
    int m_displacedThisFrame = 0;
    int m_exemptDisplacedThisFrame = 0; // batch19 ceiling
    // Per-pill rects published by shell (window-local logical px),
    // cached PER KIND. The old single-slot cache thrashed whenever
    // two glass surfaces rendered in one frame (Dock + CC is the
    // normal state): each draw missed the cache and re-read +
    // JSON-parsed its rect file on the compositor thread, every
    // frame. Cache key per kind: mtime + geometry (fit filter).
    struct RectCache {
        std::vector<QRectF> rects; // fit-filtered for `geo`
        std::vector<float> radii;
        // Raw published set (validated, unfiltered): a resize
        // re-filters from here instead of re-reading the file --
        // the old (mtime, geometry) key re-parsed JSON on every
        // Search height-spring frame.
        std::vector<QRectF> rawRects;
        std::vector<float> rawRadii;
        quint64 frameSerial = ~quint64(0); // last stat frame
        QDateTime mtime;
        qint64 size = -1; // mtime alone has ms granularity: two
                          // publishes inside one ms (entrance
                          // settle) looked identical and the
                          // stale set kept bending
        QSizeF geo;      // fit filter depends on surface size
        bool loaded = false; // file state known (even if empty)
    };
    RectCache m_rectCaches[int(SurfaceKind::Count)];
    // Shell-published file paths, built once: marker/rect refresh
    // runs per frame on the compositor thread and used to rebuild
    // QStandardPaths + concatenated QStrings on every call.
    mutable QString m_glassConfigDir; // .../GlassOS, lazy
    mutable QString m_rectPaths[int(SurfaceKind::Count)];
    QString glassConfigDir() const;
    // geoSize = surface size: rects that do not fit inside it are
    // another surface's stale set and are dropped, never bent.
    const RectCache &refreshPillRects(SurfaceKind kind,
                                      const QSizeF &geoSize);
    // Which top-right overlay is open, published by the shell
    // (glass-active-overlay.txt): CC/widgets/NC/accessibility/
    // banners share geometry, so identity comes from the marker,
    // mtime-cached like the rects. Mutable: kindForWindow is const.
    mutable QString m_activeOverlay;
    mutable SurfaceKind m_activeOverlayKind = SurfaceKind::GenericWindow;
    mutable QDateTime m_activeOverlayMtime;
    mutable qint64 m_activeOverlaySize = -1;
    mutable quint64 m_activeOverlayFrame = ~quint64(0);
    SurfaceKind activeOverlayKind() const;
    // Same identity problem, centred family: Search (656 wide) and
    // Launcher (896x648) both match the large-centred heuristic, so
    // the Launcher used to classify as Search and load Search's
    // rect file -- its own plate/capsule rects never applied. The
    // shell claims glass-active-centre.txt for search/launcher; a
    // separate file so a banner (top-right family, independent)
    // cannot steal centre identity while Search is open.
    mutable QString m_activeCentre;
    mutable SurfaceKind m_activeCentreKind = SurfaceKind::GenericWindow;
    mutable QDateTime m_activeCentreMtime;
    mutable qint64 m_activeCentreSize = -1;
    mutable quint64 m_activeCentreFrame = ~quint64(0);
    // Frame counter (prePaintScreen): marker/rect stats are
    // once-per-frame at most -- kindForWindow + refresh ran a
    // QFileInfo stat per surface per frame for files that change
    // on overlay open/close, not per frame.
    quint64 m_frameSerial = 0;
    SurfaceKind activeCentreKind() const;
    bool m_loggedRender = false;   // one-shot diagnostics (VM evidence)
    bool m_loggedCoverageFail = false;
    // Bail logs keyed on !m_loggedRender repeated every frame
    // until the first successful render -- a persistently
    // failing FBO/blit spammed the journal at frame rate.
    bool m_loggedBail = false;

    // Diag counters (0.1.0-10): prove in the next VM boot exactly
    // which paint stages the scene routes through this effect.
    // Read via debug() (org.kde.KWin /Effects debug glass "") and the
    // one-shot qCInfo lines at each stage's first call.
    quint64 m_prePaintScreenCount = 0;
    quint64 m_prePaintWindowTrackedCount = 0;
    quint64 m_paintWindowCount = 0;
    quint64 m_paintWindowTrackedCount = 0;
    quint64 m_drawWindowCount = 0;
    quint64 m_drawWindowTrackedCount = 0;
    quint64 m_renderCount = 0;
    // Sized from the enum: the old fixed [10] was out-of-bounds
    // for Notifications/Accessibility/Banners (kinds 10-12) --
    // every NC/accessibility/banner render wrote past the array.
    quint64 m_renderByKind[int(SurfaceKind::Count)] = {};
    quint64 m_bailByKind[int(SurfaceKind::Count)] = {};
    // Per-surface heartbeat throttle
    // (glass-effect-<stem>-active.txt): shell stands its
    // in-scene GlassBackdrop down per surface while the file
    // is fresh, so blur/refraction never double. Written only
    // on an actual composite of that kind, at most every 5 s.
    qint64 m_lastHeartbeatMs[int(SurfaceKind::Count)] = {};
};

} // namespace Glass
