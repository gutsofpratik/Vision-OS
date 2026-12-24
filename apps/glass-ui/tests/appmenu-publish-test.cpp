// GlassAppMenu publish-side harness (batch488): the payload a
// GlassWindow publishes on every canUndo flip must be bounded
// and display-safe before it is stored/sent, and a missing or
// squatted shell must not turn typing into a GetNameOwner
// query per keystroke. Run under dbus-run-session (see
// run-appmenu-test.sh); no shell owns org.glassos.ShellMenu,
// so every publish takes the held/verify path.
#include "glassappmenu.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QThread>
#include <cstdio>

static int checks = 0, failures = 0;
static void check(bool ok, const char* what) {
    ++checks;
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}
static void pump(int ms) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents();
        QThread::msleep(5);
    }
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    // Count GetNameOwner queries on the private session bus.
    QProcess monitor;
    monitor.start(QStringLiteral("dbus-monitor"),
                  {QStringLiteral("--session"),
                   QStringLiteral("interface='org.freedesktop.DBus',"
                                  "member='GetNameOwner'")});
    monitor.waitForStarted(3000);
    pump(300);

    GlassAppMenu menu;
    // Identity payload: oversized + bidi/control spoofing.
    const QString evilName = QString(5000, QLatin1Char('A'))
        + QStringLiteral("\u202Egnp.exe\u0007\u2066");
    menu.publishFocused(QStringLiteral("org.glassos.files"), evilName,
                        QString(5000, QLatin1Char('T')),
                        QStringLiteral("[]"), false, false, false);
    check(menu.appName().size() <= 128,
          "appName bounded to shell cap 128");
    check(!menu.appName().contains(QChar(0x202E))
              && !menu.appName().contains(QChar(0x0007))
              && !menu.appName().contains(QChar(0x2066)),
          "appName bidi/control stripped");
    // Oversized appId (shell validGlassAppId caps at 96) must
    // not latch as published identity.
    GlassAppMenu menu2;
    menu2.publishFocused(QStringLiteral("org.glassos.")
                             + QString(500, QLatin1Char('x')),
                         QStringLiteral("X"), QStringLiteral("t"),
                         QStringLiteral("[]"), false, false, false);
    check(menu2.appId().isEmpty(), "oversized appId rejected");

    // Typing storm while shell absent: 60 canUndo flips.
    for (int i = 0; i < 60; ++i) {
        menu.publishFocused(QStringLiteral("org.glassos.files"),
                            QStringLiteral("Files"),
                            QStringLiteral("title"),
                            QStringLiteral("[]"), false, i % 2 == 0,
                            false);
        pump(10);
    }
    pump(700);
    monitor.terminate();
    monitor.waitForFinished(3000);
    const QString log = QString::fromUtf8(monitor.readAllStandardOutput());
    const int queries = log.count(QStringLiteral("member=GetNameOwner"));
    std::printf("GetNameOwner queries during storm: %d\n", queries);
    check(queries <= 4, "verify queries rate-bounded while typing");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
