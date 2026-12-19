#pragma once
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QFileSystemWatcher>
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QSettings>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QVariant>
#include <QColor>
#include <QImage>
#include <QUrl>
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
    // Per-pill refraction rects for the KWin glass effect: CC/Search
    // publish their pill/card rects (window-local logical px
    // [x,y,w,h,radius]) so displacement bends at each pill edge,
    // not the whole overlay window. Atomic replace; effect caches
    // by mtime. Surface name is sanitised to a filename.
    Q_INVOKABLE void publishGlassRects(const QString& surface,
                                       const QVariantList& rects) {
        QString name;
        for (QChar c : surface)
            if (c.isLetterOrNumber() || c == QLatin1Char('-')) name += c;
        if (name.isEmpty()) return;
        const QString dir = QStandardPaths::writableLocation(
            QStandardPaths::ConfigLocation) + QStringLiteral("/GlassOS");
        QDir().mkpath(dir);
        QJsonArray arr;
        for (const QVariant& v : rects) {
            const QVariantList r = v.toList();
            if (r.size() != 5) continue;
            QJsonArray row;
            for (const QVariant& n : r) row.append(n.toDouble());
            arr.append(row);
        }
        QSaveFile f(dir + QStringLiteral("/glass-rects-") + name
                    + QStringLiteral(".json"));
        if (f.open(QIODevice::WriteOnly)) {
            f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
            f.commit();
        }
    }
    // Shared personalisation store (glass-ui.conf). See header comment.
    Q_INVOKABLE QVariant sharedGet(const QString& key,
                                   const QVariant& fallback) const {
        return GlassWallpaper::sharedGet(key, fallback);
    }
    Q_INVOKABLE void sharedSet(const QString& key, const QVariant& value) {
        GlassWallpaper::sharedSet(key, value);
    }
    // Configured keyboard layouts for the menu-bar input menu
    // (Settings > Keyboard > Show input menu in menu bar):
    // kcminputrc LayoutList ("us,in"), repo convention [Keyboard]
    // with the KCM-written [Layout] section as fallback. Empty =
    // system default only; the live KWin layout is not claimed.
    Q_INVOKABLE QString inputLayouts() const {
        const QString path = QStandardPaths::writableLocation(
            QStandardPaths::ConfigLocation)
            + QStringLiteral("/kcminputrc");
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            return QString();
        QString section, keyboard, layout;
        const QStringList lines = QString::fromUtf8(f.readAll())
                                      .split(QLatin1Char('\n'));
        for (const QString& raw : lines) {
            const QString line = raw.trimmed();
            if (line.startsWith(QLatin1Char('['))
                && line.endsWith(QLatin1Char(']'))) {
                section = line.mid(1, line.size() - 2);
                continue;
            }
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq <= 0) continue;
            const QString key = line.left(eq).trimmed();
            if (key != QStringLiteral("LayoutList")
                && key != QStringLiteral("Layout"))
                continue;
            const QString value = line.mid(eq + 1).trimmed();
            if (value.isEmpty()) continue;
            if (section == QStringLiteral("Keyboard")
                && keyboard.isEmpty())
                keyboard = value;
            else if (section == QStringLiteral("Layout")
                     && layout.isEmpty())
                layout = value;
        }
        return !keyboard.isEmpty() ? keyboard : layout;
    }
    // logind session count for fast-user-switching "show when
    // active" (Settings > Menu Bar): one file per session under
    // /run/systemd/sessions; 1 when logind is not reporting.
    Q_INVOKABLE int sessionCount() const {
        const QStringList entries = QDir(QStringLiteral(
            "/run/systemd/sessions"))
            .entryList(QDir::Files | QDir::NoDotAndDotDot);
        return entries.isEmpty() ? 1 : entries.size();
    }
    // GECOS full name of the current user from /etc/passwd (the
    // fast-user menu's "Full name" style); empty when unset, in
    // which case QML falls back to the account name.
    Q_INVOKABLE QString userFullName() const {
        const QString user = qEnvironmentVariable("USER");
        QFile f(QStringLiteral("/etc/passwd"));
        if (user.isEmpty()
            || !f.open(QIODevice::ReadOnly | QIODevice::Text))
            return QString();
        const QStringList lines = QString::fromUtf8(f.readAll())
                                      .split(QLatin1Char('\n'));
        for (const QString& line : lines) {
            const QStringList fields = line.split(QLatin1Char(':'));
            if (fields.size() >= 5 && fields.at(0) == user)
                return fields.at(4).split(QLatin1Char(','))
                           .first().trimmed();
        }
        return QString();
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
    // Average colour of the current desktop picture (Settings >
    // Appearance > Tint windows with wallpaper colour). The image
    // is decoded scaled to 8x8 and averaged; transparent when no
    // picture resolves or it cannot be decoded, so QML applies
    // no tint instead of inventing one.
    Q_INVOKABLE QColor wallpaperAverageColour(bool light) const {
        const QString src = GlassWallpaper::resolveSource(
            false, light, QString());
        if (src.isEmpty()) return QColor(Qt::transparent);
        QImage img(QUrl(src).toLocalFile());
        if (img.isNull()) return QColor(Qt::transparent);
        img = img.scaled(8, 8, Qt::IgnoreAspectRatio,
                         Qt::SmoothTransformation)
                  .convertToFormat(QImage::Format_ARGB32);
        qint64 r = 0, g = 0, b = 0;
        const int n = img.width() * img.height();
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x) {
                const QColor c = img.pixelColor(x, y);
                r += c.red(); g += c.green(); b += c.blue();
            }
        return n > 0 ? QColor(int(r / n), int(g / n), int(b / n))
                     : QColor(Qt::transparent);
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
