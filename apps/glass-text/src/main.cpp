// Glass Text Editor: first-party skeleton on glass-ui (macOS-first, original).
#include <QApplication> // Widgets app: QPrintDialog needs it
#include <QQmlApplicationEngine>
#include <QUrl>
#include "glassscreenshot.h"
#include "glassresident.h"
#include "glassfont.h"
#include "backend.h"
#include <glasspreferences.h>
int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    glassApplyVisionFont(); // selected font default, never stock
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-text"));
    app.setDesktopFileName(QStringLiteral("org.glassos.TextEditor"));
    if (GlassResident::forwardToResident()) return 0;
    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/")); // QML singletons (Theme) live in qrc qmldir

    // loadFromModule cannot see the qrc-embedded module (not installed
    // to an import path) on Qt 6.12: "contains no type named Main".
    // Load the same module resource by URL (proven on Qt 6.4 + 6.12).
    engine.load(QUrl(QStringLiteral("qrc:/GlassTextEditor/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    glassInstallScreenshotHook(engine);
    GlassResident::install(engine);
    return app.exec();
}
