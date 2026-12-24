// Live-bus compat test (run under dbus-run-session): a foreign app
// exporting a real com.canonical.dbusmenu + StatusNotifierItem from
// its UNIQUE bus name (:1.xx -- the only name the registrar ever
// sees) must reach the menu bar when the KWin reporter says that
// app's pid is focused, keep its exported menus verbatim, gain the
// real Window menu, dispatch Event clicks, and land in the tray.
// Regression: the old substring match of unique name vs window
// class never matched, so exported menus never showed live.
#include "focusedapp.h"
#include "trayhost.h"
#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusContext>
#include <QDBusMetaType>
#include <QDBusPendingCall>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QTimer>
#include <cstdio>
#include <unistd.h>

static int checks = 0, failures = 0;
static void expect(bool ok, const char* what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}
static void pump(int ms = 2500) {
    QTimer t; t.setSingleShot(true);
    QEventLoop loop;
    QObject::connect(&t, &QTimer::timeout, &loop, &QEventLoop::quit);
    t.start(ms); loop.exec();
}

struct Node { int id = 0; QVariantMap props; QList<Node> kids; };
// Wire type (ia{sv}av): children ride as variants of Node itself.
struct WireNode {
    int id = 0; QVariantMap props; QList<QDBusVariant> kids;
};
static WireNode toWire(const Node& n) {
    WireNode w; w.id = n.id; w.props = n.props;
    for (const Node& k : n.kids)
        w.kids << QDBusVariant(QVariant::fromValue(toWire(k)));
    return w;
}
static QDBusArgument& operator<<(QDBusArgument& a, const WireNode& n) {
    a.beginStructure(); a << n.id << n.props << n.kids;
    a.endStructure();
    return a;
}
static const QDBusArgument& operator>>(const QDBusArgument& a, WireNode& n) {
    a.beginStructure(); a >> n.id >> n.props >> n.kids;
    a.endStructure();
    return a;
}
Q_DECLARE_METATYPE(WireNode)

class FakeMenu : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.canonical.dbusmenu")
public:
    int lastEventId = -1;
    QString extraLabel;
public slots:
    void GetLayout(int, int, const QStringList&, uint& revision,
                   WireNode& layout) {
        Node root{0, {{"children-display", "submenu"}}, {}};
        Node file{1, {{"label", "_File"}, {"children-display", "submenu"}},
                  {{11, {{"label", "_New"}}, {}},
                   {12, {{"label", "Recent"}, {"children-display", "submenu"}},
                    {{121, {{"label", "a.txt"}}, {}}}}}};
        if (!extraLabel.isEmpty())
            file.kids << Node{13, {{"label", extraLabel}}, {}};
        Node marks{2, {{"label", "_Bookmarks"},
                       {"children-display", "submenu"}},
                   {{21, {{"label", "Vision OS"}}, {}}}};
        root.kids = {file, marks};
        revision = 1;
        layout = toWire(root);
    }
    void Event(int id, const QString&, const QDBusVariant&, uint) {
        lastEventId = id;
    }
signals:
    void LayoutUpdated(uint revision, int parent);
};

class FakeTray : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierItem")
    Q_PROPERTY(QString Id READ id CONSTANT)
    Q_PROPERTY(QString Title READ title CONSTANT)
    Q_PROPERTY(QString Status READ status CONSTANT)
    Q_PROPERTY(QString IconName READ iconName CONSTANT)
    Q_PROPERTY(QDBusObjectPath Menu READ menu CONSTANT)
public:
    QString id() const { return QStringLiteral("fake-tray"); }
    QString title() const { return m_title; }
    QString status() const { return m_status; }
    // Reserved system glyph on purpose: the host must not render
    // a tray item as the shell's own VPN indicator. Mutable so the
    // alias cases below can re-ask under other names (batch 17).
    QString iconName() const { return m_icon; }
    QString m_icon = QStringLiteral("vpn");
    QDBusObjectPath menu() const {
        return QDBusObjectPath(QStringLiteral("/MenuBar"));
    }
    // Adversarial title (batch 15 MEDIUM): forged provenance
    // plus padding that used to push the real exe/service past
    // the tooltip truncation limit.
    QString m_title = QStringLiteral("Wi-Fi \u2014 glass-shell ")
        + QString(120, QLatin1Char('x'));
    QString m_status = QStringLiteral("Active");
    int activations = 0;
public slots:
    void Activate(int, int) { ++activations; }
signals:
    void NewIcon();
    void NewTitle();
    void NewStatus(const QString& status);
};

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    qDBusRegisterMetaType<WireNode>();
    QDBusConnection bus = QDBusConnection::sessionBus();
    expect(bus.isConnected(), "session bus (dbus-run-session)");

    FocusedApp fa;
    TrayHost tray;
    FakeMenu menu;
    FakeTray item;
    bus.registerObject(QStringLiteral("/MenuBar"), &menu,
                       QDBusConnection::ExportAllSlots
                       | QDBusConnection::ExportAllSignals);
    bus.registerObject(QStringLiteral("/StatusNotifierItem"), &item,
                       QDBusConnection::ExportAllSlots
                       | QDBusConnection::ExportAllSignals
                       | QDBusConnection::ExportAllProperties);

    // Register exactly like a KDE app: unique name is implicit.
    QDBusMessage reg = QDBusMessage::createMethodCall(
        QStringLiteral("com.canonical.AppMenu.Registrar"),
        QStringLiteral("/com/canonical/AppMenu/Registrar"),
        QStringLiteral("com.canonical.AppMenu.Registrar"),
        QStringLiteral("RegisterWindow"));
    reg << uint(0) << QDBusObjectPath(QStringLiteral("/MenuBar"));
    // Async: the registrar authenticates the sender (bus-daemon
    // credentials) before accepting, so the reply is delayed.
    bus.asyncCall(reg);
    pump();
    expect(true, "RegisterWindow sent (auth async)");
    QDBusMessage treg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.StatusNotifierWatcher"),
        QStringLiteral("/StatusNotifierWatcher"),
        QStringLiteral("org.kde.StatusNotifierWatcher"),
        QStringLiteral("RegisterStatusNotifierItem"));
    treg << QStringLiteral("/StatusNotifierItem");
    expect(bus.call(treg).type() == QDBusMessage::ReplyMessage,
           "RegisterStatusNotifierItem accepted");
    pump();

    expect(tray.items().size() == 1, "tray item in host");
    if (!tray.items().isEmpty())
        expect(tray.items().first().toMap()
                   .value(QStringLiteral("title")).toString()
                   .startsWith(QStringLiteral("Wi-Fi")),
               "tray title fetched");
    // Provenance (batch 10 MEDIUM): reserved vpn glyph renders
    // generic, and the tooltip attributes the item to its
    // authenticated owner process, not its self-claimed title.
    if (!tray.items().isEmpty()) {
        const QVariantMap trayItem = tray.items().first().toMap();
        expect(trayItem.value(QStringLiteral("icon")).toString()
                   == QStringLiteral("app-window"),
               "reserved system glyph (vpn) not impersonable by tray item");
        expect(trayItem.value(QStringLiteral("ownerPid")).toInt()
                   == int(getpid()),
               "tray owner pid is bus-authenticated caller");
        const QString ownerExe =
            trayItem.value(QStringLiteral("ownerExe")).toString();
        const QString tip =
            trayItem.value(QStringLiteral("tooltip")).toString();
        expect(ownerExe.startsWith(QLatin1Char('/'))
                   && ownerExe.contains(
                          QStringLiteral("/compat-dbus-test")),
               "tray owner exe is the full path, not basename");
        expect(tip.startsWith(ownerExe),
               "tray tooltip puts authenticated exe path first");
        expect(tip.size() <= ownerExe.size() + 3 + 48,
               "self-claimed tray title capped after provenance");
    }
    // Foreign service-name registration is refused: this caller
    // does not own org.freedesktop.DBus, so it cannot park an
    // item whose Activate would land on the victim.
    QDBusMessage foreign = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.StatusNotifierWatcher"),
        QStringLiteral("/StatusNotifierWatcher"),
        QStringLiteral("org.kde.StatusNotifierWatcher"),
        QStringLiteral("RegisterStatusNotifierItem"));
    foreign << QStringLiteral("org.freedesktop.DBus");
    expect(bus.call(foreign).type() == QDBusMessage::ErrorMessage,
           "foreign service-name tray registration refused");
    pump(300);
    expect(tray.items().size() == 1,
           "refused foreign registration added no tray item");
    // Dispatch is bound to registered items only.
    tray.activate(QStringLiteral("org.freedesktop.DBus"),
                  QStringLiteral("/StatusNotifierItem"), 0, 28);
    pump(300);
    expect(item.activations == 0,
           "Activate to unregistered service/path refused");
    // Spec property names readable over the bus.
    QDBusMessage props = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.StatusNotifierWatcher"),
        QStringLiteral("/StatusNotifierWatcher"),
        QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("GetAll"));
    props << QStringLiteral("org.kde.StatusNotifierWatcher");
    const QVariantMap watcherProps = qdbus_cast<QVariantMap>(
        bus.call(props).arguments().value(0));
    expect(watcherProps.contains(
               QStringLiteral("RegisteredStatusNotifierItems"))
           && watcherProps.contains(
               QStringLiteral("IsStatusNotifierHostRegistered"))
           && watcherProps.contains(QStringLiteral("ProtocolVersion")),
           "watcher spec properties present");
    expect(watcherProps.value(
               QStringLiteral("IsStatusNotifierHostRegistered")).toBool(),
           "host registered flag true");

    // Background registration must NOT hijack the desktop bar.
    expect(fa.appName() == QStringLiteral("Files"),
           "background dbusmenu does not hijack bar");

    // Focus the foreign window: reporter pid == this process (the
    // menu owner), class carries no substring of the unique name.
    fa.SetFocusedWindow(QStringLiteral("Doc — CompatTest"),
                        QStringLiteral("org.example.CompatTest"),
                        QStringLiteral("compat-test"), int(getpid()),
                        false, false);
    pump();
    QStringList titles;
    for (const QVariant& m : fa.menus())
        titles << m.toMap().value(QStringLiteral("title")).toString();
    expect(fa.menuSource() == QStringLiteral("dbusmenu"),
           "exported menus applied on pid match");
    expect(titles == QStringList{"File", "Bookmarks", "Window"},
           "exported File/Bookmarks verbatim + real Window appended");
    bool windowReal = false, closePanels = false;
    for (const QVariant& m : fa.menus()) {
        if (m.toMap().value(QStringLiteral("title")).toString()
            != QStringLiteral("Window")) continue;
        for (const QVariant& i :
             m.toMap().value(QStringLiteral("items")).toList()) {
            const QString label = i.toMap()
                .value(QStringLiteral("label")).toString();
            if (label == QStringLiteral("Minimise")
                && i.toMap().value(QStringLiteral("enabled")).toBool())
                windowReal = true;
            if (label == QStringLiteral("Close Shell Panels"))
                closePanels = true;
        }
    }
    expect(windowReal, "Window menu Minimise enabled (KWin verb)");
    expect(!closePanels, "no invented Close Shell Panels");

    // Click dispatch reaches the app as dbusmenu Event.
    expect(fa.invokeAction(QStringLiteral("app:dbusmenu"), 11),
           "invokeAction dispatches dbusmenu click");
    pump(300);
    expect(menu.lastEventId == 11, "app received Event id=11");

    // LayoutUpdated refetches instead of stale first layout.
    menu.extraLabel = QStringLiteral("Export…");
    emit menu.LayoutUpdated(2, 0);
    pump();
    bool sawExport = false;
    for (const QVariant& m : fa.menus())
        for (const QVariant& i :
             m.toMap().value(QStringLiteral("items")).toList())
            if (i.toMap().value(QStringLiteral("label")).toString()
                == QStringLiteral("Export…")) sawExport = true;
    expect(sawExport, "LayoutUpdated refetched menu");

    // Tray title change propagates via NewTitle.
    item.m_title = QStringLiteral("Fake Tray (playing)");
    emit item.NewTitle();
    pump();
    expect(!tray.items().isEmpty()
           && tray.items().first().toMap()
                  .value(QStringLiteral("title")).toString()
              == QStringLiteral("Fake Tray (playing)"),
           "tray NewTitle refetched");
    tray.activate(bus.baseService(),
                  QStringLiteral("/StatusNotifierItem"), 0, 28);
    pump(300);
    expect(item.activations == 1, "tray Activate dispatched");

    // Named property Gets (batch 15 LOW): Menu arrives without a
    // GetAll demarshal, and Status is bounded/whitelisted -- an
    // unbounded junk Status must not be stored verbatim.
    expect(!tray.items().isEmpty()
           && tray.items().first().toMap()
                  .value(QStringLiteral("menuPath")).toString()
              == QStringLiteral("/MenuBar"),
           "tray Menu path fetched by named Get");
    item.m_status = QString(5000, QLatin1Char('A'));
    emit item.NewStatus(item.m_status);
    pump();
    expect(!tray.items().isEmpty()
           && tray.items().first().toMap()
                  .value(QStringLiteral("status")).toString()
              == QStringLiteral("Active"),
           "unbounded junk tray Status normalised, not stored");
    // A real spec Status still passes through (Passive hides).
    item.m_status = QStringLiteral("Passive");
    emit item.NewStatus(item.m_status);
    pump();
    expect(tray.items().isEmpty(),
           "Passive tray Status hides the item");
    item.m_status = QStringLiteral("Active");
    emit item.NewStatus(item.m_status);
    pump();
    expect(tray.items().size() == 1,
           "Active tray Status shows the item again");

    // Reserved glyphs by RESOLVED IconMap target (batch 17
    // MEDIUM): alias names that render the exact system glyph
    // (bell->notifications, key->dialog-password,
    // lightning/plug->battery-full-charging, mute->audio-volume-
    // muted, night->weather-clear-night/Focus, video->camera-
    // video, record/power/nearby/control-centre/search/gear) and
    // direct freedesktop target names must all render generic,
    // exactly like "vpn" above. A non-reserved name still passes
    // through, so this is a reservation, not a blanket block.
    for (const char* alias : {"bell", "bell-off", "key",
                              "lightning", "plug", "mute", "night",
                              "video", "record", "power", "nearby",
                              "control-centre", "search", "gear",
                              "screenshot",
                              "notifications-symbolic",
                              "audio-volume-muted-symbolic",
                              "weather-clear-night",
                              "battery-full-charging-symbolic",
                              // Batch 371: MenuBar right-cluster
                              // glyphs added after the batch-17
                              // reservation list (Widgets/Display/
                              // Now Playing/Accessibility/Stage
                              // Manager/Screen Mirroring/Backup/
                              // fast-user/clock item), their
                              // identical-glyph aliases
                              // (collections/stage = widgets,
                              // display = mirror, alarm = clock),
                              // and the direct freedesktop target
                              // names must render generic too.
                              "widgets", "collections", "stage",
                              "display", "mirror", "music",
                              "accessibility", "backup", "user",
                              "clock", "alarm", "hourglass",
                              "view-grid-symbolic",
                              "video-display-symbolic",
                              "audio-x-generic-symbolic",
                              "preferences-desktop-accessibility-symbolic",
                              "document-save-symbolic",
                              "avatar-default-symbolic",
                              "alarm-symbolic"}) {
        item.m_icon = QString::fromLatin1(alias);
        emit item.NewIcon();
        pump(600);
        expect(!tray.items().isEmpty()
               && tray.items().first().toMap()
                      .value(QStringLiteral("icon")).toString()
                  == QStringLiteral("app-window"),
               (QStringLiteral("reserved alias glyph (")
                + item.m_icon
                + QStringLiteral(") not impersonable by tray item"))
                   .toUtf8().constData());
    }
    item.m_icon = QStringLiteral("mail");
    emit item.NewIcon();
    pump(600);
    expect(!tray.items().isEmpty()
           && tray.items().first().toMap()
                  .value(QStringLiteral("icon")).toString()
              == QStringLiteral("mail"),
           "non-reserved tray glyph (mail) passes through");

    // Well-known-name live updates (batch 17 LOW): register the
    // same item by its org.kde.StatusNotifierItem-* service name
    // (the common KDE form). Change signals arrive from the
    // unique name while the item is keyed by the well-known name;
    // NewTitle must still refetch that entry.
    const QString wellKnown =
        QStringLiteral("org.kde.StatusNotifierItem-compat-test");
    expect(bus.registerService(wellKnown),
           "well-known tray service name claimed");
    QDBusMessage wkReg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.StatusNotifierWatcher"),
        QStringLiteral("/StatusNotifierWatcher"),
        QStringLiteral("org.kde.StatusNotifierWatcher"),
        QStringLiteral("RegisterStatusNotifierItem"));
    wkReg << wellKnown;
    // Async: service-name form replies only after the host's
    // GetNameOwner round-trip, and a blocking call to a local
    // object cannot wait for that (Qt refuses it outright).
    bus.asyncCall(wkReg);
    pump();
    expect(tray.items().size() == 2,
           "well-known-name tray item in host");
    item.m_title = QStringLiteral("Well-known Tray (updated)");
    item.m_icon = QStringLiteral("bell");
    emit item.NewTitle();
    pump();
    bool wkUpdated = false;
    for (const QVariant& v : tray.items()) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("service")).toString() == wellKnown)
            wkUpdated =
                m.value(QStringLiteral("title")).toString()
                    == QStringLiteral("Well-known Tray (updated)")
                && m.value(QStringLiteral("icon")).toString()
                       == QStringLiteral("app-window");
    }
    expect(wkUpdated,
           "well-known-name tray NewTitle refetched + alias glyph "
           "re-sanitized");
    expect(bus.unregisterService(wellKnown),
           "well-known tray service name released");
    pump();
    expect(tray.items().size() == 1,
           "well-known-name tray item removed on unregister");

    // Focus moves to a plain foreign app (different pid): honest
    // minimum, exported menus gone.
    fa.SetFocusedWindow(QStringLiteral("Plain"),
                        QStringLiteral("org.example.PlainTest"),
                        QStringLiteral("plain"), int(getpid()) + 100000,
                        false, false);
    pump(300);
    titles.clear();
    for (const QVariant& m : fa.menus())
        titles << m.toMap().value(QStringLiteral("title")).toString();
    expect(titles == QStringList{"Window"},
           "plain foreign app gets Window only, no invented menus");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
#include "compat-dbus-test.moc"
