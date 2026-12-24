// Resident socket read contract (common/glassresident.h,
// security batch591): the accept handler runs on the GUI
// thread, so a client that connects and never half-closes
// (or slow-drips) must not wedge the app. Only a payload
// terminated by EOF (the real second-launch sender writes
// argv then shutdown(WR)) may show the windows; a timed-out
// partial payload is discarded.
#include "glassresident.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

static int failures = 0;
static int checks = 0;
static void expect(bool cond, const char* name) {
    ++checks;
    std::printf("%s %s\n", cond ? "ok  " : "FAIL", name);
    std::fflush(stdout);
    if (!cond) ++failures;
}
static int connectClient(const QString& path) {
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

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(
        QStringLiteral("glass-files"));
    QQmlApplicationEngine engine;
    engine.loadData("import QtQuick\nimport QtQuick.Window\n"
                    "Window { width: 200; height: 120; "
                    "visible: false }\n");
    if (engine.rootObjects().isEmpty()) {
        std::printf("FAIL qml root\n");
        return 1;
    }
    auto* win = qobject_cast<QQuickWindow*>(
        engine.rootObjects().first());
    GlassResident::install(engine);
    const QString path = GlassResident::socketPath();
    expect(!path.isEmpty(), "socket path in runtime dir");

    std::atomic<int> ticks{0};
    QTimer ticker;
    ticker.setInterval(50);
    QObject::connect(&ticker, &QTimer::timeout,
                     [&ticks] { ++ticks; });
    ticker.start();

    // Watchdog: if the GUI thread wedges in the socket read,
    // the phase timers below never fire -- report and exit
    // instead of hanging the harness forever.
    std::atomic<bool> done{false};
    std::thread watchdog([&done] {
        for (int i = 0; i < 80 && !done.load(); ++i)
            std::this_thread::sleep_for(
                std::chrono::milliseconds(100));
        if (!done.load()) {
            std::printf("FAIL gui thread wedged in resident "
                        "socket read (watchdog)\n");
            std::fflush(stdout);
            ::_exit(1);
        }
    });
    watchdog.detach();

    // Phase 1: silent client -- connects, sends nothing,
    // never half-closes. GUI must keep ticking and the
    // window must stay hidden (no payload, no show).
    const int silent = connectClient(path);
    expect(silent >= 0, "silent client connected");
    const int ticksAtStart = ticks.load();
    QTimer::singleShot(1600, &app, [&] {
        expect(ticks.load() - ticksAtStart >= 10,
               "gui keeps ticking while silent client holds");
        expect(!win->isVisible(),
               "silent client does not show window");
        ::close(silent);

        // Phase 2: slow-drip client -- one byte every
        // 150 ms, never half-closes within the deadline.
        // Partial payload must be discarded, GUI alive.
        const int drip = connectClient(path);
        expect(drip >= 0, "drip client connected");
        std::thread dripper([drip] {
            for (int i = 0; i < 20; ++i) {
                if (::send(drip, "x", 1, MSG_NOSIGNAL) != 1)
                    break;
                std::this_thread::sleep_for(
                    std::chrono::milliseconds(150));
            }
        });
        dripper.detach();
        const int ticksAtDrip = ticks.load();
        QTimer::singleShot(
            1600, &app,
            [ticksAtDrip, drip, &ticks, &win, &app, &done,
             &path] {
            expect(ticks.load() - ticksAtDrip >= 10,
                   "gui keeps ticking while drip client holds");
            expect(!win->isVisible(),
                   "drip partial payload discarded, no show");
            ::shutdown(drip, SHUT_RDWR);
            ::close(drip);

            // Phase 3: real second launch -- payload then
            // half-close. Window must show (instant reopen).
            const int real = connectClient(path);
            expect(real >= 0, "real client connected");
            const char payload[] = "/tmp\n";
            ::write(real, payload, sizeof(payload) - 1);
            ::shutdown(real, SHUT_WR);
            QTimer::singleShot(800, &app, [&] {
                ::close(real);
                expect(win->isVisible(),
                       "real forward shows window");
                done.store(true);
                std::printf("%d checks, %d failure(s)\n",
                            checks, failures);
                QCoreApplication::exit(failures ? 1 : 0);
            });
        });
    });
    return QGuiApplication::exec();
}
