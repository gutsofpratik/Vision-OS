#include "surfacehost.h"
#include "glasswallpaper.h"
#include "surfaces.h"
#include <QDebug>
#include <QQuickWindow>
#include <QRegion>
#ifdef GLASS_HAVE_LAYER_SHELL
#include <LayerShellQt/Window>
#endif
void SurfaceHost::configure(QObject* window) {
    if (auto* w = qobject_cast<QQuickWindow*>(window)) {
        configureWindow(w);
        // Panel first-click (Pratik Dec 21 23:20 IST): lazy
        // panels are created by the click that opens them, so
        // their QML visible binding used to map the window
        // BEFORE this layer-shell configure ran -- KWin saw an
        // unanchored toplevel and the panel never appeared on
        // that first click. Panels now stay unmapped until
        // surfaceConfigured flips here, after anchors/layer/
        // keyboard/mask are set, then map correctly at once.
        if (w->property("surfaceConfigured").isValid())
            w->setProperty("surfaceConfigured", true);
        if (w->isVisible()
            && w->property("open").toBool())
            w->requestActivate();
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
        const bool open
            = !m_window->property(m_property).toString().isEmpty();
        applyKeyboard(m_window, open);
        if (open) m_window->requestActivate();
    }
private:
    QQuickWindow* m_window;
    const char* m_property;
};
void SurfaceHost::watchMenuKeyboard(QQuickWindow* w, const char* signal,
                              const char* property) {
    auto* watcher = new MenuKeyboardWatcher(w, property);
    QObject::connect(w, signal, watcher, SLOT(changed()));
}
// Input region for top-anchored Overlay panels (surfaces.h
// inputMaskTopInset): exclude the 28px menu-bar strip so the
// transparent top of a mapped panel can never swallow Search /
// Control Centre / clock icon clicks (Pratik Dec 20 2026: icons
// dead while a panel surface was mapped over the bar). On
// Wayland QWindow::setMask becomes the wl_surface input region;
// panel content is padded >=40px, so no painted/clickable pixel
// is cut. Re-applied on resize (CC width/height spring between
// views, banners grow with the toast stack).
static void applyInputMask(QQuickWindow* w) {
    const int inset
        = ShellSurfaces::inputMaskTopInset(w->objectName());
    if (inset <= 0) return;
    if (w->width() > 0 && w->height() > inset)
        w->setMask(QRegion(0, inset, w->width(),
                           w->height() - inset));
}
static void watchInputMask(QQuickWindow* w) {
    if (ShellSurfaces::inputMaskTopInset(w->objectName()) <= 0)
        return;
    if (w->property("_glassMaskWatched").toBool()) return;
    w->setProperty("_glassMaskWatched", true);
    QObject::connect(w, &QQuickWindow::widthChanged, w,
                     [w] { applyInputMask(w); });
    QObject::connect(w, &QQuickWindow::heightChanged, w,
                     [w] { applyInputMask(w); });
    // Lane A Dec 22 (invisible overlay swallowing menubar
    // clicks): mask was only set at configure/resize, i.e.
    // possibly before the wl_surface existed -- a pre-map
    // setMask can be dropped by the Wayland platform, leaving
    // the full transparent Overlay rect eating Vision/Files/
    // WiFi/Search/CC/clock clicks. Re-apply on every map
    // (visible) and visibility change so the input region
    // is live on the actual surface.
    QObject::connect(w, &QWindow::visibleChanged, w,
                     [w](bool visible) {
                         if (visible) applyInputMask(w);
                     });
    QObject::connect(w, &QWindow::visibilityChanged, w,
                     [w](QWindow::Visibility) {
                         applyInputMask(w);
                     });
    applyInputMask(w);
}
void SurfaceHost::configureWindow(QQuickWindow* w) {
    // Mask first, unconditionally: it must also hold in the
    // plain-window fallback (same stacking, same dead icons).
    watchInputMask(w);
    const QString name = w->objectName();
#ifndef GLASS_HAVE_LAYER_SHELL
    // Compile/test fallback only (no Qt6 LayerShellQt on this distro):
    // surfaces stay plain windows. Not a layer-shell session.
    qWarning() << "glass-shell: no LayerShellQt, plain-window fallback for" << name;
    return;
#else
    using LS = LayerShellQt::Window;
    auto* ls = LS::get(w);
    if (!ls) return;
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
        ls->setAnchors({LS::AnchorLeft});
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
        ls->setAnchors({LS::AnchorTop, LS::AnchorRight});
        ls->setExclusiveZone(-1);
    } else if (name == QLatin1String("lock")
               || name == QLatin1String("welcome")) {
        // Welcome: first-run hello, full-output Overlay like
        // the lock (above menu bar/Dock/apps, exclusive -1).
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
                                 .toString().isEmpty());
#endif
}
#include "surfacehost.moc"
