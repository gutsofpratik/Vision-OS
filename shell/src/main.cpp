// Vision shell: one Qt6/QML process, layer-shell surfaces under KWin.
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QUrl>
#include "glassscreenshot.h"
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
        ls->setLayer(LS::LayerTop);
        ls->setAnchors({LS::AnchorBottom});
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
    for (QObject* root : engine.rootObjects())
        for (QObject* child : root->children())
            if (auto* w = qobject_cast<QQuickWindow*>(child)) {
                configure(w);
                const QString n = w->objectName();
                if (n == QLatin1String("wallpaper") || n == QLatin1String("menubar")
                    || n == QLatin1String("dock"))
                    w->show();
            }
    return app.exec();
}
