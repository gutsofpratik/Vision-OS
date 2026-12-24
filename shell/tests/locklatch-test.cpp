// batch438 harness: LockSurfaces::configure must not latch
// _glassConfigured before the layer surface is actually
// configured. main.cpp's startup pass skips every latched
// window, so a latch set on failure (no LayerShellQt handle,
// no screen to pin) permanently blocks both a retry and the
// SurfaceHost fallback -- the lock window stays a plain
// toplevel instead of a full-output Overlay surface.
// Built without GLASS_HAVE_LAYER_SHELL (see run script), so
// configure() can never succeed here: the latch must stay
// unset and the window must remain retryable/fallback-able.
#include "locksurfaces.h"
#include <QGuiApplication>
#include <QQuickWindow>
#include <cstdio>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    std::printf("%s %s\n", cond ? "PASS" : "FAIL", what);
    if (!cond) ++failures;
}
static bool latched(QObject* w) {
    return w->property("_glassConfigured").toBool();
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    LockSurfaces surfaces;

    QQuickWindow lock;
    lock.setObjectName(QStringLiteral("lock"));
    surfaces.configure(&lock);
    expect(!latched(&lock),
           "failed configure does not latch _glassConfigured");
    surfaces.configure(&lock);
    expect(!latched(&lock),
           "retry after failed configure stays unlatched");

    QQuickWindow dock;
    dock.setObjectName(QStringLiteral("dock"));
    surfaces.configure(&dock);
    expect(!latched(&dock),
           "non-lock window is refused, never latched");

    QObject plain;
    surfaces.configure(nullptr);
    surfaces.configure(&plain);
    expect(!latched(&plain), "null/non-window input is inert");

    QQuickWindow done;
    done.setObjectName(QStringLiteral("lock"));
    done.setProperty("_glassConfigured", true);
    surfaces.configure(&done);
    expect(latched(&done),
           "already-configured lock surface stays latched");

    std::printf("%s (%d failure(s), %d checks)\n",
                failures ? "FAILURES" : "ALL PASS", failures,
                checks);
    return failures ? 1 : 0;
}
