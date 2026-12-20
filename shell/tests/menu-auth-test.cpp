// Compat menu publish-auth integration test (run under a
// private session bus, see run-menu-auth-test.sh).
//
// This process is NOT a Glass app and NOT KWin (its exe is
// menu-auth-test), so over D-Bus it is exactly the forged
// publisher of the security finding:
//   * SetFocusedApp claiming org.glassos.files with a
//     recent:sh -c menu row must be rejected;
//   * SetFocusedWindow claiming a focused window must be
//     rejected (only the compositor may report focus);
//   * ClearFocusedApp must be rejected;
//   * a pre-shell squatter of org.glassos.ShellMenu must
//     receive no Glass publish/resign at all (publish-side
//     shell-owner verification holds the payload).
// And the real dbusmenu path must still work: this process
// registers its own com.canonical.dbusmenu, the (in-process,
// trusted) focus report binds its pid as focused, its real
// exported menu appears, a click on a real GetLayout id is
// dispatched to it, and a forged dbusId is refused.
#include "focusedapp.h"
#include "glassappmenu.h"
#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QThread>
#include <cstdio>
#include <unistd.h>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
    else std::printf("ok   %s\n", what);
    std::fflush(stdout);
}
static void spin(int ms = 300) {
    for (int i = 0; i < ms / 10; ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
}

// Minimal com.canonical.dbusmenu exporter: File > Open (id 2).
// Layout node marshaled by hand as (ia{sv}av), exactly as a
// real dbusmenu app sends it.
struct MenuNode {
    int id;
    QVariantMap props;
    QList<MenuNode> kids;
};
Q_DECLARE_METATYPE(MenuNode)
static QDBusArgument& operator<<(QDBusArgument& arg, const MenuNode& n) {
    arg.beginStructure();
    arg << n.id << n.props;
    arg.beginArray(qMetaTypeId<QDBusVariant>());
    for (const MenuNode& kid : n.kids) {
        QDBusVariant variant;
        variant.setVariant(QVariant::fromValue(kid));
        arg << variant;
    }
    arg.endArray();
    arg.endStructure();
    return arg;
}

static const QDBusArgument& operator>>(const QDBusArgument& arg,
                                       MenuNode& n) {
    arg.beginStructure();
    arg >> n.id >> n.props;
    arg.beginArray();
    while (!arg.atEnd()) {
        QDBusVariant v;
        arg >> v;
        n.kids << v.variant().value<MenuNode>();
    }
    arg.endArray();
    arg.endStructure();
    return arg;
}

class FakeDbusMenu : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.canonical.dbusmenu")
public:
    int clickedId = -1;
public slots:
    void GetLayout(int, int, const QStringList&) {
        const MenuNode root{0, {}, {
            {1, {{"label", QStringLiteral("File")},
                 {"children-display", QStringLiteral("submenu")}}, {
                {2, {{"label", QStringLiteral("Open")},
                     {"enabled", true}}, {}}}}}};
        QDBusArgument layout;
        layout << root;
        QDBusMessage reply = message().createReply();
        reply << uint(1) << QVariant::fromValue(layout);
        QDBusConnection::sessionBus().send(reply);
    }
    void Event(int id, const QString& type, const QDBusVariant&, uint) {
        if (type == QStringLiteral("clicked")) clickedId = id;
    }
};

// Counts legacy ActionInvoked broadcasts: after the
// broadcast-removal fix the shell must emit none, ever.
class BroadcastListener : public QObject {
    Q_OBJECT
public:
    int count = 0;
public slots:
    void onAction(const QString&, const QString&) { ++count; }
};

// Pre-shell squatter of org.glassos.ShellMenu: counts the
// publishes/clears it receives. Publish-side owner
// verification must keep both at zero -- the payload
// (appId/title/menus) is held, never leaked to whoever
// claimed the well-known name first.
class SquatterMenu : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.glassos.ShellMenu")
public:
    int setCount = 0;
    int clearCount = 0;
public slots:
    void SetFocusedApp(const QString&, const QString&,
                       const QString&, const QString&,
                       bool, bool, bool) { ++setCount; }
    void ClearFocusedApp(const QString&) { ++clearCount; }
};

static void callAsync(QDBusConnection bus, const QDBusMessage& msg) {
    // Same process hosts server + client: a blocking call
    // would deadlock the single thread, so send async and spin.
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg));
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished,
                     watcher, [watcher] {
        if (watcher->isError())
            std::printf("call error: %s %s\n",
                        qPrintable(watcher->error().name()),
                        qPrintable(watcher->error().message()));
        watcher->deleteLater();
    });
    spin(1000);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    qDBusRegisterMetaType<MenuNode>();
    // Squatter-receive phase, before any shell exists: a
    // same-uid process claims org.glassos.ShellMenu first.
    // A Glass app publishing now must NOT deliver its
    // appId/title/menus (or its resign) to the squatter;
    // the owner exe (this test binary, not an installed
    // glass-shell) fails verification and the payload is
    // held with bounded retry instead.
    {
        SquatterMenu squatter;
        QDBusConnection squatBus = QDBusConnection::connectToBus(
            QDBusConnection::SessionBus,
            QStringLiteral("menu-auth-squatter"));
        expect(squatBus.isConnected(), "squatter bus connected");
        expect(squatBus.registerObject(
                   QStringLiteral("/org/glassos/ShellMenu"),
                   &squatter, QDBusConnection::ExportAllSlots),
               "squatter object exported");
        expect(squatBus.registerService(
                   QStringLiteral("org.glassos.ShellMenu")),
               "squatter claimed ShellMenu name");
        {
            GlassAppMenu earlyMenu;
            earlyMenu.publishFocused(
                QStringLiteral("org.glassos.files"),
                QStringLiteral("Files"),
                QStringLiteral("Secret Documents"),
                QStringLiteral(
                    "[{\"title\":\"File\",\"items\":[{\"label\":"
                    "\"New\",\"action\":\"app:new\"}]}]"),
                false, false, false);
            spin(1600); // verify + several bounded retries
            expect(squatter.setCount == 0,
                   "squatter received no SetFocusedApp publish");
            earlyMenu.publishFocused(
                QStringLiteral("org.glassos.files"),
                QStringLiteral("Files"),
                QStringLiteral("Other Secret"),
                QStringLiteral("[]"), false, true, false);
            spin(1200);
            expect(squatter.setCount == 0,
                   "squatter received no re-publish either");
            earlyMenu.resignFocused(
                QStringLiteral("org.glassos.files"));
            spin(1200);
            expect(squatter.clearCount == 0,
                   "squatter received no ClearFocusedApp");
        } // earlyMenu destroyed: held payload + timer die
        squatBus.unregisterService(
            QStringLiteral("org.glassos.ShellMenu"));
        QDBusConnection::disconnectFromBus(
            QStringLiteral("menu-auth-squatter"));
        spin();
    }
    FocusedApp fa; // registers org.glassos.ShellMenu + registrar
    QDBusConnection client =
        QDBusConnection::connectToBus(QDBusConnection::SessionBus,
                                      QStringLiteral("menu-auth-client"));
    expect(client.isConnected(), "client bus connected");
    spin();

    const QString desktopBar = fa.appName();
    // Forged publish: fake focused app + recent:sh -c row.
    {
        QDBusMessage msg = QDBusMessage::createMethodCall(
            QStringLiteral("org.glassos.ShellMenu"),
            QStringLiteral("/org/glassos/ShellMenu"),
            QStringLiteral("org.glassos.ShellMenu"),
            QStringLiteral("SetFocusedApp"));
        msg << QStringLiteral("org.glassos.files")
            << QStringLiteral("Files") << QStringLiteral("Documents")
            << QStringLiteral(
                   "[{\"title\":\"File\",\"items\":[{\"label\":\"Pwn\","
                   "\"action\":\"recent:sh -c id\"}]}]")
            << false << false << false;
        callAsync(client, msg);
        expect(fa.appName() == desktopBar
                   && fa.menuSource() != QStringLiteral("glass"),
               "forged SetFocusedApp rejected");
    }
    // Forged focus report: only KWin may report focus.
    {
        QDBusMessage msg = QDBusMessage::createMethodCall(
            QStringLiteral("org.glassos.ShellMenu"),
            QStringLiteral("/org/glassos/ShellMenu"),
            QStringLiteral("org.glassos.ShellMenu"),
            QStringLiteral("SetFocusedWindow"));
        msg << QStringLiteral("GitHub — Firefox")
            << QStringLiteral("org.mozilla.firefox")
            << QStringLiteral("firefox") << int(::getpid())
            << false << false;
        callAsync(client, msg);
        expect(fa.appName() == desktopBar,
               "forged SetFocusedWindow rejected");
    }
    // Real dbusmenu: register our own exported menu.
    FakeDbusMenu exporter;
    expect(client.registerObject(QStringLiteral("/MenuBar"), &exporter,
                                 QDBusConnection::ExportAllSlots),
           "dbusmenu object exported");
    {
        QDBusMessage msg = QDBusMessage::createMethodCall(
            QStringLiteral("com.canonical.AppMenu.Registrar"),
            QStringLiteral("/com/canonical/AppMenu/Registrar"),
            QStringLiteral("com.canonical.AppMenu.Registrar"),
            QStringLiteral("RegisterWindow"));
        msg << uint(42) << QDBusObjectPath(QStringLiteral("/MenuBar"));
        callAsync(client, msg);
        spin(1000);
        // Registered but not focused: must not hijack the bar.
        expect(fa.menuSource() != QStringLiteral("dbusmenu"),
               "unfocused dbusmenu does not hijack bar");
    }
    // Compositor focus binding (in-process trusted report, as
    // KWin would send): our pid is the focused window.
    fa.SetFocusedWindow(QStringLiteral("GitHub — Firefox"),
                        QStringLiteral("org.mozilla.firefox"),
                        QStringLiteral("firefox"), int(::getpid()),
                        false, false);
    spin();
    expect(fa.menuSource() == QStringLiteral("dbusmenu"),
           "focused owner's dbusmenu shown");
    bool realItem = false;
    for (const QVariant& m : fa.menus()) {
        const QVariantMap menu = m.toMap();
        if (menu.value(QStringLiteral("title")).toString()
                != QStringLiteral("File"))
            continue;
        for (const QVariant& i :
             menu.value(QStringLiteral("items")).toList()) {
            const QVariantMap it = i.toMap();
            if (it.value(QStringLiteral("label")).toString()
                    == QStringLiteral("Open")
                && it.value(QStringLiteral("dbusId")).toInt() == 2)
                realItem = true;
        }
    }
    expect(realItem, "real dbusmenu item present with its id");
    // Forged clear while dbusmenu app focused: rejected.
    {
        QDBusMessage msg = QDBusMessage::createMethodCall(
            QStringLiteral("org.glassos.ShellMenu"),
            QStringLiteral("/org/glassos/ShellMenu"),
            QStringLiteral("org.glassos.ShellMenu"),
            QStringLiteral("ClearFocusedApp"));
        msg << QStringLiteral("org.mozilla.firefox");
        callAsync(client, msg);
        expect(fa.menuSource() == QStringLiteral("dbusmenu"),
               "forged ClearFocusedApp rejected");
    }
    // Click dispatch: real id reaches the owner, forged refused.
    expect(!fa.invokeAction(QStringLiteral("app:dbusmenu"), 9999),
           "forged dbusId refused");
    spin();
    expect(exporter.clickedId == -1, "forged click not dispatched");
    expect(fa.invokeAction(QStringLiteral("app:dbusmenu"), 2),
           "real dbusId dispatched");
    spin(1000);
    expect(exporter.clickedId == 2, "owner received clicked event");

    // Zero-pid focus report: no binding, no dispatch. The
    // reporter naming no window (pid 0) must not keep the
    // previous owner's menus clickable.
    exporter.clickedId = -1;
    fa.SetFocusedWindow(QStringLiteral("GitHub — Firefox"),
                        QStringLiteral("org.mozilla.firefox"),
                        QStringLiteral("firefox"), 0, false, false);
    spin();
    expect(!fa.invokeAction(QStringLiteral("app:dbusmenu"), 2),
           "zero-pid focus: dbusmenu dispatch refused");
    spin();
    expect(exporter.clickedId == -1,
           "zero-pid focus: click not dispatched");

    // Zero-pid report must not keep self-reported Glass menus
    // on a class-name resemblance either: exact pid binding
    // or profile menus, publisher cleared.
    fa.SetFocusedApp(QStringLiteral("org.glassos.files"),
                     QStringLiteral("Files"),
                     QStringLiteral("Documents"),
                     QStringLiteral(
                         "[{\"title\":\"File\",\"items\":[{\"label\":"
                         "\"New\",\"action\":\"app:new\"}]}]"),
                     false, false, false);
    spin();
    expect(fa.menuSource() == QStringLiteral("glass"),
           "in-process glass publish applied (trusted path)");
    fa.SetFocusedWindow(QStringLiteral("Documents"),
                        QStringLiteral("org.glassos.files"),
                        QStringLiteral("glass-files"), 0,
                        false, false);
    spin();
    expect(fa.menuSource() != QStringLiteral("glass"),
           "zero-pid report does not keep glass menus");

    // No broadcast fallback + click-time focus binding: with
    // no verified, focus-bound publisher, a glass verb is
    // refused and nothing is broadcast for any listener (or
    // ShellMenu squatter) to claim. Previously this emitted
    // ActionInvoked up to three times per click.
    BroadcastListener listener;
    expect(client.connect(QStringLiteral("org.glassos.ShellMenu"),
                          QStringLiteral("/org/glassos/ShellMenu"),
                          QStringLiteral("org.glassos.ShellMenu"),
                          QStringLiteral("ActionInvoked"),
                          &listener,
                          SLOT(onAction(QString,QString))),
           "broadcast listener match installed");
    spin();
    expect(!fa.invokeAction(QStringLiteral("app:undo"), -1),
           "no verified publisher: glass verb refused");
    fa.SetFocusedApp(QStringLiteral("org.glassos.files"),
                     QStringLiteral("Files"),
                     QStringLiteral("Documents"),
                     QStringLiteral(
                         "[{\"title\":\"File\",\"items\":[{\"label\":"
                         "\"Undo\",\"action\":\"app:undo\"}]}]"),
                     false, true, false);
    spin();
    expect(fa.menuSource() == QStringLiteral("glass"),
           "glass menus shown again for focus-binding check");
    // Publisher pid 0 / window pid 0: not focus-bound.
    expect(!fa.invokeAction(QStringLiteral("app:undo"), -1),
           "unbound publisher: glass verb refused at click");
    spin(1000);
    expect(listener.count == 0,
           "no ActionInvoked broadcast emitted");

    // App side: a squatter broadcasting ActionInvoked (the
    // legacy path) must not reach the Glass app at all, and
    // a directed MenuAction from a non-shell sender is
    // rejected by the credential check.
    GlassAppMenu menu;
    int delivered = 0;
    QObject::connect(&menu, &GlassAppMenu::actionInvoked,
                     &menu, [&delivered](const QString&) {
                         ++delivered;
                     });
    menu.publishFocused(QStringLiteral("org.glassos.files"),
                        QStringLiteral("Files"),
                        QStringLiteral("Documents"),
                        QStringLiteral("[]"), false, false, false);
    spin();
    {
        QDBusMessage fake = QDBusMessage::createSignal(
            QStringLiteral("/org/glassos/ShellMenu"),
            QStringLiteral("org.glassos.ShellMenu"),
            QStringLiteral("ActionInvoked"));
        fake << QStringLiteral("org.glassos.files")
             << QStringLiteral("close");
        client.send(fake);
        spin(1000);
        expect(delivered == 0,
               "squatter ActionInvoked broadcast ignored");
    }
    {
        QDBusMessage msg = QDBusMessage::createMethodCall(
            QStringLiteral("org.glassos.ShellMenu"),
            QStringLiteral("/org/glassos/AppMenu"),
            QStringLiteral("org.glassos.AppMenu"),
            QStringLiteral("MenuAction"));
        msg << QStringLiteral("org.glassos.files")
            << QStringLiteral("undo");
        callAsync(client, msg);
        expect(delivered == 0,
               "directed MenuAction from non-shell rejected");
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
#include "menu-auth-test.moc"
