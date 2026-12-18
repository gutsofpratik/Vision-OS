// Glass Settings: System-Settings-like first-party settings (skeleton).
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QUrl>
#include "glassscreenshot.h"
#include "settingsbackend.h"
#include <glasspreferences.h>
int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-settings"));
    app.setDesktopFileName(QStringLiteral("org.glassos.Settings"));
    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/")); // QML singletons (Theme) live in qrc qmldir

    // loadFromModule cannot see the qrc-embedded module (not installed
    // to an import path) on Qt 6.12: "contains no type named Main".
    // Load the same module resource by URL (proven on Qt 6.4 + 6.12).
    engine.load(QUrl(QStringLiteral("qrc:/GlassSettings/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    glassInstallScreenshotHook(engine);
    return app.exec();
}
