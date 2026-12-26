#pragma once
// Shared personalisation store: ONE config file for shell + Settings +
// apps, so a choice made in Settings is the choice the desktop and the
// lock screen render. Storage: QSettings("GlassOS", "glass-ui")
//   -> ~/.config/GlassOS/glass-ui.conf
// (the same file GlassPreferences already uses for appearance/dark,
// appearance/accent, appearance/glassAlpha, a11y/*). Before this header
// the shell read glass-shell.conf and Settings wrote glass-settings.conf,
// so no Settings personalisation row ever reached the shell.
//
// Wallpaper keys (all under wallpaper/):
//   desktopId     built-in id below, or "custom"   (default first-light)
//   desktopCustom absolute path of the user's picture (when custom)
//   desktopFill   fill | fit | stretch | centre    (default fill)
//   lockSame      true = lock uses the desktop choice (default true)
//   lockId / lockCustom / lockFill   separate lock choice (!lockSame)
//   variant       auto | dark | light — built-in pair member;
//                 auto follows appearance/dark (default auto)
// Customisation keys written by Settings rows live under customize/
// (key = the Settings row key, e.g. customize/desktop-dock-size).
//
// Applying a user's own picture (Settings picker, Files right-click
// "Set as Wallpaper" > Desktop / Lock Screen) goes through
// applyCustomWallpaper() below — the ONE contract every caller uses:
// it validates + copies the picture into the wallpaper store
// (~/.local/share/GlassOS/wallpapers, content-hash name, so moving
// or deleting the original cannot break the desktop/lock), writes
// the keys above in ONE shared-store sync (the shell watcher then
// repaints desktop + lock live, no restart), and refreshes the
// greeter mirror (lock-greeter in the store, world-readable) that
// the SDDM theme reads after logout/reboot. A "lock" apply also
// writes lockSame=false: with the default lockSame=true a lock-only
// choice would otherwise be silently ignored by resolveSource().
// The keys + store survive logout/reboot (plain files under $HOME).
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QMap>
#include <QMutex>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QString>
#include <QUrl>
#include <QVariant>
#include <QVector>
#include <QPair>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace GlassWallpaper {

inline QString sharedConfigPath() {
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
           + QStringLiteral("/GlassOS/glass-ui.conf");
}
// One cached QSettings per process, re-synced only when the file
// stamp moves (same recipe as ShellPrefs): a fresh QSettings per
// call re-parses the whole store, and resolveSource/applyShared/
// every GlassBackdrop refresh call sharedGet in bunches -- on the
// VM that parse was the Settings-select / panel-open freeze
// (bench Dec 20: fresh 27.6 ms/call vs cached+stamp 0.25 ms/call
// under load, ~109x). The stamp check keeps cross-process writes
// (Settings -> shell, shell -> apps) visible exactly as before.
struct SharedStore {
    QMutex mutex;
    QSettings settings{QStringLiteral("GlassOS"),
                       QStringLiteral("glass-ui")};
    QString file = settings.fileName();
    qint64 stamp = -1;
    void refreshIfChanged() {
        const QFileInfo fi(file);
        const qint64 m = fi.exists()
            ? fi.lastModified().toMSecsSinceEpoch() : -1;
        if (m != stamp) { settings.sync(); stamp = m; }
    }
    void noteWritten() {
        const QFileInfo fi(file);
        stamp = fi.exists() ? fi.lastModified().toMSecsSinceEpoch() : -1;
    }
};
inline SharedStore& sharedStore() {
    static SharedStore store;
    return store;
}
inline QVariant sharedGet(const QString& key, const QVariant& fallback) {
    SharedStore& store = sharedStore();
    QMutexLocker lock(&store.mutex);
    store.refreshIfChanged();
    return store.settings.value(key, fallback);
}
// One administrator (pkexec) prompt at a time across BOTH
// Settings backends (Dec 23 freeze): with input live during a
// prompt, a second admin toggle must fail honestly instead of
// queueing a surprise prompt behind the open one.
inline bool& adminPromptInFlight() {
    static bool inFlight = false;
    return inFlight;
}
inline void sharedSet(const QString& key, const QVariant& value) {
    SharedStore& store = sharedStore();
    QMutexLocker lock(&store.mutex);
    store.refreshIfChanged(); // never clobber another process's keys
    if (store.settings.value(key) == value && value.isValid())
        return; // unchanged: no write, no watcher storm in the shell
    store.settings.setValue(key, value);
    store.settings.sync(); // shell watches the file; land it now
    store.noteWritten();
}

// Batch write, ONE sync: Focus used to write activeMode and
// manualOverrideUntil as two syncs = two full shell watcher
// fan-outs per toggle (plus the shell's statusMode write-back).
inline void sharedSetMany(
        const QVector<QPair<QString, QVariant>>& entries) {
    SharedStore& store = sharedStore();
    QMutexLocker lock(&store.mutex);
    store.refreshIfChanged();
    bool changed = false;
    for (const auto& e : entries) {
        if (store.settings.value(e.first) == e.second
            && e.second.isValid())
            continue;
        store.settings.setValue(e.first, e.second);
        changed = true;
    }
    if (!changed) return;
    store.settings.sync();
    store.noteWritten();
}

struct Builtin { const char* id; const char* name; };
// Original set, assets/wallpapers/wallpapers.json (6 concepts x
// dark/light). Installed to /usr/share/backgrounds/glassos/ by the
// shell package (shell/CMakeLists.txt).
inline const Builtin* builtins(int* count) {
    static const Builtin list[] = {
        {"first-light", "First Light"}, {"abyss", "Abyss"},
        {"graphite", "Graphite"},       {"aurora-glass", "Aurora Glass"},
        {"ember", "Ember"},             {"glacier", "Glacier"},
    };
    if (count) *count = 6;
    return list;
}
inline bool isBuiltin(const QString& id) {
    int n = 0; const Builtin* list = builtins(&n);
    for (int i = 0; i < n; ++i)
        if (id == QLatin1String(list[i].id)) return true;
    return false;
}
// Security batch516: the built-in wallpaper dir overrides
// ($GLASS_WALLPAPER_DIR and the qa/wallpaper-dir dirOverride the
// shell passes through) were honoured unconditionally, so leaked
// session env or a planted qa pref redirected the desktop AND
// lock built-in picture at an arbitrary directory -- and
// syncGreeterMirror() then copied that spoofed lock picture into
// the SDDM greeter mirror, persisting it past logout. Overrides
// are QA fixtures only: honoured solely under explicit
// GLASS_WALLPAPER_TEST_HARNESS=1 with a canonical temp dir
// (symlink escapes refused); production always uses the packaged
// dir. Renumber guard D296 by landing order, never force.
inline QString fixtureWallpaperDir(const QString& candidate) {
    if (candidate.isEmpty()
        || qgetenv("GLASS_WALLPAPER_TEST_HARNESS") != "1")
        return QString();
    const QString canon = QFileInfo(candidate).canonicalFilePath();
    if (canon.startsWith(QStringLiteral("/tmp/"))
        || canon.startsWith(QStringLiteral("/var/tmp/"))
        || canon.startsWith(QStringLiteral("/dev/shm/")))
        return canon;
    return QString();
}
inline QString wallpaperDir() {
    const QString fixture = fixtureWallpaperDir(
        QString::fromLocal8Bit(qgetenv("GLASS_WALLPAPER_DIR")));
    return fixture.isEmpty()
        ? QStringLiteral("/usr/share/backgrounds/glassos") : fixture;
}
inline QString builtinPath(const QString& id, bool dark,
                           const QString& dirOverride) {
    const QString fixture = fixtureWallpaperDir(dirOverride);
    const QString dir = fixture.isEmpty() ? wallpaperDir() : fixture;
    return dir + QStringLiteral("/glass-") + id
           + (dark ? QStringLiteral("-dark.jpg")
                   : QStringLiteral("-light.jpg"));
}

// Resolve the picture a surface should show, as a file:// URL, or ""
// when there is nothing real to show (custom file deleted, built-in
// not installed) — callers then render their procedural fallback and
// never a broken-image glyph. `light` is the surface's current
// appearance; variant=dark/light overrides it for built-ins.
inline QString resolveSource(bool lock, bool light,
                             const QString& dirOverride) {
    const bool lockSame = sharedGet(QStringLiteral("wallpaper/lockSame"),
                                    true).toBool();
    const QString prefix = (lock && !lockSame)
        ? QStringLiteral("wallpaper/lock")
        : QStringLiteral("wallpaper/desktop");
    const QString id = sharedGet(prefix + QStringLiteral("Id"),
                                 QStringLiteral("first-light")).toString();
    if (id == QLatin1String("custom")) {
        const QString path = sharedGet(prefix + QStringLiteral("Custom"),
                                       QString()).toString();
        return (!path.isEmpty() && QFile::exists(path))
            ? QUrl::fromLocalFile(path).toString() : QString();
    }
    const QString variant = sharedGet(QStringLiteral("wallpaper/variant"),
                                      QStringLiteral("auto")).toString();
    const bool dark = variant == QLatin1String("dark")
        || (variant != QLatin1String("light") && !light);
    const QString path = builtinPath(isBuiltin(id) ? id
                                     : QStringLiteral("first-light"),
                                     dark, dirOverride);
    return QFile::exists(path) ? QUrl::fromLocalFile(path).toString()
                               : QString();
}
inline QString resolveFill(bool lock) {
    const bool lockSame = sharedGet(QStringLiteral("wallpaper/lockSame"),
                                    true).toBool();
    const QString prefix = (lock && !lockSame)
        ? QStringLiteral("wallpaper/lock")
        : QStringLiteral("wallpaper/desktop");
    const QString fill = sharedGet(prefix + QStringLiteral("Fill"),
                                   QStringLiteral("fill")).toString();
    return (fill == QLatin1String("fit") || fill == QLatin1String("stretch")
            || fill == QLatin1String("centre"))
        ? fill : QStringLiteral("fill");
}

// ---- Applying a user's own picture --------------------------------
// Caps: a wallpaper is a photo, not an archive. 50 MiB / 64 MP is
// far above any real camera picture and bounds both the copy and
// every later shell decode of the stored file.
inline constexpr qint64 kMaxWallpaperBytes = 50LL * 1024 * 1024;
inline constexpr int kMaxWallpaperDimension = 16384;
inline constexpr qint64 kMaxWallpaperPixels = 64LL * 1024 * 1024;

struct ApplyResult {
    bool ok = false;
    QString path;    // stored copy (ok only)
    QString error;   // exact failure text (!ok)
    QString warning; // non-fatal (e.g. greeter mirror) when ok
};

inline QString wallpaperStoreDir() {
    return QStandardPaths::writableLocation(
               QStandardPaths::GenericDataLocation)
           + QStringLiteral("/GlassOS/wallpapers");
}
// Fixed-name mirror of the effective lock picture for the SDDM
// greeter, which runs as the sddm user before any session exists
// and cannot read the shared store. World-readable (0644) inside
// 0755 store dirs; the theme finds it via userModel homeDir and
// falls back to the packaged picture when it cannot be read
// (e.g. a 0700 home directory — that needs a privileged mirror
// service, deliberately not faked here).
inline QString greeterMirrorPath() {
    return wallpaperStoreDir() + QStringLiteral("/lock-greeter");
}

namespace detail {
// The store must be real directories we own the shape of: a
// symlinked GlassOS/ or wallpapers/ would redirect every copy
// (and the greeter mirror) wherever the link points. Refuse
// honestly instead of writing through it.
inline bool ensureStoreDir(QString* error) {
    const QString data = QStandardPaths::writableLocation(
        QStandardPaths::GenericDataLocation);
    const QStringList chain = {data + QStringLiteral("/GlassOS"),
                               wallpaperStoreDir()};
    for (const QString& dir : chain) {
        const QFileInfo fi(dir);
        if (fi.isSymLink() || (fi.exists() && !fi.isDir())) {
            *error = QStringLiteral(
                "The wallpaper folder %1 is not a real folder.").arg(dir);
            return false;
        }
        if (!fi.exists() && !QDir().mkpath(dir)) {
            *error = QStringLiteral("Could not create %1.").arg(dir);
            return false;
        }
        const QFileInfo after(dir);
        if (after.isSymLink() || !after.isDir()) {
            *error = QStringLiteral(
                "The wallpaper folder %1 is not a real folder.").arg(dir);
            return false;
        }
        // Greeter (sddm user) must traverse these two dirs.
        ::chmod(QFile::encodeName(dir).constData(), 0755);
    }
    return true;
}
inline void fsyncDir(const QString& dir) {
    const int fd = ::open(QFile::encodeName(dir).constData(),
                          O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd >= 0) { ::fsync(fd); ::close(fd); }
}
// Stream src -> a fresh O_EXCL temp file in the store dir,
// hashing as we go and enforcing the size cap on the bytes
// actually copied (a source that grows mid-copy cannot smuggle
// past the cap, and the hash always names the copied bytes).
// Returns the temp path, or "" with *error set (temp removed).
inline QString copyToStoreTemp(const QString& src, qint64 expectedSize,
                               QByteArray* hashHex, QString* error) {
    QFile in(src);
    if (!in.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("That picture could not be read.");
        return QString();
    }
    QString temp;
    int fd = -1;
    for (int attempt = 0; attempt < 8 && fd < 0; ++attempt) {
        temp = wallpaperStoreDir()
               + QStringLiteral("/.import-%1-%2.tmp")
                     .arg(::getpid())
                     .arg(QRandomGenerator::global()->generate64(), 0, 16);
        fd = ::open(QFile::encodeName(temp).constData(),
                    O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC,
                    0644);
    }
    if (fd < 0) {
        *error = QStringLiteral("Could not copy the picture into %1.")
                     .arg(wallpaperStoreDir());
        return QString();
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 total = 0;
    bool good = true;
    while (!in.atEnd()) {
        const QByteArray chunk = in.read(64 * 1024);
        if (chunk.isEmpty()) { good = in.atEnd(); break; }
        total += chunk.size();
        if (total > kMaxWallpaperBytes) {
            *error = QStringLiteral(
                "That picture is larger than 50 MB, so it cannot "
                "be used as wallpaper.");
            good = false;
            break;
        }
        hash.addData(chunk);
        const char* p = chunk.constData();
        qsizetype left = chunk.size();
        while (left > 0) {
            const ssize_t n = ::write(fd, p, size_t(left));
            if (n <= 0) { good = false; break; }
            p += n; left -= n;
        }
        if (!good) break;
    }
    if (good && expectedSize >= 0 && total != expectedSize) {
        *error = QStringLiteral(
            "That picture changed while it was being copied. "
            "Try again.");
        good = false;
    }
    if (good && ::fsync(fd) != 0) good = false;
    if (::close(fd) != 0) good = false;
    if (!good) {
        if (error->isEmpty())
            *error = QStringLiteral(
                "Could not copy the picture into %1.")
                         .arg(wallpaperStoreDir());
        QFile::remove(temp);
        return QString();
    }
    *hashHex = hash.result().toHex();
    return temp;
}
// Atomically place temp at dest. rename(2) replaces a symlink
// itself, never its target, so a planted link at dest cannot
// redirect the write; a planted directory makes rename fail
// honestly. An existing regular file with identical content is
// kept (re-picking the same picture reuses the copy).
inline bool placeInStore(const QString& temp, const QString& dest,
                         const QByteArray& hashHex, QString* error) {
    const QFileInfo fi(dest);
    if (fi.exists() && !fi.isSymLink() && fi.isFile()) {
        QFile existing(dest);
        if (existing.open(QIODevice::ReadOnly)
            && QCryptographicHash::hash(existing.readAll(),
                                        QCryptographicHash::Sha256)
                       .toHex()
                   == hashHex) {
            QFile::remove(temp);
            ::chmod(QFile::encodeName(dest).constData(), 0644);
            return true;
        }
    }
    if (::rename(QFile::encodeName(temp).constData(),
                 QFile::encodeName(dest).constData()) != 0) {
        *error = QStringLiteral("Could not copy the picture into %1.")
                     .arg(wallpaperStoreDir());
        QFile::remove(temp);
        return false;
    }
    ::chmod(QFile::encodeName(dest).constData(), 0644);
    fsyncDir(wallpaperStoreDir());
    return true;
}
// Validate a candidate picture and return its canonical path +
// stored-file extension (from the DETECTED format, never the
// source suffix: a PNG named .exe is stored as .png, and a
// non-picture named .jpg is refused). A symlinked source is the
// user's own file and is followed once, via its canonical path;
// everything after that works on the resolved regular file.
inline bool validatePicture(const QString& srcPathOrUrl,
                            QString* canonical, QString* extension,
                            qint64* size, QString* error) {
    QString src = srcPathOrUrl.trimmed();
    if (src.startsWith(QLatin1String("file:"))) {
        src = QUrl(src).toLocalFile();
    } else if (src.contains(QLatin1String("://"))) {
        *error = QStringLiteral(
            "Only a picture file on this computer can be used "
            "as wallpaper.");
        return false;
    }
    if (src.isEmpty()) {
        *error = QStringLiteral("That picture could not be found.");
        return false;
    }
    const QFileInfo info(src);
    if (!info.exists() || !info.isFile()) {
        *error = QStringLiteral("That picture could not be found.");
        return false;
    }
    *canonical = info.canonicalFilePath();
    if (canonical->isEmpty()
        || !QFileInfo(*canonical).isFile()) {
        *error = QStringLiteral("That picture could not be found.");
        return false;
    }
    *size = QFileInfo(*canonical).size();
    if (*size <= 0) {
        *error = QStringLiteral("That file is empty, so it is "
                                "not a picture.");
        return false;
    }
    if (*size > kMaxWallpaperBytes) {
        *error = QStringLiteral(
            "That picture is larger than 50 MB, so it cannot "
            "be used as wallpaper.");
        return false;
    }
    QImageReader reader(*canonical);
    const QString format =
        QString::fromLatin1(reader.format()).toLower();
    static const QMap<QString, QString> allowed = {
        {QStringLiteral("jpeg"), QStringLiteral("jpg")},
        {QStringLiteral("png"), QStringLiteral("png")},
        {QStringLiteral("webp"), QStringLiteral("webp")},
        {QStringLiteral("bmp"), QStringLiteral("bmp")},
    };
    if (!reader.canRead() || !allowed.contains(format)) {
        *error = QStringLiteral(
            "That file is not a picture Vision can use as "
            "wallpaper (JPEG, PNG, WebP or BMP).");
        return false;
    }
    const QSize dims = reader.size();
    if (!dims.isValid() || dims.width() > kMaxWallpaperDimension
        || dims.height() > kMaxWallpaperDimension
        || qint64(dims.width()) * dims.height()
               > kMaxWallpaperPixels) {
        *error = QStringLiteral(
            "That picture is too large to use as wallpaper.");
        return false;
    }
    // Header sniffing alone accepts truncated/corrupt files the
    // shell would then fail on every repaint: force a real
    // (scaled) decode once, here.
    reader.setScaledSize(QSize(64, 64));
    if (reader.read().isNull()) {
        *error = QStringLiteral(
            "That picture could not be read — the file may be "
            "damaged.");
        return false;
    }
    *extension = allowed.value(format);
    return true;
}
} // namespace detail

// Validate + copy a picture into the store. Does NOT change any
// pref; applyCustomWallpaper() is the caller-facing contract.
inline ApplyResult importCustomWallpaper(const QString& srcPathOrUrl) {
    ApplyResult result;
    QString canonical, extension;
    qint64 size = -1;
    if (!detail::validatePicture(srcPathOrUrl, &canonical, &extension,
                                 &size, &result.error))
        return result;
    if (!detail::ensureStoreDir(&result.error)) return result;
    QByteArray hashHex;
    const QString temp = detail::copyToStoreTemp(
        canonical, size, &hashHex, &result.error);
    if (temp.isEmpty()) return result;
    QString base = QFileInfo(canonical).completeBaseName();
    base.replace(QRegularExpression(
                     QStringLiteral("[^A-Za-z0-9._-]+")),
                 QStringLiteral("-"));
    while (base.startsWith(QLatin1Char('.'))
           || base.startsWith(QLatin1Char('-')))
        base.remove(0, 1);
    base = base.left(48);
    if (base.isEmpty()) base = QStringLiteral("wallpaper");
    const QString dest = wallpaperStoreDir() + QLatin1Char('/') + base
                         + QLatin1Char('-')
                         + QString::fromLatin1(hashHex.left(12))
                         + QLatin1Char('.') + extension;
    if (!detail::placeInStore(temp, dest, hashHex, &result.error))
        return result;
    result.ok = true;
    result.path = dest;
    return result;
}

// Refresh the greeter mirror from the effective lock choice
// (custom picture, or the built-in dark member). No resolvable
// picture removes the mirror so the greeter falls back to its
// packaged picture instead of showing a stale one.
inline bool syncGreeterMirror(QString* error = nullptr) {
    QString localError;
    if (!error) error = &localError;
    const QString source = resolveSource(true, false, QString());
    const QString mirror = greeterMirrorPath();
    if (source.isEmpty()) {
        QFile::remove(mirror); // removes a link itself, not target
        return true;
    }
    const QString path = QUrl(source).toLocalFile();
    if (path == mirror) return true;
    QString canonical, extension;
    qint64 size = -1;
    if (!detail::validatePicture(path, &canonical, &extension, &size,
                                 error)) {
        QFile::remove(mirror);
        return false;
    }
    if (!detail::ensureStoreDir(error)) return false;
    QByteArray hashHex;
    const QString temp =
        detail::copyToStoreTemp(canonical, size, &hashHex, error);
    if (temp.isEmpty()) return false;
    return detail::placeInStore(temp, mirror, hashHex, error);
}

// THE contract for Settings + Files: target is "desktop" or
// "lock"; src is a local path or file:// URL. On success the
// picture is stored, the wallpaper/* keys are written in one
// sync (shell repaints live via its store watcher; the choice
// persists across logout/reboot), a lock apply clears lockSame,
// and the greeter mirror follows the effective lock picture.
inline ApplyResult applyCustomWallpaper(const QString& target,
                                        const QString& srcPathOrUrl) {
    ApplyResult result;
    if (target != QLatin1String("desktop")
        && target != QLatin1String("lock")) {
        result.error = QStringLiteral(
            "Wallpaper can be set for the desktop or the lock "
            "screen.");
        return result;
    }
    result = importCustomWallpaper(srcPathOrUrl);
    if (!result.ok) return result;
    QVector<QPair<QString, QVariant>> entries = {
        {QStringLiteral("wallpaper/") + target
             + QStringLiteral("Custom"),
         result.path},
        {QStringLiteral("wallpaper/") + target
             + QStringLiteral("Id"),
         QStringLiteral("custom")},
    };
    if (target == QLatin1String("lock"))
        entries.push_back(
            {QStringLiteral("wallpaper/lockSame"), false});
    sharedSetMany(entries);
    // Read back: a choice that did not land in the store must
    // not be reported as applied.
    if (sharedGet(QStringLiteral("wallpaper/") + target
                      + QStringLiteral("Id"),
                  QString())
                .toString()
            != QLatin1String("custom")
        || sharedGet(QStringLiteral("wallpaper/") + target
                         + QStringLiteral("Custom"),
                     QString())
                   .toString()
               != result.path
        || (target == QLatin1String("lock")
            && sharedGet(QStringLiteral("wallpaper/lockSame"), true)
                   .toBool())) {
        result.ok = false;
        result.error = QStringLiteral(
            "The wallpaper choice could not be saved.");
        return result;
    }
    QString mirrorError;
    if (!syncGreeterMirror(&mirrorError))
        result.warning = QStringLiteral(
            "Wallpaper set, but the sign-in screen picture could "
            "not be updated: %1")
                             .arg(mirrorError);
    return result;
}

} // namespace GlassWallpaper
