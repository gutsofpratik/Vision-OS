// Backend harness (backend117, savefailure): a Messages save whose
// write fails partway (disk full / file-size limit) must report
// failure, keep the previous conversations.json byte-exact, and
// roll the in-memory change back -- never rename a truncated temp
// over the store and clear the error. RLIMIT_FSIZE stands in for a
// full disk; XDG_DATA_HOME is a throwaway dir set by the runner.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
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
    QCoreApplication::setApplicationName("glass-messages-savefailure-test");

    MessagesBackend b;
    const QString id = b.createConversation(QStringLiteral("Alice"));
    check(!id.isEmpty(), "conversation created");
    check(b.sendMessage(id, QStringLiteral("keep me")),
          "normal send succeeds");
    const QByteArray before = readAll(b.storagePath());
    check(before.contains("keep me"), "normal save contents exact");
    check(b.error().isEmpty(), "normal save carries no error");

    std::signal(SIGXFSZ, SIG_IGN);
    struct rlimit lim {};
    getrlimit(RLIMIT_FSIZE, &lim);
    const rlim_t savedSoft = lim.rlim_cur;
    lim.rlim_cur = 4096;
    check(setrlimit(RLIMIT_FSIZE, &lim) == 0, "file-size cap set");
    const QString big = QString(64 * 1024, QLatin1Char('x'))
        + QStringLiteral("TAILMARKER");
    const bool sent = b.sendMessage(id, big);
    const QString sendError = b.error();
    const QString newId = b.createConversation(big); // oversized name: same short write
    const QByteArray during = readAll(b.storagePath());
    lim.rlim_cur = savedSoft;
    setrlimit(RLIMIT_FSIZE, &lim);

    check(!sent, "short-write send reports failure");
    check(!sendError.isEmpty(), "short-write send surfaces an error");
    check(newId.isEmpty(), "short-write create reports failure");
    check(during == before,
          "previous conversations.json byte-exact after short writes");
    check(b.conversations().size() == 1
              && b.messagesFor(id).size() == 1,
          "in-memory change rolled back after short write");
    const QStringList leftovers = QDir(
        QFileInfo(b.storagePath()).absolutePath())
        .entryList(QDir::Files);
    check(leftovers == QStringList{QStringLiteral("conversations.json")},
          "no temp file left behind");

    check(b.sendMessage(id, QStringLiteral("back again")),
          "save recovers when space returns");
    check(readAll(b.storagePath()).contains("back again")
              && b.error().isEmpty(),
          "recovered save contents exact, error cleared");

    std::printf("%s (%d failures)\n",
                failures ? "FAILURES" : "ALL PASS", failures);
    return failures ? 1 : 0;
}
