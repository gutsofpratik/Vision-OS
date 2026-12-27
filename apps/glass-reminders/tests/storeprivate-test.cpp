// Security batch1060: reminders.json (titles, notes, due
// dates, locations), reminder-lists.json and
// reminder-smartlists.json were saved via QSaveFile with no
// permissions set, so all three landed default-umask (0644,
// readable by other local accounts wherever home is
// traversable -- Messages batch1025, Contacts batch1030,
// Calendar batch1035, Mail batch1040 and Browser batch1045
// already save 0600). A pre-existing loose store also stayed
// loose forever. The daemon's remindd-state.json had the
// same shape (guard-pinned; the daemon is not linked here).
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
        "glass-reminders-storeprivate-test");
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QStringList stores = {
        dir + QStringLiteral("/reminders.json"),
        dir + QStringLiteral("/reminder-lists.json"),
        dir + QStringLiteral("/reminder-smartlists.json")};

    RemindersBackend rem;
    const QString id = rem.addItem(
        QStringLiteral("Private reminder"), QString(), 0,
        QString(), false, QStringLiteral("private notes"));
    check(!id.isEmpty() && rem.error().isEmpty(),
          "normal add succeeds, no save error");
    check(readAll(stores[0]).contains("private notes"),
          "reminders contents saved");
    for (const QString& p : stores)
        check(modeOf(p) == 0600,
              QStringLiteral("%1 saved owner-only (0600)")
                  .arg(QFileInfo(p).fileName()));

    // Pre-existing loose stores tighten on the next save.
    for (const QString& p : stores)
        QFile::setPermissions(p, QFileDevice::ReadOwner
            | QFileDevice::WriteOwner | QFileDevice::ReadGroup
            | QFileDevice::ReadOther);
    check(modeOf(stores[0]) == 0644, "stores loosened to 0644");
    check(!rem.addItem(QStringLiteral("Second"), QString(), 0,
                       QString(), false, QString()).isEmpty(),
          "second add succeeds");
    bool allTight = true;
    for (const QString& p : stores)
        allTight = allTight && modeOf(p) == 0600;
    check(allTight, "loose stores tightened to 0600 on save");
    check(readAll(stores[0]).contains("Private reminder")
              && readAll(stores[0]).contains("Second"),
          "both reminders survive tightening");

    std::printf("%s (%d failures)\n",
                failures ? "FAILURES" : "ALL PASS", failures);
    return failures ? 1 : 0;
}
