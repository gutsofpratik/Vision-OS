// Backend batch668: runBuffer captured stdout/stderr with
// waitForFinished()+readAll() and no bound, so a program that
// prints a lot (the classic accidental infinite/oversize print)
// buffered it all in QProcess, then again as a QString handed to
// the QML output pane -- freezing/OOMing Code instead of being
// stopped at a sane output limit. The child's stdin was also
// left open, so input() blocked for the whole 5 s timeout even
// though the editor has no way to type into the run.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0;
static void check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++failures;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("GlassOS"));
    QCoreApplication::setApplicationName(QStringLiteral("glass-code"));
    QTemporaryDir home;
    if (!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/data")).toUtf8());

    CodeBackend backend;
    if (backend.interpreterFor(QStringLiteral("python")).isEmpty()) {
        std::printf("SKIP no python3 interpreter\n");
        return 0;
    }
    auto run = [&backend](const QString& code, qint64* elapsedMs) {
        QElapsedTimer timer;
        timer.start();
        QVariantMap r = backend
            .runBuffer(QStringLiteral("python"), code)
            .toMap();
        *elapsedMs = timer.elapsed();
        return r;
    };

    qint64 ms = 0;
    QVariantMap r = run(QStringLiteral("print('hello 668')\n"), &ms);
    check("normal run exact",
          r.value(QStringLiteral("ok")).toBool()
              && r.value(QStringLiteral("output")).toString()
                     == QStringLiteral("hello 668\n"));

    r = run(QStringLiteral(
                "import sys; sys.stderr.write('oops\\n'); "
                "sys.exit(3)\n"),
            &ms);
    check("stderr and exit code preserved",
          !r.value(QStringLiteral("ok")).toBool()
              && r.value(QStringLiteral("exitCode")).toInt() == 3
              && r.value(QStringLiteral("output")).toString()
                     .contains(QStringLiteral("oops")));

    // Output under the cap is preserved byte-exact.
    r = run(QStringLiteral(
                "import sys; sys.stdout.write('y' * 100000)\n"),
            &ms);
    check("100k output preserved exact",
          r.value(QStringLiteral("ok")).toBool()
              && r.value(QStringLiteral("output")).toString().size()
                     == 100000);

    // Oversize stdout: stopped at the limit, promptly (the
    // program then sleeps 30 s), with the truncation named --
    // never megabytes buffered and presented as complete.
    r = run(QStringLiteral(
                "import sys, time; "
                "sys.stdout.write('x' * 4000000); "
                "sys.stdout.flush(); time.sleep(30)\n"),
            &ms);
    const QString bigOut = r.value(QStringLiteral("output")).toString();
    check("oversize stdout capped",
          bigOut.size() <= 256 * 1024 + 512);
    check("oversize stdout named, not fake-ok",
          !r.value(QStringLiteral("ok")).toBool()
              && r.value(QStringLiteral("error")).toString()
                     .contains(QStringLiteral("output"),
                               Qt::CaseInsensitive));
    check("oversize stdout stopped promptly", ms < 4000);

    // Same bound on stderr.
    r = run(QStringLiteral(
                "import sys, time; "
                "sys.stderr.write('e' * 4000000); "
                "sys.stderr.flush(); time.sleep(30)\n"),
            &ms);
    check("oversize stderr capped and stopped promptly",
          r.value(QStringLiteral("output")).toString().size()
                  <= 256 * 1024 + 512
              && !r.value(QStringLiteral("ok")).toBool()
              && ms < 4000);

    // No stdin in the editor: input() must see EOF at once,
    // not block until the 5 s timeout kills the run.
    r = run(QStringLiteral("name = input()\nprint(name)\n"), &ms);
    check("input() gets EOF promptly, not the timeout",
          ms < 4000
              && !r.value(QStringLiteral("error")).toString()
                      .contains(QStringLiteral("Timed out"))
              && r.value(QStringLiteral("output")).toString()
                     .contains(QStringLiteral("EOFError")));

    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
