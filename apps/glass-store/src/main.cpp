// Glass Store: first-party skeleton on glass-ui (macOS-first, original).
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QUrl>
#include <QProcessEnvironment>
#include "glassscreenshot.h"
#include "glassresident.h"
#include "glassfont.h"
#include "backend.h"
#include <glasspreferences.h>
int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    glassApplyVisionFont(); // selected font default, never stock
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-store"));
    app.setDesktopFileName(QStringLiteral("org.glassos.Store"));
    if (GlassResident::forwardToResident()) return 0;
    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/")); // QML singletons (Theme) live in qrc qmldir

    // loadFromModule cannot see the qrc-embedded module (not installed
    // to an import path) on Qt 6.12: "contains no type named Main".
    // Load the same module resource by URL (proven on Qt 6.4 + 6.12).
    engine.load(QUrl(QStringLiteral("qrc:/GlassStore/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    // Dev/QA hook: GLASS_STORE_PAGE=system|updates|... opens that page
    // (used for offscreen screenshots; no effect when unset).
    const QString page = QProcessEnvironment::systemEnvironment()
                             .value(QStringLiteral("GLASS_STORE_PAGE"));
    if (!page.isEmpty())
        engine.rootObjects().first()->setProperty("page", page);
    glassInstallScreenshotHook(engine);
    GlassResident::install(engine);
    return app.exec();
}
