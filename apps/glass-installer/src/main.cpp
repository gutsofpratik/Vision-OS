// Vision Installer: first-party app on glass-ui (macOS-first, original).
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>
#include "glassscreenshot.h"
#include "glassqa.h"
#include "glassresident.h"
#include "glassfont.h"
#include "backend.h"
#include <glasspreferences.h>
int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    glassApplyVisionFont(); // selected font default, never stock
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-installer"));
    app.setDesktopFileName(QStringLiteral("org.glassos.Installer"));
    if (GlassResident::forwardToResident()) return 0;
    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/")); // QML singletons (Theme) live in qrc qmldir
    // Dev render hook (with GLASS_SCREENSHOT): jump straight to a
    // step so every installer screen can be rendered offscreen.
    // batch481: armed only offscreen -- leaked env must never
    // preselect a step/target disk in the real installer.
    bool shotOk = false;
    const int shotStep = qEnvironmentVariableIntValue("GLASS_SHOT_STEP", &shotOk);
    if (glassQaHooksArmed() && shotOk && shotStep >= 0 && shotStep <= 7)
        engine.rootContext()->setContextProperty(QStringLiteral("shotStep"), shotStep);
    // No dry-run/preview, no typed confirmation (Pratik, Dec 20).
    const QString shotDisk = qEnvironmentVariable("GLASS_SHOT_DISK");
    if (glassQaHooksArmed() && !shotDisk.isEmpty())
        engine.rootContext()->setContextProperty(QStringLiteral("shotDisk"), shotDisk);
    // Load the qrc-embedded module by URL (see glass-calculator: loadFromModule
    // cannot see it on Qt 6.12; URL load is proven on Qt 6.4 + 6.12).
    engine.load(QUrl(QStringLiteral("qrc:/GlassInstaller/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    glassInstallScreenshotHook(engine);
    GlassResident::install(engine);
    return app.exec();
}
