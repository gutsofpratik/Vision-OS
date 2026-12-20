#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
class QQuickWindow;
// Layer-shell configuration for shell surfaces, extracted from
// main.cpp (Dec 20 2026 startup crash-loop): the overlay panels
// (Search/Launcher/ControlCentre/Notifications/Widgets/
// Accessibility) are no longer instantiated during engine.load()
// -- Main.qml loads each on first open via Loader, so a slow VM
// reaches a painted desktop + ticking heartbeat instead of
// blocking the GUI thread on ~6,000 lines of panel QML. A panel
// created after main.cpp's startup pass must still get its
// layer/anchors/keyboard/input-mask before it maps, so Main.qml
// calls SurfaceHost.configure(item) from Loader.onLoaded --
// the same pattern LockSurfaces uses for per-output lock
// surfaces. configureWindow() is the one implementation;
// main.cpp's startup pass and the QML entry both call it.
class SurfaceHost : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(SurfaceHost)
    QML_SINGLETON
public:
    explicit SurfaceHost(QObject* parent = nullptr)
        : QObject(parent) {}
    Q_INVOKABLE void configure(QObject* window);
    static void configureWindow(QQuickWindow* w);
    // Menu bar / Dock: flip keyboard interactivity with the
    // QML menu-open property (see surfacehost.cpp).
    static void watchMenuKeyboard(QQuickWindow* w,
                                  const char* signal,
                                  const char* property);
};
