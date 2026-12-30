#include "backend.h"
#include "glasswallpaper.h"
#include "autolibrary.h"
#include "audiodescription.h"
#include "duplicates.h"
#include "exif.h"
#include "glassa11y.h"
#include "livetext.h"
#include "livetexttimeout.h"
#include "people.h"
#include "places.h"
#include "selection.h"
#include <QClipboard>
#include <QDebug>
#include <QFileSystemWatcher>
#include <QGuiApplication>
#include <QLocale>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSettings>
#include <QTemporaryFile>
#include <QThread>
#include <QTimer>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTransform>
#include <QDesktopServices>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrlQuery>
#include <QUrl>
#include <QDateTime>
#include <QSaveFile>
#include "../../../common/glassprivatestore.h"
#include <QSet>
#include <QUuid>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
// tesseract (Live Text) and spd-say/espeak (audio descriptions)
// are never PATH-resolved (security batch46): a ~/.local/bin
// shadow first on PATH could fake recognised text, read every
// photo handed to OCR, or speak arbitrary text as the user's
// accessibility voice. Trusted system dirs only, re-resolved at
// each use; a temp-dir fake is accepted ONLY under explicit
// GLASS_PHOTOS_TEST_HARNESS=1 (harnesses cannot write /usr/bin);
// a home shadow never is. Absent from trusted dirs = honest
// unavailable, never a fake success.
bool exeIsHarnessFake(const QString& exe) {
    return exe.startsWith(QStringLiteral("/tmp/"))
        || exe.startsWith(QStringLiteral("/var/tmp/"))
        || exe.startsWith(QStringLiteral("/dev/shm/"));
}
QString trustedPhotosTool(const QStringList& names) {
    if (qEnvironmentVariable("GLASS_PHOTOS_TEST_HARNESS")
        == QStringLiteral("1")) {
        for (const QString& name : names) {
            const QString found =
                QStandardPaths::findExecutable(name);
            if (!found.isEmpty()) {
                const QString canon =
                    QFileInfo(found).canonicalFilePath();
                if (exeIsHarnessFake(canon)) return canon;
            }
        }
    }
    for (const QString& name : names)
        for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                              "/usr/sbin", "/usr/bin", "/sbin",
                              "/bin"}) {
            const QString cand = QLatin1String(d)
                + QLatin1Char('/') + name;
            if (QFileInfo(cand).isExecutable()) return cand;
        }
    return QString();
}
QProcessEnvironment scrubbedEnvironment() {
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
                            "SSL_CERT_DIR",
                            // batch112: spd-say speech-server
                            // steering (batch100 shell/Settings/
                            // Store twin) -- a planted address
                            // steered spoken text to a fake
                            // speech server; unset = session
                            // speech-dispatcher defaults.
                            "SPEECHD_ADDRESS", "SPEECHD_HOST",
                            "SPEECHD_PORT"})
        env.remove(QLatin1String(key));
    env.insert(QStringLiteral("PATH"), QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
        "/sbin:/bin"));
    return env;
}
// Security batch930: Settings Privacy > Photos master switch.
// Photos has no portal table, so Settings enforces OFF against
// nothing (saved choice only); native Photos never read the
// switch, so opening it still recursively scanned Pictures +
// Desktop + Downloads and import still copied into ~/Pictures.
// Mirror Settings' privacyMasterOn() exactly: shared store
// first, legacy Settings-local copy second, default on.
bool photosMasterOn() {
    const QString key = QStringLiteral("customize/privacy-cap-allow-apps-to-request-app-photos");
    const QVariant v = GlassWallpaper::sharedGet(key, QVariant());
    if (v.isValid()) return v.toBool();
    QSettings s(QStringLiteral("GlassOS"),
                QStringLiteral("glass-settings"));
    return s.value(QStringLiteral("glass-settings-team1/")
                       + key.mid(10),
                   true)
        .toBool();
}
const QString kPhotosOffNote = QStringLiteral(
    "Photos is off in Settings, so Photos can't scan your "
    "library. Turn it on in Settings, under Privacy, then "
    "try again. Nothing was scanned or imported.");
} // namespace

PhotosBackend::PhotosBackend(QObject* parent) : QObject(parent) {
    loadFavourites();
    loadPeople();
    loadTombstones();
    loadUserLocations();
    {
        QSettings settings(QStringLiteral("glassos"),
                           QStringLiteral("glass-photos"));
        m_mapEnabled = settings.value(
            QStringLiteral("mapEnabled"), true).toBool();
    }
    rebuildPeople(); // names visible before first refresh counts
    m_liveTextEnabled = readLiveTextEnabled();
    m_audioDescriptions =
        GlassA11y::readBool(GlassA11y::audioDescriptionsKey(), false);
    m_liveTextTimeout = new QTimer(this);
    m_liveTextTimeout->setSingleShot(true);
    connect(m_liveTextTimeout, &QTimer::timeout, this, [this] {
        // The generation captured when the stage started is the
        // current one: superseding/cancelling stops this timer.
        const int generation = m_liveTextGeneration;
        const QString stage = m_liveTextStage;
        if (m_liveTextProc) m_liveTextProc->kill();
        liveTextFail(generation,
                     QStringLiteral("%1 timed out — recognition was "
                                    "stopped. Try again, or use a "
                                    "smaller photo.")
                         .arg(stage));
    });
    watchLiveTextPref();
}
// Security batch1180: the four config stores (favourites,
// people -- named people/pets + tagged paths, deleted-photos,
// photo-locations -- precise lat/lon + labels) are private.
// Batch451 bounded the deleted/locations loads, but
// loadFavourites/loadPeople were still bare QFile ReadOnly +
// readAll() in the constructor: a planted FIFO (or symlink to
// one/device) hung Photos on open forever and an oversize
// store streamed whole into memory. Judge the opened fd
// itself (symlink-swap-proof): regular file only, bounded
// read (8 MiB is far above any real store); anything else
// reads as absent/unreadable, never a hang. Mirrors Weather
// batch1175 / Podcasts batch381.
constexpr qint64 kMaxPhotosStoreBytes = 8 * 1024 * 1024;
static bool readBoundedStoreFile(const QString& path,
                                 QByteArray* out) {
    const int fd = ::open(path.toUtf8().constData(),
                          O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st {};
    bool ok = ::fstat(fd, &st) == 0 && S_ISREG(st.st_mode)
              && st.st_size <= kMaxPhotosStoreBytes;
    QByteArray data;
    while (ok) {
        char buf[16384];
        const ssize_t n = ::read(fd, buf, sizeof buf);
        if (n > 0) {
            data.append(buf, int(n));
            if (data.size() > kMaxPhotosStoreBytes) ok = false;
        } else if (n == 0) {
            break;
        } else if (errno != EINTR) {
            ok = false;
        }
    }
    ::close(fd);
    if (ok) *out = data;
    return ok;
}
// Security batch1180: every store save used a bare QSaveFile
// with no permissions -- stores landed default-umask 0644
// (people/locations/favourites readable by other local
// accounts wherever home is traversable; the other private
// stores save 0600), a pre-existing loose store stayed loose,
// and commit wrote through a planted symlink at the store
// path, overwriting its target outside the config dir. Drop
// the link first so the save lands as a regular file here
// (the rename also replaces a FIFO entry instead of blocking
// on it), write checked (write + flush, so a short write
// never commits a truncated temp over the previous store),
// and set 0600 on the open temp so the renamed store is
// owner-only from birth.
static bool writePrivateStore(const QString& path,
                              const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    if (!GlassPrivateStore::prepareSave(path)) return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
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
static QString favouritesFile() {
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
        + QStringLiteral("/favourites.json");
}
void PhotosBackend::loadFavourites() {
    QByteArray raw;
    if (!readBoundedStoreFile(favouritesFile(), &raw)) return;
    QJsonDocument doc = QJsonDocument::fromJson(raw);
    for (const QJsonValue& v : doc.array()) if (v.isString()) m_favourites.append(v.toString());
}
bool PhotosBackend::saveFavourites() {
    QJsonArray arr; for (const QString& p : m_favourites) arr.append(p);
    return writePrivateStore(favouritesFile(),
                             QJsonDocument(arr).toJson());
}
static QString peopleFile() {
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
        + QStringLiteral("/people.json");
}
void PhotosBackend::loadPeople() {
    if (!QFileInfo::exists(peopleFile())) return;
    QByteArray raw;
    if (!readBoundedStoreFile(peopleFile(), &raw)) {
        m_peopleUnreadable = true;
        return;
    }
    bool ok = false;
    m_people = GlassPeople::parsePeople(raw, &ok);
    // A file that is not people data is never overwritten blind:
    // mutations refuse until the user fixes/removes it.
    m_peopleUnreadable = !ok;
}
bool PhotosBackend::savePeople() {
    return writePrivateStore(
        peopleFile(), GlassPeople::serializePeople(m_people));
}
// Card data against the live library (src/people.* summarize):
// tags pointing outside the library count as missing, never as
// photos shown, and stay in the file so a restored file returns.
void PhotosBackend::rebuildPeople() {
    const QSet<QString> live(m_all.begin(), m_all.end());
    m_peopleCards = GlassPeople::summarize(m_people, live);
    QSet<QString> tagged;
    for (const GlassPeople::Person& person : m_people)
        for (const QString& path : person.paths)
            if (live.contains(path)) tagged.insert(path);
    m_peoplePhotoCount = tagged.size();
}
QString PhotosBackend::picturesDir() const {
    return QDir::homePath() + QStringLiteral("/Pictures");
}

// Capture date from EXIF (JPEG APP1 / PNG eXIf / WebP EXIF, via
// src/exif.cpp): DateTimeOriginal, else IFD0 DateTime. Grouping by
// file mtime put every imported/copied photo in the import month;
// the camera's own timestamp is the honest group key. Returns an
// invalid QDateTime when absent/unparseable (caller falls back
// to mtime and labels the source).
static QDateTime exifCaptureDate(const QString& path) {
    return GlassExif::readExif(path)
        .value(QStringLiteral("capturedDateTime")).toDateTime();
}
void PhotosBackend::rebuildItems() {
    m_items.clear();
    // Tagged people per photo, so grid search finds "Mom" as
    // well as the filename. Names only -- ids stay in metadata.
    QHash<QString, QStringList> namesByPath;
    for (const GlassPeople::Person& person : m_people)
        for (const QString& path : person.paths)
            namesByPath[path] << person.name;
    for (const QString& path : m_photos) {
        QFileInfo info(path);
        QImageReader reader(path);
        QSize size = reader.size();
        const QDateTime exif = exifCaptureDate(path);
        const bool fromExif = exif.isValid();
        const QDateTime captured = fromExif ? exif : info.lastModified();
        double aspect = (size.width() > 0 && size.height() > 0)
            ? double(size.width()) / double(size.height()) : 1.0;
        m_items.append(QVariantMap{
            {QStringLiteral("path"), path},
            {QStringLiteral("name"), info.fileName()},
            {QStringLiteral("folder"), info.absolutePath()},
            {QStringLiteral("width"), size.width()},
            {QStringLiteral("height"), size.height()},
            {QStringLiteral("aspect"), qBound(0.35, aspect, 3.2)},
            {QStringLiteral("sizeKb"), qint64(info.size() / 1024)},
            {QStringLiteral("modified"), info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm"))},
            {QStringLiteral("modifiedEpoch"), info.lastModified().toSecsSinceEpoch()},
            {QStringLiteral("capturedEpoch"), captured.toSecsSinceEpoch()},
            {QStringLiteral("dateSource"), fromExif
                 ? QStringLiteral("exif") : QStringLiteral("file")},
            {QStringLiteral("favourite"), m_favourites.contains(path)},
            {QStringLiteral("people"), namesByPath.value(path)},
            {QStringLiteral("format"), QString::fromLatin1(reader.format()).toUpper()}});
    }
}
void PhotosBackend::refresh() {
    if (!photosMasterOn()) {
        // Master OFF: no library scan, no albums/items shown.
        m_all.clear(); m_photos.clear(); m_albums.clear();
        m_status = kPhotosOffNote;
        rebuildPlaces(); rebuildPeople(); rebuildItems();
        emit changed(); return;
    }
    // Auto-library: Pictures + Desktop + Downloads, recursive.
    // A photo saved/downloaded anywhere user-facing appears in
    // All Photos without manual import; the watcher re-runs this
    // on change. Identical copies collapse (Pictures wins) and
    // deleted-in-Photos tombstones never resurrect.
    const QString root = picturesDir();
    const QStringList roots = libraryRoots();
    QStringList filters;
    for (const QString& ext : GlassAutoLibrary::imageExtensions())
        filters << QStringLiteral("*.") + ext;
    QVector<GlassAutoLibrary::Candidate> candidates;
    QHash<qint64, int> sizeCounts;
    for (int r = 0; r < roots.size(); ++r) {
        if (!QDir(roots[r]).exists()) continue;
        QDirIterator it(roots[r], filters, QDir::Files,
                        QDirIterator::Subdirectories);
        while (it.hasNext() && candidates.size() < 20000) {
            const QString path = it.next();
            if (GlassAutoLibrary::isPartialPath(path)) continue;
            const QFileInfo info(path);
            if (!info.isFile()) continue; // FIFO/symlink-to-FIFO
            GlassAutoLibrary::Candidate c;
            c.path = path;
            c.canonical = info.canonicalFilePath();
            c.size = info.size();
            c.priority = r;
            candidates << c;
            sizeCounts[c.size] += 1;
        }
    }
    // Hash only same-size candidates (dedupe + tombstone proof);
    // unique-size photos never pay a full read. Cached by
    // path+mtime+size in the GPS cache map's sibling entries.
    static QHash<QString, QString> hashCache;
    for (GlassAutoLibrary::Candidate& c : candidates) {
        const bool needHash = sizeCounts.value(c.size) > 1
            || !m_tombstones.isEmpty();
        if (!needHash || c.size <= 0) continue;
        const QFileInfo info(c.path);
        const QString stamp = c.path + QLatin1Char(':')
            + QString::number(info.lastModified().toMSecsSinceEpoch())
            + QLatin1Char(':') + QString::number(c.size);
        c.hash = hashCache.value(stamp);
        if (c.hash.isEmpty()) {
            c.hash = GlassDuplicates::sha256OfFile(c.path, c.size);
            if (!c.hash.isEmpty()) hashCache.insert(stamp, c.hash);
        }
    }
    QVector<GlassAutoLibrary::Candidate> live;
    for (const GlassAutoLibrary::Candidate& c : candidates)
        if (!GlassAutoLibrary::isTombstoned(m_tombstones, c.path,
                                            c.hash))
            live << c;
    m_all = GlassAutoLibrary::dedupeCandidates(live);
    const bool capped = m_all.size() > 5000;
    if (capped) m_all = m_all.mid(0, 5000);
    m_albums.clear();
    m_albums.append(QVariantMap{{QStringLiteral("name"), QStringLiteral("All Photos")},
        {QStringLiteral("path"), QString()}, {QStringLiteral("count"), m_all.size()},
        {QStringLiteral("cover"), m_all.isEmpty() ? QString() : m_all.first()}});
    QStringList liveFavourites;
    for (const QString& p : m_favourites)
        if (m_all.contains(p)) liveFavourites.append(p);
    m_albums.append(QVariantMap{{QStringLiteral("name"), QStringLiteral("Favourites")},
        {QStringLiteral("path"), QStringLiteral("favourites")},
        {QStringLiteral("count"), liveFavourites.size()},
        {QStringLiteral("cover"), liveFavourites.isEmpty() ? QString() : liveFavourites.first()}});
    QString newest;
    for (const QString& p : m_all)
        if (newest.isEmpty()
            || QFileInfo(p).lastModified() > QFileInfo(newest).lastModified())
            newest = p;
    m_albums.append(QVariantMap{{QStringLiteral("name"), QStringLiteral("Recents")},
        {QStringLiteral("path"), QStringLiteral("recents")},
        {QStringLiteral("count"), qMin(m_all.size(), 200)},
        {QStringLiteral("cover"), newest}});
    // Albums are Pictures subfolders; Desktop/Downloads photos are
    // library photos, not albums.
    QHash<QString, QStringList> byFolder;
    for (const QString& p : m_all) {
        if (!p.startsWith(root + QLatin1Char('/'))) continue;
        QString rel = QDir(root).relativeFilePath(p);
        QStringList parts = rel.split(QLatin1Char('/'));
        if (parts.size() > 1) byFolder[parts.first()].append(p);
    }
    for (const QString& d : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (!byFolder.contains(d)) byFolder[d] = QStringList();
    QStringList names = byFolder.keys(); names.sort(Qt::CaseInsensitive);
    for (const QString& name : names)
        m_albums.append(QVariantMap{{QStringLiteral("name"), name},
            {QStringLiteral("path"), root + QLatin1Char('/') + name},
            {QStringLiteral("count"), byFolder[name].size()},
            {QStringLiteral("cover"), byFolder[name].isEmpty() ? QString() : byFolder[name].first()}});
    if (capped)
        m_status = QStringLiteral("Showing the first 5,000 photos — this library is larger than Photos can list yet.");
    else
        m_status = QStringLiteral("%1 photos").arg(m_all.size());
    if (m_duplicatesState == QStringLiteral("done")) {
        m_duplicatesState = QStringLiteral("stale");
        emit duplicatesChanged();
    }
    rebuildPlaces();
    rebuildPeople();
    watchLibrary();
    if (m_mapViewSet) refreshMapTiles();
    setAlbum(m_album);
}
// Map places from real GPS EXIF across the whole library. Header
// reads only (src/exif.cpp seeks, never decodes), cached per file
// by mtime+size; photos without a usable fix simply have no place
// -- nothing is placed by guesswork.
void PhotosBackend::rebuildPlaces() {
    QList<GlassPlaces::Located> located;
    QHash<QString, QVariantMap> cache;
    for (const QString& path : m_all) {
        const QFileInfo info(path);
        const QString stamp = QStringLiteral("%1:%2")
            .arg(info.lastModified().toMSecsSinceEpoch())
            .arg(info.size());
        QVariantMap entry = m_gpsCache.value(path);
        if (entry.value(QStringLiteral("stamp")).toString() != stamp) {
            const QVariantMap exif = GlassExif::readExif(path);
            entry = {{QStringLiteral("stamp"), stamp},
                     {QStringLiteral("has"),
                      exif.contains(QStringLiteral("latitude"))},
                     {QStringLiteral("latitude"),
                      exif.value(QStringLiteral("latitude")).toDouble()},
                     {QStringLiteral("longitude"),
                      exif.value(QStringLiteral("longitude")).toDouble()}};
        }
        cache.insert(path, entry);
        const auto user = m_userLocations.constFind(path);
        if (user != m_userLocations.constEnd())
            located << GlassPlaces::Located{
                path, user->latitude, user->longitude};
        else if (entry.value(QStringLiteral("has")).toBool())
            located << GlassPlaces::Located{
                path,
                entry.value(QStringLiteral("latitude")).toDouble(),
                entry.value(QStringLiteral("longitude")).toDouble()};
    }
    m_gpsCache = cache; // vanished files leave the cache too
    m_places = GlassPlaces::groupPlaces(located);
    m_locatedCount = 0;
    for (const QVariant& v : m_places)
        m_locatedCount += v.toMap().value(QStringLiteral("count")).toInt();
}
void PhotosBackend::setAlbum(const QString& albumPath) {
    m_album = albumPath;
    if (!photosMasterOn()) {
        // Favourites would otherwise bypass the gated refresh.
        m_photos.clear(); rebuildItems(); emit changed(); return;
    }
    if (albumPath.isEmpty()) m_photos = m_all;
    else if (albumPath == QStringLiteral("favourites")) {
        m_photos.clear();
        for (const QString& p : m_favourites) if (QFileInfo::exists(p)) m_photos.append(p);
    } else if (albumPath.startsWith(QStringLiteral("place:"))) {
        const QString key = albumPath.mid(6);
        m_photos.clear();
        for (const QVariant& v : m_places) {
            const QVariantMap place = v.toMap();
            if (place.value(QStringLiteral("key")).toString() == key)
                m_photos = place.value(QStringLiteral("paths"))
                               .toStringList();
        }
        // A place that vanished (files deleted) is an empty view,
        // never the whole library by fallback.
        m_photos.removeIf([](const QString& p) {
            return !QFileInfo::exists(p);
        });
    } else if (albumPath.startsWith(QStringLiteral("paths:"))) {
        // Map cluster popup: exact photo set, existing files only.
        m_photos.clear();
        for (const QString& p : albumPath.mid(6).split(
                 QLatin1Char('\n')))
            if (m_all.contains(p)) m_photos.append(p);
    } else if (albumPath.startsWith(QStringLiteral("person:"))) {
        const int at = GlassPeople::indexOfId(
            m_people, albumPath.mid(7));
        m_photos.clear();
        if (at >= 0) {
            const QSet<QString> live(m_all.begin(), m_all.end());
            for (const QString& p : m_people[at].paths)
                if (live.contains(p)) m_photos.append(p);
        }
        // An unknown/removed person is an empty view, never the
        // whole library by fallback (same rule as places).
    } else if (albumPath == QStringLiteral("recents")) {
        m_photos = m_all;
        std::sort(m_photos.begin(), m_photos.end(), [](const QString& a, const QString& b) {
            return QFileInfo(a).lastModified() > QFileInfo(b).lastModified();
        });
        if (m_photos.size() > 200) m_photos = m_photos.mid(0, 200);
    } else {
        m_photos.clear();
        QString prefix = albumPath.endsWith(QLatin1Char('/')) ? albumPath : albumPath + QLatin1Char('/');
        for (const QString& p : m_all) if (p.startsWith(prefix)) m_photos.append(p);
    }
    rebuildItems();
    emit changed();
}
QVariantMap PhotosBackend::metadata(const QString& path) const {
    QFileInfo info(path);
    QImageReader reader(path);
    QSize size = reader.size();
    // Camera (EXIF) details for the inspector: only the tags the file
    // really carries (see src/exif.h); empty map = none readable.
    QVariantMap exif = GlassExif::readExif(path);
    const QDateTime capturedAt =
        exif.value(QStringLiteral("capturedDateTime")).toDateTime();
    exif.remove(QStringLiteral("capturedDateTime")); // QML gets strings
    return {{QStringLiteral("name"), info.fileName()},
            {QStringLiteral("folder"), info.absolutePath()},
            {QStringLiteral("sizeKb"), qint64(info.size() / 1024)},
            {QStringLiteral("modified"), info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm"))},
            {QStringLiteral("captured"), (capturedAt.isValid()
                 ? capturedAt : info.lastModified())
                 .toString(QStringLiteral("yyyy-MM-dd HH:mm"))},
            {QStringLiteral("capturedSource"), capturedAt.isValid()
                 ? QStringLiteral("exif") : QStringLiteral("file")},
            {QStringLiteral("exif"), exif},
            {QStringLiteral("hasExif"), !exif.isEmpty()},
            {QStringLiteral("people"), peopleForPhoto(path)},
            {QStringLiteral("location"), photoLocation(path)},
            {QStringLiteral("width"), size.width()}, {QStringLiteral("height"), size.height()},
            {QStringLiteral("format"), QString::fromLatin1(reader.format()).toUpper()},
            {QStringLiteral("readable"), reader.canRead()},
            {QStringLiteral("megapixels"),
             size.width() > 0 ? QString::number(size.width() * double(size.height()) / 1e6, 'f', 1)
                              : QString()},
            {QStringLiteral("path"), path}};
}
bool PhotosBackend::isFavourite(const QString& path) const { return m_favourites.contains(path); }
void PhotosBackend::toggleFavourite(const QString& path) {
    if (m_favourites.contains(path)) m_favourites.removeAll(path);
    else m_favourites.append(path);
    bool saved = saveFavourites();
    refresh();
    if (!saved) {
        m_status = QStringLiteral("favourite changed for this session only — could not write %1").arg(favouritesFile());
        emit changed();
    }
}
QString PhotosBackend::editCopy(const QString& path, const QString& op) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    QImage img = reader.read();
    if (img.isNull()) {
        m_status = QStringLiteral("could not decode %1: %2").arg(QFileInfo(path).fileName(), reader.errorString());
        emit changed(); return QString();
    }
    if (reader.supportsAnimation() && reader.imageCount() > 1) {
        m_status = QStringLiteral("%1 is animated — editing would keep only the first frame, so nothing was written.")
            .arg(QFileInfo(path).fileName());
        emit changed(); return QString();
    }
    QImage out;
    if (op == QStringLiteral("rotate-left")) out = img.transformed(QTransform().rotate(-90));
    else if (op == QStringLiteral("rotate-right")) out = img.transformed(QTransform().rotate(90));
    else if (op == QStringLiteral("flip-horizontal")) out = img.mirrored(true, false);
    else if (op == QStringLiteral("flip-vertical")) out = img.mirrored(false, true);
    else if (op == QStringLiteral("centre-square")) {
        int side = qMin(img.width(), img.height());
        out = img.copy((img.width() - side) / 2, (img.height() - side) / 2, side, side);
    } else if (op.startsWith(QStringLiteral("crop-"))) {
        double want = op == QStringLiteral("crop-4x3") ? 4.0 / 3.0
                    : op == QStringLiteral("crop-3x2") ? 3.0 / 2.0 : 16.0 / 9.0;
        int w = img.width(), h = img.height();
        if (double(w) / h > want) w = int(h * want); else h = int(w / want);
        out = img.copy((img.width() - w) / 2, (img.height() - h) / 2, w, h);
    } else if (op.startsWith(QStringLiteral("bright")) || op.startsWith(QStringLiteral("dark"))
               || op.contains(QStringLiteral("contrast"))) {
        double factor = op.contains(QStringLiteral("contrast"))
            ? (op.startsWith(QStringLiteral("more")) ? 1.15 : 0.87) : 1.0;
        int delta = op == QStringLiteral("brighter") ? 18 : op == QStringLiteral("darker") ? -18 : 0;
        out = img.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < out.height(); y++) {
            QRgb* line = reinterpret_cast<QRgb*>(out.scanLine(y));
            for (int x = 0; x < out.width(); x++) {
                auto adj = [&](int v) { return qBound(0, int(std::lround((v - 128) * factor)) + 128 + delta, 255); };
                line[x] = qRgba(adj(qRed(line[x])), adj(qGreen(line[x])), adj(qBlue(line[x])), qAlpha(line[x]));
            }
        }
    } else {
        m_status = QStringLiteral("unknown edit operation: %1").arg(op); emit changed(); return QString();
    }
    QFileInfo info(path);
    QString dest = info.absolutePath() + QLatin1Char('/') + info.completeBaseName() + QStringLiteral("-edited.png");
    for (int n = 2; QFileInfo::exists(dest); n++)
        dest = info.absolutePath() + QLatin1Char('/') + info.completeBaseName()
             + QStringLiteral("-edited-") + QString::number(n) + QStringLiteral(".png");
    if (!out.save(dest, "PNG")) {
        m_status = QStringLiteral("could not write %1").arg(dest); emit changed(); return QString();
    }
    refresh();
    m_status = QStringLiteral("saved edited copy: %1 (original untouched)").arg(dest);
    emit changed();
    return dest;
}

QString PhotosBackend::adjustCopy(const QString& path, int brightness,
                                  int contrast, int saturation) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    QImage img = reader.read();
    if (img.isNull()) {
        m_status = QStringLiteral("could not decode %1: %2")
            .arg(QFileInfo(path).fileName(), reader.errorString());
        emit changed(); return QString();
    }
    if (reader.supportsAnimation() && reader.imageCount() > 1) {
        m_status = QStringLiteral("%1 is animated \u2014 editing would keep only the first frame, so nothing was written.")
            .arg(QFileInfo(path).fileName());
        emit changed(); return QString();
    }
    const double cFactor = 1.0 + qBound(-100, contrast, 100) / 100.0 * 0.6;
    const int delta = qBound(-100, brightness, 100) * 128 / 100;
    const double sFactor = 1.0 + qBound(-100, saturation, 100) / 100.0;
    QImage out = img.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < out.height(); y++) {
        QRgb* line = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < out.width(); x++) {
            int r = qRed(line[x]), g = qGreen(line[x]), b = qBlue(line[x]);
            const int grey = (r * 299 + g * 587 + b * 114) / 1000;
            auto adj = [&](int v) {
                v = int(std::lround(grey + (v - grey) * sFactor));
                return qBound(0, int(std::lround((v - 128) * cFactor)) + 128 + delta, 255);
            };
            line[x] = qRgba(adj(r), adj(g), adj(b), qAlpha(line[x]));
        }
    }
    QFileInfo info(path);
    QString dest = info.absolutePath() + QLatin1Char('/') + info.completeBaseName()
        + QStringLiteral("-edited.png");
    for (int n = 2; QFileInfo::exists(dest); n++)
        dest = info.absolutePath() + QLatin1Char('/') + info.completeBaseName()
             + QStringLiteral("-edited-") + QString::number(n) + QStringLiteral(".png");
    if (!out.save(dest, "PNG")) {
        m_status = QStringLiteral("could not write %1").arg(dest);
        emit changed(); return QString();
    }
    refresh();
    m_status = QStringLiteral("saved edited copy: %1 (original untouched)").arg(dest);
    emit changed();
    return dest;
}
QString PhotosBackend::createAlbum(const QString& name) {
    QString clean = name.trimmed();
    clean.replace(QLatin1Char('/'), QLatin1Char('-'));
    if (clean.isEmpty() || clean.startsWith(QLatin1Char('.'))) {
        // A leading dot makes a hidden folder the album list never shows.
        m_status = QStringLiteral("album name cannot be empty or start with a dot.");
        emit changed(); return QString();
    }
    QString path = picturesDir() + QLatin1Char('/') + clean;
    if (QFileInfo::exists(path)) {
        m_status = QStringLiteral("an album or file named \u201c%1\u201d already exists in ~/Pictures.").arg(clean);
        emit changed(); return QString();
    }
    if (!QDir().mkpath(path)) {
        m_status = QStringLiteral("could not create %1").arg(path);
        emit changed(); return QString();
    }
    refresh();
    setAlbum(path);
    m_status = QStringLiteral("created album \u201c%1\u201d in ~/Pictures.").arg(clean);
    emit changed();
    return path;
}
static bool isAlbumFolder(const QString& pictures, const QString& path) {
    // batch952: only a real direct child folder of ~/Pictures is
    // an album -- never Pictures itself, a symlink, or elsewhere.
    QFileInfo info(path);
    return info.isDir() && !info.isSymLink()
        && QFileInfo(path).absolutePath() == pictures
        && !info.fileName().startsWith(QLatin1Char('.'));
}
QString PhotosBackend::renameAlbum(const QString& albumPath,
                                   const QString& name) {
    QString clean = name.trimmed();
    clean.replace(QLatin1Char('/'), QLatin1Char('-'));
    if (!isAlbumFolder(picturesDir(), albumPath) || clean.isEmpty()
            || clean.startsWith(QLatin1Char('.'))) {
        m_status = QStringLiteral("that album cannot be renamed to that name.");
        emit changed(); return QString();
    }
    const QString dest = picturesDir() + QLatin1Char('/') + clean;
    if (dest == albumPath) return dest;
    if (QFileInfo::exists(dest)) {
        m_status = QStringLiteral("an album or file named \u201c%1\u201d already exists in ~/Pictures.").arg(clean);
        emit changed(); return QString();
    }
    if (!QDir().rename(albumPath, dest)) {
        m_status = QStringLiteral("could not rename album to %1.").arg(clean);
        emit changed(); return QString();
    }
    refresh();
    m_status = QStringLiteral("renamed album to \u201c%1\u201d.").arg(clean);
    emit changed();
    return dest;
}
bool PhotosBackend::deleteAlbum(const QString& albumPath) {
    if (!isAlbumFolder(picturesDir(), albumPath)) {
        m_status = QStringLiteral("that folder is not an album Photos can delete.");
        emit changed(); return false;
    }
    QString trashed;
    if (!QFile::moveToTrash(albumPath, &trashed)) {
        m_status = QStringLiteral("could not move album %1 to the trash \u2014 nothing was deleted.")
            .arg(QFileInfo(albumPath).fileName());
        emit changed(); return false;
    }
    if (m_album == albumPath) m_album.clear();
    refresh();
    m_status = QStringLiteral("moved album %1 to the trash.")
        .arg(QFileInfo(albumPath).fileName());
    emit changed();
    return true;
}
bool PhotosBackend::moveToTrash(const QString& path) {
    recordDeleted(path, true);
    QString trashed;
    if (!QFile::moveToTrash(path, &trashed)) {
        m_tombstones.removeIf([&path](
            const GlassAutoLibrary::Tombstone& t) {
            return t.path == path; });
        saveTombstones();
        m_status = QStringLiteral("could not move %1 to the trash \u2014 nothing was deleted.")
            .arg(QFileInfo(path).fileName());
        emit changed(); return false;
    }
    m_favourites.removeAll(path);
    bool saved = saveFavourites();
    refresh();
    m_status = saved
        ? QStringLiteral("moved %1 to the trash.").arg(QFileInfo(path).fileName())
        : QStringLiteral("moved %1 to the trash, but favourites could not be updated on disk.")
              .arg(QFileInfo(path).fileName());
    emit changed();
    return true;
}
static QString uniqueDest(const QString& dir, const QString& fileName) {
    QFileInfo info(fileName);
    QString dest = dir + QLatin1Char('/') + info.fileName();
    for (int n = 2; QFileInfo::exists(dest); n++)
        dest = dir + QLatin1Char('/') + info.completeBaseName()
             + QStringLiteral(" ") + QString::number(n)
             + QLatin1Char('.') + info.suffix();
    return dest;
}
int PhotosBackend::importFiles(const QStringList& urls) {
    if (!photosMasterOn()) {
        m_status = kPhotosOffNote;
        emit changed(); return 0;
    }
    QString root = picturesDir();
    if (!QDir().mkpath(root)) {
        m_status = QStringLiteral("could not create %1 — nothing imported.").arg(root);
        emit changed(); return 0;
    }
    const QStringList exts = GlassAutoLibrary::imageExtensions();
    int landed = 0, skipped = 0;
    for (const QString& u : urls) {
        QString src = u.startsWith(QStringLiteral("file://"))
            ? QUrl(u).toLocalFile() : u;
        QFileInfo info(src);
        if (!info.isFile() || !exts.contains(info.suffix().toLower())
                || info.absolutePath() == root) { skipped++; continue; }
        const QString dest = uniqueDest(root, info.fileName());
        if (QFile::copy(src, dest)) {
            landed++;
            // Explicit import un-deletes: clear tombstones for
            // this content so the photo shows again.
            const QString hash = GlassDuplicates::sha256OfFile(
                dest, QFileInfo(dest).size());
            const int before = m_tombstones.size();
            m_tombstones.removeIf([&hash, &dest](
                const GlassAutoLibrary::Tombstone& t) {
                return t.path == dest
                    || (!hash.isEmpty() && t.hash == hash); });
            if (m_tombstones.size() != before) saveTombstones();
        } else skipped++;
    }
    m_status = landed > 0
        ? QStringLiteral("imported %1 photo(s) into ~/Pictures%2.")
              .arg(landed)
              .arg(skipped ? QStringLiteral(" (%1 skipped)").arg(skipped)
                           : QString())
        : QStringLiteral("nothing imported — drop image files that are not already in ~/Pictures.");
    QString message = m_status;
    refresh();
    m_status = message;
    emit changed();
    return landed;
}
QString PhotosBackend::copyToAlbum(const QString& path, const QString& albumPath) {
    QFileInfo info(path);
    if (!info.isFile() || !QFileInfo(albumPath).isDir()) {
        m_status = QStringLiteral("could not add %1 to that album.")
                       .arg(info.fileName());
        emit changed(); return QString();
    }
    if (info.absolutePath() == albumPath) {
        m_status = QStringLiteral("%1 is already in that album.").arg(info.fileName());
        emit changed(); return QString();
    }
    QString dest = uniqueDest(albumPath, info.fileName());
    if (!QFile::copy(path, dest)) {
        m_status = QStringLiteral("could not copy %1 into %2.")
                       .arg(info.fileName(), QFileInfo(albumPath).fileName());
        emit changed(); return QString();
    }
    refresh();
    m_status = QStringLiteral("added %1 to %2 (copy; original kept).")
                   .arg(info.fileName(), QFileInfo(albumPath).fileName());
    emit changed();
    return dest;
}
// --- Multi-selection bridges + batch actions ----------------------
// Rules in src/selection.*; batch actions below loop the same
// primitives the single-photo actions use (uniqueDest copy,
// QFile::moveToTrash) but refresh/persist once and count partial
// success instead of claiming the whole selection landed.
QStringList PhotosBackend::selectionToggle(const QStringList& selection,
                                           const QString& path) const {
    return GlassSelection::toggle(selection, path);
}
QStringList PhotosBackend::selectionRange(const QStringList& visibleOrder,
                                          const QString& anchor,
                                          const QString& target) const {
    return GlassSelection::range(visibleOrder, anchor, target);
}
QStringList PhotosBackend::selectionUnion(const QStringList& selection,
                                          const QStringList& extra) const {
    return GlassSelection::unite(selection, extra);
}
QStringList PhotosBackend::selectionPrune(const QStringList& selection,
                                          const QStringList& allowed) const {
    return GlassSelection::prune(selection, allowed);
}
bool PhotosBackend::allFavourites(const QStringList& paths) const {
    return GlassSelection::allFavourites(m_favourites, paths);
}
static QString photosNoun(int n) {
    return n == 1 ? QStringLiteral("1 photo")
                  : QStringLiteral("%1 photos").arg(n);
}
QVariantMap PhotosBackend::setFavourites(const QStringList& paths,
                                         bool favourite) {
    QStringList existing;
    int missing = 0;
    for (const QString& p : GlassSelection::dedupe(paths)) {
        if (QFileInfo::exists(p)) existing.append(p);
        else ++missing;
    }
    const auto result =
        GlassSelection::setFavourites(m_favourites, existing, favourite);
    m_favourites = result.favourites;
    const bool saved = result.changed == 0 || saveFavourites();
    QString message;
    if (result.changed > 0)
        message = favourite
            ? QStringLiteral("marked %1 as favourite.")
                  .arg(photosNoun(result.changed))
            : QStringLiteral("removed %1 from favourites.")
                  .arg(photosNoun(result.changed));
    else
        message = favourite
            ? QStringLiteral("already favourites — nothing changed.")
            : QStringLiteral("not favourites — nothing changed.");
    if (result.unchanged > 0 && result.changed > 0)
        message += QStringLiteral(" %1 already %2.")
                       .arg(photosNoun(result.unchanged),
                            favourite ? QStringLiteral("favourite")
                                      : QStringLiteral("not favourite"));
    if (missing > 0)
        message += QStringLiteral(" %1 no longer exist(s) and were skipped.")
                       .arg(photosNoun(missing));
    if (!saved)
        message += QStringLiteral(
            " Favourites could not be written to disk, so this "
            "lasts for this session only.");
    refresh();
    m_status = message;
    emit changed();
    return {{QStringLiteral("changed"), result.changed},
            {QStringLiteral("unchanged"), result.unchanged},
            {QStringLiteral("missing"), missing},
            {QStringLiteral("saved"), saved},
            {QStringLiteral("succeeded"), existing}};
}
QVariantMap PhotosBackend::copyManyToAlbum(const QStringList& paths,
                                           const QString& albumPath) {
    const QStringList wanted = GlassSelection::dedupe(paths);
    int copied = 0, alreadyThere = 0, failed = 0, missing = 0;
    QStringList succeeded;
    if (!QFileInfo(albumPath).isDir()) {
        m_status = QStringLiteral("could not add to that album — "
                                  "the folder no longer exists.");
        emit changed();
        return {{QStringLiteral("copied"), 0},
                {QStringLiteral("alreadyThere"), 0},
                {QStringLiteral("failed"), wanted.size()},
                {QStringLiteral("missing"), 0},
                {QStringLiteral("succeeded"), succeeded}};
    }
    for (const QString& p : wanted) {
        const QFileInfo info(p);
        if (!info.isFile()) { ++missing; continue; }
        if (info.absolutePath() == albumPath) { ++alreadyThere; continue; }
        if (QFile::copy(p, uniqueDest(albumPath, info.fileName()))) {
            ++copied;
            succeeded.append(p);
        } else {
            ++failed;
        }
    }
    const QString album = QFileInfo(albumPath).fileName();
    QString message = copied > 0
        ? QStringLiteral("added %1 to %2 (copies; originals kept).")
              .arg(photosNoun(copied), album)
        : QStringLiteral("nothing added to %1.").arg(album);
    if (alreadyThere > 0)
        message += QStringLiteral(" %1 already in that album.")
                       .arg(photosNoun(alreadyThere));
    if (failed > 0)
        message += QStringLiteral(" %1 could not be copied.")
                       .arg(photosNoun(failed));
    if (missing > 0)
        message += QStringLiteral(" %1 no longer exist(s).")
                       .arg(photosNoun(missing));
    refresh();
    m_status = message;
    emit changed();
    return {{QStringLiteral("copied"), copied},
            {QStringLiteral("alreadyThere"), alreadyThere},
            {QStringLiteral("failed"), failed},
            {QStringLiteral("missing"), missing},
            {QStringLiteral("succeeded"), succeeded}};
}
QVariantMap PhotosBackend::moveManyToTrash(const QStringList& paths) {
    int trashed = 0, failed = 0, missing = 0;
    QStringList succeeded;
    for (const QString& p : GlassSelection::dedupe(paths)) {
        if (!QFileInfo::exists(p)) { ++missing; continue; }
        QString trashedPath;
        recordDeleted(p, true);
        if (QFile::moveToTrash(p, &trashedPath)) {
            ++trashed;
            succeeded.append(p);
            m_favourites.removeAll(p);
        } else {
            ++failed;
        }
    }
    const bool saved = trashed == 0 || saveFavourites();
    QString message = trashed > 0
        ? QStringLiteral("moved %1 to the trash.").arg(photosNoun(trashed))
        : QStringLiteral("nothing moved to the trash.");
    if (failed > 0)
        message += QStringLiteral(
                       " %1 could not be moved — nothing was deleted "
                       "for those.").arg(photosNoun(failed));
    if (missing > 0)
        message += QStringLiteral(" %1 no longer exist(s).")
                       .arg(photosNoun(missing));
    if (!saved)
        message += QStringLiteral(
            " Favourites could not be updated on disk.");
    refresh();
    m_status = message;
    emit changed();
    return {{QStringLiteral("trashed"), trashed},
            {QStringLiteral("failed"), failed},
            {QStringLiteral("missing"), missing},
            {QStringLiteral("saved"), saved},
            {QStringLiteral("succeeded"), succeeded}};
}
// --- People & Pets (manual tags) ----------------------------------
// People are named/tagged by the user only (src/people.*): no
// recognition, no scanning, tags live in people.json on this
// computer. Every mutation saves atomically and rolls back on
// save failure, so the UI never shows a tag that is not on disk;
// an unreadable people.json refuses mutations outright instead
// of being overwritten blind.
static QString peopleUnreadableStatus() {
    return QStringLiteral(
               "could not read %1 as people data — tags were not "
               "changed, so the file is not overwritten. Fix or "
               "remove it, then reopen Photos.")
        .arg(peopleFile());
}
// Persist after a mutation; on failure restore `before`. Then
// rebuild cards + the current view (a person grid, search names
// and Info chips all read from the same state) and report.
bool PhotosBackend::commitPeople(
    const QList<GlassPeople::Person>& before, const QString& message) {
    if (!savePeople()) {
        m_people = before;
        rebuildPeople();
        setAlbum(m_album);
        m_status = QStringLiteral(
                       "could not write %1 — the change was not saved.")
                       .arg(peopleFile());
        emit changed();
        return false;
    }
    rebuildPeople();
    setAlbum(m_album);
    m_status = message;
    emit changed();
    return true;
}
QString PhotosBackend::createPerson(const QString& name) {
    if (m_peopleUnreadable) {
        m_status = peopleUnreadableStatus();
        emit changed();
        return QString();
    }
    if (!GlassPeople::validName(name)) {
        m_status = QStringLiteral(
            "a person's name cannot be blank or longer than 80 "
            "characters.");
        emit changed();
        return QString();
    }
    if (GlassPeople::indexOfName(m_people, name) >= 0) {
        m_status = QStringLiteral("“%1” is already in People.")
                       .arg(GlassPeople::normalizedName(name));
        emit changed();
        return QString();
    }
    const auto before = m_people;
    const QString id =
        QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!GlassPeople::addPerson(m_people, id, name)) {
        m_status = QStringLiteral("could not add that person.");
        emit changed();
        return QString();
    }
    if (!commitPeople(before,
                      QStringLiteral("added “%1” to People. Tag "
                                     "photos from the grid or the "
                                     "Info panel.")
                          .arg(GlassPeople::normalizedName(name))))
        return QString();
    return id;
}
bool PhotosBackend::renamePerson(const QString& id,
                                 const QString& name) {
    if (m_peopleUnreadable) {
        m_status = peopleUnreadableStatus();
        emit changed();
        return false;
    }
    const int at = GlassPeople::indexOfId(m_people, id);
    if (at < 0) {
        m_status = QStringLiteral("that person is no longer in People.");
        emit changed();
        return false;
    }
    if (!GlassPeople::validName(name)) {
        m_status = QStringLiteral(
            "a person's name cannot be blank or longer than 80 "
            "characters.");
        emit changed();
        return false;
    }
    if (GlassPeople::indexOfName(m_people, name, id) >= 0) {
        m_status = QStringLiteral("“%1” is already in People.")
                       .arg(GlassPeople::normalizedName(name));
        emit changed();
        return false;
    }
    const auto before = m_people;
    const QString oldName = m_people[at].name;
    GlassPeople::renamePerson(m_people, id, name);
    return commitPeople(
        before, QStringLiteral("renamed “%1” to “%2”.")
                    .arg(oldName,
                         GlassPeople::normalizedName(name)));
}
bool PhotosBackend::removePerson(const QString& id) {
    if (m_peopleUnreadable) {
        m_status = peopleUnreadableStatus();
        emit changed();
        return false;
    }
    const int at = GlassPeople::indexOfId(m_people, id);
    if (at < 0) {
        m_status = QStringLiteral("that person is no longer in People.");
        emit changed();
        return false;
    }
    const auto before = m_people;
    const QString name = m_people[at].name;
    const int tags = m_people[at].paths.size();
    GlassPeople::removePerson(m_people, id);
    return commitPeople(
        before,
        QStringLiteral("removed “%1” and %2 tag(s) — the photos "
                       "stay in your library.")
            .arg(name)
            .arg(tags));
}
bool PhotosBackend::mergePeople(const QString& keepId,
                                const QString& mergeId) {
    if (m_peopleUnreadable) {
        m_status = peopleUnreadableStatus();
        emit changed();
        return false;
    }
    const int keepAt = GlassPeople::indexOfId(m_people, keepId);
    const int mergeAt = GlassPeople::indexOfId(m_people, mergeId);
    if (keepId == mergeId || keepAt < 0 || mergeAt < 0) {
        m_status = keepId == mergeId
            ? QStringLiteral("a person cannot be merged into "
                             "themselves.")
            : QStringLiteral("that person is no longer in People.");
        emit changed();
        return false;
    }
    const QString keepName = m_people[keepAt].name;
    const QString mergeName = m_people[mergeAt].name;
    const auto before = m_people;
    const GlassPeople::MergeOutcome outcome =
        GlassPeople::mergePeople(m_people, keepId, mergeId);
    if (!outcome.found) { // raced removal; nothing was changed
        m_people = before;
        m_status = QStringLiteral("that person is no longer in People.");
        emit changed();
        return false;
    }
    // Viewing the merged-away person: land on the keeper's grid
    // instead of an empty view for a record that no longer exists.
    if (m_album == QStringLiteral("person:") + mergeId)
        m_album = QStringLiteral("person:") + keepId;
    QString message = QStringLiteral(
                          "merged “%1” into “%2” — %3 moved over")
                          .arg(mergeName, keepName,
                               photosNoun(outcome.movedTags));
    if (outcome.alreadyTagged > 0)
        message += QStringLiteral(", %1 already tagged “%2”")
                       .arg(photosNoun(outcome.alreadyTagged), keepName);
    message += QStringLiteral(". The photos stay in your library.");
    return commitPeople(before, message);
}
bool PhotosBackend::setPersonCover(const QString& id,
                                   const QString& path) {
    if (m_peopleUnreadable) {
        m_status = peopleUnreadableStatus();
        emit changed();
        return false;
    }
    const int at = GlassPeople::indexOfId(m_people, id);
    if (at < 0) {
        m_status = QStringLiteral("that person is no longer in People.");
        emit changed();
        return false;
    }
    if (!path.isEmpty() && !m_people[at].paths.contains(path)) {
        m_status = QStringLiteral(
                       "that photo is not tagged “%1”, so it cannot "
                       "be their cover.")
                       .arg(m_people[at].name);
        emit changed();
        return false;
    }
    const auto before = m_people;
    GlassPeople::setCover(m_people, id, path);
    return commitPeople(
        before,
        path.isEmpty()
            ? QStringLiteral("cover for “%1” is back to their "
                             "first tagged photo.")
                  .arg(m_people[GlassPeople::indexOfId(m_people, id)].name)
            : QStringLiteral("cover photo set for “%1”.")
                  .arg(m_people[GlassPeople::indexOfId(m_people, id)].name));
}
// Shared tag/untag: only library photos can change; paths
// outside it count as missing, already-/not-tagged as unchanged,
// and every count lands in both the return map and the status.
QVariantMap PhotosBackend::setPeopleTagged(
    const QStringList& paths, const QString& personId, bool tagged) {
    QVariantMap result{{QStringLiteral("changed"), 0},
                       {QStringLiteral("unchanged"), 0},
                       {QStringLiteral("missing"), 0},
                       {QStringLiteral("saved"), false}};
    if (m_peopleUnreadable) {
        m_status = peopleUnreadableStatus();
        emit changed();
        return result;
    }
    const int at = GlassPeople::indexOfId(m_people, personId);
    if (at < 0) {
        m_status = QStringLiteral("that person is no longer in People.");
        emit changed();
        return result;
    }
    const QString name = m_people[at].name;
    const QSet<QString> live(m_all.begin(), m_all.end());
    QStringList inLibrary;
    int missing = 0;
    for (const QString& path : GlassSelection::dedupe(paths)) {
        if (live.contains(path))
            inLibrary << path;
        else
            ++missing;
    }
    const auto before = m_people;
    const GlassPeople::TagOutcome outcome =
        tagged ? GlassPeople::tagPaths(m_people, personId, inLibrary)
               : GlassPeople::untagPaths(m_people, personId, inLibrary);
    result[QStringLiteral("unchanged")] = outcome.unchanged;
    result[QStringLiteral("missing")] = missing;
    QString message;
    if (outcome.changed > 0) {
        message = tagged
            ? QStringLiteral("tagged %1 as “%2”.")
                  .arg(photosNoun(outcome.changed), name)
            : QStringLiteral("removed “%1” from %2.")
                  .arg(name, photosNoun(outcome.changed));
    } else {
        message = tagged
            ? QStringLiteral("nothing tagged as “%1”.").arg(name)
            : QStringLiteral("nothing removed from “%1”.").arg(name);
    }
    if (outcome.unchanged > 0)
        message += tagged
            ? QStringLiteral(" %1 already tagged.")
                  .arg(photosNoun(outcome.unchanged))
            : QStringLiteral(" %1 not tagged.")
                  .arg(photosNoun(outcome.unchanged));
    if (missing > 0)
        message += QStringLiteral(
                       " %1 not in the library, left alone.")
                       .arg(photosNoun(missing));
    if (outcome.changed == 0) {
        // Nothing to persist; still report the exact counts.
        m_status = message;
        emit changed();
        result[QStringLiteral("saved")] = true;
        return result;
    }
    if (!commitPeople(before, message)) return result;
    result[QStringLiteral("changed")] = outcome.changed;
    result[QStringLiteral("saved")] = true;
    return result;
}
QVariantMap PhotosBackend::tagPeople(const QStringList& paths,
                                     const QString& personId) {
    return setPeopleTagged(paths, personId, true);
}
QVariantMap PhotosBackend::untagPeople(const QStringList& paths,
                                       const QString& personId) {
    return setPeopleTagged(paths, personId, false);
}
QVariantList PhotosBackend::peopleForPhoto(const QString& path) const {
    return GlassPeople::peopleForPath(m_people, path);
}
bool PhotosBackend::revealInFolder(const QString& path) {
    // Batch64: reveal targets first-party Files (the shell's
    // Show-in-Files hardcodes glass-files too, batch59), so it
    // launches trusted-only with the scrubbed env instead of
    // openUrl -> gio/xdg-open inheriting LD_PRELOAD/BASH_ENV
    // into glass-files. Absent/start failure falls back to the
    // registered handler, never a PATH shadow. (Detached
    // speech here and Notes' xdg-email were already trusted +
    // scrubbed; Notes mailto stays the user's chosen handler.)
    const QString folder = QFileInfo(path).absolutePath();
    const QString exe =
        trustedPhotosTool({QStringLiteral("glass-files")});
    if (!exe.isEmpty()) {
        QProcess proc;
        proc.setProgram(exe);
        proc.setArguments({folder});
        proc.setProcessEnvironment(scrubbedEnvironment());
        if (proc.startDetached()) return true;
        qWarning() << "glass-photos: glass-files failed to "
                      "start, falling back to default handler";
    }
    return QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
}

// --- Live Text -------------------------------------------------------
// Settings > Language & Region > Live Text writes the shared
// customize/language-live-text key (glass-ui.conf); read it exactly
// as Settings does, including the migration fallback to the
// Settings-local store, default ON. The config files are watched
// so toggling in Settings hides/shows Live Text here live, and
// turning it off cancels a running job and drops its result.
bool PhotosBackend::readLiveTextEnabled() const {
    const QVariant shared =
        QSettings(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"))
            .value(GlassLiveText::sharedKey());
    if (shared.isValid())
        return GlassLiveText::enabledFromValue(shared, true);
    const QVariant local =
        QSettings(QStringLiteral("GlassOS"),
                  QStringLiteral("glass-settings"))
            .value(GlassLiveText::localCategory() + QLatin1Char('/')
                   + GlassLiveText::localKey());
    return GlassLiveText::enabledFromValue(local, true);
}
void PhotosBackend::watchLiveTextPref() {
    if (!m_prefWatcher) {
        m_prefWatcher = new QFileSystemWatcher(this);
        connect(m_prefWatcher, &QFileSystemWatcher::fileChanged, this,
                [this](const QString&) {
                    watchLiveTextPref(); // atomic writes drop watches
                    refreshLiveTextEnabled();
                    refreshAudioDescriptions();
                });
        connect(m_prefWatcher, &QFileSystemWatcher::directoryChanged,
                this, [this](const QString&) {
                    watchLiveTextPref();
                    refreshLiveTextEnabled();
                    refreshAudioDescriptions();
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
void PhotosBackend::refreshLiveTextEnabled() {
    const bool enabled = readLiveTextEnabled();
    if (enabled == m_liveTextEnabled) return;
    m_liveTextEnabled = enabled;
    if (!enabled) {
        // Off means off: kill any job, drop any recognised text.
        ++m_liveTextGeneration;
        m_liveTextTimeout->stop();
        liveTextCleanupProcess();
        if (!m_liveTextTempPath.isEmpty())
            QFile::remove(m_liveTextTempPath);
        m_liveTextTempPath.clear();
        m_liveTextState = QStringLiteral("idle");
        m_liveTextText.clear();
        m_liveTextError.clear();
        m_liveTextDetail.clear();
        m_liveTextPath.clear();
    }
    emit liveTextChanged();
}
void PhotosBackend::liveTextCleanupProcess() {
    if (!m_liveTextProc) return;
    QProcess* proc = m_liveTextProc;
    m_liveTextProc = nullptr;
    proc->disconnect(this);
    if (proc->state() != QProcess::NotRunning) {
        // Delete only once it has really exited (kill is async;
        // deleteLater here warned "Destroyed while still running").
        connect(proc, &QProcess::finished, proc, &QObject::deleteLater);
        proc->kill();
    } else {
        proc->deleteLater();
    }
}
void PhotosBackend::liveTextFail(int generation, const QString& message) {
    if (generation != m_liveTextGeneration) return;
    m_liveTextTimeout->stop();
    liveTextCleanupProcess();
    if (!m_liveTextTempPath.isEmpty()) QFile::remove(m_liveTextTempPath);
    m_liveTextTempPath.clear();
    m_liveTextState = QStringLiteral("error");
    m_liveTextError = message;
    m_liveTextText.clear();
    emit liveTextChanged();
}
void PhotosBackend::cancelLiveText() {
    if (!liveTextBusy()) return;
    ++m_liveTextGeneration; // stale stage callbacks drop out
    m_liveTextTimeout->stop();
    liveTextCleanupProcess();
    if (!m_liveTextTempPath.isEmpty()) QFile::remove(m_liveTextTempPath);
    m_liveTextTempPath.clear();
    m_liveTextState = QStringLiteral("idle");
    m_liveTextError.clear();
    m_liveTextDetail.clear();
    emit liveTextChanged();
}
bool PhotosBackend::copyText(const QString& text) {
    QClipboard* clip = QGuiApplication::clipboard();
    if (!clip || text.isEmpty()) return false;
    clip->setText(text);
    return true;
}
void PhotosBackend::recogniseLiveText(const QString& path) {
    refreshLiveTextEnabled(); // gate on the pref as it is right now
    const int generation = ++m_liveTextGeneration;
    m_liveTextTimeout->stop();
    liveTextCleanupProcess();
    if (!m_liveTextTempPath.isEmpty()) QFile::remove(m_liveTextTempPath);
    m_liveTextTempPath.clear();
    m_liveTextPath = path;
    m_liveTextText.clear();
    m_liveTextError.clear();
    m_liveTextDetail.clear();
    if (!m_liveTextEnabled) {
        m_liveTextState = QStringLiteral("error");
        m_liveTextError = QStringLiteral(
            "Live Text is off. Turn it on in Settings › Language "
            "& Region › Live Text.");
        emit liveTextChanged();
        return;
    }
    if (!QFileInfo(path).isFile()) {
        m_liveTextState = QStringLiteral("error");
        m_liveTextError =
            QStringLiteral("Cannot recognise text: %1 is not a file.")
                .arg(path);
        emit liveTextChanged();
        return;
    }
    m_liveTextExe = trustedPhotosTool(
        {QStringLiteral("tesseract")});
    if (m_liveTextExe.isEmpty()) {
        m_liveTextState = QStringLiteral("error");
        m_liveTextError = GlassLiveText::notInstalledMessage();
        emit liveTextChanged();
        return;
    }
    m_liveTextState = QStringLiteral("running");
    emit liveTextChanged();
    // Stage 1: which languages are really installed?
    m_liveTextStage = QStringLiteral("tesseract --list-langs");
    QProcess* proc = new QProcess(this);
    m_liveTextProc = proc;
    connect(proc, &QProcess::finished, this,
            [this, generation, proc, path](int exitCode,
                                           QProcess::ExitStatus status) {
        if (generation != m_liveTextGeneration) return;
        const QString out = QString::fromUtf8(proc->readAllStandardOutput())
                            + QString::fromUtf8(proc->readAllStandardError());
        if (status != QProcess::NormalExit || exitCode != 0) {
            liveTextFail(generation,
                         QStringLiteral("tesseract --list-langs failed "
                                        "(exit %1): %2")
                             .arg(exitCode)
                             .arg(out.trimmed()));
            return;
        }
        const QStringList installed = GlassLiveText::parseListLangs(out);
        const QString locale = QLocale::system().name();
        m_liveTextLangs = GlassLiveText::chooseLanguages(installed, locale);
        if (m_liveTextLangs.isEmpty()) {
            liveTextFail(generation,
                         GlassLiveText::noLanguageMessage(installed));
            return;
        }
        QString note;
        const QString wanted = GlassLiveText::localeTesseractCode(locale);
        if (!wanted.isEmpty() && !installed.contains(wanted))
            note = QStringLiteral(
                       "The %1 language data for your locale is not "
                       "installed (tesseract-data-%1), so recognition "
                       "used %2 only.")
                       .arg(wanted, m_liveTextLangs.join(QLatin1Char('+')));
        liveTextCleanupProcess();
        // Stage 2: decode off the UI thread. Transcoding to PNG
        // applies EXIF orientation and covers formats leptonica
        // may not read (WebP/GIF); the longest side is capped so
        // a huge photo cannot stall recognition.
        QPointer<PhotosBackend> self(this);
        QThread* worker =
            QThread::create([self, generation, path, note] {
            QImageReader reader(path);
            reader.setAutoTransform(true);
            const bool animated = reader.supportsAnimation()
                                  && reader.imageCount() > 1;
            QImage img = reader.read();
            QString error;
            QString tempPath;
            if (img.isNull()) {
                error = QStringLiteral("Could not decode %1: %2")
                            .arg(QFileInfo(path).fileName(),
                                 reader.errorString());
            } else {
                const int longest = qMax(img.width(), img.height());
                if (longest > 4000)
                    img = img.scaled(4000, 4000, Qt::KeepAspectRatio,
                                     Qt::SmoothTransformation);
                QTemporaryFile temp(
                    QStandardPaths::writableLocation(
                        QStandardPaths::TempLocation)
                    + QStringLiteral("/glass-photos-livetext-XXXXXX.png"));
                temp.setAutoRemove(false);
                if (!temp.open() || !img.save(&temp, "PNG")) {
                    error = QStringLiteral(
                                "Could not prepare %1 for recognition: %2")
                                .arg(QFileInfo(path).fileName(),
                                     temp.errorString());
                    if (!temp.fileName().isEmpty())
                        QFile::remove(temp.fileName());
                } else {
                    tempPath = temp.fileName();
                }
            }
            const QString fullNote =
                animated ? (note.isEmpty()
                                ? QStringLiteral("Animated image — "
                                                 "first frame only.")
                                : note + QStringLiteral(" Animated image "
                                                        "— first frame "
                                                        "only."))
                         : note;
            if (!self) { // backend gone while decoding
                if (!tempPath.isEmpty()) QFile::remove(tempPath);
                return;
            }
            QMetaObject::invokeMethod(
                self,
                [self, generation, error, tempPath, fullNote] {
                    if (!self
                            || generation != self->m_liveTextGeneration) {
                        if (!tempPath.isEmpty()) QFile::remove(tempPath);
                        return;
                    }
                    if (!error.isEmpty()) {
                        self->liveTextFail(generation, error);
                        return;
                    }
                    self->liveTextStartOcr(generation, tempPath, fullNote);
                },
                Qt::QueuedConnection);
            });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start();
    });
    connect(proc, &QProcess::errorOccurred, this,
            [this, generation, proc](QProcess::ProcessError) {
                if (generation != m_liveTextGeneration) return;
                liveTextFail(generation,
                             QStringLiteral("Could not run tesseract: %1")
                                 .arg(proc->errorString()));
            });
    m_liveTextTimeout->start(GlassLiveTextTimeout::timeoutMs(10000));
    proc->setProcessEnvironment(scrubbedEnvironment());
    proc->start(m_liveTextExe, {QStringLiteral("--list-langs")});
}
void PhotosBackend::liveTextStartOcr(int generation,
                                     const QString& imagePath,
                                     const QString& note) {
    m_liveTextTempPath = imagePath;
    // Re-resolve at use: the binary trusted for --list-langs is
    // not assumed still present/trusted for the OCR stage.
    m_liveTextExe = trustedPhotosTool(
        {QStringLiteral("tesseract")});
    if (m_liveTextExe.isEmpty()) {
        liveTextFail(generation,
                     GlassLiveText::notInstalledMessage());
        return;
    }
    m_liveTextStage = QStringLiteral("Live Text recognition");
    QProcess* proc = new QProcess(this);
    m_liveTextProc = proc;
    connect(proc, &QProcess::finished, this,
            [this, generation, proc, note](int exitCode,
                                           QProcess::ExitStatus status) {
        if (generation != m_liveTextGeneration) return;
        const QString out =
            QString::fromUtf8(proc->readAllStandardOutput());
        const QString err =
            QString::fromUtf8(proc->readAllStandardError()).trimmed();
        if (status != QProcess::NormalExit || exitCode != 0) {
            liveTextFail(generation,
                         QStringLiteral("tesseract failed (exit %1)%2")
                             .arg(exitCode)
                             .arg(err.isEmpty()
                                      ? QString()
                                      : QStringLiteral(": ") + err));
            return;
        }
        m_liveTextTimeout->stop();
        liveTextCleanupProcess();
        if (!m_liveTextTempPath.isEmpty())
            QFile::remove(m_liveTextTempPath);
        m_liveTextTempPath.clear();
        m_liveTextState = QStringLiteral("done");
        m_liveTextText = out.trimmed();
        m_liveTextDetail =
            QStringLiteral("Recognised on this computer with "
                           "tesseract · %1")
                .arg(m_liveTextLangs.join(QLatin1Char('+')))
            + (note.isEmpty() ? QString()
                              : QStringLiteral(" ") + note);
        emit liveTextChanged();
    });
    connect(proc, &QProcess::errorOccurred, this,
            [this, generation, proc](QProcess::ProcessError) {
                if (generation != m_liveTextGeneration) return;
                liveTextFail(generation,
                             QStringLiteral("Could not run tesseract: %1")
                                 .arg(proc->errorString()));
            });
    m_liveTextTimeout->start(GlassLiveTextTimeout::timeoutMs(60000));
    proc->setProcessEnvironment(scrubbedEnvironment());
    proc->start(m_liveTextExe,
                {imagePath, QStringLiteral("stdout"),
                 QStringLiteral("-l"),
                 m_liveTextLangs.join(QLatin1Char('+')),
                 QStringLiteral("--psm"), QStringLiteral("3")});
}

// --- Audio descriptions -------------------------------------------
// Settings > Accessibility > Audio descriptions (shared a11y/*):
// opening a photo speaks its embedded EXIF description, or the
// name/date/dimensions/camera the file carries
// (src/audiodescription.h; GPS is never spoken). Speech goes
// through spd-say/espeak like the shell's spoken content; no tool
// installed means an honest false, never a pretend success.
void PhotosBackend::refreshAudioDescriptions() {
    const bool on =
        GlassA11y::readBool(GlassA11y::audioDescriptionsKey(), false);
    if (on == m_audioDescriptions) return;
    m_audioDescriptions = on;
    emit audioDescriptionsChanged();
}
bool PhotosBackend::speakDescription(const QString& path) {
    refreshAudioDescriptions(); // belt-and-braces read on open
    if (!m_audioDescriptions || path.isEmpty()) return false;
    const QString text =
        GlassAudioDescription::spokenText(metadata(path));
    if (text.isEmpty()) return false;
    // Launch failure falls through (batch63, shell twin): a
    // present but broken spd-say must not silence the
    // description while a working espeak is installed.
    for (const QString& tool :
         {QStringLiteral("spd-say"), QStringLiteral("espeak-ng"),
          QStringLiteral("espeak")}) {
        const QString exe = trustedPhotosTool({tool});
        if (exe.isEmpty()) continue;
        QProcess proc;
        proc.setProgram(exe);
        proc.setArguments({text.left(500)});
        proc.setProcessEnvironment(scrubbedEnvironment());
        if (proc.startDetached()) return true;
        qWarning() << "glass-photos: speech tool" << tool
                   << "failed to start, trying next speech tool";
    }
    return false; // no trusted speech tool ran: honest false
}

// --- Duplicates ------------------------------------------------------
// Utilities > Duplicates: exact byte-for-byte copies only
// (src/duplicates.*, SHA-256 after a size-collision pass). The
// scan hashes off the UI thread and can be cancelled; merging a
// group re-hashes every extra against the keeper first, so a
// copy edited after the scan is refused rather than trashed on
// stale evidence. Similar-but-not-identical photos (resized,
// recompressed, edited) are never flagged and the UI says so.
void PhotosBackend::scanDuplicates() {
    if (m_duplicatesState == QStringLiteral("scanning")
            || m_duplicatesState == QStringLiteral("done"))
        return;
    startDuplicateScan();
}
void PhotosBackend::rescanDuplicates() {
    if (m_duplicatesState == QStringLiteral("scanning")) return;
    startDuplicateScan();
}
void PhotosBackend::cancelDuplicates() {
    if (m_duplicatesState != QStringLiteral("scanning")) return;
    if (m_duplicatesCancel) m_duplicatesCancel->store(true);
    ++m_duplicatesGeneration; // the thread's result drops out
    m_duplicatesState = QStringLiteral("idle");
    m_duplicatesDetail.clear();
    emit duplicatesChanged();
}
void PhotosBackend::startDuplicateScan() {
    if (m_all.isEmpty()) refresh(); // first entry before a refresh
    const QStringList paths = m_all;
    const QStringList favourites = m_favourites;
    const int generation = ++m_duplicatesGeneration;
    auto cancel = std::make_shared<std::atomic_bool>(false);
    m_duplicatesCancel = cancel;
    m_duplicatesState = QStringLiteral("scanning");
    m_duplicateGroups.clear();
    m_duplicateExtraCount = 0;
    m_duplicateReclaimable.clear();
    m_duplicatesDetail = paths.isEmpty()
        ? QStringLiteral("No photos in Pictures to scan.")
        : QStringLiteral("Scanning %1 for exact copies…")
              .arg(photosNoun(paths.size()));
    emit duplicatesChanged();
    QPointer<PhotosBackend> self(this);
    QThread* worker = QThread::create([self, generation, paths,
                                       favourites, cancel] {
        const auto result = GlassDuplicates::findExactDuplicates(
            paths, [cancel] { return cancel->load(); });
        const QLocale locale;
        QVariantList groups;
        for (const auto& group : result.groups) {
            const QString keeper =
                GlassDuplicates::suggestedKeeper(group.paths,
                                                 favourites);
            QStringList extras = group.paths;
            extras.removeAll(keeper);
            groups.append(QVariantMap{
                {QStringLiteral("paths"), group.paths},
                {QStringLiteral("keeper"), keeper},
                {QStringLiteral("extras"), extras},
                {QStringLiteral("count"), group.paths.size()},
                {QStringLiteral("sizeLabel"),
                 locale.formattedDataSize(group.sizeBytes)},
                {QStringLiteral("reclaimableLabel"),
                 locale.formattedDataSize(group.reclaimableBytes())}});
        }
        QString detail;
        if (result.scanned == 0)
            detail = QStringLiteral("No photos in Pictures to scan.");
        else if (result.groups.isEmpty())
            detail = QStringLiteral(
                         "Scanned %1. No exact duplicates — resized "
                         "or edited copies aren't flagged.")
                         .arg(photosNoun(result.scanned));
        else
            detail = QStringLiteral(
                         "Scanned %1 · exact copies only (resized or "
                         "edited versions aren't flagged).")
                         .arg(photosNoun(result.scanned));
        if (result.unreadable > 0)
            detail += QStringLiteral(" %1 could not be read and "
                                     "were skipped.")
                          .arg(photosNoun(result.unreadable));
        const QString reclaimable =
            locale.formattedDataSize(result.reclaimableBytes);
        if (!self) return;
        QMetaObject::invokeMethod(
            self,
            [self, generation, groups, detail, reclaimable,
             extraCount = result.extraCount,
             cancelled = result.cancelled] {
                if (!self
                        || generation != self->m_duplicatesGeneration
                        || cancelled)
                    return; // superseded/cancelled: claim nothing
                self->m_duplicatesState = QStringLiteral("done");
                self->m_duplicateGroups = groups;
                self->m_duplicateExtraCount = extraCount;
                self->m_duplicateReclaimable = reclaimable;
                self->m_duplicatesDetail = detail;
                emit self->duplicatesChanged();
            },
            Qt::QueuedConnection);
    });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
}
QVariantMap PhotosBackend::mergeDuplicateGroup(
        const QString& keeper, const QStringList& extrasIn) {
    cancelDuplicates(); // a scan must not land pre-merge results
    QStringList extras = GlassSelection::dedupe(extrasIn);
    extras.removeAll(keeper); // the keeper is never trashed
    auto result = [](int trashed, int failed, int missing,
                     int changedCount, bool transferred,
                     const QStringList& succeeded) {
        return QVariantMap{
            {QStringLiteral("trashed"), trashed},
            {QStringLiteral("failed"), failed},
            {QStringLiteral("missing"), missing},
            {QStringLiteral("changed"), changedCount},
            {QStringLiteral("favouriteTransferred"), transferred},
            {QStringLiteral("succeeded"), succeeded}};
    };
    const QFileInfo keeperInfo(keeper);
    const QString keeperHash = keeperInfo.isFile()
        ? GlassDuplicates::sha256OfFile(keeper, keeperInfo.size())
        : QString();
    if (keeperHash.isEmpty() || extras.isEmpty()) {
        m_status = extras.isEmpty()
            ? QStringLiteral("nothing to merge — no extra copies "
                             "were given.")
            : QStringLiteral("could not merge — the copy to keep "
                             "is missing or unreadable, so nothing "
                             "was trashed.");
        emit changed();
        return result(0, 0, 0, 0, false, {});
    }
    int trashed = 0, failed = 0, missing = 0, changedCount = 0;
    bool favouriteOnTrashed = false;
    QStringList succeeded;
    for (const QString& extra : extras) {
        const QFileInfo info(extra);
        if (!info.isFile()) { ++missing; continue; }
        // Re-prove identity right now: same size and same hash
        // as the keeper. Anything else was edited (or replaced)
        // since the scan and stays exactly where it is.
        if (info.size() != keeperInfo.size()
                || GlassDuplicates::sha256OfFile(extra, info.size())
                       != keeperHash) {
            ++changedCount;
            continue;
        }
        QString trashedPath;
        recordDeleted(extra, false);
        if (QFile::moveToTrash(extra, &trashedPath)) {
            ++trashed;
            succeeded.append(extra);
            if (m_favourites.contains(extra))
                favouriteOnTrashed = true;
            m_favourites.removeAll(extra);
        } else {
            ++failed;
        }
    }
    // macOS merge keeps the metadata: here that is the
    // favourite flag, transferred to the surviving copy.
    const bool transferred = favouriteOnTrashed
        && !m_favourites.contains(keeper);
    if (transferred) m_favourites.append(keeper);
    const bool saved = (trashed == 0 && !transferred)
        || saveFavourites();
    QString message = trashed > 0
        ? QStringLiteral("kept 1 copy and moved %1 to the trash.")
              .arg(trashed == 1 ? QStringLiteral("1 duplicate")
                                 : QStringLiteral("%1 duplicates")
                                       .arg(trashed))
        : QStringLiteral("nothing moved to the trash.");
    if (transferred)
        message += QStringLiteral(
            " The favourite mark moved to the kept copy.");
    if (changedCount > 0)
        message += QStringLiteral(
                       " Kept %1 that changed since the scan.")
                       .arg(photosNoun(changedCount));
    if (failed > 0)
        message += QStringLiteral(
                       " %1 could not be moved — nothing was "
                       "deleted for those.").arg(photosNoun(failed));
    if (missing > 0)
        message += QStringLiteral(" %1 no longer exist(s).")
                       .arg(photosNoun(missing));
    if (!saved)
        message += QStringLiteral(
            " Favourites could not be updated on disk.");
    refresh(); // marks the scan stale; the view rescans
    m_status = message;
    emit changed();
    if (trashed > 0) scanDuplicates();
    return result(trashed, failed, missing, changedCount, transferred,
                  succeeded);
}

// ---- Auto-library: watched roots, tombstones, user locations ----
// Any image saved/downloaded into Pictures, Desktop or Downloads
// (or a subfolder) appears in Library > All Photos by itself:
// initial scan in refresh(), then a QFileSystemWatcher with a
// debounce re-scans on change. Identical copies collapse to one
// entry (Pictures wins); a photo deleted in Photos is tombstoned
// by path+hash so neither it nor an identical copy resurrects.
QStringList PhotosBackend::libraryRoots() const {
    QStringList roots;
    auto add = [&roots](const QString& dir) {
        const QString clean = QDir::cleanPath(dir);
        if (!clean.isEmpty() && !roots.contains(clean))
            roots << clean;
    };
    add(picturesDir());
    QString desktop = QStandardPaths::writableLocation(
        QStandardPaths::DesktopLocation);
    if (desktop.isEmpty())
        desktop = QDir::homePath() + QStringLiteral("/Desktop");
    add(desktop);
    QString downloads = QStandardPaths::writableLocation(
        QStandardPaths::DownloadLocation);
    if (downloads.isEmpty())
        downloads = QDir::homePath() + QStringLiteral("/Downloads");
    add(downloads);
    return roots;
}
void PhotosBackend::watchLibrary() {
    if (!m_libraryWatcher) {
        m_libraryWatcher = new QFileSystemWatcher(this);
        m_libraryDebounce = new QTimer(this);
        m_libraryDebounce->setSingleShot(true);
        m_libraryDebounce->setInterval(450);
        connect(m_libraryDebounce, &QTimer::timeout, this,
                [this] { refresh(); });
        auto kick = [this](const QString&) {
            if (m_libraryDebounce) m_libraryDebounce->start();
        };
        connect(m_libraryWatcher,
                &QFileSystemWatcher::directoryChanged, this, kick);
        connect(m_libraryWatcher,
                &QFileSystemWatcher::fileChanged, this, kick);
    }
    QStringList want;
    for (const QString& root : libraryRoots()) {
        if (!QDir(root).exists()) continue;
        want << root;
        QDirIterator it(root, QDir::Dirs | QDir::NoDotAndDotDot,
                        QDirIterator::Subdirectories);
        while (it.hasNext() && want.size() < 512) want << it.next();
    }
    const QStringList have = m_libraryWatcher->directories();
    for (const QString& dir : have)
        if (!want.contains(dir)) m_libraryWatcher->removePath(dir);
    for (const QString& dir : want)
        if (!have.contains(dir)) m_libraryWatcher->addPath(dir);
}
static QString tombstonesFile() {
    return QStandardPaths::writableLocation(
               QStandardPaths::AppConfigLocation)
        + QStringLiteral("/deleted-photos.json");
}
void PhotosBackend::loadTombstones() {
    QByteArray raw;
    readBoundedStoreFile(tombstonesFile(), &raw);
    m_tombstones = GlassAutoLibrary::parseTombstones(raw);
}
bool PhotosBackend::saveTombstones() {
    return writePrivateStore(
        tombstonesFile(),
        GlassAutoLibrary::serializeTombstones(m_tombstones));
}
void PhotosBackend::recordDeleted(const QString& path, bool withHash) {
    const QFileInfo info(path);
    GlassAutoLibrary::Tombstone stone;
    stone.path = path;
    if (withHash && info.isFile())
        stone.hash = GlassDuplicates::sha256OfFile(path, info.size());
    if (m_tombstones.size()
            < GlassAutoLibrary::kMaxTombstones
        && (!GlassAutoLibrary::isTombstoned(m_tombstones, stone.path,
                                        stone.hash)
        || !stone.hash.isEmpty())) {
        m_tombstones << stone;
        saveTombstones();
    }
}
static QString userLocationsFile() {
    return QStandardPaths::writableLocation(
               QStandardPaths::AppConfigLocation)
        + QStringLiteral("/photo-locations.json");
}
void PhotosBackend::loadUserLocations() {
    QByteArray raw;
    readBoundedStoreFile(userLocationsFile(), &raw);
    m_userLocations = GlassAutoLibrary::parseUserLocations(raw);
}
bool PhotosBackend::saveUserLocations() {
    return writePrivateStore(
        userLocationsFile(),
        GlassAutoLibrary::serializeUserLocations(m_userLocations));
}
QVariantMap PhotosBackend::photoLocation(const QString& path) const {
    const auto it = m_userLocations.constFind(path);
    if (it != m_userLocations.constEnd())
        return {{QStringLiteral("latitude"), it->latitude},
                {QStringLiteral("longitude"), it->longitude},
                {QStringLiteral("label"), it->label.isEmpty()
                     ? GlassPlaces::formatCoordinates(it->latitude,
                                                      it->longitude)
                     : it->label},
                {QStringLiteral("source"), QStringLiteral("user")}};
    const QVariantMap exif = GlassExif::readExif(path);
    if (exif.contains(QStringLiteral("latitude"))) {
        const double lat =
            exif.value(QStringLiteral("latitude")).toDouble();
        const double lon =
            exif.value(QStringLiteral("longitude")).toDouble();
        if (GlassPlaces::usable(lat, lon))
            return {{QStringLiteral("latitude"), lat},
                    {QStringLiteral("longitude"), lon},
                    {QStringLiteral("label"),
                     GlassPlaces::formatCoordinates(lat, lon)},
                    {QStringLiteral("source"),
                     QStringLiteral("exif")}};
    }
    return {};
}
bool PhotosBackend::setPhotoLocation(const QString& path, double lat,
                                     double lon,
                                     const QString& label) {
    if (path.isEmpty() || !GlassPlaces::usable(lat, lon)) {
        m_status = QStringLiteral(
            "That location isn't usable — pick a place or a pin "
            "on the map.");
        emit changed();
        return false;
    }
    if (!m_userLocations.contains(path)
        && m_userLocations.size()
               >= GlassAutoLibrary::kMaxUserLocations) {
        m_status = QStringLiteral(
            "Too many added locations to save another one.");
        emit changed();
        return false;
    }
    const auto before = m_userLocations;
    m_userLocations.insert(
        path, {lat, lon,
               GlassAutoLibrary::cleanLocationLabel(label)});
    if (!saveUserLocations()) {
        m_userLocations = before;
        m_status = QStringLiteral(
            "Could not save the location — nothing was changed.");
        emit changed();
        return false;
    }
    rebuildPlaces();
    if (m_mapViewSet) refreshMapTiles();
    m_status = QStringLiteral("Location saved for %1.")
                   .arg(QFileInfo(path).fileName());
    emit changed();
    emit mapChanged();
    return true;
}
bool PhotosBackend::clearPhotoLocation(const QString& path) {
    if (!m_userLocations.contains(path)) return false;
    const auto before = m_userLocations;
    m_userLocations.remove(path);
    if (!saveUserLocations()) {
        m_userLocations = before;
        m_status = QStringLiteral(
            "Could not remove the location — nothing was changed.");
        emit changed();
        return false;
    }
    rebuildPlaces();
    if (m_mapViewSet) refreshMapTiles();
    m_status = QStringLiteral("Added location removed from %1.")
                   .arg(QFileInfo(path).fileName());
    emit changed();
    emit mapChanged();
    return true;
}

// ---- Map: tiles, pins, place search ------------------------------
void PhotosBackend::setMapEnabled(bool on) {
    if (m_mapEnabled == on) return;
    m_mapEnabled = on;
    QSettings settings(QStringLiteral("glassos"),
                       QStringLiteral("glass-photos"));
    settings.setValue(QStringLiteral("mapEnabled"), on);
    if (on && m_mapViewSet) refreshMapTiles();
    if (!on) { m_mapTiles.clear(); m_mapNote.clear(); }
    emit mapChanged();
}
void PhotosBackend::setMapView(double lat, double lon, int zoom,
                               int width, int height) {
    width = qBound(1, width, 2560);
    height = qBound(1, height, 1600);
    zoom = GlassAutoLibrary::clampZoom(zoom);
    if (!GlassPlaces::usable(lat, lon)
        && !(lat == 0 && lon == 0))
        return;
    const bool same = m_mapViewSet && qAbs(lat - m_mapLat) < 1e-9
        && qAbs(lon - m_mapLon) < 1e-9 && zoom == m_mapZoom
        && width == m_mapWidth && height == m_mapHeight;
    if (same) return;
    const bool centreMoved = !m_mapViewSet
        || qAbs(lat - m_mapLat) > 1e-6
        || qAbs(lon - m_mapLon) > 1e-6 || zoom != m_mapZoom;
    m_mapViewSet = true;
    m_mapLat = lat; m_mapLon = lon; m_mapZoom = zoom;
    m_mapWidth = width; m_mapHeight = height;
    if (centreMoved) m_tileFailed.clear();
    refreshMapTiles();
    emit mapChanged();
}
void PhotosBackend::retryMap() {
    if (!m_mapViewSet) return;
    m_tileFailed.clear();
    refreshMapTiles();
    emit mapChanged();
}
QVariantMap PhotosBackend::mapLatLonAt(double x, double y) const {
    if (!m_mapViewSet) return {};
    const QPointF centre = GlassAutoLibrary::worldPixel(
        m_mapLat, m_mapLon, m_mapZoom);
    double lat = 0, lon = 0;
    GlassAutoLibrary::latLonForWorldPixel(
        centre.x() + (x - m_mapWidth / 2.0),
        centre.y() + (y - m_mapHeight / 2.0), m_mapZoom, lat, lon);
    return {{QStringLiteral("latitude"), lat},
            {QStringLiteral("longitude"), lon},
            {QStringLiteral("label"),
             GlassPlaces::formatCoordinates(lat, lon)}};
}
static QString mapCacheDir() {
    const QString dir = QStandardPaths::writableLocation(
                            QStandardPaths::CacheLocation)
        + QStringLiteral("/map-tiles");
    QDir().mkpath(dir);
    return dir;
}
void PhotosBackend::refreshMapTiles() {
    m_mapPins = GlassAutoLibrary::clusterPins(
        m_places, m_mapLat, m_mapLon, m_mapZoom,
        m_mapWidth, m_mapHeight);
    if (!m_mapEnabled) {
        m_mapTiles.clear();
        m_mapNote = QStringLiteral(
            "Map is off — turn on Map to load map tiles. "
            "Pins still show photo locations.");
        return;
    }
    const QVector<GlassAutoLibrary::Tile> tiles =
        GlassAutoLibrary::tilesFor(m_mapLat, m_mapLon, m_mapZoom,
                                   m_mapWidth, m_mapHeight);
    QVariantList laidOut;
    int missing = 0, failed = 0;
    for (const GlassAutoLibrary::Tile& t : tiles) {
        const QString key =
            GlassAutoLibrary::tileCachePath(t.z, t.x, t.y);
        const QString path = mapCacheDir() + QLatin1Char('/') + key;
        bool usable = false;
        {
            QFile f(path);
            if (QFileInfo(path).isFile()
                && f.open(QIODevice::ReadOnly))
                usable = GlassAutoLibrary::isPng(f.read(24));
        }
        if (!usable) {
            ++missing;
            if (m_tileFailed.contains(key)) ++failed;
            else if (!m_tileFetching.contains(key)
                     && m_tileFetching.size() < 6) {
                m_tileFetching.insert(key);
                if (!m_net) m_net = new QNetworkAccessManager(this);
                QNetworkRequest req{QUrl(
                    GlassAutoLibrary::tileUrl(t.z, t.x, t.y))};
                req.setHeader(QNetworkRequest::UserAgentHeader,
                    QStringLiteral("VisionOS-Photos/0.1 "
                        "(org.glassos.Photos; OpenStreetMap "
                        "tile client)"));
                req.setTransferTimeout(15000);
                QNetworkReply* reply = m_net->get(req);
                // Security batch406: abort as soon as the tile
                // passes the 2 MiB store cap instead of buffering
                // an unbounded remote body and only then checking
                // body.size() (up to 6 tiles fetch concurrently).
                connect(reply, &QNetworkReply::downloadProgress,
                        reply, [reply](qint64 received, qint64) {
                    if (received > 2 * 1024 * 1024) {
                        reply->setProperty("glassTileTooLarge", true);
                        reply->abort();
                    }
                });
                connect(reply, &QNetworkReply::finished, this,
                        [this, reply, key] {
                    reply->deleteLater();
                    m_tileFetching.remove(key);
                    const int status = reply->attribute(
                        QNetworkRequest::HttpStatusCodeAttribute)
                        .toInt();
                    const QByteArray body =
                        reply->error() == QNetworkReply::NoError
                            && !reply->property("glassTileTooLarge")
                                   .toBool()
                            ? reply->readAll() : QByteArray();
                    bool stored = false;
                    if (reply->error() == QNetworkReply::NoError
                        && status == 200 && body.size() > 0
                        && body.size() <= 2 * 1024 * 1024
                        && GlassAutoLibrary::isPng(body)) {
                        const QString path = mapCacheDir()
                            + QLatin1Char('/') + key;
                        QDir().mkpath(
                            QFileInfo(path).absolutePath());
                        QSaveFile f(path);
                        if (f.open(QIODevice::WriteOnly)
                            && f.write(body) == body.size())
                            stored = f.commit();
                    }
                    if (!stored) m_tileFailed.insert(key);
                    if (m_mapViewSet) {
                        refreshMapTiles();
                        emit mapChanged();
                    }
                });
            }
        }
        laidOut << QVariantMap{
            {QStringLiteral("source"),
             usable ? QUrl::fromLocalFile(path).toString()
                    : QString()},
            {QStringLiteral("left"), t.left},
            {QStringLiteral("top"), t.top},
            {QStringLiteral("ready"), usable}};
    }
    m_mapTiles = laidOut;
    if (tiles.isEmpty())
        m_mapNote = QStringLiteral("No map for these coordinates.");
    else if (failed > 0 && failed == missing)
        m_mapNote = QStringLiteral(
            "Map tiles couldn't be loaded — you may be offline. "
            "Pins and coordinates are still exact.");
    else if (failed > 0)
        m_mapNote = QStringLiteral(
            "Some map tiles couldn't be loaded — you may be "
            "offline.");
    else
        m_mapNote.clear();
}
void PhotosBackend::searchPlaces(const QString& query) {
    const QString q = query.trimmed();
    const int generation = ++m_placeSearchGeneration;
    if (q.isEmpty()) {
        m_placeResults.clear();
        m_placeSearchState = QStringLiteral("idle");
        emit placeSearchChanged();
        return;
    }
    m_placeSearchState = QStringLiteral("searching");
    emit placeSearchChanged();
    if (!m_net) m_net = new QNetworkAccessManager(this);
    QUrl url(QStringLiteral(
        "https://nominatim.openstreetmap.org/search"));
    QUrlQuery queryItems;
    queryItems.addQueryItem(QStringLiteral("q"), q);
    queryItems.addQueryItem(QStringLiteral("format"),
                            QStringLiteral("jsonv2"));
    queryItems.addQueryItem(QStringLiteral("limit"),
                            QStringLiteral("8"));
    url.setQuery(queryItems);
    QNetworkRequest req{url};
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral(
        "VisionOS-Photos/0.1 (org.glassos.Photos; place search)"));
    req.setTransferTimeout(15000);
    QNetworkReply* reply = m_net->get(req);
    // Security batch406: abort an oversize place-search body
    // while it streams (1 MiB cap, matching parsePlaceSearch)
    // instead of readAll()ing it unbounded on finish.
    connect(reply, &QNetworkReply::downloadProgress, reply,
            [reply](qint64 received, qint64) {
        if (received > 1024 * 1024) {
            reply->setProperty("glassPlaceTooLarge", true);
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, generation] {
        reply->deleteLater();
        if (generation != m_placeSearchGeneration) return;
        const int status = reply->attribute(
            QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError
            || reply->property("glassPlaceTooLarge").toBool()
            || status != 200) {
            m_placeResults.clear();
            m_placeSearchState = QStringLiteral("error");
        } else {
            m_placeResults = GlassAutoLibrary::parsePlaceSearch(
                reply->readAll());
            m_placeSearchState = m_placeResults.isEmpty()
                ? QStringLiteral("empty")
                : QStringLiteral("done");
        }
        emit placeSearchChanged();
    });
}
