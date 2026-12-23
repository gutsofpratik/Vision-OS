// Glass Presentation: first-party app on glass-ui (macOS-first, original).
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QUrl>
#include "glassscreenshot.h"
#include "glassresident.h"
#include "glassfont.h"
#include "backend.h"
#include <glasspreferences.h>
int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    glassApplyVisionFont(); // selected font default, never stock
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-presentation"));
    app.setDesktopFileName(QStringLiteral("org.glassos.Presentation"));
    if (GlassResident::forwardToResident()) return 0;
    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/")); // QML singletons (Theme) live in qrc qmldir
    // Load the qrc-embedded module by URL (see glass-calculator: loadFromModule
    // cannot see it on Qt 6.12; URL load is proven on Qt 6.4 + 6.12).
    engine.load(QUrl(QStringLiteral("qrc:/GlassPresentation/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    glassInstallScreenshotHook(engine);
    GlassResident::install(engine);
    return app.exec();
}
