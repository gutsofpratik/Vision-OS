#include "mpris.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QFileInfo>
#include <QHostAddress>
#include <QSet>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QTimer>
#include <QUrl>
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

// Player metadata is untrusted input (security batch441): any
// session-bus client can own an org.mpris.MediaPlayer2.* name,
// and a browser republishes web-page media metadata over MPRIS.
// Nothing a player sends may make the shell fetch a loopback/LAN
// URL or decode an arbitrary local file as cover art, and the
// text the card shows is bounded and cannot bidi-spoof itself.
// The cleaned text keeps literal '<'/'>' (real titles contain
// them), so every QML consumer must render it Text.PlainText:
// AutoText would parse a title's <img src=...> markup and
// fetch it, re-opening the loopback fetch blocked for artUrl
// (security batch701; ControlCentre Now Playing is PlainText).
constexpr int kMaxMetaChars = 256;
constexpr int kMaxPlayers = 32;
QString cleanMetaText(const QString& raw) {
    QString out;
    out.reserve(qMin(raw.size(), kMaxMetaChars));
    bool pendingSpace = false;
    for (QChar c : raw) {
        const ushort u = c.unicode();
        if (u < 0x20 || (u >= 0x7F && u <= 0x9F) || u == 0x061C
            || u == 0x200B || u == 0x200E || u == 0x200F
            || (u >= 0x202A && u <= 0x202E)
            || (u >= 0x2066 && u <= 0x2069) || u == 0x2060
            || u == 0xFEFF)
            continue; // control / bidi / zero-width spoofing
        if (c.isSpace()) { pendingSpace = !out.isEmpty(); continue; }
        if (pendingSpace) { out += QLatin1Char(' '); pendingSpace = false; }
        out += c;
        if (out.size() >= kMaxMetaChars) break;
    }
    if (out.size() > kMaxMetaChars) out.truncate(kMaxMetaChars);
    if (!out.isEmpty() && out.back().isHighSurrogate()) out.chop(1);
    return out;
}
QString snapStatus(const QString& raw) {
    for (const char* known : {"Playing", "Paused", "Stopped"})
        if (raw == QLatin1String(known))
            return QString::fromLatin1(known);
    return QString();
}
bool ipv4IsPrivate(quint32 ip) {
    const quint32 a = ip >> 24, b = (ip >> 16) & 0xFF;
    return a == 0 || a == 10 || a == 127 || a >= 240
        || (a == 100 && b >= 64 && b <= 127)      // CGNAT
        || (a == 169 && b == 254)                 // link-local
        || (a == 172 && b >= 16 && b <= 31)       // private
        || (a == 192 && b == 168)                 // private
        || (a == 192 && b == 0) || (a == 198 && (b == 18 || b == 19))
        || (a == 198 && b == 51) || (a == 203 && b == 0);
}
// inet_aton spellings (127.1, 2130706433, 0x7f000001, 0177.0.0.1)
// are loopback too, whatever QUrl made of the host text.
bool numericIpv4(const QString& host, quint32& ip) {
    const QStringList parts = host.split(QLatin1Char('.'));
    if (parts.isEmpty() || parts.size() > 4) return false;
    quint64 values[4] = {0, 0, 0, 0};
    for (int i = 0; i < parts.size(); ++i) {
        bool ok = false;
        values[i] = parts[i].toULongLong(&ok, 0);
        if (!ok) return false;
    }
    const int n = parts.size();
    for (int i = 0; i < n - 1; ++i)
        if (values[i] > 0xFF) return false;
    const quint64 lastMax = (quint64(1) << (8 * (5 - n))) - 1;
    if (values[n - 1] > lastMax) return false;
    quint32 addr = 0;
    for (int i = 0; i < n - 1; ++i)
        addr |= quint32(values[i]) << (24 - 8 * i);
    addr |= quint32(values[n - 1]);
    ip = addr;
    return true;
}
bool hostIsPrivate(const QString& rawHost) {
    QString host = rawHost.toLower();
    while (host.endsWith(QLatin1Char('.'))) host.chop(1);
    if (host.isEmpty() || host == QStringLiteral("localhost")
        || host.endsWith(QStringLiteral(".localhost"))
        || host.endsWith(QStringLiteral(".local"))
        || host.endsWith(QStringLiteral(".internal"))
        || (!host.contains(QLatin1Char('.'))
            && !host.contains(QLatin1Char(':'))))
        return true; // single-label names are intranet names
    quint32 ip4 = 0;
    if (numericIpv4(host, ip4)) return ipv4IsPrivate(ip4);
    const QHostAddress addr(host);
    if (addr.isNull()) return false; // a public DNS name
    if (addr.protocol() == QAbstractSocket::IPv4Protocol)
        return ipv4IsPrivate(addr.toIPv4Address());
    bool mapped = false;
    const quint32 mapped4 = addr.toIPv4Address(&mapped);
    if (mapped) return ipv4IsPrivate(mapped4);
    const Q_IPV6ADDR v6 = addr.toIPv6Address();
    return addr.isLoopback() || addr.isLinkLocal()
        || (v6[0] & 0xFE) == 0xFC // fc00::/7 unique-local
        || addr.isSiteLocal() || addr.isMulticast()
        || addr.isBroadcast() || addr.isNull()
        || host.startsWith(QStringLiteral("2001:db8:"));
}
// "" = show the music-note fallback, never fetch/decode it.
// http(s) public art (Spotify et al.) and a real local cover
// file keep working; everything else a player names is refused.
// (A public name can still resolve privately via hostile DNS --
// the Image fetch itself cannot be pinned from here; refusing
// every literal/name form a player can aim at this machine or
// the LAN is the part the shell controls.)
QString safeArtUrl(const QString& raw) {
    const QString text = raw.trimmed();
    if (text.isEmpty() || text.size() > 2048) return QString();
    const QUrl url(text);
    if (!url.isValid() || !url.userInfo().isEmpty())
        return QString();
    const QString scheme = url.scheme().toLower();
    if (scheme == QStringLiteral("http")
        || scheme == QStringLiteral("https")) {
        if (hostIsPrivate(url.host())) return QString();
        return url.toString();
    }
    if (scheme == QStringLiteral("file")) {
        const QString host = url.host().toLower();
        if (!host.isEmpty() && host != QStringLiteral("localhost"))
            return QString();
        const QFileInfo info(url.toLocalFile());
        static const QSet<QString> imageExt = {
            QStringLiteral("png"), QStringLiteral("jpg"),
            QStringLiteral("jpeg"), QStringLiteral("webp"),
            QStringLiteral("gif"), QStringLiteral("bmp"),
            QStringLiteral("avif")};
        if (!imageExt.contains(info.suffix().toLower())
            || !info.isFile() || info.size() <= 0
            || info.size() > 16 * 1024 * 1024)
            return QString();
        return url.toString();
    }
    return QString();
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
    // Startup stagger (Dec 26 2026 compat): the ctor
    // runs inside engine.load(); a full bus ListNames
    // there competed with first paint/input. NameOwner
    // signals above catch players starting meanwhile;
    // the initial sweep lands after the desktop is live.
    QTimer::singleShot(4000, this, [this] { refresh(); });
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
                    if (!m_players.contains(service)
                            && m_players.size() >= kMaxPlayers)
                        continue;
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
        if (!m_players.contains(name)
                && m_players.size() >= kMaxPlayers)
            return;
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
    if (!m_players.contains(service)
            && m_players.size() >= kMaxPlayers)
        return; // fake-player flood cannot grow the map
    Player& p = m_players[service];
    const QString status = snapStatus(
        props.value(QStringLiteral("PlaybackStatus")).toString());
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
    const QString title = cleanMetaText(
        metaString(meta, QStringLiteral("xesam:title")));
    const QString album = cleanMetaText(
        metaString(meta, QStringLiteral("xesam:album")));
    const QString artUrl = safeArtUrl(
        metaString(meta, QStringLiteral("mpris:artUrl")));
    // xesam:artist is a string list (as); tolerate a plain string.
    // Bound the list before joining so a player cannot make the
    // shell build a megabyte artist string to throw away.
    const QVariant artistVar = meta.value(QStringLiteral("xesam:artist"));
    QString artist;
    if (artistVar.typeId() == QMetaType::QStringList) {
        QStringList cleaned;
        for (const QString& one : artistVar.toStringList()) {
            if (cleaned.size() >= 8) break;
            const QString c = cleanMetaText(one);
            if (!c.isEmpty()) cleaned << c;
        }
        artist = cleanMetaText(cleaned.join(QStringLiteral(", ")));
    } else {
        artist = cleanMetaText(artistVar.toString());
    }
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
    if (!m_players.contains(service)) return;
    Player& p = m_players[service];
    const QString identity = cleanMetaText(
        props.value(QStringLiteral("Identity")).toString());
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
    return p->identity.isEmpty()
        ? cleanMetaText(m_current.mid(kPrefix.size()))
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
