#include "backend.h"
#include "glasswallpaper.h"
#include "albumgroup.h"
#include "playbackrate.h"
#include "playlisttracks.h"
#include "radiostations.h"
#include "glassa11y.h"
#include "libraryscan.h"
#include "lyrics.h"
#include "mpris.h"
#include "batchtags.h"
#include "tageditor.h"
#include "tracktags.h"
#include <QAudioDevice>
#include <QAudioOutput>
#include <QMediaDevices>
#include <QMediaMetaData>
#include <QMediaPlayer>
#include <QPointer>
#include <QSet>
#include <QRandomGenerator>
#include <QThread>
#include <QSettings>
#include <QProcess>
#include <QProcessEnvironment>
#include <QDirIterator>
#include <QFileSystemWatcher>
#include <QTimer>
#include <QFileInfo>
#include <QUrl>
#include <QDebug>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QSaveFile>
#include "../../../common/glassprivatestore.h"
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
namespace {
// Security batch950: Settings Privacy > Media & Music master
// switch. Media & Music has no portal table, so Settings
// enforces OFF against nothing (saved choice only); native
// Music never read the switch, so opening it still scanned
// ~/Music, loaded favourites/playlists, and local playback,
// tag edits and playlist writes still ran. Mirror Settings'
// privacyMasterOn() exactly: shared store first, legacy
// Settings-local copy second, default on. Curated radio is
// not the user's media library and stays available.
bool mediaMusicMasterOn() {
    const QString key = QStringLiteral(
        "customize/privacy-cap-allow-apps-to-request-app-media-music");
    const QVariant v = GlassWallpaper::sharedGet(key, QVariant());
    if (v.isValid()) return v.toBool();
    QSettings s(QStringLiteral("GlassOS"),
                QStringLiteral("glass-settings"));
    return s.value(QStringLiteral("glass-settings-team1/")
                       + key.mid(10),
                   true)
        .toBool();
}
const QString kMediaMusicOffNote = QStringLiteral(
    "Media & Music is off in Settings, so Music can't access "
    "your library. Turn it on in Settings, under Privacy, "
    "then try again. Nothing was scanned or changed.");
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
// Security batch1190: favourites.json/playlists.json are
// private (favourited track paths; playlist names + every
// track path in them) and user-editable/corruptible. The load
// was a bare QFile ReadOnly + readAll() in the constructor: a
// planted FIFO (or symlink to one/device) hung Music on open
// forever and an oversize store streamed whole into memory.
// Judge the opened fd itself (symlink-swap-proof): regular
// file only, bounded read (32 MiB is far above the capped
// 1000 playlists x 10000 paths / favourites a real library
// produces); anything else reads as no rows, never a hang,
// and the next save's atomic rename replaces the entry.
// Mirrors Weather batch1175 / Photos batch1180 / Notes 1185.
bool readBoundedStore(const QString& path, QByteArray* out) {
    constexpr qint64 kMaxStoreBytes = 32 * 1024 * 1024;
    const int fd = ::open(path.toUtf8().constData(),
                          O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)
            || st.st_size > kMaxStoreBytes) {
        ::close(fd);
        return false;
    }
    QByteArray data;
    bool ok = true;
    while (ok) {
        char buf[16384];
        const ssize_t n = ::read(fd, buf, sizeof buf);
        if (n > 0) {
            data.append(buf, int(n));
            if (data.size() > kMaxStoreBytes) ok = false;
        } else if (n == 0) {
            break;
        } else if (errno != EINTR) {
            ok = false;
        }
    }
    ::close(fd);
    if (!ok) return false;
    *out = data;
    return true;
}
QVariantList loadList(const QString& name) {
    QByteArray raw;
    if (!readBoundedStore(dataFile(name), &raw)) return {};
    QJsonParseError e; auto doc = QJsonDocument::fromJson(raw, &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) return {};
    return doc.array().toVariantList();
}
QVariantList loadPlaylists() {
    // playlists.json is user-editable/corruptible: never trust its
    // shape. Keep only {name: non-empty unique, paths: [strings]},
    // deduped and capped, so a bad file cannot crash or wedge QML.
    QVariantList out; QSet<QString> names;
    for (const QVariant& v : loadList(QStringLiteral("playlists.json"))) {
        if (!v.canConvert<QVariantMap>()) continue;
        QVariantMap pl = v.toMap();
        QString name = pl.value(QStringLiteral("name")).toString().trimmed();
        if (name.isEmpty() || names.contains(name.toLower())) continue;
        QVariant pathsVar = pl.value(QStringLiteral("paths"));
        if (!pathsVar.canConvert<QStringList>()
                && pathsVar.typeId() != QMetaType::QVariantList) continue;
        QStringList paths; QSet<QString> seen;
        for (const QString& p : pathsVar.toStringList()) {
            if (p.isEmpty() || seen.contains(p)) continue;
            seen.insert(p); paths << p;
            if (paths.size() >= 10000) break;
        }
        names.insert(name.toLower());
        out << QVariantMap{{QStringLiteral("name"), name},
                           {QStringLiteral("paths"), paths}};
        if (out.size() >= 1000) break;
    }
    return out;
}
bool saveList(const QString& name, const QVariantList& list) {
    // Security batch1190: a bare QSaveFile landed these private
    // stores default-umask 0644 (readable by other local
    // accounts wherever home is traversable), a pre-existing
    // loose store stayed loose, and commit wrote through a
    // planted symlink at the store path, overwriting its
    // target outside the app data dir. Drop a planted symlink
    // first so the save lands as a regular file here (the
    // rename also replaces a FIFO entry instead of blocking
    // on it), write checked (write + flush, so a short write
    // never commits a truncated temp over the previous store),
    // and set 0600 on the open temp so the renamed store is
    // owner-only from birth. Atomic: a crash mid-write must
    // not truncate favourites/playlists.
    const QString path = dataFile(name);
    if (!GlassPrivateStore::prepareSave(path)) return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    QByteArray bytes = QJsonDocument(QJsonArray::fromVariantList(list)).toJson();
    if (f.write(bytes) != bytes.size() || !f.flush()) {
        f.cancelWriting();
        return false;
    }
    f.setPermissions(QFileDevice::ReadOwner
                     | QFileDevice::WriteOwner);
    if (!f.commit()) return false;
    QFile::setPermissions(path, QFileDevice::ReadOwner
                                    | QFileDevice::WriteOwner);
    return true;
}
// Handler opens (security batch66): QDesktopServices openUrl
// handed the track/folder to the user's chosen handler with the full
// inherited env, so LD_PRELOAD/BASH_ENV and a shadow-first PATH
// rode into that handler (often first-party glass-files/
// glass-browser). Trusted xdg-open (xdg-utils is a declared
// dependency) resolves the same mimeapps handler and spawns it
// scrubbed (batch58/65 route); absent/unstartable is the honest
// false, never an env-inheriting fallback. Temp fake only under
// explicit GLASS_MUSIC_TEST_HARNESS=1; a home shadow never is.
bool openUrlTrustedHandler(const QUrl& url) {
    QString exe;
    if (qEnvironmentVariable("GLASS_MUSIC_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found = QStandardPaths::findExecutable(
            QStringLiteral("xdg-open"));
        if (!found.isEmpty()) {
            const QString canon =
                QFileInfo(found).canonicalFilePath();
            if (canon.startsWith(QStringLiteral("/tmp/"))
                || canon.startsWith(QStringLiteral("/var/tmp/"))
                || canon.startsWith(QStringLiteral("/dev/shm/")))
                exe = canon;
        }
    }
    if (exe.isEmpty())
        for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                              "/usr/sbin", "/usr/bin", "/sbin",
                              "/bin"}) {
            const QString cand = QLatin1String(d)
                + QStringLiteral("/xdg-open");
            if (QFileInfo(cand).isExecutable()) { exe = cand; break; }
        }
    if (exe.isEmpty()) return false;
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    for (const char* key : {"BASH_ENV", "ENV", "SHELLOPTS",
                            "BASHOPTS", "IFS", "CDPATH",
                            "PYTHONPATH", "PYTHONHOME",
                            "PYTHONSTARTUP", "PERL5LIB",
                            "PERL5OPT", "RUBYLIB", "RUBYOPT",
                            "NODE_OPTIONS", "GIT_SSH",
                            "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                            "SSH_ASKPASS",
                            "QT_PLUGIN_PATH", "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "GLIBC_TUNABLES",
                            "OPENSSL_CONF", "OPENSSL_MODULES",
                            "OPENSSL_ENGINES", "GIO_EXTRA_MODULES",
                            "GTK_MODULES", "GTK_PATH",
                            "GST_PLUGIN_PATH", "GST_PLUGIN_SYSTEM_PATH",
                            "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                            "GCONV_PATH", "LOCPATH",
                            "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
                            "VK_LAYER_PATH",
                            "GLIBC_TUNABLES", "FONTCONFIG_FILE",
                            "FONTCONFIG_PATH", "SSL_CERT_FILE",
                            "SSL_CERT_DIR"})
        env.remove(QLatin1String(key));
    env.insert(QStringLiteral("PATH"), QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
        "/sbin:/bin"));
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments({url.toString(QUrl::FullyEncoded)});
    proc.setProcessEnvironment(env);
    return proc.startDetached();
}
} // namespace

bool MusicBackend::ensurePlayer() {
    if (m_player) return true;
    // No-audio guard: constructing QMediaPlayer/QAudioOutput with
    // no output device segfaults on some QtMultimedia backends;
    // create lazily on first play when a device exists.
    if (QMediaDevices::audioOutputs().isEmpty()) return false;
    m_audio = new QAudioOutput(this);
    m_player = new QMediaPlayer(this);
    m_player->setAudioOutput(m_audio);
    m_audio->setVolume(float(m_volume));
    m_audio->setMuted(m_muted);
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
        // batch756 consumer contract: tags and the ICY
        // StreamTitle are file/remote-controlled text kept
        // verbatim, literal '<'/'>' included, so QML must
        // render every such string Text.PlainText -- AutoText
        // would parse markup in a title and fetch an <img>
        // URL on display. Same for library rows, playlist/
        // station names, lyrics and error/report text.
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
        if (isRadio() && m_metaTitle != m_radioTitle) {
            // The stream's own now-playing title (ICY StreamTitle
            // arrives as Title); empty stays empty, never invented.
            m_radioTitle = m_metaTitle;
            emit radioChanged();
            qInfo().noquote() << QStringLiteral(
                "glass-music radio: title station=%1 title=%2")
                .arg(m_radioId, m_radioTitle);
        }
        emit playbackChanged();
        publishMpris();
    });
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this,
            [this](QMediaPlayer::MediaStatus status) {
        if (isRadio()
                && (status == QMediaPlayer::BufferedMedia
                    || status == QMediaPlayer::LoadedMedia)) {
            // The stream really is flowing: only now may the UI
            // say Live. Buffered can precede the Playing state.
            if (m_radioTimer) m_radioTimer->stop();
            m_consecutiveFailures = 0;
            m_failedPaths.clear();
            m_playbackError.clear();
            setRadioState(QStringLiteral("playing"));
        } else if (isRadio() && status == QMediaPlayer::EndOfMedia) {
            // A live stream ending is a dropped connection, not a
            // track finishing: fall back or report unavailable.
            failRadio(QStringLiteral("The station stream ended."));
        } else if (status == QMediaPlayer::EndOfMedia && !m_advancing) {
            m_advancing = true;
            advance(false);
            m_advancing = false;
        } else if (status == QMediaPlayer::InvalidMedia) {
            handlePlaybackFailure(QStringLiteral(
                "Music could not decode that file. Right-click it to "
                "open it in your default player."));
        } else if (status == QMediaPlayer::LoadedMedia
                   || status == QMediaPlayer::BufferedMedia) {
            m_consecutiveFailures = 0;
            m_failedPaths.clear();
        }
        emit playbackChanged();
        publishMpris();
    });
    connect(m_player, &QMediaPlayer::errorOccurred, this,
            [this](QMediaPlayer::Error error, const QString& errorString) {
        if (error == QMediaPlayer::NoError) return;
        handlePlaybackFailure(errorString.isEmpty()
            ? QStringLiteral("Playback failed. Right-click the track "
                             "to open it in your default player.")
            : errorString);
    });
    return true;
}
bool MusicBackend::masterOn() const { return mediaMusicMasterOn(); }
bool MusicBackend::refuseIfMasterOff() {
    if (mediaMusicMasterOn()) return false;
    m_error = kMediaMusicOffNote;
    emit changed();
    return true;
}
void MusicBackend::ensureStoresLoaded() {
    // Started (or ran) with the master OFF: favourites/playlists
    // were never loaded, so a later write must load them first
    // or it would persist the empty state over the real stores.
    if (m_storesLoaded || !mediaMusicMasterOn()) return;
    m_storesLoaded = true; // before load: no re-entry
    for (const QVariant& v : loadList(QStringLiteral("favourites.json"))) {
        QString p = v.toMap().value(QStringLiteral("path")).toString();
        if (!p.isEmpty() && !m_favourites.contains(p)) m_favourites << p;
    }
    m_playlists = loadPlaylists();
    if (m_error == kMediaMusicOffNote) m_error.clear();
    emit changed();
}
MusicBackend::MusicBackend(QObject* parent) : QObject(parent) {
    QSettings settings;
    m_volume = qBound(0.0, settings.value(QStringLiteral("music/volume"),
                                          0.8).toDouble(), 1.0);
    m_muted = settings.value(QStringLiteral("music/muted"), false).toBool();
    m_rate = PlaybackRate::snap(
        settings.value(QStringLiteral("music/rate"), 1.0).toDouble());
    // Publish MPRIS last: adaptors read backend state, and a missing
    // session bus simply leaves mprisAvailable false.
    m_mpris = new MprisPublisher(this);
    if (mediaMusicMasterOn()) {
        m_storesLoaded = true;
        for (const QVariant& v : loadList(QStringLiteral("favourites.json"))) {
            QString p = v.toMap().value(QStringLiteral("path")).toString();
            if (!p.isEmpty() && !m_favourites.contains(p)) m_favourites << p;
        }
        m_playlists = loadPlaylists();
    } else {
        m_error = kMediaMusicOffNote;
    }
    m_captionsPreferred =
        GlassA11y::readBool(GlassA11y::preferCaptionsKey(), false);
    watchCaptionsPref();
    // Watch the Music tree for arrivals/departures/renames and
    // the scanned track files for in-place retags, rescanning
    // (debounced) when either changes; the first scan below also
    // refreshes the watch sets when it lands.
    m_watchClock.start();
    m_libraryWatcher = new QFileSystemWatcher(this);
    connect(m_libraryWatcher, &QFileSystemWatcher::directoryChanged,
            this, [this](const QString&) { noteLibraryChange(); });
    connect(m_libraryWatcher, &QFileSystemWatcher::fileChanged,
            this, [this](const QString& path) {
        // An atomic-replace save (most tag editors) drops the
        // file watch; re-add it so the next retag is seen too.
        // A deleted file simply fails to re-add and the rescan
        // below drops its row and its watch.
        if (!m_libraryWatcher->files().contains(path)
                && QFileInfo::exists(path))
            m_libraryWatcher->addPath(path);
        noteLibraryChange();
    });
    m_watchTimer = new QTimer(this);
    m_watchTimer->setSingleShot(true);
    connect(m_watchTimer, &QTimer::timeout, this,
            [this] { runWatchRescan(); });
    m_radioTimer = new QTimer(this);
    m_radioTimer->setSingleShot(true);
    m_radioTimer->setInterval(20000);
    connect(m_radioTimer, &QTimer::timeout, this, [this] {
        // Still connecting after 20 s: this URL is not answering.
        if (isRadio() && m_radioState == QStringLiteral("connecting"))
            failRadio(QStringLiteral("The station did not answer."));
    });
    if (mediaMusicMasterOn()) {
        refreshLibraryWatch();
        rescan();
    }
}
QString MusicBackend::musicDir() const {
    return QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
}
MusicBackend::~MusicBackend() {
    // Ask the scan worker to stop at the next file. It only ever
    // touches its own copies plus a QPointer to this backend, so
    // there is nothing to join: progress/completion deliveries
    // check the pointer and drop themselves once we are gone.
    if (m_scanCancel) m_scanCancel->store(true);
}
void MusicBackend::rescan() {
    if (refuseIfMasterOff()) {
        m_tracks.clear();
        m_scanPending = false;
        if (m_scanCancel) m_scanCancel->store(true);
        refreshLibraryWatch();
        emit scanChanged();
        return;
    }
    ensureStoresLoaded();
    if (m_scanning) {
        // Newest request wins: stop the running scan and restart
        // once it has wound down (finishScan honours the flag).
        m_scanPending = true;
        if (m_scanCancel) m_scanCancel->store(true);
        return;
    }
    startScan();
}
void MusicBackend::cancelScan() {
    if (!m_scanning) return;
    m_scanPending = false;
    if (m_scanCancel) m_scanCancel->store(true);
}
void MusicBackend::startScan() {
    if (!mediaMusicMasterOn()) return;
    const quint64 generation = ++m_scanGeneration;
    auto cancel = std::make_shared<std::atomic<bool>>(false);
    m_scanCancel = cancel;
    m_scanning = true;
    m_scanCount = 0;
    emit scanChanged();
    // Snapshots: the worker reads only its own copies, so hearts,
    // playlists and playback stay live on the UI thread while it
    // walks. The tag cache travels by value both ways.
    const QString dir = musicDir();
    const QStringList favourites = m_favourites;
    const LibraryScan::TagCache cache = m_tagCache;
    QPointer<MusicBackend> self(this);
    QThread* worker = QThread::create(
        [self, generation, cancel, dir, favourites, cache] {
        LibraryScan::Result result = LibraryScan::scan(
            dir, favourites, cache, LibraryScan::kTrackCap,
            cancel.get(),
            [self, generation](int scanned) {
                if (!self) return;
                QMetaObject::invokeMethod(
                    self,
                    [self, generation, scanned] {
                        if (!self
                                || generation != self->m_scanGeneration
                                || !self->m_scanning)
                            return;
                        self->m_scanCount = scanned;
                        emit self->scanChanged();
                    },
                    Qt::QueuedConnection);
            });
        if (!self) return;
        QMetaObject::invokeMethod(
            self,
            [self, generation, result = std::move(result)]() mutable {
                if (!self) return;
                self->finishScan(generation, std::move(result));
            },
            Qt::QueuedConnection);
    });
    connect(worker, &QThread::finished, worker,
            &QObject::deleteLater);
    worker->start();
}
void MusicBackend::finishScan(quint64 generation,
                              LibraryScan::Result result) {
    if (generation != m_scanGeneration) return; // superseded worker
    if (!mediaMusicMasterOn()) {
        // Master turned OFF mid-scan: drop the result, show nothing.
        m_scanning = false;
        m_scanCancel.reset();
        m_scanPending = false;
        m_rescanAfterScan = false;
        m_tracks.clear();
        m_error = kMediaMusicOffNote;
        emit changed();
        emit scanChanged();
        refreshLibraryWatch();
        return;
    }
    m_scanning = false;
    m_scanCancel.reset();
    // The cache is adopted either way: a completed scan returns it
    // pruned to the scanned set, a cancelled one returns the input
    // plus what was read before the cancel, unpruned.
    m_tagCache = std::move(result.cache);
    if (!result.cancelled) {
        // Hearts toggled while the scan ran win over the snapshot
        // the worker started from.
        const QSet<QString> favourites(m_favourites.begin(),
                                       m_favourites.end());
        for (QVariant& v : result.tracks) {
            QVariantMap row = v.toMap();
            row[QStringLiteral("favourite")] = favourites.contains(
                row.value(QStringLiteral("path")).toString());
            v = row;
        }
        m_tracks = std::move(result.tracks);
        m_scanCount = result.scanned;
        m_libraryLoaded = true;
        m_libraryTruncated = result.truncated;
        if (result.truncated) m_error = result.error;
        else if (m_error == LibraryScan::capError()) m_error.clear();
        emit changed();
    }
    // Cancelled: m_tracks is untouched -- the previous library (or
    // the honest not-scanned-yet state) stays on screen.
    emit scanChanged();
    // New subfolders from the scan join the watch set.
    refreshLibraryWatch();
    if (m_scanPending) {
        m_scanPending = false;
        m_rescanAfterScan = false; // the restart covers the change
        startScan();
    } else if (m_rescanAfterScan) {
        m_rescanAfterScan = false;
        // A change landed mid-scan: rescan once, now that the
        // library on screen is current. After a user cancel the
        // pending change is dropped instead of fighting the cancel;
        // the next change (or Rescan) picks it up.
        if (!result.cancelled) startScan();
    }
}
void MusicBackend::refreshLibraryWatch() {
    if (!m_libraryWatcher) return;
    if (!mediaMusicMasterOn()) {
        if (!m_libraryWatcher->directories().isEmpty())
            m_libraryWatcher->removePaths(m_libraryWatcher->directories());
        if (!m_libraryWatcher->files().isEmpty())
            m_libraryWatcher->removePaths(m_libraryWatcher->files());
        if (m_watchingLibrary || m_watchTruncated) {
            m_watchingLibrary = false;
            m_watchTruncated = false;
            emit scanChanged();
        }
        return;
    }
    const QString root = musicDir();
    QStringList subdirs;
    const bool rootExists = QDir(root).exists();
    if (rootExists) {
        QDirIterator it(root, QDir::Dirs | QDir::NoDotAndDotDot,
                        QDirIterator::Subdirectories);
        // Bounded walk (batch443): only kMaxWatchedDirs dirs can
        // be watched, so materialising every subdir of a huge
        // tree on the GUI thread only hung the refresh. Past
        // kMaxScannedSubdirs the set is already truncated.
        while (it.hasNext()
               && subdirs.size()
                      < LibraryWatch::kMaxScannedSubdirs)
            subdirs << it.next();
    }
    // A missing Music folder watches its parent, so creating the
    // folder is itself the change that starts watching + scanning.
    const LibraryWatch::WatchSet set = rootExists
        ? LibraryWatch::watchSet(root, subdirs)
        : LibraryWatch::watchSet(QFileInfo(root).absolutePath(), {});
    const QStringList watched = m_libraryWatcher->directories();
    const QSet<QString> want(set.dirs.begin(), set.dirs.end());
    const QSet<QString> have(watched.begin(), watched.end());
    QStringList remove, add;
    for (const QString& dir : watched)
        if (!want.contains(dir)) remove << dir;
    for (const QString& dir : set.dirs)
        if (!have.contains(dir)) add << dir;
    if (!remove.isEmpty()) m_libraryWatcher->removePaths(remove);
    if (!add.isEmpty()) m_libraryWatcher->addPaths(add);
    // Per-file watches on the scanned tracks catch retagging in
    // place (invisible to directory watches). No rows yet (first
    // scan still running) or no Music folder: watch no files.
    // The tag cache is keyed by size+mtime, so the rescan this
    // schedules re-reads only the file that actually changed.
    QStringList trackPaths;
    if (rootExists) {
        for (const QVariant& v : m_tracks)
            trackPaths << v.toMap()
                              .value(QStringLiteral("path")).toString();
    }
    const LibraryWatch::FileWatchSet fileSet =
        LibraryWatch::fileWatchSet(trackPaths);
    const QStringList watchedFiles = m_libraryWatcher->files();
    const QSet<QString> wantFiles(fileSet.files.begin(),
                                  fileSet.files.end());
    const QSet<QString> haveFiles(watchedFiles.begin(),
                                  watchedFiles.end());
    QStringList removeFiles, addFiles;
    for (const QString& file : watchedFiles)
        if (!wantFiles.contains(file)) removeFiles << file;
    for (const QString& file : fileSet.files)
        if (!haveFiles.contains(file)) addFiles << file;
    if (!removeFiles.isEmpty())
        m_libraryWatcher->removePaths(removeFiles);
    if (!addFiles.isEmpty()) m_libraryWatcher->addPaths(addFiles);
    const bool watching = rootExists
        && m_libraryWatcher->directories().contains(root);
    const bool truncated = set.truncated || fileSet.truncated;
    if (watching != m_watchingLibrary
            || truncated != m_watchTruncated) {
        m_watchingLibrary = watching;
        m_watchTruncated = truncated;
        emit scanChanged();
    }
}
void MusicBackend::noteLibraryChange() {
    // A directory or a watched track file changed (or the Music
    // folder itself just appeared): coalesce into one rescan.
    if (!m_watchingLibrary) {
        refreshLibraryWatch();
        // Still no Music folder: the change was something else in
        // the parent directory; do not rescan an absent library.
        if (!m_watchingLibrary) return;
    }
    const qint64 now = m_watchClock.elapsed();
    m_watchDebounce.noteChange(now);
    const qint64 delay = m_watchDebounce.delayMs(now);
    if (delay >= 0) m_watchTimer->start(int(qMax<qint64>(delay, 1)));
}
void MusicBackend::runWatchRescan() {
    const qint64 now = m_watchClock.elapsed();
    if (!m_watchDebounce.due(now)) { // more changes pushed it out
        const qint64 delay = m_watchDebounce.delayMs(now);
        if (delay > 0) m_watchTimer->start(int(delay));
        return;
    }
    m_watchDebounce.reset();
    refreshLibraryWatch();
    if (m_scanning) {
        // Never cancel a running scan for a filesystem change;
        // finishScan rescans once it lands.
        m_rescanAfterScan = true;
        return;
    }
    startScan();
}
QString MusicBackend::albumGroupKey(const QString& album,
                                    const QString& albumArtist) const {
    return AlbumGroup::key(album, albumArtist);
}
// Backend batch1173 (musicfold1173): batch889 made search
// word-by-word but each token still compared
// contains(CaseInsensitive) only, so a keyboard query never
// found an accented artist/title/album ("beyonce" missed
// Beyoncé, "cafe" missed Café, "bjork" missed Björk), a
// composed query missed a decomposed tag (and vice versa),
// and ASCII "don't" never found a curly-apostrophe album.
// Fold both sides the way Books (batch894) / Contacts
// (batch863) search does: apostrophe/dash variants to ASCII,
// case-fold, decompose (NFD), drop combining marks after
// Latin letters only (a Hindi vowel sign is part of the
// word, never stripped), and expand the Latin letters that
// have no decomposition. Token AND semantics, the searched
// fields and favourites filtering are unchanged.
static QString musicSearchKey(const QString& in) {
    QString folded = in.trimmed();
    for (QChar& c : folded) {
        switch (c.unicode()) {
        case 0x2018: case 0x2019: case 0x02bc: case 0x2032:
        case 0x0060: case 0x00b4:
            c = QLatin1Char('\''); break;
        case 0x2010: case 0x2011: case 0x2012: case 0x2013:
        case 0x2014: case 0x2212:
            c = QLatin1Char('-'); break;
        default: break;
        }
    }
    const QString decomposed =
        folded.toCaseFolded().normalized(QString::NormalizationForm_D);
    QString out;
    out.reserve(decomposed.size());
    ushort lastBase = 0;
    for (const QChar c : decomposed) {
        const QChar::Category cat = c.category();
        if (cat == QChar::Mark_NonSpacing
            || cat == QChar::Mark_SpacingCombining
            || cat == QChar::Mark_Enclosing) {
            const bool latinBase =
                (lastBase >= 0x41 && lastBase <= 0x5a)
                || (lastBase >= 0x61 && lastBase <= 0x7a)
                || (lastBase >= 0xc0 && lastBase <= 0x24f)
                || (lastBase >= 0x1e00 && lastBase <= 0x1eff)
                || (lastBase >= 0xff21 && lastBase <= 0xff5a);
            if (latinBase) continue;
            out += c;
            continue;
        }
        lastBase = c.unicode();
        switch (c.unicode()) {
        case 0x00e6: out += QStringLiteral("ae"); break; // æ
        case 0x0153: out += QStringLiteral("oe"); break; // œ
        case 0x00df: out += QStringLiteral("ss"); break; // ß
        case 0x00f8: out += QLatin1Char('o'); break;     // ø
        case 0x0111: out += QLatin1Char('d'); break;     // đ
        case 0x0142: out += QLatin1Char('l'); break;     // ł
        case 0x00fe: out += QStringLiteral("th"); break; // þ
        case 0x00f0: out += QLatin1Char('d'); break;     // ð
        case 0x0131: out += QLatin1Char('i'); break;     // ı
        default: out += c; break;
        }
    }
    return out;
}
QVariantList MusicBackend::search(const QString& query, bool favouritesOnly) const {
    if (!mediaMusicMasterOn()) return {};
    // Batch889: match word by word, not the whole query as one
    // substring of a single field -- "beatles abbey" (artist +
    // album) and "come beatles" (title + artist) found nothing
    // though one track carries every word. Each whitespace token
    // must appear (case-insensitive substring, as before) in at
    // least one searchable field; a token matched nowhere still
    // excludes the track, so this is AND across words, never OR,
    // and single-word / exact-phrase searches behave as before.
    QStringList tokens;
    for (const QString& token : query.simplified().split(
             QLatin1Char(' '), Qt::SkipEmptyParts)) {
        const QString key = musicSearchKey(token);
        // A token of only combining marks folds to nothing:
        // it matches no track, never every track
        // (contains("") is always true).
        if (key.isEmpty()) return {};
        tokens << key;
    }
    static const char* const kFields[] = {
        "title", "artist", "album", "albumArtist", "genre",
        "composer"};
    QVariantList out;
    for (const QVariant& v : m_tracks) { QVariantMap m = v.toMap();
        if (favouritesOnly && !m.value(QStringLiteral("favourite")).toBool()) continue;
        bool match = true;
        for (const QString& token : tokens) {
            bool found = false;
            for (const char* field : kFields)
                if (musicSearchKey(
                        m.value(QLatin1String(field)).toString())
                        .contains(token)) {
                    found = true;
                    break;
                }
            if (!found) { match = false; break; }
        }
        if (match) out << v; }
    return out;
}
void MusicBackend::toggleFavourite(const QString& path) {
    if (refuseIfMasterOff()) return;
    ensureStoresLoaded();
    if (m_favourites.contains(path)) m_favourites.removeAll(path);
    else m_favourites << path;
    QVariantList rows; for (const QString& p : m_favourites)
        rows << QVariantMap{{QStringLiteral("path"), p}};
    m_error = saveList(QStringLiteral("favourites.json"), rows)
        ? (m_libraryTruncated ? LibraryScan::capError() : QString())
        : QStringLiteral("Could not save favourites.");
    // No rescan for a heart: flip the flag on the rows already on
    // screen. If a scan is running, finishScan re-applies the live
    // favourites list over its snapshot, so this toggle survives
    // the publish too.
    for (QVariant& v : m_tracks) {
        QVariantMap row = v.toMap();
        if (row.value(QStringLiteral("path")).toString() == path) {
            row[QStringLiteral("favourite")] =
                m_favourites.contains(path);
            v = row;
        }
    }
    emit changed();
}
bool MusicBackend::openExternally(const QString& path) {
    if (refuseIfMasterOff()) return false;
    return openUrlTrustedHandler(QUrl::fromLocalFile(path));
}

bool MusicBackend::revealInFolder(const QString& path) {
    if (refuseIfMasterOff()) return false;
    return openUrlTrustedHandler(
        QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
}

QVariantMap MusicBackend::tagEditInfo(const QString& path) const {
    if (!mediaMusicMasterOn())
        return {{QStringLiteral("supported"), false},
                {QStringLiteral("reason"), kMediaMusicOffNote}};
    const TagEditor::Info info = TagEditor::inspect(path);
    return {
        {QStringLiteral("supported"), info.supported},
        {QStringLiteral("format"), info.format},
        {QStringLiteral("reason"), info.reason},
        {QStringLiteral("title"), info.fields.title},
        {QStringLiteral("artist"),
         TagEditor::joinValues(info.fields.artists)},
        {QStringLiteral("albumArtist"),
         TagEditor::joinValues(info.fields.albumArtists)},
        {QStringLiteral("album"), info.fields.album},
        {QStringLiteral("genre"),
         TagEditor::joinValues(info.fields.genres)},
        {QStringLiteral("composer"),
         TagEditor::joinValues(info.fields.composers)},
        {QStringLiteral("date"), info.fields.date},
        {QStringLiteral("track"), info.fields.track},
        {QStringLiteral("size"), info.size},
        {QStringLiteral("mtimeMs"), info.mtimeMs},
        {QStringLiteral("playing"), path == m_currentPath
                                        && !m_currentPath.isEmpty()},
    };
}

QVariantMap MusicBackend::batchTagInfo(
        const QStringList& paths) const {
    if (!mediaMusicMasterOn())
        return {{QStringLiteral("total"), 0},
                {QStringLiteral("supported"), 0},
                {QStringLiteral("unsupported"), 0},
                {QStringLiteral("protectedCount"), 0}};
    const QStringList protectedPaths =
        m_currentPath.isEmpty() ? QStringList()
                                : QStringList{m_currentPath};
    const BatchTags::Common c =
        BatchTags::common(paths, protectedPaths);
    return {
        {QStringLiteral("total"), c.total},
        {QStringLiteral("supported"), c.supported},
        {QStringLiteral("unsupported"), c.unsupported},
        {QStringLiteral("protectedCount"), c.protectedCount},
        {QStringLiteral("title"), c.fields.title},
        {QStringLiteral("artist"),
         TagEditor::joinValues(c.fields.artists)},
        {QStringLiteral("albumArtist"),
         TagEditor::joinValues(c.fields.albumArtists)},
        {QStringLiteral("album"), c.fields.album},
        {QStringLiteral("genre"),
         TagEditor::joinValues(c.fields.genres)},
        {QStringLiteral("composer"),
         TagEditor::joinValues(c.fields.composers)},
        {QStringLiteral("date"), c.fields.date},
        {QStringLiteral("track"), c.fields.track},
        {QStringLiteral("mixedTitle"), c.mixedTitle},
        {QStringLiteral("mixedArtist"), c.mixedArtists},
        {QStringLiteral("mixedAlbumArtist"),
         c.mixedAlbumArtists},
        {QStringLiteral("mixedAlbum"), c.mixedAlbum},
        {QStringLiteral("mixedGenre"), c.mixedGenres},
        {QStringLiteral("mixedComposer"), c.mixedComposers},
        {QStringLiteral("mixedDate"), c.mixedDate},
        {QStringLiteral("mixedTrack"), c.mixedTrack},
    };
}
QVariantMap MusicBackend::saveBatchTags(
        const QStringList& paths, const QVariantMap& patchMap) {
    if (refuseIfMasterOff())
        return {{QStringLiteral("summary"), kMediaMusicOffNote},
                {QStringLiteral("updated"), 0},
                {QStringLiteral("unchanged"), 0},
                {QStringLiteral("refused"), 0},
                {QStringLiteral("skipped"), 0},
                {QStringLiteral("entries"), QVariantList()}};
    BatchTags::Patch patch;
    // A key present in the map is a field to apply ("" clears
    // it); an absent key keeps each file's own value.
    if (patchMap.contains(QStringLiteral("title"))) {
        patch.setTitle = true;
        patch.values.title =
            patchMap.value(QStringLiteral("title")).toString();
    }
    if (patchMap.contains(QStringLiteral("artist"))) {
        patch.setArtists = true;
        patch.values.artists = TagEditor::splitValues(
            patchMap.value(QStringLiteral("artist")).toString());
    }
    if (patchMap.contains(QStringLiteral("albumArtist"))) {
        patch.setAlbumArtists = true;
        patch.values.albumArtists = TagEditor::splitValues(
            patchMap.value(QStringLiteral("albumArtist"))
                .toString());
    }
    if (patchMap.contains(QStringLiteral("album"))) {
        patch.setAlbum = true;
        patch.values.album =
            patchMap.value(QStringLiteral("album")).toString();
    }
    if (patchMap.contains(QStringLiteral("genre"))) {
        patch.setGenres = true;
        patch.values.genres = TagEditor::splitValues(
            patchMap.value(QStringLiteral("genre")).toString());
    }
    if (patchMap.contains(QStringLiteral("composer"))) {
        patch.setComposers = true;
        patch.values.composers = TagEditor::splitValues(
            patchMap.value(QStringLiteral("composer")).toString());
    }
    if (patchMap.contains(QStringLiteral("date"))) {
        patch.setDate = true;
        patch.values.date =
            patchMap.value(QStringLiteral("date")).toString();
    }
    if (patchMap.contains(QStringLiteral("track"))) {
        patch.setTrack = true;
        patch.values.track =
            patchMap.value(QStringLiteral("track")).toString();
    }
    const QStringList protectedPaths =
        m_currentPath.isEmpty() ? QStringList()
                                : QStringList{m_currentPath};
    const BatchTags::Report report =
        BatchTags::apply(paths, patch, protectedPaths);
    QVariantList entries;
    for (const BatchTags::Entry& e : report.entries) {
        entries << QVariantMap{
            {QStringLiteral("path"), e.path},
            {QStringLiteral("name"), QFileInfo(e.path).fileName()},
            {QStringLiteral("status"), e.status},
            {QStringLiteral("reason"), e.reason},
            {QStringLiteral("format"), e.format},
        };
    }
    if (report.updated > 0)
        rescan(); // rows/Albums/Artists pick the new tags up
    return {
        {QStringLiteral("summary"),
         BatchTags::summaryText(report)},
        {QStringLiteral("updated"), report.updated},
        {QStringLiteral("unchanged"), report.unchanged},
        {QStringLiteral("refused"), report.refused},
        {QStringLiteral("skipped"), report.skipped},
        {QStringLiteral("entries"), entries},
    };
}
QString MusicBackend::saveTags(const QString& path,
                               const QString& title,
                               const QString& artist,
                               const QString& albumArtist,
                               const QString& album,
                               const QString& genre,
                               const QString& composer,
                               const QString& date,
                               const QString& track,
                               qint64 size, qint64 mtimeMs) {
    if (!mediaMusicMasterOn()) return kMediaMusicOffNote;
    if (!m_currentPath.isEmpty() && path == m_currentPath)
        return QStringLiteral(
            "That track is loaded in the player. Stop playback, "
            "then edit its tags.");
    TagEditor::Fields fields;
    fields.title = title;
    fields.artists = TagEditor::splitValues(artist);
    fields.albumArtists = TagEditor::splitValues(albumArtist);
    fields.album = album;
    fields.genres = TagEditor::splitValues(genre);
    fields.composers = TagEditor::splitValues(composer);
    fields.date = date;
    fields.track = track;
    const TagEditor::Result result =
        TagEditor::write(path, fields, size, mtimeMs);
    if (!result.ok) return result.error;
    // The row (and Albums/Artists/Genres/Composers) must show
    // the tags just written: rescan. The file watcher will also
    // notice the atomic replace and debounce a second rescan;
    // the tag cache makes it cheap, and rescan() during a scan
    // restarts it, so a stale publish cannot win.
    rescan();
    return QString();
}
bool MusicBackend::savePlaylists() {
    if (!mediaMusicMasterOn()) { m_error = kMediaMusicOffNote; return false; }
    ensureStoresLoaded();
    bool ok = saveList(QStringLiteral("playlists.json"), m_playlists);
    m_error = ok ? QString() : QStringLiteral("Could not save playlists.");
    return ok;
}
bool MusicBackend::createPlaylist(const QString& name) {
    if (refuseIfMasterOff()) return false;
    ensureStoresLoaded();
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
    if (refuseIfMasterOff()) return false;
    ensureStoresLoaded();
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
    if (refuseIfMasterOff()) return false;
    ensureStoresLoaded();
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
    if (refuseIfMasterOff()) return false;
    ensureStoresLoaded();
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
    if (refuseIfMasterOff()) return false;
    ensureStoresLoaded();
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
    if (!mediaMusicMasterOn()) return {};
    // Linear path->rows index (playlisttracks.h); the old
    // paths x tracks nested scan froze the GUI thread opening
    // a large playlist in a capped 5,000-track library.
    return PlaylistTracks::resolve(m_playlists, m_tracks, name);
}


// ---- transport (QtMultimedia) ---------------------------------------
// QMediaPlayer + QAudioOutput, owned here so UI, end-of-track advance
// and MPRIS share one state. Queue (Up Next) plays before the context
// list; shuffle picks from whichever list is active and never repeats
// the current track; repeat-one restarts on natural end only —
// manual Next always advances (macOS transport grammar).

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
    return !isRadio() && m_player && m_player->isSeekable()
        && m_player->duration() > 0;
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
    if (RadioStations::isRadioPath(path)) {
        const auto* st = RadioStations::find(
            RadioStations::idFromPath(path));
        return QVariantMap{
            {QStringLiteral("title"),
             m_radioTitle.isEmpty() ? st->name : m_radioTitle},
            {QStringLiteral("artist"), st->name},
            {QStringLiteral("album"), QStringLiteral("Radio")}};
    }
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
    if (!mediaMusicMasterOn()) {
        setPlaybackError(kMediaMusicOffNote);
        return;
    }
    if (!contextPaths.isEmpty()) m_context = contextPaths;
    // Playing a queued track consumes its queue entry.
    int qi = m_queue.indexOf(path);
    if (qi >= 0) { m_queue.removeAt(qi); emit queueChanged(); }
    startPlayback(path, false);
}
void MusicBackend::noteHistory(const QString& path) {
    if (path.isEmpty() || RadioStations::isRadioPath(path)) return;
    m_history << path;
    if (m_history.size() > 100)
        m_history = m_history.mid(m_history.size() - 100);
}
void MusicBackend::startPlayback(const QString& path, bool fromHistory) {
    // History follows the currentPath change below, not playback
    // success: a missing file or a missing audio device still makes
    // the new track current, so Previous must still reach the local
    // track before it. A station being replaced is not history
    // (noteHistory drops "radio:<id>"); the local track played
    // before the station was recorded when the station started.
    if (!fromHistory && m_currentPath != path)
        noteHistory(m_currentPath);
    clearRadio(); // a local track replaces any station
    if (!QFileInfo::exists(path)) {
        if (m_player) m_player->stop(); // never old audio, new identity
        if (m_currentPath != path) {
            m_currentPath = path; loadLyrics(path);
            emit currentPathChanged();
        }
        handlePlaybackFailure(QStringLiteral(
            "That file no longer exists: %1")
            .arg(QFileInfo(path).fileName()));
        return;
    }
    if (QMediaDevices::audioOutputs().isEmpty()) {
        // No output device: say so instead of faking a playing state.
        // The track still becomes current so the UI can offer the
        // default-player fallback for exactly this track.
        if (m_player) m_player->stop();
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
    m_playbackError.clear();
    m_metaTitle.clear(); m_metaArtist.clear(); m_metaAlbum.clear();
    if (m_currentPath != path) {
        m_currentPath = path;
        loadLyrics(path);
        emit currentPathChanged();
    }
    if (!ensurePlayer()) return;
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
void MusicBackend::handlePlaybackFailure(const QString& error) {
    if (isRadio()) { failRadio(error); return; }
    if (m_handlingFailure) return;
    m_handlingFailure = true;
    if (m_player) m_player->stop();
    setPlaybackError(error);
    if (!m_currentPath.isEmpty()) m_failedPaths.insert(m_currentPath);
    ++m_consecutiveFailures;
    // Skip-on-error, bounded: only to a track not already failed in
    // this run, at most 20 consecutive skips, deferred out of the
    // player's signal so setSource is not re-entered mid-error.
    bool hasCandidate = false;
    for (const QString& p : m_queue)
        if (!m_failedPaths.contains(p)) hasCandidate = true;
    for (const QString& p : m_context)
        if (!m_failedPaths.contains(p)) hasCandidate = true;
    m_handlingFailure = false;
    if (hasCandidate && m_consecutiveFailures <= 20) {
        QTimer::singleShot(0, this, [this] {
            // Drop failed queue entries, then advance manually
            // (repeat-one must not trap us on the broken track).
            m_queue.removeIf([this](const QString& p) {
                return m_failedPaths.contains(p); });
            emit queueChanged();
            advance(true);
        });
    }
}
void MusicBackend::togglePlayPause() {
    if (isRadio()) {
        // Live radio has no pause-buffer: Play reconnects to the
        // live edge, Pause stops the stream (station stays current).
        if (playing() || m_radioState == QStringLiteral("connecting"))
            stopRadio();
        else
            playRadio(m_radioId);
        return;
    }
    if (!m_player) {
        if (!m_currentPath.isEmpty()) startPlayback(m_currentPath, true);
        return;
    }
    if (playing()) { m_player->pause(); return; }
    if (!m_currentPath.isEmpty()
            && m_player->mediaStatus() != QMediaPlayer::NoMedia
            && m_player->mediaStatus() != QMediaPlayer::InvalidMedia
            && m_player->playbackState() == QMediaPlayer::PausedState
            && !QMediaDevices::audioOutputs().isEmpty()) {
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
    if (isRadio()) { stopRadio(); return; }
    if (m_player) m_player->pause();
}
void MusicBackend::stop() {
    clearRadio();
    if (m_player) { m_player->stop(); m_player->setSource(QUrl()); }
    m_currentPath.clear();
    m_metaTitle.clear(); m_metaArtist.clear(); m_metaAlbum.clear();
    m_playbackError.clear();
    m_consecutiveFailures = 0; m_failedPaths.clear();
    loadLyrics(QString());
    emit currentPathChanged();
    emit playbackChanged();
    publishMpris();
}
void MusicBackend::finishPlayback() {
    // Natural end with nothing next: halt audio but keep the track
    // current (title/artwork/lyrics stay, Play restarts it) instead
    // of stop() wiping the now-playing identity to "Not Playing".
    if (m_player) m_player->stop();
    emit positionChanged();
    emit playbackChanged();
    publishMpris();
}
void MusicBackend::advance(bool manual) {
    if (isRadio()) return; // no next station; UI disables it too
    if (m_repeatOne && !manual && !m_currentPath.isEmpty()
            && !m_failedPaths.contains(m_currentPath)) {
        startPlayback(m_currentPath, true);
        return;
    }
    if (!m_queue.isEmpty()) {
        int pick = 0;
        if (m_shuffle && m_queue.size() > 1) {
            // Bounded shuffle: duplicates of the current track in
            // the queue must not spin forever (freeze bug).
            QList<int> cand;
            for (int i = 0; i < m_queue.size(); i++)
                if (m_queue[i] != m_currentPath
                        && !m_failedPaths.contains(m_queue[i]))
                    cand << i;
            if (!cand.isEmpty())
                pick = cand[int(QRandomGenerator::global()->bounded(
                    quint32(cand.size())))];
        }
        QString nextPath = m_queue.takeAt(pick);
        emit queueChanged();
        startPlayback(nextPath, false);
        return;
    }
    if (m_context.isEmpty()) {
        if (!manual) finishPlayback(); // nothing queued, nothing to advance to
        return;
    }
    int at = m_context.indexOf(m_currentPath);
    int pick;
    if (m_shuffle && m_context.size() > 1) {
        QList<int> cand;
        for (int i = 0; i < m_context.size(); i++)
            if (m_context[i] != m_currentPath
                    && !m_failedPaths.contains(m_context[i]))
                cand << i;
        pick = cand.isEmpty() ? qMax(at, 0)
            : cand[int(QRandomGenerator::global()->bounded(
                  quint32(cand.size())))];
    } else if (at < 0) {
        pick = 0;
    } else if (!manual && at + 1 >= m_context.size()) {
        // End of the context on natural finish: stop, keep the last
        // track current. Manual Next wraps (the old UI behaviour).
        finishPlayback();
        return;
    } else {
        pick = (at + 1) % m_context.size();
    }
    startPlayback(m_context[pick], false);
}
void MusicBackend::next() { advance(true); }
void MusicBackend::previous() {
    if (isRadio()) return;
    // Standard transport: >3 s in, Previous restarts the track.
    if (seekable() && positionMs() > 3000) { seek(0); return; }
    // History holds local paths only (noteHistory); drop any radio
    // identity defensively instead of reopening it as a file.
    while (!m_history.isEmpty()
            && RadioStations::isRadioPath(m_history.last()))
        m_history.removeLast();
    if (!m_history.isEmpty()) {
        QString prev = m_history.takeLast();
        startPlayback(prev, true);
        return;
    }
    if (m_context.isEmpty()) { seek(0); return; }
    int at = m_context.indexOf(m_currentPath);
    if (at < 0) { seek(0); return; } // not in context: restart, never jump
    int pick = at == 0 ? m_context.size() - 1 : at - 1;
    startPlayback(m_context[pick], true);
}
void MusicBackend::seek(qint64 positionMs) {
    if (isRadio() || !seekable()) return; // live edge, not seekable
    qint64 target = qBound(qint64(0), positionMs, durationMs());
    // Scrubbing to the very end while playing finishes the track
    // (advance/repeat like natural end); setPosition(duration)
    // alone can park some backends in EndOfMedia without advancing.
    if (target >= durationMs() && playing()) {
        advance(false);
        return;
    }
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
    if (refuseIfMasterOff()) return;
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

// ---- live radio -------------------------------------------------------
// Curated public streams (src/radiostations.h) on the same player as
// the library, so volume/mute/MPRIS/now-playing stay one transport.
// Connecting is stated until the player reports buffered media;
// every fallback URL is tried before "unavailable" is shown, with
// the reason in playbackError. State changes log one line each
// (glass-music radio: ...) so a VM guest log proves stream state.
QVariantList MusicBackend::radioStations() const {
    QVariantList out;
    for (const auto& st : RadioStations::catalog())
        out << QVariantMap{{QStringLiteral("id"), st.id},
                           {QStringLiteral("name"), st.name},
                           {QStringLiteral("genre"), st.genre},
                           {QStringLiteral("description"), st.description}};
    return out;
}
bool MusicBackend::isRadio() const { return !m_radioId.isEmpty(); }
QString MusicBackend::radioStationName() const {
    const auto* st = RadioStations::find(m_radioId);
    return st ? st->name : QString();
}
void MusicBackend::setRadioState(const QString& state) {
    if (m_radioState == state) { emit radioChanged(); return; }
    m_radioState = state;
    qInfo().noquote() << QStringLiteral(
        "glass-music radio: state=%1 station=%2 url=%3")
        .arg(state, m_radioId).arg(m_radioUrlIndex);
    emit radioChanged();
    emit playbackChanged();
    publishMpris();
}
void MusicBackend::clearRadio() {
    if (m_radioTimer) m_radioTimer->stop();
    if (m_radioId.isEmpty() && m_radioState == QStringLiteral("idle"))
        return;
    m_radioId.clear();
    m_radioTitle.clear();
    m_radioUrlIndex = 0;
    m_radioState = QStringLiteral("idle");
    emit radioChanged();
}
void MusicBackend::playRadio(const QString& stationId) {
    const auto* st = RadioStations::find(stationId);
    if (!st) return;
    m_radioId = stationId;
    m_radioUrlIndex = 0;
    m_radioFailing = false;
    m_radioTitle.clear();
    m_queue.clear(); emit queueChanged();
    m_context.clear();
    m_playbackError.clear();
    m_metaTitle.clear(); m_metaArtist.clear(); m_metaAlbum.clear();
    const QString path = RadioStations::pathFor(stationId);
    // Keep the local track the station replaces reachable: after
    // station -> local track, Previous returns to it, not to the
    // station (Previous is disabled while radio is current).
    if (m_currentPath != path)
        noteHistory(m_currentPath);
    if (m_currentPath != path) {
        m_currentPath = path;
        loadLyrics(QString());
        emit currentPathChanged();
    }
    if (QMediaDevices::audioOutputs().isEmpty()) {
        if (m_player) m_player->stop();
        setPlaybackError(QStringLiteral(
            "No audio output device is available, so Music cannot "
            "play radio in-app."));
        setRadioState(QStringLiteral("unavailable"));
        return;
    }
    startRadioUrl();
}
void MusicBackend::startRadioUrl() {
    const auto* st = RadioStations::find(m_radioId);
    if (!st || m_radioUrlIndex >= st->urls.size()) {
        failRadio(QStringLiteral("No stream URL left to try."));
        return;
    }
    if (!ensurePlayer()) {
        setPlaybackError(QStringLiteral(
            "No audio output device is available, so Music cannot "
            "play radio in-app."));
        setRadioState(QStringLiteral("unavailable"));
        return;
    }
    m_radioFailing = false;
    m_audio->setDevice(QMediaDevices::defaultAudioOutput());
    m_player->setPlaybackRate(1.0); // live edge is always 1x
    setRadioState(QStringLiteral("connecting"));
    m_player->setSource(QUrl(st->urls[m_radioUrlIndex]));
    m_player->play();
    if (m_radioTimer) m_radioTimer->start();
    emit playbackChanged();
    publishMpris();
}
void MusicBackend::failRadio(const QString& error) {
    if (!isRadio() || m_radioFailing) return;
    m_radioFailing = true;
    if (m_radioTimer) m_radioTimer->stop();
    const auto* st = RadioStations::find(m_radioId);
    const int next = st ? RadioStations::nextUrlIndex(*st, m_radioUrlIndex)
                        : -1;
    qInfo().noquote() << QStringLiteral(
        "glass-music radio: failed station=%1 url=%2 next=%3 error=%4")
        .arg(m_radioId).arg(m_radioUrlIndex).arg(next).arg(error);
    if (next >= 0) {
        m_radioUrlIndex = next;
        // Deferred: never setSource re-entrantly from a player signal.
        QTimer::singleShot(0, this, [this] {
            if (isRadio()) startRadioUrl();
        });
        return;
    }
    if (m_player) m_player->stop();
    setPlaybackError(QStringLiteral(
        "%1 is unavailable right now. Check your connection, then "
        "tap the station to try again.").arg(radioStationName()));
    setRadioState(QStringLiteral("unavailable"));
}
void MusicBackend::stopRadio() {
    if (!isRadio()) return;
    if (m_radioTimer) m_radioTimer->stop();
    if (m_player) { m_player->stop(); m_player->setSource(QUrl()); }
    m_playbackError.clear();
    setRadioState(QStringLiteral("stopped"));
    emit positionChanged();
}
void MusicBackend::toggleRadio(const QString& stationId) {
    if (m_radioId == stationId
            && (m_radioState == QStringLiteral("playing")
                || m_radioState == QStringLiteral("connecting")))
        stopRadio();
    else
        playRadio(stationId);
}

// ---- lyrics -----------------------------------------------------------
// Sidecar .lrc / embedded ID3-FLAC-Ogg-Opus-MP4-WAV tags via
// src/lyrics.* (Qt has no lyrics metadata key). Loaded on track change and re-read when
// the lyrics panel opens; a track with none stays honestly empty.
void MusicBackend::loadLyrics(const QString& path) {
    if (!mediaMusicMasterOn()
            && !RadioStations::isRadioPath(path)) {
        m_lyricsLines.clear();
        m_lyricsTimes.clear();
        m_lyricsSynced = false;
        m_lyricsSource.clear();
        m_lyricsSourceName.clear();
        emit lyricsChanged();
        return;
    }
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
