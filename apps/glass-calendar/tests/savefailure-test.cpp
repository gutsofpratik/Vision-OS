// Backend harness (backend batch120): a short write (full disk /
// size limit) must never commit a truncated events.json over the
// previous store or claim success. RLIMIT_FSIZE caps the QSaveFile
// temp write; the previous events.json must stay byte-exact, the
// add must return "" with an honest error, and saving must recover
// once the cap lifts. Data lands in the throwaway XDG_DATA_HOME
// the runner sets. Run via tests/run-savefailure-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <csignal>
#include <cstdio>
#include <sys/resource.h>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QByteArray readAll(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static void capFileSize(rlim_t bytes) {
    struct rlimit rl;
    getrlimit(RLIMIT_FSIZE, &rl);
    rl.rlim_cur = bytes;
    setrlimit(RLIMIT_FSIZE, &rl);
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-calendar"));
    std::signal(SIGXFSZ, SIG_IGN);
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString path = dir + QStringLiteral("/events.json");

    QString firstId;
    {
        CalendarBackend b;
        firstId = b.addEvent(QStringLiteral("Keep me"),
                             QStringLiteral("2026-12-24"),
                             QStringLiteral("10:00"), QStringLiteral("11:00"),
                             QString(), QStringLiteral("original notes"),
                             QStringLiteral("blue"));
        check(!firstId.isEmpty() && b.error().isEmpty(),
              "normal add succeeds with no error");
    }
    const QByteArray before = readAll(path);
    check(!before.isEmpty(), "events.json written");

    {
        CalendarBackend b;
        // Cap below the new JSON size: the temp write goes short.
        capFileSize(1024);
        const QString id = b.addEvent(
            QStringLiteral("Too big"), QStringLiteral("2026-12-25"),
            QStringLiteral("10:00"), QStringLiteral("11:00"), QString(),
            QString(8000, QLatin1Char('x')), QStringLiteral("blue"));
        capFileSize(RLIM_INFINITY);
        check(id.isEmpty(), "short-write add returns no fake id");
        check(b.error().contains(QStringLiteral("Could not write")),
              "short-write add surfaces honest error");
        check(readAll(path) == before,
              "previous events.json byte-exact after short write");
        const QStringList leftovers = QDir(dir).entryList(
            {QStringLiteral("*.tmp*"), QStringLiteral(".qt_temp*")},
            QDir::Files | QDir::Hidden);
        check(leftovers.isEmpty(), "no temp file left behind");
    }
    {
        CalendarBackend b;
        check(b.eventsOn(QStringLiteral("2026-12-24")).size() == 1,
              "original event still loads after short write");
        const QString id = b.addEvent(
            QStringLiteral("Recovered"), QStringLiteral("2026-12-26"),
            QStringLiteral("10:00"), QStringLiteral("11:00"), QString(),
            QString(8000, QLatin1Char('y')), QStringLiteral("blue"));
        check(!id.isEmpty() && b.error().isEmpty(),
              "save recovers once the cap lifts");
    }
    {
        CalendarBackend b;
        check(b.eventsOn(QStringLiteral("2026-12-24")).size() == 1
                  && b.eventsOn(QStringLiteral("2026-12-26")).size() == 1,
              "both events exact after recovery reload");
    }
    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
