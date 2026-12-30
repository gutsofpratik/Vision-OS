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
#include <QQmlIncubator>
#include <QQmlContext>
#include <QQuickAsyncImageProvider>
#include <QImage>
#include <QPainter>
#include <QUrlQuery>
#include <QtConcurrent>
#include <cmath>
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

// Blur/refraction first frame on software/VM (Pratik Dec 27:
// blur late everywhere incl. Search; gen738 then stood the
// Canvas backdrop down entirely on VM, so blur/refraction
// NEVER arrived there -- veil only). Canvas cannot return:
// its paints run in the first visible sync on the GUI thread
// (gen738 root). This provider renders the same plate --
// blurred wallpaper crop, rim displacement toward the centre
// with the OverShifted profile, rounded alpha -- on a worker
// thread (QQuickAsyncImageProvider + QtConcurrent). QML
// requests it while the panel is still hidden (incubation
// pre-warm), so the finished bitmap is resident and the
// first presented frame already carries blur+refraction;
// reopen is a cache hit. Hardware keeps the Canvas recipe.
class GlassBlurResponse : public QQuickImageResponse {
    Q_OBJECT
public:
    GlassBlurResponse(const QString& id) {
        m_future = QtConcurrent::run([this, id] {
            m_image = render(id);
            emit finished();
        });
    }
    QQuickTextureFactory* textureFactory() const override {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }
    static QImage blurredScreen(const QString& file, int sw, int sh,
                                const QString& fill) {
        // One resident blurred wallpaper per source/screen:
        // every plate crops it, so CC's ~15 pills share one
        // decode+blur instead of fifteen.
        static QMutex mutex;
        static QString key;
        static QImage cached;
        const QFileInfo fi(file);
        const QString k = file + QLatin1Char('|')
            + QString::number(fi.size()) + QLatin1Char('|')
            + QString::number(fi.lastModified().toMSecsSinceEpoch())
            + QLatin1Char('|') + QString::number(sw)
            + QLatin1Char('x') + QString::number(sh)
            + QLatin1Char('|') + fill;
        QMutexLocker lock(&mutex);
        if (k == key && !cached.isNull()) return cached;
        QImage src(file);
        if (src.isNull()) return {};
        src = src.convertToFormat(QImage::Format_ARGB32);
        // Wallpaper as displayed (fill=crop, fit, centre,
        // stretch -- mirrors Wallpaper.qml / sourceRect).
        QImage screen(sw, sh, QImage::Format_ARGB32);
        screen.fill(QColor(20, 24, 36));
        {
            QPainter p(&screen);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            if (fill == QLatin1String("stretch")) {
                p.drawImage(QRect(0, 0, sw, sh), src);
            } else {
                const double s = fill == QLatin1String("centre") ? 1.0
                    : fill == QLatin1String("fit")
                        ? std::min(double(sw) / src.width(),
                                   double(sh) / src.height())
                        : std::max(double(sw) / src.width(),
                                   double(sh) / src.height());
                const int w = int(std::round(src.width() * s));
                const int h = int(std::round(src.height() * s));
                p.drawImage(QRect((sw - w) / 2, (sh - h) / 2, w, h), src);
            }
        }
        // Blur = downscale to 1/8 + smooth upscale (sigma in
        // the panel recipe's class); half-res output, the
        // same layer scale the Canvas path used.
        const QImage small = screen.scaled(
            std::max(1, sw / 8), std::max(1, sh / 8),
            Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        cached = small.scaled(std::max(1, sw / 2),
                              std::max(1, sh / 2),
                              Qt::IgnoreAspectRatio,
                              Qt::SmoothTransformation);
        key = k;
        return cached;
    }
    static QImage render(const QString& id) {
        const QUrlQuery q(QUrl(QStringLiteral("x://x/") + id).query());
        auto num = [&q](const char* n, double d) {
            bool ok = false;
            const double v = q.queryItemValue(QLatin1String(n)).toDouble(&ok);
            return ok && std::isfinite(v) ? v : d;
        };
        const QString src = q.queryItemValue(QStringLiteral("src"));
        const QString file = QUrl(src).isLocalFile()
            ? QUrl(src).toLocalFile() : src;
        const int sw = int(num("sw", 0)), sh = int(num("sh", 0));
        const int px = int(num("x", 0)), py = int(num("y", 0));
        const int pw = int(num("w", 0)), ph = int(num("h", 0));
        if (file.isEmpty() || sw < 16 || sh < 16 || pw < 5 || ph < 5
                || pw > 4096 || ph > 4096 || sw > 16384 || sh > 16384)
            return {};
        const QImage blur = blurredScreen(
            file, sw, sh, q.queryItemValue(QStringLiteral("fill")));
        if (blur.isNull()) return {};
        // Half-res plate; rim displacement samples the blurred
        // screen toward the plate centre (OverShifted).
        const int ow = std::max(1, pw / 2), oh = std::max(1, ph / 2);
        const double bezel = std::max(0.0, std::min(num("bezel", 18),
                                      std::min(pw, ph) / 2.0 - 1));
        const double shiftMax = std::max(0.0, num("shift", 16));
        const double expo = std::max(0.2, num("exp", 2.6));
        const double radius = std::max(0.0, std::min(num("r", 22),
                                      std::min(pw, ph) / 2.0));
        auto strength = [expo](double t) {
            const double e = std::exp(-expo);
            return (std::exp(-expo * (1 - t)) - e) / (1 - e);
        };
        QImage out(ow, oh, QImage::Format_ARGB32);
        out.fill(Qt::transparent);
        for (int oy = 0; oy < oh; ++oy) {
            QRgb* row = reinterpret_cast<QRgb*>(out.scanLine(oy));
            const double ly = (oy + 0.5) * 2; // logical plate y
            for (int ox = 0; ox < ow; ++ox) {
                const double lx = (ox + 0.5) * 2;
                // Rounded-rect alpha (1px AA band).
                const double cx = std::max(radius - lx, lx - (pw - radius));
                const double cy = std::max(radius - ly, ly - (ph - radius));
                double alpha = 1;
                if (cx > 0 && cy > 0) {
                    const double d = std::hypot(cx, cy);
                    alpha = std::max(0.0, std::min(1.0, radius - d + 1));
                    if (alpha <= 0) continue;
                }
                double sx = px + lx, sy = py + ly;
                if (bezel > 0 && shiftMax > 0) {
                    const double dx = std::min(lx, pw - lx);
                    const double dy = std::min(ly, ph - ly);
                    if (dx < bezel)
                        sx += (lx < pw / 2 ? 1 : -1)
                            * strength(1 - dx / bezel) * shiftMax;
                    if (dy < bezel)
                        sy += (ly < ph / 2 ? 1 : -1)
                            * strength(1 - dy / bezel) * shiftMax;
                }
                const int bx = std::max(0, std::min(blur.width() - 1,
                                                    int(sx / 2)));
                const int by = std::max(0, std::min(blur.height() - 1,
                                                    int(sy / 2)));
                QRgb c = blur.pixel(bx, by);
                if (alpha < 1)
                    c = qRgba(qRed(c), qGreen(c), qBlue(c),
                              int(255 * alpha));
                row[ox] = c;
            }
        }
        return out;
    }
private:
    QImage m_image;
    QFuture<void> m_future;
};
class GlassBlurProvider : public QQuickAsyncImageProvider {
public:
    QQuickImageResponse* requestImageResponse(
            const QString& id, const QSize&) override {
        return new GlassBlurResponse(id);
    }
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
    // VM blur/refraction plates (GlassBlurResponse above);
    // registered before load so hidden-panel pre-warm
    // requests resolve during incubation.
    engine.addImageProvider(QStringLiteral("glassblur"),
                            new GlassBlurProvider);
    // Gen745 paint-arch: panels incubate asynchronously
    // after the first core frame (Main.qml ensurePanel).
    // QQmlIncubator::Asynchronous only progresses when an
    // incubation controller ticks it; the engine installs
    // none by default and a non-exposed core surface may
    // never drive one, which would strand panels
    // uncreated. Drive it from a GUI timer with a bounded
    // slice per tick: construction yields to frame commit
    // + input between slices instead of blocking first
    // paint. Timer runs only while objects incubate.
    struct ShellIncubationController
            : QQmlIncubationController {
        QTimer timer;
        ShellIncubationController() {
            timer.setInterval(16);
            QObject::connect(&timer, &QTimer::timeout,
                [this] {
                    if (incubatingObjectCount() > 0)
                        incubateFor(6);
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
    ShellIncubationController incubationController;
    engine.setIncubationController(&incubationController);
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
    std::vector<QQuickWindow*> shellWindows;
    for (QObject* root : engine.rootObjects())
        for (QObject* child : root->children())
            if (auto* w = qobject_cast<QQuickWindow*>(child)) {
                shellWindows.push_back(w);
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
                if (n == QLatin1String("search")
                    || n == QLatin1String("launcher")
                    || n == QLatin1String("controlcentre")
                    || n == QLatin1String("notifications")
                    || n == QLatin1String("widgets")
                    || n == QLatin1String("accessibility")) {
                    // Gen741 Esc/dismiss: panels are
                    // Exclusive while open (surfaces.h);
                    // flip keyboard interactivity on the
                    // panel's own open state, same watcher
                    // as menubar/dock menus.
                    w->setProperty(
                        "_glassKeyboardWatched", true);
                    SurfaceHost::watchMenuKeyboard(
                        w, SIGNAL(openChanged()), "open");
                }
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
    // Present watch (panel rebuild Dec 22; black-desktop
    // P0 Dec 25; overlay-crash P0 Dec 27 gen731.1 VM repro:
    // shell PID 3018 self-exited rc=1 under overlays).
    // Root cause D0: overlay state was read via
    // singletonInstance via qmlTypeId("GlassShell",1,0,
    // "ShellState")) which fails every tick ("type with id
    // -1 is not valid", 3022 log lines) -- overlayOpen was
    // always false, the dialog defer was dead code, and the
    // FocusedApp fullscreen exemption was likewise null.
    // Core layer surfaces report exposed=0 almost always
    // (199/212 VM samples) while painted, so exposed=0 +
    // no-swap is NORMAL for layer-shell, not a crash: a
    // static/occluded desktop swaps no frames. The old
    // watch remapped core surfaces under open overlays and
    // exit(1)ed on the 3rd stall -- Pratik's crash-on-any-
    // overlay. Fix, in full:
    //  * Overlay truth is direct: ShellState/FocusedApp are
    //    handed to C++ as Main.qml root properties (no
    //    qmlTypeId lookup), AND every overlay family's own
    //    window state is read (panels, SystemDialog,
    //    TileMenu, menubar menu, Dock context/stack,
    //    desktop menu/view-options, Stage context).
    //  * While any overlay/dialog is open, or locked, the
    //    watch stands down and clears banked stalls/proof:
    //    no remap, no exit, no 60 s cap maturing under a
    //    panel the user is still reading.
    //  * Present-watch does not exit(1) on stall
    //    suspicion. This timer runs on the GUI thread,
    //    so a ticking watch proves the GUI heartbeat is
    //    advancing; killing a live shell for not
    //    swapping is the bug. A genuinely wedged GUI
    //    stops this timer AND the heartbeat, and the
    //    supervisor hang-kill remains the restart path.
    //    Sole exception (gen743): minutes of proven
    //    no-frame-delivery with proof, reconfigure and
    //    a surface cycle all unanswered and no overlay
    //    (presentBlackStallStage stage 2) -- permanent
    //    black with a live PID is worse than a
    //    supervisor shell restart.
    //  * Recovery is remap-only, never under an overlay,
    //    and a swap answering clears all banked stalls.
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
    // Direct singleton truth via Main.qml root properties.
    QObject* shellStateObj = nullptr;
    QObject* focusedAppObj = nullptr;
    for (QObject* root : engine.rootObjects()) {
        shellStateObj = root->property(
            "presentWatchShellState").value<QObject*>();
        focusedAppObj = root->property(
            "presentWatchFocusedApp").value<QObject*>();
    }
    // Assert/log once: a null here means Main.qml stopped
    // handing the singletons over; window-property truth
    // below still covers every overlay family, so the
    // watch degrades to that, never to the old dead guard.
    qWarning() << "glass-shell: present-watch overlay truth"
               << "shellState=" << (shellStateObj != nullptr)
               << "focusedApp=" << (focusedAppObj != nullptr)
               << "windows=" << int(shellWindows.size())
               << "core=" << int(coreSurfaces->size());
    // Gen736: name the open overlay family in the
    // present file. Gate storm samples read overlay=1
    // through 40 clicks with no family named, so which
    // surface held input (black/invisible overlay =
    // clicks eaten, cursor apparently dead) was
    // unidentifiable from evidence.
    auto overlayNameNow = [&]() -> QString {
        if (shellStateObj
                && !shellStateObj->property("openPanel")
                        .toString().isEmpty())
            return shellStateObj->property("openPanel")
                .toString();
        if (shellStateObj
                && !shellStateObj->property(
                        "systemDialogAction")
                        .toString().isEmpty())
            return QStringLiteral("systemdialog");
        if (shellStateObj
                && !shellStateObj->property("overlayOwner")
                        .toString().isEmpty())
            return shellStateObj->property("overlayOwner")
                .toString();
        if (focusedAppObj
                && focusedAppObj->property("tileMenuOpen")
                       .toBool())
            return QStringLiteral("tilemenu");
        for (QQuickWindow* w : shellWindows) {
            const QString n = w->objectName();
            if ((n == QLatin1String("search")
                    || n == QLatin1String("launcher")
                    || n == QLatin1String("controlcentre")
                    || n == QLatin1String("notifications")
                    || n == QLatin1String("widgets")
                    || n == QLatin1String("accessibility")
                    || n == QLatin1String("systemdialog")
                    || n == QLatin1String("tilemenu"))
                && (w->isVisible()
                    || w->property("open").toBool()))
                return n;
            if (n == QLatin1String("menubar")
                    && !w->property("openMenu")
                            .toString().isEmpty())
                return QStringLiteral("menubar-menu");
            if ((n == QLatin1String("dock")
                    || n == QLatin1String("stage"))
                && (!w->property("keyboardHold")
                         .toString().isEmpty()
                    || !w->property("contextName")
                            .toString().isEmpty()))
                return n + QStringLiteral("-menu");
            if (n == QLatin1String("wallpaper")
                    && (w->property("deskCtxOpen").toBool()
                        || w->property("viewOptionsOpen")
                               .toBool()))
                return QStringLiteral("desktop-menu");
        }
        return QString();
    };
    auto overlayOpenNow = [&]() {
        if (shellStateObj
                && (!shellStateObj->property("overlayOwner")
                         .toString().isEmpty()
                    || !shellStateObj->property("openPanel")
                            .toString().isEmpty()
                    || !shellStateObj->property(
                            "systemDialogAction")
                            .toString().isEmpty()))
            return true;
        if (focusedAppObj
                && focusedAppObj->property("tileMenuOpen")
                       .toBool())
            return true;
        for (QQuickWindow* w : shellWindows) {
            const QString n = w->objectName();
            if (n == QLatin1String("search")
                    || n == QLatin1String("launcher")
                    || n == QLatin1String("controlcentre")
                    || n == QLatin1String("notifications")
                    || n == QLatin1String("widgets")
                    || n == QLatin1String("accessibility")
                    || n == QLatin1String("systemdialog")
                    || n == QLatin1String("tilemenu")) {
                if (w->isVisible()
                        || w->property("open").toBool()
                        || !w->property("action")
                                .toString().isEmpty())
                    return true;
            } else if (n == QLatin1String("menubar")) {
                if (!w->property("openMenu")
                         .toString().isEmpty())
                    return true;
            } else if (n == QLatin1String("dock")
                    || n == QLatin1String("stage")) {
                if (!w->property("keyboardHold")
                         .toString().isEmpty()
                    || !w->property("contextName")
                            .toString().isEmpty())
                    return true;
            } else if (n == QLatin1String("wallpaper")) {
                if (w->property("deskCtxOpen").toBool()
                    || w->property("viewOptionsOpen").toBool()
                    || !w->property("deskMenuPath")
                            .toString().isEmpty())
                    return true;
            }
        }
        return false;
    };
    // Paint-delivery root (gen734 gate FAIL): recovery
    // must NEVER hide/show a mapped layer surface. Hide
    // unmaps it (KWin composites black/nothing where the
    // desktop was), show reconfigures layer/anchors/
    // exclusive-zone and churns KWin's main thread -- the
    // "remap" was itself a black-frame generator, firing
    // on the normal exposed=0/no-swap static desktop.
    // Recovery is damage-only: force scene damage so the
    // next frame callback commits a fresh buffer; the
    // surface, its buffer and its stacking never cycle.
    auto remapCore = [coreSurfaces](const char* why) {
        // Gen738: the gen735 configure escalation is
        // removed. Re-committing layer-shell configure on
        // mapped core surfaces blacked the desktop in the
        // gate (CC retry, reconfigs 2->4, no paint ever
        // answered it in gen736/738) and churns KWin's
        // main thread -- the thread that moves the cursor
        // and sends frame callbacks. Recovery is damage
        // only; the root fix is that the GUI thread no
        // longer blocks in Canvas composites (GlassBackdrop
        // VM stand-down), so damage commits next sync.
        qWarning() << "glass-shell: present-watch"
                      " damage-only recovery"
                   << why;
        for (CoreSurface* cs : *coreSurfaces) {
            cs->proofMs = 0;
            if (!cs->w->isVisible()) continue;
            // Gen746 click-storm: never re-raster the
            // full-screen wallpaper once it has
            // presented (paneldata.h
            // presentDamageIncludesWallpaper) -- its
            // buffer recomposites in KWin without
            // client damage, and the 1.02 Mpx software
            // repaint was repaint debt feeding the
            // black stall this recovery exists to end.
            // A wallpaper that never presented still
            // gets damaged (first paint).
            if (QLatin1String(cs->name)
                    == QLatin1String("wallpaper")
                && !GlassPanel::
                       presentDamageIncludesWallpaper(
                           cs->everSwapped.load()))
                continue;
            if (cs->w->contentItem())
                cs->w->contentItem()->update();
            cs->w->update();
            cs->w->requestUpdate();
        }
    };
    QTimer presentWatch;
    presentWatch.setInterval(
        int(GlassPanel::kPresentTickMs));
    int presentStalls = 0;
    int noneExposedStalls = 0;
    qint64 noneExposedSinceMs = 0;
    qint64 lastSeenSwapMs = 0;
    qint64 lastRemapMs = 0;
    qint64 lastReconfigureMs = 0;
    int reconfigCount = 0;
    int unansweredReconfigs = 0;
    // Gen742 bounded proof: in-flight issue clock/count
    // for the doubling re-issue backoff (paneldata.h).
    qint64 lastProofIssueMs = 0;
    int proofIssues = 0;
    // Gen743 CC-close black stall: overlay-close
    // transition + black-stall cycle bookkeeping
    // (paneldata.h presentCloseDamageDue /
    // presentBlackStallStage).
    bool prevOverlayOpen = false;
    // Gen744: last ShellState.openPanelEdgeMs seen;
    // -1 = unobserved (first tick never fires).
    double lastPanelEdgeMs = -1;
    // Gen746: close-damage budget clock, deliberately
    // NOT reset by panel-open edges or swaps (paneldata.h
    // presentCloseDamageBudgetDue).
    qint64 lastCloseDamageMs = 0;
    qint64 lastBlackCycleMs = 0;
    int blackCycleCount = 0;
    const qint64 presentWatchStartMs = monoMsNow();
    QObject::connect(&presentWatch, &QTimer::timeout, &app,
        [&, monoMsNow, remapCore, overlayOpenNow,
         overlayNameNow] {
            if (coreSurfaces->empty()) return;
            // Gen745 paint-arch: panels incubate after
            // startup, so the startup shellWindows list
            // never contains them. Refresh from the root's
            // current children each tick (2 s) so overlay
            // window-truth covers deferred panels too;
            // ShellState.openPanel remains primary truth.
            shellWindows.clear();
            for (QObject* root : engine.rootObjects())
                for (QObject* child : root->children())
                    if (auto* w
                            = qobject_cast<QQuickWindow*>(
                                child))
                        shellWindows.push_back(w);
            const qint64 now = monoMsNow();
            const QString marker = GlassLock::markerPath();
            const bool locked = !marker.isEmpty()
                && QFile::exists(marker);
            const bool overlayOpen = overlayOpenNow();
            qint64 newest = 0;
            bool ever = false;
            bool anyExposed = false;
            for (CoreSurface* cs : *coreSurfaces) {
                newest = qMax(newest,
                              cs->lastFrameMs.load());
                ever = ever || cs->everSwapped.load();
                anyExposed = anyExposed
                    || (cs->w->isVisible()
                        && cs->w->isExposed());
            }
            // A swap answering clears every banked stall:
            // proof/stall state from before the swap must
            // never mature afterwards.
            if (newest > lastSeenSwapMs) {
                if (lastSeenSwapMs > 0) {
                    presentStalls = 0;
                    noneExposedStalls = 0;
                    noneExposedSinceMs = 0;
                    // Any core swap proves frame delivery
                    // is alive; clear every proof so the
                    // next stale period starts a fresh
                    // proof cycle (gen735: a per-surface
                    // leftover proof blocked re-proof).
                    for (CoreSurface* cs : *coreSurfaces)
                        cs->proofMs = 0;
                    unansweredReconfigs = 0;
                    lastProofIssueMs = 0;
                    proofIssues = 0;
                    lastBlackCycleMs = 0;
                    blackCycleCount = 0;
                }
                lastSeenSwapMs = newest;
            }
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
                            + " noneExposedStalls="
                            + QByteArray::number(
                                  noneExposedStalls)
                            + " overlay="
                            + (overlayOpen ? "1" : "0")
                            + " reconfigs="
                            + QByteArray::number(reconfigCount)
                            + " overlayName="
                            + (overlayOpen
                                   ? overlayNameNow()
                                         .toUtf8()
                                   : QByteArray("-"))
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
            // Proof/reconfigure helpers (gen735). Proof is
            // damage only and is issued on staleness alone
            // -- exposed or not, overlay or not -- because
            // a painted desktop answers it with a swap and
            // a black one does not; that answer is the
            // only signal that separates the two, and the
            // old exposed-only proof never asked. Proof
            // under an overlay is harmless (no remap, no
            // reconfigure, no exit under an overlay).
            auto issueProof = [&]() {
                // Gen740 composite root: proof used to
                // damage ALL core surfaces, forcing a
                // full-screen wallpaper software repaint
                // (1.02 Mpx raster + shm upload + KWin
                // llvmpipe blend) to prove frame delivery
                // -- the proof itself was a storm-black
                // generator, and identical ageMs across
                // wallpaper/menubar/dock in every gate
                // sample is its fingerprint. One surface
                // swapping proves the GUI->KWin commit
                // path; damage only the menu bar (1280x28
                // = 0.036 Mpx, 32x less than all-core).
                // remapCore (budgeted escalation) still
                // damages every core surface. Wallpaper
                // ageMs going stale on a static desktop
                // is CORRECT now, not a stall signal.
                for (CoreSurface* cs : *coreSurfaces) {
                    if (!cs->w->isVisible()) continue;
                    if (QLatin1String(cs->name)
                            != QLatin1String("menubar"))
                        continue;
                    // Gen741 storm black (ageMs 143.7s):
                    // proof was one-shot -- proofMs latched
                    // on ALL surfaces, globalProofMs() != 0
                    // forever, so a lost/coalesced proof
                    // was never re-driven until the 90s
                    // remap, and clicks alone never revived
                    // frame delivery. Latch proofMs on the
                    // menubar only, keep the ORIGINAL
                    // proofMs as the escalation clock, and
                    // re-damage past the deadline (below).
                    if (cs->proofMs == 0) cs->proofMs = now;
                    lastProofIssueMs = now;
                    ++proofIssues;
                    if (cs->w->contentItem())
                        cs->w->contentItem()->update();
                    cs->w->update();
                    cs->w->requestUpdate();
                }
            };
            auto globalProofMs = [&]() {
                qint64 g = 0;
                for (CoreSurface* cs : *coreSurfaces)
                    g = qMax(g, cs->proofMs);
                return g;
            };
            auto proofReissueDue = [&]() {
                // Gen742: NOT every tick past the deadline
                // (that re-damaged every 2 s into a slower
                // composite queue -- repaint debt). One
                // proof in flight; doubling backoff.
                return GlassPanel::presentProofReissueDue(
                    globalProofMs(), lastProofIssueMs,
                    proofIssues, newest, now);
            };
            // Gen743: overlay-close transition. Core
            // surfaces come out from under the panel
            // here; if frames are already stale, damage
            // all core once and start a FRESH proof
            // cycle -- inheriting the overlay period's
            // re-issue backoff left a black desktop
            // waiting out 10/20/40 s between damages
            // that never answered. Healthy close (recent
            // swap) damages nothing. The damage counts
            // as the proof, so the reconfigure clock
            // runs from the close, not from whenever
            // backoff next allowed a menubar proof.
            // Gen744: latched panel edge (ShellState).
            // A panel opening+self-closing between 2 s
            // ticks never sets prevOverlayOpen, so the
            // close damage below never fired for
            // Spotlight and recovery waited out the
            // slow stages. Edge change + overlay now
            // closed + stale frames = same damage.
            // Edge change + overlay open = fresh proof
            // cycle (no inherited backoff competing
            // with the panel's first frame).
            const double panelEdgeMs = shellStateObj
                ? shellStateObj->property(
                      "openPanelEdgeMs").toDouble()
                : 0;
            const bool edgeChanged =
                GlassPanel::presentPanelEdgeChanged(
                    panelEdgeMs, lastPanelEdgeMs);
            if (edgeChanged && overlayOpen && !locked) {
                for (CoreSurface* cs : *coreSurfaces)
                    cs->proofMs = 0;
                lastProofIssueMs = 0;
                proofIssues = 0;
            }
            if (((prevOverlayOpen && !overlayOpen)
                    || GlassPanel::presentEdgeDamageDue(
                           panelEdgeMs, lastPanelEdgeMs,
                           overlayOpen, newest, now))
                    && !locked
                    && GlassPanel::presentCloseDamageDue(
                           newest, now)
                    && GlassPanel::
                           presentCloseDamageBudgetDue(
                               lastCloseDamageMs, now)) {
                // Gen746 click-storm: this used to
                // remapCore() -- unbounded all-core
                // damage incl. a full-screen wallpaper
                // software repaint on EVERY panel close
                // with frames >=5 s stale (the normal
                // VM state), so a click storm queued
                // repaint debt faster than KWin could
                // composite and blacked the output it
                // was recovering. Close needs only a
                // delivery proof: budgeted menubar
                // damage (gen740 proof shape), fresh
                // proof cycle so the reconfigure clock
                // still runs from the close.
                qWarning() << "glass-shell: present-watch"
                    " overlay closed with stale frames,"
                    " newest frame" << (now - newest)
                    << "ms old, damaging menubar"
                       " (budgeted proof)";
                lastCloseDamageMs = now;
                for (CoreSurface* cs : *coreSurfaces)
                    cs->proofMs = 0;
                proofIssues = 0;
                issueProof();
            }
            lastPanelEdgeMs = panelEdgeMs;
            prevOverlayOpen = overlayOpen;
            // Locked: stand down completely (lock owns the
            // screen). Overlay open: clear banked stalls
            // and proof-cycle state, but still issue a
            // damage proof when frames go stale -- gen735
            // overlays/apps stayed black for minutes while
            // this branch returned silently every tick.
            if (locked) {
                presentStalls = 0;
                noneExposedStalls = 0;
                noneExposedSinceMs = 0;
                for (CoreSurface* cs : *coreSurfaces)
                    cs->proofMs = 0;
                lastProofIssueMs = 0;
                proofIssues = 0;
                return;
            }
            if (overlayOpen) {
                presentStalls = 0;
                noneExposedStalls = 0;
                noneExposedSinceMs = 0;
                // Gen742: panel first frame owns delivery
                // while an overlay is open; core proof
                // only at 30 s staleness, bounded backoff.
                if (newest > 0
                        && now - newest >= GlassPanel::
                               kPresentOverlayProofStaleMs
                        && (globalProofMs() == 0
                            || proofReissueDue()))
                    issueProof();
                return;
            }
            const bool fullscreen = focusedAppObj
                && focusedAppObj->property(
                       "windowFullScreen").toBool();
            if (fullscreen) {
                presentStalls = 0;
                noneExposedStalls = 0;
                noneExposedSinceMs = 0;
                for (CoreSurface* cs : *coreSurfaces)
                    cs->proofMs = 0;
                return;
            }
            // Remap budget: at most one core remap per
            // minute, whatever path asks. Remap churn
            // (hide/show under KWin) was itself a hang
            // source in the VM repro.
            auto remapBudgeted = [&](const char* why) {
                if (now - lastRemapMs < 60000) return;
                lastRemapMs = now;
                remapCore(why);
            };
            // First paint never arrived (boot blank): remap
            // on the budget and log; never exit. If the GUI
            // is wedged the supervisor hang-kill restarts.
            if (GlassPanel::presentFirstPaintStalled(
                    presentWatchStartMs, ever, now,
                    fullscreen)) {
                qWarning() << "glass-shell: present-watch"
                    " no first paint since start, remapping"
                    " (no exit: GUI heartbeat advancing)";
                remapBudgeted("no first paint");
                return;
            }
            // Exposed surface whose proof went unanswered:
            // a real present failure on a surface KWin
            // says is exposed. Remap only.
            bool anyStalled = false;
            for (CoreSurface* cs : *coreSurfaces) {
                if (!cs->w->isVisible()
                        || !cs->w->isExposed())
                    continue;
                const qint64 last = cs->lastFrameMs.load();
                if (cs->proofMs > 0 && last >= cs->proofMs)
                    cs->proofMs = 0;
                if (GlassPanel::presentStalled(
                        last, cs->proofMs, now)) {
                    anyStalled = true;
                    qWarning() << "glass-shell: present-watch"
                               << cs->name
                               << "stalled: no frameSwapped"
                               << (now - cs->proofMs)
                               << "ms after proof update";
                }
            }
            if (anyStalled) {
                ++presentStalls;
                if (GlassPanel::presentWatchStep(
                        presentStalls)
                    == GlassPanel::PresentAction::Remap)
                    remapBudgeted("proof stall");
                return;
            }
            if (!anyExposed) {
                // exposed=0 is the normal painted layer-
                // shell state (199/212 samples) -- but
                // gen735 proved "no action ever" makes a
                // black desktop permanent (painted once,
                // then black, ageMs 435s, stalls=0): proof
                // was exposed-only, so nothing re-drove a
                // commit once frame callbacks stopped.
                // Now: stale frames earn a damage proof;
                // a proof unanswered past the deadline
                // with newest-frame age >90s (healthy idle
                // was 7-44s) earns one budgeted layer
                // reconfigure (no unmap). A healthy static
                // desktop answers the proof and resets;
                // a black one is bounded at ~2 min.
                if (noneExposedSinceMs == 0)
                    noneExposedSinceMs = now;
                // Gen743 terminal black stall: proof +
                // reconfigure damage unanswered for
                // minutes, no overlay/locked/fullscreen
                // (those returned above), desktop has
                // presented before. Damage has failed;
                // cycle the menubar surface once per
                // 5 min for a fresh map/configure/expose,
                // and if that also goes unanswered past
                // 240 s frame age, exit so the supervisor
                // restarts the shell -- permanent black
                // with a live PID (gate: ageMs 324 s,
                // storm/Dock/Esc all black) is the worst
                // state, and these levers only fire
                // behind proven no-frame-delivery.
                const int blackStage = ever
                    ? GlassPanel::presentBlackStallStage(
                          newest, globalProofMs(),
                          unansweredReconfigs,
                          lastBlackCycleMs, blackCycleCount,
                          now)
                    : 0;
                if (blackStage == 2) {
                    qWarning() << "glass-shell: present-watch"
                        " black stall: no frame for"
                        << (now - newest)
                        << "ms after proof, reconfigure and"
                        " surface cycle; exiting for"
                        " supervisor shell restart";
                    QCoreApplication::exit(1);
                    return;
                }
                if (blackStage == 1) {
                    lastBlackCycleMs = now;
                    ++blackCycleCount;
                    ++noneExposedStalls;
                    qWarning() << "glass-shell: present-watch"
                        " black stall: no frame for"
                        << (now - newest)
                        << "ms after proof+reconfigure,"
                        " cycling menubar surface";
                    for (CoreSurface* cs : *coreSurfaces) {
                        if (QLatin1String(cs->name)
                                != QLatin1String("menubar"))
                            continue;
                        cs->w->hide();
                        cs->w->show();
                        if (cs->w->contentItem())
                            cs->w->contentItem()->update();
                        cs->w->update();
                        cs->w->requestUpdate();
                    }
                    return;
                }
                if (GlassPanel::presentReconfigureDueBackoff(
                        newest, globalProofMs(),
                        lastReconfigureMs, now,
                        unansweredReconfigs)) {
                    lastReconfigureMs = now;
                    ++reconfigCount;
                    ++unansweredReconfigs;
                    ++noneExposedStalls;
                    qWarning() << "glass-shell: present-watch"
                        " proof unanswered, newest frame"
                        << (now - newest)
                        << "ms old, reconfiguring core";
                    remapCore("proof unanswered");
                } else if (GlassPanel::presentProofStale(
                               newest, now)
                           && (globalProofMs() == 0
                               || proofReissueDue())) {
                    // Bounded re-damage (gen742): backoff
                    // 10/20/40...s, never every tick -- a
                    // lost proof still re-drives, but the
                    // proof queue can no longer outrun the
                    // compositor and starve panel/app
                    // first frames behind core repaints.
                    issueProof();
                }
                return;
            }
            noneExposedSinceMs = 0;
            noneExposedStalls = 0;
            for (CoreSurface* cs : *coreSurfaces) {
                if (!cs->w->isVisible()
                        || !cs->w->isExposed())
                    continue;
                if (GlassPanel::presentProofDue(
                        cs->lastFrameMs.load(), cs->proofMs,
                        now)) {
                    cs->proofMs = now;
                    // Force scene damage: a bare update()
                    // on an unchanged scene may be skipped
                    // by the software backend and never swap.
                    if (cs->w->contentItem())
                        cs->w->contentItem()->update();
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
