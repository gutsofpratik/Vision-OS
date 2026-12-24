#include "trayhost.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QFile>
#include <QFileInfo>
#include <memory>

// Caps (security batch 10 LOW): the menu registrar caps at 128;
// tray items each cost 5 match rules + a delegate in the bar, so
// cap tighter -- 32 total, 4 paths per owning service.
static constexpr int kMaxTrayItems = 32;
static constexpr int kMaxTrayItemsPerService = 4;
static constexpr int kMaxTrayString = 128;
// Batch 15 MEDIUM: the self-claimed Title shown in the tooltip is
// capped well under the provenance, and the authenticated exe
// path gets its own (larger) budget -- neither may push the
// other out of the tooltip.
static constexpr int kMaxTrayTitleInTooltip = 48;
static constexpr int kMaxTrayExePath = 256;
// Batch 15 LOW: property fetches are named Gets (never GetAll --
// its a{sv} demarshal materialises IconPixmap a(iiay) and every
// other property a malicious item invents) with an explicit
// timeout, so one item cannot blow shell memory or park a fetch
// round for the 25 s bus default.
static constexpr int kTrayFetchTimeoutMs = 5000;

// Self-claimed strings (Title/Id/IconName) are bounded and stripped
// of control characters: an unbounded or newline-bearing Title
// must not be able to cover the bar or forge tooltip lines.
static QString cleanTrayString(const QString& in,
                               int max = kMaxTrayString) {
    QString out;
    out.reserve(qMin(in.size(), max));
    for (const QChar c : in) {
        if (out.size() >= max) break;
        out += c.isPrint() ? c : QLatin1Char(' ');
    }
    return out.trimmed();
}

// System-indicator glyphs are reserved for the shell's own right
// cluster (MenuBar.qml: vpn/focus/wifi/bluetooth/sound/battery/
// mic/camera + lock/shield privacy states, search/control-centre/
// nearby/power). A tray item asking for one -- in Vision name,
// freedesktop -symbolic name, or a variant (wifi-off, battery-low,
// network-wireless-*) -- renders the generic app glyph instead, so
// no same-uid app can park an indistinguishable fake system
// indicator beside the real ones.
//
// Batch 371: the reservation list had gone stale against
// MenuBar.qml's right cluster -- Widgets, Display, Now Playing
// (music), Accessibility, Stage Manager, Screen Mirroring,
// Backup, fast-user (user) and the clock item (clock/hourglass)
// glyphs were all impersonable, as were identical-glyph aliases
// (collections/stage render the exact widgets SVG, display the
// exact mirror SVG, alarm the exact clock SVG -- md5-identical
// vendored files) and their freedesktop target names.
// Batch 17 MEDIUM: the check must run on the RESOLVED glyph, not
// the requested name. Rendering resolves through IconMap.js
// aliases, so "bell" drew the exact notifications glyph, "key"
// dialog-password, "lightning"/"plug" battery-full-charging,
// "mute" audio-volume-muted, "night" the weather-clear-night SVG
// the Focus indicator uses, "video" camera-video, "record"
// media-record, "power" system-shutdown, "nearby" airdrop and
// "control-centre"/"search"/"gear" the shell glyphs -- none of
// which the old name-only list caught. Resolve Vision alias ->
// IconMap target first (table below: every IconMap entry whose
// target is a reserved system glyph and whose own name is not
// already reserved; keep in sync with apps/glass-ui/qml/
// IconMap.js), then judge the target. Direct freedesktop target
// names (notifications-symbolic, audio-volume-muted, ...) are
// judged as themselves.
static QString resolvedTrayGlyph(const QString& icon) {
    QString name = icon.toLower();
    if (name.endsWith(QLatin1String("-symbolic")))
        name.chop(9);
    static const struct { const char* alias; const char* target; }
    kAliases[] = {
        {"bell", "notifications"},
        {"bell-off", "notifications-disabled"},
        {"control-centre", "gnome-control-center"},
        {"gear", "preferences-system"},
        {"gear-six", "preferences-system"},
        {"key", "dialog-password"},
        {"lightning", "battery-full-charging"},
        {"mute", "audio-volume-muted"},
        {"nearby", "airdrop"},
        {"night", "weather-clear-night"},
        {"plug", "battery-full-charging"},
        {"power", "system-shutdown"},
        {"record", "media-record"},
        {"screenshot", "camera-photo"},
        {"search", "system-search"},
        {"video", "camera-video"},
        {"widgets", "view-grid"},
        {"collections", "view-grid"},
        {"stage", "view-grid"},
        {"display", "video-display"},
        {"mirror", "video-display"},
        {"music", "audio-x-generic"},
        {"accessibility", "preferences-desktop-accessibility"},
        {"backup", "document-save"},
        {"user", "avatar-default"},
        {"clock", "alarm"},
        {"alarm", "alarm"},
        {"hourglass", "workspacelistentryicon-hourglass"},
    };
    for (const auto& a : kAliases)
        if (name == QLatin1String(a.alias))
            return QString::fromLatin1(a.target);
    return name;
}

static bool isReservedSystemGlyph(const QString& icon) {
    // Judge both the requested name (Vision names like "vpn"/
    // "focus"/"wifi-off" are reserved as names) and its resolved
    // IconMap target (aliases + direct freedesktop names).
    QString name = icon.toLower();
    if (name.endsWith(QLatin1String("-symbolic")))
        name.chop(9);
    const QString glyph = resolvedTrayGlyph(icon);
    static const char* const kReservedExact[] = {
        "vpn", "lock", "unlock", "shield", "focus", "privacy",
        "capslock", "airplane", "airplane-mode", "warning",
        "dialog-password", "dialog-warning", "security-high",
        "security-medium", "security-low", "changes-allow",
        "system-lock-screen", "input-keyboard-capslock",
        "notifications", "notifications-disabled",
        "weather-clear-night", "camera-photo", "camera-video",
        "media-record", "system-shutdown", "airdrop",
        "gnome-control-center", "system-search",
        "preferences-system",
        "widgets", "collections", "stage", "display", "mirror",
        "music", "accessibility", "backup", "user", "clock",
        "alarm", "hourglass", "view-grid", "video-display",
        "audio-x-generic", "preferences-desktop-accessibility",
        "document-save", "avatar-default",
        "workspacelistentryicon-hourglass",
    };
    static const char* const kReservedPrefix[] = {
        "wifi", "network-wireless", "network-vpn", "battery",
        "bluetooth", "mic", "audio-input-microphone", "camera",
        "sound", "audio-volume", "lock-", "shield-",
        "notifications-", "security-",
    };
    for (const QString& candidate : {name, glyph}) {
        for (const char* exact : kReservedExact)
            if (candidate == QLatin1String(exact)) return true;
        for (const char* prefix : kReservedPrefix)
            if (candidate.startsWith(QLatin1String(prefix)))
                return true;
    }
    return false;
}

static QString sanitizeTrayIcon(const QString& raw) {
    const QString icon = cleanTrayString(raw);
    if (icon.isEmpty() || isReservedSystemGlyph(icon))
        return QStringLiteral("app-window");
    return icon;
}

// Status is stored and compared, so it gets the same bounding as
// Title/Id/IconName (batch 15 LOW: it was stored uncapped). The
// spec defines exactly three values; anything else -- including
// an unbounded string -- is not a status the bar can act on and
// normalises to Active.
static QString sanitizeTrayStatus(const QString& raw) {
    const QString status = cleanTrayString(raw, 32);
    if (status == QLatin1String("Passive")
        || status == QLatin1String("NeedsAttention"))
        return status;
    return QStringLiteral("Active");
}

// Tooltip / appName from authenticated provenance (batch 15
// MEDIUM). Provenance comes FIRST and is never truncated: the
// full exe path (a basename alone lets ~/glass-shell pose as the
// shell) plus the verified service name, then the self-claimed
// Title capped at kMaxTrayTitleInTooltip -- a long or forged
// title ("Wi-Fi — glass-shell ...") can neither forge the
// provenance nor push it past a truncation limit.
static void refreshProvenance(QVariantMap& item) {
    const QString service =
        item.value(QStringLiteral("service")).toString();
    const QString exe = item.value(QStringLiteral("ownerExe")).toString();
    const QString title = item.value(QStringLiteral("title")).toString();
    const QString id = item.value(QStringLiteral("id")).toString();
    const bool wellKnown = !service.startsWith(QLatin1Char(':'));
    QString provenance = exe;
    if (wellKnown && !service.isEmpty())
        provenance = provenance.isEmpty() ? service
            : provenance + QStringLiteral(" (") + service
                  + QLatin1Char(')');
    else if (provenance.isEmpty() && !service.isEmpty())
        provenance = service; // bus-authenticated unique name
    const QString claim = !title.isEmpty() ? title : id;
    item[QStringLiteral("appName")] = !provenance.isEmpty() ? provenance
        : !claim.isEmpty() ? claim : QStringLiteral("Tray item");
    QString tip = provenance;
    if (!claim.isEmpty() && claim != provenance) {
        if (!tip.isEmpty()) tip += QStringLiteral(" — ");
        tip += claim.left(kMaxTrayTitleInTooltip);
    }
    if (tip.isEmpty()) tip = QStringLiteral("Tray item");
    // No overall length cap: provenance must survive whole. The
    // parts are already bounded (exe/service/title caps above);
    // this pass only strips control characters.
    item[QStringLiteral("tooltip")] = cleanTrayString(tip, tip.size());
}

TrayHost::TrayHost(QObject* parent) : QObject(parent) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;
    bus.registerObject(QStringLiteral("/StatusNotifierWatcher"), this,
                       QDBusConnection::ExportAllSlots
                       | QDBusConnection::ExportAllSignals
                       | QDBusConnection::ExportAllProperties);
    // Claim watcher + host names only if free (KDE may own them;
    // then its tray still works and we simply render nothing).
    if (bus.registerService(QStringLiteral("org.kde.StatusNotifierWatcher"))) {
        m_ownsWatcher = true;
        bus.registerService(QStringLiteral("org.kde.StatusNotifierHost-glass"));
        m_hostRegistered = true;
    }
    // Watch each registered service by name. An empty watched
    // service watches NOTHING (verified live: a well-known-name
    // item survived its name being released), so the old
    // QDBusServiceWatcher(QString(), ...) never removed any item
    // on unregister. registerItem adds the service (+ owner) to
    // the watched list; pruneItems drops names nothing uses.
    // Owner-change is watched too (batch 17 INFO): if a well-known
    // name transfers to a different connection, the item bound to
    // the old authenticated owner is removed instead of lingering
    // under provenance the new owner never earned.
    m_watcher = new QDBusServiceWatcher(
        QString(), bus,
        QDBusServiceWatcher::WatchForUnregistration
                 | QDBusServiceWatcher::WatchForOwnerChange,
        this);
    connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered,
            this, [this](const QString& service) {
                pruneItems(service, QString());
            });
    connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged,
            this, [this](const QString& service,
                         const QString& /*oldOwner*/,
                         const QString& newOwner) {
                if (!newOwner.isEmpty())
                    pruneItems(service, newOwner);
            });
}

void TrayHost::pruneItems(const QString& service,
                          const QString& keepOwner) {
    bool any = false;
    for (auto it = m_byKey.begin(); it != m_byKey.end();) {
        const QString keyService =
            it.key().section(QLatin1Char('\n'), 0, 0);
        const bool match = keyService == service
            && (keepOwner.isEmpty()
                || it->value(QStringLiteral("ownerService"))
                           .toString() != keepOwner);
        if (match) {
            const QString path = it.key().section(QLatin1Char('\n'), 1);
            // Disconnect before erasing: re-registering the
            // same service+path later must not stack a second
            // set of match rules on top of these (batch 10 LOW).
            disconnectItem(service, path);
            m_fetchInFlight.remove(it.key());
            m_fetchDirty.remove(it.key());
            // In-flight completions from this registration now
            // mismatch (no generation) and write nothing, even
            // if the same service+path re-registers first.
            m_generation.remove(it.key());
            m_registered.removeAll(service + path);
            emit StatusNotifierItemUnregistered(service + path);
            it = m_byKey.erase(it); any = true;
        } else ++it;
    }
    if (any) rebuild();
    // Stop watching names no remaining item references, so the
    // watched list stays bounded by the item caps.
    if (m_watcher) {
        for (const QString& watched : m_watcher->watchedServices()) {
            bool used = false;
            for (auto it = m_byKey.constBegin();
                 it != m_byKey.constEnd() && !used; ++it)
                used = it.key().section(QLatin1Char('\n'), 0, 0)
                           == watched
                    || it->value(QStringLiteral("ownerService"))
                               .toString() == watched;
            if (!used) m_watcher->removeWatchedService(watched);
        }
    }
}

void TrayHost::disconnectItem(const QString& service, const QString& path) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    for (const char* sig : {"NewIcon", "NewTitle", "NewToolTip",
                            "NewAttentionIcon"})
        bus.disconnect(service, path,
                       QStringLiteral("org.kde.StatusNotifierItem"),
                       QLatin1String(sig), this, SLOT(onItemChanged()));
    bus.disconnect(service, path,
                   QStringLiteral("org.kde.StatusNotifierItem"),
                   QStringLiteral("NewStatus"), this,
                   SLOT(onItemStatusChanged(QString)));
}

void TrayHost::RegisterStatusNotifierHost(const QString&) {
    // We are watcher+host combined: hostRegistered is true only
    // when we actually claimed the watcher name (ctor). A foreign
    // caller must not flip IsStatusNotifierHostRegistered true
    // while another watcher owns the name and we render nothing.
    if (m_ownsWatcher && !m_hostRegistered) {
        m_hostRegistered = true;
        emit StatusNotifierHostRegistered();
        emit changed();
    }
}

void TrayHost::RegisterStatusNotifierItem(const QString& serviceOrPath) {
    // Provenance starts at registration: the caller is the
    // bus-authenticated unique name, never a payload claim. No
    // D-Bus caller (QML/in-process) -> no registration.
    const QString caller = calledFromDBus() ? message().service()
                                            : QString();
    if (caller.isEmpty()) return;
    const QDBusMessage msg = message();
    setDelayedReply(true);
    auto reply = [msg](bool ok) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.send(ok ? msg.createReply()
                    : msg.createErrorReply(
                          QStringLiteral("org.freedesktop.DBus.Error.AccessDenied"),
                          QStringLiteral("StatusNotifierItem registration refused")));
    };
    // Spec: argument is either a service name (item at
    // /StatusNotifierItem) or an object path on the caller's bus
    // name. The path form is inherently the caller's own item.
    if (serviceOrPath.startsWith(QLatin1Char('/'))) {
        if (QDBusObjectPath(serviceOrPath).path().isEmpty()
            || serviceOrPath.size() > 256) { reply(false); return; }
        reply(registerItem(caller, serviceOrPath, caller));
        return;
    }
    if (serviceOrPath.isEmpty() || serviceOrPath == caller) {
        reply(registerItem(caller,
                           QStringLiteral("/StatusNotifierItem"), caller));
        return;
    }
    // Service-name form: accept only a name the caller provably
    // owns (apps register their org.kde.StatusNotifierItem-* name).
    // A foreign name is refused -- otherwise Activate would be
    // dispatched to a victim that never asked for a tray item,
    // under provenance the registrant chose.
    if (serviceOrPath.size() > 255) { reply(false); return; }
    QDBusMessage query = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("/org/freedesktop/DBus"),
        QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("GetNameOwner"));
    query << serviceOrPath;
    auto* watcher = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(query, 2000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, serviceOrPath, caller, reply] {
        watcher->deleteLater();
        const bool owned = !watcher->isError()
            && watcher->reply().arguments().value(0).toString() == caller;
        reply(owned && registerItem(
                  serviceOrPath,
                  QStringLiteral("/StatusNotifierItem"), caller));
    });
}

bool TrayHost::registerItem(const QString& service, const QString& path,
                            const QString& caller) {
    const QString key = service + QLatin1Char('\n') + path;
    if (!m_byKey.contains(key)) {
        if (m_byKey.size() >= kMaxTrayItems) return false;
        int perService = 0;
        for (auto it = m_byKey.constBegin(); it != m_byKey.constEnd(); ++it)
            if (it.key().section(QLatin1Char('\n'), 0, 0) == service)
                ++perService;
        if (perService >= kMaxTrayItemsPerService) return false;
        QVariantMap item{{"service", service}, {"path", path},
                         {"title", QString()}, {"icon", QStringLiteral("app-window")},
                         {"status", QStringLiteral("Active")},
                         {"ownerService", caller}};
        refreshProvenance(item);
        const quint64 generation = ++m_nextGeneration;
        m_generation.insert(key, generation);
        m_byKey.insert(key, item);
        if (m_watcher) {
            m_watcher->addWatchedService(service);
            if (!caller.isEmpty() && caller != service)
                m_watcher->addWatchedService(caller);
        }
        m_registered << service + path;
        emit StatusNotifierItemRegistered(service + path);
        // Live updates: the item's own change signals. Connected
        // once per key and disconnected on unregister, so
        // re-registration never stacks duplicate deliveries.
        QDBusConnection bus = QDBusConnection::sessionBus();
        for (const char* sig : {"NewIcon", "NewTitle", "NewToolTip",
                                "NewAttentionIcon"})
            bus.connect(service, path,
                        QStringLiteral("org.kde.StatusNotifierItem"),
                        QLatin1String(sig), this, SLOT(onItemChanged()));
        bus.connect(service, path,
                    QStringLiteral("org.kde.StatusNotifierItem"),
                    QStringLiteral("NewStatus"), this,
                    SLOT(onItemStatusChanged(QString)));
        rebuild();
        resolveOwner(key, caller, generation);
    }
    fetchItem(service, path);
    return true;
}

void TrayHost::resolveOwner(const QString& key, const QString& caller,
                            quint64 generation) {
    // Peer credentials from the bus daemon itself: the sender
    // cannot forge its pid in the payload (same idiom as the
    // menu registrar's withAuthenticatedSender).
    QDBusMessage query = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("/org/freedesktop/DBus"),
        QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("GetConnectionUnixProcessID"));
    query << caller;
    auto* watcher = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(query, 2000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, key, caller, generation] {
        watcher->deleteLater();
        // Generation + owner check (batch 15 LOW): if this item
        // unregistered and the same service+path re-registered
        // under a new owner while the resolve was in flight, the
        // old owner's pid/exe must not land on the new item.
        const auto it = m_byKey.constFind(key);
        if (watcher->isError() || it == m_byKey.constEnd()
            || m_generation.value(key) != generation
            || it->value(QStringLiteral("ownerService")).toString()
                   != caller)
            return;
        const int pid = int(watcher->reply().arguments().value(0).toUInt());
        if (pid <= 0) return;
        // Full exe path, never the basename (batch 15 MEDIUM):
        // ~/NetworkManager must not read as the system service.
        QString exe = QFile::symLinkTarget(
            QStringLiteral("/proc/%1/exe").arg(pid));
        if (exe.size() > kMaxTrayExePath) {
            // Elide the middle, keeping the leading directories
            // (where it lives) and the basename (what it claims).
            const QString base = QFileInfo(exe).fileName();
            exe = exe.left(120) + QStringLiteral("…/")
                + base.right(kMaxTrayExePath - 122);
        }
        QVariantMap item = m_byKey.value(key);
        item[QStringLiteral("ownerPid")] = pid;
        if (!exe.isEmpty())
            item[QStringLiteral("ownerExe")] =
                cleanTrayString(exe, kMaxTrayExePath);
        refreshProvenance(item);
        m_byKey.insert(key, item);
        rebuild();
    });
}

void TrayHost::fetchItem(const QString& service, const QString& path) {
    const QString key = service + QLatin1Char('\n') + path;
    const auto existing = m_byKey.constFind(key);
    if (existing == m_byKey.constEnd()) return;
    if (m_fetchInFlight.contains(key)) {
        m_fetchDirty.insert(key);
        return;
    }
    // Capture the registration this round belongs to (batch 15
    // LOW): a completion that lands after unregister +
    // re-register of the same service+path must not write the old
    // owner's properties into the new item, nor clear the new
    // registration's in-flight/dirty markers.
    const quint64 generation = m_generation.value(key);
    const QString ownerService =
        existing->value(QStringLiteral("ownerService")).toString();
    m_fetchInFlight.insert(key);
    // Named Gets only, never GetAll (batch 15 LOW): GetAll's a{sv}
    // demarshal materialises IconPixmap a(iiay) and any other
    // property the item invents, so a malicious item could blow
    // shell memory on every dirty refetch. IconPixmap is never
    // fetched; pixmap-only items still register and activate with
    // the generic glyph. Each Get carries an explicit timeout.
    // A property the item does not implement errors on its own
    // Get and is treated as absent (several are optional in the
    // spec); only a round where every Get fails keeps the old
    // snapshot, as a GetAll error did.
    struct FetchRound {
        int remaining = 0;
        int succeeded = 0;
        QVariantMap props;
    };
    auto round = std::make_shared<FetchRound>();
    static const char* const kProps[] = {"Title", "Id", "IconName",
                                         "Status", "Menu"};
    // Fetch from the authenticated owner connection, not the
    // well-known name (batch 17 INFO): provenance and target are
    // then the same connection by construction, and a name
    // transfer cannot redirect fetches to a new owner.
    const QString target = ownerService.isEmpty() ? service
                                                  : ownerService;
    for (const char* propName : kProps) {
        ++round->remaining;
        QDBusMessage msg = QDBusMessage::createMethodCall(
            target, path,
            QStringLiteral("org.freedesktop.DBus.Properties"),
            QStringLiteral("Get"));
        msg << QStringLiteral("org.kde.StatusNotifierItem")
            << QLatin1String(propName);
        auto* watcher = new QDBusPendingCallWatcher(
            QDBusConnection::sessionBus().asyncCall(
                msg, kTrayFetchTimeoutMs),
            this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
                [this, watcher, service, path, key, generation,
                 ownerService, round,
                 prop = QString::fromLatin1(propName)] {
            watcher->deleteLater();
            if (!watcher->isError()) {
                // Get replies with a variant (v); unwrap it.
                QVariant value =
                    watcher->reply().arguments().value(0);
                if (value.canConvert<QDBusVariant>())
                    value = value.value<QDBusVariant>().variant();
                round->props.insert(prop, value);
                ++round->succeeded;
            }
            if (--round->remaining > 0) return;
            if (m_generation.value(key) != generation)
                return; // stale round; new registration owns markers
            m_fetchInFlight.remove(key);
            const bool dirty = m_fetchDirty.remove(key);
            const auto it = m_byKey.constFind(key);
            if (round->succeeded > 0 && it != m_byKey.constEnd()
                && it->value(QStringLiteral("ownerService"))
                           .toString() == ownerService) {
                const QVariantMap& props = round->props;
                QVariantMap item = it.value();
                // Batch 18 LOW: only overwrite fields whose Get
                // succeeded this round. A flaky Status Get must
                // not flip Passive -> Active (sanitize default)
                // and surface a hidden item, nor a failed
                // IconName/Menu/Title Get blank the prior value.
                if (props.contains(QStringLiteral("Title")))
                    item[QStringLiteral("title")] = cleanTrayString(
                        props.value(QStringLiteral("Title"))
                            .toString());
                if (props.contains(QStringLiteral("Id")))
                    item[QStringLiteral("id")] = cleanTrayString(
                        props.value(QStringLiteral("Id")).toString());
                if (props.contains(QStringLiteral("IconName")))
                    item[QStringLiteral("icon")] = sanitizeTrayIcon(
                        props.value(QStringLiteral("IconName"))
                            .toString());
                if (props.contains(QStringLiteral("Status")))
                    item[QStringLiteral("status")] =
                        sanitizeTrayStatus(
                            props.value(QStringLiteral("Status"))
                                .toString());
                if (props.contains(QStringLiteral("Menu"))) {
                    const QString menuPath =
                        props.value(QStringLiteral("Menu"))
                            .value<QDBusObjectPath>().path();
                    item[QStringLiteral("menuPath")] =
                        menuPath.size() <= 256
                            && !QDBusObjectPath(menuPath).path()
                                    .isEmpty()
                            ? menuPath : QString();
                }
                refreshProvenance(item);
                m_byKey.insert(key, item);
                rebuild();
            }
            if (dirty) fetchItem(service, path);
        });
    }
}

void TrayHost::rebuild() {
    m_items.clear();
    for (auto it = m_byKey.constBegin(); it != m_byKey.constEnd(); ++it)
        if (it.value().value(QStringLiteral("status")).toString()
            != QLatin1String("Passive"))
            m_items << it.value();
    emit changed();
}

static void callItem(const QString& service, const QString& path,
                     const QString& method, const QVariantList& args) {
    QDBusMessage msg = QDBusMessage::createMethodCall(
        service, path, QStringLiteral("org.kde.StatusNotifierItem"), method);
    msg.setArguments(args);
    QDBusConnection::sessionBus().asyncCall(msg);
}
// Dispatch only to items that actually registered (and passed
// provenance): a stale delegate must not Activate an arbitrary
// service/path pair. Dispatch goes to the authenticated owner
// connection (batch 17 INFO), not the well-known name, so a name
// transfer cannot redirect clicks to a new owner.
static QString dispatchTarget(const QHash<QString, QVariantMap>& byKey,
                              const QString& s, const QString& p) {
    const auto it = byKey.constFind(s + QLatin1Char('\n') + p);
    if (it == byKey.constEnd()) return QString();
    const QString owner =
        it->value(QStringLiteral("ownerService")).toString();
    return owner.isEmpty() ? s : owner;
}
void TrayHost::activate(const QString& s, const QString& p, int x, int y) {
    const QString target = dispatchTarget(m_byKey, s, p);
    if (!target.isEmpty())
        callItem(target, p, QStringLiteral("Activate"), {x, y});
}
void TrayHost::secondaryActivate(const QString& s, const QString& p,
                                 int x, int y) {
    const QString target = dispatchTarget(m_byKey, s, p);
    if (!target.isEmpty())
        callItem(target, p, QStringLiteral("SecondaryActivate"), {x, y});
}
void TrayHost::scroll(const QString& s, const QString& p, int delta,
                      const QString& orientation) {
    const QString target = dispatchTarget(m_byKey, s, p);
    if (!target.isEmpty())
        callItem(target, p, QStringLiteral("Scroll"), {delta, orientation});
}

// Batch 17 LOW: live updates for well-known-name items. Such an
// item is keyed by its well-known service name, but the change
// signal's sender is the owner's UNIQUE name, so fetching by
// message().service() missed the key and NewIcon/NewTitle/
// NewStatus silently never applied (stale title/icon/status,
// Passive never hid the item). Map the authenticated sender back
// to every registered key it owns at this path -- normally one;
// a caller that registered both forms gets both refreshed, since
// both entries are the same object.
void TrayHost::fetchFromSender() {
    const QString sender = message().service();
    const QString path = message().path();
    QStringList services;
    for (auto it = m_byKey.constBegin(); it != m_byKey.constEnd(); ++it) {
        const QString service = it.key().section(QLatin1Char('\n'), 0, 0);
        if (it.key().section(QLatin1Char('\n'), 1) == path
            && (service == sender
                || it->value(QStringLiteral("ownerService")).toString()
                       == sender))
            services << service;
    }
    for (const QString& service : services)
        fetchItem(service, path);
}
void TrayHost::onItemChanged() { fetchFromSender(); }
void TrayHost::onItemStatusChanged(const QString&) {
    fetchFromSender();
}
