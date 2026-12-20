// Vision shell: one Qt6/QML process, layer-shell surfaces under KWin.
#include <QDateTime>
#include <chrono>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QFileSystemWatcher>
#include <QTimer>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QUrl>
#include "glassscreenshot.h"
#include "glasswallpaper.h"
#include <QQuickWindow>
#include <QRegion>
#ifdef GLASS_HAVE_LAYER_SHELL
#include <LayerShellQt/Window>
#endif
#include <QDebug>
#include "appsmodel.h"
#include "systemcontroller.h"
#include "surfaces.h"
// Apply the surfaces.h keyboard policy to one window. Called at
// configure time (menu closed) and again whenever the menu bar /
// Dock opens or closes a menu, so those two surfaces hold
// keyboard focus only while a menu is actually open.
static void applyKeyboard(QQuickWindow* w, bool menuOpen) {
#ifdef GLASS_HAVE_LAYER_SHELL
    using LS = LayerShellQt::Window;
    auto* ls = LS::get(w);
    if (!ls) return;
    switch (ShellSurfaces::keyboardModeFor(w->objectName(), menuOpen)) {
    case ShellSurfaces::KeyboardMode::None:
        ls->setKeyboardInteractivity(LS::KeyboardInteractivityNone);
        break;
    case ShellSurfaces::KeyboardMode::OnDemand:
        ls->setKeyboardInteractivity(LS::KeyboardInteractivityOnDemand);
        break;
    case ShellSurfaces::KeyboardMode::Exclusive:
        ls->setKeyboardInteractivity(LS::KeyboardInteractivityExclusive);
        break;
    }
#else
    Q_UNUSED(w);
    Q_UNUSED(menuOpen); // plain windows take focus on click already
#endif
}
// Menu bar / Dock QML owns the open state (openMenu / contextName);
// watch its notify signal and flip keyboard interactivity with it.
// Opening also requests activation: OnDemand alone only grants
// focus on interaction, and the click that opened the menu landed
// while the surface was still None.
class MenuKeyboardWatcher : public QObject {
    Q_OBJECT
public:
    MenuKeyboardWatcher(QQuickWindow* w, const char* property)
        : QObject(w), m_window(w), m_property(property) {}
public slots:
    void changed() {
        const bool open
            = !m_window->property(m_property).toString().isEmpty();
        applyKeyboard(m_window, open);
        if (open) m_window->requestActivate();
    }
private:
    QQuickWindow* m_window;
    const char* m_property;
};
static void watchMenuKeyboard(QQuickWindow* w, const char* signal,
                              const char* property) {
    auto* watcher = new MenuKeyboardWatcher(w, property);
    QObject::connect(w, signal, watcher, SLOT(changed()));
}
// Input region for top-anchored Overlay panels (surfaces.h
// inputMaskTopInset): exclude the 28px menu-bar strip so the
// transparent top of a mapped panel can never swallow Search /
// Control Centre / clock icon clicks (Pratik Dec 20 2026: icons
// dead while a panel surface was mapped over the bar). On
// Wayland QWindow::setMask becomes the wl_surface input region;
// panel content is padded >=40px, so no painted/clickable pixel
// is cut. Re-applied on resize (CC width/height spring between
// views, banners grow with the toast stack).
static void applyInputMask(QQuickWindow* w) {
    const int inset
        = ShellSurfaces::inputMaskTopInset(w->objectName());
    if (inset <= 0) return;
    if (w->width() > 0 && w->height() > inset)
        w->setMask(QRegion(0, inset, w->width(),
                           w->height() - inset));
}
static void watchInputMask(QQuickWindow* w) {
    if (ShellSurfaces::inputMaskTopInset(w->objectName()) <= 0)
        return;
    if (w->property("_glassMaskWatched").toBool()) return;
    w->setProperty("_glassMaskWatched", true);
    QObject::connect(w, &QQuickWindow::widthChanged, w,
                     [w] { applyInputMask(w); });
    QObject::connect(w, &QQuickWindow::heightChanged, w,
                     [w] { applyInputMask(w); });
    applyInputMask(w);
}
static void configure(QQuickWindow* w) {
    // Mask first, unconditionally: it must also hold in the
    // plain-window fallback (same stacking, same dead icons).
    watchInputMask(w);
    const QString name = w->objectName();
#ifndef GLASS_HAVE_LAYER_SHELL
    // Compile/test fallback only (no Qt6 LayerShellQt on this distro):
    // surfaces stay plain windows. Not a layer-shell session.
    qWarning() << "glass-shell: no LayerShellQt, plain-window fallback for" << name;
    return;
#else
    using LS = LayerShellQt::Window;
    auto* ls = LS::get(w);
    if (!ls) return;
    ls->setScope(QStringLiteral("glass-") + name);
    if (name == QLatin1String("wallpaper")) {
        ls->setLayer(LS::LayerBackground);
        ls->setAnchors({LS::AnchorTop, LS::AnchorBottom, LS::AnchorLeft, LS::AnchorRight});
        ls->setExclusiveZone(-1);
    } else if (name == QLatin1String("stage")) {
        // Stage strip (StageStrip.qml, spec 58db874): Bottom sits
        // above the wallpaper Background but below app windows,
        // menu bar and Dock, so apps cover it like a desktop
        // widget. Single left anchor centres the 96-wide surface
        // vertically (12 inset + 84 strip, inside the glass
        // effect's Stage band at x=0); exclusive -1 centres it
        // on the full output, ignoring the menu-bar/Dock zones
        // (QML caps the strip height at Screen.height-128).
        // Keyboard None via surfaces.h: clicks must never steal
        // keys from the app. No show() below: QML visible drives
        // mapping like the panels.
        ls->setLayer(LS::LayerBottom);
        ls->setAnchors({LS::AnchorLeft});
        ls->setExclusiveZone(-1);
    } else if (name == QLatin1String("menubar")) {
        ls->setLayer(LS::LayerTop);
        ls->setAnchors({LS::AnchorTop, LS::AnchorLeft, LS::AnchorRight});
        ls->setExclusiveZone(28);
    } else if (name == QLatin1String("dock")) {
        // Settings > Desktop & Dock > Position on screen
        // (shared customize/*): anchor to the chosen edge;
        // unknown values fall back to bottom, matching Dock.qml.
        // configure() is re-run on shared-store changes (below),
        // so the Dock moves live when the row changes.
        const QString pos = GlassWallpaper::sharedGet(
            QStringLiteral("customize/desktop-dock-position-on-screen"),
            QStringLiteral("bottom")).toString();
        ls->setLayer(LS::LayerTop);
        ls->setAnchors({pos == QLatin1String("left") ? LS::AnchorLeft
                        : pos == QLatin1String("right")
                            ? LS::AnchorRight
                            : LS::AnchorBottom});
        // Autohide ON reclaims the space: windows use the full
        // edge, Dock reveals over them (mac grammar). OFF keeps
        // the 64px reservation (56px plate + 8px edge margin). Same shared key Dock.qml reads.
        const QVariant hide = GlassWallpaper::sharedGet(
            QStringLiteral(
                "customize/desktop-dock-automatically-hide-and-show-the-dock"),
            QString());
        const bool autoHide = hide.toBool()
            || hide.toString() == QLatin1String("true")
            || hide.toString() == QLatin1String("1");
        ls->setExclusiveZone(autoHide ? 0 : 64);
    } else if (name == QLatin1String("search")) {
        // Spotlight grammar: top-centred; QML pads below the menu bar.
        ls->setLayer(LS::LayerOverlay);
        ls->setAnchors({LS::AnchorTop});
        ls->setExclusiveZone(-1);
    } else if (name == QLatin1String("notifications")
               || name == QLatin1String("widgets")
               || name == QLatin1String("controlcentre")
               || name == QLatin1String("accessibility")
               || name == QLatin1String("banners")) {
        // Top-right panels/toasts. Visual offset from the screen edge and
        // menu bar is QML padding inside the surface, so no layer-shell
        // margin API is needed.
        ls->setLayer(LS::LayerOverlay);
        ls->setAnchors({LS::AnchorTop, LS::AnchorRight});
        ls->setExclusiveZone(-1);
    } else if (name == QLatin1String("lock")) {
        ls->setLayer(LS::LayerOverlay);
        ls->setAnchors({LS::AnchorTop, LS::AnchorBottom, LS::AnchorLeft, LS::AnchorRight});
        ls->setExclusiveZone(-1);
    } else {
        ls->setLayer(LS::LayerOverlay);
        ls->setAnchors({});
        ls->setExclusiveZone(-1);
    }
    // configure() re-runs for the Dock on shared-store writes;
    // honour a menu that is open right now instead of resetting
    // its keyboard mode under it.
    applyKeyboard(w, !w->property("openMenu").toString().isEmpty()
                         || !w->property("contextName")
                                 .toString().isEmpty());
#endif
}
// Watchdog heartbeat (Dec 20 2026, Pratik VMware: shell crash/
// hang -> black screen, no restart). The supervisor
// (glass-session-shell) only ever wait()ed for exit, so a shell
// whose UI thread wedged stayed alive with black/stale surfaces
// forever. A 1 s timer on the GUI thread rewrites
// $XDG_RUNTIME_DIR/glass-shell.heartbeat; if the GUI thread
// wedges the record freezes and the supervisor kills + restarts
// the shell (into the lock when locked, guard covering).
//
// Record: "<pid> <wall-epoch> <mono-ms> <phase>".
//   phase 0 starting (pre-load), 1 loaded (engine.load done),
//   2 exec (entering app.exec), 3 running (timer ticking).
// "Starting" marker (Dec 20 20:21, after update: repeatedly
// crashes black screen): the timer cannot tick until
// engine.load() returns and app.exec() runs, so a real-epoch
// write before load made a slow-but-healthy startup (all 11
// surfaces + icon index + first backdrop paints on llvmpipe)
// look wedged -- the supervisor killed it at its 20 s grace,
// restarted, killed again, forever. Pre-tick writes therefore
// carry wall-epoch 0; only the event-loop timer (phase 3)
// writes real epochs. The supervisor budgets each loading
// phase separately (an advance resets the budget) and extends
// a phase whose CPU time is still advancing, so a slow-but-
// alive shell is never killed; only a ticked shell whose
// record then freezes, or a phase stuck with CPU frozen, is.
// Staleness is judged on the supervisor's monotonic clock and
// whether this record advances -- mono-ms (steady_clock) makes
// every write distinct even within one wall second, and the
// wall epoch is kept only so an old supervisor still running
// during an in-session update can read this shell; a wall jump
// (VMware time sync/NTP) must never read as a hang.
// QSaveFile renames atomically, so the supervisor can never
// read a torn/empty heartbeat mid-write (a single empty read
// used to read as pid-mismatch = kill; missing/invalid now
// stands the watchdog down instead).
static void writeHeartbeat(int phase) {
    const QString dir
        = QString::fromLocal8Bit(qgetenv("XDG_RUNTIME_DIR"));
    if (dir.isEmpty()) return;
    const qint64 monoMs = std::chrono::duration_cast<
        std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch())
        .count();
    QSaveFile f(dir + QStringLiteral("/glass-shell.heartbeat"));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QByteArray::number(QCoreApplication::applicationPid())
                + ' '
                + QByteArray::number(phase >= 3
                      ? QDateTime::currentSecsSinceEpoch()
                      : qint64(0))
                + ' ' + QByteArray::number(monoMs)
                + ' ' + QByteArray::number(phase)
                + '\n');
        f.commit();
    }
}
int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    // The shell owns the session: closing/hiding the last QML
    // window (output unplug in a VM, surface teardown) must
    // NEVER quit the process. Qt's default
    // quitOnLastWindowClosed exited rc=0 and the supervisor
    // read a clean logout -- KWin ended with its session
    // client, black screen, no restart (Pratik VM Dec 20).
    // lockguard already sets this; the shell was missing it.
    // Logout quits explicitly (session-end marker).
    app.setQuitOnLastWindowClosed(false);
    writeHeartbeat(0); // starting: pre-load
    QTimer heartbeat;
    heartbeat.setInterval(1000);
    QObject::connect(&heartbeat, &QTimer::timeout, &app,
                     [] { writeHeartbeat(3); });
    heartbeat.start();
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-shell"));
    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/")); // QML singletons (Theme) live in qrc qmldir

    // loadFromModule cannot see the qrc-embedded module (not installed
    // to an import path) on Qt 6.12: "contains no type named Main".
    // Load the same module resource by URL (proven on Qt 6.4 + 6.12).
    engine.load(QUrl(QStringLiteral("qrc:/GlassShell/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    writeHeartbeat(1); // loaded: engine.load done, pre-exec
    glassInstallScreenshotHook(engine);
    QQuickWindow* dockWindow = nullptr;
    for (QObject* root : engine.rootObjects())
        for (QObject* child : root->children())
            if (auto* w = qobject_cast<QQuickWindow*>(child)) {
                // Per-output lock surfaces are configured by
                // LockSurfaces at creation (Main.qml Instantiator);
                // reconfiguring a mapped one can remap it and
                // briefly uncover that output.
                if (!w->property("_glassConfigured").toBool())
                    configure(w);
                const QString n = w->objectName();
                if (n == QLatin1String("dock")) dockWindow = w;
                if (n == QLatin1String("menubar"))
                    watchMenuKeyboard(w, SIGNAL(openMenuChanged()),
                                      "openMenu");
                if (n == QLatin1String("dock"))
                    watchMenuKeyboard(w, SIGNAL(contextNameChanged()),
                                      "contextName");
                if (n == QLatin1String("wallpaper") || n == QLatin1String("menubar")
                    || n == QLatin1String("dock"))
                    w->show();
            }
    // Dock position is a shared-store row: watch the store (file
    // + directory, QSettings may replace the file) and re-anchor
    // the dock surface when Settings rewrites it. Dock.qml
    // transposes its own geometry from the same key via
    // ShellPrefs; this only moves the layer surface to the edge.
    QFileSystemWatcher dockWatcher;
    const QString sharedPath = GlassWallpaper::sharedConfigPath();
    dockWatcher.addPath(QFileInfo(sharedPath).absolutePath());
    if (QFileInfo::exists(sharedPath)) dockWatcher.addPath(sharedPath);
    // Stamp + value gate (ShellPrefs' pattern): the directory
    // watch fires for every file in ~/.config/GlassOS --
    // including the shell's own glass-rects-*.json writes on
    // overlay springs -- and ungated each one re-parsed the
    // store and re-committed the layer surface mid-animation.
    // Only a real store change whose dock position actually
    // moved reconfigures anything.
    auto dockStamp = [sharedPath]() {
        const QFileInfo fi(sharedPath);
        return fi.exists()
            ? fi.size() * 1000003 + fi.lastModified()
                  .toMSecsSinceEpoch()
            : qint64(-1);
    };
    qint64 lastDockStamp = dockStamp();
    QString lastDockPos = GlassWallpaper::sharedGet(
        QStringLiteral("customize/desktop-dock-position-on-screen"),
        QStringLiteral("bottom")).toString()
        + QLatin1Char('|') + GlassWallpaper::sharedGet(
            QStringLiteral(
                "customize/desktop-dock-automatically-hide-and-show-the-dock"),
            QString()).toString();
    auto reanchorDock = [&dockWatcher, dockWindow, sharedPath,
                         dockStamp, &lastDockStamp, &lastDockPos]() {
        if (QFileInfo::exists(sharedPath)
            && !dockWatcher.files().contains(sharedPath))
            dockWatcher.addPath(sharedPath);
        const qint64 stamp = dockStamp();
        if (stamp == lastDockStamp) return;
        lastDockStamp = stamp;
        const QString pos = GlassWallpaper::sharedGet(
            QStringLiteral(
                "customize/desktop-dock-position-on-screen"),
            QStringLiteral("bottom")).toString()
            + QLatin1Char('|') + GlassWallpaper::sharedGet(
                QStringLiteral(
                    "customize/desktop-dock-automatically-hide-and-show-the-dock"),
                QString()).toString();
        if (pos == lastDockPos) return;
        lastDockPos = pos;
        if (dockWindow) configure(dockWindow);
    };
    QObject::connect(&dockWatcher, &QFileSystemWatcher::fileChanged,
                     &app, reanchorDock);
    QObject::connect(&dockWatcher,
                     &QFileSystemWatcher::directoryChanged,
                     &app, reanchorDock);
    writeHeartbeat(2); // exec: timer ticks (phase 3) from here
    return app.exec();
}
#include "main.moc"
