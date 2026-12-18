// Vision shell: one Qt6/QML process, layer-shell surfaces under KWin.
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QUrl>
#include "glassscreenshot.h"
#include "glasswallpaper.h"
#include <QQuickWindow>
#ifdef GLASS_HAVE_LAYER_SHELL
#include <LayerShellQt/Window>
#endif
#include <QDebug>
#include "appsmodel.h"
#include "systemcontroller.h"
static void configure(QQuickWindow* w) {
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
        ls->setKeyboardInteractivity(LS::KeyboardInteractivityNone);
    } else if (name == QLatin1String("menubar")) {
        ls->setLayer(LS::LayerTop);
        ls->setAnchors({LS::AnchorTop, LS::AnchorLeft, LS::AnchorRight});
        ls->setExclusiveZone(28);
        ls->setKeyboardInteractivity(LS::KeyboardInteractivityNone);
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
        ls->setExclusiveZone(76);
        ls->setKeyboardInteractivity(LS::KeyboardInteractivityNone);
    } else if (name == QLatin1String("search")) {
        // Spotlight grammar: top-centred; QML pads below the menu bar.
        ls->setLayer(LS::LayerOverlay);
        ls->setAnchors({LS::AnchorTop});
        ls->setExclusiveZone(-1);
        ls->setKeyboardInteractivity(LS::KeyboardInteractivityOnDemand);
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
        ls->setKeyboardInteractivity(name == QLatin1String("banners")
            ? LS::KeyboardInteractivityNone
            : LS::KeyboardInteractivityOnDemand);
    } else if (name == QLatin1String("lock")) {
        ls->setLayer(LS::LayerOverlay);
        ls->setAnchors({LS::AnchorTop, LS::AnchorBottom, LS::AnchorLeft, LS::AnchorRight});
        ls->setExclusiveZone(-1);
        ls->setKeyboardInteractivity(LS::KeyboardInteractivityExclusive);
    } else {
        ls->setLayer(LS::LayerOverlay);
        ls->setAnchors({});
        ls->setExclusiveZone(-1);
        ls->setKeyboardInteractivity(LS::KeyboardInteractivityOnDemand);
    }
#endif
}
int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-shell"));
    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/")); // QML singletons (Theme) live in qrc qmldir

    // loadFromModule cannot see the qrc-embedded module (not installed
    // to an import path) on Qt 6.12: "contains no type named Main".
    // Load the same module resource by URL (proven on Qt 6.4 + 6.12).
    engine.load(QUrl(QStringLiteral("qrc:/GlassShell/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    glassInstallScreenshotHook(engine);
    QQuickWindow* dockWindow = nullptr;
    for (QObject* root : engine.rootObjects())
        for (QObject* child : root->children())
            if (auto* w = qobject_cast<QQuickWindow*>(child)) {
                configure(w);
                const QString n = w->objectName();
                if (n == QLatin1String("dock")) dockWindow = w;
                if (n == QLatin1String("wallpaper") || n == QLatin1String("menubar")
                    || n == QLatin1String("dock"))
                    w->show();
            }
    // Dock position is a shared-store row: watch the store (file
    // + directory, QSettings may replace the file) and re-anchor
    // the dock surface when Settings rewrites it. Dock.qml
    // transposes its own geometry from the same key via
    // ShellPrefs; this only moves the layer surface to the edge.
    QFileSystemWatcher dockWatcher;
    const QString sharedPath = GlassWallpaper::sharedConfigPath();
    dockWatcher.addPath(QFileInfo(sharedPath).absolutePath());
    if (QFileInfo::exists(sharedPath)) dockWatcher.addPath(sharedPath);
    auto reanchorDock = [&dockWatcher, dockWindow, sharedPath]() {
        if (QFileInfo::exists(sharedPath)
            && !dockWatcher.files().contains(sharedPath))
            dockWatcher.addPath(sharedPath);
        if (dockWindow) configure(dockWindow);
    };
    QObject::connect(&dockWatcher, &QFileSystemWatcher::fileChanged,
                     &app, reanchorDock);
    QObject::connect(&dockWatcher,
                     &QFileSystemWatcher::directoryChanged,
                     &app, reanchorDock);
    return app.exec();
}
