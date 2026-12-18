#include "mpris.h"
#include "backend.h"
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QFileInfo>
#include <QUrl>

namespace {
const QString kObjectPath = QStringLiteral("/org/mpris/MediaPlayer2");
const QString kPlayerIface = QStringLiteral("org.mpris.MediaPlayer2.Player");
// Stable per-track object path for mpris:trackid / SetPosition checks.
QString trackIdFor(const QString& path) {
    return QStringLiteral("/org/glassos/Music/track/t%1")
        .arg(QString::number(qHash(path), 16));
}
} // namespace

MprisRootAdaptor::MprisRootAdaptor(MusicBackend* backend)
    : QDBusAbstractAdaptor(backend), m_backend(backend) {}
QStringList MprisRootAdaptor::supportedMimeTypes() const {
    return {QStringLiteral("audio/mpeg"), QStringLiteral("audio/flac"),
            QStringLiteral("audio/ogg"), QStringLiteral("audio/opus"),
            QStringLiteral("audio/mp4"), QStringLiteral("audio/x-m4a"),
            QStringLiteral("audio/wav"), QStringLiteral("audio/x-wav"),
            QStringLiteral("audio/aac")};
}
void MprisRootAdaptor::Raise() { emit m_backend->raiseRequested(); }
void MprisRootAdaptor::Quit() { QCoreApplication::quit(); }

MprisPlayerAdaptor::MprisPlayerAdaptor(MusicBackend* backend)
    : QDBusAbstractAdaptor(backend), m_backend(backend) {}
QString MprisPlayerAdaptor::playbackStatus() const {
    const QString s = m_backend->playbackState();
    if (s == QStringLiteral("playing")) return QStringLiteral("Playing");
    if (s == QStringLiteral("paused")) return QStringLiteral("Paused");
    return QStringLiteral("Stopped");
}
QString MprisPlayerAdaptor::loopStatus() const {
    // Only None/Track exist here; Playlist looping is not offered.
    return m_backend->repeatOne() ? QStringLiteral("Track")
                                  : QStringLiteral("None");
}
void MprisPlayerAdaptor::setLoopStatus(const QString& status) {
    m_backend->setRepeatOne(status == QStringLiteral("Track"));
}
double MprisPlayerAdaptor::rate() const { return m_backend->playbackRate(); }
void MprisPlayerAdaptor::setRate(double rate) {
    m_backend->setPlaybackRate(qBound(minimumRate(), rate, maximumRate()));
}
bool MprisPlayerAdaptor::shuffle() const { return m_backend->shuffle(); }
void MprisPlayerAdaptor::setShuffle(bool shuffle) {
    m_backend->setShuffle(shuffle);
}
QVariantMap MprisPlayerAdaptor::metadata() const {
    QVariantMap md;
    const QString path = m_backend->currentPath();
    if (path.isEmpty()) return md;
    const QVariantMap facts = m_backend->trackFacts(path);
    // Embedded tags win over the filename guess, same as the UI.
    const QString title = !m_backend->metaTitle().isEmpty()
        ? m_backend->metaTitle()
        : facts.value(QStringLiteral("title")).toString();
    const QString artist = !m_backend->metaArtist().isEmpty()
        ? m_backend->metaArtist()
        : facts.value(QStringLiteral("artist")).toString();
    const QString album = !m_backend->metaAlbum().isEmpty()
        ? m_backend->metaAlbum()
        : facts.value(QStringLiteral("album")).toString();
    md[QStringLiteral("mpris:trackid")] =
        QVariant::fromValue(QDBusObjectPath(trackIdFor(path)));
    if (m_backend->durationMs() > 0)
        md[QStringLiteral("mpris:length")] = m_backend->durationMs() * 1000;
    if (!title.isEmpty()) md[QStringLiteral("xesam:title")] = title;
    if (!artist.isEmpty())
        md[QStringLiteral("xesam:artist")] = QStringList{artist};
    if (!album.isEmpty()) md[QStringLiteral("xesam:album")] = album;
    md[QStringLiteral("xesam:url")] =
        QUrl::fromLocalFile(path).toString();
    return md;
}
double MprisPlayerAdaptor::volume() const {
    return m_backend->muted() ? 0.0 : m_backend->volume();
}
void MprisPlayerAdaptor::setVolume(double volume) {
    m_backend->setVolume(qBound(0.0, volume, 1.0));
    if (volume > 0.0) m_backend->setMuted(false);
}
qint64 MprisPlayerAdaptor::position() const {
    return m_backend->positionMs() * 1000;
}
bool MprisPlayerAdaptor::canGoNext() const {
    return !m_backend->currentPath().isEmpty()
        || !m_backend->queue().isEmpty();
}
bool MprisPlayerAdaptor::canGoPrevious() const {
    return !m_backend->currentPath().isEmpty();
}
bool MprisPlayerAdaptor::canPlay() const {
    return !m_backend->currentPath().isEmpty()
        || !m_backend->queue().isEmpty();
}
bool MprisPlayerAdaptor::canPause() const { return m_backend->playing(); }
bool MprisPlayerAdaptor::canSeek() const { return m_backend->seekable(); }
void MprisPlayerAdaptor::Next() { m_backend->next(); }
void MprisPlayerAdaptor::Previous() { m_backend->previous(); }
void MprisPlayerAdaptor::Pause() { m_backend->pause(); }
void MprisPlayerAdaptor::PlayPause() { m_backend->togglePlayPause(); }
void MprisPlayerAdaptor::Stop() { m_backend->stop(); }
void MprisPlayerAdaptor::Play() {
    if (!m_backend->playing()) m_backend->togglePlayPause();
}
void MprisPlayerAdaptor::Seek(qint64 offsetUs) {
    if (!canSeek()) return;
    m_backend->seek(m_backend->positionMs() + offsetUs / 1000);
}
void MprisPlayerAdaptor::SetPosition(const QDBusObjectPath& trackId,
                                     qint64 positionUs) {
    // Spec: ignore if the track changed under the caller.
    if (trackId.path() != trackIdFor(m_backend->currentPath())) return;
    if (!canSeek()) return;
    m_backend->seek(positionUs / 1000);
}
void MprisPlayerAdaptor::OpenUri(const QString& uri) {
    const QUrl url(uri);
    if (!url.isLocalFile()) return; // file:// only, as advertised
    const QString path = url.toLocalFile();
    if (QFileInfo::exists(path)) m_backend->playTrack(path);
}

MprisPublisher::MprisPublisher(MusicBackend* backend)
    : QObject(backend), m_backend(backend) {
    // Adaptors parent to the backend so ExportAdaptors finds them.
    new MprisRootAdaptor(backend);
    m_playerAdaptor = new MprisPlayerAdaptor(backend);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return; // no session bus: stay unpublished
    if (!bus.registerObject(kObjectPath, backend,
                            QDBusConnection::ExportAdaptors))
        return;
    m_service = QStringLiteral("org.mpris.MediaPlayer2.glassmusic");
    if (!bus.registerService(m_service)) {
        // Another instance owns the plain name; the spec's fallback is
        // a per-instance suffix so both stay reachable.
        m_service += QStringLiteral(".instance%1")
                         .arg(QCoreApplication::applicationPid());
        if (!bus.registerService(m_service)) {
            bus.unregisterObject(kObjectPath);
            m_service.clear();
            return;
        }
    }
    m_available = true;
}
void MprisPublisher::publishPlayerChanged() {
    if (!m_available) return;
    QVariantMap changed;
    changed[QStringLiteral("PlaybackStatus")] =
        m_playerAdaptor->playbackStatus();
    changed[QStringLiteral("LoopStatus")] = m_playerAdaptor->loopStatus();
    changed[QStringLiteral("Rate")] = m_playerAdaptor->rate();
    changed[QStringLiteral("Shuffle")] = m_playerAdaptor->shuffle();
    changed[QStringLiteral("Metadata")] = m_playerAdaptor->metadata();
    changed[QStringLiteral("Volume")] = m_playerAdaptor->volume();
    changed[QStringLiteral("CanGoNext")] = m_playerAdaptor->canGoNext();
    changed[QStringLiteral("CanGoPrevious")] =
        m_playerAdaptor->canGoPrevious();
    changed[QStringLiteral("CanPlay")] = m_playerAdaptor->canPlay();
    changed[QStringLiteral("CanPause")] = m_playerAdaptor->canPause();
    changed[QStringLiteral("CanSeek")] = m_playerAdaptor->canSeek();
    QDBusMessage msg = QDBusMessage::createSignal(
        kObjectPath, QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("PropertiesChanged"));
    msg << kPlayerIface << changed << QStringList();
    QDBusConnection::sessionBus().send(msg);
}
void MprisPublisher::publishSeeked(qint64 positionMs) {
    if (!m_available) return;
    emit m_playerAdaptor->Seeked(positionMs * 1000);
}
