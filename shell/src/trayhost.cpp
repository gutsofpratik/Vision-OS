#include "trayhost.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>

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
        bus.registerService(QStringLiteral("org.kde.StatusNotifierHost-glass"));
        m_hostRegistered = true;
    }
    auto* watcher = new QDBusServiceWatcher(
        QString(), bus, QDBusServiceWatcher::WatchForUnregistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceUnregistered, this,
            [this](const QString& service) {
        bool any = false;
        for (auto it = m_byKey.begin(); it != m_byKey.end();) {
            if (it.key().section(QLatin1Char('\n'), 0, 0) == service) {
                m_registered.removeAll(service + it.key().section(QLatin1Char('\n'), 1));
                emit StatusNotifierItemUnregistered(service + it.key().section(QLatin1Char('\n'), 1));
                it = m_byKey.erase(it); any = true;
            } else ++it;
        }
        if (any) rebuild();
    });
}

void TrayHost::RegisterStatusNotifierHost(const QString&) {
    if (!m_hostRegistered) {
        m_hostRegistered = true;
        emit StatusNotifierHostRegistered();
        emit changed();
    }
}

void TrayHost::RegisterStatusNotifierItem(const QString& serviceOrPath) {
    // Spec: argument is either a service name (item at
    // /StatusNotifierItem) or an object path on the caller's bus
    // name. Resolve both.
    QString service = message().service();
    QString path = QStringLiteral("/StatusNotifierItem");
    if (serviceOrPath.startsWith(QLatin1Char('/')))
        path = serviceOrPath;
    else if (!serviceOrPath.isEmpty())
        service = serviceOrPath;
    if (service.isEmpty()) return;
    const QString key = service + QLatin1Char('\n') + path;
    if (!m_byKey.contains(key)) {
        m_byKey.insert(key, {{"service", service}, {"path", path},
                             {"title", QString()}, {"icon", QString()},
                             {"status", QStringLiteral("Active")}});
        m_registered << service + path;
        emit StatusNotifierItemRegistered(service + path);
        // Live updates: the item's own change signals.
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
    }
    fetchItem(service, path);
}

void TrayHost::fetchItem(const QString& service, const QString& path) {
    QDBusMessage msg = QDBusMessage::createMethodCall(
        service, path, QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("GetAll"));
    msg << QStringLiteral("org.kde.StatusNotifierItem");
    auto* watcher = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, service, path] {
        watcher->deleteLater();
        if (watcher->isError()) return;
        // Bare message: a{sv} arrives as QDBusArgument, and
        // QVariant::toMap() on it is empty -- title/icon/status
        // silently never fetched. Demarshal explicitly.
        const QVariantMap props = qdbus_cast<QVariantMap>(
            watcher->reply().arguments().value(0));
        const QString key = service + QLatin1Char('\n') + path;
        if (!m_byKey.contains(key)) return;
        QVariantMap item = m_byKey.value(key);
        item[QStringLiteral("title")] =
            props.value(QStringLiteral("Title")).toString();
        item[QStringLiteral("id")] =
            props.value(QStringLiteral("Id")).toString();
        item[QStringLiteral("icon")] =
            props.value(QStringLiteral("IconName")).toString();
        item[QStringLiteral("status")] =
            props.value(QStringLiteral("Status"),
                        QStringLiteral("Active")).toString();
        // IconPixmap-only items (no IconName) still register and
        // activate; the bar falls back to a generic glyph rather
        // than dropping the item (pixmap rendering is QML-side).
        item[QStringLiteral("hasIconPixmap")] =
            props.contains(QStringLiteral("IconPixmap"));
        item[QStringLiteral("menuPath")] =
            props.value(QStringLiteral("Menu")).value<QDBusObjectPath>().path();
        m_byKey.insert(key, item);
        rebuild();
    });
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
void TrayHost::activate(const QString& s, const QString& p, int x, int y) {
    callItem(s, p, QStringLiteral("Activate"), {x, y});
}
void TrayHost::secondaryActivate(const QString& s, const QString& p,
                                 int x, int y) {
    callItem(s, p, QStringLiteral("SecondaryActivate"), {x, y});
}
void TrayHost::scroll(const QString& s, const QString& p, int delta,
                      const QString& orientation) {
    callItem(s, p, QStringLiteral("Scroll"), {delta, orientation});
}

void TrayHost::onItemChanged() {
    fetchItem(message().service(), message().path());
}
void TrayHost::onItemStatusChanged(const QString&) {
    fetchItem(message().service(), message().path());
}
