// Vision Installer: first-party app on glass-ui (macOS-first, original).
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>
#include "glassscreenshot.h"
#include "backend.h"
#include <glasspreferences.h>
int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-installer"));
    app.setDesktopFileName(QStringLiteral("org.glassos.Installer"));
    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/")); // QML singletons (Theme) live in qrc qmldir
    // Dev render hook (with GLASS_SCREENSHOT): jump straight to a
    // step so every installer screen can be rendered offscreen.
    // Inert unless the env vars are set; never set in production.
    bool shotOk = false;
    const int shotStep = qEnvironmentVariableIntValue("GLASS_SHOT_STEP", &shotOk);
    if (shotOk && shotStep >= 0 && shotStep <= 7)
        engine.rootContext()->setContextProperty(QStringLiteral("shotStep"), shotStep);
    // Preview (write-nothing) mode is a dev/QA opt-in only; the
    // production installer never exposes it and always requires
    // the typed ERASE confirmation.
    if (qEnvironmentVariableIsSet("GLASS_INSTALLER_PREVIEW"))
        engine.rootContext()->setContextProperty(
            QStringLiteral("previewMode"), true);
    const QString shotDisk = qEnvironmentVariable("GLASS_SHOT_DISK");
    if (!shotDisk.isEmpty())
        engine.rootContext()->setContextProperty(QStringLiteral("shotDisk"), shotDisk);
    // Load the qrc-embedded module by URL (see glass-calculator: loadFromModule
    // cannot see it on Qt 6.12; URL load is proven on Qt 6.4 + 6.12).
    engine.load(QUrl(QStringLiteral("qrc:/GlassInstaller/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    glassInstallScreenshotHook(engine);
    return app.exec();
}
