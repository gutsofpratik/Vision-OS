// Vision KWin effect — implementation. Original code, GPL-3.0-or-later.
//
// Written against the public headers KWin 6.8.4 installs; every API used
// below was read from those headers (paths cited). No KWin blur-effect
// source was consulted or copied — the pipeline is ours, the primitives
// (ShaderManager, GLFramebuffer blit, GLVertexBuffer) are the public API.
//
// Public-API limits found while implementing (header evidence):
//  * Backdrop capture IS public: GLFramebuffer::blitFromRenderTarget(
//    RenderTarget, RenderViewport, Rect, Rect) — opengl/glframebuffer.h.
//    In paintWindow the renderTarget holds everything painted below this
//    window, so blitting before chaining to the window's own paint gives
//    a true backdrop. No private scene access needed.
//  * Layer-shell namespace/scope is NOT public: effect/effectwindow.h has
//    windowClass()/windowRole()/tag() but no namespace accessor, and
//    LayerShellV1Window (layershellv1window.h) is not KWIN_EXPORT and has
//    no namespace getter either. glass-shell's "glass-<surface>" scope is
//    therefore invisible here; kindForWindow matches class/role/tag and
//    falls back to geometry/type heuristics for the "glass-shell" class.
//    A private Glass protocol (kind/radius/light) remains the real fix.
//  * Scene registration IS reachable: EffectWindow::windowItem() is
//    public in 6.8.4. 0.1.0-9 registered a BackgroundEffectItem but
//    paintWindow was still never called for the Dock in the VM.
//    Root-cause study (Dec 18 2026) disassembled the installed
//    libkwin.so.6.8.4 call graph; findings, in paint order:
//      - EffectsHandler::startPaint builds the active chain from
//        isActive() alone for C++ effects (the isScreenLocked filter
//        only applies to QuickSceneEffect). We were in the chain.
//      - WorkspaceScene::paintSimpleScreen DOES call paintWindow per
//        window — but only windows in the stacking order whose
//        device region for that frame is non-empty (damage-driven).
//      - ItemView::paint (hardware-layer / direct-scanout views)
//        renders the item tree via ItemRenderer and NEVER calls
//        Effect::paintWindow/drawWindow. A surface promoted to a
//        layer bypasses every effect. layerCandidates() first asks
//        effects->blocksDirectScanout(), which iterates the CURRENT
//        effects (filled by startPaint) — so an effect that is
//        inactive at layer-assignment time, or not yet tracked,
//        does not block promotion.
//      - BackgroundEffectItem::updateGeometry() intersects the
//        effect bounds with windowContainer()->rect() — WINDOW-LOCAL
//        coordinates. 0.1.0-9 passed global frameGeometry, so for
//        the Dock (y offset from origin) the intersection was empty:
//        item geometry 0x0, no repaint expansion, nothing marking
//        the surface as needing backdrop repaints. The menubar at
//        (0,0) was the only surface whose bounds survived.
//      - BackgroundEffectItem's ctor calls addEffect() on ITSELF,
//        not on the WindowItem. Blur-class effects additionally hold
//        an ItemEffect on the WindowItem so hasEffects() is true for
//        the window itself in layer/damage candidacy checks.
//    Fixes in 0.1.0-10: window-local bounds (refreshed per frame),
//    ItemEffect on the WindowItem, blocksDirectScanout()==true,
//    rendering moved paintWindow -> drawWindow (the final-draw hook
//    blur uses; paintWindow is the transform stage), addRepaintFull
//    on track/reconfigure so a static Dock gets a frame, repaint
//    expansion even before shaders compile, and per-stage diag
//    counters + one-shot logs to prove the route in the next boot.
//    UNPROVEN until that boot: which of the bypasses above was the
//    one that bit in the VM (counters will tell: prePaintScreen>0
//    with paintWindowTracked==0 means layer/damage bypass;
//    prePaintScreen==0 means the scene never painted through us).
//
// VM-VERIFY items (compiled, not yet run in a live session):
//  * blit orientation (config FlipBackdropY, default true).
//  * ScreenPrePaintData::paint is treated as a logical-coordinate region.
//  * RenderViewport::projectionMatrix maps global logical coords to clip.
#include "glasseffect.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QMatrix4x4>
#include <QVector2D>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cmath>

#include <core/output.h>
#include <core/rect.h>
#include <core/region.h>
#include <core/rendertarget.h>
#include <core/renderviewport.h>
#include <effect/effecthandler.h>
#include <effect/effectwindow.h>
#include <effect/globals.h>
#include <opengl/glframebuffer.h>
#include <opengl/glshader.h>
#include <opengl/glshadermanager.h>
#include <opengl/gltexture.h>
#include <opengl/glvertexbuffer.h>
#include <scene/backgroundeffectitem.h>
#include <scene/item.h>
#include <scene/windowitem.h>

#include <epoxy/gl.h>

namespace Glass {

using KWin::effects; // global EffectsHandler* (effect/effecthandler.h:1118)

namespace {

Q_LOGGING_CATEGORY(lcGlass, "glass.effect")

// Shader sources live in Qt resources (shaders.qrc) so the plugin is
// self-contained; identical files are also installed to the data dir for
// inspection. Strip the #version line: KWin's GLShader preprocessor
// prepends its own (#version 140 / 300 es + precision, per libkwin
// strings), and a second #version would fail compilation.
QByteArray shaderSource(const QString &name)
{
    QFile file(QStringLiteral(":/glass/shaders/") + name);
    if (!file.open(QIODevice::ReadOnly)) {
        qCWarning(lcGlass) << "missing shader resource" << name;
        return {};
    }
    QByteArray src = file.readAll();
    const int nl = src.indexOf('\n');
    // #version may not be on line 1 (license comments precede it), so
    // remove the first line that starts with it, wherever it is.
    const QList<QByteArray> lines = src.split('\n');
    QByteArray out;
    bool stripped = false;
    for (const QByteArray &line : lines) {
        if (!stripped && line.trimmed().startsWith("#version")) {
            stripped = true;
            continue;
        }
        out += line;
        out += '\n';
    }
    (void)nl;
    return out;
}

float cornerRadiusFor(SurfaceKind kind)
{
    switch (kind) {
    case SurfaceKind::Dock:
        return 28.0f; // Theme.radiusDock
    case SurfaceKind::ToolbarCapsule:
        return 14.0f;
    case SurfaceKind::Menu:
        return 14.0f;
    case SurfaceKind::Search:
    case SurfaceKind::Launcher:
    case SurfaceKind::Accessibility:
        return 28.0f; // Theme.radius panel plate
    case SurfaceKind::Widgets:
    case SurfaceKind::Notifications:
    case SurfaceKind::Banners:
        return 22.0f; // floating card corner (mac NC/widget card)
    case SurfaceKind::ControlCentre:
        return 26.0f; // Theme.radiusControlCard (panel-less pills)
    case SurfaceKind::Stage:
        return 24.0f; // shell Theme.windowRadius (strip radius)
    case SurfaceKind::MenuBar:
        return 14.0f; // Theme.radiusMenu dropdown
    case SurfaceKind::LockCapsule:
        return 24.0f;
    case SurfaceKind::GenericWindow:
    case SurfaceKind::Count: // sentinel, never a real surface
        return 22.0f; // window corner class (Theme.windowRadius 24)
    }
    return 22.0f;
}

} // namespace

bool GlassEffect::Target::ensure(const QSize &wanted)
{
    if (wanted.isEmpty()) {
        return false;
    }
    if (texture && fbo && fbo->valid() && size == wanted) {
        return true;
    }
    auto tex = KWin::GLTexture::allocate(GL_RGBA8, wanted);
    if (!tex || tex->isNull()) {
        // Forget the old size: acquireTarget picks an exact-size
        // slot first, so a dead slot (context reset) keeping its
        // size was retried -- and failed -- on every frame
        // before the fallback loop ran. Size-less, it is just
        // an LRU reallocation candidate like any other.
        size = QSize();
        return false;
    }
    tex->setFilter(GL_LINEAR);
    tex->setWrapMode(GL_CLAMP_TO_EDGE);
    auto fb = std::make_unique<KWin::GLFramebuffer>(tex.get());
    if (!fb->valid()) {
        size = QSize();
        return false;
    }
    texture = std::move(tex);
    fbo = std::move(fb);
    size = wanted;
    return true;
}

GlassEffect::Target *GlassEffect::acquireTarget(const QSize &size)
{
    ++m_poolClock;
    Target *reuse = nullptr;
    for (auto &slot : m_targetPool) {
        if (slot->inUse)
            continue;
        if (slot->size == size) {
            reuse = slot.get();
            break;
        }
        // Remember the least-recently-used free slot as the
        // reallocation candidate if no exact size exists.
        if (!reuse || slot->lastUsed < reuse->lastUsed)
            reuse = slot.get();
    }
    if (!reuse || (reuse->size != size && m_targetPool.size() < 24)) {
        // Grow before reallocating a live size away: steady state
        // is a handful of sizes (Dock, CC, dropdown, levels), so
        // the pool settles and ensure() never reallocates again.
        if (m_targetPool.size() >= 24 && !reuse)
            return nullptr; // everything in use: caller degrades
        if (m_targetPool.size() < 24) {
            m_targetPool.push_back(std::make_unique<Target>());
            reuse = m_targetPool.back().get();
        }
    }
    if (!reuse->ensure(size)) {
        // The exact-size slot's FBO died (context reset): try the
        // remaining free slots before degrading the whole surface
        // to no backdrop for the frame.
        reuse = nullptr;
        for (auto &slot : m_targetPool) {
            if (!slot->inUse && slot->ensure(size)) {
                reuse = slot.get();
                break;
            }
        }
        if (!reuse)
            return nullptr;
    }
    reuse->inUse = true;
    reuse->lastUsed = m_poolClock;
    return reuse;
}

void GlassEffect::releaseTargets()
{
    for (auto &slot : m_targetPool)
        slot->inUse = false;
    trimTargetPool();
}

void GlassEffect::trimTargetPool()
{
    // Distinct sizes accumulate: Search height springs mint a new
    // capture size per frame, and the pool retained up to 24 of
    // them -- at the 2Mpx capture cap that is ~192MB of VRAM held
    // for sizes that may never recur. Keep the working set (a
    // handful of live sizes, ~16Mpx total) and evict LRU free
    // slots past it. In-use targets are never evicted; Target
    // objects are heap-stable, so erasing a free slot cannot
    // invalidate pointers a render is holding.
    const qint64 budgetPx = 16'000'000;
    auto totalPx = [this] {
        qint64 total = 0;
        for (const auto &slot : m_targetPool)
            total += qint64(slot->size.width()) * slot->size.height();
        return total;
    };
    while (totalPx() > budgetPx) {
        auto lru = m_targetPool.end();
        for (auto it = m_targetPool.begin(); it != m_targetPool.end();
             ++it) {
            if (!(*it)->inUse
                && (lru == m_targetPool.end()
                    || (*it)->lastUsed < (*lru)->lastUsed))
                lru = it;
        }
        if (lru == m_targetPool.end())
            break; // everything in use: next release trims
        m_targetPool.erase(lru);
    }
}

GlassEffect::GlassEffect()
{
    loadConfig();
    if (!effects) {
        return;
    }
    connect(effects, &KWin::EffectsHandler::windowAdded, this,
            &GlassEffect::trackWindow);
    connect(effects, &KWin::EffectsHandler::windowClosed, this,
            [this](KWin::EffectWindow *w) { m_surfaces.remove(w); });
    connect(effects, &KWin::EffectsHandler::windowDeleted, this,
            [this](KWin::EffectWindow *w) { m_surfaces.remove(w); });
    qCInfo(lcGlass) << "effect constructed; stackingOrder="
                    << effects->stackingOrder().size()
                    << "openGL=" << effects->isOpenGLCompositing()
                    << "screenLocked=" << effects->isScreenLocked();
    for (KWin::EffectWindow *w : effects->stackingOrder()) {
        trackWindow(w);
    }
    // Best-effort early compile; if no GL context is current yet this
    // fails soft and ensureShaders() retries on the first paint. It must
    // not latch m_shadersFailed here — that is reserved for real shader
    // compile errors observed with a context.
    if (effects->isOpenGLCompositing()) {
        ensureShaders();
    }
}

GlassEffect::~GlassEffect() = default;

bool GlassEffect::isActive() const
{
    // Active while a glass surface exists and shaders have not latched a
    // compile failure. Do NOT also require m_shadersLoaded: KWin excludes
    // inactive effects from the paint chain (effect.h isActive docs), and
    // paintWindow is where ensureShaders() lazily compiles with a current
    // GL context — requiring loaded shaders here is a chicken-and-egg
    // that can keep the effect dead forever if the constructor ran
    // without a context. A latched failure still goes fully inactive.
    if (m_shadersFailed)
        return false;
    // Non-OpenGL compositing (QPainter/software fallback, a
    // realistic QEMU boot state): drawWindow can never render
    // glass, yet the effect stayed active forever because
    // ensureShaders() returned before the renderer check, so
    // m_vmRenderer never latched -- repaint expansion,
    // translucent marking and the scanout block stayed live
    // amplifying every frame on a CPU compositor (idle spin,
    // Pratik Dec 23). No OpenGL = no glass = inactive. This
    // does not reintroduce the chicken-and-egg above: without
    // OpenGL compositing there is no lazy-compile frame.
    if (!effects || !effects->isOpenGLCompositing())
        return false;
    // VM/software renderer (Dec 23, KWin 125% CPU idle in
    // QEMU): stand-down was incomplete -- drawWindow gated
    // on m_vmRenderer, but the effect stayed ACTIVE with a
    // BackgroundEffectItem repaint-expansion registration
    // per surface, so the compositor kept repainting the
    // backdrop under Dock/menubar every frame on llvmpipe.
    // Inactive effect = no paint chain, no scanout block,
    // no expansion. Shell veil/Canvas is the VM glass.
    if (m_vmRenderer)
        return false;
    // Wallpaper/lock fullscreen surfaces are tracked but never
    // glass-treated; counting them kept the effect (and its
    // direct-scanout block) active before any real glass
    // surface existed. Any non-fullscreen surface counts --
    // including the transparent menubar strip, so the chain is
    // warm when a dropdown expands it.
    for (auto it = m_surfaces.cbegin(); it != m_surfaces.cend(); ++it) {
        if (!isFullscreenShellSurface(it.key()))
            return true;
    }
    return false;
}

bool GlassEffect::blocksDirectScanout() const
{
    // Explicit, not just the base-class default: while this effect is
    // in the current-effects list, no surface may be promoted to a
    // hardware layer / direct scanout, because ItemView::paint
    // bypasses the effect chain entirely (see header study). The
    // handler only consults effects that startPaint put in the
    // current list, so this costs nothing when we are inactive.
    // Say so explicitly anyway: a latched shader failure or a
    // wallpaper-only surface set must never block scanout.
    return isActive();
}

void GlassEffect::loadConfig()
{
    const KConfigGroup cfg =
        KSharedConfig::openConfig(QStringLiteral("kwinrc"))
            ->group(QStringLiteral("Effect-glass"));
    m_overrides.reduceTransparency =
        cfg.readEntry("ReduceTransparency", false);
    m_overrides.increaseContrast = cfg.readEntry("IncreaseContrast", false);
    m_overrides.lowPower = cfg.readEntry("LowPower", false);
    // User-editable config: sanitise before anything reaches a
    // uniform (NaN angle blanks the arc, negative radius inverts
    // the SDF) -- glassparams owns the rules, logic-tested there.
    m_tintScale = clampTintScale(cfg.readEntry("TintScale", 1.0));
    // Shipped default appearance is dark, and the shell syncs
    // DarkAppearance on startup -- but until that first sync a
    // fresh kwinrc has no DarkAppearance key, and the old
    // fallback (legacy DarkTint, which the profile now ships
    // OFF for Clear) rendered light-mode veil/specular on the
    // dark desktop. No key = shipped dark default; the shell's
    // first sync writes the real value either way. Legacy
    // DarkTint is ignored entirely now: OR-ing it forced dark
    // veil/solid in light mode on old profiles.
    m_darkAppearance = cfg.hasKey("DarkAppearance")
        ? cfg.readEntry("DarkAppearance", true)
        : true;
    m_lightAngleRad = lightAngleRadFor(cfg.readEntry("LightAngleDeg", -135.0));
    m_cornerRadiusPx = clampCornerRadiusPx(cfg.readEntry("CornerRadiusPx", 0.0));
    m_maxDisplaced = std::clamp(cfg.readEntry("MaxDisplacedSurfaces", 3), 0, 8);
    m_flipBackdropY = cfg.readEntry("FlipBackdropY", true);
    m_debugSolid = cfg.readEntry("DebugSolid", false);
    m_maxCapturePixels = std::clamp(
        cfg.readEntry("MaxCapturePixels", 2000000), 100000, 16000000);
}

void GlassEffect::reconfigure(KWin::Effect::ReconfigureFlags flags)
{
    Q_UNUSED(flags)
    loadConfig();
    // A reconfigure is the user's chance to fix a broken setup: allow one
    // shader retry instead of staying latched-off forever.
    if (m_shadersFailed) {
        m_shadersFailed = false;
    }
    if (effects) {
        effects->addRepaintFull();
    }
}

QString GlassEffect::debug(const QString &parameter) const
{
    Q_UNUSED(parameter)
    return QStringLiteral(
               "glass: shaders=%1 failed=%2 surfaces=%3 active=%4 "
               "prePaintScreen=%5 prePaintWindowTracked=%6 "
               "paintWindow=%7 paintWindowTracked=%8 drawWindow=%9 "
               "drawWindowTracked=%10 renders=%11")
        .arg(m_shadersLoaded)
        .arg(m_shadersFailed)
        .arg(m_surfaces.size())
        .arg(isActive())
        .arg(m_prePaintScreenCount)
        .arg(m_prePaintWindowTrackedCount)
        .arg(m_paintWindowCount)
        .arg(m_paintWindowTrackedCount)
        .arg(m_drawWindowCount)
        .arg(m_drawWindowTrackedCount)
        .arg(m_renderCount)
        + QStringLiteral(" renderByKind[dock=%1 capsule=%2 menu=%3 "
                         "search=%4 cc=%5 lock=%6 generic=%7 menubar=%8 "
                         "launcher=%9 widgets=%10 nc=%11 a11y=%12 "
                         "banners=%13 stage=%14] bailByKind[dock=%15 "
                         "capsule=%16 menu=%17 search=%18 cc=%19 "
                         "lock=%20 generic=%21 menubar=%22 launcher=%23 "
                         "widgets=%24 nc=%25 a11y=%26 banners=%27 "
                         "stage=%28]")
              .arg(m_renderByKind[int(SurfaceKind::Dock)])
              .arg(m_renderByKind[int(SurfaceKind::ToolbarCapsule)])
              .arg(m_renderByKind[int(SurfaceKind::Menu)])
              .arg(m_renderByKind[int(SurfaceKind::Search)])
              .arg(m_renderByKind[int(SurfaceKind::ControlCentre)])
              .arg(m_renderByKind[int(SurfaceKind::LockCapsule)])
              .arg(m_renderByKind[int(SurfaceKind::GenericWindow)])
              .arg(m_renderByKind[int(SurfaceKind::MenuBar)])
              .arg(m_renderByKind[int(SurfaceKind::Launcher)])
              .arg(m_renderByKind[int(SurfaceKind::Widgets)])
              .arg(m_renderByKind[int(SurfaceKind::Notifications)])
              .arg(m_renderByKind[int(SurfaceKind::Accessibility)])
              .arg(m_renderByKind[int(SurfaceKind::Banners)])
              .arg(m_renderByKind[int(SurfaceKind::Stage)])
              .arg(m_bailByKind[int(SurfaceKind::Dock)])
              .arg(m_bailByKind[int(SurfaceKind::ToolbarCapsule)])
              .arg(m_bailByKind[int(SurfaceKind::Menu)])
              .arg(m_bailByKind[int(SurfaceKind::Search)])
              .arg(m_bailByKind[int(SurfaceKind::ControlCentre)])
              .arg(m_bailByKind[int(SurfaceKind::LockCapsule)])
              .arg(m_bailByKind[int(SurfaceKind::GenericWindow)])
              .arg(m_bailByKind[int(SurfaceKind::MenuBar)])
              .arg(m_bailByKind[int(SurfaceKind::Launcher)])
              .arg(m_bailByKind[int(SurfaceKind::Widgets)])
              .arg(m_bailByKind[int(SurfaceKind::Notifications)])
              .arg(m_bailByKind[int(SurfaceKind::Accessibility)])
              .arg(m_bailByKind[int(SurfaceKind::Banners)])
              .arg(m_bailByKind[int(SurfaceKind::Stage)]);
}

bool GlassEffect::isGlassWindow(KWin::EffectWindow *window) const
{
    if (!window || window->isDeleted() || window->isDesktop()
        || window->isLockScreen()) {
        // Never glass-treat a lock screen: KWin's locker is not ours
        // (glass-shell owns locking via PAM), and compositing over it
        // could obscure the unlock prompt. Dec 18 2026: the black
        // locker in VM tests was kscreenlocker_greet failing on the
        // missing org.kde.plasma.private.sessions module (no
        // plasma-workspace in the ISO), not this effect -- but the
        // guard is correct regardless.
        return false;
    }
    const QString cls = window->windowClass();
    const QString role = window->windowRole();
    const QString tag = window->tag();
    // Per-surface identity if/when the shell exposes it via class/role.
    if (cls.startsWith(QStringLiteral("glass-"))
        || role.startsWith(QStringLiteral("glass-"))
        || tag.startsWith(QStringLiteral("glass-"))) {
        return true;
    }
    // Today's glass-shell: one appId for all layer surfaces.
    return cls == QStringLiteral("glass-shell")
        || cls.contains(QStringLiteral("glass-shell"));
}

SurfaceKind GlassEffect::kindForWindow(KWin::EffectWindow *window) const
{
    const QString ids[3] = {window->windowClass(), window->windowRole(),
                            window->tag()};
    for (const QString &id : ids) {
        // Per-frame path: the shared "glass-shell" class is the
        // common case and never matches a role -- skip its
        // toStdString allocation (x3 ids x every glass surface).
        if (!id.startsWith(QStringLiteral("glass-"))
            || id == QStringLiteral("glass-shell")) {
            continue;
        }
        const SurfaceKind kind = surfaceKindForRole(id.toStdString());
        if (kind != SurfaceKind::GenericWindow) {
            return kind;
        }
    }
    // Heuristics for the shared "glass-shell" class (namespace invisible,
    // see header note). Order matters: dock/menu types first, then the
    // thin full-width menubar strip, then large centred overlays.
    if (window->isDock()) {
        return SurfaceKind::Dock;
    }
    if (window->isMenu()) {
        return SurfaceKind::Menu;
    }
    const KWin::RectF geo = window->frameGeometry();
    const KWin::RectF out = window->screen()
        ? window->screen()->geometryF() : KWin::RectF();
    // Geometry predicates are pure glassparams (logic-tested,
    // incl. lower-output anchors): the side-Dock check once
    // used an absolute y > 40, so a top-right panel on a lower
    // output classified as Dock before the overlay check ran.
    const GeoRect g{geo.x(), geo.y(), geo.width(), geo.height()};
    const GeoRect o{out.x(), out.y(), out.width(), out.height()};
    if (isMenuBarGeometry(g, o)) {
        return SurfaceKind::MenuBar;
    }
    // Dedicated Stage strip surface (84 wide, left edge): the
    // width band is below the side-Dock minimum, so this order
    // cannot steal a Dock; the fullscreen wallpaper the strip
    // lives in today never matches (glassparams isStageGeometry).
    if (isStageGeometry(g, o)) {
        return SurfaceKind::Stage;
    }
    if (isDockGeometry(g, o)) {
        return SurfaceKind::Dock;
    }
    // Top-right overlays: CC (356w), widgets, NC (392w),
    // accessibility and banners (384w) are all right-anchored
    // at the output's top edge with near-identical widths --
    // geometry cannot tell them apart, so each used to fall
    // through to Search/Generic and refract at the window edge
    // with the wrong rect file. The shell publishes which one
    // is open (publishGlassRects claims
    // glass-active-overlay.txt); trust it only for this
    // geometry.
    if (isTopRightOverlayGeometry(g, o)) {
        const SurfaceKind overlay = activeOverlayKind();
        if (overlay != SurfaceKind::GenericWindow) {
            return overlay;
        }
    }
    if (geo.width() >= 480.0 && geo.height() >= 280.0) {
        // Search (656 wide, height follows results) and Launcher
        // (896x648) share this geometry; identity comes from the
        // centre marker, Search is only the no-marker fallback.
        const SurfaceKind centre = activeCentreKind();
        return centre != SurfaceKind::GenericWindow
            ? centre : SurfaceKind::Search;
    }
    return SurfaceKind::GenericWindow;
}

QString GlassEffect::glassConfigDir() const
{
    if (m_glassConfigDir.isEmpty()) {
        m_glassConfigDir = QStandardPaths::writableLocation(
            QStandardPaths::ConfigLocation)
            + QStringLiteral("/GlassOS");
    }
    return m_glassConfigDir;
}

namespace {
// Marker file -> kind, mtime-cached by the caller members. The
// whitelist parse itself is pure (glassparams) and logic-tested.
template <typename Parse>
SurfaceKind markerKind(const QString &path, QString &cached,
                       SurfaceKind &cachedKind,
                       QDateTime &cachedMtime, qint64 &cachedSize,
                       quint64 frameSerial, quint64 &cachedFrame,
                       Parse parse)
{
    // Once-per-frame stat at most: kindForWindow runs per surface
    // per frame, and the marker only changes on overlay open/
    // close. A publish mid-frame is seen next frame -- the same
    // frame the shell's own repaint lands anyway.
    if (cachedFrame == frameSerial)
        return cachedKind;
    cachedFrame = frameSerial;
    const QFileInfo info(path);
    if (!info.exists()) {
        cached.clear();
        cachedKind = SurfaceKind::GenericWindow;
        cachedMtime = QDateTime();
        cachedSize = -1;
        return SurfaceKind::GenericWindow;
    }
    // mtime has ms granularity; a CC->widgets switch inside one
    // ms kept the old identity. Marker names differ in length,
    // so size in the key catches the fast switch.
    if (info.lastModified() != cachedMtime
        || info.size() != cachedSize) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            // Transient open failure: keep the old identity and do
            // NOT commit the cache key, or the marker is never
            // re-read until the file changes again (a CC open
            // would keep the previous overlay's kind indefinitely).
            return cachedKind;
        }
        cachedMtime = info.lastModified();
        cachedSize = info.size();
        // Bounded read: the marker is a short kind name; a
        // foreign/corrupt file in the config dir must not make
        // the compositor slurp unbounded bytes per change.
        cached = QString::fromUtf8(f.read(256)).trimmed();
        // Parse once per file change: kindForWindow runs per
        // surface per frame and used to toStdString() the cached
        // marker (a heap alloc) on every call.
        cachedKind = parse(cached.toStdString());
    }
    return cachedKind;
}
} // namespace

SurfaceKind GlassEffect::activeOverlayKind() const
{
    return markerKind(glassConfigDir()
                          + QStringLiteral("/glass-active-overlay.txt"),
                      m_activeOverlay, m_activeOverlayKind, m_activeOverlayMtime,
                      m_activeOverlaySize, m_frameSerial,
                      m_activeOverlayFrame, overlayKindForMarker);
}

SurfaceKind GlassEffect::activeCentreKind() const
{
    return markerKind(glassConfigDir()
                          + QStringLiteral("/glass-active-centre.txt"),
                      m_activeCentre, m_activeCentreKind, m_activeCentreMtime,
                      m_activeCentreSize, m_frameSerial,
                      m_activeCentreFrame, centreKindForMarker);
}

bool GlassEffect::isFullscreenShellSurface(KWin::EffectWindow *window) const
{
    // The wallpaper (layer Background) and lock screen (layer Overlay)
    // share the "glass-shell" class with the Dock/menubar and cover the
    // whole output. Glass-treating them would composite a displaced
    // copy of everything below over the entire screen (and the lock
    // capsule is a child rect, not the fullscreen window). Until the
    // shell exposes per-surface identity, a glass-shell window covering
    // >=95% of its output is wallpaper/lock, never a glass surface.
    // Search/launcher/control-centre overlays are centred and smaller.
    if (!window || !window->screen()) {
        return false;
    }
    const KWin::RectF geo = window->frameGeometry();
    const KWin::RectF out = window->screen()->geometryF();
    return geo.width() >= out.width() * 0.95
        && geo.height() >= out.height() * 0.95;
}

void GlassEffect::ensureSceneRegistration(KWin::EffectWindow *window,
                                          SurfaceState &state)
{
    if (!m_shadersLoaded && !m_shadersFailed) {
        // Renderer not yet known-good: registering repaint
        // expansion now means a software-GL session pays it
        // until detection. trackWindow's addRepaintFull forces
        // the detection frame (prePaintScreen ensureShaders),
        // and prePaintWindow re-calls this every frame, so
        // registration lands the frame after shaders load.
        return;
    }
    if (m_vmRenderer || m_shadersFailed) {
        // No scene registration at all on VM/software GL:
        // BackgroundEffectItem expansion is the idle
        // repaint loop (see isActive). Drop any made
        // before the renderer was detected.
        state.sceneItem.reset();
        state.windowEffect.reset();
        state.localBounds = KWin::RectF();
        return;
    }
    if (isFullscreenShellSurface(window)) {
        // Wallpaper/lock: never glass, and drop any registration made
        // before its geometry settled to fullscreen.
        state.sceneItem.reset();
        state.windowEffect.reset();
        state.localBounds = KWin::RectF();
        return;
    }
    KWin::WindowItem *item = window->windowItem();
    if (!item) {
        if (!state.loggedNoWindowItem) {
            state.loggedNoWindowItem = true;
            qCWarning(lcGlass)
                << "tracked surface has no WindowItem yet class="
                << window->windowClass()
                << "(registration retried every prePaintWindow)";
        }
        return;
    }
    if (!state.windowEffect) {
        // Mark the WindowItem itself effect-bearing. BackgroundEffect
        // Item only addEffect()s itself; without this the window can
        // still look like a plain layer/direct-scanout candidate.
        state.windowEffect = std::make_shared<KWin::ItemEffect>(item);
    }
    if (!state.sceneItem) {
        state.sceneItem =
            std::make_shared<KWin::BackgroundEffectItem>(item);
        state.localBounds = KWin::RectF(); // force bounds set below
        state.lastMargin = -1.0f; // force margin set below
        state.lastMarginKind = SurfaceKind::Count;
    }
    // Repaint-expansion margin follows the CURRENT kind and
    // slider: it used to be set once at creation, when geometry
    // may not have settled and the cached kind was still
    // GenericWindow -- and a Clear<->Tinted drag changes blur,
    // hence margin, with no re-registration at all.
    const int overridesBits = (m_overrides.reduceTransparency ? 1 : 0)
        | (m_overrides.increaseContrast ? 2 : 0)
        | (m_overrides.lowPower ? 4 : 0);
    if (state.kind != state.lastMarginKind
        || m_tintScale != state.lastMarginTint
        || overridesBits != state.lastMarginOverrides) {
        state.lastMarginKind = state.kind;
        state.lastMarginTint = m_tintScale;
        state.lastMarginOverrides = overridesBits;
        const float margin = marginFor(applyTintScale(
            applyOverrides(presetFor(state.kind), m_overrides),
            m_tintScale, m_overrides));
        if (margin != state.lastMargin) {
            state.lastMargin = margin;
            state.sceneItem->setPixelsToExpandRepaintsBelowOpaqueRegions(
                uint32_t(margin));
        }
    }
    // WINDOW-LOCAL bounds. updateGeometry() intersects these with
    // windowContainer()->rect() == (0,0,w,h); global frameGeometry
    // here was the 0.1.0-9 bug that emptied the Dock's item.
    const KWin::RectF geo = window->frameGeometry();
    const KWin::RectF local(0.0, 0.0, geo.width(), geo.height());
    if (local != state.localBounds) {
        state.localBounds = local;
        state.sceneItem->setEffectBoundingRect(local);
        // One-shot: bounds change every spring frame (Search
        // height follows results), and logging each change put
        // journal IO on the compositor thread at frame rate.
        if (!state.loggedRegistration) {
            state.loggedRegistration = true;
            qCInfo(lcGlass) << "scene registration class="
                            << window->windowClass()
                            << "localBounds=" << local.width() << local.height()
                            << "globalGeo=" << geo.x() << geo.y()
                            << "windowItemHasEffects=" << item->hasEffects()
                            << "sceneItemSize=" << state.sceneItem->size().width()
                            << state.sceneItem->size().height();
        }
    }
}

void GlassEffect::trackWindow(KWin::EffectWindow *window)
{
    if (!isGlassWindow(window) || m_surfaces.contains(window)) {
        return; // duplicate track would destroy the scene registration
    }
    SurfaceState state;
    state.kind = kindForWindow(window);
    m_surfaces.insert(window, std::move(state));
    ensureSceneRegistration(window, m_surfaces[window]);
    const KWin::RectF geo = window->frameGeometry();
    qCInfo(lcGlass) << "tracking glass surface class=" << window->windowClass()
                    << "role=" << window->windowRole()
                    << "tag=" << window->tag()
                    << "geo=" << geo.x() << geo.y() << geo.width() << geo.height()
                    << "dock=" << window->isDock()
                    << "desktop=" << window->isDesktop()
                    << "fullscreenShell=" << isFullscreenShellSurface(window)
                    << "kind=" << int(m_surfaces[window].kind);
    // A static surface may never damage again on its own; without a
    // forced repaint the scene has no reason to route a frame (and
    // therefore paintWindow/drawWindow) through this effect at all.
    if (effects) {
        effects->addRepaintFull();
    }
}

bool GlassEffect::ensureShaders()
{
    if (m_shadersLoaded) {
        return true;
    }
    if (m_shadersFailed) {
        return false;
    }
    if (!effects || !KWin::ShaderManager::instance()) {
        return false; // no context yet; retry next paint, don't latch
    }
    if (!effects->isOpenGLCompositing()) {
        // Software/QPainter compositing: glass can never
        // render. Latch the stand-down and drop scene
        // registrations made at track time so expansion /
        // translucent marking do not linger (isActive also
        // gates on this, belt and braces).
        m_vmRenderer = true;
        m_overrides.lowPower = true;
        m_shadersLoaded = true; // detected; isActive gates on m_vmRenderer
        for (auto &state : m_surfaces) {
            state.sceneItem.reset();
            state.windowEffect.reset();
            state.localBounds = KWin::RectF();
        }
        return true;
    }
    // VM/software-GL stand-down (gen644, Pratik Dec 22
    // Control/Search/WiFi dead, transparency broken for the
    // 100th time): on llvmpipe/vmwgfx the backdrop capture
    // composites BLACK (QEMU gen644 Dock plate opaque black
    // while the effect heartbeat was fresh, so the shell's
    // clear Canvas backdrop stood down and the veil sat on
    // black) and the Kawase chain hangs KWin's main thread
    // on every panel open (kwin_wayland_drm main-thread-hang
    // warnings; shell supervisor then kills/restarts the
    // shell = black screen, dead clicks). Tier A blur-only
    // still captured+composited black. So: no composite, no
    // heartbeat, no repaint expansion on these renderers --
    // the in-scene Canvas clear+blur backdrop is the glass
    // in VMs. Real GPUs keep the compositor lens.
    if (const GLubyte *r = glGetString(GL_RENDERER)) {
        const QString renderer = QString::fromLatin1(
            reinterpret_cast<const char *>(r)).toLower();
        if (renderer.contains(QStringLiteral("llvmpipe"))
            || renderer.contains(QStringLiteral("softpipe"))
            || renderer.contains(QStringLiteral("swrast"))
            || renderer.contains(QStringLiteral("swiftshader"))
            || renderer.contains(QStringLiteral("vmwgfx"))
            || renderer.contains(QStringLiteral("svga"))
            || renderer.contains(QStringLiteral("virgl"))
            || renderer.contains(QStringLiteral("lavapipe"))
            || renderer.contains(QStringLiteral("bochs"))
            || renderer.contains(QStringLiteral("qemu"))
            || renderer.contains(QStringLiteral("software"))) {
            m_vmRenderer = true;
            m_overrides.lowPower = true;
            qCInfo(lcGlass) << "VM/software renderer" << renderer
                            << "- glass effect stands down, shell Canvas backdrop paints";
            m_shadersLoaded = true; // detected; isActive gates on m_vmRenderer
            for (auto &state : m_surfaces) {
                state.sceneItem.reset();
                state.windowEffect.reset();
                state.localBounds = KWin::RectF();
            }
            return true;
        }
    }
    const QByteArray vert = shaderSource(QStringLiteral("glass.vert"));
    auto *sm = KWin::ShaderManager::instance();
    auto down = sm->loadShaderFromCode(
        vert, shaderSource(QStringLiteral("kawase_down.frag")));
    auto up = sm->loadShaderFromCode(
        vert, shaderSource(QStringLiteral("kawase_up.frag")));
    auto composite = sm->loadShaderFromCode(
        vert, shaderSource(QStringLiteral("glass_composite.frag")));
    if (!down || !up || !composite) {
        // Compile failure: log once, stay inactive, session keeps stock
        // rendering. Never retry in a hot loop.
        qCWarning(lcGlass) << "shader compilation failed; glass effect "
                              "stays inactive (reconfigure to retry)";
        m_shadersFailed = true;
        return false;
    }
    m_kawaseDown = std::move(down);
    m_kawaseUp = std::move(up);
    m_composite = std::move(composite);
    m_shadersLoaded = true;
    qCInfo(lcGlass) << "shaders compiled; glass pipeline ready";
    return true;
}

void GlassEffect::prePaintScreen(KWin::ScreenPrePaintData &data)
{
    ++m_frameSerial;
    // Renderer detection on the first frame regardless of
    // draw routing: ctor often has no GL context and early
    // frames can bypass drawWindow, leaving expansion live
    // on software GL indefinitely.
    if (!m_shadersLoaded && !m_shadersFailed)
        ensureShaders();
    m_displacedThisFrame = 0;
    m_exemptDisplacedThisFrame = 0;
    ++m_prePaintScreenCount;
    if (m_prePaintScreenCount <= 3) {
        qCInfo(lcGlass) << "prePaintScreen #" << m_prePaintScreenCount
                        << "surfaces=" << m_surfaces.size()
                        << "shaders=" << m_shadersLoaded
                        << "mask=" << data.mask
                        << "paintRegion=" << data.paint.boundingRect().width()
                        << data.paint.boundingRect().height();
    }
    // Expand even before shaders compile: the expanded region is what
    // guarantees drawWindow a non-empty device region in which to
    // lazily compile them. Gating expansion on m_shadersLoaded was a
    // second chicken-and-egg for static surfaces.
    if (!m_surfaces.isEmpty() && !m_vmRenderer) {
        // Repaint expansion: the backdrop under a glass surface must be
        // repainted (and recaptured) whenever a frame happens, or the
        // composite would sample last frame's final pixels — including
        // the glass window itself. This complements the registered
        // BackgroundEffectItem (scene-side repaint expansion); both
        // are kept because the item only expands repaints below
        // opaque regions. Idle frames don't exist, so this costs
        // nothing when nothing on screen changes.
        // VM-VERIFY: data.paint treated as logical-coordinate region.
        for (auto it = m_surfaces.cbegin(); it != m_surfaces.cend(); ++it) {
            KWin::EffectWindow *w = it.key();
            if (w->isDeleted() || w->isMinimized() || !w->isVisible()
                || !w->isOnCurrentDesktop() || w->isLockScreen()
                || isFullscreenShellSurface(w)) {
                continue;
            }
            const SurfaceKind kind = it.value().kind;
            // No glass renders for these, so expanding the repaint
            // only repaints backdrop nobody samples: the closed
            // menubar strip is fully transparent (text on
            // wallpaper), and a rect-defined overlay whose cached
            // rect set is empty is closed (rects publish empty on
            // close) -- its region was being repainted every frame
            // for as long as any other surface animated. First
            // frame (cache not loaded) still expands, safe side.
            if (kind == SurfaceKind::MenuBar
                && w->frameGeometry().height() <= 40.0)
                continue;
            if (rectDefinedKind(kind)) {
                const RectCache &cache =
                    m_rectCaches[int(kind)];
                if (cache.loaded && cache.rects.empty()) {
                    // Wake frame: the shell publishes rects and
                    // repaints in the same breath, but this cache
                    // still holds the closed empty set, so skipping
                    // expansion here starved drawWindow's coverage
                    // gate and the first open frame rendered
                    // veil-only. Damage touching the surface is
                    // the wake signal: re-stat once (frame-stamped
                    // in refreshPillRects) and only skip if the
                    // set is really still empty.
                    const KWin::RectF g = w->frameGeometry();
                    const KWin::Rect geoRect(
                        int(std::floor(g.x())), int(std::floor(g.y())),
                        int(std::ceil(g.width())),
                        int(std::ceil(g.height())));
                    if (!data.paint.intersects(geoRect))
                        continue;
                    if (refreshPillRects(kind, g.size()).rects.empty())
                        continue;
                }
            }
            // Margin inputs only move on kind/slider/config
            // change and ensureSceneRegistration already caches
            // the result per surface; recomputing preset+
            // overrides+tint-scale here rebuilt it per surface
            // per frame. Reuse when the cached inputs match.
            const SurfaceState &state = it.value();
            const int overridesBits =
                (m_overrides.reduceTransparency ? 1 : 0)
                | (m_overrides.increaseContrast ? 2 : 0)
                | (m_overrides.lowPower ? 4 : 0);
            const qreal margin =
                (state.lastMargin >= 0.0f
                 && state.lastMarginKind == kind
                 && state.lastMarginTint == m_tintScale
                 && state.lastMarginOverrides == overridesBits)
                ? qreal(state.lastMargin)
                : marginFor(applyTintScale(
                      applyOverrides(presetFor(kind), m_overrides),
                      m_tintScale, m_overrides));
            const KWin::RectF geo = w->frameGeometry();
            const KWin::Rect expanded(
                int(std::floor(geo.x() - margin)),
                int(std::floor(geo.y() - margin)),
                int(std::ceil(geo.width() + margin * 2.0)),
                int(std::ceil(geo.height() + margin * 2.0)));
            // Only expand when this frame's damage actually touches
            // the surface or its backdrop margin. Unconditional
            // expansion repainted (and recaptured+blurred) every
            // glass surface on every frame anywhere on screen -- a
            // video playing in a window far from the Dock kept the
            // Dock/CC/menubar backdrop pipeline hot at frame rate.
            // Damage under the surface, on the surface itself, or
            // in the sampled margin all intersect `expanded`, so
            // the backdrop can never go stale where it is sampled.
            if (!data.paint.intersects(expanded))
                continue;
            data.paint = data.paint.united(expanded);
            data.mask |= PAINT_SCREEN_REGION;
        }
    }
    KWin::Effect::prePaintScreen(data);
}

void GlassEffect::prePaintWindow(KWin::RenderView *view,
                                 KWin::EffectWindow *window,
                                 KWin::WindowPrePaintData &data)
{
    auto it = m_surfaces.find(window);
    if (it != m_surfaces.end() && !m_vmRenderer) {
        ++m_prePaintWindowTrackedCount;
        if (m_prePaintWindowTrackedCount == 1) {
            qCInfo(lcGlass) << "prePaintWindow first tracked class="
                            << window->windowClass()
                            << "visible=" << window->isVisible()
                            << "minimized=" << window->isMinimized();
        }
        // Registration may have been impossible at track time
        // (no WindowItem yet, geometry unsettled); retry/refresh here.
        ensureSceneRegistration(window, it.value());
        // The surface is translucent glass: windows below must be painted
        // (they are our backdrop), never occlusion-culled.
        data.setTranslucent();
        data.mask |= PAINT_WINDOW_TRANSLUCENT;
    }
    KWin::Effect::prePaintWindow(view, window, data);
}

bool GlassEffect::paintWindow(const KWin::RenderTarget &renderTarget,
                              const KWin::RenderViewport &viewport,
                              KWin::EffectWindow *window, int mask,
                              const KWin::Region &deviceRegion,
                              KWin::WindowPaintData &data)
{
    // Diag only. Rendering lives in drawWindow (final-draw stage,
    // after every effect's paintWindow transforms, before the
    // window's own content) — the stage blur-class effects use.
    // paintWindow is the transform stage; compositing a backdrop
    // there risks capturing a target other effects then transform.
    ++m_paintWindowCount;
    if (m_surfaces.contains(window)) {
        ++m_paintWindowTrackedCount;
        if (m_paintWindowTrackedCount == 1) {
            qCInfo(lcGlass) << "paintWindow first tracked class="
                            << window->windowClass()
                            << "region=" << deviceRegion.boundingRect().width()
                            << deviceRegion.boundingRect().height();
        }
    } else if (m_paintWindowCount == 1) {
        qCInfo(lcGlass) << "paintWindow first (untracked) class="
                        << window->windowClass();
    }
    return KWin::Effect::paintWindow(renderTarget, viewport, window, mask,
                                     deviceRegion, data);
}

bool GlassEffect::drawWindow(const KWin::RenderTarget &renderTarget,
                             const KWin::RenderViewport &viewport,
                             KWin::EffectWindow *window, int mask,
                             const KWin::Region &deviceRegion,
                             KWin::WindowPaintData &data)
{
    ++m_drawWindowCount;
    const auto it = m_surfaces.find(window);
    if (it != m_surfaces.cend()) {
        ++m_drawWindowTrackedCount;
        if (m_drawWindowTrackedCount == 1) {
            qCInfo(lcGlass) << "drawWindow first tracked class="
                            << window->windowClass()
                            << "fb=" << (renderTarget.framebuffer() != nullptr)
                            << "transformKind="
                            << int(viewport.transform().kind())
                            << "fullscreenShell="
                            << isFullscreenShellSurface(window)
                            << "region=" << deviceRegion.boundingRect().width()
                            << deviceRegion.boundingRect().height();
        }
    }
    // Transform gate: Normal and FlipY only. FlipY is the normal GL
    // framebuffer case (Dec 18 VM diag: drawWindowTracked=946,
    // transformNormal=false, renders=0 -- this gate was the sole
    // blocker). It is safe because every device-space quantity below
    // (windowDevice, captureDevice, deviceRegion) comes through
    // viewport.mapToDeviceCoordinatesAligned / the viewport itself,
    // so they share the transformed space; the composite quad is in
    // logical coords under viewport.projectionMatrix(), which already
    // encodes the flip; and glScissor in renderGlassBackdrop uses
    // clip.y() directly under FlipY (device y already FBO-bottom
    // origin; the Normal conversion mirrored the scissor and clipped
    // every quad -- renders=332, zero pixel change, round-5 VM).
    // Rotated /
    // FlipX outputs stay gated out until their axis swap is handled
    // and VM-verified -- plain painting there, never a wrong bend.
    const auto transformKind = viewport.transform().kind();
    if (it != m_surfaces.cend() && ensureShaders() && !m_vmRenderer
        && renderTarget.framebuffer()
        && (transformKind == KWin::OutputTransform::Normal
            || transformKind == KWin::OutputTransform::FlipY)
        && !window->isDeleted() && !window->isMinimized()
        && window->isVisible()
        && !window->isLockScreen()
        && !isFullscreenShellSurface(window)) {
        // Kind is recomputed per frame: at windowAdded the layer-shell
        // geometry may not be settled yet, so the cached kind can be
        // GenericWindow for what is really the Dock.
        const SurfaceKind kind = kindForWindow(window);
        // prePaintScreen runs before drawWindow and only has the
        // cached kind; keep it current so its margin/skip logic
        // follows the surface's real identity next frame. (Via the
        // iterator: operator[] would silently insert a default
        // state if the surface was ever untracked mid-frame.)
        it.value().kind = kind;
        // Paint-data transform gate (glassparams): earlier
        // effects may have scaled/translated/rotated this window
        // for an animation, but every quantity the composite
        // builds (quad, capture, pill rects, scissor) comes
        // from the untransformed frameGeometry. Rendering would
        // paint a resting-position glass slab while the content
        // animates away from it. Veil-only for those frames.
        if (!paintTransformIsIdentity(data.xScale(), data.yScale(),
                                      data.xTranslation(),
                                      data.yTranslation(),
                                      data.rotationAngle())) {
            return KWin::Effect::drawWindow(renderTarget, viewport,
                                            window, mask,
                                            deviceRegion, data);
        }
        // Glass first (backdrop + composite), then the chain draws the
        // window's own content over it. Any failure inside falls through
        // to plain window painting — never a broken frame.
        if (renderGlassBackdrop(renderTarget, viewport, window, kind,
                                deviceRegion,
                                float(data.opacity() * window->opacity()))) {
            ++m_renderCount;
            ++m_renderByKind[int(kind)];
            {
                // Heartbeat for the shell (per surface, batch4):
                // while fresh (<2.5 s shell-side, Lane A Dec 22), that surface's
                // in-scene Canvas backdrop stands down -- this
                // composite is the one blur/refraction layer.
                // Throttled file write on the compositor thread,
                // 1 s cadence per kind. Kinds with no rect stem
                // (generic windows, lock) publish nothing.
                const std::string_view stem = rectFileStemFor(kind);
                const qint64 nowMs =
                    QDateTime::currentMSecsSinceEpoch();
                qint64& lastMs = m_lastHeartbeatMs[int(kind)];
                if (!stem.empty() && nowMs - lastMs >= 1000) {
                    lastMs = nowMs;
                    QFile hb(glassConfigDir()
                        + QStringLiteral("/glass-effect-")
                        + QString::fromUtf8(stem.data(),
                                            int(stem.size()))
                        + QStringLiteral("-active.txt"));
                    if (hb.open(QIODevice::WriteOnly
                                | QIODevice::Truncate)) {
                        hb.write(QByteArray::number(nowMs));
                        hb.close();
                    }
                }
            }
        } else {
            ++m_bailByKind[int(kind)];
        }
    }
    return KWin::Effect::drawWindow(renderTarget, viewport, window, mask,
                                    deviceRegion, data);
}

void GlassEffect::postPaintScreen()
{
    KWin::Effect::postPaintScreen();
}

const GlassEffect::RectCache &
GlassEffect::refreshPillRects(SurfaceKind kind, const QSizeF &geoSize)
{
    RectCache &cache = m_rectCaches[int(kind)];
    const std::string_view stem = rectFileStemFor(kind);
    if (stem.empty()) {
        // Whole-surface kinds publish no rects; once known,
        // re-clearing the empty cache every render is waste.
        if (!cache.loaded) {
            cache.rects.clear(); cache.radii.clear();
            cache.rawRects.clear(); cache.rawRadii.clear();
            cache.mtime = QDateTime(); cache.size = -1;
            cache.geo = QSizeF();
            cache.loaded = true;
        }
        return cache;
    }
    // Same kind+geometry already statted this frame (prePaint wake
    // check then drawWindow, or two surfaces of one kind): the
    // file cannot have been republished and repainted inside one
    // frame, so the second stat is pure compositor-thread waste.
    if (cache.loaded && cache.frameSerial == m_frameSerial
        && geoSize == cache.geo)
        return cache;
    cache.frameSerial = m_frameSerial;
    // Path built once per kind; the stem table is pure
    // glassparams, shared with tests.
    QString &path = m_rectPaths[int(kind)];
    if (path.isEmpty()) {
        path = glassConfigDir() + QStringLiteral("/glass-rects-")
            + QLatin1String(stem.data(), qsizetype(stem.size()))
            + QStringLiteral(".json");
    }
    const QFileInfo info(path);
    if (!info.exists()) {
        cache.rects.clear(); cache.radii.clear();
        cache.rawRects.clear(); cache.rawRadii.clear();
        cache.mtime = QDateTime(); cache.size = -1;
        cache.geo = geoSize;
        cache.loaded = true;
        return cache;
    }
    // File unchanged: re-filter the cached raw set for the new
    // geometry instead of re-reading. Search height springs with
    // results and the old (mtime, geometry) key re-read +
    // JSON-parsed the file on every spring frame. An empty
    // (closed) set caches the same way.
    if (cache.loaded && info.lastModified() == cache.mtime
        && info.size() == cache.size) {
        if (geoSize != cache.geo) {
            cache.geo = geoSize;
            cache.rects.clear(); cache.radii.clear();
            for (size_t i = 0; i < cache.rawRects.size(); ++i) {
                const QRectF &r = cache.rawRects[i];
                if (rectFitsSurface(r.x(), r.y(), r.width(), r.height(),
                                    geoSize.width(), geoSize.height())) {
                    cache.rects.push_back(r);
                    cache.radii.push_back(cache.rawRadii[i]);
                }
            }
        }
        return cache;
    }
    // Bounded: 24 rects of JSON is ~1KB. A foreign/corrupt
    // huge file must not make the compositor read+parse
    // unbounded bytes on the paint thread; keep last good.
    if (info.size() > 65536) {
        return cache;
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        // Transient open failure: keep the old rect set and do not
        // commit the cache key -- committing first (the old order)
        // meant the file was never re-read until it changed again,
        // so one failed open froze the bend geometry indefinitely.
        return cache;
    }
    QJsonParseError parseError;
    const QJsonDocument doc =
        QJsonDocument::fromJson(f.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !doc.isArray()) {
        // Corrupt/foreign file: same retry-later rule. The shell
        // writes atomically, so this is not a torn write; keeping
        // the last good set beats blanking the backdrop, and the
        // next publish (open/track ticks) replaces the file.
        return cache;
    }
    cache.mtime = info.lastModified();
    cache.size = info.size();
    cache.geo = geoSize;
    cache.loaded = true;
    const QJsonArray arr = doc.array();
    // Collect every sane rect first, then choose: the shader
    // takes 24, and first-24-in-file-order let small chips
    // crowd out the large cards whose bend is actually
    // visible when a surface publishes more. Largest area
    // wins; original order is restored among the kept set so
    // the winner tie-break stays deterministic. Exact
    // duplicates (a shell walk publishing a card twice) are
    // dropped instead of burning SDF loop slots.
    std::vector<QRectF> saneRects;
    std::vector<float> saneRadii;
    for (const QJsonValue &v : arr) {
        const QJsonArray r = v.toArray();
        if (r.size() != 5)
            continue;
        // toDouble() on a string/bool silently yields 0 -- a
        // rect at the origin with a real size would pass the
        // sanity checks below and bend the wrong corner.
        if (!r[0].isDouble() || !r[1].isDouble() || !r[2].isDouble()
            || !r[3].isDouble() || !r[4].isDouble())
            continue;
        const double x = r[0].toDouble(), y = r[1].toDouble();
        const double w = r[2].toDouble(), h = r[3].toDouble();
        const double rad = r[4].toDouble();
        // Never feed the shader a NaN/degenerate SDF: one bad rect
        // would bend (or blank) the whole Clear surface. The raw
        // set keeps every sane rect; the fit filter (a rect set
        // from another surface -- banner toast claiming identity
        // while CC is open, stale Search rects under the Launcher
        // -- does not fit this window) decides what bends here,
        // re-run from raw on resize. Slack scales with the
        // surface (glassparams rectFitSlackPx): entrance springs
        // overshoot past scale 1.0 and a fixed 4px dropped wide
        // plates mid-overshoot, blanking the backdrop for a frame.
        if (!std::isfinite(x) || !std::isfinite(y)
            || !std::isfinite(w) || !std::isfinite(h)
            || !std::isfinite(rad) || w <= 4 || h <= 4
            || w > 10000 || h > 10000)
            continue;
        const QRectF rect(x, y, w, h);
        const float radius = float(
            std::clamp(rad, 0.0, std::min(w, h) / 2.0));
        bool duplicate = false;
        for (size_t i = 0; i < saneRects.size(); ++i) {
            if (saneRects[i] == rect && saneRadii[i] == radius) {
                duplicate = true;
                break;
            }
        }
        if (duplicate)
            continue;
        saneRects.push_back(rect);
        saneRadii.push_back(radius);
    }
    std::vector<size_t> order(saneRects.size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    if (order.size() > 24) {
        std::stable_sort(order.begin(), order.end(),
                         [&saneRects](size_t a, size_t b) {
                             return saneRects[a].width()
                                        * saneRects[a].height()
                                 > saneRects[b].width()
                                       * saneRects[b].height();
                         });
        order.resize(24);
        std::sort(order.begin(), order.end());
    }
    cache.rawRects.clear(); cache.rawRadii.clear();
    cache.rects.clear(); cache.radii.clear();
    for (const size_t i : order) {
        const QRectF &rect = saneRects[i];
        cache.rawRects.push_back(rect);
        cache.rawRadii.push_back(saneRadii[i]);
        if (rectFitsSurface(rect.x(), rect.y(), rect.width(),
                            rect.height(), geoSize.width(),
                            geoSize.height())) {
            cache.rects.push_back(rect);
            cache.radii.push_back(saneRadii[i]);
        }
    }
    return cache;
}

bool GlassEffect::renderGlassBackdrop(const KWin::RenderTarget &renderTarget,
                                      const KWin::RenderViewport &viewport,
                                      KWin::EffectWindow *window,
                                      SurfaceKind kind,
                                      const KWin::Region &deviceRegion,
                                      float opacity)
{
    // Fully transparent menu bar: while the surface is just the
    // 28px strip there is no glass to render (no blur strip, no
    // tint) -- text sits directly on wallpaper. Dropdowns expand
    // the surface past 40px and refract via published rects.
    if (kind == SurfaceKind::MenuBar
        && window->frameGeometry().height() <= 40.0) {
        return false;
    }
    // Grown menubar surface (dropdown open) with no published
    // dropdown rects must paint NOTHING: whole-surface composite
    // turned the transparent bar + dropdown area into an opaque
    // black slab in Pratik's VMware session. QML veil only.
    if (kind == SurfaceKind::MenuBar) {
        if (refreshPillRects(kind, window->frameGeometry().size())
                .rects.empty())
            return false;
    }
    if (!std::isfinite(opacity) || opacity <= 0.001f) {
        // Fully faded (exit transition done): capturing and
        // blurring a backdrop to composite at alpha 0 is pure
        // waste on the compositor thread. NaN opacity (a broken
        // animation value) must bail too: NaN comparisons are
        // false, so it used to sail through to a NaN alpha uniform.
        return false;
    }
    opacity = std::min(opacity, 1.0f);
    GlassParams params = applyTintScale(
        applyOverrides(presetFor(kind), m_overrides),
        m_tintScale, m_overrides);
    if (params.displaced && budgetExemptKind(kind)
        && exemptCeilingReached(m_exemptDisplacedThisFrame)) {
        // Batch19 LOW hard ceiling: skip glass entirely (QML
        // veil / own background carries it). Frost fallback
        // would still pay capture+Kawase, which is exactly the
        // spoofed-exempt amplification being bounded.
        return false;
    }
    if (params.displaced && !budgetExemptKind(kind)
        && m_displacedThisFrame >= m_maxDisplaced) {
        // Perf budget: beyond N counted displaced surfaces,
        // degrade this one to Tier A frost for this frame
        // (preset blur kept: raising it made the fallback
        // pricier than the lens). Foreground panels/menus are
        // exempt (glassparams budgetExemptKind): draw order is
        // bottom-up, so the Dock consumed the budget first and
        // the dropdown/Search/CC the user just opened lost its
        // lens to a background surface.
        params = frostFallback(params);
    }
    // Slider scales the veil; RT/IC floors hold (glassparams).
    // Computed up front: a solid tint (Reduce Transparency)
    // hides the backdrop completely, so capture, blur, the
    // coverage gate and the capture-size cap are all skipped
    // below -- the composite colour is the tint whatever was
    // behind it, and RT used to pay a full backdrop capture per
    // surface per frame for pixels the mix discarded.
    const bool darkAppearance = m_darkAppearance;
    const float tint = effectiveTint(params, m_overrides,
                                     m_tintScale, darkAppearance);
    const bool solidTint = isSolidTint(tint);

    const KWin::RectF geo = window->frameGeometry();
    // Refresh once: the composite below used to call this again,
    // a second QFileInfo stat per surface per frame for a cache
    // that cannot change mid-render.
    const RectCache &pillCache = refreshPillRects(kind, geo.size());
    if (rectDefinedKind(kind)) {
        if (pillCache.rects.empty()) {
            // No valid rects (not yet published, just closed, or a
            // foreign set rejected by the fit check): whole-surface
            // glass here is a ghost slab over transparent areas.
            // The QML veil carries the surface until rects land.
            return false;
        }
    }
    const double scale = viewport.scale();
    if (!std::isfinite(scale) || scale <= 0.0) {
        return false; // broken viewport: never feed NaN geometry on
    }
    const qreal margin = marginFor(params);
    const KWin::RectF expandedGeo(geo.x() - margin, geo.y() - margin,
                                  geo.width() + margin * 2.0,
                                  geo.height() + margin * 2.0);
    const KWin::Rect windowDevice =
        viewport.mapToDeviceCoordinatesAligned(geo);
    KWin::Rect captureDevice =
        viewport.mapToDeviceCoordinatesAligned(expandedGeo);
    captureDevice = captureDevice.intersected(viewport.deviceRect());
    if (captureDevice.isEmpty() || windowDevice.isEmpty()) {
        if (!m_loggedBail) { m_loggedBail = true; qCInfo(lcGlass) << "render bail: empty capture/window device rect"; }
        return false;
    }

    // Stale-pixel safety: only composite when this frame's repaint region
    // covers the surface. Otherwise the renderTarget still holds last
    // frame's final composite (glass window + windows above included)
    // and capturing it would feed back. prePaintScreen expansion makes
    // full coverage the normal case; partial damage degrades to the
    // window's own translucent background for one frame.
    // Solid tint samples no backdrop, so there is nothing to feed
    // back: partial coverage (another window over part of the
    // Dock) composites the scissor rects instead of dropping the
    // solid backdrop under the visible part for a frame.
    // Coverage is judged against the part of the surface on
    // THIS output: a surface spanning two outputs (or partly
    // offscreen) could never cover its full window rect in one
    // output's repaint region, so the gate bailed on every
    // frame and the surface never got glass at all.
    const KWin::Rect visibleWindow =
        windowDevice.intersected(viewport.deviceRect());
    if (visibleWindow.isEmpty()) {
        return false; // nothing of this surface on this output
    }
    const KWin::Region covered = deviceRegion.intersected(visibleWindow);
    // Area, not bounding rect: an L-shaped/holed repaint region
    // (window above occluding the middle) passed the bounding
    // gate while its interior held last frame's final composite,
    // and covered pixels near the hole sampled that stale glass
    // through blur+displacement -- feedback smear. Region rects
    // are disjoint, so the area sum is exact (glassparams
    // coverageSufficient, logic-tested).
    qint64 coveredArea = 0;
    for (const KWin::Rect &r : covered.rects())
        coveredArea += qint64(r.width()) * r.height();
    if (!solidTint
        && !coverageSufficient(double(coveredArea),
                               visibleWindow.width(),
                               visibleWindow.height())) {
        if (!m_loggedCoverageFail) {
            m_loggedCoverageFail = true;
            qCInfo(lcGlass) << "coverage fail: repaint" << deviceRegion.boundingRect().width()
                            << deviceRegion.boundingRect().height()
                            << "window" << windowDevice.width() << windowDevice.height()
                            << "kind" << int(kind);
        }
        return false;
    }

    // Perf cap by downscale, not by frost: over-cap surfaces used
    // to degrade to Tier A but still capture+blur the full
    // unbounded area (2x Launcher ~2.3Mpx vs the 2M cap), so the
    // cap bounded nothing and the lens was lost anyway. Capture
    // at sqrt(cap/area) -- pixel count lands on the cap, the lens
    // stays on, and every capture-space uniform below scales by
    // geoScale (capture px per logical px) instead of the true
    // output scale. Blit dest rect smaller than source = scaled
    // blit; VM-VERIFY on the next boot with a 2x output.
    const double downscale = solidTint ? 1.0
        : captureDownscaleFor(
              double(captureDevice.width()) * captureDevice.height(),
              double(m_maxCapturePixels));
    const double geoScale = scale * downscale;
    const QSize captureSize(
        std::max(1, int(std::lround(captureDevice.width() * downscale))),
        std::max(1, int(std::lround(captureDevice.height() * downscale))));
    // Pool targets for this render; the guard frees them on every
    // exit path so the next surface can reuse the same sizes.
    struct PoolGuard {
        GlassEffect *fx;
        ~PoolGuard() { fx->releaseTargets(); }
    } poolGuard{this};
    // Solid tint: a 1x1 dummy texture to bind (the shader's mix
    // at tint 1.0 discards the sample; RGBA8 garbage is finite,
    // so the result is exactly the tint). No capture, no blur.
    Target *capture = acquireTarget(solidTint ? QSize(1, 1)
                                              : captureSize);
    Target *blurred = solidTint ? nullptr
                                : acquireTarget(captureSize);
    // blurred may be null under pool pressure: the chain then
    // composites the raw capture (usedLevels path below)
    // instead of dropping the surface's glass entirely.
    if (!capture) {
        if (!m_loggedBail) { m_loggedBail = true; qCInfo(lcGlass) << "render bail: FBO ensure failed" << captureSize; }
        return false;
    }

    // 1. Capture the backdrop (everything painted below this window).
    if (!solidTint) {
        KWin::GLFramebuffer::pushFramebuffer(capture->fbo.get());
        const bool blitted = capture->fbo->blitFromRenderTarget(
            renderTarget, viewport, captureDevice,
            KWin::Rect(0, 0, captureSize.width(), captureSize.height()));
        KWin::GLFramebuffer::popFramebuffer();
        if (!blitted) {
            if (!m_loggedBail) { m_loggedBail = true; qCInfo(lcGlass) << "render bail: backdrop blit failed"; }
            return false;
        }
    }

    // Save GL state we touch; KWin owns the context and expects its
    // state back exactly as found. Blend alpha factors/equations,
    // the scissor BOX and the active texture unit were not saved:
    // glBlendFunc clobbered a separate alpha func, re-enabling
    // scissor restored our clip box instead of KWin's, and the
    // active unit stayed on TEXTURE0 for the next painter.
    const GLboolean blendWasEnabled = glIsEnabled(GL_BLEND);
    GLint blendSrc = GL_ONE, blendDst = GL_ZERO;
    GLint blendSrcA = GL_ONE, blendDstA = GL_ZERO;
    GLint blendEq = GL_FUNC_ADD, blendEqA = GL_FUNC_ADD;
    glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrc);
    glGetIntegerv(GL_BLEND_DST_RGB, &blendDst);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendSrcA);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &blendDstA);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &blendEq);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &blendEqA);
    const GLboolean scissorWasEnabled = glIsEnabled(GL_SCISSOR_TEST);
    GLint scissorWas[4] = {0, 0, 0, 0};
    glGetIntegerv(GL_SCISSOR_BOX, scissorWas);
    GLint activeTextureWas = GL_TEXTURE0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTextureWas);
    GLint viewportWas[4] = {0, 0, 0, 0};
    glGetIntegerv(GL_VIEWPORT, viewportWas);
    // Depth/stencil/cull/color-mask: our quads are 2D paint --
    // a depth or stencil test left enabled by another painter
    // could clip them, a culled winding could drop them, and a
    // restricted color mask would tint the composite. Disable
    // for our passes, restore exactly after.
    const GLboolean depthWasEnabled = glIsEnabled(GL_DEPTH_TEST);
    const GLboolean stencilWasEnabled = glIsEnabled(GL_STENCIL_TEST);
    const GLboolean cullWasEnabled = glIsEnabled(GL_CULL_FACE);
    GLboolean colorMaskWas[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};
    glGetBooleanv(GL_COLOR_WRITEMASK, colorMaskWas);
    // Framebuffer + texture bindings: push/popFramebuffer only
    // restores KWin's own push stack, and KWin binds its scanout
    // FBO directly (not via push) -- after our composite pop the
    // bound FBO could be the default framebuffer, and the window
    // content the chain draws next would land nowhere. Same for
    // the unit-0 texture binding our bind/unbind clobbers.
    // Save both, restore exactly at the end.
    GLint drawFboWas = 0, readFboWas = 0, textureWas = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFboWas);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFboWas);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &textureWas);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glActiveTexture(GL_TEXTURE0);

    // 2. Dual-Kawase chain. Levels halve each step; offset scales with
    // the preset blur radius. Down the pool levels, up back to full
    // size. Chain shape is pure glassparams (kawaseLevelsFor /
    // kawaseOffsetPx) so marginFor and the host cannot drift.
    // Levels drop one on a materially downscaled capture
    // (glassparams kawaseLevelsForCapture): each halving
    // doubles a capture texel's logical footprint, so the
    // full chain over-blurred the huge surfaces the pixel cap
    // downscaled -- Clear colour washed out twice.
    const int levels = kawaseLevelsForCapture(
        params.blurPx, float(geoScale));
    // Offset in CAPTURE texels: geoScale, not the output scale --
    // a downscaled capture walked the taps downscale-times too
    // far per level and over-blurred exactly the huge surfaces.
    // No host clamp: kawaseOffsetPx owns the range (floor 0.1
    // now, matching the shader's deviceScale truth).
    const float offset = kawaseOffsetPx(params.blurPx, float(geoScale));
    std::vector<Target *> levelTargets;
    levelTargets.reserve(size_t(levels));
    // Upload the fullscreen quad once for the whole chain:
    // reset+setVertices per pass re-uploaded the same four
    // vertices up to 7 times per surface per frame. The
    // composite below resets the streaming buffer for its own
    // quad, after the chain is done with this one.
    KWin::GLVertexBuffer *quadVbo =
        KWin::GLVertexBuffer::streamingBuffer();
    {
        const std::array<KWin::GLVertex2D, 4> quadVerts = {{
            {QVector2D(-1.0f, -1.0f), QVector2D(0.0f, 0.0f)},
            {QVector2D(1.0f, -1.0f), QVector2D(1.0f, 0.0f)},
            {QVector2D(-1.0f, 1.0f), QVector2D(0.0f, 1.0f)},
            {QVector2D(1.0f, 1.0f), QVector2D(1.0f, 1.0f)},
        }};
        quadVbo->reset();
        quadVbo->setVertices(quadVerts);
    }
    auto runPass = [quadVbo](KWin::GLShader *shader,
                             KWin::GLTexture *src, Target &dst,
                             float passOffset) {
        KWin::GLFramebuffer::pushFramebuffer(dst.fbo.get());
        glViewport(0, 0, dst.size.width(), dst.size.height());
        KWin::ShaderBinder binder(shader);
        shader->setUniform(KWin::GLShader::Mat4Uniform::ModelViewProjectionMatrix, QMatrix4x4());
        shader->setUniform("sourceTexture", 0);
        shader->setUniform("texelSize",
                           QVector2D(1.0f / float(src->width()),
                                     1.0f / float(src->height())));
        shader->setUniform("kawaseOffset", passOffset);
        src->bind();
        quadVbo->render(GL_TRIANGLE_STRIP);
        src->unbind();
        KWin::GLFramebuffer::popFramebuffer();
    };

    KWin::GLTexture *srcTex = capture->texture.get();
    QSize levelSize = captureSize;
    int usedLevels = 0;
    for (int i = 0; !solidTint && i < levels; ++i) {
        levelSize = QSize(std::max(1, levelSize.width() / 2),
                          std::max(1, levelSize.height() / 2));
        Target *level = acquireTarget(levelSize);
        if (!level) {
            break;
        }
        levelTargets.push_back(level);
        runPass(m_kawaseDown.get(), srcTex, *level, offset);
        srcTex = level->texture.get();
        ++usedLevels;
    }
    for (int i = usedLevels - 2; i >= 0; --i) {
        runPass(m_kawaseUp.get(), srcTex, *levelTargets[i], offset);
        srcTex = levelTargets[i]->texture.get();
    }
    KWin::GLTexture *compositeTex = capture->texture.get();
    if (!solidTint && usedLevels > 0 && blurred) {
        runPass(m_kawaseUp.get(), srcTex, *blurred, offset);
        compositeTex = blurred->texture.get();
    }
    // usedLevels == 0 (every level target failed): composite
    // the raw capture. The old code still ran the up pass
    // capture->blurred at full resolution -- an extra full-size
    // pass that blurred a backdrop the chain had already
    // failed to process, for a worse result than the capture.

    // 3. Composite over the surface rect, clipped to the repaint region
    // so we never paint over windows above that aren't repainting.
    // CRITICAL: explicitly bind KWin's render target. The Kawase
    // push/pop pairs above restore whatever framebuffer was current
    // before the first push; KWin binds its scanout FBO directly
    // (not via pushFramebuffer), so after the pops the bound FBO is
    // the default framebuffer and the composite quad lands nowhere
    // visible -- renders>0 with zero pixel change (round-5 stripes:
    // on/off diff was clock pixels only, dock diff 0). Push the
    // render target for the composite, pop after.
    KWin::GLFramebuffer::pushFramebuffer(renderTarget.framebuffer());
    glViewport(viewportWas[0], viewportWas[1], viewportWas[2],
               viewportWas[3]);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    bool drewAny = false;
    {
        KWin::ShaderBinder binder(m_composite.get());
        KWin::GLShader *shader = m_composite.get();
        const float radiusPx = (m_cornerRadiusPx > 0.0f
                                    ? m_cornerRadiusPx
                                    : cornerRadiusFor(kind))
            * float(geoScale);
        // Milky rule (Pratik Dec 19): veil colour follows
        // appearance at every setting (glassparams
        // tintColourFor) -- dark veil in Dark (Clear dark
        // translucent, Tinted dark tint, RT/IC dark solid),
        // white only in Light (Clear whisper, Tinted milky).
        // The old white-in-both veil read as a milky slab in
        // Dark over bright wallpaper.
        const TintColour tc = tintColourFor(m_overrides, darkAppearance);
        const QVector4D tintColor(tc.r, tc.g, tc.b, tint);
        shader->setUniform(
            KWin::GLShader::Mat4Uniform::ModelViewProjectionMatrix,
            viewport.projectionMatrix());
        shader->setUniform("backdropTexture", 0);
        shader->setUniform("textureSizePx",
                           QVector2D(float(captureSize.width()),
                                     float(captureSize.height())));
        shader->setUniform(
            "surfaceRectPx",
            QVector4D(float((windowDevice.x() - captureDevice.x())
                            * downscale),
                      float((windowDevice.y() - captureDevice.y())
                            * downscale),
                      float(windowDevice.width() * downscale),
                      float(windowDevice.height() * downscale)));
        shader->setUniform("cornerRadiusPx", radiusPx);
        shader->setUniform("bezelPx", params.bezelPx * float(geoScale));
        shader->setUniform("rimShiftPx",
                           params.displaced
                               ? params.rimShiftPx * float(geoScale)
                               : 0.0f);
        shader->setUniform("rimCurve", params.rimCurve);
        shader->setUniform("glassSaturation", params.saturation);
        shader->setUniform("tintColor", tintColor);
        // Host computes the direction once per surface; the
        // shader used to cos/sin it per fragment.
        shader->setUniform(
            "lightDir",
            QVector2D(std::cos(m_lightAngleRad),
                      std::sin(m_lightAngleRad)));
        // Edge light follows appearance (glassparams): light mode
        // firms the white arc, softens inner shade, mirroring the
        // QML specular/rimBottom tokens.
        shader->setUniform("specularStrength",
                           specularFor(params, darkAppearance));
        shader->setUniform("innerShadowStrength",
                           innerShadowFor(params, darkAppearance));
        // Band widths are capture-space too: geoScale keeps the
        // specular/inner-shadow/mask feather the same logical
        // width on a downscaled capture.
        shader->setUniform("deviceScale", float(geoScale));
        shader->setUniform("dispersionPx",
                           params.displaced
                               ? params.dispersionPx * float(geoScale)
                               : 0.0f); // no fringing on Tier A / solid
        // (deviceScale above scales the shader's fixed band widths)
        // Solid tint stays a clean solid; fading scales dither
        // down so it does not sparkle (glassparams ditherFor).
        shader->setUniform("ditherAmount",
                           ditherFor(solidTint, opacity));
        shader->setUniform("opacity", std::clamp(opacity, 0.0f, 1.0f));
        shader->setUniform("flipBackdropY", m_flipBackdropY ? 1.0f : 0.0f);
        shader->setUniform("debugSolid", m_debugSolid ? 1.0f : 0.0f);
        const RectCache &rectCache = pillCache;
        // Rects define the glass MASK even when displacement is off
        // (Tier A budget/low-power/capture cap, Reduce
        // Transparency): gating the count on displaced painted a
        // whole-surface frost/solid slab behind panel-less pills
        // -- the ghost panel Clear removed, back under degradation.
        // Displacement/specular/dispersion are already zeroed.
        const int pillCount = int(rectCache.rects.size());
        shader->setUniform("pillCount", pillCount);
        // Static uniform names: QStringLiteral().arg().toUtf8()
        // allocated twice per rect per frame on the compositor
        // thread (24 rects = 48 allocs before the draw).
        static const char *const pillRectNames[24] = {
            "pillRects[0]", "pillRects[1]", "pillRects[2]",
            "pillRects[3]", "pillRects[4]", "pillRects[5]",
            "pillRects[6]", "pillRects[7]", "pillRects[8]",
            "pillRects[9]", "pillRects[10]", "pillRects[11]",
            "pillRects[12]", "pillRects[13]", "pillRects[14]",
            "pillRects[15]", "pillRects[16]", "pillRects[17]",
            "pillRects[18]", "pillRects[19]", "pillRects[20]",
            "pillRects[21]", "pillRects[22]", "pillRects[23]",
        };
        static const char *const pillRadiusNames[24] = {
            "pillRadii[0]", "pillRadii[1]", "pillRadii[2]",
            "pillRadii[3]", "pillRadii[4]", "pillRadii[5]",
            "pillRadii[6]", "pillRadii[7]", "pillRadii[8]",
            "pillRadii[9]", "pillRadii[10]", "pillRadii[11]",
            "pillRadii[12]", "pillRadii[13]", "pillRadii[14]",
            "pillRadii[15]", "pillRadii[16]", "pillRadii[17]",
            "pillRadii[18]", "pillRadii[19]", "pillRadii[20]",
            "pillRadii[21]", "pillRadii[22]", "pillRadii[23]",
        };
        QRectF pillBounds;
        for (int i = 0; i < pillCount; ++i) {
            const QRectF &r = rectCache.rects[i];
            pillBounds = pillBounds.isNull() ? r : pillBounds.united(r);
            // window-local logical -> capture device px
            shader->setUniform(
                pillRectNames[i],
                QVector4D(float((windowDevice.x() - captureDevice.x())
                                    * downscale
                                + r.x() * geoScale),
                          float((windowDevice.y() - captureDevice.y())
                                    * downscale
                                + r.y() * geoScale),
                          float(r.width() * geoScale),
                          float(r.height() * geoScale)));
            shader->setUniform(pillRadiusNames[i],
                               rectCache.radii[i] * float(geoScale));
        }
        // Union bounds let the shader exit before the 24-pill
        // SDF loop on the transparent area between pills. Zero
        // when there are no pills (whole-surface kinds): a null
        // QRectF's x/y are 0 anyway, but say so explicitly rather
        // than publishing capture-origin bounds for a loop the
        // shader will not run.
        shader->setUniform(
            "pillBoundsPx",
            pillCount > 0
                ? QVector4D(float((windowDevice.x() - captureDevice.x())
                                      * downscale
                                  + pillBounds.x() * geoScale),
                            float((windowDevice.y() - captureDevice.y())
                                      * downscale
                                  + pillBounds.y() * geoScale),
                            float(pillBounds.width() * geoScale),
                            float(pillBounds.height() * geoScale))
                : QVector4D(0.0f, 0.0f, 0.0f, 0.0f));

        // Quad in logical coords; texcoords in capture space (y-down,
        // matching surfaceRectPx). Vertices: TL, TR, BL, BR strip order
        // is TL, BL, TR, BR for a consistent triangle strip.
        // UV fractions are scale-free: denominator is the DEVICE
        // capture rect, not the (possibly downscaled) texture
        // size -- dividing by captureSize pushed u1 past 1.0 on
        // over-cap surfaces and smeared the edge texels.
        const float u0 = float(windowDevice.x() - captureDevice.x())
            / float(captureDevice.width());
        const float v0 = float(windowDevice.y() - captureDevice.y())
            / float(captureDevice.height());
        const float u1 = u0 + float(windowDevice.width())
            / float(captureDevice.width());
        const float v1 = v0 + float(windowDevice.height())
            / float(captureDevice.height());
        const std::array<KWin::GLVertex2D, 4> verts = {{
            {QVector2D(float(geo.x()), float(geo.y())), QVector2D(u0, v0)},
            {QVector2D(float(geo.x()), float(geo.y() + geo.height())),
             QVector2D(u0, v1)},
            {QVector2D(float(geo.x() + geo.width()), float(geo.y())),
             QVector2D(u1, v0)},
            {QVector2D(float(geo.x() + geo.width()),
                       float(geo.y() + geo.height())),
             QVector2D(u1, v1)},
        }};
        compositeTex->bind();
        // Upload the quad once; only the scissor changes per
        // repaint rect (reset+setVertices per rect re-uploaded
        // the same four vertices).
        KWin::GLVertexBuffer *vbo =
            KWin::GLVertexBuffer::streamingBuffer();
        vbo->reset();
        vbo->setVertices(verts);
        const QSize fbSize = renderTarget.transformedSize();
        glEnable(GL_SCISSOR_TEST);
        for (const KWin::Rect &rect : deviceRegion.rects()) {
            const KWin::Rect clip = rect.intersected(windowDevice);
            if (clip.isEmpty()) {
                continue;
            }
            // glScissor origin is bottom-left. Normal: device y is
            // top-down, convert with fbHeight - y - height. FlipY
            // (the GL FBO case, round-5 VM): device y is ALREADY
            // measured from the FBO bottom, so scissor y = clip.y()
            // directly. Applying the Normal conversion under FlipY
            // mirrored the scissor to the opposite screen edge and
            // clipped every composite quad away (renders>0, zero
            // pixel change on/off, round-5 stripes test).
            const bool flipY = viewport.transform().kind()
                == KWin::OutputTransform::FlipY;
            glScissor(clip.x(),
                      flipY ? clip.y()
                            : fbSize.height() - clip.y() - clip.height(),
                      clip.width(), clip.height());
            if (!m_loggedRender) {
                GLint vp[4] = {0, 0, 0, 0};
                GLint sb[4] = {0, 0, 0, 0};
                GLint drawFbo = -1;
                glGetIntegerv(GL_VIEWPORT, vp);
                glGetIntegerv(GL_SCISSOR_BOX, sb);
                glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);
                qCInfo(lcGlass) << "composite GL state kind=" << int(kind)
                                << "geo=" << geo.x() << geo.y() << geo.width() << geo.height()
                                << "windowDevice=" << windowDevice.x() << windowDevice.y()
                                << windowDevice.width() << windowDevice.height()
                                << "clip=" << clip.x() << clip.y() << clip.width() << clip.height()
                                << "viewport=" << vp[0] << vp[1] << vp[2] << vp[3]
                                << "scissor=" << sb[0] << sb[1] << sb[2] << sb[3]
                                << "drawFbo=" << drawFbo
                                << "fbSize=" << fbSize.width() << fbSize.height()
                                << "debugSolid=" << m_debugSolid;
            }
            vbo->render(GL_TRIANGLE_STRIP);
            drewAny = true;
        }
        glDisable(GL_SCISSOR_TEST);
        compositeTex->unbind();
    }
    KWin::GLFramebuffer::popFramebuffer();

    // Restore GL state exactly as found (blend factors AND
    // equations, scissor enable AND box, active texture unit).
    glBlendFuncSeparate(GLenum(blendSrc), GLenum(blendDst),
                        GLenum(blendSrcA), GLenum(blendDstA));
    glBlendEquationSeparate(GLenum(blendEq), GLenum(blendEqA));
    if (blendWasEnabled) {
        glEnable(GL_BLEND);
    } else {
        glDisable(GL_BLEND);
    }
    glScissor(scissorWas[0], scissorWas[1], scissorWas[2],
              scissorWas[3]);
    if (scissorWasEnabled) {
        glEnable(GL_SCISSOR_TEST);
    } else {
        glDisable(GL_SCISSOR_TEST);
    }
    glViewport(viewportWas[0], viewportWas[1], viewportWas[2],
               viewportWas[3]);
    if (depthWasEnabled) glEnable(GL_DEPTH_TEST);
    if (stencilWasEnabled) glEnable(GL_STENCIL_TEST);
    if (cullWasEnabled) glEnable(GL_CULL_FACE);
    glColorMask(colorMaskWas[0], colorMaskWas[1], colorMaskWas[2],
                colorMaskWas[3]);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(drawFboWas));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(readFboWas));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, GLuint(textureWas));
    glActiveTexture(GLenum(activeTextureWas));

    if (!drewAny) {
        // Repaint region disjoint from the surface (solid tint
        // skips the coverage gate): nothing composited, so do
        // not count a render or spend displaced budget on a
        // surface that painted no glass this frame. GL state
        // above is already restored on this path too.
        return false;
    }
    if (params.displaced && !budgetExemptKind(kind)) {
        ++m_displacedThisFrame;
    }
    if (params.displaced && budgetExemptKind(kind)) {
        ++m_exemptDisplacedThisFrame;
    }
    if (!m_loggedRender) {
        m_loggedRender = true;
        qCInfo(lcGlass) << "first glass render kind=" << int(kind)
                        << "geo=" << geo.x() << geo.y() << geo.width() << geo.height()
                        << "bezel=" << params.bezelPx << "rimShift=" << params.rimShiftPx
                        << "flipY=" << m_flipBackdropY
                        << "transformKind=" << int(viewport.transform().kind());
    }
    return true;
}

} // namespace Glass

// KWin 6.8 factory macro (effect/effect.h); metadata.json lives one
// level up from src/. EnabledByDefault=false in metadata governs the
// default; the factory's enabled flag only applies when metadata omits
// it, and ours does not.
KWIN_EFFECT_FACTORY(Glass::GlassEffect, "../metadata.json")

#include "glasseffect.moc"
