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
// glass-recorder, GLASS_RESIDENT=0, and the screenshot QA
// hook (GLASS_SCREENSHOT) so offscreen shots still exit.
#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSocketNotifier>
#include <QStringList>
#include <QTimer>
#include <QTimer>
#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace GlassResident {

inline bool enabled() {
    if (!qgetenv("GLASS_SCREENSHOT").isEmpty()) return false;
    if (qgetenv("GLASS_RESIDENT") == "0") return false;
    static const QStringList optOut = {
        QStringLiteral("glass-installer"),
        QStringLiteral("glass-screenshot"),
        QStringLiteral("glass-camera"),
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
    auto* notifier = new QSocketNotifier(
        fd, QSocketNotifier::Read, &engine);
    QObject::connect(notifier, &QSocketNotifier::activated,
                     &engine, [fd, guard] {
        const int client = ::accept(fd, nullptr, nullptr);
        if (client < 0) return;
        QByteArray data;
        char buf[4096];
        ssize_t n;
        // Payload is tiny (argv); sender half-closes, so
        // read to EOF. Bounded: a stuck sender cannot
        // wedge the GUI thread beyond 64 KiB.
        while (data.size() < 65536
               && (n = ::read(client, buf, sizeof(buf))) > 0)
            data.append(buf, int(n));
        ::close(client);
        const QString text = QString::fromUtf8(data);
        guard->showWindows(text.isEmpty()
            ? QStringList()
            : text.split(QLatin1Char('\n')));
    });
}

} // namespace GlassResident
