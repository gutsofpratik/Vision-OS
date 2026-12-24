#include "locksurfaces.h"
#include <QDebug>
#include <QQuickWindow>
#ifdef GLASS_HAVE_LAYER_SHELL
#include <LayerShellQt/Window>
#endif

void LockSurfaces::configure(QObject* window) {
    auto* w = qobject_cast<QQuickWindow*>(window);
    if (!w) return;
    // Only the per-output lock surfaces (LockScreen.qml) may
    // become glass-lock Overlay surfaces; never re-role some
    // other shell window handed here by mistake.
    if (w->objectName() != QLatin1String("lock")) return;
    // Idempotent: main.cpp's startup pass also visits lock
    // surfaces; reconfiguring a mapped layer surface (scope /
    // anchors) can remap it, briefly uncovering that output.
    if (w->property("_glassConfigured").toBool()) return;
#ifdef GLASS_HAVE_LAYER_SHELL
    using LS = LayerShellQt::Window;
    auto* ls = LS::get(w);
    // batch438: the _glassConfigured latch used to be set
    // before this check, so a null layer-shell handle (or a
    // missing screen below) latched the window as configured
    // when nothing was: main.cpp then skipped its SurfaceHost
    // fallback and every retry returned early, leaving the
    // lock a plain toplevel instead of a full-output Overlay
    // surface. Latch only after full success; on failure warn
    // and stay retryable/fallback-able.
    if (!ls) {
        qWarning() << "glass-shell: no layer-shell handle for "
                      "lock surface, leaving unconfigured for "
                      "retry/fallback";
        return;
    }
    // Pin to the output this instance was created for; without
    // it every lock surface lands on the primary output and
    // secondary monitors stay exposed while locked. No screen
    // yet means not configured yet -- do not latch.
    if (!w->screen()) {
        qWarning() << "glass-shell: lock surface has no screen "
                      "to pin yet, leaving unconfigured for "
                      "retry/fallback";
        return;
    }
    ls->setScope(QStringLiteral("glass-lock"));
    ls->setLayer(LS::LayerOverlay);
    ls->setAnchors({LS::AnchorTop, LS::AnchorBottom,
                    LS::AnchorLeft, LS::AnchorRight});
    ls->setExclusiveZone(-1);
    ls->setKeyboardInteractivity(
        LS::KeyboardInteractivityExclusive);
    ls->setScreen(w->screen());
    w->setProperty("_glassConfigured", true);
#else
    // No LayerShellQt in this build: nothing was configured,
    // so do not latch -- main.cpp's SurfaceHost pass owns the
    // plain-window fallback warning for this window.
    qWarning() << "glass-shell: no LayerShellQt, lock surface "
                  "left unconfigured for plain-window fallback";
#endif
}
