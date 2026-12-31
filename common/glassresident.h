#pragma once
// Resident app lifecycle (mac grammar, Pratik Dec 23 2026):
// closing the window (red dot) keeps the app resident --
// Dock dot stays, reopening is instant from the resident
// process; Dock right-click Quit (SIGTERM) is the real
// close. A second launch forwards "show" (+ argv) to the
// resident instance over a per-user Unix socket and exits,
// instead of spawning a duplicate process/window.
//
// POSIX sockets + QSocketNotifier on purpose: QLocalServer
// would add a QtNetwork link dependency to all 38 apps.
//
// Opt-outs (one-shot / capture apps quit on close):
// glass-installer, glass-screenshot, glass-camera,
// glass-recorder, glass-mirror, GLASS_RESIDENT=0, and the screenshot QA
// hook (GLASS_SCREENSHOT) so offscreen shots still exit.
#include <QCoreApplication>
#include <QEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSocketNotifier>
#include <QStringList>
#include <QTimer>
#include <QTimer>
#include "glassqa.h"
#include <cerrno>
#include <cstring>
#include <sys/socket.h>
#include <fcntl.h>
#include <memory>
#include <sys/un.h>
#include <unistd.h>

namespace GlassResident {

inline bool enabled() {
    if (glassScreenshotHookArmed()) return false; // batch481: offscreen QA only
    if (qgetenv("GLASS_RESIDENT") == "0") return false;
    static const QStringList optOut = {
        QStringLiteral("glass-installer"),
        QStringLiteral("glass-screenshot"),
        QStringLiteral("glass-camera"),
        QStringLiteral("glass-mirror"), // close ends capture
        QStringLiteral("glass-recorder")};
    return !optOut.contains(QCoreApplication::applicationName());
}

inline QString socketPath() {
    QString runtime = QString::fromLocal8Bit(
        qgetenv("XDG_RUNTIME_DIR"));
    if (runtime.isEmpty()) return QString();
    return runtime + QStringLiteral("/glass-resident-")
        + QCoreApplication::applicationName()
        + QStringLiteral(".sock");
}

// Peer authentication (security batch726): the socket was
// unauthenticated in both directions -- any local process
// could connect and show the resident window (Files: also
// navigate it to an attacker-chosen path), and any local
// process could squat the socket path before first launch
// so the real app forwarded its argv to the squatter and
// exited, or saw a "resident" already listening and
// exited: the app never opened. Only a peer running this
// same app may take part: SO_PEERCRED pid/uid from the
// kernel, then /proc/<pid>/exe must be our own binary, or
// the same-named binary in a trusted system dir (resident
// started before an update, second launch after it). A
// home/tmp shadow with the right basename never qualifies.
inline QString peerExePath(int pid) {
    char buf[4096];
    const QByteArray link = QByteArrayLiteral("/proc/")
        + QByteArray::number(pid) + QByteArrayLiteral("/exe");
    const ssize_t n = ::readlink(link.constData(), buf,
                                 sizeof(buf) - 1);
    if (n <= 0) return QString();
    QString exe = QString::fromLocal8Bit(buf, int(n));
    // Updated-while-running resident: kernel appends this.
    if (exe.endsWith(QStringLiteral(" (deleted)")))
        exe.chop(10);
    return exe;
}
inline bool peerIsSameApp(int fd) {
#ifdef __linux__
    struct ucred cred {};
    socklen_t len = sizeof(cred);
    if (::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred,
                     &len) != 0
            || cred.pid <= 0
            || cred.uid != ::getuid())
        return false;
    const QString peer = peerExePath(int(cred.pid));
    if (peer.isEmpty()) return false;
    if (peer == peerExePath(int(::getpid()))) return true;
    const QFileInfo info(peer);
    if (info.fileName()
            != QCoreApplication::applicationName())
        return false;
    static const QStringList trustedDirs = {
        QStringLiteral("/usr/local/sbin"),
        QStringLiteral("/usr/local/bin"),
        QStringLiteral("/usr/sbin"),
        QStringLiteral("/usr/bin"),
        QStringLiteral("/sbin"),
        QStringLiteral("/bin")};
    return trustedDirs.contains(info.absolutePath());
#else
    Q_UNUSED(fd);
    return true;
#endif
}

inline int connectResident() {
    const QString path = socketPath();
    if (path.isEmpty() || path.toUtf8().size() >= 108) return -1;
    const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    const QByteArray p = path.toUtf8();
    std::memcpy(addr.sun_path, p.constData(), p.size());
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr),
                  sizeof(addr)) != 0) {
        ::close(fd);
        return -1;
    }
    // Squatter on our path is not a resident (batch726):
    // refuse it so the caller launches normally and
    // install() unlinks + rebinds the path.
    if (!peerIsSameApp(fd)) {
        ::close(fd);
        return -1;
    }
    return fd;
}

// True when a resident instance took the launch (caller
// exits 0 without loading QML -- that is the instant
// reopen). Call AFTER setApplicationName, BEFORE
// engine.load.
inline bool forwardToResident() {
    if (!enabled()) return false;
    const int fd = connectResident();
    if (fd < 0) return false;
    const QByteArray payload = QCoreApplication::arguments()
        .mid(1).join(QLatin1Char('\n')).toUtf8();
    if (!payload.isEmpty())
        ::write(fd, payload.constData(), payload.size());
    ::shutdown(fd, SHUT_WR);
    ::close(fd);
    return true;
}

class Guard : public QObject {
public:
    explicit Guard(QQmlApplicationEngine& engine)
        : QObject(&engine), m_engine(engine) {}
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::Close && enabled()) {
            // Red-dot close = hide, stay resident. Quit is
            // SIGTERM (Dock Quit), never through here.
            if (auto* w = qobject_cast<QQuickWindow*>(watched)) {
                w->hide();
                event->ignore();
                return true;
            }
        }
        return QObject::eventFilter(watched, event);
    }
    void showWindows(const QStringList& args) {
        for (QObject* root : m_engine.rootObjects()) {
            auto* w = qobject_cast<QQuickWindow*>(root);
            if (!w) continue;
            if (!args.isEmpty() && !args.first().isEmpty()
                    && QCoreApplication::applicationName()
                           == QStringLiteral("glass-files")) {
                m_engine.rootContext()->setContextProperty(
                    QStringLiteral("initialLocation"),
                    args.first());
                QMetaObject::invokeMethod(
                    root, "openResidentLocation",
                    Q_ARG(QVariant, args.first()));
            }
            w->show();
            w->raise();
            w->requestActivate();
        }
    }
private:
    QQmlApplicationEngine& m_engine;
};

inline void install(QQmlApplicationEngine& engine) {
    if (!enabled()) return;
    QGuiApplication::setQuitOnLastWindowClosed(false);
    auto* guard = new Guard(engine);
    for (QObject* root : engine.rootObjects())
        if (auto* w = qobject_cast<QQuickWindow*>(root))
            w->installEventFilter(guard);
    const QString path = socketPath();
    if (path.isEmpty() || path.toUtf8().size() >= 108) return;
    // Another resident already listening? Then we are a
    // duplicate that raced forwardToResident: show it and
    // exit rather than steal the socket.
    const int existing = connectResident();
    if (existing >= 0) {
        ::close(existing);
        QTimer::singleShot(0, &engine, [] {
            QCoreApplication::exit(0); });
        return;
    }
    ::unlink(path.toUtf8().constData()); // stale crash socket
    const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return;
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    const QByteArray p = path.toUtf8();
    std::memcpy(addr.sun_path, p.constData(), p.size());
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr),
               sizeof(addr)) != 0
            || ::listen(fd, 4) != 0) {
        ::close(fd);
        return;
    }
    // Accept + read are fully non-blocking (security
    // batch591): this runs on the GUI thread, and the old
    // blocking read-to-EOF loop bounded only the byte
    // count, not the time -- one client that connected
    // and never half-closed (or slow-dripped) froze the
    // resident app forever. Each client now gets its own
    // notifier + 1 s deadline timer; only an
    // EOF-terminated payload (the real second-launch
    // sender writes argv then shutdown(WR) at once) may
    // show the windows, a timed-out partial payload is
    // discarded, and the GUI never waits on a sender.
    ::fcntl(fd, F_SETFL, O_NONBLOCK);
    auto* notifier = new QSocketNotifier(
        fd, QSocketNotifier::Read, &engine);
    QObject::connect(notifier, &QSocketNotifier::activated,
                     &engine, [fd, guard, &engine] {
        for (;;) {
            const int client =
                ::accept(fd, nullptr, nullptr);
            if (client < 0) return;
            // Only a same-app second launch may show the
            // window / navigate Files (batch726).
            if (!peerIsSameApp(client)) {
                ::close(client);
                continue;
            }
            ::fcntl(client, F_SETFL, O_NONBLOCK);
            struct Client {
                int fd;
                QByteArray data;
                QSocketNotifier* notifier = nullptr;
                QTimer* timer = nullptr;
                bool done = false;
            };
            auto state = std::make_shared<Client>();
            state->fd = client;
            state->notifier = new QSocketNotifier(
                client, QSocketNotifier::Read, &engine);
            state->timer = new QTimer(&engine);
            state->timer->setSingleShot(true);
            auto finish = [state, guard](bool show) {
                if (state->done) return;
                state->done = true;
                state->notifier->setEnabled(false);
                state->timer->stop();
                ::close(state->fd);
                state->notifier->deleteLater();
                state->timer->deleteLater();
                if (!show) return;
                const QString text =
                    QString::fromUtf8(state->data);
                guard->showWindows(text.isEmpty()
                    ? QStringList()
                    : text.split(QLatin1Char('\n')));
            };
            QObject::connect(
                state->notifier,
                &QSocketNotifier::activated, &engine,
                [state, finish] {
                    char buf[4096];
                    for (;;) {
                        const ssize_t n = ::read(
                            state->fd, buf, sizeof(buf));
                        if (n > 0) {
                            state->data.append(
                                buf, int(n));
                            if (state->data.size()
                                    >= 65536) {
                                finish(true);
                                return;
                            }
                        } else if (n == 0) {
                            finish(true);
                            return;
                        } else if (errno == EAGAIN
                                   || errno == EWOULDBLOCK
                                   || errno == EINTR) {
                            return;
                        } else {
                            finish(false);
                            return;
                        }
                    }
                });
            QObject::connect(state->timer,
                             &QTimer::timeout, &engine,
                             [finish] { finish(false); });
            state->timer->start(1000);
        }
    });
}

} // namespace GlassResident
