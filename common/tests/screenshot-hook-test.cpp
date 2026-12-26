// Security batch481: the GLASS_SCREENSHOT dev hook must be inert
// on a real (non-offscreen) platform even when the env var leaked
// into the session, and must never write through a planted
// symlink. Watchdog exit 42 = hook stayed inert (app still
// running); the hook itself exits 0 (saved) / 2 (nothing saved).
#include "glassscreenshot.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QTimer>
int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;
    engine.loadData(QByteArrayLiteral(
        "import QtQuick\nimport QtQuick.Window\n"
        "Window { visible: true; width: 200; height: 100; color: \"red\" }\n"));
    if (engine.rootObjects().isEmpty()) return 3;
    glassInstallScreenshotHook(engine);
    QTimer::singleShot(3000, &app, [] { QGuiApplication::exit(42); });
    return app.exec();
}
