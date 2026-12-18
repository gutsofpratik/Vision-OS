#include "notificationserver.h"
#include <QDateTime>
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QRegularExpression>
#include <QSettings>

// org.freedesktop.Notifications adaptor (spec 1.2 surface we implement).
class NotificationAdaptor : public QDBusAbstractAdaptor {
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
        return m_server->notify(app_name, replaces_id, app_icon, summary, body,
                                actions, hints, expire_timeout);
    }
    void CloseNotification(uint id) { m_server->closeNotification(id); }
    QStringList GetCapabilities() { return {QStringLiteral("body"), QStringLiteral("actions")}; }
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
    QSettings settings;
    m_focus = settings.value(QStringLiteral("notifications/focusMode"), false).toBool();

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

    m_tick.setInterval(1000);
    connect(&m_tick, &QTimer::timeout, this, &NotificationServer::tick);
    m_tick.start();
    seedDemoIfRequested();
}

NotificationServer::Item* NotificationServer::find(uint id) {
    for (Item& it : m_items) if (it.id == id) return &it;
    return nullptr;
}

QVariantMap NotificationServer::toMap(const Item& it) const {
    const QDateTime when = QDateTime::fromMSecsSinceEpoch(it.createdMs);
    const QString time = when.date() == QDate::currentDate()
        ? when.toString(QStringLiteral("h:mm AP"))
        : when.toString(QStringLiteral("d MMM, h:mm AP"));
    return {{QStringLiteral("id"), it.id},
            {QStringLiteral("app"), it.app},
            {QStringLiteral("icon"), it.icon},
            {QStringLiteral("summary"), it.summary},
            {QStringLiteral("body"), it.body},
            {QStringLiteral("actions"), it.actions},
            {QStringLiteral("time"), time},
            {QStringLiteral("urgency"), it.urgency}};
}

QVariantList NotificationServer::items() const {
    QVariantList out;
    for (const Item& it : m_items)
        if (it.snoozedUntilMs == 0) out.append(toMap(it));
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
    for (const Item& it : m_items) if (it.snoozedUntilMs == 0) ++n;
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
                                const QVariantMap& hints, int expireTimeoutMs) {
    Item item;
    item.app = appName.isEmpty() ? QStringLiteral("Unknown app") : appName;
    item.icon = appIcon;
    item.summary = stripMarkup(summary);
    item.body = stripMarkup(body);
    for (int i = 0; i + 1 < actions.size(); i += 2)
        item.actions.append(QVariantMap{{QStringLiteral("key"), actions[i]},
                                        {QStringLiteral("label"), actions[i + 1]}});
    item.urgency = qBound(0, hints.value(QStringLiteral("urgency"), 1).toInt(), 2);
    item.resident = hints.value(QStringLiteral("resident"), false).toBool();
    item.createdMs = QDateTime::currentMSecsSinceEpoch();
    const int timeout = expireTimeoutMs < 0 ? 6000 : expireTimeoutMs;
    item.bannerDeadlineMs = timeout == 0 ? 0 : item.createdMs + timeout;

    Item* existing = replacesId != 0 ? find(replacesId) : nullptr;
    if (existing) {
        item.id = replacesId;
        *existing = item;
    } else {
        item.id = m_nextId++;
        m_items.prepend(item);
        while (m_items.size() > 100) { // drop oldest, centre is not an archive
            removeBanner(m_items.last().id);
            m_items.removeLast();
        }
    }
    emit itemsChanged();
    // Focus/quiet: only critical breaks through with a banner.
    if (!m_focus || item.urgency >= 2) addBanner(item.id);
    return item.id;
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
void NotificationServer::closeNotification(uint id) { removeItem(id, 3); }
void NotificationServer::dismiss(uint id) { removeItem(id, 2); }
void NotificationServer::dismissGroup(const QString& app) {
    QVector<uint> ids;
    for (const Item& it : m_items) if (it.app == app) ids.append(it.id);
    for (uint id : ids) removeItem(id, 2);
}
void NotificationServer::clearAll() {
    QVector<uint> ids;
    for (const Item& it : m_items) ids.append(it.id);
    for (uint id : ids) removeItem(id, 2);
}
void NotificationServer::snooze(uint id, int minutes) {
    Item* it = find(id);
    if (!it) return;
    it->snoozedUntilMs = QDateTime::currentMSecsSinceEpoch()
                         + qint64(qMax(1, minutes)) * 60000;
    removeBanner(id);
    emit itemsChanged();
}
void NotificationServer::dismissBanner(uint id) { removeBanner(id); }
void NotificationServer::invokeAction(uint id, const QString& key) {
    Item* it = find(id);
    if (!it) return;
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
    if (m_focus == on) return;
    m_focus = on;
    QSettings settings;
    settings.setValue(QStringLiteral("notifications/focusMode"), on);
    emit focusModeChanged();
    if (on) { // quiet starts now: pull non-critical banners down
        QVector<uint> keep;
        for (uint id : m_bannerIds) {
            Item* it = find(id);
            if (it && it->urgency >= 2) keep.append(id);
        }
        if (keep != m_bannerIds) { m_bannerIds = keep; emit bannersChanged(); }
    }
}
void NotificationServer::sendTestNotification() {
    notify(QStringLiteral("Vision"), 0, QString(),
           QStringLiteral("Test notification"),
           QStringLiteral("Sent from Notification Centre to verify banners work."),
           {QStringLiteral("default"), QStringLiteral("Open")}, {}, -1);
}
void NotificationServer::tick() {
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
            it.bannerDeadlineMs = now + 6000;
            itemsDirty = true;
            if (!m_focus || it.urgency >= 2) {
                m_bannerIds.prepend(it.id);
                bannersDirty = true;
            }
        }
    }
    if (itemsDirty) emit itemsChanged();
    if (bannersDirty) emit bannersChanged();
}
void NotificationServer::seedDemoIfRequested() {
    // Screenshot/QA only, opt-in via env, every item labelled "(demo)" so
    // seeded content can never pass as real notifications.
    if (!qEnvironmentVariableIsSet("GLASS_DEMO_NOTIFICATIONS")) return;
    const QVariantMap normal{{QStringLiteral("urgency"), 1}};
    const QVariantMap critical{{QStringLiteral("urgency"), 2}};
    notify(QStringLiteral("Glass Mail (demo)"), 0, QString(),
           QStringLiteral("Demo: design review moved"),
           QStringLiteral("Demo content — not a real message."),
           {QStringLiteral("default"), QStringLiteral("Open"),
            QStringLiteral("archive"), QStringLiteral("Archive")}, normal, 0);
    notify(QStringLiteral("Glass Mail (demo)"), 0, QString(),
           QStringLiteral("Demo: weekly digest is ready"),
           QStringLiteral("Demo content for screenshot QA."),
           {QStringLiteral("default"), QStringLiteral("Open")}, normal, 0);
    notify(QStringLiteral("Glass Calendar (demo)"), 0, QString(),
           QStringLiteral("Demo: starts in 15 minutes"),
           QStringLiteral("Demo event reminder for screenshot QA."),
           {QStringLiteral("default"), QStringLiteral("Open"),
            QStringLiteral("snooze"), QStringLiteral("Snooze")}, normal, 0);
    notify(QStringLiteral("System (demo)"), 0, QString(),
           QStringLiteral("Demo: critical example"),
           QStringLiteral("Critical notifications banner even in Focus mode."),
           {QStringLiteral("default"), QStringLiteral("Open")}, critical, 0);
    // Keep the toast stack readable in screenshots: newest two only.
    while (m_bannerIds.size() > 2) m_bannerIds.removeLast();
    emit bannersChanged();
}
#include "notificationserver.moc"
