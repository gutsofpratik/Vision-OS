#pragma once
// Dev screenshot hook: GLASS_SCREENSHOT=/path/out.png renders the app's
// root window(s) to PNG after a short settle delay, then quits.
// Used by scripts/screenshots.sh with QT_QPA_PLATFORM=offscreen to
// visually QA shell + apps without a compositor. Inert when unset.
// Multiple root windows (glass-shell surfaces) save as out-<objectName>.png.
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QQuickWindow>
#include <QSharedPointer>
#include <QTimer>
#include <QtCore/qglobal.h>
#include "glassqa.h"
#include <sys/stat.h>

inline void glassInstallScreenshotHook(QQmlApplicationEngine& engine) {
    const QString path = QString::fromLocal8Bit(qgetenv("GLASS_SCREENSHOT"));
    // batch481: offscreen QA only; leaked env in a real session
    // must not grab windows, write the env path, or exit the app.
    if (path.isEmpty() || !glassQaHooksArmed()) return;
    auto* timer = new QTimer(&engine);
    timer->setSingleShot(true);
    timer->setInterval(900); // let bindings/layout settle
    QObject::connect(timer, &QTimer::timeout, &engine, [&engine, path] {
        // Stage 1: force-show (shell surfaces); stage 2 grabs after settle.
        for (QObject* root : engine.rootObjects()) {
            // Recursive: PanelHost panels are Loader items
            // below the root, not direct children (Dec 22
            // panel rebuild) -- direct-children only missed
            // every panel surface in QA shots.
            QList<QQuickWindow*> ws;
            if (auto* w = qobject_cast<QQuickWindow*>(root)) ws << w;
            for (auto* w : root->findChildren<QQuickWindow*>())
                if (!ws.contains(w)) ws << w;
            for (QQuickWindow* w : ws) {
                if (w->width() <= 0) w->setWidth(1280);
                if (w->height() <= 0) w->setHeight(800);
                w->show();
            }
        }
        QTimer::singleShot(350, &engine, [&engine, path] {
        auto saved = QSharedPointer<int>::create(0);
        auto pending = QSharedPointer<int>::create(0);
        for (QObject* root : engine.rootObjects()) {
            QList<QQuickWindow*> windows;
            if (auto* w = qobject_cast<QQuickWindow*>(root)) windows << w;
            for (auto* w : root->findChildren<QQuickWindow*>())
                if (!windows.contains(w)) windows << w;
            for (QQuickWindow* w : windows) {
                QString out = path;
                // batch481: objectName is QML-set; never let it
                // traverse out of the requested directory.
                const QString name = w->objectName();
                if (windows.size() > 1 && !name.isEmpty()
                    && !name.contains('/') && !name.contains("..")) {
                    const int dot = path.lastIndexOf('.');
                    out = (dot > 0 ? path.left(dot) : path)
                        + '-' + name + ".png";
                }
                ++(*pending);
                auto result = w->contentItem()->grabToImage(w->size());
                QObject::connect(result.data(), &QQuickItemGrabResult::ready, &engine,
                                 [result, out, saved, pending] {
                    // batch481: saveToFile follows symlinks -- a
                    // planted link at the QA path overwrote its
                    // target. Existing non-regular entries refuse.
                    struct stat st {};
                    const bool planted =
                        ::lstat(out.toLocal8Bit().constData(), &st) == 0
                        && !S_ISREG(st.st_mode);
                    if (!planted && result->saveToFile(out)) ++(*saved);
                    if (--(*pending) == 0) {
                        qInfo("glass-screenshot: saved %d window(s)", *saved);
                        QGuiApplication::exit(*saved > 0 ? 0 : 2);
                    }
                });
            }
        }
        if (*pending == 0) {
            qWarning("glass-screenshot: no visible root window to grab");
            QGuiApplication::exit(2);
        }
        });
    });
    timer->start();
}
