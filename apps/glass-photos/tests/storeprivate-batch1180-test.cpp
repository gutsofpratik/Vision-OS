// Security batch1180: Photos' four config stores hold private
// data -- people.json (named people/pets + tagged photo paths),
// photo-locations.json (precise lat/lon + labels the user added),
// favourites.json and deleted-photos.json (photo paths/hashes) --
// but every save used a bare QSaveFile with no permissions: the
// stores landed default-umask 0644 (other local accounts could
// read them where home is traversable; Passwords/Notes/Messages/
// Contacts/Calendar/Mail/Browser/Reminders/Stickies/Dictionary/
// Weather save 0600), a pre-existing loose store stayed loose,
// and commit wrote through a planted symlink at the store path,
// overwriting its target outside the config dir. Batch451 bounded
// the deleted/locations loads, but loadFavourites/loadPeople were
// still bare QFile ReadOnly + readAll() in the constructor: a
// planted FIFO (or symlink to one/device) hung Photos on open
// forever and an oversize store streamed whole into memory.
// Loads must judge the opened fd (regular file only, bounded),
// saves must land owner-only and never write through a link.
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QStandardPaths>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    std::fflush(stdout);
    if (!ok) ++failures;
}
static QString cfgDir() {
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppConfigLocation);
    QDir().mkpath(dir);
    return dir;
}
static int modeOf(const QString& p) {
    struct stat st {};
    return ::stat(p.toUtf8().constData(), &st) == 0
        ? int(st.st_mode & 0777) : -1;
}
static QByteArray readAll(const QString& p) {
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static void seed(const QString& path, const QByteArray& bytes,
                 int mode = 0644) {
    QFile::remove(path);
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) { f.write(bytes); f.close(); }
    ::chmod(path.toUtf8().constData(), mode_t(mode));
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-photos-test"));
    const QString cfg = cfgDir();
    const QString fav = cfg + QStringLiteral("/favourites.json");
    const QString ppl = cfg + QStringLiteral("/people.json");
    const QString tomb = cfg + QStringLiteral("/deleted-photos.json");
    const QString locf = cfg + QStringLiteral("/photo-locations.json");
    const QString victim = cfg + QStringLiteral("/victim.txt");

    // --- FIFO favourites/people must not hang the constructor ---
    QFile::remove(fav); QFile::remove(ppl);
    check(::mkfifo(fav.toLocal8Bit().constData(), 0600) == 0,
          "fifo favourites planted");
    check(::mkfifo(ppl.toLocal8Bit().constData(), 0600) == 0,
          "fifo people planted");
    {
        PhotosBackend backend; // red: blocks opening the FIFO
        check(true, "backend constructs with FIFO fav/people");
        check(backend.favourites().isEmpty(),
              "FIFO favourites load as empty");
        // Saving over a FIFO entry replaces it, never blocks.
        backend.toggleFavourite(QStringLiteral("/p/a.jpg"));
        check(modeOf(fav) == 0600,
              "favourites saved owner-only over FIFO entry");
        check(readAll(fav).contains("/p/a.jpg"),
              "favourite persisted");
    }

    // --- loose pre-existing stores tighten on save; symlink
    //     stores are dropped, target untouched ---
    seed(victim, "VICTIM-ORIGINAL");
    seed(ppl, "{\"people\":[]}");
    seed(locf, "{}");
    seed(tomb, "[]");
    {
        PhotosBackend backend;
        check(!backend.createPerson(QStringLiteral("Mom")).isEmpty(),
              "createPerson accepts");
        check(modeOf(ppl) == 0600,
              "people store tightened to 0600 on save");
        check(backend.setPhotoLocation(QStringLiteral("/p/a.jpg"),
                                       19.076, 72.8777,
                                       QStringLiteral("Home")),
              "setPhotoLocation accepts");
        check(modeOf(locf) == 0600,
              "locations store tightened to 0600 on save");
    }
    // Symlink at each store path: save must not write through.
    QFile::remove(fav); QFile::remove(ppl); QFile::remove(locf);
    QFile::remove(tomb);
    check(QFile::link(victim, fav), "fav symlink planted");
    check(QFile::link(victim, locf), "loc symlink planted");
    {
        PhotosBackend backend;
        backend.toggleFavourite(QStringLiteral("/p/b.jpg"));
        check(readAll(victim) == "VICTIM-ORIGINAL",
              "favourites save did not write through symlink");
        check(!QFileInfo(fav).isSymLink() && modeOf(fav) == 0600,
              "favourites symlink replaced by 0600 regular file");
        check(backend.setPhotoLocation(QStringLiteral("/p/b.jpg"),
                                       19.0, 72.0,
                                       QStringLiteral("X")),
              "setPhotoLocation over symlink accepts");
        check(readAll(victim) == "VICTIM-ORIGINAL",
              "locations save did not write through symlink");
        check(!QFileInfo(locf).isSymLink() && modeOf(locf) == 0600,
              "locations symlink replaced by 0600 regular file");
        // Tombstones: moveToTrash records then trashes a real file.
        const QString pic = cfg + QStringLiteral("/gone.jpg");
        seed(pic, "jpeg-bytes");
        check(QFile::link(victim, tomb), "tomb symlink planted");
        backend.moveToTrash(pic);
        check(readAll(victim) == "VICTIM-ORIGINAL",
              "tombstones save did not write through symlink");
        check(!QFileInfo(tomb).isSymLink() && modeOf(tomb) == 0600,
              "tombstones symlink replaced by 0600 regular file");
        // People symlink: createPerson must not write through.
        // (Planted after construction: a people store that does
        // not parse is deliberately never overwritten blind.)
        PhotosBackend backend2;
        QFile::remove(ppl);
        check(QFile::link(victim, ppl), "people symlink planted");
        check(!backend2.createPerson(QStringLiteral("Dad")).isEmpty(),
              "createPerson over symlink accepts");
        check(readAll(victim) == "VICTIM-ORIGINAL",
              "people save did not write through symlink");
        check(!QFileInfo(ppl).isSymLink() && modeOf(ppl) == 0600,
              "people symlink replaced by 0600 regular file");
    }

    // --- legit stores still load ---
    seed(fav, "[\"/p/keep.jpg\"]", 0600);
    {
        PhotosBackend backend;
        check(backend.favourites().contains(
                  QStringLiteral("/p/keep.jpg")),
              "legit favourites still load");
        check(backend.photoLocation(QStringLiteral("/p/b.jpg"))
                      .value(QStringLiteral("label")).toString()
                  == QStringLiteral("X"),
              "legit locations still load");
    }
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
