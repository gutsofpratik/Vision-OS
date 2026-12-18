// Test double for org.freedesktop.Notifications: logs every Notify call
// to stdout and, when FAKE_NOTIFICATIONS_SNOOZE=1 (or _DISMISS=1), emits
// ActionInvoked "snooze" (or "dismiss") one second after the first
// notification. Used only by run-logic-test.sh; never installed.
#include <QCoreApplication>
#include <QDBusConnection>
#include <QTimer>
#include <cstdio>

class FakeNotifications : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
public:
    Q_SCRIPTABLE QStringList GetCapabilities() {
        return {QStringLiteral("actions"), QStringLiteral("body")};
    }
    Q_SCRIPTABLE uint Notify(const QString& appName, uint replacesId,
                             const QString& appIcon, const QString& summary,
                             const QString& body, const QStringList& actions,
                             const QVariantMap&, int expireTimeout) {
        const uint id = ++m_nextId;
        std::printf("[fake-notifications] Notify id=%u app=%s replaces=%u icon=%s "
                    "summary=\"%s\" body=\"%s\" actions=%s expire=%d\n",
                    id, qPrintable(appName), replacesId, qPrintable(appIcon),
                    qPrintable(summary), qPrintable(body),
                    qPrintable(actions.join(QLatin1Char(','))), expireTimeout);
        std::fflush(stdout);
        const QString action =
            qEnvironmentVariableIsSet("FAKE_NOTIFICATIONS_SNOOZE")
                ? QStringLiteral("snooze")
            : qEnvironmentVariableIsSet("FAKE_NOTIFICATIONS_DISMISS")
                ? QStringLiteral("dismiss") : QString();
        if (!action.isEmpty() && id == 1) {
            QTimer::singleShot(1000, this, [this, id, action] {
                std::printf("[fake-notifications] emitting ActionInvoked id=%u %s\n",
                            id, qPrintable(action));
                std::fflush(stdout);
                emit ActionInvoked(id, action);
            });
        }
        return id;
    }
    Q_SCRIPTABLE void CloseNotification(uint) {}
    Q_SCRIPTABLE QStringList GetServerInformation(QString& vendor, QString& version,
                                                  QString& specVersion) {
        vendor = QStringLiteral("GlassOS tests");
        version = QStringLiteral("1");
        specVersion = QStringLiteral("1.2");
        return {QStringLiteral("fake-notifications")};
    }
signals:
    Q_SCRIPTABLE void ActionInvoked(uint id, const QString& actionKey);
    Q_SCRIPTABLE void NotificationClosed(uint id, uint reason);
private:
    uint m_nextId = 0;
};

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    FakeNotifications server;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()
        || !bus.registerObject(QStringLiteral("/org/freedesktop/Notifications"),
                               &server, QDBusConnection::ExportScriptableContents)
        || !bus.registerService(QStringLiteral("org.freedesktop.Notifications"))) {
        std::fprintf(stderr, "[fake-notifications] could not own "
                             "org.freedesktop.Notifications\n");
        return 1;
    }
    std::printf("[fake-notifications] ready\n");
    std::fflush(stdout);
    return app.exec();
}
#include "fake-notifications.moc"
