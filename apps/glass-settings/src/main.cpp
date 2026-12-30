// Glass Settings: System-Settings-like first-party settings (skeleton).
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QQmlIncubationController>
#include <QTimer>
#include <QUrl>
#include "glassscreenshot.h"
#include "glassresident.h"
#include "glassfont.h"
#include "settingsbackend.h"
#include <glasspreferences.h>
int main(int argc, char* argv[]) {
    // Open-lag profiling (Dec 23 round 2): GLASS_SETTINGS_TIMING=1
    // logs process start -> QML load -> first frame swapped, so
    // shell paint can be separated from pane-content paint.
    QElapsedTimer clock;
    clock.start();
    const bool timing = qEnvironmentVariableIsSet("GLASS_SETTINGS_TIMING");
    QGuiApplication app(argc, argv);
    glassApplyVisionFont(); // selected font default, never stock
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-settings"));
    app.setDesktopFileName(QStringLiteral("org.glassos.Settings"));
    if (timing)
        qWarning("settings-timing app-created %lld ms",
                 (long long)clock.elapsed());
    if (GlassResident::forwardToResident()) return 0;
    QQmlApplicationEngine engine;
    // Wanted-pane Loader is asynchronous (Main.qml); async
    // incubation only progresses when a controller ticks it
    // or an exposed window drives it. Before first expose
    // (slow/occluded first frame) nothing ticked it, so the
    // pane sat uncreated behind the spinner = late open.
    // Same bounded-slice controller the shell uses
    // (shell/src/main.cpp gen745); timer runs only while
    // objects incubate.
    struct SettingsIncubationController
            : QQmlIncubationController {
        QTimer timer;
        SettingsIncubationController() {
            // Yield to input between slices, without an extra frame of idle time.
            timer.setInterval(4);
            QObject::connect(&timer, &QTimer::timeout,
                [this] {
                    if (incubatingObjectCount() > 0)
                        incubateFor(4);
                    else
                        timer.stop();
                });
        }
        void incubatingObjectCountChanged(int count)
                override {
            if (count > 0 && !timer.isActive())
                timer.start();
        }
    };
    SettingsIncubationController incubationController;
    engine.setIncubationController(&incubationController);
    engine.addImportPath(QStringLiteral("qrc:/")); // QML singletons (Theme) live in qrc qmldir

    // loadFromModule cannot see the qrc-embedded module (not installed
    // to an import path) on Qt 6.12: "contains no type named Main".
    // Load the same module resource by URL (proven on Qt 6.4 + 6.12).
    engine.load(QUrl(QStringLiteral("qrc:/GlassSettings/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    if (timing) {
        qWarning("settings-timing qml-loaded %lld ms",
                 (long long)clock.elapsed());
        if (auto* win = qobject_cast<QQuickWindow*>(
                engine.rootObjects().first())) {
            QObject::connect(win, &QQuickWindow::frameSwapped, win,
                             [&clock] {
                                 static bool once = false;
                                 if (once) return;
                                 once = true;
                                 qWarning("settings-timing first-frame "
                                          "%lld ms",
                                          (long long)clock.elapsed());
                             });
        }
    }
    glassInstallScreenshotHook(engine);
    GlassResident::install(engine);
    return app.exec();
}
