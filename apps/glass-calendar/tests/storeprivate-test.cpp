// Security batch1035: events.json (titles, locations, notes,
// attendees) and caldav.json (account server/user/email,
// calendars, tombstones) are private, but saveList/saveSyncState
// used bare QSaveFile: stores landed default-umask (0644, readable
// by other local accounts wherever home is traversable --
// Passwords/Notes/Messages batch1025/Contacts batch1030 already
// save 0600) and QSaveFile commit follows a planted symlink at
// the store path, writing over its target outside AppData.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static int modeOf(const QString& p) {
    struct stat st {};
    return ::stat(qPrintable(p), &st) == 0 ? int(st.st_mode & 0777) : -1;
}
static QByteArray readAll(const QString& p) {
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-calendar"));
    ::umask(022);
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString events = dir + QStringLiteral("/events.json");
    const QString caldav = dir + QStringLiteral("/caldav.json");
    const QString victim = dir + QStringLiteral("/../victim.txt");
    { QFile v(victim); v.open(QIODevice::WriteOnly); v.write("victim"); }

    {
        CalendarBackend b;
        const QString id = b.addEvent(
            QStringLiteral("Dentist"), QStringLiteral("2026-12-27"),
            QStringLiteral("10:00"), QStringLiteral("11:00"),
            QStringLiteral("Clinic"), QStringLiteral("private notes"),
            QStringLiteral("blue"));
        check(!id.isEmpty(), "addEvent succeeds");
    }
    check(modeOf(events) == 0600, "events.json is 0600");
    check(readAll(events).contains("private notes"),
          "events.json holds the event");

    // Planted symlink at events.json: next save must not follow it.
    QFile::remove(events);
    check(QFile::link(victim, events), "plant events symlink");
    {
        CalendarBackend b;
        b.addEvent(QStringLiteral("Second"), QStringLiteral("2026-12-28"),
                   QStringLiteral("09:00"), QStringLiteral("10:00"),
                   QString(), QString(), QStringLiteral("red"));
    }
    check(readAll(victim) == "victim", "events symlink target untouched");
    check(!QFileInfo(events).isSymLink(), "events.json no longer a symlink");
    check(modeOf(events) == 0600, "events.json 0600 after symlink save");

    // caldav.json via setDefaultCalendar -> saveSyncState.
    check(QFile::link(victim, caldav), "plant caldav symlink");
    {
        CalendarBackend b;
        b.setDefaultCalendar(QStringLiteral("https://example.invalid/cal/"));
    }
    check(readAll(victim) == "victim", "caldav symlink target untouched");
    check(!QFileInfo(caldav).isSymLink(), "caldav.json no longer a symlink");
    check(modeOf(caldav) == 0600, "caldav.json is 0600");

    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
