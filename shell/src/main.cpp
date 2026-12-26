// Vision shell: one Qt6/QML process, layer-shell surfaces under KWin.
#include <QDateTime>
#include <chrono>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QFileSystemWatcher>
#include <QTimer>
#include <QGuiApplication>
#include <QDir>
#include <QQmlApplicationEngine>
#include <QUrl>
#include "glassscreenshot.h"
#include "glassfont.h"
#include "glasswallpaper.h"
#include <QQuickWindow>
#include <QQuickItem>
#include <vector>
#include <QRegion>
#ifdef GLASS_HAVE_LAYER_SHELL
#include <LayerShellQt/Window>
#endif
#include <QDebug>
#include <QMutex>
#include <atomic>
#include <thread>
#include "appsmodel.h"
#include "focusedapp.h"
#include "systemcontroller.h"
#include "surfacehost.h"
#include "paneldata.h"
#include "compatguard.h"
#include <QQmlComponent>
#include <QQmlContext>
#include <QProcess>
#include "lockstate.h"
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
// Lane A (Dec 20 23:20): a bounded ticker thread re-writes
// the CURRENT phase every 500 ms during load (mono-ms keeps
// advancing, proving the process alive without faking a
// tick), and panels/Apps-scan no longer block load at all.
static std::atomic<int> heartbeatPhase{0};
static void writeHeartbeat(int phase) {
    // GUI timer + startup ticker can write in the same
    // instant; serialise, and never let the phase regress
    // (a ticker write racing the phase-1/2/3 writes must not
    // rewind the supervisor's phase budget).
    static QMutex mutex;
    QMutexLocker lock(&mutex);
    if (phase < heartbeatPhase.load())
        phase = heartbeatPhase.load();
    else
        heartbeatPhase.store(phase);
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
// Degraded-fallback actions (see Main.qml load failure
// in main): terminal + supervisor restart, nothing else.
class FallbackActions : public QObject {
    Q_OBJECT
public slots:
    void openTerminal() {
        QProcess::startDetached(
            QStringLiteral("/usr/bin/konsole"), {});
    }
    void restartShell() { QCoreApplication::exit(1); }
};
int main(int argc, char* argv[]) {
    // Lane H Dec 22 gen649 VM measured: llvmpipe threads
    // 36 s CPU + QSGRend 30 s + main 86 s in 5.5 min, RSS
    // 512 MB, CC panel never mapped -- GL-on-CPU rendering
    // of every layer-shell surface starves panel loads.
    // On VM/software drivers use Qt's software RHI backend
    // (raster 2D, no llvmpipe pool/textures); real GPUs
    // keep GL. GLASS_CANVAS_BACKDROP=1 forces GL only
    // under the test harness (security batch581: leaked
    // session env must not lift the software-GL safety
    // floor), an explicit QT_QUICK_BACKEND always wins.
    if (qgetenv("QT_QUICK_BACKEND").isEmpty()
            && !(qgetenv("GLASS_SHELL_TEST_HARNESS") == "1"
                 && qgetenv("GLASS_CANVAS_BACKDROP") == "1")) {
        bool vm = qgetenv("LIBGL_ALWAYS_SOFTWARE") == "1";
        static const QStringList vmDrivers{
            QStringLiteral("vmwgfx"), QStringLiteral("bochs-drm"),
            QStringLiteral("virtio-pci"),
            QStringLiteral("simpledrm"),
            QStringLiteral("vboxvideo"), QStringLiteral("qxl"),
            QStringLiteral("cirrus")};
        const QDir drm(QStringLiteral("/sys/class/drm"));
        for (const QString& card : drm.entryList(
                 {QStringLiteral("card[0-9]*")},
                 QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (card.contains(QLatin1Char('-'))) continue;
            const QString drv = QFileInfo(drm.filePath(
                card + QStringLiteral("/device/driver")))
                .symLinkTarget();
            if (vmDrivers.contains(QFileInfo(drv).fileName()))
                vm = true;
        }
        if (vm) qputenv("QT_QUICK_BACKEND", "software");
    }
    QGuiApplication app(argc, argv);
    // Compat guard epoch: a restart-needed marker newer
    // than this shell means the core stack changed under
    // the running session (compatguard.h).
    qputenv("GLASS_SHELL_START_MS",
            QByteArray::number(
                QDateTime::currentMSecsSinceEpoch()));
    glassApplyVisionFont(); // selected font default, never stock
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
    // Startup heartbeat ticker (Dec 20 23:20 lane A): during
    // engine.load() the GUI thread cannot tick, so the record
    // froze for the whole load and only phase budgets/CPU
    // extension stood between a slow VM and a kill/restart
    // loop. This thread re-writes the current phase every
    // 500 ms (mono-ms advances = process alive, epoch stays
    // 0 = not ticked, phase never faked) until the GUI timer
    // has ticked 3 times. Bounded at 180 s: a load wedged
    // past that stops advancing and the supervisor's phase
    // budget/CPU-frozen rule restarts it as before. After
    // handover only the GUI timer writes, so a wedged GUI
    // still freezes the record and is hang-killed.
    std::atomic<bool> guiAlive{false};
    std::thread startupTicker([&guiAlive] {
        for (int i = 0; i < 360 && !guiAlive.load(); ++i) {
            writeHeartbeat(heartbeatPhase.load());
            std::this_thread::sleep_for(
                std::chrono::milliseconds(500));
        }
    });
    QTimer heartbeat;
    heartbeat.setInterval(1000);
    int guiTicks = 0;
    QObject::connect(&heartbeat, &QTimer::timeout, &app,
                     [&guiAlive, &guiTicks] {
                         writeHeartbeat(3);
                         if (++guiTicks >= 3) guiAlive.store(true);
                     });
    heartbeat.start();
    QObject::connect(&app, &QCoreApplication::aboutToQuit,
                     &app, [&guiAlive] { guiAlive.store(true); });
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-shell"));
    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/")); // QML singletons (Theme) live in qrc qmldir

    // loadFromModule cannot see the qrc-embedded module (not installed
    // to an import path) on Qt 6.12: "contains no type named Main".
    // Load the same module resource by URL (proven on Qt 6.4 + 6.12).
    engine.load(QUrl(QStringLiteral("qrc:/GlassShell/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        // QML isolation floor (Dec 26 2026 compat): one
        // broken panel/import after a Qt/KWin bump used
        // to kill the whole shell (all panels instantiate
        // directly in Main.qml -- Loader-created panel
        // windows never presented in the VM, Dec 23, so
        // per-panel Loaders are not the fix). Degrade to
        // a minimal inline-QML surface instead: no
        // GlassShell types, mouse/input alive, terminal
        // + shell-restart actions, supervisor heartbeat
        // keeps ticking. While locked it is a plain
        // black cover (lockguard also covers); it never
        // exposes the desktop or an unlock path.
        qWarning() << "glass-shell: Main.qml failed to load;"
                      " starting degraded fallback surface";
        const bool locked = GlassLock::markerApplies(
            GlassLock::readMarker(),
            GlassLock::currentSession());
        auto* actions = new FallbackActions;
        actions->setParent(&app);
        engine.rootContext()->setContextProperty(
            QStringLiteral("Fallback"), actions);
        engine.rootContext()->setContextProperty(
            QStringLiteral("fallbackLocked"), locked);
        QQmlComponent fallback(&engine);
        fallback.setData(QByteArrayLiteral(R"QML(
import QtQuick
import QtQuick.Window
Window {
    objectName: fallbackLocked ? "systemdialog" : "menubar"
    visible: true
    width: 1600; height: fallbackLocked ? 1000 : 64
    color: fallbackLocked ? "black" : "#1c1c1e"
    Row {
        anchors.centerIn: parent
        spacing: 24
        visible: !fallbackLocked
        Text { color: "white"; font.pixelSize: 15
               text: "Vision shell degraded after an update. "
                   + "Restart the computer to apply it." }
        Text { color: "#0a84ff"; font.pixelSize: 15
               text: "Open Terminal"
               MouseArea { anchors.fill: parent
                   onClicked: Fallback.openTerminal() } }
        Text { color: "#0a84ff"; font.pixelSize: 15
               text: "Retry Shell"
               MouseArea { anchors.fill: parent
                   onClicked: Fallback.restartShell() } }
    }
}
)QML"), QUrl(QStringLiteral("qrc:/GlassShell/qml/Fallback.qml")));
        QObject* fb = fallback.create();
        if (!fb) {
            qWarning() << "glass-shell: fallback surface"
                          " failed too" << fallback.errors();
            guiAlive.store(true);
            startupTicker.join();
            return 1;
        }
        fb->setParent(&app);
        if (auto* w = qobject_cast<QQuickWindow*>(fb)) {
            SurfaceHost::configureWindow(w);
            w->show();
        }
        writeHeartbeat(1);
        writeHeartbeat(2);
        const int rc = app.exec();
        guiAlive.store(true);
        if (startupTicker.joinable()) startupTicker.join();
        return rc;
    }
    writeHeartbeat(1); // loaded: engine.load done, pre-exec
    glassInstallScreenshotHook(engine);
    QQuickWindow* dockWindow = nullptr;
    QQuickWindow* wallpaperWindow = nullptr;
    QQuickWindow* menubarWindow = nullptr;
    QQuickWindow* stageWindow = nullptr;
    for (QObject* root : engine.rootObjects())
        for (QObject* child : root->children())
            if (auto* w = qobject_cast<QQuickWindow*>(child)) {
                // Per-output lock surfaces are configured by
                // LockSurfaces at creation (Main.qml Instantiator);
                // reconfiguring a mapped one can remap it and
                // briefly uncover that output.
                if (!w->property("_glassConfigured").toBool())
                    SurfaceHost::configureWindow(w);
                const QString n = w->objectName();
                if (n == QLatin1String("dock")) dockWindow = w;
                if (n == QLatin1String("wallpaper"))
                    wallpaperWindow = w;
                if (n == QLatin1String("menubar"))
                    menubarWindow = w;
                if (n == QLatin1String("stage")) {
                    stageWindow = w;
                    // Batch732 F3: keyboard only while the
                    // Stage context menu / ring is up.
                    SurfaceHost::watchMenuKeyboard(
                        w, SIGNAL(keyboardHoldChanged()),
                        "keyboardHold");
                }
                if (n == QLatin1String("menubar"))
                    SurfaceHost::watchMenuKeyboard(w, SIGNAL(openMenuChanged()),
                                      "openMenu");
                if (n == QLatin1String("dock"))
                    // keyboardHold, not contextName: Dock defers the
                    // keyboard flip until its exit fade ends
                    // (context-dismiss crash audit Dec 23).
                    SurfaceHost::watchMenuKeyboard(w, SIGNAL(keyboardHoldChanged()),
                                      "keyboardHold");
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
    auto reanchorDock = [&dockWatcher, dockWindow, stageWindow, sharedPath,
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
        if (dockWindow) SurfaceHost::configureWindow(dockWindow);
        // Batch732 F5: Stage re-anchors opposite a left Dock.
        if (stageWindow) SurfaceHost::configureWindow(stageWindow);
    };
    QObject::connect(&dockWatcher, &QFileSystemWatcher::fileChanged,
                     &app, reanchorDock);
    QObject::connect(&dockWatcher,
                     &QFileSystemWatcher::directoryChanged,
                     &app, reanchorDock);
    // Present watch (panel rebuild Dec 22; black-on-app-
    // close; black-desktop P0 Dec 25 QEMU gen726.1/727.1:
    // desktop black ~60-120 s after Terminal+desktop click,
    // after VT-switch return, and ~2 min after login, with
    // glass-shell + kwin alive, no coredump, kwin idle-
    // spinning; shell restart recovered). The old watch
    // proved only the menubar, on a 30 s tick checked the
    // NEXT tick, and reset forever while the menubar was
    // not exposed (654588c) -- a black wallpaper/output
    // under a swapping menubar, and the nothing-exposed
    // VT-return state, were both invisible to it forever.
    // Now every core surface (wallpaper/menubar/dock) is
    // tracked: no frameSwapped for kPresentStaleMs earns a
    // proof update() (update() swaps even with an unchanged
    // scene); no swap within kPresentProofDeadlineMs of the
    // proof is a stall. Stalls remap the core surfaces with
    // forced full damage (a bare hide/show of an unchanged
    // software-backend scene can remap to black); the third
    // consecutive stall exit(1)s for the supervisor restart
    // that recovered the guest by hand. Nothing exposed for
    // kPresentNoneExposedGraceMs with no fullscreen app is
    // the VT-return shape: remap only, never restart on
    // that signal alone (overview/fullscreen hide surfaces
    // legitimately). Never while locked. State is mirrored
    // to $XDG_RUNTIME_DIR/glass-shell.present every tick so
    // a TTY can read per-surface frame age/exposure when
    // the journal is unusable (gen726.1 guest).
    struct CoreSurface {
        QQuickWindow* w;
        const char* name;
        std::atomic<qint64> lastFrameMs{0};
        std::atomic<bool> everSwapped{false};
        qint64 proofMs = 0;
    };
    auto monoMsNow = [] {
        return std::chrono::duration_cast<
            std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    // Heap-held: frameSwapped (render thread, direct) writes
    // lastFrameMs for the process lifetime.
    auto* coreSurfaces = new std::vector<CoreSurface*>();
    auto addCore = [&](QQuickWindow* w, const char* name) {
        if (!w) return;
        auto* cs = new CoreSurface{w, name};
        cs->lastFrameMs.store(monoMsNow());
        coreSurfaces->push_back(cs);
        QObject::connect(w, &QQuickWindow::frameSwapped, &app,
            [cs, monoMsNow] {
                cs->everSwapped.store(true);
                cs->lastFrameMs.store(monoMsNow());
            }, Qt::DirectConnection);
    };
    addCore(wallpaperWindow, "wallpaper");
    addCore(menubarWindow, "menubar");
    addCore(dockWindow, "dock");
    auto remapCore = [coreSurfaces](const char* why) {
        qWarning() << "glass-shell: present-watch remap"
                   << why;
        for (CoreSurface* cs : *coreSurfaces) {
            cs->proofMs = 0;
            // Boot-blank P0 Dec 26: do NOT reset lastFrameMs
            // here. The old reset made a never-swapped
            // surface look freshly painted after every
            // remap, so the watch remapped a black screen
            // forever and never escalated to restart.
            if (!cs->w->isVisible()) continue;
            cs->w->hide();
            cs->w->show();
            // Force full scene damage: an unchanged software
            // scene may otherwise remap without repainting
            // and KWin composites the empty buffer black.
            if (cs->w->contentItem())
                cs->w->contentItem()->update();
            cs->w->update();
        }
    };
    QTimer presentWatch;
    presentWatch.setInterval(
        int(GlassPanel::kPresentTickMs));
    int presentStalls = 0;
    int noneExposedStalls = 0;
    qint64 noneExposedSinceMs = 0;
    qint64 overlaySinceMs = 0;
    const qint64 presentWatchStartMs = monoMsNow();
    QObject::connect(&presentWatch, &QTimer::timeout, &app,
        [&, monoMsNow, remapCore] {
            if (coreSurfaces->empty()) return;
            const qint64 now = monoMsNow();
            const QString marker = GlassLock::markerPath();
            const bool locked = !marker.isEmpty()
                && QFile::exists(marker);
            // Mirror state for TTY diagnosis (journal was
            // unusable in the gen726.1 guest).
            {
                const QString dir = QString::fromLocal8Bit(
                    qgetenv("XDG_RUNTIME_DIR"));
                if (!dir.isEmpty()) {
                    QSaveFile f(dir + QStringLiteral(
                        "/glass-shell.present"));
                    if (f.open(QIODevice::WriteOnly)) {
                        QByteArray out = QByteArray::number(
                            QCoreApplication::applicationPid())
                            + " stalls="
                            + QByteArray::number(presentStalls)
                            + (locked ? " locked" : "");
                        for (CoreSurface* cs : *coreSurfaces)
                            out += ' ' + QByteArray(cs->name)
                                + ":ageMs="
                                + QByteArray::number(
                                      now - cs->lastFrameMs.load())
                                + ",exposed="
                                + (cs->w->isExposed() ? "1" : "0")
                                + ",visible="
                                + (cs->w->isVisible() ? "1" : "0")
                                + ",ever="
                                + (cs->everSwapped.load()
                                       ? "1" : "0");
                        f.write(out + '\n');
                        f.commit();
                    }
                }
            }
            if (locked) {
                presentStalls = 0;
                noneExposedStalls = 0;
                noneExposedSinceMs = 0;
                overlaySinceMs = 0;
                for (CoreSurface* cs : *coreSurfaces)
                    cs->proofMs = 0;
                return;
            }
            // Dialog/panel open: defer stall counting (see
            // paneldata.h kPresentOverlayDeferMaxMs) so the
            // watch never remaps/exits under an open overlay
            // and reads as a crash-on-dialog. Bounded.
            {
                auto* shellState = engine.singletonInstance<
                    QObject*>(qmlTypeId("GlassShell", 1, 0,
                                        "ShellState"));
                const bool overlayOpen = shellState
                    && (!shellState->property("overlayOwner")
                             .toString().isEmpty()
                        || !shellState->property("openPanel")
                                .toString().isEmpty());
                if (overlayOpen) {
                    if (overlaySinceMs == 0)
                        overlaySinceMs = now;
                    if (GlassPanel::presentOverlayDefers(
                            overlaySinceMs, now))
                        return;
                } else {
                    overlaySinceMs = 0;
                }
            }
            // First paint never arrived (boot blank): fresh
            // surfaces via supervisor restart, not remap
            // forever. Fullscreen exempt via FocusedApp.
            {
                bool ever = false;
                qint64 newest = 0;
                for (CoreSurface* cs : *coreSurfaces) {
                    ever = ever || cs->everSwapped.load();
                    newest = qMax(newest,
                                  cs->lastFrameMs.load());
                }
                auto* focused0 = engine.singletonInstance<
                    FocusedApp*>(qmlTypeId("GlassShell", 1, 0,
                                            "FocusedApp"));
                const bool fs0 = focused0
                    && focused0->windowFullScreen();
                if (GlassPanel::presentFirstPaintStalled(
                        presentWatchStartMs, ever, now, fs0)) {
                    qWarning() << "glass-shell: present-watch"
                        " restarting shell for supervisor"
                        " (no first paint since start)";
                    QCoreApplication::exit(1);
                    return;
                }
                (void)newest;
            }
            bool anyExposed = false;
            bool anyStalled = false;
            bool allProofsAnswered = true;
            for (CoreSurface* cs : *coreSurfaces) {
                if (!cs->w->isVisible() || !cs->w->isExposed())
                    continue;
                anyExposed = true;
                const qint64 last = cs->lastFrameMs.load();
                if (cs->proofMs > 0 && last >= cs->proofMs)
                    cs->proofMs = 0; // proof answered
                if (GlassPanel::presentStalled(
                        last, cs->proofMs, now)) {
                    anyStalled = true;
                    qWarning() << "glass-shell: present-watch"
                               << cs->name
                               << "stalled: no frameSwapped"
                               << (now - cs->proofMs)
                               << "ms after proof update";
                }
                if (cs->proofMs > 0)
                    allProofsAnswered = false;
            }
            if (anyStalled) {
                ++presentStalls;
                switch (GlassPanel::presentWatchStep(
                        presentStalls)) {
                case GlassPanel::PresentAction::Remap:
                    remapCore("proof stall");
                    break;
                case GlassPanel::PresentAction::RestartShell:
                    qWarning() << "glass-shell: present-watch"
                        " restarting shell for supervisor"
                        " (core surfaces not presenting)";
                    QCoreApplication::exit(1);
                    return;
                case GlassPanel::PresentAction::None:
                    break;
                }
                return;
            }
            if (anyExposed && allProofsAnswered)
                presentStalls = 0;
            if (!anyExposed) {
                if (noneExposedSinceMs == 0)
                    noneExposedSinceMs = now;
                auto* focused = engine.singletonInstance<
                    FocusedApp*>(qmlTypeId("GlassShell", 1, 0,
                                            "FocusedApp"));
                // No FocusedApp signal = cannot tell fullscreen
                // from VT-black; keep the 654588c stand-down
                // rather than remapping over a fullscreen app.
                qint64 newest = 0;
                for (CoreSurface* cs : *coreSurfaces)
                    newest = qMax(newest,
                                  cs->lastFrameMs.load());
                const bool fs = focused
                    && focused->windowFullScreen();
                if (focused && GlassPanel::
                        presentNoneExposedStall(
                            noneExposedSinceMs, now, fs)
                    && GlassPanel::presentNoSwapStall(
                           newest, now, fs)) {
                    // No exposed surface AND no swap at all:
                    // remap twice, then supervisor restart.
                    // (Exposed=0 while swapping is QEMU's
                    // painted state, gen728.1: never restart
                    // on that alone.)
                    ++noneExposedStalls;
                    if (GlassPanel::presentWatchStep(
                            noneExposedStalls)
                        == GlassPanel::PresentAction::
                               RestartShell) {
                        qWarning() << "glass-shell:"
                            " present-watch restarting shell"
                            " for supervisor (no surface"
                            " exposed, no frame swapped)";
                        QCoreApplication::exit(1);
                        return;
                    }
                    remapCore("no core surface exposed");
                    noneExposedSinceMs = now;
                } else if (!GlassPanel::presentNoSwapStall(
                               newest, now, fs)) {
                    noneExposedStalls = 0;
                }
                return;
            }
            noneExposedSinceMs = 0;
            noneExposedStalls = 0;
            for (CoreSurface* cs : *coreSurfaces) {
                if (!cs->w->isVisible() || !cs->w->isExposed())
                    continue;
                if (GlassPanel::presentProofDue(
                        cs->lastFrameMs.load(), cs->proofMs,
                        now)) {
                    cs->proofMs = now;
                    cs->w->update();
                }
            }
        });
    presentWatch.start();
    writeHeartbeat(2); // exec: timer ticks (phase 3) from here
    const int rc = app.exec();
    guiAlive.store(true);
    if (startupTicker.joinable()) startupTicker.join();
    return rc;
}
#include "main.moc"
