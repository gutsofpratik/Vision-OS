#include "locksurfaces.h"
#include <QQuickWindow>
#ifdef GLASS_HAVE_LAYER_SHELL
#include <LayerShellQt/Window>
#endif

void LockSurfaces::configure(QObject* window) {
    auto* w = qobject_cast<QQuickWindow*>(window);
    if (!w) return;
    // Idempotent: main.cpp's startup pass also visits lock
    // surfaces; reconfiguring a mapped layer surface (scope /
    // anchors) can remap it, briefly uncovering that output.
    if (w->property("_glassConfigured").toBool()) return;
    w->setProperty("_glassConfigured", true);
#ifdef GLASS_HAVE_LAYER_SHELL
    using LS = LayerShellQt::Window;
    auto* ls = LS::get(w);
    if (!ls) return;
    ls->setScope(QStringLiteral("glass-lock"));
    ls->setLayer(LS::LayerOverlay);
    ls->setAnchors({LS::AnchorTop, LS::AnchorBottom,
                    LS::AnchorLeft, LS::AnchorRight});
    ls->setExclusiveZone(-1);
    ls->setKeyboardInteractivity(
        LS::KeyboardInteractivityExclusive);
    // Pin to the output this instance was created for; without
    // it every lock surface lands on the primary output and
    // secondary monitors stay exposed while locked.
    if (w->screen()) ls->setScreen(w->screen());
#endif
}
