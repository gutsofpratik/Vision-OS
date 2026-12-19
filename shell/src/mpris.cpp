#include "mpris.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QSet>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QTimer>
#include <QVariantMap>

namespace {
const QString kPrefix = QStringLiteral("org.mpris.MediaPlayer2.");
const QString kPath = QStringLiteral("/org/mpris/MediaPlayer2");
const QString kPlayerIface = QStringLiteral("org.mpris.MediaPlayer2.Player");
const QString kRootIface = QStringLiteral("org.mpris.MediaPlayer2");
const QString kPropsIface = QStringLiteral("org.freedesktop.DBus.Properties");

int statusRank(const QString& s) {
    if (s == QLatin1String("Playing")) return 0;
    if (s == QLatin1String("Paused")) return 1;
    return 2; // Stopped / unknown
}
QString metaString(const QVariantMap& meta, const QString& key) {
    return meta.value(key).toString();
}
} // namespace

MprisController::MprisController(QObject* parent) : QObject(parent) {
    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setSingleShot(true);
    m_refreshTimer->setInterval(350);
    connect(m_refreshTimer, &QTimer::timeout, this,
            &MprisController::refreshKnown);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return; // available stays false; UI shows Nothing playing
    bus.connect(QStringLiteral("org.freedesktop.DBus"),
                QStringLiteral("/org/freedesktop/DBus"),
                QStringLiteral("org.freedesktop.DBus"),
                QStringLiteral("NameOwnerChanged"), this,
                SLOT(onNameOwnerChanged(QString,QString,QString)));
    // Any player's PropertiesChanged re-reads the known set (players
    // are few; the slot cannot see which service sent it without
    // matching on sender, and a re-read is idempotent).
    bus.connect(QString(), kPath, kPropsIface,
                QStringLiteral("PropertiesChanged"), this,
                SLOT(onPropertiesChanged()));
    refresh();
}

void MprisController::refresh() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        if (!m_players.isEmpty() || !m_current.isEmpty()) {
            m_players.clear();
            m_current.clear();
            emit changed();
        }
        return;
    }
    // Bare message, not QDBusInterface: no introspection
    // round-trip for a call whose signature we already know.
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("/org/freedesktop/DBus"),
        QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("ListNames"));
    auto* watcher = new QDBusPendingCallWatcher(
        bus.asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher* w) {
                w->deleteLater();
                QDBusPendingReply<QStringList> reply = *w;
                if (reply.isError())
                    return;
                const QStringList names = reply.value();
                QStringList found;
                QSet<QString> foundSet;
                for (const QString& name : names)
                    if (name.startsWith(kPrefix)) {
                        found << name;
                        foundSet.insert(name);
                    }
                // Drop vanished players, query new + known alike so
                // a missed PropertiesChanged cannot go stale.
                for (auto it = m_players.begin(); it != m_players.end();) {
                    if (!foundSet.contains(it.key()))
                        it = m_players.erase(it);
                    else
                        ++it;
                }
                for (const QString& service : found) {
                    if (!m_players.contains(service))
                        m_players.insert(service, Player{});
                    queryPlayer(service);
                }
                reselect();
            });
}

void MprisController::onNameOwnerChanged(const QString& name,
                                         const QString&,
                                         const QString& newOwner) {
    if (!name.startsWith(kPrefix))
        return;
    if (newOwner.isEmpty()) {
        if (m_players.remove(name) > 0)
            reselect();
    } else {
        if (!m_players.contains(name))
            m_players.insert(name, Player{});
        queryPlayer(name);
    }
}

void MprisController::refreshKnown() {
    // PropertiesChanged / post-transport settle: the player set
    // itself cannot have changed without NameOwnerChanged (which
    // adds/removes directly), so re-reading known players is
    // enough -- ListNames on every burst was a full bus scan to
    // rediscover the same names. refresh() (ListNames) stays for
    // startup and explicit QML calls.
    if (m_players.isEmpty()) return;
    const QStringList services = m_players.keys();
    for (const QString& service : services)
        queryPlayer(service);
}

void MprisController::onPropertiesChanged() {
    // Players emit PropertiesChanged in bursts (metadata +
    // status + Can* in one go). Coalesce a burst into one
    // known-player re-read 150 ms after the first event instead
    // of one per signal. Not restarted per event: a chatty
    // player cannot starve the update forever.
    if (!m_refreshTimer->isActive())
        m_refreshTimer->start(150);
}

void MprisController::queryPlayer(const QString& service) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    for (const QString& iface : {kPlayerIface, kRootIface}) {
        QDBusMessage msg = QDBusMessage::createMethodCall(
            service, kPath, kPropsIface, QStringLiteral("GetAll"));
        msg << iface;
        auto* watcher = new QDBusPendingCallWatcher(
            bus.asyncCall(msg), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
                [this, service, iface](QDBusPendingCallWatcher* w) {
                    w->deleteLater();
                    if (!m_players.contains(service))
                        return; // vanished while querying
                    QDBusPendingReply<QVariantMap> reply = *w;
                    if (reply.isError()) {
                        // Player iface unreadable = not a usable
                        // player; drop it rather than show a ghost.
                        if (iface == kPlayerIface) {
                            m_players.remove(service);
                            reselect();
                        }
                        return;
                    }
                    if (iface == kPlayerIface)
                        applyPlayerProps(service, reply.value());
                    else
                        applyIdentity(service, reply.value());
                });
    }
}

void MprisController::applyPlayerProps(const QString& service,
                                       const QVariantMap& props) {
    Player& p = m_players[service];
    const QString status =
        props.value(QStringLiteral("PlaybackStatus")).toString();
    const bool canPlay = props.value(QStringLiteral("CanPlay")).toBool();
    const bool canPause = props.value(QStringLiteral("CanPause")).toBool();
    const bool canNext = props.value(QStringLiteral("CanGoNext")).toBool();
    const bool canPrev =
        props.value(QStringLiteral("CanGoPrevious")).toBool();
    // Metadata is a nested a{sv}: QtDBus leaves it as a QDBusArgument
    // inside the GetAll map (toMap() on it is empty -- verified with a
    // fake QA player), so demarshal explicitly.
    QVariantMap meta;
    const QVariant metaVar = props.value(QStringLiteral("Metadata"));
    if (metaVar.canConvert<QDBusArgument>()) {
        QDBusArgument arg = metaVar.value<QDBusArgument>();
        arg >> meta;
    } else {
        meta = metaVar.toMap();
    }
    const QString title = metaString(meta, QStringLiteral("xesam:title"));
    const QString album = metaString(meta, QStringLiteral("xesam:album"));
    const QString artUrl = metaString(meta, QStringLiteral("mpris:artUrl"));
    // xesam:artist is a string list (as); tolerate a plain string.
    const QVariant artistVar = meta.value(QStringLiteral("xesam:artist"));
    const QString artist = artistVar.typeId() == QMetaType::QStringList
                   ? artistVar.toStringList().join(QStringLiteral(", "))
                   : artistVar.toString();
    // Volume/position-adjacent bursts re-read identical props:
    // reselect() emits changed() into every Now Playing binding,
    // so an unchanged player must not emit at all.
    if (p.loaded && p.status == status && p.canPlay == canPlay
        && p.canPause == canPause && p.canNext == canNext
        && p.canPrev == canPrev && p.title == title
        && p.album == album && p.artUrl == artUrl
        && p.artist == artist)
        return;
    p.loaded = true;
    p.status = status;
    p.canPlay = canPlay; p.canPause = canPause;
    p.canNext = canNext; p.canPrev = canPrev;
    p.title = title; p.album = album;
    p.artUrl = artUrl; p.artist = artist;
    reselect();
}

void MprisController::applyIdentity(const QString& service,
                                    const QVariantMap& props) {
    Player& p = m_players[service];
    const QString identity =
        props.value(QStringLiteral("Identity")).toString();
    if (p.identity == identity) return;
    p.identity = identity;
    if (service == m_current)
        emit changed();
}

void MprisController::reselect() {
    // No keys()+sort() allocation per re-read: one hash walk with
    // the same deterministic tie-break (current player wins a
    // tie, else the lexicographically first service).
    QString best;
    int bestRank = 3;
    for (auto it = m_players.constBegin(); it != m_players.constEnd();
         ++it) {
        const Player& p = it.value();
        if (!p.loaded)
            continue; // never select a player we have not heard from
        const int rank = statusRank(p.status);
        const QString& service = it.key();
        if (rank < bestRank
            || (rank == bestRank && service == m_current)
            || (rank == bestRank && best != m_current
                && service < best)) {
            best = service;
            bestRank = rank;
        }
    }
    m_current = best;
    emit changed(); // fields may have changed even if selection held
}

void MprisController::callPlayer(const QString& method) {
    if (m_current.isEmpty())
        return;
    QDBusConnection::sessionBus().asyncCall(
        QDBusMessage::createMethodCall(m_current, kPath,
                                       kPlayerIface, method));
    // PropertiesChanged should follow; re-read anyway in case the
    // player is quiet, so the card never shows a stale status.
    m_refreshTimer->start();
}

void MprisController::playPause() {
    if (canPlayPause())
        callPlayer(QStringLiteral("PlayPause"));
}
void MprisController::next() {
    if (canNext())
        callPlayer(QStringLiteral("Next"));
}
void MprisController::previous() {
    if (canPrev())
        callPlayer(QStringLiteral("Previous"));
}

const MprisController::Player* MprisController::currentPlayer() const {
    // m_players.value() copied the whole Player (five strings)
    // on every binding read; find() hands out the stored one.
    if (m_current.isEmpty()) return nullptr;
    const auto it = m_players.constFind(m_current);
    return it == m_players.constEnd() ? nullptr : &it.value();
}
QString MprisController::title() const {
    const Player* p = currentPlayer();
    return p ? p->title : QString();
}
QString MprisController::artist() const {
    const Player* p = currentPlayer();
    return p ? p->artist : QString();
}
QString MprisController::album() const {
    const Player* p = currentPlayer();
    return p ? p->album : QString();
}
QString MprisController::artUrl() const {
    const Player* p = currentPlayer();
    return p ? p->artUrl : QString();
}
QString MprisController::playbackStatus() const {
    const Player* p = currentPlayer();
    return p ? p->status : QString();
}
QString MprisController::playerName() const {
    const Player* p = currentPlayer();
    if (!p)
        return QString();
    return p->identity.isEmpty() ? m_current.mid(kPrefix.size())
                                 : p->identity;
}
bool MprisController::canPlayPause() const {
    const Player* p = currentPlayer();
    return p && (p->canPlay || p->canPause);
}
bool MprisController::canNext() const {
    const Player* p = currentPlayer();
    return p && p->canNext;
}
bool MprisController::canPrev() const {
    const Player* p = currentPlayer();
    return p && p->canPrev;
}
