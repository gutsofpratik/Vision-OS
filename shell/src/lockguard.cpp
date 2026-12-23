// glass-lockguard: fail-closed cover for the lock screen.
//
// The lock UI lives in glass-shell; if that process crashes
// while locked, its surfaces vanish and the desktop/app windows
// underneath would be exposed until the supervisor restarts the
// shell (which now restarts into the lock -- see lockstate.h).
// This separate, deliberately tiny process closes that window:
// it watches the lock marker and, while the session is locked
// but the shell's lock surfaces are not confirmed mapped,
// covers EVERY output with an opaque black layer-shell surface
// (Overlay layer, exclusive keyboard). It unmaps only when the
// marker is cleared (PAM unlock) or the current shell reports
// its lock surfaces mapped. Outputs hotplugged while covering
// get a cover immediately; outputs hotplugged while locked but
// shell-healthy are covered by the shell's per-output lock
// surfaces, and if the shell then dies this guard already has
// a pre-created window for that output.
//
// No QML, no auth: the guard paints black, plus -- only
// while the supervisor's crash-loop marker exists -- the
// plain crash message from that marker, so a shell flashing
// desktop/black forever instead stops on an honest screen.
// It still cannot fake an unlock: no input handling, no
// credential path, text is supervisor-written plain words.
// The supervisor (glass-session-shell) restarts it ahead of
// the shell.
#include <QFileSystemWatcher>
#include <QGuiApplication>
#include <QHash>
#include <QScreen>
#include <QTimer>
#include <QPainter>
#include <QRasterWindow>
#include <cstdio>
#ifdef GLASS_HAVE_LAYER_SHELL
#include <LayerShellQt/Window>
#endif
#include "lockstate.h"
#include "glassfont.h"

namespace {
// Crash-loop message from the supervisor marker; empty in
// every normal state, when the cover is plain black.
QString crashMessage;
// Opaque black; crash-loop message text only when set.
class CoverWindow : public QRasterWindow {
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(QRect(0, 0, width(), height()), Qt::black);
        if (crashMessage.isEmpty()) return;
        p.setPen(Qt::white);
        QFont font = p.font();
        font.setPixelSize(qMax(16, height() / 36));
        p.setFont(font);
        const QRect box(width() / 6, height() / 3,
                        width() * 2 / 3, height() / 3);
        p.drawText(box,
                   Qt::AlignCenter | Qt::TextWordWrap,
                   crashMessage);
    }
};
QHash<QScreen*, QWindow*> covers;
bool covering = false;

void logState(const char* what) {
    int mapped = 0;
    for (QWindow* w : covers)
        if (w->isVisible()) ++mapped;
    std::fprintf(stderr, "glass-lockguard: %s covering=%d outputs=%d mapped=%d\n",
                 what, covering ? 1 : 0, int(covers.size()), mapped);
    std::fflush(stderr);
}

QWindow* makeCover(QScreen* screen) {
    auto* w = new CoverWindow;
    w->setScreen(screen);
    w->setFlags(Qt::FramelessWindowHint);
    w->setGeometry(screen->geometry());
#ifdef GLASS_HAVE_LAYER_SHELL
    using LS = LayerShellQt::Window;
    auto* ls = LS::get(w);
    if (ls) {
        ls->setScope(QStringLiteral("glass-lockguard"));
        ls->setLayer(LS::LayerOverlay);
        ls->setAnchors({LS::AnchorTop, LS::AnchorBottom,
                        LS::AnchorLeft, LS::AnchorRight});
        ls->setExclusiveZone(-1);
        ls->setKeyboardInteractivity(
            LS::KeyboardInteractivityExclusive);
        ls->setScreen(screen);
    }
#else
    std::fprintf(stderr,
                 "glass-lockguard: no LayerShellQt, plain-window "
                 "fallback cover (not a layer-shell session)\n");
#endif
    return w;
}

void syncOutputs() {
    // Pre-create a hidden cover per output so mapping on shell
    // death is one show() per output, no allocation race; drop
    // covers for outputs that went away.
    const QList<QScreen*> screens = QGuiApplication::screens();
    for (QScreen* s : screens)
        if (!covers.contains(s)) covers.insert(s, makeCover(s));
    for (auto it = covers.begin(); it != covers.end();) {
        if (!screens.contains(it.key())) {
            delete it.value();
            it = covers.erase(it);
        } else {
            ++it;
        }
    }
}

void evaluate(const char* why) {
    syncOutputs();
    const GlassLock::Marker marker = GlassLock::readMarker();
    const qint64 shellPid = GlassLock::readShellPid();
    const bool alive = GlassLock::shellProcessAlive(shellPid);
    const QString crash = GlassLock::readCrashLoop();
    const bool messageChanged = crash != crashMessage;
    crashMessage = crash;
    // Guard-side output check: a hotplug the (possibly hung)
    // shell never downgraded for still gets covered, because
    // the new output is outside the marker's proven set.
    QStringList currentOutputs;
    for (QScreen* scr : QGuiApplication::screens())
        currentOutputs << scr->name();
    const bool want = GlassLock::coverNeeded(
            marker, GlassLock::currentSession(), shellPid, alive,
            currentOutputs)
        || !crashMessage.isEmpty();
    if (messageChanged && covering)
        for (QWindow* w : covers) w->requestUpdate();
    if (want != covering) {
        covering = want;
        for (QWindow* w : covers) {
            if (covering) {
                w->show();
                w->raise();
            } else {
                w->hide();
            }
        }
        logState(why);
    } else if (covering) {
        // New output while covering: its pre-created cover must
        // map now, not on the next state flip.
        for (QWindow* w : covers)
            if (!w->isVisible()) { w->show(); w->raise(); }
    }
}
} // namespace

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    glassApplyVisionFont(); // selected font default, never stock
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-lockguard"));
    // The guard must never quit because its covers hid (unlock):
    // it is resident for the whole session.
    app.setQuitOnLastWindowClosed(false);

    QFileSystemWatcher watcher;
    const QString dir = GlassLock::runtimeDir();
    if (!dir.isEmpty()) watcher.addPath(dir);
    QObject::connect(&watcher, &QFileSystemWatcher::directoryChanged,
                     &app, [] { evaluate("marker"); });
    QObject::connect(&app, &QGuiApplication::screenAdded, &app,
                     [](QScreen*) { evaluate("screen-added"); });
    QObject::connect(&app, &QGuiApplication::screenRemoved, &app,
                     [](QScreen*) { evaluate("screen-removed"); });
    // Backstop poll: shell death produces no marker event, and
    // a missed inotify edge must not leave the desktop exposed.
    // 200 ms bounds the exposure window after a shell crash;
    // the check is two small file reads + kill(pid, 0).
    QTimer poll;
    poll.setInterval(200);
    QObject::connect(&poll, &QTimer::timeout, &app,
                     [] { evaluate("poll"); });
    poll.start();
    evaluate("start");
    logState("ready");
    return app.exec();
}
