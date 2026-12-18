#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Scans the real ~/Music folder. Track facts come from the file itself:
// title/artist split from an "Artist - Title" filename when present
// (otherwise the filename is the title and the artist is honestly
// "Unknown Artist" -- no tag reader is in this build, so no ID3/FLAC
// tags are claimed), album = containing folder name, format/size/mtime
// from the filesystem. Favourites and playlists persist as JSON in the
// app data dir. Playback is an honest limit: QtMultimedia is not in
// this build, so Play opens the track in the system default player and
// the UI says so -- no fake progress, volume or duration.
class MusicBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Music)
    QML_SINGLETON
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY changed)
    Q_PROPERTY(QVariantList playlists READ playlists NOTIFY changed)
    Q_PROPERTY(QString musicDir READ musicDir CONSTANT)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(int favouriteCount READ favouriteCount NOTIFY changed)
public:
    explicit MusicBackend(QObject* parent = nullptr);
    QVariantList tracks() const { return m_tracks; }
    QVariantList playlists() const { return m_playlists; }
    QString musicDir() const;
    QString error() const { return m_error; }
    int favouriteCount() const { return m_favourites.size(); }
    Q_INVOKABLE void rescan();
    Q_INVOKABLE QVariantList search(const QString& query, bool favouritesOnly) const;
    Q_INVOKABLE void toggleFavourite(const QString& path);
    Q_INVOKABLE bool openExternally(const QString& path);
    Q_INVOKABLE bool revealInFolder(const QString& path);
    // Playlists: [{name, paths:[...]}] persisted to playlists.json.
    Q_INVOKABLE bool createPlaylist(const QString& name);
    Q_INVOKABLE bool deletePlaylist(const QString& name);
    Q_INVOKABLE bool renamePlaylist(const QString& oldName, const QString& newName);
    Q_INVOKABLE bool addToPlaylist(const QString& name, const QString& path);
    Q_INVOKABLE bool removeFromPlaylist(const QString& name, const QString& path);
    Q_INVOKABLE QVariantList playlistTracks(const QString& name) const;
signals: void changed();
private:
    bool savePlaylists();
    QVariantList m_tracks, m_playlists;
    QStringList m_favourites;
    QString m_error;
};
