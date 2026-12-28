#pragma once
#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
class QQuickWindow;
// Layer-shell configuration for shell surfaces, extracted from
// main.cpp (Dec 20 2026 startup crash-loop). Gen745 paint-arch:
// the overlay panels (Search/Launcher/ControlCentre/
// Notifications/Widgets/Accessibility) incubate asynchronously
// in Main.qml after the first core frame instead of
// instantiating synchronously inside engine.load(), so a slow
// VM reaches a painted desktop + ticking heartbeat instead of
// blocking the GUI thread on ~10,300 lines of panel QML before
// first paint. A panel created after main.cpp's startup pass
// must still get its layer/anchors/keyboard before it maps, so
// Main.qml calls SurfaceHost.configure(win) on incubation
// ready, before flipping surfaceReady. configureWindow() is
// the one implementation; main.cpp's startup pass and the QML
// entry both call it.
class SurfaceHost : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(SurfaceHost)
    QML_SINGLETON
public:
    explicit SurfaceHost(QObject* parent = nullptr)
        : QObject(parent) {}
    Q_INVOKABLE void configure(QObject* window);
    // Damage-only frame request (gen734 paint-delivery
    // root): panel/dialog present watchdogs used hide()/
    // show() to force a first frame, unmapping the surface
    // (black frame + KWin reconfigure churn) to fix a
    // no-paint. Forcing scene damage commits a fresh
    // buffer on the next frame callback without cycling
    // the layer surface.
    Q_INVOKABLE void requestFrame(QObject* window);
    // Escalation when damage alone gets no frame back
    // (gen735: panel/core black, ageMs 435s, exposed=0):
    // a non-exposed Wayland window's render loop is
    // frame-callback driven, so queued damage may never
    // commit. Re-running the layer-shell configure
    // re-commits anchors/layer/exclusive-zone, KWin
    // answers with a fresh configure, and Qt re-exposes
    // and renders -- without hide/show unmapping the
    // surface into the black it is meant to fix.
    Q_INVOKABLE void reconfigureFrame(QObject* window);
    // Dock grown-band input mask (context-dismiss crash
    // audit Dec 23): while the Dock surface is expanded for
    // a context/stack/preview panel, only plate+panel rects
    // take input; the invisible band passes clicks through
    // to desktop/app (which dismiss via overlay owner /
    // activation). Empty list clears the mask (full surface,
    // idle Dock unchanged). Panels/menu bar never call this.
    Q_INVOKABLE void setInputRects(QObject* window,
                                   const QVariantList& rects);
    static void configureWindow(QQuickWindow* w);
    // Menu bar / Dock: flip keyboard interactivity with the
    // QML menu-open property (see surfacehost.cpp).
    static void watchMenuKeyboard(QQuickWindow* w,
                                  const char* signal,
                                  const char* property);
};
