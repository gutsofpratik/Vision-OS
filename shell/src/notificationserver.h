#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVector>
class NotificationAdaptor;
// Notification centre + banner store, and the shell's
// org.freedesktop.Notifications D-Bus server (via NotificationAdaptor).
// Real implementation, honest limits:
//  - Capabilities advertised: "body" and "actions" only. Body markup is
//    NOT claimed; tags are stripped for display instead of rendered.
//  - No image-data / icon-static / sound hints, no inline reply.
//  - CloseNotification on an unknown id is ignored (spec suggests an
//    error reply; clients in the wild tolerate silence better).
//  - Registration never steals the name: if another daemon (mako, dunst,
//    Plasma) already owns org.freedesktop.Notifications, serviceRegistered
//    stays false and the centre shows why banners from apps won't arrive.
// Focus (quiet) mode: non-critical notifications skip the banner and land
// silently in the centre; critical (urgency 2) always banners. Persisted
// in QSettings. Snoozed items leave the centre list until they wake.
class NotificationServer : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Notifications)
    QML_SINGLETON
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged)
    Q_PROPERTY(QVariantList banners READ banners NOTIFY bannersChanged)
    Q_PROPERTY(int count READ count NOTIFY itemsChanged)
    Q_PROPERTY(int snoozedCount READ snoozedCount NOTIFY itemsChanged)
    Q_PROPERTY(bool focusMode READ focusMode WRITE setFocusMode NOTIFY focusModeChanged)
    Q_PROPERTY(bool serviceRegistered READ serviceRegistered NOTIFY serviceChanged)
    Q_PROPERTY(QString serviceError READ serviceError NOTIFY serviceChanged)
public:
    explicit NotificationServer(QObject* parent = nullptr);
    QVariantList items() const;    // centre list, newest first, snoozed excluded
    QVariantList banners() const;  // live toasts, newest first
    int count() const;
    int snoozedCount() const;
    bool focusMode() const { return m_focus; }
    bool serviceRegistered() const { return m_registered; }
    QString serviceError() const { return m_serviceError; }

    // Called by the D-Bus adaptor (freedesktop spec signatures).
    uint notify(const QString& appName, uint replacesId, const QString& appIcon,
                const QString& summary, const QString& body,
                const QStringList& actions, const QVariantMap& hints,
                int expireTimeoutMs);
    void closeNotification(uint id); // reason 3

    Q_INVOKABLE void setFocusMode(bool on);
    Q_INVOKABLE void dismiss(uint id);          // reason 2 (user)
    Q_INVOKABLE void dismissGroup(const QString& app);
    Q_INVOKABLE void clearAll();
    Q_INVOKABLE void snooze(uint id, int minutes);
    Q_INVOKABLE void dismissBanner(uint id);    // toast only; stays in centre
    Q_INVOKABLE void invokeAction(uint id, const QString& key);
    // Card-body click: invoke the sender's "default" action (opens the
    // app) when it declared one. Returns false when there is none, so
    // the caller can fall back (banner -> open centre) instead of
    // pretending a click did something.
    Q_INVOKABLE bool invokeDefaultAction(uint id);
    // Explicitly labelled self-test so the banner path can be verified
    // without another app; never seeded silently.
    Q_INVOKABLE void sendTestNotification();
signals:
    void itemsChanged();
    void bannersChanged();
    void focusModeChanged();
    void serviceChanged();
    // Forwarded to the adaptor, which re-emits them on the bus.
    void notificationClosed(uint id, uint reason);
    void actionInvoked(uint id, const QString& actionKey);
private:
    struct Item {
        uint id = 0;
        QString app, icon, summary, body;
        QVariantList actions; // [{key,label}]
        qint64 createdMs = 0;
        qint64 bannerDeadlineMs = 0; // 0 = banner does not auto-expire
        qint64 snoozedUntilMs = 0;   // 0 = not snoozed
        int urgency = 1;             // 0 low, 1 normal, 2 critical
        bool resident = false;
    };
    Item* find(uint id);
    QVariantMap toMap(const Item& it) const;
    void addBanner(uint id);
    void removeBanner(uint id);
    void removeItem(uint id, uint reason);
    void tick();
    void seedDemoIfRequested();
    QVector<Item> m_items;      // newest first
    QVector<uint> m_bannerIds;  // newest first
    uint m_nextId = 1;
    bool m_focus = false;
    bool m_registered = false;
    QString m_serviceError;
    QTimer m_tick;
    NotificationAdaptor* m_adaptor = nullptr;
};
