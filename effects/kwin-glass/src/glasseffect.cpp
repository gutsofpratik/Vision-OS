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
        return 22.0f;
    case SurfaceKind::ToolbarCapsule:
        return 14.0f;
    case SurfaceKind::Menu:
        return 14.0f;
    case SurfaceKind::Search:
    case SurfaceKind::ControlCentre:
        return 20.0f;
    case SurfaceKind::LockCapsule:
        return 24.0f;
    case SurfaceKind::GenericWindow:
        return 12.0f;
    }
    return 12.0f;
}

// Fullscreen triangle-strip quad in NDC with 0..1 texcoords (v=0 at the
// bottom vertex, GL convention; orientation is preserved through the
// Kawase chain and resolved once in the composite via flipBackdropY).
void drawFullscreenQuad()
{
    const std::array<KWin::GLVertex2D, 4> verts = {{
        {QVector2D(-1.0f, -1.0f), QVector2D(0.0f, 0.0f)},
        {QVector2D(1.0f, -1.0f), QVector2D(1.0f, 0.0f)},
        {QVector2D(-1.0f, 1.0f), QVector2D(0.0f, 1.0f)},
        {QVector2D(1.0f, 1.0f), QVector2D(1.0f, 1.0f)},
    }};
    KWin::GLVertexBuffer *vbo = KWin::GLVertexBuffer::streamingBuffer();
    vbo->reset();
    vbo->setVertices(verts);
    vbo->render(GL_TRIANGLE_STRIP);
}

} // namespace

