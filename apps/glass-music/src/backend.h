#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class QAudioOutput;
class QMediaPlayer;
class MprisPublisher;

// Scans the real ~/Music folder. Track facts come from the file itself:
// title/artist split from an "Artist - Title" filename when present
// (otherwise the filename is the title and the artist is honestly
// "Unknown Artist"), album = containing folder name, format/size/mtime
// from the filesystem. Favourites and playlists persist as JSON in the
// app data dir.
//
// Playback is real, in-app, via QtMultimedia: a QMediaPlayer feeding a
// QAudioOutput on the default output device. The backend owns the
// transport so the UI, end-of-track advance and the MPRIS publisher
// (org.mpris.MediaPlayer2.glassmusic, see mpris.cpp) all drive the
// same state: Up Next queue first, then the context list the track was
// played from (the visible view), shuffle/repeat-one, play history for
// Previous, seek, volume/mute (persisted). Embedded tags the player
// reports (title/artist/album) override the filename guess for the
// now-playing track only. Failures are honest: no audio output device
// or a decoder error lands in playbackError and nothing pretends to
// play; opening in the system default player stays available as the
// explicit fallback (openExternally).
class MusicBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Music)
    QML_SINGLETON
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY changed)
    Q_PROPERTY(QVariantList playlists READ playlists NOTIFY changed)
    Q_PROPERTY(QString musicDir READ musicDir CONSTANT)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(int favouriteCount READ favouriteCount NOTIFY changed)
    // Transport. playbackState: "playing" | "paused" | "stopped".
    Q_PROPERTY(QString playbackState READ playbackState NOTIFY playbackChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playbackChanged)
    Q_PROPERTY(QString currentPath READ currentPath NOTIFY currentPathChanged)
    Q_PROPERTY(qint64 positionMs READ positionMs NOTIFY positionChanged)
    Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY playbackChanged)
    Q_PROPERTY(bool seekable READ seekable NOTIFY playbackChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY volumeChanged)
    Q_PROPERTY(QStringList queue READ queue NOTIFY queueChanged)
    Q_PROPERTY(bool shuffle READ shuffle WRITE setShuffle NOTIFY playbackChanged)
    Q_PROPERTY(bool repeatOne READ repeatOne WRITE setRepeatOne NOTIFY playbackChanged)
    Q_PROPERTY(QString playbackError READ playbackError NOTIFY playbackChanged)
    Q_PROPERTY(bool mprisAvailable READ mprisAvailable NOTIFY playbackChanged)
    // Tags from the playing file itself; empty when the file has none.
    Q_PROPERTY(QString metaTitle READ metaTitle NOTIFY playbackChanged)
    Q_PROPERTY(QString metaArtist READ metaArtist NOTIFY playbackChanged)
    Q_PROPERTY(QString metaAlbum READ metaAlbum NOTIFY playbackChanged)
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

    // Transport. playTrack's contextPaths is the list Next/Previous
    // walk when the queue is empty (the view the user played from);
    // pass an empty list to keep the previous context.
    QString playbackState() const;
    bool playing() const;
    QString currentPath() const { return m_currentPath; }
    qint64 positionMs() const;
    qint64 durationMs() const;
    bool seekable() const;
    double volume() const { return m_volume; }
    bool muted() const { return m_muted; }
    QStringList queue() const { return m_queue; }
    bool shuffle() const { return m_shuffle; }
    bool repeatOne() const { return m_repeatOne; }
    QString playbackError() const { return m_playbackError; }
    bool mprisAvailable() const;
    QString metaTitle() const { return m_metaTitle; }
    QString metaArtist() const { return m_metaArtist; }
    QString metaAlbum() const { return m_metaAlbum; }
    // Filename-derived facts for a library path (title/artist/album),
    // for the MPRIS metadata when the file carries no tags.
    QVariantMap trackFacts(const QString& path) const;
    Q_INVOKABLE void playTrack(const QString& path,
                               const QStringList& contextPaths = {});
    Q_INVOKABLE void togglePlayPause();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void seek(qint64 positionMs);
    double playbackRate() const; // MPRIS Rate (no UI control yet)
    void setPlaybackRate(double rate);
    Q_INVOKABLE void setVolume(double volume);
    Q_INVOKABLE void setMuted(bool muted);
    Q_INVOKABLE void setShuffle(bool shuffle);
    Q_INVOKABLE void setRepeatOne(bool repeatOne);
    Q_INVOKABLE void enqueue(const QString& path);
    Q_INVOKABLE void removeFromQueue(int index);
    Q_INVOKABLE void clearQueue();
signals:
    void changed();
    void playbackChanged();
    void positionChanged();
    void queueChanged();
    void volumeChanged();
    void currentPathChanged();
    // MPRIS Raise: the window lives in QML, so it listens for this.
    void raiseRequested();
private:
    bool savePlaylists();
    void startPlayback(const QString& path, bool fromHistory);
    void advance(bool manual); // end-of-track (manual=false) or Next
    void setPlaybackError(const QString& error);
    void publishMpris(); // PropertiesChanged for the player interface
    QVariantList m_tracks, m_playlists;
    QStringList m_favourites;
    QString m_error;
    QMediaPlayer* m_player = nullptr;
    QAudioOutput* m_audio = nullptr;
    MprisPublisher* m_mpris = nullptr;
    QString m_currentPath;
    QStringList m_context;  // paths Next/Previous walk after the queue
    QStringList m_queue;    // Up Next, in play order
    QStringList m_history;  // previously played paths (Previous)
    QString m_playbackError;
    QString m_metaTitle, m_metaArtist, m_metaAlbum;
    double m_volume = 0.8;
    bool m_muted = false;
    bool m_shuffle = false;
    bool m_repeatOne = false;
    bool m_advancing = false; // end-of-track re-entrancy guard
};
