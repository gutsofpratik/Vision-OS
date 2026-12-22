// Backend harness (backend119, savefailure): a Passwords vault
// save whose write fails partway (disk full / file-size limit)
// must surface `error` and keep the previous vault.json
// byte-exact -- never truncate the vault in place and report
// success. Same for the passphrase hash file: a short write
// must return false, stay locked, and keep the previous hash
// so the original passphrase still unlocks. RLIMIT_FSIZE
// stands in for a full disk; XDG_DATA_HOME is a throwaway dir
// set by the runner.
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
static void capFiles(rlim_t bytes, rlim_t* saved) {
    struct rlimit lim {};
    getrlimit(RLIMIT_FSIZE, &lim);
    *saved = lim.rlim_cur;
    lim.rlim_cur = bytes;
    setrlimit(RLIMIT_FSIZE, &lim);
}
static void uncapFiles(rlim_t saved) {
    struct rlimit lim {};
    getrlimit(RLIMIT_FSIZE, &lim);
    lim.rlim_cur = saved;
    setrlimit(RLIMIT_FSIZE, &lim);
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-passwords-savefailure-test");
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    const QString vault = dir + QStringLiteral("/vault.json");
    const QString pass = dir + QStringLiteral("/passphrase.sha256");

    PasswordsBackend pw;
    check(pw.setPassphrase(QStringLiteral("correct horse")),
          "normal setPassphrase succeeds");
    pw.addEntry(QStringLiteral("keep me"), QStringLiteral("user"),
                QStringLiteral("s3cret"), QStringLiteral("original notes"));
    const QByteArray vaultBefore = readAll(vault);
    const QByteArray passBefore = readAll(pass);
    check(vaultBefore.contains("keep me"), "normal vault save contents exact");
    check(pw.error().isEmpty(), "normal save carries no error");
    check((QFile::permissions(vault)
           & (QFileDevice::ReadGroup | QFileDevice::ReadOther)) == 0,
          "vault stays owner-only after save");

    std::signal(SIGXFSZ, SIG_IGN);
    rlim_t saved = 0;
    capFiles(4096, &saved);
    const QString big = QString(64 * 1024, QLatin1Char('x'))
        + QStringLiteral("TAILMARKER");
    pw.addEntry(QStringLiteral("big one"), QStringLiteral("user"),
                QStringLiteral("s3cret"), big);
    const QString addError = pw.error();
    const QByteArray vaultDuring = readAll(vault);
    uncapFiles(saved);

    check(!addError.isEmpty(), "short-write add surfaces an error");
    check(vaultDuring == vaultBefore,
          "previous vault.json byte-exact after short write");

    pw.lock();
    capFiles(16, &saved);
    const bool passOk = pw.setPassphrase(QStringLiteral("replacement pass"));
    const QString passError = pw.error();
    const QByteArray passDuring = readAll(pass);
    uncapFiles(saved);

    check(!passOk, "short-write setPassphrase reports failure");
    check(!passError.isEmpty(), "short-write setPassphrase surfaces an error");
    check(pw.locked(), "short-write setPassphrase stays locked");
    check(passDuring == passBefore,
          "previous passphrase hash byte-exact after short write");
    check(pw.unlock(QStringLiteral("correct horse")),
          "original passphrase still unlocks");

    const QStringList leftovers = QDir(dir).entryList(QDir::Files);
    bool tempLeft = false;
    for (const QString& name : leftovers)
        if (name != QStringLiteral("vault.json")
            && name != QStringLiteral("deleted.json")
            && name != QStringLiteral("passphrase.sha256"))
            tempLeft = true;
    check(!tempLeft, "no temp file left behind");

    pw.addEntry(QStringLiteral("back again"), QStringLiteral("user"),
                QStringLiteral("s3cret"), QString());
    check(readAll(vault).contains("back again") && pw.error().isEmpty(),
          "save recovers exact when space returns, error cleared");

    std::printf("%s (%d failures)\n",
                failures ? "FAILURES" : "ALL PASS", failures);
    return failures ? 1 : 0;
}
