#include "backend.h"
#include <QDesktopServices>
#include <QDirIterator>
#include <QFileInfo>
#include <QUrl>
#include <QDateTime>
#include <algorithm>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QSaveFile>
namespace {
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
QVariantList loadList(const QString& name) {
    QFile f(dataFile(name));
    if (!f.open(QIODevice::ReadOnly)) return {};
    QJsonParseError e; auto doc = QJsonDocument::fromJson(f.readAll(), &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) return {};
    return doc.array().toVariantList();
}
bool saveList(const QString& name, const QVariantList& list) {
    // Atomic: a crash mid-write must not truncate favourites/playlists.
    QSaveFile f(dataFile(name));
    if (!f.open(QIODevice::WriteOnly)) return false;
    QByteArray bytes = QJsonDocument(QJsonArray::fromVariantList(list)).toJson();
    return f.write(bytes) == bytes.size() && f.commit();
}
} // namespace

MusicBackend::MusicBackend(QObject* parent) : QObject(parent) {
    for (const QVariant& v : loadList(QStringLiteral("favourites.json"))) {
        QString p = v.toMap().value(QStringLiteral("path")).toString();
        if (!p.isEmpty() && !m_favourites.contains(p)) m_favourites << p;
    }
    m_playlists = loadList(QStringLiteral("playlists.json"));
    rescan();
}
QString MusicBackend::musicDir() const {
    return QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
}
void MusicBackend::rescan() {
    m_tracks.clear();
    QStringList exts{QStringLiteral("*.mp3"), QStringLiteral("*.flac"),
        QStringLiteral("*.ogg"), QStringLiteral("*.opus"), QStringLiteral("*.m4a"),
        QStringLiteral("*.wav"), QStringLiteral("*.aac")};
    QDirIterator it(musicDir(), exts, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext() && m_tracks.size() < 5000) {
        QString path = it.next(); QFileInfo fi(path);
        // "Artist - Title" filename convention; anything else stays a
        // plain title with an honest Unknown Artist (no tag reader).
        QString base = fi.completeBaseName();
        // Strip a leading track number ("01. ", "01 - ", "1 ") so it is
        // never mistaken for the artist.
        int digits = 0;
        while (digits < base.size() && base[digits].isDigit()) digits++;
        if (digits > 0 && digits <= 3 && digits < base.size()
                && (base[digits] == QLatin1Char('.')
                    || base[digits] == QLatin1Char('-')
                    || base[digits] == QLatin1Char(' '))) {
            QString rest = base.mid(digits);
            while (!rest.isEmpty() && (rest[0] == QLatin1Char('.')
                   || rest[0] == QLatin1Char('-')
                   || rest[0] == QLatin1Char(' ')))
                rest = rest.mid(1);
            if (!rest.isEmpty()) base = rest;
        }
        QString artist = QStringLiteral("Unknown Artist"), title = base;
        int sep = base.indexOf(QStringLiteral(" - "));
        if (sep > 0 && sep + 3 < base.size()) {
            artist = base.left(sep).trimmed();
            title = base.mid(sep + 3).trimmed();
        }
        QString album = QFileInfo(fi.absolutePath()).fileName();
        if (fi.absolutePath() == musicDir()) album = QStringLiteral("Music");
        else if (artist == QStringLiteral("Unknown Artist")) {
            // Artist/Album/track layout: the folder above the album is
            // the artist when it is not the Music folder itself.
            QString parent = QFileInfo(fi.absolutePath()).absolutePath();
            if (parent != musicDir() && !parent.isEmpty())
                artist = QFileInfo(parent).fileName();
        }
        m_tracks << QVariantMap{
            {QStringLiteral("title"), title},
            {QStringLiteral("artist"), artist},
            {QStringLiteral("album"), album},
            {QStringLiteral("path"), path},
            {QStringLiteral("folder"), fi.absolutePath()},
            {QStringLiteral("format"), fi.suffix().toUpper()},
            {QStringLiteral("sizeMB"), QString::number(fi.size() / 1048576.0, 'f', 1)},
            {QStringLiteral("sizeBytes"), fi.size()},
            {QStringLiteral("modified"), fi.lastModified().toString(QStringLiteral("yyyy-MM-dd"))},
            {QStringLiteral("modifiedEpoch"), fi.lastModified().toSecsSinceEpoch()},
            {QStringLiteral("favourite"), m_favourites.contains(path)}};
    }
    if (m_tracks.size() >= 5000 && it.hasNext())
        m_error = QStringLiteral("Showing the first 5,000 tracks — this library is larger than Music can list yet.");
    std::sort(m_tracks.begin(), m_tracks.end(),
              [](const QVariant& a, const QVariant& b) {
        QString ka = a.toMap().value(QStringLiteral("artist")).toString()
                   + a.toMap().value(QStringLiteral("title")).toString();
        QString kb = b.toMap().value(QStringLiteral("artist")).toString()
                   + b.toMap().value(QStringLiteral("title")).toString();
        return ka.compare(kb, Qt::CaseInsensitive) < 0;
    });
    emit changed();
}
QVariantList MusicBackend::search(const QString& query, bool favouritesOnly) const {
    QVariantList out; QString q = query.trimmed();
    for (const QVariant& v : m_tracks) { QVariantMap m = v.toMap();
        if (favouritesOnly && !m.value(QStringLiteral("favourite")).toBool()) continue;
        if (!q.isEmpty() && !m.value(QStringLiteral("title")).toString()
                .contains(q, Qt::CaseInsensitive)
            && !m.value(QStringLiteral("artist")).toString()
                .contains(q, Qt::CaseInsensitive)
            && !m.value(QStringLiteral("album")).toString()
                .contains(q, Qt::CaseInsensitive)) continue;
        out << v; }
    return out;
}
void MusicBackend::toggleFavourite(const QString& path) {
    if (m_favourites.contains(path)) m_favourites.removeAll(path);
    else m_favourites << path;
    QVariantList rows; for (const QString& p : m_favourites)
        rows << QVariantMap{{QStringLiteral("path"), p}};
    m_error = saveList(QStringLiteral("favourites.json"), rows)
        ? QString() : QStringLiteral("Could not save favourites.");
    rescan();
}
bool MusicBackend::openExternally(const QString& path) {
    return QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

bool MusicBackend::revealInFolder(const QString& path) {
    return QDesktopServices::openUrl(
        QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
}
bool MusicBackend::savePlaylists() {
    bool ok = saveList(QStringLiteral("playlists.json"), m_playlists);
    m_error = ok ? QString() : QStringLiteral("Could not save playlists.");
    return ok;
}
bool MusicBackend::createPlaylist(const QString& name) {
    QString clean = name.trimmed();
    if (clean.isEmpty()) { m_error = QStringLiteral("Playlist name cannot be empty."); emit changed(); return false; }
    for (const QVariant& v : m_playlists)
        if (v.toMap().value(QStringLiteral("name")).toString()
                .compare(clean, Qt::CaseInsensitive) == 0) {
            m_error = QStringLiteral("A playlist named \u201c%1\u201d already exists.").arg(clean);
            emit changed(); return false;
        }
    m_playlists << QVariantMap{{QStringLiteral("name"), clean},
                               {QStringLiteral("paths"), QStringList()}};
    bool ok = savePlaylists();
    emit changed();
    return ok;
}
bool MusicBackend::deletePlaylist(const QString& name) {
    for (int i = 0; i < m_playlists.size(); i++)
        if (m_playlists[i].toMap().value(QStringLiteral("name")).toString() == name) {
            m_playlists.removeAt(i);
            bool ok = savePlaylists();
            emit changed();
            return ok;
        }
    return false;
}
bool MusicBackend::renamePlaylist(const QString& oldName, const QString& newName) {
    QString clean = newName.trimmed();
    if (clean.isEmpty()) {
        m_error = QStringLiteral("Playlist name cannot be empty.");
        emit changed(); return false;
    }
    for (const QVariant& v : m_playlists) {
        QString n = v.toMap().value(QStringLiteral("name")).toString();
        if (n != oldName && n.compare(clean, Qt::CaseInsensitive) == 0) {
            m_error = QStringLiteral("A playlist named \u201c%1\u201d already exists.").arg(clean);
            emit changed(); return false;
        }
    }
    for (int i = 0; i < m_playlists.size(); i++) {
        QVariantMap pl = m_playlists[i].toMap();
        if (pl.value(QStringLiteral("name")).toString() != oldName) continue;
        pl[QStringLiteral("name")] = clean;
        m_playlists[i] = pl;
        bool ok = savePlaylists();
        emit changed();
        return ok;
    }
    return false;
}
bool MusicBackend::addToPlaylist(const QString& name, const QString& path) {
    for (int i = 0; i < m_playlists.size(); i++) {
        QVariantMap pl = m_playlists[i].toMap();
        if (pl.value(QStringLiteral("name")).toString() != name) continue;
        QStringList paths = pl.value(QStringLiteral("paths")).toStringList();
        if (paths.contains(path)) {
            m_error = QStringLiteral("That track is already in \u201c%1\u201d.").arg(name);
            emit changed(); return false;
        }
        paths << path;
        pl[QStringLiteral("paths")] = paths;
        m_playlists[i] = pl;
        bool ok = savePlaylists();
        emit changed();
        return ok;
    }
    return false;
}
bool MusicBackend::removeFromPlaylist(const QString& name, const QString& path) {
    for (int i = 0; i < m_playlists.size(); i++) {
        QVariantMap pl = m_playlists[i].toMap();
        if (pl.value(QStringLiteral("name")).toString() != name) continue;
        QStringList paths = pl.value(QStringLiteral("paths")).toStringList();
        paths.removeAll(path);
        pl[QStringLiteral("paths")] = paths;
        m_playlists[i] = pl;
        bool ok = savePlaylists();
        emit changed();
        return ok;
    }
    return false;
}
QVariantList MusicBackend::playlistTracks(const QString& name) const {
    QVariantList out;
    for (const QVariant& v : m_playlists) {
        QVariantMap pl = v.toMap();
        if (pl.value(QStringLiteral("name")).toString() != name) continue;
        for (const QString& path : pl.value(QStringLiteral("paths")).toStringList())
            for (const QVariant& t : m_tracks)
                if (t.toMap().value(QStringLiteral("path")).toString() == path)
                    out << t;
    }
    return out;
}
