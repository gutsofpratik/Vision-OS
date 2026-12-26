#pragma once
#include "libraryscan.h"
#include "librarywatch.h"
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <QElapsedTimer>
#include <QSet>
#include <atomic>
#include <memory>

class QAudioOutput;
class QFileSystemWatcher;
class QTimer;
class QMediaPlayer;
class MprisPublisher;

// Scans the real ~/Music folder. Track facts come from the file itself:
// title/artist/album/genre/composer from the embedded tags
// (src/tracktags.*: ID3v2/ID3v1, FLAC/Ogg/Opus Vorbis comments,
// MP4 ©nam/©ART/aART/©alb/©gen/gnre/©wrt, WAV ID3/INFO), each field
// falling back on its own when the tag is absent or corrupt — title/
// artist split from an "Artist - Title" filename when present
// (otherwise the filename is the title and the artist is honestly
// "Unknown Artist"), album = containing folder name. Format/size/mtime
// come from the filesystem; untagged tracks carry no genre/composer.
// The Music folder tree is watched (src/librarywatch.h owns the
// rules): files added, removed or renamed schedule one debounced
// rescan, and per-file watches on the scanned tracks (capped,
// watchTruncated says when the cap bites) catch a file retagged
// in place under the same name the same way, so the library
// follows the folder without a manual Rescan. A change during a
// scan rescans once it finishes instead of cancelling it.
// The scan (src/libraryscan.*) runs on a worker thread: the window
// is usable immediately, scanning/scanCount report honest progress
// (a running count -- the total is unknowable until the walk ends,
// so no invented percentage), and cancelScan() stops it at the
// next file, keeping the previous library on screen. Results
// publish atomically when a scan completes, never row by row, so
// Albums/Artists/search never churn mid-scan. The tag read rides
// the one scan pass (seek-based, audio and cover art never read,
// 5,000-track cap) and is cached by path+size+mtime, so rescans do
// not re-open unchanged files. Favourites and playlists persist as
// JSON in the app data dir.
//
// Playback is real, in-app, via QtMultimedia: a QMediaPlayer feeding a
// QAudioOutput on the default output device. The backend owns the
// transport so the UI, end-of-track advance and the MPRIS publisher
// (org.mpris.MediaPlayer2.glassmusic, see mpris.cpp) all drive the
// same state: Up Next queue first, then the context list the track was
// played from (the visible view), shuffle/repeat-one, play history for
// Previous, seek, volume/mute (persisted). Embedded tags the player
// reports (title/artist/album) still override the library row for
// the now-playing track when present. Failures are honest: no audio
// output device or a decoder error lands in playbackError and nothing
// pretends to play; opening in the system default player stays
// available as the explicit fallback (openExternally). Tags are
// editable in place (src/tageditor.*: ID3v2, FLAC and Ogg
// Vorbis/Opus comments, WAV id3 chunks and MP4/M4A atoms
// rewritten atomically, everything not edited preserved;
// fragmented/encrypted MP4 refuses and the sheet says why).
// Batch editing (src/batchtags.*) applies flagged fields to
// many tracks at once with a per-file report: unsupported,
// read-only, playing and duplicate files are refused/skipped
// with the reason stated while the rest still save.
class MusicBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Music)
    QML_SINGLETON
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY changed)
    Q_PROPERTY(QVariantList playlists READ playlists NOTIFY changed)
    Q_PROPERTY(QString musicDir READ musicDir CONSTANT)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(int favouriteCount READ favouriteCount NOTIFY changed)
    // Library scan state: scanning while the worker thread walks
    // the Music folder, scanCount the files processed so far.
    // libraryLoaded is false until the first scan completes, so
    // the UI can tell "still scanning / scan cancelled" apart from
    // an honestly empty library.
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanChanged)
    Q_PROPERTY(int scanCount READ scanCount NOTIFY scanChanged)
    Q_PROPERTY(bool libraryLoaded READ libraryLoaded NOTIFY scanChanged)
    // Filesystem watch state: watchingLibrary while the Music tree
    // is watched for arrivals/departures and in-place retags,
    // watchTruncated when the tree or the track list exceeds the
    // directory/file watch caps (part of the library then still
    // needs a manual Rescan to notice an in-place edit).
    Q_PROPERTY(bool watchingLibrary READ watchingLibrary NOTIFY scanChanged)
    Q_PROPERTY(bool watchTruncated READ watchTruncated NOTIFY scanChanged)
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
    // Playback speed on the fixed ladder (src/playbackrate.h),
    // persisted; MPRIS Rate reads/writes the same value.
    Q_PROPERTY(double playbackRate READ playbackRate WRITE setPlaybackRate
               NOTIFY playbackChanged)
    Q_PROPERTY(QString playbackError READ playbackError NOTIFY playbackChanged)
    Q_PROPERTY(bool mprisAvailable READ mprisAvailable NOTIFY playbackChanged)
    // Tags from the playing file itself; empty when the file has none.
    Q_PROPERTY(QString metaTitle READ metaTitle NOTIFY playbackChanged)
    Q_PROPERTY(QString metaArtist READ metaArtist NOTIFY playbackChanged)
    Q_PROPERTY(QString metaAlbum READ metaAlbum NOTIFY playbackChanged)
    // Lyrics for the current track (src/lyrics.*): sidecar .lrc or
    // embedded ID3/FLAC/MP4 tags; synced beats unsynced. Lines are
    // [{timeMs, text}] with timeMs -1 when unsynced. lyricsSource is
    // "sidecar", "embedded" or "" (none — stated, never invented).
    Q_PROPERTY(QVariantList lyricsLines READ lyricsLines NOTIFY lyricsChanged)
    Q_PROPERTY(bool lyricsSynced READ lyricsSynced NOTIFY lyricsChanged)
    Q_PROPERTY(QString lyricsSource READ lyricsSource NOTIFY lyricsChanged)
    Q_PROPERTY(QString lyricsSourceName READ lyricsSourceName NOTIFY lyricsChanged)
    // Settings > Accessibility > Captions > Prefer closed captions
    // and subtitles (shared a11y/*, common/glassa11y.h): ON means
    // the lyrics panel opens by itself when a track with lyrics
    // starts. Watched live, so toggling in Settings applies to the
    // playing track without a restart.
    Q_PROPERTY(bool captionsPreferred READ captionsPreferred
               NOTIFY captionsPreferredChanged)
    // Live radio (src/radiostations.h): curated public streams.
    // radioStations is the shelf [{id,name,genre,description}];
    // radioState is idle|connecting|playing|stopped|unavailable,
    // "playing" only from the player's own buffered report, and
    // radioTitle is the stream's own now-playing title when it
    // sends one (never invented). isRadio: currentPath is a station.
    Q_PROPERTY(QVariantList radioStations READ radioStations CONSTANT)
    Q_PROPERTY(bool isRadio READ isRadio NOTIFY radioChanged)
    Q_PROPERTY(QString radioStationId READ radioStationId NOTIFY radioChanged)
    Q_PROPERTY(QString radioStationName READ radioStationName NOTIFY radioChanged)
    Q_PROPERTY(QString radioState READ radioState NOTIFY radioChanged)
    Q_PROPERTY(QString radioTitle READ radioTitle NOTIFY radioChanged)
public:
    explicit MusicBackend(QObject* parent = nullptr);
    ~MusicBackend() override;
    QVariantList tracks() const { return masterOn() ? m_tracks : QVariantList(); }
    QVariantList playlists() const { return masterOn() ? m_playlists : QVariantList(); }
    QString musicDir() const;
    QString error() const { return m_error; }
    int favouriteCount() const { return masterOn() ? m_favourites.size() : 0; }
    bool scanning() const { return m_scanning; }
    int scanCount() const { return m_scanCount; }
    bool libraryLoaded() const { return m_libraryLoaded; }
    bool watchingLibrary() const { return m_watchingLibrary; }
    bool watchTruncated() const { return m_watchTruncated; }
    // Starts a scan on the worker thread and returns immediately.
    // Called while a scan is running, it cancels that scan and
    // restarts once it stops (the newest request wins).
    Q_INVOKABLE void rescan();
    // Stops the running scan at the next file; the library already
    // on screen (if any) stays exactly as it was.
    Q_INVOKABLE void cancelScan();
    // Album identity for the QML derivations (src/albumgroup.h):
    // name + album artist, so same-named albums by different
    // artists stay apart and a compilation stays together.
    Q_INVOKABLE QString albumGroupKey(const QString& album,
                                      const QString& albumArtist) const;
    Q_INVOKABLE QVariantList search(const QString& query, bool favouritesOnly) const;
    Q_INVOKABLE void toggleFavourite(const QString& path);
    Q_INVOKABLE bool openExternally(const QString& path);
    Q_INVOKABLE bool revealInFolder(const QString& path);
    // Tag editing (src/tageditor.*): tagEditInfo(path) is what
    // the Edit Tags sheet shows -- {supported, format, reason,
    // title, artist, albumArtist, album, genre, composer (multi
    // values joined "; "), date, track ("3/12"), size,
    // mtimeMs}. The fields are the
    // file's embedded values, never the filename/folder fallback,
    // so saving cannot bake a guess into the file. saveTags
    // returns "" on success (the library rescans so the row,
    // Albums and Artists pick the new tags up) or the refusal
    // verbatim; size/mtimeMs from the sheet guard against the
    // file changing on disk under it. The playing track refuses:
    // the player may hold the file open, and its reported tags
    // would fight the edit -- stop it first.
    Q_INVOKABLE QVariantMap tagEditInfo(const QString& path) const;
    // Batch tag editing: batchTagInfo(paths) is the batch
    // sheet's prefill -- {total, supported, unsupported,
    // protectedCount, title/artist/albumArtist/album/genre/
    // composer/date/track (the agreed value, "" when mixed),
    // mixedTitle/mixedArtist/...}. saveBatchTags(paths, patch)
    // applies only the patch keys present (title/artist/
    // albumArtist/album/genre/composer/date/track, multi
    // values "; "-joined; a key
    // present with "" clears that tag everywhere) and returns
    // {summary, updated, unchanged, refused, skipped,
    // entries:[{path, name, status, reason}]}. The loaded
    // track is protected (skipped, stated); the library
    // rescans when anything actually updated.
    Q_INVOKABLE QVariantMap batchTagInfo(
        const QStringList& paths) const;
    Q_INVOKABLE QVariantMap saveBatchTags(
        const QStringList& paths, const QVariantMap& patch);
    Q_INVOKABLE QString saveTags(const QString& path,
                                 const QString& title,
                                 const QString& artist,
                                 const QString& albumArtist,
                                 const QString& album,
                                 const QString& genre,
                                 const QString& composer,
                                 const QString& date,
                                 const QString& track,
                                 qint64 size, qint64 mtimeMs);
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
    QVariantList lyricsLines() const { return m_lyricsLines; }
    bool lyricsSynced() const { return m_lyricsSynced; }
    QString lyricsSource() const { return m_lyricsSource; }
    QString lyricsSourceName() const { return m_lyricsSourceName; }
    // Line being sung at positionMs, or -1 (unsynced / before the
    // first line). QML binds this to positionMs for the highlight.
    Q_INVOKABLE int lyricsIndexAt(qint64 positionMs) const;
    // Re-read sidecar/embedded lyrics for the current track (the
    // panel calls this on open, so a .lrc added mid-playback shows).
    Q_INVOKABLE void reloadLyrics();
    bool captionsPreferred() const { return m_captionsPreferred; }
    // Re-read the shared pref now (the config files are also
    // watched; this is the belt-and-braces read on track change).
    Q_INVOKABLE void refreshCaptionsPreferred();
    // Library facts for a path (tagged title/artist/album with
    // filename/folder fallback), for the MPRIS metadata when the
    // player reports no tags of its own.
    QVariantMap trackFacts(const QString& path) const;
    Q_INVOKABLE void playTrack(const QString& path,
                               const QStringList& contextPaths = {});
    // Radio transport: playRadio connects (fallback URLs in order,
    // then honest unavailable); stopRadio halts the stream but keeps
    // the station current so Play reconnects live. toggleRadio is
    // the tile tap: same station playing/connecting stops, else plays.
    QVariantList radioStations() const;
    bool isRadio() const;
    QString radioStationId() const { return m_radioId; }
    QString radioStationName() const;
    QString radioState() const { return m_radioState; }
    QString radioTitle() const { return m_radioTitle; }
    Q_INVOKABLE void playRadio(const QString& stationId);
    Q_INVOKABLE void stopRadio();
    Q_INVOKABLE void toggleRadio(const QString& stationId);
    Q_INVOKABLE void togglePlayPause();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void seek(qint64 positionMs);
    double playbackRate() const;
    Q_INVOKABLE void setPlaybackRate(double rate);
    Q_INVOKABLE void setVolume(double volume);
    Q_INVOKABLE void setMuted(bool muted);
    Q_INVOKABLE void setShuffle(bool shuffle);
    Q_INVOKABLE void setRepeatOne(bool repeatOne);
    Q_INVOKABLE void enqueue(const QString& path);
    Q_INVOKABLE void removeFromQueue(int index);
    Q_INVOKABLE void clearQueue();
signals:
    void changed();
    void scanChanged();
    void playbackChanged();
    void positionChanged();
    void queueChanged();
    void volumeChanged();
    void currentPathChanged();
    void lyricsChanged();
    void captionsPreferredChanged();
    void radioChanged();
    // MPRIS Raise: the window lives in QML, so it listens for this.
    void raiseRequested();
private:
    // Security batch950: Settings Privacy > Media & Music master.
    bool masterOn() const;
    bool refuseIfMasterOff();
    void ensureStoresLoaded();
    bool m_storesLoaded = false;
    void startScan();
    void finishScan(quint64 generation, LibraryScan::Result result);
    // (Re)build the watched directory + track-file sets from the
    // Music tree and the scanned rows; called at startup and
    // after every scan (new subfolders, new/retagged tracks).
    void refreshLibraryWatch();
    void noteLibraryChange(); // a watched directory/file changed
    void runWatchRescan();    // debounce timer fired
    bool savePlaylists();
    bool ensurePlayer(); // lazy: no QMediaPlayer without audio device (segfault guard)
    void startPlayback(const QString& path, bool fromHistory);
    // Record a local track Previous can return to. Radio identity
    // ("radio:<id>") is never history: Previous is disabled while a
    // station is current, and a station is not a file to reopen.
    void noteHistory(const QString& path);
    void advance(bool manual); // end-of-track (manual=false) or Next
    void finishPlayback(); // natural end, nothing next: keep track current
    void setPlaybackError(const QString& error);
    void handlePlaybackFailure(const QString& error); // stop+skip-on-error, bounded
    void publishMpris(); // PropertiesChanged for the player interface
    void loadLyrics(const QString& path); // sidecar/embedded, on track change
    void startRadioUrl(); // connect m_radioUrlIndex of m_radioId
    void failRadio(const QString& error); // next fallback or unavailable
    void setRadioState(const QString& state); // + guest-visible log line
    void clearRadio(); // local playback takes over
    void watchCaptionsPref();
    // Embedded tags, cached by path and validated by size+mtime
    // (src/libraryscan.*): handed to the scan worker by value and
    // replaced with the updated cache when it finishes, so a
    // rescan re-opens only files that actually changed.
    LibraryScan::TagCache m_tagCache;
    bool m_scanning = false;
    int m_scanCount = 0;
    bool m_libraryLoaded = false;   // a scan has completed once
    bool m_libraryTruncated = false; // last completed scan hit the cap
    bool m_scanPending = false;     // rescan asked for mid-scan
    quint64 m_scanGeneration = 0;   // stale worker results are dropped
    std::shared_ptr<std::atomic<bool>> m_scanCancel;
    QVariantList m_tracks, m_playlists;
    QStringList m_favourites;
    QString m_error;
    QMediaPlayer* m_player = nullptr;
    QAudioOutput* m_audio = nullptr;
    MprisPublisher* m_mpris = nullptr;
    QString m_currentPath;
    QStringList m_context;  // paths Next/Previous walk after the queue
    QStringList m_queue;    // Up Next, in play order
    QStringList m_history;  // previously played local paths (Previous)
    QString m_playbackError;
    QString m_metaTitle, m_metaArtist, m_metaAlbum;
    QVariantList m_lyricsLines;
    QVector<qint64> m_lyricsTimes; // parallel to m_lyricsLines, synced only
    bool m_lyricsSynced = false;
    QString m_lyricsSource, m_lyricsSourceName;
    double m_volume = 0.8;
    bool m_muted = false;
    bool m_shuffle = false;
    bool m_repeatOne = false;
    double m_rate = 1.0;
    bool m_advancing = false; // end-of-track re-entrancy guard
    bool m_handlingFailure = false;
    int m_consecutiveFailures = 0;
    QSet<QString> m_failedPaths; // skip-on-error run, cleared on load
    bool m_captionsPreferred = false;
    QString m_radioId;                 // "" = local playback
    QString m_radioState = QStringLiteral("idle");
    QString m_radioTitle;              // stream-reported, may stay ""
    int m_radioUrlIndex = 0;           // fallback being tried
    QTimer* m_radioTimer = nullptr;    // connecting timeout
    bool m_radioFailing = false; // one failure per URL (error+status both fire)
    QFileSystemWatcher* m_prefWatcher = nullptr;
    QFileSystemWatcher* m_libraryWatcher = nullptr;
    QTimer* m_watchTimer = nullptr;
    LibraryWatch::Debouncer m_watchDebounce;
    // Monotonic clock for the debounce (batch443): wall-clock
    // epoch ms let a clock step stall/overflow the rescan timer.
    QElapsedTimer m_watchClock;
    bool m_watchingLibrary = false;
    bool m_watchTruncated = false;
    bool m_rescanAfterScan = false; // change landed mid-scan
};
