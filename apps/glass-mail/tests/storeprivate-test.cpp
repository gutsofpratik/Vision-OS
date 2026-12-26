// Security batch1040: drafts.json (private draft recipients,
// subjects, bodies) and account.json (name, email, IMAP/SMTP
// hosts) were saved by a bare QFile WriteOnly|Truncate: both
// landed default-umask (0644, readable by other local accounts
// wherever home is traversable -- Passwords, Notes, Messages
// batch1025, Contacts batch1030 and Calendar batch1035 already
// save 0600), and Truncate follows a planted symlink at either
// store path, overwriting its target outside AppData.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <cstdio>
#include <sys/stat.h>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QByteArray readAll(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static mode_t modeOf(const QString& path) {
    struct stat st {};
    return ::stat(qPrintable(path), &st) == 0
        ? (st.st_mode & 0777) : mode_t(0);
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName(
        "glass-mail-storeprivate-test");
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString drafts = dir + QStringLiteral("/drafts.json");
    const QString account = dir + QStringLiteral("/account.json");
    const QString victim = dir + QStringLiteral("/victim.txt");
    {
        QFile v(victim);
        check(v.open(QIODevice::WriteOnly), "victim planted");
        v.write("do not overwrite\n");
    }
    check(QFile::link(victim, drafts),
          "drafts symlink planted");

    MailBackend b;
    const QString id = b.saveDraft(
        QString(), QStringLiteral("alice@example.invalid"),
        QStringLiteral("private subject"),
        QStringLiteral("private body"));
    check(!id.isEmpty(), "draft saved");
    check(b.error().isEmpty(), "no save error");
    check(readAll(victim) == "do not overwrite\n",
          "symlink target untouched by save");
    check(!QFileInfo(drafts).isSymLink(),
          "drafts store is a regular file, not the link");
    check(readAll(drafts).contains("private body"),
          "drafts contents saved");
    check(modeOf(drafts) == 0600,
          "drafts saved owner-only (0600)");
    check(modeOf(account) == 0600,
          "account saved owner-only (0600)");

    // Pre-existing loose stores tighten on the next save.
    for (const QString& p : {drafts, account})
        QFile::setPermissions(p, QFileDevice::ReadOwner
            | QFileDevice::WriteOwner | QFileDevice::ReadGroup
            | QFileDevice::ReadOther);
    check(modeOf(drafts) == 0644 && modeOf(account) == 0644,
          "stores loosened to 0644");
    b.saveAccount(QStringLiteral("Alice Example"),
                  QStringLiteral("alice@example.invalid"),
                  QStringLiteral("imap.example.invalid"),
                  QStringLiteral("smtp.example.invalid"));
    check(modeOf(drafts) == 0600 && modeOf(account) == 0600,
          "loose stores tightened to 0600 on save");
    check(readAll(account).contains("imap.example.invalid"),
          "account contents exact");
    check(readAll(drafts).contains("private body"),
          "drafts survive account save");

    std::printf("%s (%d failures)\n",
                failures ? "FAILURES" : "ALL PASS", failures);
    return failures ? 1 : 0;
}
