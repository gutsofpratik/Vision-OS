// Security batch1185 harness: Notes stores are private.
// notes.json holds plaintext titles/bodies/tags of unlocked
// notes (locked notes keep ciphertext + plaintext metadata),
// folders/smartfolders/tagcolors hold the user's organisation.
// saveList() used a bare QSaveFile: stores landed default-umask
// 0644, a pre-existing loose store stayed loose, and commit
// wrote through a planted symlink at the store path,
// overwriting its target outside the app data dir. Separately
// loadSyncState() was a bare QFile ReadOnly + readAll() in the
// constructor: a planted FIFO at sync-state.json hung Notes on
// open forever and an oversize store streamed whole.
// Run via tests/run-storeprivate-batch1185-test.sh (timeout
// bounds the red FIFO hang).
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QStandardPaths>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static mode_t modeOf(const QString& p) {
    struct stat st {};
    return ::stat(p.toUtf8().constData(), &st) == 0
        ? (st.st_mode & 0777) : mode_t(0);
}
static bool isSymlink(const QString& p) {
    struct stat st {};
    return ::lstat(p.toUtf8().constData(), &st) == 0
        && S_ISLNK(st.st_mode);
}
static QByteArray readAll(const QString& p) {
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName("glass-notes-storeprivate-test");
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString notes = dir + "/notes.json";
    const QString folders = dir + "/folders.json";

    // 1. Fresh stores land owner-only, content intact.
    {
        NotesBackend b;
        const QString id = b.createNote("Notes");
        check(!id.isEmpty(), "createNote returns id");
        b.updateNote(id, "Secret title", "private body batch1185");
        check(modeOf(notes) == 0600, "notes.json is 0600");
        check(readAll(notes).contains("private body batch1185"),
              "notes.json holds the body");
        check(b.createFolder("Private folder"), "createFolder ok");
        check(modeOf(folders) == 0600, "folders.json is 0600");
    }
    // 2. A pre-existing loose store tightens on next save.
    ::chmod(notes.toUtf8().constData(), 0644);
    {
        NotesBackend b;
        check(b.notes().size() == 1, "loose store still loads");
        const QString id = b.notes().first().toMap()
                               .value("id").toString();
        b.updateNote(id, "Secret title 2", "private body v2");
        check(modeOf(notes) == 0600, "loose notes.json tightened to 0600");
    }
    // 3. A planted symlink at the store path is not written
    // through: victim byte-exact, store a regular 0600 file.
    const QString victim = dir + "/victim.txt";
    {
        QFile v(victim);
        v.open(QIODevice::WriteOnly);
        v.write("VICTIM-SENTINEL");
    }
    QFile::remove(notes);
    check(::symlink(victim.toUtf8().constData(),
                    notes.toUtf8().constData()) == 0,
          "planted symlink at notes.json");
    {
        NotesBackend b;
        const QString id = b.createNote("Notes");
        b.updateNote(id, "After link", "post-symlink body");
        check(readAll(victim) == "VICTIM-SENTINEL",
              "symlink target not overwritten");
        check(!isSymlink(notes) && QFileInfo(notes).isFile(),
              "notes.json replaced by a regular file");
        check(modeOf(notes) == 0600, "replaced notes.json is 0600");
        check(readAll(notes).contains("post-symlink body"),
              "new note persisted after symlink plant");
    }
    // 4. FIFO at sync-state.json must not hang the constructor
    // (red: hangs here, runner timeout kills it).
    const QString syncState = dir + "/sync-state.json";
    QFile::remove(syncState);
    check(::mkfifo(syncState.toUtf8().constData(), 0600) == 0,
          "planted FIFO at sync-state.json");
    {
        NotesBackend b;
        check(true, "constructor returns with FIFO sync-state");
        check(b.createFolder("After FIFO"),
              "folder create works after FIFO sync-state");
        check(!isSymlink(syncState)
                  && QFileInfo(syncState).isFile(),
              "sync-state.json replaced by a regular file");
        check(modeOf(syncState) == 0600, "sync-state.json is 0600");
    }
    std::printf("%s (%d failures)\n",
                failures ? "FAILURES" : "ALL PASS", failures);
    return failures ? 1 : 0;
}
