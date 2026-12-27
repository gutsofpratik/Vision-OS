// Security batch1145: stickies.json holds private note text,
// but saveList used a bare QFile WriteOnly|Truncate --
// default-umask 0644 (other local accounts could read the
// notes wherever the home directory is traversable;
// Passwords/Notes/Messages/Contacts/Calendar/Mail/Browser/
// Reminders already save 0600), Truncate followed a planted
// symlink at the store path and overwrote its target outside
// AppData, the write result was ignored (fake ok), and
// loadList readAll()ed any path unbounded (a FIFO store
// blocked startup forever, a device/oversize store streamed
// into memory). Save must be owner-only QSaveFile with the
// symlink dropped and the write checked; load must be
// regular-file-only and bounded.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0, checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static QString storePath() {
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/stickies.json");
}
static int modeOf(const QString& p) {
    struct stat st {};
    return ::stat(p.toUtf8().constData(), &st) == 0
        ? int(st.st_mode & 0777) : -1;
}
static void seed(const QByteArray& bytes, int mode = 0644) {
    QFile::remove(storePath());
    QFile f(storePath());
    if (f.open(QIODevice::WriteOnly)) { f.write(bytes); f.close(); }
    ::chmod(storePath().toUtf8().constData(), mode_t(mode));
}
static QByteArray readAll(const QString& p) {
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-stickies"));
    const QByteArray one =
        "[{\"id\":\"s1\",\"text\":\"secret note\","
        "\"colour\":\"#ffd60a\"}]";

    // Fresh store is born owner-only.
    QFile::remove(storePath());
    {
        StickiesBackend b;
        const QString id = b.createSticky();
        b.updateText(id, QStringLiteral("secret note"));
    } // destruction flushes the debounce
    check(modeOf(storePath()) == 0600, "fresh store mode 0600");
    check(readAll(storePath()).contains("secret note"),
          "fresh store holds the note");

    // A pre-existing loose store tightens on the next save.
    seed(one, 0644);
    {
        StickiesBackend b;
        check(b.stickies().size() == 1, "seed loads");
        b.cycleColour(QStringLiteral("s1"));
    }
    check(modeOf(storePath()) == 0600,
          "loose store tightens to 0600 on save");

    // A planted symlink is dropped, never followed: the target
    // outside AppData stays byte-exact and the store lands as a
    // regular owner-only file here.
    const QString target =
        QDir::tempPath() + QStringLiteral("/stickies-target-1145.txt");
    QFile::remove(target);
    { QFile t(target); t.open(QIODevice::WriteOnly);
      t.write("do not touch"); }
    QFile::remove(storePath());
    QFile::link(target, storePath());
    {
        StickiesBackend b; // loads target text (not JSON -> empty)
        b.createSticky();
    }
    check(readAll(target) == "do not touch",
          "symlink target untouched");
    check(!QFileInfo(storePath()).isSymLink()
              && QFileInfo(storePath()).isFile(),
          "store is a regular file, not the link");
    check(modeOf(storePath()) == 0600,
          "store after symlink drop is 0600");
    QFile::remove(target);

    // A FIFO store must not block startup, and the first save
    // replaces it with a regular owner-only file.
    QFile::remove(storePath());
    ::mkfifo(storePath().toUtf8().constData(), 0644);
    {
        StickiesBackend b;
        check(b.stickies().isEmpty(), "FIFO store loads empty");
        b.createSticky();
    }
    check(QFileInfo(storePath()).isFile()
              && modeOf(storePath()) == 0600,
          "FIFO replaced by regular 0600 store");

    // An oversize store is refused whole, never streamed in.
    QByteArray big = "[{\"id\":\"s1\",\"text\":\"";
    big += QByteArray(5 * 1024 * 1024, 'x');
    big += "\",\"colour\":\"#ffd60a\"}]";
    seed(big, 0600);
    {
        StickiesBackend b;
        check(b.stickies().isEmpty(), "oversize store loads empty");
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
