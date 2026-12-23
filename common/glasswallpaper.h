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
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QSettings>
#include <QStandardPaths>
#include <QString>
#include <QUrl>
#include <QVariant>
#include <QVector>
#include <QPair>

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
inline QString wallpaperDir() {
    const QString env = QString::fromLocal8Bit(qgetenv("GLASS_WALLPAPER_DIR"));
    return env.isEmpty() ? QStringLiteral("/usr/share/backgrounds/glassos")
                         : env;
}
inline QString builtinPath(const QString& id, bool dark,
                           const QString& dirOverride) {
    const QString dir = dirOverride.isEmpty() ? wallpaperDir() : dirOverride;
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

} // namespace GlassWallpaper
