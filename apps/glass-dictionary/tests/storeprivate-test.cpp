// Security batch1155: dictionary.json holds the user's own
// words and definitions, but saveList used a bare QFile
// WriteOnly|Truncate -- default-umask 0644 (other local
// accounts could read them wherever the home directory is
// traversable; Passwords/Notes/Messages/Contacts/Calendar/
// Mail/Browser/Reminders/Stickies save 0600), Truncate
// followed a planted symlink at the store path and overwrote
// its target outside AppData (a dangling link created its
// target), a FIFO store blocked addWord on open, and the
// previous store was destroyed before the write. The loader
// already refuses non-regular/oversize stores (batch363);
// the save side never got the same treatment. Save must drop
// the link, write via QSaveFile checked, and land owner-only.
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
    return dir + QStringLiteral("/dictionary.json");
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
    app.setApplicationName(QStringLiteral("glass-dictionary"));
    const QByteArray one =
        "[{\"id\":\"w1\",\"word\":\"serendipity\","
        "\"definition\":\"private definition\"}]";

    // Fresh store is born owner-only.
    QFile::remove(storePath());
    {
        DictionaryBackend b;
        b.addWord(QStringLiteral("serendipity"),
                  QStringLiteral("private definition"));
        check(b.error().isEmpty(), "fresh add reports no error");
    }
    check(modeOf(storePath()) == 0600, "fresh store mode 0600");
    check(readAll(storePath()).contains("private definition"),
          "fresh store holds the definition");

    // A pre-existing loose store tightens on the next save.
    seed(one, 0644);
    {
        DictionaryBackend b;
        check(b.userWords().size() == 1, "seed loads");
        b.addWord(QStringLiteral("petrichor"),
                  QStringLiteral("smell of rain"));
    }
    check(modeOf(storePath()) == 0600,
          "loose store tightens to 0600 on save");

    // A planted symlink is dropped, never followed: the target
    // outside AppData stays byte-exact and the store lands as a
    // regular owner-only file here.
    const QString target =
        QDir::tempPath() + QStringLiteral("/dictionary-target-1155.txt");
    QFile::remove(target);
    { QFile t(target); t.open(QIODevice::WriteOnly);
      t.write("do not touch"); }
    QFile::remove(storePath());
    QFile::link(target, storePath());
    {
        DictionaryBackend b; // loads target text (not JSON -> empty)
        b.addWord(QStringLiteral("luminous"),
                  QStringLiteral("full of light"));
    }
    check(readAll(target) == "do not touch",
          "symlink target untouched");
    check(!QFileInfo(storePath()).isSymLink()
              && QFileInfo(storePath()).isFile(),
          "store is a regular file, not the link");
    check(modeOf(storePath()) == 0600,
          "store after symlink drop is 0600");
    QFile::remove(target);

    // A dangling symlink must not create its target.
    const QString dangling =
        QDir::tempPath() + QStringLiteral("/dictionary-dangling-1155.txt");
    QFile::remove(dangling);
    QFile::remove(storePath());
    QFile::link(dangling, storePath());
    {
        DictionaryBackend b;
        b.addWord(QStringLiteral("vellichor"),
                  QStringLiteral("strange wistfulness of used bookstores"));
    }
    check(!QFileInfo::exists(dangling),
          "dangling symlink target not created");
    check(!QFileInfo(storePath()).isSymLink()
              && QFileInfo(storePath()).isFile()
              && modeOf(storePath()) == 0600,
          "dangling entry replaced by regular 0600 store");

    // A FIFO store must not block the save, and the save
    // replaces it with a regular owner-only file. (Last: on the
    // unfixed code this blocks in open() until the harness
    // timeout kills it.)
    QFile::remove(storePath());
    ::mkfifo(storePath().toUtf8().constData(), 0644);
    {
        DictionaryBackend b;
        check(b.userWords().isEmpty(), "FIFO store loads empty");
        b.addWord(QStringLiteral("sonder"),
                  QStringLiteral("each passerby has a vivid life"));
        check(b.error().isEmpty(), "FIFO save reports no error");
    }
    check(QFileInfo(storePath()).isFile()
              && modeOf(storePath()) == 0600,
          "FIFO replaced by regular 0600 store");
    check(readAll(storePath()).contains("sonder"),
          "store after FIFO holds the word");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
