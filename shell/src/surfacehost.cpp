#include "surfacehost.h"
#include <QGuiApplication>
#include "glasswallpaper.h"
#include "surfaces.h"
#include <QDebug>
#include <QQuickWindow>
#include <QQuickItem> // contentItem()->update() in requestFrame (gen734 paint root)
#include <QMetaType>
#include <QRegion>
#include <QRectF>
#include <QSurfaceFormat>
#ifdef GLASS_HAVE_LAYER_SHELL
#include <LayerShellQt/Window>
#endif
void SurfaceHost::configure(QObject* window) {
    // Gen745 paint-arch: panels incubate asynchronously
    // after the first core frame (Main.qml ensurePanel),
    // so they are created after main.cpp's startup pass.
    // This is the same configureWindow() that pass runs,
    // plus the gen741 panel keyboard watch that pass
    // installed -- both before Main.qml flips
    // surfaceReady and visible:open can map the surface.
    // Welcome (Loader) takes the same path; it is not a
    // panel, so no keyboard watch is installed for it.
    auto* w = qobject_cast<QQuickWindow*>(window);
    if (!w) return;
    configureWindow(w);
    const QString n = w->objectName();
    if ((n == QLatin1String("search")
            || n == QLatin1String("launcher")
            || n == QLatin1String("controlcentre")
            || n == QLatin1String("notifications")
            || n == QLatin1String("widgets")
            || n == QLatin1String("accessibility"))
        && !w->property("_glassKeyboardWatched").toBool()) {
        w->setProperty("_glassKeyboardWatched", true);
        watchMenuKeyboard(w, SIGNAL(openChanged()), "open");
    }
}
// Apply the surfaces.h keyboard policy to one window. Called at
// configure time (menu closed) and again whenever the menu bar /
// Dock opens or closes a menu, so those two surfaces hold
// keyboard focus only while a menu is actually open.
static void applyKeyboard(QQuickWindow* w, bool menuOpen) {
#ifdef GLASS_HAVE_LAYER_SHELL
    using LS = LayerShellQt::Window;
    auto* ls = LS::get(w);
    qWarning() << "glass-shell: configure surface" << w->objectName()
               << w->width() << "x" << w->height()
               << "layerShell=" << (ls != nullptr);
    if (!ls) return;
    switch (ShellSurfaces::keyboardModeFor(w->objectName(), menuOpen)) {
    case ShellSurfaces::KeyboardMode::None:
        ls->setKeyboardInteractivity(LS::KeyboardInteractivityNone);
        break;
    case ShellSurfaces::KeyboardMode::OnDemand:
        ls->setKeyboardInteractivity(LS::KeyboardInteractivityOnDemand);
        break;
    case ShellSurfaces::KeyboardMode::Exclusive:
        ls->setKeyboardInteractivity(LS::KeyboardInteractivityExclusive);
        break;
    }
#else
    Q_UNUSED(w);
    Q_UNUSED(menuOpen); // plain windows take focus on click already
#endif
}
// Menu bar / Dock QML owns the open state (openMenu / contextName);
// watch its notify signal and flip keyboard interactivity with it.
// Opening also requests activation: OnDemand alone only grants
// focus on interaction, and the click that opened the menu landed
// while the surface was still None.
class MenuKeyboardWatcher : public QObject {
    Q_OBJECT
public:
    MenuKeyboardWatcher(QQuickWindow* w, const char* property)
        : QObject(w), m_window(w), m_property(property) {}
public slots:
    void changed() {
        // Menu properties are strings (openMenu/contextName/
        // keyboardHold); panel open is bool -- "false" is a
        // non-empty string, so toString() alone would read
        // a closed panel as open forever (gen741 Esc root).
        const QVariant v = m_window->property(m_property);
        const bool open = v.typeId() == QMetaType::Bool
            ? v.toBool() : !v.toString().isEmpty();
        applyKeyboard(m_window, open);
        if (open) m_window->requestActivate();
    }
private:
    QQuickWindow* m_window;
    const char* m_property;
};
void SurfaceHost::requestFrame(QObject* window) {
    auto* w = qobject_cast<QQuickWindow*>(window);
    if (!w) return;
    if (w->contentItem()) w->contentItem()->update();
    w->update();
    // Also schedule an update event: on the software
    // backend a bare scene update on an unchanged,
    // non-exposed window can be coalesced away without
    // ever committing a buffer (gen735 black desktop).
    w->requestUpdate();
}
void SurfaceHost::reconfigureFrame(QObject* window) {
    // Damage-only (gen738 gate: CC retry blacked the whole
    // desktop, reconfigs 2->4, ageMs to 386 s). The gen735
    // escalation re-committed layer-shell configure
    // (anchors/layer/exclusive-zone) on MAPPED surfaces;
    // KWin answers with a fresh configure + layer
    // rearrangement on its main thread, which is itself a
    // black-frame generator and never produced a paint in
    // any gate (reconfigs with no swap, gen736+738). A
    // mapped surface's geometry/layer must never cycle as
    // recovery. Name kept for the panel-watchdog call
    // site; semantics are now requestFrame() only.
    auto* w = qobject_cast<QQuickWindow*>(window);
    if (!w || !w->isVisible()) return;
    qWarning() << "glass-shell: reconfigureFrame (damage-only)"
               << w->objectName()
               << "exposed=" << w->isExposed();
    requestFrame(w);
}
void SurfaceHost::setInputRects(QObject* window,
                                const QVariantList& rects) {
    auto* w = qobject_cast<QQuickWindow*>(window);
    if (!w) return;
    if (rects.isEmpty()) {
        w->setMask(QRegion());
        return;
    }
    QRegion region;
    for (const QVariant& v : rects) {
        const QRectF r = v.toRectF();
        if (r.isValid())
            region += r.toAlignedRect();
    }
    w->setMask(region);
}
void SurfaceHost::watchMenuKeyboard(QQuickWindow* w, const char* signal,
                              const char* property) {
    auto* watcher = new MenuKeyboardWatcher(w, property);
    QObject::connect(w, signal, watcher, SLOT(changed()));
}
void SurfaceHost::configureWindow(QQuickWindow* w) {
    const QString name = w->objectName();
#ifndef GLASS_HAVE_LAYER_SHELL
    // Compile/test fallback only (no Qt6 LayerShellQt on this distro):
    // surfaces stay plain windows. Not a layer-shell session.
    qWarning() << "glass-shell: no LayerShellQt, plain-window fallback for" << name;
    return;
#else
    using LS = LayerShellQt::Window;
    auto* ls = LS::get(w);
    qWarning() << "glass-shell: configure surface" << name
               << w->width() << "x" << w->height()
               << "layerShell=" << (ls != nullptr);
    if (!ls) return;
    // KWin composite root (gen740 gate FAIL: desktop
    // cursor frozen, storm black, ageMs 155 s): every
    // shell surface carried an alpha format, so Qt
    // Wayland set NO opaque region on any of them
    // (QWaylandWindow::isOpaque == requestedFormat
    // alphaBufferSize <= 0; setMask(empty)+opaque sets
    // the full-geometry opaque region -- verified in
    // the Qt 6.4 client disassembly). KWin on
    // bochs/llvmpipe therefore alpha-blended the whole
    // stack (wallpaper 1.02 Mpx + menubar + Dock band +
    // app + panel = ~1.86 Mpx at 1280x800) on every
    // repaint, with no occlusion culling, and the
    // software cursor (bochs has no cursor plane)
    // queued behind those composites. Wallpaper and
    // Welcome paint opaque colours and never fade the
    // window itself, so they take an alpha-0 format:
    // XRGB buffer, full opaque region, KWin culls
    // everything beneath and blends nothing for the
    // largest surface on screen. Lock keeps alpha
    // (window-opacity fade over the desktop); glass
    // surfaces keep alpha (Clear material by design).
    if (name == QLatin1String("wallpaper")
            || name == QLatin1String("welcome")) {
        QSurfaceFormat fmt = w->format();
        if (fmt.alphaBufferSize() > 0) {
            fmt.setAlphaBufferSize(0);
            w->setFormat(fmt);
            w->setMask(QRegion());
        }
    }
    ls->setScope(QStringLiteral("glass-") + name);
    if (name == QLatin1String("wallpaper")) {
        ls->setLayer(LS::LayerBackground);
        ls->setAnchors({LS::AnchorTop, LS::AnchorBottom, LS::AnchorLeft, LS::AnchorRight});
        ls->setExclusiveZone(-1);
    } else if (name == QLatin1String("stage")) {
        // Stage strip (StageStrip.qml, spec 58db874): Bottom sits
        // above the wallpaper Background but below app windows,
        // menu bar and Dock, so apps cover it like a desktop
        // widget. Single left anchor centres the 96-wide surface
        // vertically (12 inset + 84 strip, inside the glass
        // effect's Stage band at x=0); exclusive -1 centres it
        // on the full output, ignoring the menu-bar/Dock zones
        // (QML caps the strip height at Screen.height-128).
        // Keyboard None via surfaces.h: clicks must never steal
        // keys from the app. No show() below: QML visible drives
        // mapping like the panels.
        ls->setLayer(LS::LayerBottom);
        // Batch732 F5: a left Dock (LayerTop) covered the
        // left strip; anchor Stage to the right edge then
        // (macOS opposite-edge grammar). configure() re-runs
        // on dock-position changes (main.cpp watcher).
        const QString dockPos = GlassWallpaper::sharedGet(
            QStringLiteral("customize/desktop-dock-position-on-screen"),
            QStringLiteral("bottom")).toString();
        ls->setAnchors({dockPos == QLatin1String("left")
                            ? LS::AnchorRight : LS::AnchorLeft});
        ls->setExclusiveZone(-1);
    } else if (name == QLatin1String("menubar")) {
        ls->setLayer(LS::LayerTop);
        ls->setAnchors({LS::AnchorTop, LS::AnchorLeft, LS::AnchorRight});
        ls->setExclusiveZone(28);
    } else if (name == QLatin1String("dock")) {
        // Settings > Desktop & Dock > Position on screen
        // (shared customize/*): anchor to the chosen edge;
        // unknown values fall back to bottom, matching Dock.qml.
        // configure() is re-run on shared-store changes (below),
        // so the Dock moves live when the row changes.
        const QString pos = GlassWallpaper::sharedGet(
            QStringLiteral("customize/desktop-dock-position-on-screen"),
            QStringLiteral("bottom")).toString();
        ls->setLayer(LS::LayerTop);
        ls->setAnchors({pos == QLatin1String("left") ? LS::AnchorLeft
                        : pos == QLatin1String("right")
                            ? LS::AnchorRight
                            : LS::AnchorBottom});
        // Autohide ON reclaims the space: windows use the full
        // edge, Dock reveals over them (mac grammar). OFF keeps
        // the 64px reservation (56px plate + 8px edge margin). Same shared key Dock.qml reads.
        const QVariant hide = GlassWallpaper::sharedGet(
            QStringLiteral(
                "customize/desktop-dock-automatically-hide-and-show-the-dock"),
            QString());
        const bool autoHide = hide.toBool()
            || hide.toString() == QLatin1String("true")
            || hide.toString() == QLatin1String("1");
        ls->setExclusiveZone(autoHide ? 0 : 64);
    } else if (name == QLatin1String("search")) {
        // Spotlight grammar: top-centred; QML pads below the menu bar.
        ls->setLayer(LS::LayerOverlay);
        ls->setAnchors({LS::AnchorTop});
        ls->setExclusiveZone(-1);
    } else if (name == QLatin1String("notifications")
               || name == QLatin1String("widgets")
               || name == QLatin1String("controlcentre")
               || name == QLatin1String("accessibility")
               || name == QLatin1String("banners")) {
        // Top-right panels/toasts. Visual offset from the screen edge and
        // menu bar is QML padding inside the surface, so no layer-shell
        // margin API is needed.
        ls->setLayer(LS::LayerOverlay);
        // Batch652 F11: banners mirror to top-left in RTL
        // locales (panels keep the NC/CC right column).
        const bool rtlBanners = name == QLatin1String("banners")
            && QGuiApplication::layoutDirection() == Qt::RightToLeft;
        ls->setAnchors({LS::AnchorTop,
                        rtlBanners ? LS::AnchorLeft : LS::AnchorRight});
        ls->setExclusiveZone(-1);
    } else if (name == QLatin1String("lock")
               || name == QLatin1String("welcome")
               || name == QLatin1String("tilemenu")
               || name == QLatin1String("systemdialog")) {
        // Welcome: first-run hello, full-output Overlay like
        // the lock (above menu bar/Dock/apps, exclusive -1).
        // SystemDialog: modal Restart/Shut Down/Log Out alert,
        // same full-output Overlay so the wash covers the
        // menu bar/Dock too (Mac modal grammar).
        ls->setLayer(LS::LayerOverlay);
        ls->setAnchors({LS::AnchorTop, LS::AnchorBottom, LS::AnchorLeft, LS::AnchorRight});
        ls->setExclusiveZone(-1);
    } else {
        ls->setLayer(LS::LayerOverlay);
        ls->setAnchors({});
        ls->setExclusiveZone(-1);
    }
    // configure() re-runs for the Dock on shared-store writes;
    // honour a menu that is open right now instead of resetting
    // its keyboard mode under it.
    applyKeyboard(w, !w->property("openMenu").toString().isEmpty()
                         || !w->property("contextName")
                                 .toString().isEmpty()
                         || !w->property("keyboardHold")
                                 .toString().isEmpty()
                         || w->property("open").toBool());
#endif
}
#include "surfacehost.moc"
