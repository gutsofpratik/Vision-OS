#include "mpris.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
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
            &MprisController::refresh);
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
    QDBusInterface dbus(QStringLiteral("org.freedesktop.DBus"),
                        QStringLiteral("/org/freedesktop/DBus"),
                        QStringLiteral("org.freedesktop.DBus"), bus);
    QDBusPendingCall call = dbus.asyncCall(QStringLiteral("ListNames"));
    auto* watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher* w) {
                w->deleteLater();
                QDBusPendingReply<QStringList> reply = *w;
                if (reply.isError())
                    return;
                QStringList found;
                for (const QString& name : reply.value())
                    if (name.startsWith(kPrefix))
                        found << name;
                // Drop vanished players, query new + known alike so
                // a missed PropertiesChanged cannot go stale.
                for (auto it = m_players.begin(); it != m_players.end();) {
                    if (!found.contains(it.key()))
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

void MprisController::onPropertiesChanged() {
    // Players emit PropertiesChanged in bursts (position ticks,
    // metadata + status + Can* in one go). Each refresh() is a
    // ListNames plus two GetAll per player, so coalesce a burst
    // into one re-read 150 ms after the first event instead of
    // one full re-read per signal. Not restarted per event: a
    // chatty player cannot starve the update forever.
    if (!m_refreshTimer->isActive())
        m_refreshTimer->start(150);
}

void MprisController::queryPlayer(const QString& service) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    for (const QString& iface : {kPlayerIface, kRootIface}) {
        QDBusInterface props(service, kPath, kPropsIface, bus);
        QDBusPendingCall call =
            props.asyncCall(QStringLiteral("GetAll"), iface);
        auto* watcher = new QDBusPendingCallWatcher(call, this);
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
    p.loaded = true;
    p.status = props.value(QStringLiteral("PlaybackStatus")).toString();
    p.canPlay = props.value(QStringLiteral("CanPlay")).toBool();
    p.canPause = props.value(QStringLiteral("CanPause")).toBool();
    p.canNext = props.value(QStringLiteral("CanGoNext")).toBool();
    p.canPrev = props.value(QStringLiteral("CanGoPrevious")).toBool();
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
    p.title = metaString(meta, QStringLiteral("xesam:title"));
    p.album = metaString(meta, QStringLiteral("xesam:album"));
    p.artUrl = metaString(meta, QStringLiteral("mpris:artUrl"));
    // xesam:artist is a string list (as); tolerate a plain string.
    const QVariant artist = meta.value(QStringLiteral("xesam:artist"));
    p.artist = artist.typeId() == QMetaType::QStringList
                   ? artist.toStringList().join(QStringLiteral(", "))
                   : artist.toString();
    reselect();
}

void MprisController::applyIdentity(const QString& service,
                                    const QVariantMap& props) {
    Player& p = m_players[service];
    p.identity = props.value(QStringLiteral("Identity")).toString();
    if (service == m_current)
        emit changed();
}

void MprisController::reselect() {
    QString best;
    int bestRank = 3;
    QStringList services = m_players.keys();
    services.sort(); // deterministic tie-break
    for (const QString& service : services) {
        const Player& p = m_players.value(service);
        if (!p.loaded)
            continue; // never select a player we have not heard from
        const int rank = statusRank(p.status);
        if (rank < bestRank
            || (rank == bestRank && service == m_current)) {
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
    QDBusInterface player(m_current, kPath, kPlayerIface,
                          QDBusConnection::sessionBus());
    player.asyncCall(method);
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

QString MprisController::title() const {
    return available() ? m_players.value(m_current).title : QString();
}
QString MprisController::artist() const {
    return available() ? m_players.value(m_current).artist : QString();
}
QString MprisController::album() const {
    return available() ? m_players.value(m_current).album : QString();
}
QString MprisController::artUrl() const {
    return available() ? m_players.value(m_current).artUrl : QString();
}
QString MprisController::playbackStatus() const {
    return available() ? m_players.value(m_current).status : QString();
}
QString MprisController::playerName() const {
    if (!available())
        return QString();
    const QString identity = m_players.value(m_current).identity;
    return identity.isEmpty() ? m_current.mid(kPrefix.size()) : identity;
}
bool MprisController::canPlayPause() const {
    if (!available())
        return false;
    const Player& p = m_players.value(m_current);
    return p.canPlay || p.canPause;
}
bool MprisController::canNext() const {
    return available() && m_players.value(m_current).canNext;
}
bool MprisController::canPrev() const {
    return available() && m_players.value(m_current).canPrev;
}
