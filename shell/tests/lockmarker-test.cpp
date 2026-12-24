// Lock marker load harness (security batch471): the runtime-dir
// marker files are same-uid writable, so a planted FIFO must
// never block readMarker/readCrashLoop/readShellPid (the guard
// polls them every 200 ms; a hang there is fail-open), and a
// marker that exists but cannot be trusted (FIFO, dangling
// link, garbage) must read as locked-not-ready, never absent.
// Each phase runs as its own process under timeout in the
// runner so a hang is a counted failure, not a stuck suite.
#include "lockstate.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(bool ok, const char* name) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) ++failures;
}
static bool writeFile(const QString& path, const QByteArray& body) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(body) == body.size();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString phase = argc > 1 ? QString::fromUtf8(argv[1]) : QString();
    QTemporaryDir runtime;
    if (!runtime.isValid()) return 2;
    qputenv("XDG_RUNTIME_DIR", runtime.path().toUtf8());
    qputenv("XDG_SESSION_ID", "sess-1");
    using namespace GlassLock;
    const QString marker = markerPath();
    const QString victim = runtime.path() + QStringLiteral("/victim.txt");

    if (phase == QStringLiteral("normal")) {
        check(!readMarker().present, "absent marker is absent");
        check(writeMarker(false, 4242, QStringLiteral("sess-1")),
              "marker writes");
        const Marker m = readMarker();
        check(m.present && !m.ready && m.pid == 4242
                  && m.session == QStringLiteral("sess-1"),
              "marker round-trips exact");
        check(writeMarker(true, 4242, QStringLiteral("sess-1"),
                          {QStringLiteral("eDP-1")}),
              "ready marker writes");
        const Marker r = readMarker();
        check(r.present && r.ready
                  && r.outputs == QStringList{QStringLiteral("eDP-1")},
              "ready marker round-trips exact");
        check(clearMarker() && !readMarker().present,
              "clear removes marker");
        check(writeFile(shellPidPath(), "4242\n")
                  && readShellPid() == 4242,
              "shell pid round-trips");
        const QString crash = QStringLiteral(
            "Vision shell keeps crashing (8 times, last: rc=1). "
            "Restarting is paused for 5 minutes so the screen "
            "stops flashing; it will retry on its own. If this "
            "keeps happening, restart the computer.");
        check(writeFile(crashLoopPath(), crash.toUtf8() + "\n")
                  && readCrashLoop() == crash,
              "crash-loop template round-trips");
    } else if (phase == QStringLiteral("fifo-marker")) {
        check(::mkfifo(marker.toLocal8Bit().constData(), 0600) == 0,
              "fifo planted at marker path");
        const Marker m = readMarker(); // must not block
        check(m.present && !m.ready,
              "fifo marker reads locked-not-ready, promptly");
        check(coverNeeded(m, QStringLiteral("sess-1"), 4242, false),
              "guard covers fifo marker with dead shell");
        check(clearMarker() && !readMarker().present,
              "unlocked re-assert can clear fifo marker");
    } else if (phase == QStringLiteral("fifo-crash-pid")) {
        check(::mkfifo(crashLoopPath().toLocal8Bit().constData(), 0600) == 0
                  && ::mkfifo(shellPidPath().toLocal8Bit().constData(), 0600) == 0,
              "fifos planted at crash-loop and shell-pid paths");
        check(readCrashLoop().isEmpty(),
              "fifo crash-loop reads empty, promptly");
        check(readShellPid() == 0, "fifo shell pid reads 0, promptly");
    } else if (phase == QStringLiteral("dangling")) {
        check(::symlink(victim.toLocal8Bit().constData(),
                        marker.toLocal8Bit().constData()) == 0,
              "dangling link planted at marker path");
        const Marker m = readMarker();
        check(m.present && !m.ready,
              "dangling marker reads locked-not-ready");
        check(!QFile::exists(victim), "victim target never created");
        check(writeMarker(false, 4242, QStringLiteral("sess-1")),
              "locked re-assert rewrites over dangling link");
        check(!QFile::exists(victim)
                  && readMarker().pid == 4242,
              "rewrite replaced link, victim still absent");
    } else if (phase == QStringLiteral("garbage")) {
        check(writeFile(victim, "state=unlocked\npid=1\n"),
              "victim garbage written");
        check(::symlink(victim.toLocal8Bit().constData(),
                        marker.toLocal8Bit().constData()) == 0,
              "marker links to garbage victim");
        const Marker m = readMarker();
        check(m.present && !m.ready && m.pid == 0,
              "garbage marker reads locked-not-ready, no invented pid");
        QFile v(victim);
        check(v.open(QIODevice::ReadOnly)
                  && v.readAll() == "state=unlocked\npid=1\n",
              "victim bytes unchanged");
    } else if (phase == QStringLiteral("oversize")) {
        // Valid head, then megabytes of padding: bounded read
        // still parses the real fields, never streams whole.
        QByteArray body = "state=locked\npid=4242\nsession=sess-1\n";
        body += QByteArray(4 * 1024 * 1024, 'x');
        check(writeFile(marker, body), "oversize marker written");
        const Marker m = readMarker();
        check(m.present && !m.ready && m.pid == 4242,
              "oversize marker bounded, fields exact");
    } else {
        std::printf("FAIL unknown phase\n");
        return 2;
    }
    std::printf("%s: %d failure(s)\n", qPrintable(phase), failures);
    return failures ? 1 : 0;
}
