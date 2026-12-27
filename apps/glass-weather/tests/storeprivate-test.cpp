// Security batch1175: places.json holds the user's saved
// places and the precise current-location fix (name/lat/lon,
// isCurrentLocation), but save() used a bare QSaveFile with no
// permissions -- the store landed default-umask 0644 (other
// local accounts could read where home is traversable;
// Passwords/Notes/Messages/Contacts/Calendar/Mail/Browser/
// Reminders/Stickies/Dictionary save 0600) and a pre-existing
// loose store stayed loose. load() was a bare QFile
// ReadOnly + readAll() in the constructor, so a planted FIFO
// (or symlink to one / to a device) hung Weather on open
// forever and an oversize store streamed whole into memory.
// Load must judge the opened fd (regular file only, bounded),
// save must land owner-only and never write through a link.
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
static QString storePath() {
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/places.json");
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
static const QByteArray kOnePlace =
    "{\"fahrenheit\":false,\"places\":[{\"name\":\"Home\","
    "\"region\":\"Pune\",\"lat\":18.5204,\"lon\":73.8567,"
    "\"isCurrentLocation\":true}]}";

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-weather"));

    // Fresh store is born owner-only.
    QFile::remove(storePath());
    {
        WeatherBackend b;
        b.setFahrenheit(true);
    }
    check(modeOf(storePath()) == 0600, "fresh store mode 0600");
    check(readAll(storePath()).contains("\"fahrenheit\": true"),
          "fresh store holds the saved choice");

    // A pre-existing loose store tightens on the next save,
    // and the saved place survives.
    seed(kOnePlace, 0644);
    {
        WeatherBackend b;
        check(b.places().size() == 1, "seed place loads");
        b.setFahrenheit(true);
    }
    check(modeOf(storePath()) == 0600,
          "loose store tightens to 0600 on save");
    check(readAll(storePath()).contains("Home"),
          "place preserved across tightening save");

    // A planted symlink is never written through: the target
    // outside AppData stays byte-exact and the store lands as
    // a regular owner-only file here.
    const QString target = QDir::tempPath()
        + QStringLiteral("/weather-target-1175.txt");
    QFile::remove(target);
    { QFile t(target); t.open(QIODevice::WriteOnly);
      t.write(kOnePlace); }
    QFile::remove(storePath());
    QFile::link(target, storePath());
    {
        WeatherBackend b;
        b.setFahrenheit(true);
    }
    check(readAll(target) == kOnePlace, "symlink target untouched");
    check(!QFileInfo(storePath()).isSymLink()
              && QFileInfo(storePath()).isFile(),
          "store is a regular file, not the link");
    check(modeOf(storePath()) == 0600,
          "store after symlink drop is 0600");
    QFile::remove(target);

    // An oversize store is refused whole, not streamed in.
    QByteArray big = "{\"pad\":\"";
    big += QByteArray(9 * 1024 * 1024, 'x');
    big += "\",\"places\":[{\"name\":\"Home\",\"lat\":18.5,"
           "\"lon\":73.8}]}";
    seed(big, 0600);
    {
        WeatherBackend b;
        check(b.places().isEmpty(), "oversize store refused");
    }

    // A FIFO store must not hang the constructor, and the
    // next save replaces it with a regular owner-only store.
    QFile::remove(storePath());
    ::mkfifo(storePath().toUtf8().constData(), 0600);
    {
        WeatherBackend b;
        check(b.places().isEmpty(), "FIFO store loads as empty");
        b.setFahrenheit(true);
    }
    check(QFileInfo(storePath()).isFile()
              && modeOf(storePath()) == 0600,
          "FIFO replaced by regular 0600 store");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
