#pragma once
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QSettings>
#include <QVariant>
#include "glasswallpaper.h"
// Tiny QSettings bridge for QML (widget layout etc.). Qt.labs.settings is
// not present in every Qt install we compile against, so persistence goes
// through C++ QSettings like the rest of the shell. Org/app names are set
// in main.cpp, so shell-local values land in
// ~/.config/GlassOS/glass-shell.conf.
//
// Personalisation (wallpaper, appearance, dock/menu/widgets choices)
// does NOT live there: it lives in the shared store
// ~/.config/GlassOS/glass-ui.conf (common/glasswallpaper.h) that
// Settings writes. sharedGet/sharedSet below are that store, and
// sharedPrefsChanged fires when another process (Settings) rewrites it,
// so the desktop/lock/dock/menu re-read live without a restart.
class ShellPrefs : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(ShellPrefs)
    QML_SINGLETON
public:
    explicit ShellPrefs(QObject* parent = nullptr) : QObject(parent) {
        const QString path = GlassWallpaper::sharedConfigPath();
        // Watch the directory too: QSettings may replace the file
        // (temp + rename), which drops a file-only watch, and the file
        // may not exist until Settings first writes it.
        m_watcher.addPath(QFileInfo(path).absolutePath());
        if (QFileInfo::exists(path)) m_watcher.addPath(path);
        auto poke = [this, path]() {
            if (QFileInfo::exists(path)
                && !m_watcher.files().contains(path))
                m_watcher.addPath(path);
            emit sharedPrefsChanged();
        };
        connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, poke);
        connect(&m_watcher, &QFileSystemWatcher::directoryChanged,
                this, poke);
    }
    Q_INVOKABLE QString getString(const QString& key, const QString& fallback) const {
        return QSettings().value(key, fallback).toString();
    }
    Q_INVOKABLE void setString(const QString& key, const QString& value) {
        QSettings settings;
        settings.setValue(key, value);
        settings.sync();
    }
    // Shared personalisation store (glass-ui.conf). See header comment.
    Q_INVOKABLE QVariant sharedGet(const QString& key,
                                   const QVariant& fallback) const {
        return GlassWallpaper::sharedGet(key, fallback);
    }
    Q_INVOKABLE void sharedSet(const QString& key, const QVariant& value) {
        GlassWallpaper::sharedSet(key, value);
    }
    // Chosen wallpaper for a surface: file:// URL or "" (procedural
    // fallback). dirOverride is the QA wallpaper dir, "" in sessions.
    Q_INVOKABLE QString wallpaperSource(bool lock, bool light,
                                        const QString& dirOverride) const {
        return GlassWallpaper::resolveSource(lock, light, dirOverride);
    }
    Q_INVOKABLE QString wallpaperFill(bool lock) const {
        return GlassWallpaper::resolveFill(lock);
    }
    // Appearance: shared appearance/dark is canonical (Settings writes
    // it via GlassPreferences). Legacy shell-local appearance/light is
    // read only when the shared key was never written, and kept in sync
    // on write so older surfaces/QA prefs keep agreeing.
    Q_INVOKABLE bool appearanceLight() const {
        const QVariant dark = GlassWallpaper::sharedGet(
            QStringLiteral("appearance/dark"), QVariant());
        if (dark.isValid()) return !dark.toBool();
        return QSettings().value(QStringLiteral("appearance/light"),
                                 QStringLiteral("0")).toString()
               == QLatin1String("1");
    }
    Q_INVOKABLE void setAppearanceLight(bool light) {
        GlassWallpaper::sharedSet(QStringLiteral("appearance/dark"), !light);
        setString(QStringLiteral("appearance/light"),
                  light ? QStringLiteral("1") : QStringLiteral("0"));
    }
signals:
    void sharedPrefsChanged();
private:
    QFileSystemWatcher m_watcher;
};
