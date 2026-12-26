// Security batch1045: history.json (visited/search addresses
// with timestamps) and bookmarks.json (saved titles/addresses)
// were saved by a bare QFile WriteOnly|Truncate: both landed
// default-umask (0644, readable by other local accounts
// wherever home is traversable -- Passwords, Notes, Messages
// batch1025, Contacts batch1030, Calendar batch1035 and Mail
// batch1040 already save 0600), and Truncate follows a planted
// symlink at either store path, overwriting its target outside
// AppData.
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
        "glass-browser-storeprivate-test");
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString bookmarks = dir + QStringLiteral("/bookmarks.json");
    const QString history = dir + QStringLiteral("/history.json");
    const QString victim = dir + QStringLiteral("/victim.txt");
    {
        QFile v(victim);
        check(v.open(QIODevice::WriteOnly), "victim planted");
        v.write("do not overwrite\n");
    }
    check(QFile::link(victim, history),
          "history symlink planted");

    BrowserBackend b;
    b.addBookmark(QStringLiteral("Private Place"),
                  QStringLiteral("https://example.invalid/private"));
    check(b.error().isEmpty(), "no save error");
    check(readAll(victim) == "do not overwrite\n",
          "symlink target untouched by save");
    check(!QFileInfo(history).isSymLink(),
          "history store is a regular file, not the link");
    check(readAll(bookmarks).contains("example.invalid/private"),
          "bookmarks contents saved");
    check(modeOf(bookmarks) == 0600,
          "bookmarks saved owner-only (0600)");
    check(modeOf(history) == 0600,
          "history saved owner-only (0600)");

    // Pre-existing loose stores tighten on the next save.
    for (const QString& p : {bookmarks, history})
        QFile::setPermissions(p, QFileDevice::ReadOwner
            | QFileDevice::WriteOwner | QFileDevice::ReadGroup
            | QFileDevice::ReadOther);
    check(modeOf(bookmarks) == 0644 && modeOf(history) == 0644,
          "stores loosened to 0644");
    b.clearHistory();
    check(modeOf(bookmarks) == 0600 && modeOf(history) == 0600,
          "loose stores tightened to 0600 on save");
    check(readAll(bookmarks).contains("example.invalid/private"),
          "bookmarks survive history clear");

    std::printf("%s (%d failures)\n",
                failures ? "FAILURES" : "ALL PASS", failures);
    return failures ? 1 : 0;
}
