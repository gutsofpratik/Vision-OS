// Security batch1030: contacts.json holds private address-book
// data (names, emails, phone numbers, orgs, notes), but saveList
// used a bare QFile WriteOnly|Truncate: the store landed with
// default-umask permissions (other local accounts could read it
// wherever the home directory is traversable -- Passwords, Notes
// and Messages batch1025 already save 0600), and Truncate follows
// a planted symlink at the store path, overwriting its target
// outside AppData with the contacts JSON.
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
        "glass-contacts-storeprivate-test");
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString store = dir + QStringLiteral("/contacts.json");
    const QString victim = dir + QStringLiteral("/victim.txt");
    {
        QFile v(victim);
        check(v.open(QIODevice::WriteOnly), "victim planted");
        v.write("do not overwrite\n");
    }
    check(QFile::link(victim, store), "store symlink planted");

    ContactsBackend b;
    const QString id = b.saveContact(
        QString(), QStringLiteral("Alice Example"),
        QStringLiteral("alice@example.invalid"),
        QStringLiteral("+1-555-0100"), QStringLiteral("Example Org"),
        QStringLiteral("private note"));
    check(!id.isEmpty(), "contact saved");
    check(b.error().isEmpty(), "no save error");
    check(readAll(victim) == "do not overwrite\n",
          "symlink target untouched by save");
    check(!QFileInfo(store).isSymLink(),
          "store is a regular file, not the planted link");
    check(readAll(store).contains("alice@example.invalid"),
          "store contents saved");
    check(modeOf(store) == 0600, "store saved owner-only (0600)");

    // A pre-existing loose store tightens on the next save.
    QFile::setPermissions(store, QFileDevice::ReadOwner
        | QFileDevice::WriteOwner | QFileDevice::ReadGroup
        | QFileDevice::ReadOther);
    check(modeOf(store) == 0644, "store loosened to 0644");
    check(!b.saveContact(id, QStringLiteral("Alice Example"),
              QStringLiteral("alice@example.invalid"),
              QStringLiteral("+1-555-0100"),
              QStringLiteral("Example Org"),
              QStringLiteral("updated note")).isEmpty(),
          "second save succeeds");
    check(modeOf(store) == 0600,
          "loose store tightened to 0600 on save");
    check(readAll(store).contains("updated note"),
          "second save contents exact");

    std::printf("%s (%d failures)\n",
                failures ? "FAILURES" : "ALL PASS", failures);
    return failures ? 1 : 0;
}
