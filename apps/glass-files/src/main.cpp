// Glass Files: Finder-like first-party file manager (skeleton).
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QUrl>
#include <QQmlContext>
#include "glassscreenshot.h"
#include "glassresident.h"
#include "glassfont.h"
#include "filesmodel.h"
#include "mimeiconprovider.h"
#include <glasspreferences.h>
int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    glassApplyVisionFont(); // selected font default, never stock
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-files"));
    app.setDesktopFileName(QStringLiteral("org.glassos.Files"));
    if (GlassResident::forwardToResident()) return 0;
    QQmlApplicationEngine engine;
    // Icon-theme mimetype artwork for file rows/Get Info;
    // FilesModel only issues URLs for names the theme has.
    engine.addImageProvider(QStringLiteral("mimeicon"),
                            new MimeIconProvider);
    // Dock Trash/Downloads pass a location: trash:// or a folder path.
    engine.rootContext()->setContextProperty(QStringLiteral("initialLocation"),
        app.arguments().size() > 1 ? app.arguments().at(1) : QString());
    engine.addImportPath(QStringLiteral("qrc:/")); // QML singletons (Theme) live in qrc qmldir

    // loadFromModule cannot see the qrc-embedded module (not installed
    // to an import path) on Qt 6.12: "contains no type named Main".
    // Load the same module resource by URL (proven on Qt 6.4 + 6.12).
    engine.load(QUrl(QStringLiteral("qrc:/GlassFiles/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    glassInstallScreenshotHook(engine);
    GlassResident::install(engine);
    return app.exec();
}
