// Backend harness (backend118, savefailure): a Reminders save whose
// write fails partway (disk full / file-size limit) must report
// failure, keep the previous reminders.json byte-exact, and surface
// `error` so addItem returns "" -- never rename a truncated
// QSaveFile temp over the store and clear the error. RLIMIT_FSIZE
// stands in for a full disk; XDG_DATA_HOME is a throwaway dir set
// by the runner.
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

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-reminders-savefailure-test");
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    const QString store = dir + QStringLiteral("/reminders.json");

    RemindersBackend rem;
    const QString id = rem.addItem(QStringLiteral("keep me"),
                                   QString(), 0, QString(), false,
                                   QStringLiteral("original notes"));
    check(!id.isEmpty(), "normal add succeeds");
    const QByteArray before = readAll(store);
    check(before.contains("keep me"), "normal save contents exact");
    check(rem.error().isEmpty(), "normal save carries no error");

    std::signal(SIGXFSZ, SIG_IGN);
    struct rlimit lim {};
    getrlimit(RLIMIT_FSIZE, &lim);
    const rlim_t savedSoft = lim.rlim_cur;
    lim.rlim_cur = 4096;
    check(setrlimit(RLIMIT_FSIZE, &lim) == 0, "file-size cap set");
    const QString big = QString(64 * 1024, QLatin1Char('x'))
        + QStringLiteral("TAILMARKER");
    const QString newId = rem.addItem(QStringLiteral("big one"),
                                      QString(), 0, QString(), false, big);
    const QString addError = rem.error();
    const QByteArray during = readAll(store);
    lim.rlim_cur = savedSoft;
    setrlimit(RLIMIT_FSIZE, &lim);

    check(newId.isEmpty(), "short-write add reports failure");
    check(!addError.isEmpty(), "short-write add surfaces an error");
    check(during == before,
          "previous reminders.json byte-exact after short write");
    const QStringList leftovers = QDir(dir).entryList(QDir::Files);
    bool tempLeft = false;
    for (const QString& name : leftovers)
        if (!name.endsWith(QStringLiteral(".json"))) tempLeft = true;
    check(!tempLeft, "no temp file left behind");

    check(!rem.addItem(QStringLiteral("back again"), QString(), 0,
                       QString(), false, QString()).isEmpty(),
          "save recovers when space returns");
    check(readAll(store).contains("back again")
              && rem.error().isEmpty(),
          "recovered save contents exact, error cleared");

    std::printf("%s (%d failures)\n",
                failures ? "FAILURES" : "ALL PASS", failures);
    return failures ? 1 : 0;
}
