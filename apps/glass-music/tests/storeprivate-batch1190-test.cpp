// Security batch1190 harness: Music stores are private.
// favourites.json holds the full paths of favourited tracks and
// playlists.json playlist names + every track path in them.
// saveList() used a bare QSaveFile: stores landed default-umask
// 0644, a pre-existing loose store stayed loose, and commit
// wrote through a planted symlink at the store path,
// overwriting its target outside the app data dir. loadList()
// was a bare QFile ReadOnly + readAll() in the constructor: a
// planted FIFO (or symlink to a device) at either store hung
// Music on open forever and an oversize store streamed whole.
// Run via tests/run-storeprivate-batch1190-test.sh (timeout
// bounds the red FIFO hang).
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
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("GlassOS"));
    QCoreApplication::setApplicationName(QStringLiteral("glass-music"));
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString playlists = dir + "/playlists.json";
    const QString favourites = dir + "/favourites.json";
    const QString track = QDir::homePath()
        + "/Music/Private Artist - Secret Song.mp3";

    // 1. Fresh stores land owner-only, content intact.
    {
        MusicBackend b;
        check(b.createPlaylist("Private Mix batch1190"),
              "createPlaylist ok");
        check(modeOf(playlists) == 0600, "playlists.json is 0600");
        check(readAll(playlists).contains("Private Mix batch1190"),
              "playlists.json holds the playlist");
        b.toggleFavourite(track);
        check(modeOf(favourites) == 0600, "favourites.json is 0600");
        check(readAll(favourites).contains("Secret Song"),
              "favourites.json holds the path");
    }
    // 2. Pre-existing loose stores tighten on next save.
    ::chmod(playlists.toUtf8().constData(), 0644);
    ::chmod(favourites.toUtf8().constData(), 0644);
    {
        MusicBackend b;
        check(b.playlists().size() == 1, "loose playlists still load");
        check(b.createPlaylist("Second Mix"), "second playlist ok");
        check(modeOf(playlists) == 0600,
              "loose playlists.json tightened to 0600");
        b.toggleFavourite(track); // off again: still a save
        check(modeOf(favourites) == 0600,
              "loose favourites.json tightened to 0600");
    }
    // 3. A planted symlink at the store path is not written
    // through: victim byte-exact, store a regular 0600 file.
    const QString victim = dir + "/victim.txt";
    {
        QFile v(victim);
        v.open(QIODevice::WriteOnly);
        v.write("VICTIM-SENTINEL");
    }
    QFile::remove(playlists);
    check(::symlink(victim.toUtf8().constData(),
                    playlists.toUtf8().constData()) == 0,
          "planted symlink at playlists.json");
    {
        MusicBackend b;
        check(b.createPlaylist("After Link"), "playlist after link ok");
        check(readAll(victim) == "VICTIM-SENTINEL",
              "symlink target not overwritten");
        check(!isSymlink(playlists) && QFileInfo(playlists).isFile(),
              "playlists.json replaced by a regular file");
        check(modeOf(playlists) == 0600, "replaced playlists.json is 0600");
        check(readAll(playlists).contains("After Link"),
              "new playlist persisted after symlink plant");
    }
    // 4. FIFO at favourites.json must not hang the constructor
    // (red: hangs here, runner timeout kills it), and the next
    // save replaces it with a regular 0600 store.
    QFile::remove(favourites);
    check(::mkfifo(favourites.toUtf8().constData(), 0600) == 0,
          "planted FIFO at favourites.json");
    {
        MusicBackend b;
        check(true, "constructor returns with FIFO favourites");
        b.toggleFavourite(track);
        check(QFileInfo(favourites).isFile()
                  && !isSymlink(favourites),
              "favourites.json replaced by a regular file");
        check(modeOf(favourites) == 0600, "favourites.json is 0600");
        check(readAll(favourites).contains("Secret Song"),
              "favourite persisted after FIFO plant");
    }
    std::printf("%s (%d failures)\n",
                failures ? "FAILURES" : "ALL PASS", failures);
    return failures ? 1 : 0;
}
