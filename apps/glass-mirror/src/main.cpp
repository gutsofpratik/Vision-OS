// Glass Mirroring: KDE Connect as the Vision phone-mirroring
// app (Pratik Dec 23, 2026), on glass-ui, macOS-first, original.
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
    app.setApplicationName(QStringLiteral("glass-mirror"));
    app.setDesktopFileName(QStringLiteral("org.glassos.Mirror"));
    if (GlassResident::forwardToResident()) return 0;
    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/"));
    engine.load(QUrl(
        QStringLiteral("qrc:/GlassMirror/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    glassInstallScreenshotHook(engine);
    GlassResident::install(engine);
    return app.exec();
}
