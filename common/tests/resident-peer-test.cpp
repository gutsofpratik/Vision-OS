// Resident socket peer contract (common/glassresident.h,
// security batch726): the per-app Unix socket in
// XDG_RUNTIME_DIR was unauthenticated in both directions.
// Any local process could connect and show the resident
// window (for Files, navigate it to an attacker-chosen
// path), and any local process could squat the socket path
// before first launch: the real app then forwarded its argv
// to the squatter and exited, or saw a "resident" already
// listening and exited -- the app never opened. Only a peer
// running the same app binary (SO_PEERCRED pid -> /proc exe)
// may forward to, or be forwarded to by, the resident.
#include "glassresident.h"
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>
#include <cstdio>
#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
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
static void pump(int ms) {
    QTimer t;
    t.setSingleShot(true);
    t.start(ms);
    while (t.isActive())
        QCoreApplication::processEvents(
            QEventLoop::WaitForMoreEvents, 20);
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    const QString runtime = QString::fromLocal8Bit(
        qgetenv("XDG_RUNTIME_DIR"));

    // Phase 1: squatter. A foreign process (python3) binds
    // the glass-notes resident path first and records what
    // it receives. forwardToResident must refuse it: argv
    // (the runner passes a folder path) must not leak to
    // the squatter and the launch must not be swallowed.
    QCoreApplication::setApplicationName(
        QStringLiteral("glass-notes"));
    const QString squatPath = GlassResident::socketPath();
    const QString ready = runtime + QStringLiteral("/squat-ready");
    const QString got = runtime + QStringLiteral("/squat-got");
    QProcess squatter;
    squatter.start(QStringLiteral("python3"),
                   {QStringLiteral("-c"),
                    QStringLiteral(
                        "import socket,sys,time,os\n"
                        "s=socket.socket(socket.AF_UNIX)\n"
                        "s.bind(sys.argv[1]); s.listen(4)\n"
                        "open(sys.argv[2],'w').write('ready')\n"
                        "s.settimeout(10)\n"
                        "try:\n"
                        " c,_=s.accept(); data=b''\n"
                        " while True:\n"
                        "  b=c.recv(4096)\n"
                        "  if not b: break\n"
                        "  data+=b\n"
                        " open(sys.argv[3],'wb').write(data)\n"
                        "except Exception:\n"
                        " pass\n"),
                    squatPath, ready, got});
    for (int i = 0; i < 100 && !QFile::exists(ready); ++i)
        pump(50);
    expect(QFile::exists(ready), "squatter bound socket path");
    const bool forwarded = GlassResident::forwardToResident();
    expect(!forwarded,
           "forward to foreign squatter refused (launch not "
           "swallowed)");
    squatter.waitForFinished(3000);
    if (squatter.state() != QProcess::NotRunning)
        squatter.kill();
    QFile gotFile(got);
    const QByteArray leaked = gotFile.open(QIODevice::ReadOnly)
        ? gotFile.readAll() : QByteArray();
    expect(leaked.isEmpty(), "argv not leaked to squatter");
    ::unlink(squatPath.toUtf8().constData());

    // Phase 2: resident accepts only same-app peers.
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
    pump(100);

    // Foreign client (python3) sends a Files location.
    QProcess foreign;
    foreign.start(QStringLiteral("python3"),
                  {QStringLiteral("-c"),
                   QStringLiteral(
                       "import socket,sys\n"
                       "s=socket.socket(socket.AF_UNIX)\n"
                       "s.connect(sys.argv[1])\n"
                       "s.sendall(b'/home/user/SecretFolder')\n"
                       "s.shutdown(socket.SHUT_WR)\n"),
                   path});
    foreign.waitForFinished(5000);
    pump(400);
    expect(!win->isVisible(),
           "foreign client does not show resident window");

    // Legit second launch: same binary (this process).
    const int legit = connectClient(path);
    expect(legit >= 0, "legit client connected");
    if (legit >= 0) {
        ::shutdown(legit, SHUT_WR);
        ::close(legit);
    }
    pump(400);
    expect(win->isVisible(),
           "same-app client shows resident window");

    std::printf("%d checks, %d failure(s)\n", checks, failures);
    return failures ? 1 : 0;
}
