#include "notificationserver.h"
#include "trustedtool.h"
#include "speecharg.h"
#include <QDateTime>
#include <QFileInfo>
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QRegularExpression>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QMimeData>
#include <QJsonDocument>
#include <QJsonObject>
#include <QClipboard>
#include <QSet>
#include <QDebug>
#include <QGuiApplication>
#include <functional>
#include <memory>
#include <cstring>
#ifdef __linux__
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#endif

// org.freedesktop.Notifications adaptor (spec 1.2 surface we implement).
class NotificationAdaptor : public QDBusAbstractAdaptor,
                            protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
public:
    explicit NotificationAdaptor(NotificationServer* server)
        : QDBusAbstractAdaptor(server), m_server(server) {
        connect(server, &NotificationServer::notificationClosed,
                this, &NotificationAdaptor::NotificationClosed);
        connect(server, &NotificationServer::actionInvoked,
                this, &NotificationAdaptor::ActionInvoked);
    }
public slots:
    uint Notify(const QString& app_name, uint replaces_id, const QString& app_icon,
                const QString& summary, const QString& body,
                const QStringList& actions, const QVariantMap& hints,
                int expire_timeout) {
        // Batch671: bind the item to this connection's unique
        // name; app_name/desktop-entry are sender-supplied text.
        return m_server->notify(app_name, replaces_id, app_icon, summary, body,
                                actions, hints, expire_timeout,
                                message().service());
    }
    void CloseNotification(uint id) {
        m_server->closeNotification(id, message().service());
    }
    QStringList GetCapabilities() { return {QStringLiteral("body"), QStringLiteral("actions"),
                                QStringLiteral("icon-static")}; }
    QString GetServerInformation(QString& vendor, QString& version, QString& spec_version) {
        vendor = QStringLiteral("Vision");
        version = QStringLiteral("0.1.0");
        spec_version = QStringLiteral("1.2");
        return QStringLiteral("Glass Shell");
    }
signals:
    void NotificationClosed(uint id, uint reason);
    void ActionInvoked(uint id, const QString& action_key);
private:
    NotificationServer* m_server;
};

// Consumer contract (batch771): this un-escapes &lt;/&gt; AFTER
// tag removal, so stored summary/body can contain literal '<'
// '>' '"' (e.g. an <img> tag spelled with entities), and app
// name / action labels are stored verbatim -- QML sinks showing
// them (NotificationCard summary/body, NotificationCentre group
// header, PillButton label) must stay textFormat: Text.PlainText,
// never AutoText, or a sender fetches <img> URLs via the shell.
static QString stripMarkup(QString s) {
    static const QRegularExpression tag(QStringLiteral("<[^>]*>"));
    s.remove(tag);
    s.replace(QStringLiteral("&lt;"), QStringLiteral("<"))
     .replace(QStringLiteral("&gt;"), QStringLiteral(">"))
     .replace(QStringLiteral("&quot;"), QStringLiteral("\""))
     .replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    return s.trimmed();
}

NotificationServer::NotificationServer(QObject* parent) : QObject(parent) {
    m_shellStartMs = QDateTime::currentMSecsSinceEpoch();
    // Legacy migration: pre-shared-store Focus toggle lived in the
    // shell's own QSettings; honour it as manual Do Not Disturb.
    {
        QSettings legacy;
        QSettings shared(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"));
        if (legacy.value(QStringLiteral("notifications/focusMode"), false).toBool()
            && shared.value(QStringLiteral("focus/activeMode")).toString().isEmpty()) {
            shared.setValue(QStringLiteral("focus/activeMode"),
                            QStringLiteral("dnd"));
            shared.sync();
        }
        legacy.remove(QStringLiteral("notifications/focusMode"));
    }
    const QString conf = QStandardPaths::writableLocation(
                             QStandardPaths::ConfigLocation)
                         + QStringLiteral("/GlassOS/glass-ui.conf");
    m_focusWatcher.addPath(conf);
    connect(&m_focusWatcher, &QFileSystemWatcher::fileChanged, this,
            [this, conf](const QString&) {
                // QSettings rewrites replace the file; re-arm the watch.
                if (!m_focusWatcher.files().contains(conf))
                    m_focusWatcher.addPath(conf);
                reloadFocus(true);
            });
    reloadFocus();
    // Login-items watcher: snapshot first so existing entries
    // never banner at shell start; only additions do.
    {
        const QString dir = QStandardPaths::writableLocation(
                                QStandardPaths::ConfigLocation)
                            + QStringLiteral("/autostart");
        QDir().mkpath(dir);
        for (const QString& f : QDir(dir).entryList(
                 {QStringLiteral("*.desktop")}, QDir::Files))
            m_knownAutostart.insert(f);
        m_autostartWatcher.addPath(dir);
        connect(&m_autostartWatcher,
                &QFileSystemWatcher::directoryChanged, this,
                [this](const QString&) { checkLoginItems(); });
    }

    m_adaptor = new NotificationAdaptor(this);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        m_serviceError = QStringLiteral("no session bus");
    } else if (!bus.registerObject(QStringLiteral("/org/freedesktop/Notifications"), this)) {
        m_serviceError = QStringLiteral("could not export /org/freedesktop/Notifications");
    } else if (!bus.registerService(QStringLiteral("org.freedesktop.Notifications"))) {
        // Another notification daemon owns the name; never steal it.
        m_serviceError = QStringLiteral("another notification daemon already owns the service");
    } else {
        m_registered = true;
    }

    // Restart-needed marker watcher (see header note): watch
    // the directory (the marker may not exist yet) and the
    // file itself once present; check once now for a marker
    // written during shell startup.
    {
        const QString marker = qEnvironmentVariable(
            "GLASS_SHELL_RESTART_MARKER",
            QStringLiteral("/run/glassos/restart-needed"));
        const QString dir = QFileInfo(marker).absolutePath();
        // /run/glassos does not exist until the first
        // post_upgrade creates it (and the shell cannot create
        // it: /run is root-owned), so watch the parent too and
        // re-arm dir/file watches in checkRestartMarker().
        m_restartWatcher.addPath(QFileInfo(dir).absolutePath());
        if (QFileInfo::exists(dir))
            m_restartWatcher.addPath(dir);
        if (QFileInfo::exists(marker))
            m_restartWatcher.addPath(marker);
        connect(&m_restartWatcher,
                &QFileSystemWatcher::directoryChanged, this,
                [this](const QString&) { checkRestartMarker(); });
        connect(&m_restartWatcher,
                &QFileSystemWatcher::fileChanged, this,
                [this](const QString&) { checkRestartMarker(); });
        checkRestartMarker();
    }

    m_codeClearTimer.setSingleShot(true);
    m_codeClearTimer.setInterval(30000);
    connect(&m_codeClearTimer, &QTimer::timeout, this, [this] {
        // Delete-after-use: clear only if the clipboard still
        // holds our code -- never wipe something copied since.
        QClipboard* clip = QGuiApplication::clipboard();
        if (clip && !m_copiedCode.isEmpty()
                && clip->text() == m_copiedCode)
            clip->clear();
        m_copiedCode.clear();
    });
    m_tick.setSingleShot(true);
    connect(&m_tick, &QTimer::timeout, this, &NotificationServer::tick);
    // Lane F Dec 22: do NOT seed sharing state here. This ctor
    // runs inside engine.load(); pollSharing spawns pw-dump +
    // kscreen-doctor, two heavy tools that on a starved VM
    // burn seconds of CPU each and compete with first paint /
    // heartbeat. First probe lands 30 s in via scheduleTick;
    // banners before that use the last-known (not sharing)
    // state, exactly as a failed probe does.
    m_nextSharingPollMs =
        QDateTime::currentMSecsSinceEpoch() + 30000;
    scheduleTick();
}

uint NotificationServer::nextId() {
    // Id 0 is invalid in the spec ("no notification"); after
    // 2^32 notifications the counter must skip it, not hand it
    // out and collide with every replaces_id=0 sender.
    if (m_nextId == 0) m_nextId = 1;
    return m_nextId++;
}
NotificationServer::Item* NotificationServer::find(uint id) {
    for (Item& it : m_items) if (it.id == id) return &it;
    return nullptr;
}

static QString slugify(const QString& s) {
    QString out;
    for (const QChar c : s.toLower())
        out += c.isLetterOrNumber() ? c : QLatin1Char('-');
    while (out.contains(QStringLiteral("--")))
        out.replace(QStringLiteral("--"), QStringLiteral("-"));
    while (out.startsWith(QLatin1Char('-'))) out.remove(0, 1);
    while (out.endsWith(QLatin1Char('-'))) out.chop(1);
    return out;
}
// Settings lists first-party apps by short name ("Mail"); senders
// report "Glass Mail" and/or a desktop entry ("glass-mail",
// "org.glass.Mail"). Candidate slugs cover those spellings so the
// per-app rows match the real sender; first explicit key wins.
static QStringList policySlugs(const QString& appName,
                               const QString& desktopEntry) {
    QStringList raw{appName};
    QString entry = desktopEntry;
    if (entry.endsWith(QStringLiteral(".desktop"))) entry.chop(8);
    raw << entry.section(QLatin1Char('/'), -1)
        << entry.section(QLatin1Char('.'), -1);
    QStringList out;
    for (const QString& r : raw) {
        const QString s = slugify(r);
        if (s.isEmpty()) continue;
        QStringList variants{s};
        if (s.startsWith(QStringLiteral("glass-")))
            variants << s.mid(6);
        if (s.endsWith(QStringLiteral("-demo")))
            variants << s.chopped(5);
        for (const QString& v : variants) {
            QString w = v;
            if (w.startsWith(QStringLiteral("glass-"))) w = w.mid(6);
            if (!w.isEmpty() && !out.contains(w)) out << w;
        }
    }
    return out;
}
NotificationServer::AppPolicy NotificationServer::appPolicy(
        const QString& appName, const QString& desktopEntry) const {
    const QString conf = QStandardPaths::writableLocation(
                             QStandardPaths::ConfigLocation)
                         + QStringLiteral("/GlassOS/glass-ui.conf");
    const QFileInfo fi(conf);
    const QString stamp = fi.exists()
        ? QString::number(fi.size()) + QLatin1Char('/')
              + QString::number(
                    fi.lastModified().toMSecsSinceEpoch())
              + QLatin1Char('/')
              + QString::number(fi.birthTime().toMSecsSinceEpoch())
        : QStringLiteral("missing");
    if (stamp != m_policyStamp) {
        m_policyStamp = stamp;
        m_policyCache.clear();
    }
    const QString cacheKey = appName + QLatin1Char('\n')
                             + desktopEntry;
    const auto cached = m_policyCache.constFind(cacheKey);
    if (cached != m_policyCache.constEnd()) return cached.value();
    QSettings shared(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"));
    const QStringList slugs = policySlugs(appName, desktopEntry);
    auto get = [&shared, &slugs](const QString& field,
                                 const QVariant& fallback) {
        for (const QString& slug : slugs) {
            const QString key = QStringLiteral("notifications/notif-app-")
                + slug + QLatin1Char('-') + field;
            if (shared.contains(key)) return shared.value(key);
        }
        return fallback;
    };
    AppPolicy pol;
    // Allow keeps its pre-shared-store key name (notif-app-allow-...).
    for (const QString& slug : slugs) {
        const QString key =
            QStringLiteral("notifications/notif-app-allow-notifications-")
            + slug;
        if (shared.contains(key)) {
            pol.allow = shared.value(key).toBool();
            break;
        }
    }
    pol.desktop = get(QStringLiteral("desktop"), true).toBool();
    pol.centre = get(QStringLiteral("notification-centre"), true).toBool();
    pol.lock = get(QStringLiteral("lock-screen"), true).toBool();
    pol.timeSensitive = get(QStringLiteral("time-sensitive"), true).toBool();
    pol.style = get(QStringLiteral("style"),
                    QStringLiteral("Temporary")).toString();
    pol.previews = get(QStringLiteral("show-previews"), QString()).toString();
    pol.grouping = get(QStringLiteral("notification-grouping"),
                       QStringLiteral("Automatic")).toString();
    pol.badge = get(QStringLiteral("badge-app-icon"), true).toBool();
    pol.sound = get(QStringLiteral("play-sound-for-notifications"),
                    true).toBool();
    // Bound the cache (batch601): sender-chosen app names
    // must not grow it for the whole session. A clear is
    // safe -- entries are re-read from the shared store.
    if (m_policyCache.size() >= 256) m_policyCache.clear();
    m_policyCache.insert(cacheKey, pol);
    return pol;
}

QVariantMap NotificationServer::toMap(const Item& it, bool forLock) const {
    const QDateTime when = QDateTime::fromMSecsSinceEpoch(it.createdMs);
    const QString time = when.date() == QDate::currentDate()
        ? when.toString(QStringLiteral("h:mm AP"))
        : when.toString(QStringLiteral("d MMM, h:mm AP"));
    const QString previews = it.previews.isEmpty() ? m_showPreviews
                                                   : it.previews;
    return {{QStringLiteral("id"), it.id},
            {QStringLiteral("app"), it.app},
            {QStringLiteral("desktopEntry"), it.desktopEntry},
            {QStringLiteral("icon"), it.icon},
            {QStringLiteral("summary"), it.summary},
            {QStringLiteral("body"),
             (previews == QLatin1String("Never")
              || (forLock && previews != QLatin1String("Always"))
              || (m_sharingActive && m_hidePreviewsSharing))
                 ? QString() : it.body},
            {QStringLiteral("actions"), it.actions},
            {QStringLiteral("time"), time},
            {QStringLiteral("urgency"), it.urgency},
            {QStringLiteral("grouping"), it.grouping},
            // Batch672 F1: grouping/clear keyed by app name
            // alone merged distinct apps sharing a display
            // name; expose the desktop entry so the centre
            // can key groups by app+desktopEntry.
            {QStringLiteral("desktopEntry"), it.desktopEntry},
            {QStringLiteral("sound"), it.sound}};
}

QVariantList NotificationServer::items() const {
    QVariantList out;
    for (const Item& it : m_items)
        if (it.snoozedUntilMs == 0 && it.showCentre)
            out.append(toMap(it));
    return out;
}
QVariantList NotificationServer::lockItems() const {
    QVariantList out;
    if (!m_showOnLock) return out;
    for (const Item& it : m_items)
        if (it.snoozedUntilMs == 0 && it.showLock)
            out.append(toMap(it, true));
    return out;
}
QVariantList NotificationServer::banners() const {
    QVariantList out;
    for (uint id : m_bannerIds)
        for (const Item& it : m_items)
            if (it.id == id) { out.append(toMap(it)); break; }
    return out;
}
int NotificationServer::count() const {
    int n = 0;
    for (const Item& it : m_items)
        if (it.snoozedUntilMs == 0 && it.showCentre) ++n;
    return n;
}
int NotificationServer::badgeCount() const {
    int n = 0;
    for (const Item& it : m_items)
        if (it.snoozedUntilMs == 0 && it.showCentre && it.badge) ++n;
    return n;
}
int NotificationServer::snoozedCount() const {
    int n = 0;
    for (const Item& it : m_items) if (it.snoozedUntilMs != 0) ++n;
    return n;
}

void NotificationServer::addBanner(uint id) {
    removeBanner(id);
    m_bannerIds.prepend(id);
    // Cap the stack so a chatty app cannot cover the screen.
    while (m_bannerIds.size() > 4) m_bannerIds.removeLast();
    emit bannersChanged();
}
void NotificationServer::removeBanner(uint id) {
    if (m_bannerIds.removeAll(id) > 0) emit bannersChanged();
}

uint NotificationServer::notify(const QString& appName, uint replacesId,
                                const QString& appIcon, const QString& summary,
                                const QString& body, const QStringList& actions,
                                const QVariantMap& hints, int expireTimeoutMs,
                                const QString& sender) {
    // Batch671: only the owning sender may replace its item.
    // A foreign replaces_id is ignored (fresh id below), never
    // a hijack of the victim's banner/centre entry. In-process
    // callers (sender empty) are the shell itself.
    const Item* replaced = replacesId != 0 ? find(replacesId) : nullptr;
    const bool ownsReplaced = replaced
        && (sender.isEmpty() || replaced->sender == sender);
    if (replaced && !ownsReplaced) replacesId = 0;
    // Intake caps (security batch601, glassNotifCap): every
    // field here is sender-controlled over the session bus
    // and then stored (100 items), rendered in banner/centre/
    // lock QML, slugified for the per-app policy and kept as
    // a policy-cache key. Uncapped, one Notify pinned
    // megabytes in the shell for as long as the item lived,
    // stripMarkup/slugify ran over the whole payload on the
    // GUI thread, and a unique app name per Notify grew
    // m_policyCache for the whole session. Caps are generous
    // vs real senders (mail/chat previews fit easily) and
    // truncate before any processing; normal notifications
    // pass through verbatim.
    Item item;
    item.sender = sender;
    item.app = appName.isEmpty() ? QStringLiteral("Unknown app")
                                 : appName.left(128);
    item.icon = appIcon.left(512);
    item.summary = stripMarkup(summary.left(512));
    item.body = stripMarkup(body.left(4096));
    // Batch652 F3: drop empty-label (blank pill) and
    // duplicate-key actions, bound the label, cap the count
    // (hand-merge with security601 intake caps, same bound).
    // "default" keeps its often-empty label: it is the card
    // click, never a pill.
    {
        QSet<QString> seenActionKeys;
        for (int i = 0; i + 1 < actions.size()
                        && item.actions.size() < 8; i += 2) {
            const QString key = actions[i].left(128);
            const QString label = actions[i + 1].trimmed().left(64);
            if (key.isEmpty() || seenActionKeys.contains(key))
                continue;
            if (label.isEmpty() && key != QLatin1String("default"))
                continue;
            seenActionKeys.insert(key);
            item.actions.append(QVariantMap{
                {QStringLiteral("key"), key},
                {QStringLiteral("label"), label}});
        }
    }
    item.urgency = qBound(0, hints.value(QStringLiteral("urgency"), 1).toInt(), 2);
    item.resident = hints.value(QStringLiteral("resident"), false).toBool();
    item.category = hints.value(QStringLiteral("category"))
                        .toString().left(128);
    item.desktopEntry = hints.value(QStringLiteral("desktop-entry"))
                            .toString().left(256);
    item.timeSensitive =
        hints.value(QStringLiteral("x-vision-time-sensitive"), false).toBool();
    item.createdMs = QDateTime::currentMSecsSinceEpoch();
    const AppPolicy pol = appPolicy(item.app, item.desktopEntry);
    if (!pol.allow) {
        // Turned off for this app in Settings: store nothing, banner
        // nothing. An id is still returned (freedesktop spec) and a
        // replaced item is withdrawn.
        if (replacesId != 0) removeItem(replacesId, 3);
        scheduleTick();
        return replacesId != 0 ? replacesId : nextId();
    }
    item.showDesktop = pol.desktop && pol.style != QLatin1String("None");
    item.showCentre = pol.centre;
    item.showLock = pol.lock;
    item.appTimeSensitive = pol.timeSensitive;
    item.previews = pol.previews;
    item.grouping = pol.grouping;
    item.badge = pol.badge;
    item.sound = pol.sound;
    // freedesktop spec: expire_timeout 0 = never expire, -1 =
    // server default. The old code mapped 0 to the 6 s default,
    // so a sender asking for a persistent banner (and our own
    // demo seeding, which passes 0) got a 6 s toast.
    item.bannerDeadlineMs = pol.style == QLatin1String("Persistent")
            || expireTimeoutMs == 0
        ? 0
        : item.createdMs + (expireTimeoutMs < 0 ? 6000
                                                : expireTimeoutMs);

    Item* existing = replacesId != 0 ? find(replacesId) : nullptr;
    if (existing) {
        item.id = replacesId;
        *existing = item;
    } else {
        item.id = nextId();
        m_items.prepend(item);
        while (m_items.size() > 100) { // drop oldest, centre is not an archive
            removeBanner(m_items.last().id);
            m_items.removeLast();
        }
    }
    if (Item* storedItem = find(item.id)) autofillCode(*storedItem);
    emit itemsChanged();
    if (breakthrough(item)) {
        const bool urgent = item.urgency >= 2 || item.timeSensitive
            || item.category == QLatin1String("call")
            || item.category == QLatin1String("im.received");
        Item* stored = find(item.id);
        if (stored && item.showDesktop && !urgent
                && m_scheduledSummary) {
            stored->summaryHeld = true; // hourly summary delivers it
        } else if (stored && item.showDesktop && item.urgency < 2
                   && !m_allowWhileSleeping && displaySleeping()) {
            stored->sleepHeld = true; // banners on wake, not into dark
        } else if (stored && item.showDesktop && item.urgency < 2
                   && m_sharingActive && !m_allowWhileSharing) {
            stored->sharingHeld = true; // banners when sharing ends
        } else if (item.showDesktop) {
            // Batch652 F10: empty summary+body is centre-only,
            // never a blank icon-only banner card.
            const bool emptyText = item.summary.isEmpty()
                                   && item.body.isEmpty();
            if (!emptyText) {
                addBanner(item.id);
                // F8: arrived while locked -> held until unlock.
                if (m_bannersLocked)
                    if (Item* s2 = find(item.id)) {
                        s2->lockHeld = true; applyBannerHold(*s2);
                    }
            }
        }
        speakAnnouncement(item);
    }
    scheduleTick();
    return item.id;
}

QString NotificationServer::verificationCodeIn(
        const QString& text) const {
    // A code is 4-8 digits near a code keyword; bare numbers
    // (prices, years, order ids without the keyword) never match.
    static const QRegularExpression re(QStringLiteral(
        "(?:code|otp|one[- ]time|verification|passcode|pin)"
        "[^0-9]{0,24}([0-9]{4,8})\\b"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = re.match(text);
    if (m.hasMatch()) return m.captured(1);
    // "123456 is your code" order.
    static const QRegularExpression re2(QStringLiteral(
        "\\b([0-9]{4,8})\\b[^0-9]{0,24}"
        "(?:code|otp|one[- ]time|verification|passcode)"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m2 = re2.match(text);
    return m2.hasMatch() ? m2.captured(1) : QString();
}
void NotificationServer::copyCode(const QString& code,
                                  bool clearAfterUse) {
    QClipboard* clip = QGuiApplication::clipboard();
    if (!clip || code.isEmpty()) return;
    // Security batch801: plain-text copy left the verification
    // code unmarked, so clipboard managers archived it
    // verbatim (and under the Keep policy the shell's own
    // persistent Search history did too) -- the 30s
    // delete-after-use clear removes the clipboard copy,
    // never the archived one. Batch616 taught the shell
    // consumer to honour concealed markers and batch716
    // fixed the Wi-Fi PSK producer; attach the same marker
    // set here. The plain text stays for the paste target.
    auto* mime = new QMimeData;
    mime->setText(code);
    mime->setData(QStringLiteral(
                      "application/x-kde-passwordManagerHint"),
                  QByteArrayLiteral("secret"));
    mime->setData(QStringLiteral(
                      "org.nspasteboard.ConcealedType"),
                  QByteArray());
    mime->setData(QStringLiteral(
                      "application/x-vision-concealed"),
                  QByteArrayLiteral("1"));
    clip->setMimeData(mime);
    m_copiedCode = clearAfterUse ? code : QString();
    if (clearAfterUse) m_codeClearTimer.start();
    else m_codeClearTimer.stop();
}
void NotificationServer::autofillCode(Item& item) {
    QSettings shared(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-ui"));
    const QVariant gate = shared.value(QStringLiteral(
        "customize/passwords-keys-autofill-verification-codes"),
        true);
    const bool on = gate.toBool()
        || gate.toString() == QLatin1String("true")
        || gate.toString() == QLatin1String("1");
    if (!on) return;
    item.code = verificationCodeIn(item.summary
                                   + QLatin1Char(' ') + item.body);
    if (item.code.isEmpty()) return;
    // Security batch366: Notify senders are unauthenticated on the
    // session bus (app name/desktop-entry are sender-supplied), so
    // a code-bearing notification must never seize the clipboard
    // on arrival -- any local process could plant a fake code and
    // clobber what the user had copied. Always offer Copy code;
    // the delete-after-use/Keep policy applies once the user taps
    // it (invokeAction), exactly like the old Ask path.
    item.actions.prepend(QVariantMap{
        {QStringLiteral("key"),
         QStringLiteral("vision-copy-code")},
        {QStringLiteral("label"),
         QStringLiteral("Copy code")}});
}
void NotificationServer::removeItem(uint id, uint reason) {
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].id != id) continue;
        m_items.removeAt(i);
        removeBanner(id);
        emit itemsChanged();
        emit notificationClosed(id, reason);
        return;
    }
}
void NotificationServer::closeNotification(uint id,
                                           const QString& sender) {
    // Batch671: a foreign CloseNotification (sequential ids are
    // guessable) must not withdraw another sender's item.
    const Item* it = find(id);
    if (!it) return;
    if (!sender.isEmpty() && it->sender != sender) return;
    removeItem(id, 3);
}
void NotificationServer::dismiss(uint id) { removeItem(id, 2); }
// Batch672 F1: Clear removes only what the centre shows
// (items()/count(): unsnoozed + showCentre). Snoozed and
// centre-hidden items survive Clear all / group Clear,
// matching macOS; group identity is app+desktopEntry so
// distinct apps sharing a display name never clear together.
void NotificationServer::dismissGroup(const QString& app,
                                      const QString& desktopEntry) {
    QVector<uint> ids;
    for (const Item& it : m_items)
        if (it.app == app && it.desktopEntry == desktopEntry
                && it.snoozedUntilMs == 0 && it.showCentre)
            ids.append(it.id);
    for (uint id : ids) removeItem(id, 2);
}
void NotificationServer::clearAll() {
    QVector<uint> ids;
    for (const Item& it : m_items)
        if (it.snoozedUntilMs == 0 && it.showCentre)
            ids.append(it.id);
    for (uint id : ids) removeItem(id, 2);
}
void NotificationServer::snooze(uint id, int minutes) {
    Item* it = find(id);
    if (!it) return;
    it->snoozedUntilMs = QDateTime::currentMSecsSinceEpoch()
                         + qint64(qMax(1, minutes)) * 60000;
    removeBanner(id);
    emit itemsChanged();
    scheduleTick();
}
void NotificationServer::dismissBanner(uint id) { removeBanner(id); }
void NotificationServer::applyBannerHold(Item& it) {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool held = it.hoverHeld || it.lockHeld;
    if (held && it.bannerDeadlineMs != 0
            && it.bannerRemainingMs < 0) {
        it.bannerRemainingMs = qMax<qint64>(0,
                                            it.bannerDeadlineMs - now);
        it.bannerDeadlineMs = 0; // tick cannot expire it held
    } else if (!held && it.bannerRemainingMs >= 0) {
        // Resume with at least a short grace so unhover/unlock
        // never expires the banner in the same frame (F1).
        it.bannerDeadlineMs = now
            + qMax<qint64>(1500, it.bannerRemainingMs);
        it.bannerRemainingMs = -1;
    }
    scheduleTick();
}
void NotificationServer::setBannerHeld(uint id, bool held) {
    Item* it = find(id);
    if (!it || it->hoverHeld == held) return;
    it->hoverHeld = held;
    applyBannerHold(*it);
}
void NotificationServer::setBannersLocked(bool locked) {
    if (m_bannersLocked == locked) return;
    m_bannersLocked = locked;
    for (uint id : m_bannerIds)
        if (Item* it = find(id)) {
            it->lockHeld = locked;
            applyBannerHold(*it);
        }
}
void NotificationServer::invokeAction(uint id, const QString& key) {
    Item* it = find(id);
    if (!it) return;
    // Batch652 F7: second click of a double-click (resident
    // banners survive the first) must not invoke twice.
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (it->lastInvokeKey == key && nowMs - it->lastInvokeMs < 600)
        return;
    it->lastInvokeKey = key; it->lastInvokeMs = nowMs;
    if (key == QLatin1String("vision-copy-code")) {
        // The user asked for the copy; the 30s delete-after-use
        // clear applies unless the policy is Keep.
        QSettings shared(QStringLiteral("GlassOS"),
                         QStringLiteral("glass-ui"));
        const QString policy = shared.value(
            QStringLiteral("customize/autofill-codes"),
            QStringLiteral("Delete after use")).toString();
        if (!it->code.isEmpty())
            copyCode(it->code, policy != QLatin1String("Keep"));
        removeBanner(id);
        return;
    }
    emit actionInvoked(id, key);
    if (it->resident) removeBanner(id);
    else removeItem(id, 2);
}
bool NotificationServer::invokeDefaultAction(uint id) {
    Item* it = find(id);
    if (!it) return false;
    for (const QVariant& a : it->actions)
        if (a.toMap().value(QStringLiteral("key")).toString()
                == QLatin1String("default")) {
            invokeAction(id, QStringLiteral("default"));
            return true;
        }
    return false;
}
void NotificationServer::setFocusMode(bool on) {
    QSettings shared(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"));
    if (on) {
        if (shared.value(QStringLiteral("focus/activeMode")).toString().isEmpty())
            shared.setValue(QStringLiteral("focus/activeMode"),
                            QStringLiteral("dnd"));
        shared.remove(QStringLiteral("focus/manualOverrideUntil"));
        shared.remove(QStringLiteral("focus/timedUntil"));
    } else {
        shared.setValue(QStringLiteral("focus/activeMode"), QString());
        // Turning Focus off during a scheduled window must stick
        // until that window ends, not re-enable on the next tick.
        shared.setValue(QStringLiteral("focus/manualOverrideUntil"),
                        QDateTime::currentDateTime().addSecs(3600)
                            .toString(Qt::ISODate));
    }
    shared.remove(QStringLiteral("focus/timedUntil"));
    shared.sync();
    reloadFocus(true);
}
void NotificationServer::setFocusForMinutes(int minutes) {
    QSettings shared(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"));
    if (shared.value(QStringLiteral("focus/activeMode")).toString().isEmpty())
        shared.setValue(QStringLiteral("focus/activeMode"),
                        QStringLiteral("dnd"));
    shared.remove(QStringLiteral("focus/manualOverrideUntil"));
    shared.setValue(QStringLiteral("focus/timedUntil"),
                    QDateTime::currentDateTime()
                        .addSecs(qint64(qMax(1, minutes)) * 60)
                        .toString(Qt::ISODate));
    shared.sync();
    reloadFocus(true);
}
bool NotificationServer::breakthrough(const Item& it) const {
    if (m_effectiveMode.isEmpty()) return true;
    // Focus filters win over allowed apps/people and the
    // time-sensitive allowance; critical urgency still breaks
    // through (a filter must never hide an alarm).
    if (it.urgency < 2)
        for (const QString& filtered : m_filteredApps) {
            if (filtered.isEmpty()) continue;
            if (it.app.contains(filtered, Qt::CaseInsensitive)
                || it.desktopEntry.contains(filtered,
                                             Qt::CaseInsensitive))
                return false;
        }
    if (it.urgency >= 2) return true;
    for (const QString& allowed : m_allowedApps) {
        if (allowed.isEmpty()) continue;
        if (it.app.contains(allowed, Qt::CaseInsensitive)
            || it.desktopEntry.contains(allowed, Qt::CaseInsensitive))
            return true;
    }
    // Allowed people: messaging/mail notifications carry the
    // sender in the summary (or at the start of the body), so a
    // listed name appearing there breaks through. This matches
    // text the app itself put in the notification, nothing else.
    for (const QString& person : m_allowedPeople) {
        if (person.isEmpty()) continue;
        if (it.summary.contains(person, Qt::CaseInsensitive)
            || it.body.contains(person, Qt::CaseInsensitive))
            return true;
    }
    if (m_timeSensitive && it.appTimeSensitive && (it.timeSensitive
        || it.category == QLatin1String("call")
        || it.category == QLatin1String("im.received")))
        return true;
    return false;
}
// Settings > Accessibility > Spoken Content: speak the summary of
// a notification that breaks through Focus. Voice/rate come from
// the same shared a11y/* store Settings writes; no speech tool
// installed = silent (the row detail names the tools).
void NotificationServer::speakAnnouncement(const Item& it) const {
    QSettings shared(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-ui"));
    if (!shared.value(QStringLiteral(
                          "a11y/a11y-speech-speak-announcements"),
                      false).toBool())
        return;
    QString text = it.summary.trimmed();
    if (text.isEmpty()) text = it.body.trimmed();
    if (text.isEmpty()) return;
    if (text.size() > 200) text = text.left(200);
    const double rate = qBound(0.0,
        shared.value(QStringLiteral("a11y/a11y-speech-speaking-rate"),
                     0.5).toDouble(), 1.0);
    const QString voice = shared.value(
        QStringLiteral("a11y/a11y-speech-system-voice"),
        QStringLiteral("Default")).toString();
    const QString lang = voice == QStringLiteral("Hindi")
            ? QStringLiteral("hi")
        : voice == QStringLiteral("Marathi") ? QStringLiteral("mr")
                                             : QString();
    // Trusted only (batch58): the text is a notification
    // summary, so a PATH speech-tool shadow would receive it.
    // Launch failure falls through (batch63): the result was
    // ignored and the first existing tool ended the attempt,
    // so a broken spd-say silenced announcements even with a
    // working espeak installed.
    for (const QString& tool :
         {QStringLiteral("spd-say"), QStringLiteral("espeak-ng"),
          QStringLiteral("espeak")}) {
        if (GlassTrusted::trustedExe(tool).isEmpty()) continue;
        QStringList args;
        if (tool == QStringLiteral("spd-say")) {
            args << QStringLiteral("-r")
                 << QString::number(int(rate * 200 - 100));
            if (!lang.isEmpty())
                args << QStringLiteral("-l") << lang;
        } else {
            args << QStringLiteral("-s")
                 << QString::number(int(80 + rate * 240));
            if (!lang.isEmpty())
                args << QStringLiteral("-v") << lang;
        }
        args << GlassShellSpeech::guardedSpeechArgument(text);
        if (GlassTrusted::startDetachedTrusted(tool, args))
            return;
        qWarning() << "glass-shell: speech tool" << tool
                   << "failed to start, trying next speech tool";
    }
}
void NotificationServer::reloadFocus(bool force) {
    const QString conf = QStandardPaths::writableLocation(
                             QStandardPaths::ConfigLocation)
                         + QStringLiteral("/GlassOS/glass-ui.conf");
    const QFileInfo fi(conf);
    const QString stamp = fi.exists()
        ? QString::number(fi.size()) + QLatin1Char('/')
              + QString::number(
                    fi.lastModified().toMSecsSinceEpoch())
              + QLatin1Char('/')
              + QString::number(fi.birthTime().toMSecsSinceEpoch())
        : QStringLiteral("missing");
    const QDateTime now = QDateTime::currentDateTime();
    const qint64 minute = now.toMSecsSinceEpoch() / 60000;
    const bool stampChanged = !m_focusParsed || stamp != m_focusStamp;
    if (!force && !stampChanged && minute == m_focusMinute)
        return; // nothing time- or file-dependent can have flipped
    if (force || stampChanged) {
        // Parse the shared store once per file stamp. The old
        // code constructed QSettings and re-read dozens of
        // Focus/notification keys every second forever; schedule
        // evaluation below now runs from this snapshot at most
        // once per minute.
        QSettings shared(QStringLiteral("GlassOS"),
                         QStringLiteral("glass-ui"));
        m_focusActiveMode = shared.value(
            QStringLiteral("focus/activeMode")).toString();
        m_focusManualOverrideUntil = shared.value(
            QStringLiteral("focus/manualOverrideUntil")).toString();
        m_focusTimedUntil = shared.value(
            QStringLiteral("focus/timedUntil")).toString();
        m_focusCustomModes = shared.value(
            QStringLiteral("focus/customModes")).toStringList();
        m_focusStatusMode = shared.value(
            QStringLiteral("focus/statusMode")).toString();
        // Security batch980: Settings Privacy > Focus master.
        // Focus has no portal table in kPrivacyCaps, so
        // Settings enforces OFF against nothing (saved choice
        // only); this shell never read the master, so with
        // Privacy > Focus OFF it still published the active
        // mode to focus/statusMode for any app to read while
        // the per-mode Share Focus status toggle was on.
        // Mirror Settings privacyMasterOn() exactly: shared
        // store first, legacy glass-settings copy second,
        // default on. Focus holding itself is unaffected;
        // only sharing the status with apps is gated, and
        // turning the master off withdraws a status already
        // published (statusMode below becomes empty).
        {
            const QVariant v = shared.value(QStringLiteral(
                "customize/privacy-cap-allow-apps-to-request-"
                "app-focus"));
            if (v.isValid() && !v.toString().isEmpty())
                m_focusMasterOn = v.toBool()
                    || v.toString() == QLatin1String("true")
                    || v.toString() == QLatin1String("1");
            else {
                QSettings legacy(QStringLiteral("GlassOS"),
                                 QStringLiteral("glass-settings"));
                m_focusMasterOn = legacy.value(QStringLiteral(
                    "glass-settings-team1/"
                    "privacy-cap-allow-apps-to-request-app-focus"),
                    true).toBool();
            }
        }
        QStringList ids = {QStringLiteral("dnd"),
                           QStringLiteral("work"),
                           QStringLiteral("personal"),
                           QStringLiteral("sleep")};
        for (const QString& e : m_focusCustomModes)
            ids.append(e.section(QLatin1Char('|'), 0, 0));
        m_focusModes.clear();
        for (const QString& id : ids) {
            if (id.isEmpty() || m_focusModes.contains(id)) continue;
            const QString base = QStringLiteral("focus/") + id
                                 + QLatin1Char('/');
            FocusModePrefs prefs;
            prefs.allowedApps = shared.value(
                base + QStringLiteral("allowedApps")).toStringList();
            prefs.allowedPeople = shared.value(
                base + QStringLiteral("allowedPeople"))
                                    .toStringList();
            prefs.filteredApps = shared.value(
                base + QStringLiteral("filteredApps"))
                                     .toStringList();
            prefs.timeSensitive = shared.value(
                base + QStringLiteral("timeSensitive"), true).toBool();
            prefs.hideBadges = shared.value(
                base + QStringLiteral("hideBadges"), false).toBool();
            prefs.dimLock = shared.value(
                base + QStringLiteral("dimLockScreen"), false)
                                .toBool();
            prefs.shareStatus = shared.value(
                base + QStringLiteral("shareStatus"), true).toBool();
            prefs.scheduleEnabled = shared.value(
                base + QStringLiteral("scheduleEnabled"), false)
                                        .toBool();
            prefs.scheduleDays = shared.value(
                base + QStringLiteral("scheduleDays"),
                QStringLiteral("everyday")).toString();
            prefs.scheduleStart = shared.value(
                base + QStringLiteral("scheduleStart"),
                QStringLiteral("22:00")).toString();
            prefs.scheduleEnd = shared.value(
                base + QStringLiteral("scheduleEnd"),
                QStringLiteral("07:00")).toString();
            m_focusModes.insert(id, prefs);
        }
        m_notifPreviews = shared.value(
            QStringLiteral(
                "notifications/notifications-show-previews"),
            QStringLiteral("When unlocked")).toString();
        m_notifOnLock = shared.value(
            QStringLiteral(
                "notifications/"
                "notifications-when-the-screen-is-locked"),
            true).toBool();
        m_notifScheduledSummary = shared.value(
            QStringLiteral(
                "notifications/notifications-scheduled-summary"),
            false).toBool();
        m_notifSummarySchedule = shared.value(
            QStringLiteral(
                "notifications/notifications-summary-schedule"),
            QStringLiteral("Every hour")).toString();
        m_notifAllowSleeping = shared.value(
            QStringLiteral(
                "notifications/"
                "notifications-when-the-display-is-sleeping"),
            false).toBool();
        m_notifHidePreviewsSharing = shared.value(
            QStringLiteral(
                "notifications/"
                "notifications-hide-previews-while-screen-sharing"),
            true).toBool();
        m_notifAllowSharing = shared.value(
            QStringLiteral(
                "notifications/"
                "notifications-when-mirroring-or-sharing-the-display"),
            false).toBool();
        const bool first = !m_focusParsed;
        m_focusParsed = true;
        m_focusStamp = stamp;
        if (stampChanged && !first && !m_items.isEmpty()) {
            bool itemsDirty = false, bannersDirty = false;
            for (int i = m_items.size() - 1; i >= 0; --i) {
                Item& it = m_items[i];
                const AppPolicy pol =
                    appPolicy(it.app, it.desktopEntry);
                if (!pol.allow) {
                    bannersDirty =
                        m_bannerIds.removeAll(it.id) > 0
                        || bannersDirty;
                    m_items.removeAt(i);
                    itemsDirty = true;
                    continue;
                }
                const bool desktop = pol.desktop
                    && pol.style != QLatin1String("None");
                if (desktop != it.showDesktop
                        || pol.centre != it.showCentre
                        || pol.lock != it.showLock
                        || pol.timeSensitive != it.appTimeSensitive
                        || pol.previews != it.previews
                        || pol.grouping != it.grouping
                        || pol.badge != it.badge
                        || pol.sound != it.sound) {
                    it.showDesktop = desktop;
                    it.showCentre = pol.centre;
                    it.showLock = pol.lock;
                    it.appTimeSensitive = pol.timeSensitive;
                    it.previews = pol.previews;
                    it.grouping = pol.grouping;
                    it.badge = pol.badge;
                    it.sound = pol.sound;
                    itemsDirty = true;
                }
                if (!it.showDesktop
                        && m_bannerIds.removeAll(it.id) > 0)
                    bannersDirty = true;
            }
            if (itemsDirty) emit itemsChanged();
            if (bannersDirty) emit bannersChanged();
        }
    }
    m_focusMinute = minute;
    QString mode = m_focusActiveMode;
    // Timed Focus expiry: deadline passed -> off, and do not
    // fall through into a scheduled mode in the same minute.
    const QDateTime timedUntil = QDateTime::fromString(
        m_focusTimedUntil, Qt::ISODate);
    const bool timedExpired = !mode.isEmpty()
        && timedUntil.isValid() && now >= timedUntil;
    if (timedExpired) mode.clear();
    if (mode.isEmpty() && !timedExpired) {
        const QDateTime overrideUntil = QDateTime::fromString(
            m_focusManualOverrideUntil, Qt::ISODate);
        if (!overrideUntil.isValid() || now >= overrideUntil) {
            // Scheduled modes: built-ins + custom, first match wins.
            QStringList ids = {QStringLiteral("dnd"),
                               QStringLiteral("work"),
                               QStringLiteral("personal"),
                               QStringLiteral("sleep")};
            for (const QString& e : m_focusCustomModes)
                ids.append(e.section(QLatin1Char('|'), 0, 0));
            for (const QString& id : ids) {
                const FocusModePrefs prefs =
                    m_focusModes.value(id);
                if (!prefs.scheduleEnabled) continue;
                const int dow = now.date().dayOfWeek();
                const bool dayOk =
                    prefs.scheduleDays == QLatin1String("everyday")
                    || (prefs.scheduleDays
                            == QLatin1String("weekdays")
                        && dow <= 5)
                    || (prefs.scheduleDays
                            == QLatin1String("weekends")
                        && dow >= 6)
                    || prefs.scheduleDays.contains(
                           QString::number(dow));
                if (!dayOk) continue;
                const QTime start = QTime::fromString(
                    prefs.scheduleStart, QStringLiteral("HH:mm"));
                const QTime end = QTime::fromString(
                    prefs.scheduleEnd, QStringLiteral("HH:mm"));
                if (!start.isValid() || !end.isValid()) continue;
                const QTime t = now.time();
                const bool inWindow = start <= end
                    ? (t >= start && t < end)
                    : (t >= start || t < end); // overnight window
                if (inWindow) { mode = id; break; }
            }
        }
    }
    QString name;
    if (mode == QLatin1String("dnd"))
        name = QStringLiteral("Do Not Disturb");
    else if (!mode.isEmpty()) {
        name = mode; name[0] = name[0].toUpper();
        for (const QString& e : m_focusCustomModes)
            if (e.startsWith(mode + QLatin1Char('|')))
                name = e.mid(mode.size() + 1);
    }
    const FocusModePrefs prefs = m_focusModes.value(mode);
    const QStringList allowed = mode.isEmpty() ? QStringList()
                                               : prefs.allowedApps;
    const QStringList people = mode.isEmpty() ? QStringList()
                                              : prefs.allowedPeople;
    const QStringList filtered = mode.isEmpty() ? QStringList()
                                                : prefs.filteredApps;
    const bool ts = mode.isEmpty() || prefs.timeSensitive;
    const bool badges = !mode.isEmpty() && prefs.hideBadges;
    const bool dim = !mode.isEmpty() && prefs.dimLock;
    const QString previews = m_notifPreviews;
    const bool onLock = m_notifOnLock;
    const bool summary = m_notifScheduledSummary;
    // Settings > Notifications > Summary schedule (sharedPicker):
    // held banners deliver at the top of every Nth hour.
    m_summaryIntervalHours =
        m_notifSummarySchedule == QLatin1String("Every 4 hours") ? 4
        : m_notifSummarySchedule == QLatin1String("Every 2 hours")
            ? 2 : 1;
    const bool allowSleeping = m_notifAllowSleeping;
    const bool hideSharing = m_notifHidePreviewsSharing;
    const bool allowSharing = m_notifAllowSharing;
    const bool policyChanged = previews != m_showPreviews
        || onLock != m_showOnLock
        || hideSharing != m_hidePreviewsSharing;
    m_showPreviews = previews; m_showOnLock = onLock;
    if (policyChanged) emit itemsChanged();
    // Turning a hold off delivers what it was holding, now.
    if (m_scheduledSummary && !summary) releaseHeld(true, false);
    if (!m_allowWhileSleeping && allowSleeping)
        releaseHeld(false, true);
    m_scheduledSummary = summary;
    m_allowWhileSleeping = allowSleeping;
    m_hidePreviewsSharing = hideSharing;
    // Update the allow flag before releasing: releaseHeld's
    // re-hold guard reads it and would re-hold on the stale value.
    const bool wasAllowSharing = m_allowWhileSharing;
    m_allowWhileSharing = allowSharing;
    if (m_sharingActive && !wasAllowSharing && allowSharing)
        releaseHeld(false, false, true);
    if (m_sharingActive && wasAllowSharing && !allowSharing)
        pullSharingBanners();
    const bool changed = mode != m_effectiveMode
        || name != m_effectiveName
        || allowed != m_allowedApps || people != m_allowedPeople
        || filtered != m_filteredApps || ts != m_timeSensitive
        || badges != m_hideBadges || dim != m_dimLock;
    m_effectiveMode = mode; m_effectiveName = name;
    m_allowedApps = allowed; m_allowedPeople = people;
    m_filteredApps = filtered; m_timeSensitive = ts;
    m_hideBadges = badges; m_dimLock = dim;
    // Focus status for apps that read the shared store.
    // batch980: Privacy > Focus master OFF = never share.
    const bool share = !mode.isEmpty() && prefs.shareStatus
        && m_focusMasterOn;
    const QString statusMode = share ? mode : QString();
    if (m_focusStatusMode != statusMode) {
        QSettings shared(QStringLiteral("GlassOS"),
                         QStringLiteral("glass-ui"));
        shared.setValue(QStringLiteral("focus/statusMode"),
                        statusMode);
        shared.sync();
        m_focusStatusMode = statusMode;
    }
    if (changed) {
        emit focusModeChanged();
        if (!mode.isEmpty()) { // quiet starts: pull held banners
            QVector<uint> keep;
            for (uint id : m_bannerIds) {
                Item* it = find(id);
                if (it && breakthrough(*it)) keep.append(id);
            }
            if (keep != m_bannerIds) {
                m_bannerIds = keep;
                emit bannersChanged();
            }
        }
    }
    scheduleTick();
}
void NotificationServer::sendTestNotification() {
    notify(QStringLiteral("Vision"), 0, QString(),
           QStringLiteral("Test notification"),
           QStringLiteral("Sent from Notification Centre to verify banners work."),
           {QStringLiteral("default"), QStringLiteral("Open")}, {}, -1);
}
bool NotificationServer::displaySleeping() const {
    // DRM connector state: sleeping only when at least one
    // connector is connected and every connected one reports
    // DPMS off. No DRM (VM/QA) = awake, never a guessed hold.
    bool anyConnected = false;
    const QDir drm(QStringLiteral("/sys/class/drm"));
    for (const QString& entry : drm.entryList(QDir::Dirs
                                              | QDir::NoDotAndDotDot)) {
        QFile status(drm.filePath(entry + QStringLiteral("/status")));
        if (!status.open(QIODevice::ReadOnly)) continue;
        if (QString::fromUtf8(status.readAll()).trimmed()
                != QLatin1String("connected"))
            continue;
        anyConnected = true;
        QFile dpms(drm.filePath(entry + QStringLiteral("/dpms")));
        if (dpms.open(QIODevice::ReadOnly)
                && QString::fromUtf8(dpms.readAll()).trimmed()
                       == QLatin1String("On"))
            return false;
    }
    return anyConnected;
}
void NotificationServer::releaseHeld(bool summary, bool sleep,
                                     bool sharing) {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    bool bannersDirty = false;
    for (Item& it : m_items) {
        const bool held = (summary && it.summaryHeld)
                          || (sleep && it.sleepHeld)
                          || (sharing && it.sharingHeld);
        if (!held) continue;
        it.summaryHeld = false;
        it.sleepHeld = false;
        it.sharingHeld = false;
        // A summary/sleep release must not banner into an active
        // share the user asked to keep quiet: re-hold for sharing.
        if (m_sharingActive && !m_allowWhileSharing
                && it.urgency < 2) {
            it.sharingHeld = true;
            continue;
        }
        if (it.bannerDeadlineMs != 0)
            it.bannerDeadlineMs = now + 6000;
        if (it.showDesktop && breakthrough(it)
                && !m_bannerIds.contains(it.id)) {
            m_bannerIds.append(it.id); // oldest-held first in stack
            bannersDirty = true;
        }
    }
    while (m_bannerIds.size() > 4) m_bannerIds.removeLast();
    if (bannersDirty) emit bannersChanged();
}
void NotificationServer::checkLoginItems() {
    const QString dir = QStandardPaths::writableLocation(
                            QStandardPaths::ConfigLocation)
                        + QStringLiteral("/autostart");
    if (!m_autostartWatcher.directories().contains(dir))
        m_autostartWatcher.addPath(dir);
    const QStringList now = QDir(dir).entryList(
        {QStringLiteral("*.desktop")}, QDir::Files);
    QSettings shared(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-ui"));
    const bool notifyOn = shared.value(
        QStringLiteral("customize/login-items-notify"), true).toBool();
    for (const QString& f : now) {
        if (m_knownAutostart.contains(f)) continue;
        m_knownAutostart.insert(f);
        if (!notifyOn) continue;
        // Display name from the entry itself; filename fallback.
        QString name = f;
        name.chop(8); // .desktop
        QFile df(QDir(dir).filePath(f));
        if (df.open(QIODevice::ReadOnly | QIODevice::Text)) {
            for (const QString& line : QString::fromUtf8(df.readAll())
                                           .split(QLatin1Char('\n')))
                if (line.startsWith(QStringLiteral("Name="))) {
                    name = line.mid(5).trimmed();
                    break;
                }
        }
        notify(QStringLiteral("Vision"), 0, QString(),
               QStringLiteral("Login item added"),
               name + QStringLiteral(
                   " will open automatically at login."),
               {}, {}, -1);
    }
    // Forget removed entries so a re-add banners again.
    for (const QString& f : QSet<QString>(m_knownAutostart))
        if (!now.contains(f)) m_knownAutostart.remove(f);
}
void NotificationServer::checkRestartMarker() {
    const QString marker = qEnvironmentVariable(
        "GLASS_SHELL_RESTART_MARKER",
        QStringLiteral("/run/glassos/restart-needed"));
    const QString dir = QFileInfo(marker).absolutePath();
    // Re-arm: the scriptlet's atomic mv replaces the file
    // (dropping the file watch) and may have just created
    // the directory.
    if (QFileInfo::exists(dir)
            && !m_restartWatcher.directories().contains(dir))
        m_restartWatcher.addPath(dir);
    const QFileInfo fi(marker);
    if (!fi.isFile() || fi.isSymLink())
        return;
    if (!m_restartWatcher.files().contains(marker))
        m_restartWatcher.addPath(marker);
    const qint64 mtime = fi.lastModified().toMSecsSinceEpoch();
    // Older than this shell: a relogin already applied the
    // update (this shell loaded the new code). Already
    // bannered for this exact marker write: stay silent.
    if (mtime <= m_shellStartMs || mtime == m_restartMarkerShownMs)
        return;
    m_restartMarkerShownMs = mtime;
    QString version;
    QFile f(marker);
    if (f.open(QIODevice::ReadOnly | QIODevice::Text))
        version = QString::fromUtf8(f.readLine()).trimmed().left(32);
    for (const QChar c : version) {
        if (!c.isLetterOrNumber() && c != QLatin1Char('.')
                && c != QLatin1Char(':') && c != QLatin1Char('_')
                && c != QLatin1Char('-')) {
            version.clear();
            break;
        }
    }
    QVariantMap hints;
    hints.insert(QStringLiteral("x-vision-time-sensitive"), true);
    notify(QStringLiteral("Vision"), 0, QString(),
           QStringLiteral("Update installed"),
           (version.isEmpty() || version == QLatin1String("unknown")
                ? QStringLiteral("Log out or restart to apply it. ")
                : QStringLiteral("Version ") + version
                      + QStringLiteral(" is installed. Log out or "
                                       "restart to apply it. "))
               + QStringLiteral("Running apps keep the old version "
                                "until then."),
           {}, hints, 0); // persistent banner until dismissed
}
void NotificationServer::scheduleTick() {
    // Deadline-driven wakeups instead of a 1 s tick forever:
    // the next Focus/summary minute is the idle ceiling, and
    // banner expiry, snooze wake, sleep-held display checks,
    // the 5 s sharing probe and a manual-override expiry can
    // each pull it sooner. Nothing polls faster than its own
    // deadline requires.
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    qint64 next = now + (60000 - (now % 60000)); // next minute
    auto consider = [&next](qint64 at) {
        if (at > 0 && at < next) next = at;
    };
    for (uint id : m_bannerIds)
        if (Item* it = find(id)) consider(it->bannerDeadlineMs);
    bool anySleepHeld = false, anySummaryHeld = false;
    for (const Item& it : m_items) {
        consider(it.snoozedUntilMs);
        anySleepHeld = anySleepHeld || it.sleepHeld;
        anySummaryHeld = anySummaryHeld || it.summaryHeld;
    }
    if (anySleepHeld) consider(now + 2000);
    if (m_scheduledSummary && anySummaryHeld) {
        QDateTime top = QDateTime::currentDateTime();
        top.setTime(QTime(top.time().hour(), 0));
        top = top.addSecs(3600);
        while (top.time().hour() % m_summaryIntervalHours != 0)
            top = top.addSecs(3600);
        consider(top.toMSecsSinceEpoch());
    }
    if (m_focusActiveMode.isEmpty()) {
        const QDateTime overrideUntil = QDateTime::fromString(
            m_focusManualOverrideUntil, Qt::ISODate);
        if (overrideUntil.isValid()
                && overrideUntil.toMSecsSinceEpoch() > now)
            consider(overrideUntil.toMSecsSinceEpoch());
    }
    const bool sharingNeeded = m_hidePreviewsSharing
        || !m_allowWhileSharing
        || GlassTrusted::sharingFixture() >= 0;
    if (sharingNeeded)
        consider(m_sharingPollBusy ? now + 1000
                                   : m_nextSharingPollMs);
    const qint64 delay = qBound(qint64(10), next - now, qint64(60000));
    m_tick.start(int(delay));
}
void NotificationServer::tick() {
    reloadFocus(); // schedule windows start/end without a file change
    // Sharing probe every 60 s while a pref needs it (async
    // pw-dump/kscreen-doctor, failure backoff to 300 s in
    // pollSharing); the harness fixture is read on the same
    // cadence. Was 5 s (Lane F Dec 22): pw-dump dumps the
    // whole PipeWire graph and kscreen-doctor is a Qt app --
    // spawning both every 5 s forever saturated a VM-class
    // CPU, starved the shell GUI thread (probe kill timers
    // themselves never fired; zombies piled up), and the
    // watchdog hang-killed the shell in a 2-4 min cycle.
    // Sharing state only gates notification previews; a
    // minute of detection lag is the right trade.
    if (GlassTrusted::sharingFixture() >= 0
            || QDateTime::currentMSecsSinceEpoch()
                   >= m_nextSharingPollMs)
        pollSharing();
    {
        const QDateTime nowDt = QDateTime::currentDateTime();
        // Scheduled summary: held banners deliver together at
        // the top of every scheduled hour (Summary schedule).
        if (m_scheduledSummary && nowDt.time().minute() == 0
                && nowDt.time().hour() % m_summaryIntervalHours == 0
                && m_lastSummaryHour != nowDt.time().hour()) {
            m_lastSummaryHour = nowDt.time().hour();
            releaseHeld(true, false);
        }
        bool anySleepHeld = false;
        for (const Item& it : m_items)
            if (it.sleepHeld) { anySleepHeld = true; break; }
        if (anySleepHeld && !displaySleeping())
            releaseHeld(false, true);
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    bool bannersDirty = false, itemsDirty = false;
    for (int i = m_bannerIds.size() - 1; i >= 0; --i) {
        Item* it = find(m_bannerIds[i]);
        if (!it || (it->bannerDeadlineMs != 0 && it->bannerDeadlineMs <= now)) {
            m_bannerIds.removeAt(i); // toast expires; item stays in centre
            bannersDirty = true;
        }
    }
    for (Item& it : m_items) {
        if (it.snoozedUntilMs != 0 && it.snoozedUntilMs <= now) {
            it.snoozedUntilMs = 0;
            it.createdMs = now;
            if (it.bannerDeadlineMs != 0)
                it.bannerDeadlineMs = now + 6000;
            itemsDirty = true;
            if (it.showDesktop && breakthrough(it)
                    && m_sharingActive && !m_allowWhileSharing
                    && it.urgency < 2) {
                it.sharingHeld = true; // wake into centre, not share
            } else if (it.showDesktop && breakthrough(it)) {
                m_bannerIds.prepend(it.id);
                bannersDirty = true;
            }
        }
    }
    if (itemsDirty) emit itemsChanged();
    if (bannersDirty) emit bannersChanged();
    scheduleTick();
}
void NotificationServer::pullSharingBanners() {
    // Sharing started (or the allow row was switched off during
    // one): non-critical banners come down and wait for the end.
    bool bannersDirty = false;
    QVector<uint> keep;
    for (uint id : m_bannerIds) {
        Item* it = find(id);
        if (it && it->urgency < 2) {
            it->sharingHeld = true;
            bannersDirty = true;
        } else {
            keep.append(id);
        }
    }
    if (bannersDirty) {
        m_bannerIds = keep;
        emit bannersChanged();
    }
}
void NotificationServer::setSharingActive(bool active) {
    if (active == m_sharingActive) return;
    m_sharingActive = active;
    emit itemsChanged();   // previews hide/unhide live
    emit bannersChanged();
    if (active && !m_allowWhileSharing) pullSharingBanners();
    if (!active) releaseHeld(false, false, true);
}
static bool screencastNodePresent(const QByteArray& pwDump) {
    // Byte prefilter: pw-dump is the whole PipeWire graph and
    // this runs every 5 s; without a video-output node anywhere
    // in it there is nothing to parse (media.class must equal
    // this exact string for a node to count below).
    if (!pwDump.contains("Stream/Output/Video")) return false;
    // PipeWire producer node from the compositor/portal. Camera
    // and virtual-camera producers share the media class, so the
    // name must also say screencast/kwin/portal.
    const QJsonDocument doc = QJsonDocument::fromJson(pwDump);
    if (!doc.isArray()) return false;
    for (const QJsonValue& v : doc.array()) {
        const QJsonObject props = v.toObject()
            .value(QStringLiteral("info")).toObject()
            .value(QStringLiteral("props")).toObject();
        if (props.value(QStringLiteral("media.class")).toString()
                != QLatin1String("Stream/Output/Video"))
            continue;
        const QString name =
            (props.value(QStringLiteral("node.name")).toString()
             + QLatin1Char(' ')
             + props.value(QStringLiteral("node.description"))
                   .toString()
             + QLatin1Char(' ')
             + props.value(QStringLiteral("application.name"))
                   .toString()).toLower();
        if (name.contains(QLatin1String("screencast"))
                || name.contains(QLatin1String("screen-cast"))
                || name.contains(QLatin1String("kwin"))
                || name.contains(QLatin1String("portal")))
            return true;
    }
    return false;
}
static bool mirroredOutputsPresent(const QByteArray& kscreenJson) {
    // Mirror = two enabled, connected outputs at one position
    // (the same definition Settings > Displays writes).
    const QJsonDocument doc = QJsonDocument::fromJson(kscreenJson);
    if (!doc.isObject()) return false;
    QStringList positions;
    for (const QJsonValue& v : doc.object()
             .value(QStringLiteral("outputs")).toArray()) {
        const QJsonObject o = v.toObject();
        if (!o.value(QStringLiteral("connected")).toBool()
                || !o.value(QStringLiteral("enabled")).toBool())
            continue;
        const QJsonObject pos =
            o.value(QStringLiteral("pos")).toObject();
        const QString key = QString::number(
                pos.value(QStringLiteral("x")).toInt())
            + QLatin1Char(',')
            + QString::number(pos.value(QStringLiteral("y")).toInt());
        if (positions.contains(key)) return true;
        positions.append(key);
    }
    return false;
}
static bool remoteDesktopServerRunning() {
    // wayvnc / gnome-remote-desktop: the servers Settings >
    // Sharing starts. comm is truncated to 15 chars by the kernel.
    // POSIX scan with a stack buffer: this runs on every 5 s
    // sharing probe, and the QDir/QFile/QString form allocated
    // per pid (the pattern appsmodel's Dock scan already shed).
#ifdef __linux__
    DIR* proc = ::opendir("/proc");
    if (!proc) return false;
    bool found = false;
    while (const dirent* e = ::readdir(proc)) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        char path[64];
        const int len = std::snprintf(path, sizeof(path),
                                      "/proc/%s/comm", e->d_name);
        if (len < 0 || len >= int(sizeof(path))) continue;
        const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0) continue;
        char buf[32];
        ssize_t n = ::read(fd, buf, sizeof(buf) - 1);
        ::close(fd);
        if (n <= 0) continue;
        while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == ' '))
            --n;
        buf[n] = '\0';
        if (std::strcmp(buf, "wayvnc") == 0
                || std::strncmp(buf, "gnome-remote-de", 15) == 0) {
            found = true;
            break;
        }
    }
    ::closedir(proc);
    return found;
#else
    return false;
#endif
}
// Probe-tool presence, re-probed every 10 min: a missing
// pw-dump/kscreen-doctor spawn-failed every 5 s forever
// (nmcli's absence cache in systemcontroller is the model).
static bool sharingToolPresent(const char* tool) {
    static qint64 probedAtMs = 0;
    static bool pwPresent = false, ksPresent = false;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    // Harness fakes appear/disappear mid-run: re-probe every
    // poll under the explicit opt-in (inert in production).
    const bool harness =
        qEnvironmentVariable("GLASS_SHELL_TEST_HARNESS")
        == QLatin1String("1");
    if (harness || now - probedAtMs >= 600000 || probedAtMs == 0) {
        probedAtMs = now;
        pwPresent = !GlassTrusted::trustedExe(
                         QStringLiteral("pw-dump")).isEmpty();
        ksPresent = !GlassTrusted::trustedExe(
                         QStringLiteral("kscreen-doctor")).isEmpty();
    }
    return std::strcmp(tool, "pw-dump") == 0 ? pwPresent : ksPresent;
}
void NotificationServer::pollSharing() {
    // Idle cadence (perf Dec 23): with no items/banners the
    // sharing state gates nothing, so pw-dump + kscreen-doctor
    // every 60 s forever is pure spawn cost. 5 min while
    // empty, 60 s once anything exists to preview/suppress.
    m_nextSharingPollMs =
        QDateTime::currentMSecsSinceEpoch()
        + (m_items.isEmpty() && m_bannerIds.isEmpty()
               ? 300000 : 60000);
    // Harness fixture hook (batch511: harness-gated only).
    if (const int fixture = GlassTrusted::sharingFixture();
            fixture >= 0) {
        setSharingActive(fixture == 1);
        return;
    }
    // Neither pref needs the state: never spawn the probes.
    if (!m_hidePreviewsSharing && m_allowWhileSharing) {
        setSharingActive(false);
        return;
    }
    if (m_sharingPollBusy) return;
    const bool remote = remoteDesktopServerRunning();
    m_sharingPollBusy = true;
    // Probe failure is logged (throttled: a persistently broken
    // tool must not spam the journal every 5 s) and keeps the
    // last successful result -- unknown is not "not sharing".
    auto warnProbe = [this](bool isPw, const QString& detail) {
        // Failure backoff (Lane F Dec 22): a probe that times
        // out / crashes on a starved VM must not respawn at
        // full cadence and keep the CPU saturated -- 60 s,
        // 120 s, then 300 s until a clean probe resets it.
        ++m_sharingFailStreak;
        const qint64 backoff = m_sharingFailStreak >= 3
            ? 300000 : (60000 << qMin(m_sharingFailStreak - 1, 1));
        m_nextSharingPollMs = qMax(m_nextSharingPollMs,
            QDateTime::currentMSecsSinceEpoch() + backoff);
        qint64& last = isPw ? m_pwProbeWarnMs : m_ksProbeWarnMs;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - last < 60000) return;
        last = now;
        if (isPw)
            qWarning() << "glass-shell: pw-dump probe failed, keeping last screencast state:"
                       << detail;
        else
            qWarning() << "glass-shell: kscreen-doctor probe failed, keeping last mirror state:"
                       << detail;
    };
    // Mirror probe runs whatever the screencast probe did: a
    // missing/failed pw-dump must not blind mirroring detection.
    std::function<void(bool)> runKs = [this, remote, warnProbe](
                                          bool cast) {
        auto finish = [this, remote, cast](bool mirror) {
            m_sharingPollBusy = false;
            // A completed pair with no failure this round
            // clears the backoff streak (warnProbe bumped it
            // and pushed m_nextSharingPollMs out on failure;
            // only reset when the next poll is the plain
            // 60 s cadence, i.e. no failure pushed it).
            if (m_nextSharingPollMs
                    - QDateTime::currentMSecsSinceEpoch() <= 60000)
                m_sharingFailStreak = 0;
            if (GlassTrusted::sharingFixture() < 0)
                setSharingActive(remote || cast || mirror);
        };
        if (!sharingToolPresent("kscreen-doctor")) {
            // Absent = mirroring unknown: last known stands
            // (false until the first successful probe).
            finish(m_lastMirror);
            return;
        }
        auto* ks = new QProcess(this);
        // errorOccurred(Crashed) and finished can both fire
        // after the timeout kill; done keeps it single-shot.
        auto ksDone = std::make_shared<bool>(false);
        connect(ks, &QProcess::finished, this,
                [this, ks, ksDone, finish, warnProbe](
                    int code, QProcess::ExitStatus status) {
            if (*ksDone) return;
            *ksDone = true;
            if (status != QProcess::NormalExit || code != 0) {
                warnProbe(false,
                          status != QProcess::NormalExit
                              ? QStringLiteral(
                                    "crashed or timed out")
                              : QStringLiteral("exited %1")
                                    .arg(code));
                ks->deleteLater();
                finish(m_lastMirror);
                return;
            }
            m_lastMirror = mirroredOutputsPresent(ks->readAll());
            ks->deleteLater();
            finish(m_lastMirror);
        });
        connect(ks, &QProcess::errorOccurred, this,
                [this, ks, ksDone, finish, warnProbe](
                    QProcess::ProcessError error) {
            if (*ksDone) return;
            *ksDone = true;
            warnProbe(false,
                      error == QProcess::FailedToStart
                          ? QStringLiteral("could not start")
                          : QStringLiteral(
                                "crashed or timed out"));
            ks->deleteLater();
            finish(m_lastMirror);
        });
        QTimer::singleShot(3000, ks, [ks] { ks->kill(); });
        ks->start(GlassTrusted::resolveForSpawn(
                      *ks, QStringLiteral("kscreen-doctor")),
                  {QStringLiteral("-j")});
    };
    if (!sharingToolPresent("pw-dump")) {
        // Absent = screencast unknown: last known stands, and
        // the mirror probe above still runs.
        runKs(m_lastCast);
        return;
    }
    auto* pw = new QProcess(this);
    auto pwDone = std::make_shared<bool>(false);
    connect(pw, &QProcess::finished, this,
            [this, pw, pwDone, runKs, warnProbe](
                int code, QProcess::ExitStatus status) {
        if (*pwDone) return;
        *pwDone = true;
        if (status != QProcess::NormalExit || code != 0) {
            warnProbe(true,
                      status != QProcess::NormalExit
                          ? QStringLiteral("crashed or timed out")
                          : QStringLiteral("exited %1").arg(code));
            pw->deleteLater();
            runKs(m_lastCast);
            return;
        }
        m_lastCast = screencastNodePresent(pw->readAll());
        pw->deleteLater();
        runKs(m_lastCast);
    });
    connect(pw, &QProcess::errorOccurred, this,
            [this, pw, pwDone, runKs, warnProbe](
                QProcess::ProcessError error) {
        if (*pwDone) return;
        *pwDone = true;
        warnProbe(true,
                  error == QProcess::FailedToStart
                      ? QStringLiteral("could not start")
                      : QStringLiteral("crashed or timed out"));
        pw->deleteLater();
        runKs(m_lastCast);
    });
    QTimer::singleShot(3000, pw, [pw] { pw->kill(); });
    pw->start(GlassTrusted::resolveForSpawn(
                  *pw, QStringLiteral("pw-dump")), {});
}
#include "notificationserver.moc"
