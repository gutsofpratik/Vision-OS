// Wallpaper apply contract (common/glasswallpaper.h): the path
// Settings' picker and Files' "Set as Wallpaper" > Desktop /
// Lock Screen both take. Covers apply/persist/resolve for both
// surfaces, the greeter mirror, and the hostile inputs: invalid
// files, oversize, symlink source/dest/store-dir, planted dest.
#include "glasswallpaper.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QSettings>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static int checks = 0;
static void expect(bool cond, const char* name) {
    ++checks;
    std::printf("%s %s\n", cond ? "ok  " : "FAIL", name);
    if (!cond) ++failures;
}
static bool writeImage(const QString& path, const QColor& colour,
                       const char* format = "PNG",
                       QSize size = QSize(64, 48)) {
    QImage img(size, QImage::Format_ARGB32);
    img.fill(colour);
    return img.save(path, format);
}
static QByteArray readAll(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static QString shared(const char* key) {
    return GlassWallpaper::sharedGet(QString::fromLatin1(key),
                                     QString())
        .toString();
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    using namespace GlassWallpaper;
    const QString home = QDir::homePath();
    const QString pics = home + QStringLiteral("/Pictures");
    QDir().mkpath(pics);

    // --- Desktop apply: copy, keys, resolve, survive original --
    const QString deskSrc = pics + QStringLiteral("/sunset.png");
    expect(writeImage(deskSrc, QColor(220, 90, 30)), "fixture desktop");
    const auto desk = applyCustomWallpaper(
        QStringLiteral("desktop"), deskSrc);
    expect(desk.ok && desk.error.isEmpty() && desk.warning.isEmpty(),
           "desktop apply ok");
    expect(desk.path.startsWith(wallpaperStoreDir() + QLatin1Char('/'))
               && QFile::exists(desk.path)
               && !QFileInfo(desk.path).isSymLink(),
           "desktop stored copy in store, regular file");
    expect(shared("wallpaper/desktopId") == QLatin1String("custom")
               && shared("wallpaper/desktopCustom") == desk.path,
           "desktop keys written");
    expect(resolveSource(false, false, QString())
               == QUrl::fromLocalFile(desk.path).toString(),
           "desktop resolveSource is stored copy");
    // Persisted on disk, readable by a fresh QSettings (reboot /
    // next login reads exactly this file).
    {
        QSettings fresh(QStringLiteral("GlassOS"),
                        QStringLiteral("glass-ui"));
        expect(fresh.value(QStringLiteral("wallpaper/desktopCustom"))
                       .toString()
                   == desk.path,
               "desktop choice persisted in glass-ui.conf");
    }
    QFile::remove(deskSrc);
    expect(QFile::exists(desk.path)
               && !resolveSource(false, false, QString()).isEmpty(),
           "deleting original keeps desktop wallpaper");

    // --- Lock apply: separate picture, lockSame cleared --------
    const QString lockSrc = pics + QStringLiteral("/night.png");
    expect(writeImage(lockSrc, QColor(20, 30, 120)), "fixture lock");
    expect(sharedGet(QStringLiteral("wallpaper/lockSame"), true)
               .toBool(),
           "lockSame defaults true before lock apply");
    const auto lock = applyCustomWallpaper(QStringLiteral("lock"),
                                           lockSrc);
    expect(lock.ok && lock.path != desk.path, "lock apply ok");
    expect(shared("wallpaper/lockId") == QLatin1String("custom")
               && shared("wallpaper/lockCustom") == lock.path
               && !sharedGet(QStringLiteral("wallpaper/lockSame"),
                             true)
                       .toBool(),
           "lock keys written, lockSame cleared");
    expect(resolveSource(true, false, QString())
               == QUrl::fromLocalFile(lock.path).toString()
               && resolveSource(false, false, QString())
                      == QUrl::fromLocalFile(desk.path).toString(),
           "lock and desktop resolve independently");
    // Greeter mirror = lock picture, world-readable.
    expect(readAll(greeterMirrorPath()) == readAll(lock.path),
           "greeter mirror is lock picture");
    struct stat st {};
    expect(::stat(QFile::encodeName(greeterMirrorPath()).constData(),
                  &st)
                   == 0
               && (st.st_mode & 0777) == 0644,
           "greeter mirror is 0644");
    // Desktop change while lock is separate: mirror stays lock.
    const QString desk2Src = pics + QStringLiteral("/forest.png");
    writeImage(desk2Src, QColor(30, 140, 60));
    const auto desk2 = applyCustomWallpaper(
        QStringLiteral("desktop"), desk2Src);
    expect(desk2.ok
               && readAll(greeterMirrorPath()) == readAll(lock.path),
           "desktop apply leaves separate lock mirror alone");
    // lockSame back on: mirror follows desktop.
    sharedSet(QStringLiteral("wallpaper/lockSame"), true);
    expect(syncGreeterMirror()
               && readAll(greeterMirrorPath()) == readAll(desk2.path),
           "lockSame mirror follows desktop");
    sharedSet(QStringLiteral("wallpaper/lockSame"), false);
    syncGreeterMirror();

    // --- Re-pick / same name / format-derived extension --------
    const int storeCount =
        QDir(wallpaperStoreDir()).entryList(QDir::Files).size();
    const auto again = applyCustomWallpaper(
        QStringLiteral("desktop"), desk2Src);
    expect(again.ok && again.path == desk2.path
               && QDir(wallpaperStoreDir())
                          .entryList(QDir::Files)
                          .size()
                      == storeCount,
           "re-picking same picture reuses copy");
    QDir().mkpath(pics + QStringLiteral("/other"));
    const QString sameName =
        pics + QStringLiteral("/other/forest.png");
    writeImage(sameName, QColor(200, 200, 40));
    const auto other = importCustomWallpaper(sameName);
    expect(other.ok && other.path != desk2.path
               && QFile::exists(other.path),
           "same filename, different picture: no overwrite");
    const QString disguised = pics + QStringLiteral("/photo.exe");
    writeImage(disguised, QColor(10, 200, 200));
    const auto dis = importCustomWallpaper(disguised);
    expect(dis.ok && dis.path.endsWith(QLatin1String(".png")),
           "extension from detected format, not source suffix");
    const QString messy = pics + QStringLiteral("/my pic (1).png");
    writeImage(messy, QColor(90, 90, 90));
    const auto mes = importCustomWallpaper(messy);
    expect(mes.ok
               && QFileInfo(mes.path).absolutePath()
                      == wallpaperStoreDir()
               && !QFileInfo(mes.path).fileName().contains(
                      QLatin1Char(' '))
               && !QFileInfo(mes.path).fileName().startsWith(
                      QLatin1Char('.')),
           "messy filename sanitised inside store");

    // --- file:// URL + symlinked source -------------------------
    const auto viaUrl = applyCustomWallpaper(
        QStringLiteral("desktop"),
        QUrl::fromLocalFile(desk2Src).toString());
    expect(viaUrl.ok && viaUrl.path == desk2.path,
           "file:// URL apply ok");
    const QString linkSrc = pics + QStringLiteral("/linked.png");
    expect(::symlink(QFile::encodeName(lockSrc).constData(),
                     QFile::encodeName(linkSrc).constData())
               == 0,
           "fixture symlink source");
    const auto viaLink = importCustomWallpaper(linkSrc);
    expect(viaLink.ok && viaLink.path == lock.path
               && !QFileInfo(viaLink.path).isSymLink(),
           "symlinked source stored as regular copy");

    // --- Rejections: keys must not move -------------------------
    const QString deskBefore = shared("wallpaper/desktopCustom");
    auto rejected = [&](const QString& src, const char* name) {
        const auto r =
            applyCustomWallpaper(QStringLiteral("desktop"), src);
        expect(!r.ok && !r.error.isEmpty()
                   && shared("wallpaper/desktopCustom") == deskBefore,
               name);
    };
    const QString text = pics + QStringLiteral("/notes.jpg");
    { QFile f(text); f.open(QIODevice::WriteOnly); f.write("hello"); }
    rejected(text, "text file named .jpg rejected");
    const QString empty = pics + QStringLiteral("/empty.png");
    { QFile f(empty); f.open(QIODevice::WriteOnly); }
    rejected(empty, "empty file rejected");
    rejected(pics + QStringLiteral("/missing.png"),
             "missing file rejected");
    rejected(pics, "directory rejected");
    rejected(QStringLiteral("https://example.com/pic.png"),
             "remote URL rejected");
    rejected(QString(), "empty path rejected");
    const QString gif = pics + QStringLiteral("/anim.gif");
    { QFile f(gif); f.open(QIODevice::WriteOnly);
      f.write("GIF89a\x01\x00\x01\x00\x80\x00\x00\x00\x00\x00"
              "\xff\xff\xff!\xf9\x04\x01\x00\x00\x00\x00,\x00"
              "\x00\x00\x00\x01\x00\x01\x00\x00\x02\x02D\x01"
              "\x00;"); }
    rejected(gif, "GIF rejected (not a wallpaper format)");
    const QString huge = pics + QStringLiteral("/huge.png");
    writeImage(huge, QColor(1, 2, 3), "PNG", QSize(17000, 10));
    rejected(huge, "over-dimension picture rejected");
    const QString fat = pics + QStringLiteral("/fat.png");
    writeImage(fat, QColor(4, 5, 6));
    { QFile f(fat); f.open(QIODevice::Append);
      f.resize(kMaxWallpaperBytes + 1); }
    rejected(fat, "over-50MiB picture rejected");
    const QString broken = pics + QStringLiteral("/broken.png");
    writeImage(broken, QColor(7, 8, 9), "PNG", QSize(256, 256));
    { QFile f(broken); f.open(QIODevice::ReadWrite);
      QByteArray bytes = f.readAll();
      bytes.truncate(bytes.size() / 3);
      f.resize(0); f.write(bytes); }
    rejected(broken, "truncated picture rejected");
    const auto badTarget = applyCustomWallpaper(
        QStringLiteral("both"), desk2Src);
    expect(!badTarget.ok && !badTarget.error.isEmpty(),
           "unknown target rejected");

    // --- Planted dest: symlink / directory ----------------------
    const QString victim = pics + QStringLiteral("/victim.txt");
    { QFile f(victim); f.open(QIODevice::WriteOnly);
      f.write("do not touch"); }
    QFile::remove(desk2.path);
    ::symlink(QFile::encodeName(victim).constData(),
              QFile::encodeName(desk2.path).constData());
    const auto relink = applyCustomWallpaper(
        QStringLiteral("desktop"), desk2Src);
    expect(relink.ok && readAll(victim) == "do not touch"
               && !QFileInfo(desk2.path).isSymLink()
               && readAll(desk2.path) == readAll(desk2Src),
           "planted dest symlink replaced, target untouched");
    QFile::remove(desk2.path);
    QDir().mkpath(desk2.path);
    const auto blocked = applyCustomWallpaper(
        QStringLiteral("desktop"), desk2Src);
    expect(!blocked.ok && QFileInfo(desk2.path).isDir(),
           "planted dest directory fails honestly");
    QDir(desk2.path).removeRecursively();
    expect(applyCustomWallpaper(QStringLiteral("desktop"), desk2Src)
               .ok,
           "apply recovers after planted dest removed");

    // --- Symlinked store dir ------------------------------------
    {
        const QString altData = home + QStringLiteral("/alt-data");
        const QString elsewhere = home + QStringLiteral("/elsewhere");
        QDir().mkpath(altData);
        QDir().mkpath(elsewhere);
        ::symlink(QFile::encodeName(elsewhere).constData(),
                  QFile::encodeName(altData
                                     + QStringLiteral("/GlassOS"))
                      .constData());
        const QByteArray oldData = qgetenv("XDG_DATA_HOME");
        qputenv("XDG_DATA_HOME", QFile::encodeName(altData));
        const auto r = importCustomWallpaper(desk2Src);
        qputenv("XDG_DATA_HOME", oldData);
        expect(!r.ok
                   && QDir(elsewhere).entryList(QDir::Files).isEmpty(),
               "symlinked store dir refused, nothing written through");
    }

    // --- Built-in lock + mirror removal --------------------------
    const QString builtinDir = home + QStringLiteral("/builtins");
    QDir().mkpath(builtinDir);
    writeImage(builtinDir + QStringLiteral("/glass-abyss-dark.jpg"),
               QColor(15, 15, 40));
    // batch516: env override is a QA fixture only -- inert in
    // production (no harness), inert for non-temp and for a
    // temp symlink escaping to a non-temp dir, honoured for a
    // canonical temp dir under the explicit harness.
    qputenv("GLASS_WALLPAPER_DIR", QFile::encodeName(builtinDir));
    qunsetenv("GLASS_WALLPAPER_TEST_HARNESS");
    expect(wallpaperDir()
               == QLatin1String("/usr/share/backgrounds/glassos"),
           "wallpaper env inert without harness");
    expect(builtinPath(QStringLiteral("abyss"), true, builtinDir)
               .startsWith(QLatin1String(
                   "/usr/share/backgrounds/glassos/")),
           "qa dirOverride inert without harness");
    qputenv("GLASS_WALLPAPER_TEST_HARNESS", "1");
    qputenv("GLASS_WALLPAPER_DIR", "/usr/share");
    expect(wallpaperDir()
               == QLatin1String("/usr/share/backgrounds/glassos"),
           "wallpaper env non-temp refused under harness");
    const QString escapeLink = home + QStringLiteral("/wp-escape");
    QFile::link(QStringLiteral("/usr/share"), escapeLink);
    qputenv("GLASS_WALLPAPER_DIR", QFile::encodeName(escapeLink));
    expect(wallpaperDir()
               == QLatin1String("/usr/share/backgrounds/glassos"),
           "wallpaper env symlink escape refused");
    qputenv("GLASS_WALLPAPER_DIR", QFile::encodeName(builtinDir));
    expect(wallpaperDir() == QFileInfo(builtinDir).canonicalFilePath(),
           "wallpaper env temp honoured under harness");
    sharedSetMany({{QStringLiteral("wallpaper/lockId"),
                    QStringLiteral("abyss")},
                   {QStringLiteral("wallpaper/lockSame"), false}});
    expect(syncGreeterMirror()
               && readAll(greeterMirrorPath())
                      == readAll(builtinDir
                                 + QStringLiteral(
                                       "/glass-abyss-dark.jpg")),
           "built-in lock picture mirrored for greeter");
    sharedSet(QStringLiteral("wallpaper/lockId"),
              QStringLiteral("glacier")); // not installed here
    expect(syncGreeterMirror() && !QFile::exists(greeterMirrorPath()),
           "unresolvable lock picture removes stale mirror");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
