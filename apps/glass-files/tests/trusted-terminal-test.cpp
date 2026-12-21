// Integration harness: Files terminal launches must never be
// PATH-resolved (security batch56). "Open Terminal Here"
// (glass-terminal) and Terminal=true app wrapping
// (xdg-terminal-exec / $TERMINAL) were findExecutable-resolved
// and startDetached with the full inherited env, so a
// ~/.local/bin shadow ran as the terminal and LD_PRELOAD /
// BASH_ENV rode along. Trusted system dirs only, scrubbed env,
// honest absent error; temp-dir fake only under explicit
// GLASS_FILES_TEST_HARNESS=1. Fakes: non-temp shadow dir + temp
// harness bin (runner script).
#include "filesmodel.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QThread>
#include <cstdio>
#include <sys/stat.h>

static int failures = 0, checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL: %s\n", qPrintable(what)); }
}
static bool writeFake(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    f.write("#!/bin/sh\n"
            "{ echo \"ran:$0\"; echo \"args:$*\";"
            " echo \"LD_PRELOAD=${LD_PRELOAD-unset}\";"
            " echo \"BASH_ENV=${BASH_ENV-unset}\";"
            " echo \"PATH=$PATH\";"
            " echo \"CWD=${GLASS_TERMINAL_CWD-unset}\";"
            " echo \"SESSION=${GLASS_TEST_SESSION-unset}\";"
            " } >> \"$GLASS_TEST_MARKER\"\n");
    f.close();
    return ::chmod(qPrintable(path), 0755) == 0;
}
static QString markerText(const QString& marker) {
    QFile f(marker);
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()) : QString();
}
static bool waitMarker(const QString& marker, const QString& needle) {
    for (int i = 0; i < 100; ++i) {
        if (markerText(marker).contains(needle)) return true;
        QThread::msleep(20);
    }
    return false;
}
static bool trustedExists(const QString& name) {
    for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                          "/usr/sbin", "/usr/bin", "/sbin", "/bin"})
        if (QFileInfo(QLatin1String(d) + QLatin1Char('/') + name)
                .isExecutable())
            return true;
    return false;
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    const QString shadow = qEnvironmentVariable("TERM_SHADOW_BIN");
    const QString temp = qEnvironmentVariable("TERM_TEMP_BIN");
    const QString link = qEnvironmentVariable("TERM_LINK_BIN");
    const QString work = qEnvironmentVariable("TERM_WORK");
    check(!shadow.isEmpty() && !temp.isEmpty() && !link.isEmpty()
              && !work.isEmpty(),
          "runner dirs provided");
    const QString marker = work + QStringLiteral("/marker.txt");
    qputenv("GLASS_TEST_MARKER", marker.toUtf8());
    qputenv("GLASS_TEST_SESSION", "kept");
    qputenv("LD_PRELOAD", "/nonexistent/evil.so");
    qputenv("BASH_ENV", "/nonexistent/evil.sh");
    for (const QString& dir : {shadow, temp})
        for (const QString& name :
             {QStringLiteral("glass-terminal"),
              QStringLiteral("xdg-terminal-exec"),
              QStringLiteral("myterm")})
            check(writeFake(dir + QLatin1Char('/') + name),
                  "fake written " + dir + "/" + name);
    // Temp symlink whose canonical target is the home shadow.
    QFile::link(shadow + QStringLiteral("/glass-terminal"),
                link + QStringLiteral("/glass-terminal"));
    // Terminal=true app for the wrapping route.
    const QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
    QDir().mkpath(dataHome + QStringLiteral("/applications"));
    {
        QFile d(dataHome
                + QStringLiteral("/applications/termtest.desktop"));
        check(d.open(QIODevice::WriteOnly | QIODevice::Text),
              "desktop fixture written");
        d.write("[Desktop Entry]\nType=Application\n"
                "Name=Term Test\nExec=/bin/true %f\n"
                "Terminal=true\nMimeType=text/plain;\n");
    }
    const QString file = work + QStringLiteral("/note.txt");
    { QFile f(file); f.open(QIODevice::WriteOnly); f.write("hi\n"); }

    FilesModel model;
    QString lastError;
    QObject::connect(&model, &FilesModel::error,
                     [&](const QString& m) { lastError = m; });
    model.navigate(work);
    const auto reset = [&] {
        QFile::remove(marker);
        lastError.clear();
    };

    // 1. No opt-in: home shadow glass-terminal must not run.
    if (!trustedExists(QStringLiteral("glass-terminal"))) {
        reset();
        qunsetenv("GLASS_FILES_TEST_HARNESS");
        qputenv("PATH", (shadow + ":/usr/bin:/bin").toUtf8());
        check(!model.openTerminalHere(),
              "no opt-in: shadow glass-terminal refused");
        QThread::msleep(200);
        check(!markerText(marker).contains("ran:"),
              "no opt-in: shadow glass-terminal never ran");
        check(lastError.contains("not installed"),
              "no opt-in: honest absent error (" + lastError + ")");
    }
    // 2. Opt-in but only home shadow on PATH: still refused.
    if (!trustedExists(QStringLiteral("glass-terminal"))) {
        reset();
        qputenv("GLASS_FILES_TEST_HARNESS", "1");
        qputenv("PATH", (shadow + ":/usr/bin:/bin").toUtf8());
        check(!model.openTerminalHere(),
              "opt-in: home shadow still refused");
        QThread::msleep(200);
        check(!markerText(marker).contains("ran:"),
              "opt-in: home shadow never ran");
    }
    // 3. Opt-in, temp symlink -> home shadow: refused (canonical).
    if (!trustedExists(QStringLiteral("glass-terminal"))) {
        reset();
        qputenv("GLASS_FILES_TEST_HARNESS", "1");
        qputenv("PATH", (link + ":/usr/bin:/bin").toUtf8());
        check(!model.openTerminalHere(),
              "opt-in: temp symlink to shadow refused");
        QThread::msleep(200);
        check(!markerText(marker).contains("ran:"),
              "opt-in: symlinked shadow never ran");
    }
    // 4. Opt-in temp fake: runs, env scrubbed, session+CWD kept.
    {
        reset();
        qputenv("GLASS_FILES_TEST_HARNESS", "1");
        qputenv("PATH", (temp + ":/usr/bin:/bin").toUtf8());
        check(model.openTerminalHere(), "opt-in: temp fake runs");
        check(waitMarker(marker, "glass-terminal"),
              "opt-in: temp fake marker");
        const QString m = markerText(marker);
        check(m.contains("LD_PRELOAD=unset")
                  && m.contains("BASH_ENV=unset"),
              "opt-in: loader/shell hooks scrubbed");
        check(m.contains("PATH=/usr/local/sbin:/usr/local/bin:"),
              "opt-in: trusted PATH pinned");
        check(m.contains("CWD=" + work), "opt-in: terminal CWD kept");
        check(m.contains("SESSION=kept"), "opt-in: session env kept");
    }
    // 5. Opt-in removed again: temp fake refused.
    if (!trustedExists(QStringLiteral("glass-terminal"))) {
        reset();
        qunsetenv("GLASS_FILES_TEST_HARNESS");
        qputenv("PATH", (temp + ":/usr/bin:/bin").toUtf8());
        check(!model.openTerminalHere(),
              "opt-in removed: temp fake refused");
        QThread::msleep(200);
        check(!markerText(marker).contains("ran:"),
              "opt-in removed: temp fake never ran");
    }
    // 6. Terminal=true app, no opt-in, shadow xdg-terminal-exec
    //    + shadow $TERMINAL: neither runs, honest error.
    if (!trustedExists(QStringLiteral("xdg-terminal-exec"))) {
        reset();
        qunsetenv("GLASS_FILES_TEST_HARNESS");
        qputenv("PATH", (shadow + ":/usr/bin:/bin").toUtf8());
        qputenv("TERMINAL", "myterm");
        check(!model.openWithPaths({file},
                                   QStringLiteral("termtest.desktop"),
                                   false),
              "terminal app no opt-in: shadow launcher refused");
        QThread::msleep(200);
        check(!markerText(marker).contains("ran:"),
              "terminal app no opt-in: shadow never ran");
        check(lastError.contains("no terminal"),
              "terminal app no opt-in: honest error (" + lastError
                  + ")");
    }
    // 7. Terminal=true app, opt-in temp xdg-terminal-exec fake:
    //    runs with -- argv, env scrubbed.
    {
        reset();
        qputenv("GLASS_FILES_TEST_HARNESS", "1");
        qputenv("PATH", (temp + ":/usr/bin:/bin").toUtf8());
        qunsetenv("TERMINAL");
        check(model.openWithPaths({file},
                                  QStringLiteral("termtest.desktop"),
                                  false),
              "terminal app opt-in: temp launcher runs");
        check(waitMarker(marker, "xdg-terminal-exec"),
              "terminal app opt-in: launcher marker");
        const QString m = markerText(marker);
        check(m.contains("args:-- /bin/true " + file),
              "terminal app opt-in: -- argv passed (" + m + ")");
        check(m.contains("LD_PRELOAD=unset")
                  && m.contains("BASH_ENV=unset"),
              "terminal app opt-in: hooks scrubbed");
    }
    // 8. $TERMINAL routes (no xdg fake on PATH): home absolute
    //    and home name refused; temp absolute under opt-in runs
    //    with -e. Skipped if a trusted xdg-terminal-exec would
    //    legitimately win instead.
    if (!trustedExists(QStringLiteral("xdg-terminal-exec"))) {
        reset();
        qputenv("GLASS_FILES_TEST_HARNESS", "1");
        qputenv("PATH", "/usr/bin:/bin");
        qputenv("TERMINAL",
                (shadow + QStringLiteral("/myterm")).toUtf8());
        check(!model.openWithPaths({file},
                                   QStringLiteral("termtest.desktop"),
                                   false),
              "$TERMINAL home absolute refused");
        QThread::msleep(200);
        check(!markerText(marker).contains("ran:"),
              "$TERMINAL home absolute never ran");
        reset();
        qputenv("PATH", (shadow + ":/usr/bin:/bin").toUtf8());
        qputenv("TERMINAL", "myterm");
        check(!model.openWithPaths({file},
                                   QStringLiteral("termtest.desktop"),
                                   false),
              "$TERMINAL home name refused");
        QThread::msleep(200);
        check(!markerText(marker).contains("ran:"),
              "$TERMINAL home name never ran");
        reset();
        qputenv("PATH", "/usr/bin:/bin");
        qputenv("TERMINAL",
                (temp + QStringLiteral("/myterm")).toUtf8());
        check(model.openWithPaths({file},
                                  QStringLiteral("termtest.desktop"),
                                  false),
              "$TERMINAL temp absolute opt-in runs");
        check(waitMarker(marker, "myterm"),
              "$TERMINAL temp absolute marker");
        check(markerText(marker)
                  .contains("args:-e /bin/true " + file),
              "$TERMINAL temp absolute: -e argv passed");
    }
    std::printf("%d checks, %d failure(s)\n", checks, failures);
    if (!failures) std::printf("ALL PASS\n");
    return failures ? 1 : 0;
}
