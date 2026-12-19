#include "backend.h"
#include "albumgroup.h"
#include "playbackrate.h"
#include "glassa11y.h"
#include "lyrics.h"
#include "mpris.h"
#include "tracktags.h"
#include <QAudioDevice>
#include <QAudioOutput>
#include <QMediaDevices>
#include <QMediaMetaData>
#include <QMediaPlayer>
#include <QRandomGenerator>
#include <QSet>
#include <QSettings>
#include <QDesktopServices>
#include <QDirIterator>
#include <QFileSystemWatcher>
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
    // Real playback: QMediaPlayer -> QAudioOutput (default device,
    // re-resolved on every play). Volume/mute persist across launches.
    m_audio = new QAudioOutput(this);
    m_player = new QMediaPlayer(this);
    m_player->setAudioOutput(m_audio);
    QSettings settings;
    m_volume = qBound(0.0, settings.value(QStringLiteral("music/volume"),
                                          0.8).toDouble(), 1.0);
    m_muted = settings.value(QStringLiteral("music/muted"), false).toBool();
    m_audio->setVolume(float(m_volume));
    m_audio->setMuted(m_muted);
    m_rate = PlaybackRate::snap(
        settings.value(QStringLiteral("music/rate"), 1.0).toDouble());
    m_player->setPlaybackRate(m_rate);
    connect(m_player, &QMediaPlayer::playbackStateChanged, this,
            [this] { emit playbackChanged(); publishMpris(); });
    connect(m_player, &QMediaPlayer::positionChanged, this,
            [this] { emit positionChanged(); });
    connect(m_player, &QMediaPlayer::durationChanged, this,
            [this] { emit playbackChanged(); publishMpris(); });
    connect(m_player, &QMediaPlayer::seekableChanged, this,
            [this] { emit playbackChanged(); publishMpris(); });
    connect(m_player, &QMediaPlayer::metaDataChanged, this, [this] {
        // Player-reported tags, when present, beat the library row.
        const QMediaMetaData md = m_player->metaData();
        m_metaTitle = md.value(QMediaMetaData::Title).toString();
        m_metaAlbum = md.value(QMediaMetaData::AlbumTitle).toString();
        QStringList artists =
            md.value(QMediaMetaData::ContributingArtist).toStringList();
        if (artists.isEmpty()) {
            QString author = md.value(QMediaMetaData::Author).toString();
            if (!author.isEmpty()) artists << author;
        }
        m_metaArtist = artists.join(QStringLiteral(", "));
        emit playbackChanged();
        publishMpris();
    });
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this,
            [this](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::EndOfMedia && !m_advancing) {
            m_advancing = true;
            advance(false);
            m_advancing = false;
        } else if (status == QMediaPlayer::InvalidMedia
                   && m_playbackError.isEmpty()) {
            setPlaybackError(QStringLiteral(
                "Music could not decode that file. Right-click it to "
                "open it in your default player."));
        }
        emit playbackChanged();
        publishMpris();
    });
    connect(m_player, &QMediaPlayer::errorOccurred, this,
            [this](QMediaPlayer::Error error, const QString& errorString) {
        if (error == QMediaPlayer::NoError) return;
        setPlaybackError(errorString.isEmpty()
            ? QStringLiteral("Playback failed. Right-click the track "
                             "to open it in your default player.")
            : errorString);
    });
    // Publish MPRIS last: adaptors read backend state, and a missing
    // session bus simply leaves mprisAvailable false.
    m_mpris = new MprisPublisher(this);
    for (const QVariant& v : loadList(QStringLiteral("favourites.json"))) {
        QString p = v.toMap().value(QStringLiteral("path")).toString();
        if (!p.isEmpty() && !m_favourites.contains(p)) m_favourites << p;
    }
    m_playlists = loadList(QStringLiteral("playlists.json"));
    m_captionsPreferred =
        GlassA11y::readBool(GlassA11y::preferCaptionsKey(), false);
    watchCaptionsPref();
    rescan();
}
QString MusicBackend::musicDir() const {
    return QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
}
TrackTags::Tags MusicBackend::tagsFor(const QString& path, qint64 size,
                                      qint64 modifiedMs) {
    const auto cached = m_tagCache.constFind(path);
    if (cached != m_tagCache.constEnd() && cached->size == size
            && cached->modifiedMs == modifiedMs)
        return cached->tags;
    TrackTags::Tags tags = TrackTags::fromEmbedded(path);
    m_tagCache.insert(path, CachedTags{size, modifiedMs, tags});
    return tags;
}
void MusicBackend::rescan() {
    m_tracks.clear();
    QSet<QString> scanned;
    QStringList exts{QStringLiteral("*.mp3"), QStringLiteral("*.flac"),
        QStringLiteral("*.ogg"), QStringLiteral("*.oga"), QStringLiteral("*.opus"),
        QStringLiteral("*.spx"), QStringLiteral("*.m4a"),
        QStringLiteral("*.wav"), QStringLiteral("*.aac")};
    QDirIterator it(musicDir(), exts, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext() && m_tracks.size() < 5000) {
        QString path = it.next(); QFileInfo fi(path);
        scanned.insert(path);
        // Filename/folder fallback facts, used per field only where
        // the embedded tags (below) carry nothing: "Artist - Title"
        // filename convention; anything else stays a plain title
        // with an honest Unknown Artist, album = containing folder.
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
        // Embedded tags (seek-based, src/tracktags.*, cached by
        // path+size+mtime): title/artist/album override the filename/
        // folder fallback field by field, genre/composer group the
        // Genres/Composers views; untagged tracks honestly carry no
        // genre/composer and keep the fallback identity.
        const TrackTags::Tags tags = tagsFor(
            path, fi.size(), fi.lastModified().toMSecsSinceEpoch());
        const TrackTags::Display display =
            TrackTags::resolveDisplay(tags, title, artist, album);
        m_tracks << QVariantMap{
            {QStringLiteral("title"), display.title},
            {QStringLiteral("artist"), display.artist},
            {QStringLiteral("albumArtist"), display.albumArtist},
            {QStringLiteral("album"), display.album},
            {QStringLiteral("genre"),
             tags.genres.join(QStringLiteral(", "))},
            {QStringLiteral("genres"), tags.genres},
            {QStringLiteral("composer"),
             tags.composers.join(QStringLiteral(", "))},
            {QStringLiteral("composers"), tags.composers},
            {QStringLiteral("path"), path},
            {QStringLiteral("folder"), fi.absolutePath()},
            {QStringLiteral("format"), fi.suffix().toUpper()},
            {QStringLiteral("sizeMB"), QString::number(fi.size() / 1048576.0, 'f', 1)},
            {QStringLiteral("sizeBytes"), fi.size()},
            {QStringLiteral("modified"), fi.lastModified().toString(QStringLiteral("yyyy-MM-dd"))},
            {QStringLiteral("modifiedEpoch"), fi.lastModified().toSecsSinceEpoch()},
            {QStringLiteral("favourite"), m_favourites.contains(path)}};
    }
    // Drop cache entries for files no longer scanned (deleted,
    // moved, or past the cap) so the cache tracks the library.
    for (auto cached = m_tagCache.begin();
         cached != m_tagCache.end();) {
        if (scanned.contains(cached.key())) ++cached;
        else cached = m_tagCache.erase(cached);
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
QString MusicBackend::albumGroupKey(const QString& album,
                                    const QString& albumArtist) const {
    return AlbumGroup::key(album, albumArtist);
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
                .contains(q, Qt::CaseInsensitive)
            && !m.value(QStringLiteral("albumArtist")).toString()
                .contains(q, Qt::CaseInsensitive)
            && !m.value(QStringLiteral("genre")).toString()
                .contains(q, Qt::CaseInsensitive)
            && !m.value(QStringLiteral("composer")).toString()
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


// ---- transport (QtMultimedia) ---------------------------------------
// QMediaPlayer + QAudioOutput, owned here so UI, end-of-track advance
// and MPRIS share one state. Queue (Up Next) plays before the context
// list; shuffle picks from whichever list is active and never repeats
// the current track; repeat-one restarts the current track on both
// manual Next and end-of-track (the pre-QtMultimedia UI semantics).

QString MusicBackend::playbackState() const {
    if (!m_player) return QStringLiteral("stopped");
    switch (m_player->playbackState()) {
    case QMediaPlayer::PlayingState: return QStringLiteral("playing");
    case QMediaPlayer::PausedState: return QStringLiteral("paused");
    case QMediaPlayer::StoppedState: break;
    }
    return QStringLiteral("stopped");
}
bool MusicBackend::playing() const {
    return m_player
        && m_player->playbackState() == QMediaPlayer::PlayingState;
}
qint64 MusicBackend::positionMs() const {
    return m_player ? m_player->position() : 0;
}
qint64 MusicBackend::durationMs() const {
    return m_player ? m_player->duration() : 0;
}
bool MusicBackend::seekable() const {
    return m_player && m_player->isSeekable() && m_player->duration() > 0;
}
bool MusicBackend::mprisAvailable() const {
    return m_mpris && m_mpris->available();
}
double MusicBackend::playbackRate() const { return m_rate; }
void MusicBackend::setPlaybackRate(double rate) {
    const double snapped = PlaybackRate::snap(rate);
    if (snapped == m_rate && m_player
            && m_player->playbackRate() == snapped)
        return;
    m_rate = snapped;
    if (m_player) m_player->setPlaybackRate(m_rate);
    QSettings().setValue(QStringLiteral("music/rate"), m_rate);
    emit playbackChanged();
    publishMpris();
}
QVariantMap MusicBackend::trackFacts(const QString& path) const {
    for (const QVariant& v : m_tracks) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("path")).toString() == path) return m;
    }
    // Played via MPRIS OpenUri from outside the library: the filename
    // is the only honest fact available.
    return QVariantMap{{QStringLiteral("title"),
                        QFileInfo(path).completeBaseName()},
                       {QStringLiteral("artist"), QString()},
                       {QStringLiteral("album"), QString()}};
}
void MusicBackend::setPlaybackError(const QString& error) {
    m_playbackError = error;
    emit playbackChanged();
    publishMpris();
}
void MusicBackend::publishMpris() {
    if (m_mpris) m_mpris->publishPlayerChanged();
}
void MusicBackend::playTrack(const QString& path,
                             const QStringList& contextPaths) {
    if (path.isEmpty()) return;
    if (!contextPaths.isEmpty()) m_context = contextPaths;
    // Playing a queued track consumes its queue entry.
    int qi = m_queue.indexOf(path);
    if (qi >= 0) { m_queue.removeAt(qi); emit queueChanged(); }
    startPlayback(path, false);
}
void MusicBackend::startPlayback(const QString& path, bool fromHistory) {
    if (!QFileInfo::exists(path)) {
        setPlaybackError(QStringLiteral("That file no longer exists: %1")
                             .arg(QFileInfo(path).fileName()));
        return;
    }
    if (QMediaDevices::audioOutputs().isEmpty()) {
        // No output device: say so instead of faking a playing state.
        // The track still becomes current so the UI can offer the
        // default-player fallback for exactly this track.
        if (m_currentPath != path) {
            m_currentPath = path;
            loadLyrics(path);
            emit currentPathChanged();
        }
        setPlaybackError(QStringLiteral(
            "No audio output device is available, so Music cannot play "
            "in-app. Right-click the track to open it in your default "
            "player."));
        return;
    }
    if (!fromHistory && !m_currentPath.isEmpty()
            && m_currentPath != path) {
        m_history << m_currentPath;
        if (m_history.size() > 100)
            m_history = m_history.mid(m_history.size() - 100);
    }
    m_playbackError.clear();
    m_metaTitle.clear(); m_metaArtist.clear(); m_metaAlbum.clear();
    if (m_currentPath != path) {
        m_currentPath = path;
        loadLyrics(path);
        emit currentPathChanged();
    }
    // Follow the current default output (headphones plugged in since
    // launch should win over the device captured at startup).
    m_audio->setDevice(QMediaDevices::defaultAudioOutput());
    const QUrl url = QUrl::fromLocalFile(path);
    if (m_player->source() == url
            && m_player->mediaStatus() == QMediaPlayer::EndOfMedia)
        m_player->setPosition(0); // repeat-one / replay after finishing
    else
        m_player->setSource(url);
    m_player->setPlaybackRate(m_rate);
    m_player->play();
    emit playbackChanged();
    publishMpris();
}
void MusicBackend::togglePlayPause() {
    if (!m_player) return;
    if (playing()) { m_player->pause(); return; }
    if (!m_currentPath.isEmpty()
            && m_player->mediaStatus() != QMediaPlayer::NoMedia
            && m_player->mediaStatus() != QMediaPlayer::InvalidMedia
            && m_player->playbackState() == QMediaPlayer::PausedState) {
        m_player->play();
        return;
    }
    if (!m_currentPath.isEmpty()) { startPlayback(m_currentPath, true); return; }
    if (!m_queue.isEmpty()) {
        QString nextPath = m_queue.takeFirst();
        emit queueChanged();
        startPlayback(nextPath, false);
    }
}
void MusicBackend::pause() {
    if (m_player) m_player->pause();
}
void MusicBackend::stop() {
    if (m_player) m_player->stop();
}
void MusicBackend::advance(bool manual) {
    if (m_repeatOne && !m_currentPath.isEmpty()) {
        startPlayback(m_currentPath, true);
        return;
    }
    if (!m_queue.isEmpty()) {
        int pick = 0;
        if (m_shuffle && m_queue.size() > 1) {
            // Shuffle within Up Next, avoiding an immediate repeat.
            do { pick = int(QRandomGenerator::global()->bounded(
                     quint32(m_queue.size()))); }
            while (m_queue[pick] == m_currentPath);
        }
        QString nextPath = m_queue.takeAt(pick);
        emit queueChanged();
        startPlayback(nextPath, false);
        return;
    }
    if (m_context.isEmpty()) {
        if (!manual) stop(); // nothing queued, nothing to advance to
        return;
    }
    int at = m_context.indexOf(m_currentPath);
    int pick;
    if (m_shuffle && m_context.size() > 1) {
        do { pick = int(QRandomGenerator::global()->bounded(
                 quint32(m_context.size()))); }
        while (m_context[pick] == m_currentPath);
    } else if (at < 0) {
        pick = 0;
    } else if (!manual && at + 1 >= m_context.size()) {
        // End of the context on natural finish: stop, keep the last
        // track current. Manual Next wraps (the old UI behaviour).
        stop();
        return;
    } else {
        pick = (at + 1) % m_context.size();
    }
    startPlayback(m_context[pick], false);
}
void MusicBackend::next() { advance(true); }
void MusicBackend::previous() {
    // Standard transport: >3 s in, Previous restarts the track.
    if (seekable() && positionMs() > 3000) { seek(0); return; }
    if (!m_history.isEmpty()) {
        QString prev = m_history.takeLast();
        startPlayback(prev, true);
        return;
    }
    if (m_context.isEmpty()) { seek(0); return; }
    int at = m_context.indexOf(m_currentPath);
    int pick = at <= 0 ? m_context.size() - 1 : at - 1;
    startPlayback(m_context[pick], true);
}
void MusicBackend::seek(qint64 positionMs) {
    if (!seekable()) return;
    qint64 target = qBound(qint64(0), positionMs, durationMs());
    m_player->setPosition(target);
    emit positionChanged();
    if (m_mpris) m_mpris->publishSeeked(target);
}
void MusicBackend::setVolume(double volume) {
    double v = qBound(0.0, volume, 1.0);
    if (qFuzzyCompare(v, m_volume)) return;
    m_volume = v;
    if (m_audio) m_audio->setVolume(float(v));
    QSettings().setValue(QStringLiteral("music/volume"), v);
    emit volumeChanged();
    publishMpris();
}
void MusicBackend::setMuted(bool muted) {
    if (muted == m_muted) return;
    m_muted = muted;
    if (m_audio) m_audio->setMuted(muted);
    QSettings().setValue(QStringLiteral("music/muted"), muted);
    emit volumeChanged();
    publishMpris();
}
void MusicBackend::setShuffle(bool shuffle) {
    if (shuffle == m_shuffle) return;
    m_shuffle = shuffle;
    emit playbackChanged();
    publishMpris();
}
void MusicBackend::setRepeatOne(bool repeatOne) {
    if (repeatOne == m_repeatOne) return;
    m_repeatOne = repeatOne;
    emit playbackChanged();
    publishMpris();
}
void MusicBackend::enqueue(const QString& path) {
    if (path.isEmpty()) return;
    m_queue << path;
    emit queueChanged();
    publishMpris();
}
void MusicBackend::removeFromQueue(int index) {
    if (index < 0 || index >= m_queue.size()) return;
    m_queue.removeAt(index);
    emit queueChanged();
    publishMpris();
}
void MusicBackend::clearQueue() {
    if (m_queue.isEmpty()) return;
    m_queue.clear();
    emit queueChanged();
    publishMpris();
}

// ---- lyrics -----------------------------------------------------------
// Sidecar .lrc / embedded ID3-FLAC-Ogg-Opus-MP4-WAV tags via
// src/lyrics.* (Qt has no lyrics metadata key). Loaded on track change and re-read when
// the lyrics panel opens; a track with none stays honestly empty.
void MusicBackend::loadLyrics(const QString& path) {
    QString source, sourceName;
    const Lyrics::Document doc =
        Lyrics::loadForTrack(path, &source, &sourceName);
    m_lyricsLines.clear();
    m_lyricsTimes.clear();
    for (const Lyrics::Line& line : doc.lines) {
        m_lyricsLines << QVariantMap{
            {QStringLiteral("timeMs"), line.timeMs},
            {QStringLiteral("text"), line.text}};
        m_lyricsTimes.append(line.timeMs);
    }
    m_lyricsSynced = doc.synced;
    m_lyricsSource = source;
    m_lyricsSourceName = sourceName;
    emit lyricsChanged();
}
void MusicBackend::reloadLyrics() {
    if (!m_currentPath.isEmpty()) loadLyrics(m_currentPath);
}
// Settings > Accessibility > Captions > Prefer closed captions:
// the shared a11y pref, watched live (same pattern as Photos'
// Live Text pref) so a Settings toggle reaches the playing track.
void MusicBackend::refreshCaptionsPreferred() {
    const bool on =
        GlassA11y::readBool(GlassA11y::preferCaptionsKey(), false);
    if (on == m_captionsPreferred) return;
    m_captionsPreferred = on;
    emit captionsPreferredChanged();
}
void MusicBackend::watchCaptionsPref() {
    if (!m_prefWatcher) {
        m_prefWatcher = new QFileSystemWatcher(this);
        connect(m_prefWatcher, &QFileSystemWatcher::fileChanged, this,
                [this](const QString&) {
                    watchCaptionsPref(); // atomic writes drop watches
                    refreshCaptionsPreferred();
                });
        connect(m_prefWatcher,
                &QFileSystemWatcher::directoryChanged, this,
                [this](const QString&) {
                    watchCaptionsPref();
                    refreshCaptionsPreferred();
                });
    }
    const QString dir = QStandardPaths::writableLocation(
                            QStandardPaths::ConfigLocation)
                        + QStringLiteral("/GlassOS");
    const QStringList paths{
        dir + QStringLiteral("/glass-ui.conf"),
        dir + QStringLiteral("/glass-settings.conf"), dir};
    for (const QString& p : paths)
        if (QFileInfo::exists(p) && !m_prefWatcher->files().contains(p)
                && !m_prefWatcher->directories().contains(p))
            m_prefWatcher->addPath(p);
}
int MusicBackend::lyricsIndexAt(qint64 positionMs) const {
    if (!m_lyricsSynced || m_lyricsTimes.isEmpty()) return -1;
    int lo = 0, hi = m_lyricsTimes.size();
    while (lo < hi) { // first line starting after positionMs
        const int mid = lo + (hi - lo) / 2;
        if (m_lyricsTimes[mid] <= positionMs) lo = mid + 1;
        else hi = mid;
    }
    return lo - 1;
}
