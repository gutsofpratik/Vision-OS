// Backend harness: fc-list failure honesty. refresh() used to
// ignore fc-list's exit status entirely: a run that printed a
// partial family list then exited nonzero (or crashed) was shown
// as the complete installed-font list with no error, a tool that
// could not start was misreported as "did not finish in time",
// and a hung fc-list was left to the QProcess destructor instead
// of being killed. Now mirrors the Text spell-check pattern:
// waitForStarted (honest could-not-start), kill on timeout,
// nonzero/crash = honest failure with stderr, partial output
// never presented as the full list.
// Run via tests/run-fclist-test.sh. Harness, NOT VM proof.
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QThread>
#include <QElapsedTimer>
#include <QTimer>
#include <cstdio>
#include <cstdlib>
#include <csignal>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static void waitIdle(QGuiApplication& app, FontsBackend& b) {
    for (int i = 0; i < 2000 && b.busy(); ++i) {
        app.processEvents();
        QThread::msleep(5);
    }
}
static bool writeExe(const QString& path, const QByteArray& body) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(body);
    f.close();
    return ::chmod(qPrintable(path), 0755) == 0;
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    char tmpl[] = "/tmp/glass-fonts-fclist-test-XXXXXX";
    const char* made = ::mkdtemp(tmpl);
    if (!made) { std::printf("FAIL mkdtemp\n"); return 1; }
    const QString fakeDir = QString::fromLatin1(made);
    const QString fake = fakeDir + "/fc-list";
    qputenv("PATH", (fakeDir + ":/usr/bin:/bin").toUtf8());
    qputenv("GLASS_FONTS_TEST_HARNESS", "1");
    qputenv("GLASS_FONTS_TEST_TIMEOUT_MS", "400");

    FontsBackend b; // ctor refresh runs against whatever fake exists
    waitIdle(app, b);

    // 1. Partial output then nonzero exit: never a fake full list.
    check(writeExe(fake,
        "#!/bin/sh\nprintf 'PartialFamily\\n'\n"
        "printf 'fontconfig boom\\n' >&2\nexit 3\n"),
        "failing fake fc-list written");
    b.refresh(); waitIdle(app, b);
    check(b.families().isEmpty(),
          "nonzero fc-list: partial list not presented");
    check(b.error().contains(QStringLiteral("failed"))
              && b.error().contains(QStringLiteral("fontconfig boom")),
          "nonzero fc-list: honest failure with stderr: " + b.error());

    // 2. Unstartable tool: could-not-start, not a fake timeout.
    check(writeExe(fake, "#!/nonexistent/interp\nexit 0\n"),
          "bad-interpreter fake written");
    b.refresh(); waitIdle(app, b);
    check(b.families().isEmpty()
              && b.error().contains(QStringLiteral("could not start")),
          "unstartable fc-list: honest could-not-start: " + b.error());

    // 3. Hung tool: timeout error and the process is killed.
    const QString pidFile = fakeDir + "/pid";
    check(writeExe(fake,
        "#!/bin/sh\nprintf '%s' \"$$\" > \"" + pidFile.toUtf8()
        + "\"\nexec /bin/sleep 30\n"),
        "hung fake fc-list written");
    b.refresh(); waitIdle(app, b);
    check(b.error().contains(QStringLiteral("did not finish")),
          "hung fc-list: timeout error: " + b.error());
    QFile pf(pidFile);
    const pid_t pid = pf.open(QIODevice::ReadOnly)
        ? pf.readAll().trimmed().toInt() : 0;
    bool dead = pid <= 0;
    for (int i = 0; i < 20 && !dead; ++i) {
        dead = ::kill(pid, 0) != 0;
        if (!dead) QThread::msleep(50);
    }
    check(dead, "hung fc-list: process killed, not left running");

    // 4. Good run still delivers the real list.
    check(writeExe(fake,
        "#!/bin/sh\nprintf 'Alpha\\nBeta\\nAlpha\\n'\n"),
        "good fake fc-list written");
    b.refresh(); waitIdle(app, b);
    check(b.error().isEmpty() && b.families().size() == 2,
          "good fc-list: families delivered, no error");

    // 5. Security batch416: hostile installed-font metadata can
    // make fc-list print unbounded family text. The old refresh
    // waitForFinished()ed with QProcess buffering everything,
    // then readAll()ed it whole -- 8 MiB here, gigabytes from a
    // crafted font set within the 10 s window, on the GUI
    // thread. Over-cap output must be refused honestly, with
    // no partial list presented as complete.
    check(writeExe(fake,
        "#!/bin/sh\ndd if=/dev/zero bs=1024 count=8192 2>/dev/null"
        " | tr '\\0' 'A'\nprintf '\\n'\n"),
        "oversize-stdout fake fc-list written");
    b.refresh(); waitIdle(app, b);
    check(b.families().isEmpty(),
          "oversize fc-list stdout: no partial list presented");
    check(b.error().contains(QStringLiteral("too much")),
          "oversize fc-list stdout: honest refusal: "
              + b.error().left(120));

    // 6. Oversize stderr on failure must not become a megabyte
    // error string either.
    check(writeExe(fake,
        "#!/bin/sh\ndd if=/dev/zero bs=1024 count=1024 2>/dev/null"
        " | tr '\\0' 'E' >&2\nexit 3\n"),
        "oversize-stderr fake fc-list written");
    b.refresh(); waitIdle(app, b);
    check(b.families().isEmpty()
              && b.error().contains(QStringLiteral("failed"))
              && b.error().size() < 1000,
          "oversize fc-list stderr: bounded honest failure, error "
              + QString::number(b.error().size()) + " chars");

    // 7. A family name is font-file-controlled text: bidi
    // override / ESC control must not reach the UI verbatim
    // (spoofed family identity), while the name survives.
    check(writeExe(fake,
        "#!/bin/sh\nprintf 'Evil\\342\\200\\256fdp\\033[31m\\n'\n"),
        "bidi/control fake fc-list written");
    b.refresh(); waitIdle(app, b);
    const QString fam = b.families().isEmpty() ? QString()
        : b.families().first().toMap()
              .value(QStringLiteral("family")).toString();
    check(b.families().size() == 1 && fam.contains(QStringLiteral("Evil"))
              && !fam.contains(QChar(0x202e))
              && !fam.contains(QChar(0x1b)),
          "bidi/control stripped from family name: " + fam);

    // 8. Backend batch688 (testing569 F13, frontend572 left
    // backend async): refresh must not block the GUI thread
    // for the whole fc-list run (up to 10 s in production).
    check(writeExe(fake,
        "#!/bin/sh\nsleep 1\nprintf 'SlowFamily\\n'\n"),
        "slow fake fc-list written");
    qputenv("GLASS_FONTS_TEST_TIMEOUT_MS", "5000");
    bool timerFired = false;
    QTimer::singleShot(50, &app, [&] { timerFired = true; });
    QElapsedTimer elapsed; elapsed.start();
    b.refresh();
    const qint64 refreshMs = elapsed.elapsed();
    check(refreshMs < 300 && !timerFired,
          "slow fc-list: refresh returns without blocking GUI, "
          + QString::number(refreshMs) + " ms");
    for (int i = 0; i < 100 && (b.busy() || b.families().isEmpty()); ++i) {
        app.processEvents();
        QThread::msleep(50);
    }
    check(timerFired && b.families().size() == 1
              && b.error().isEmpty(),
          "slow fc-list: GUI timer fired, families delivered");

    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
