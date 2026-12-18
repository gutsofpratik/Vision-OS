// Harness for Settings Personal/Input shell consumers: scheduled
// summary hold/release, login-item banner, sharing/mirroring
// notification hold + preview hiding (GLASS_SHELL_SHARING_FIXTURE),
// speak-typing-feedback gate, Accessibility panel consumers
// (type-to-speak gate, zoom/screen-reader stores), Search contacts /
// dictionary / mail-messages sources, Apps sort-by + recent Dock.
// Runs against a throwaway XDG home (run-consumer-test.sh).
#include "notificationserver.h"
#include "systemcontroller.h"
#include "appsmodel.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>
#include <cstdio>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}
static void spin(int ms = 300) {
    for (int i = 0; i < ms / 10; ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
}
static void writeFile(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    f.open(QIODevice::WriteOnly | QIODevice::Truncate);
    f.write(data);
}
static void sharedSet(const QString& key, const QVariant& v) {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"));
    s.setValue(key, v);
    s.sync();
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-shell"));
    const QString data = QStandardPaths::writableLocation(
        QStandardPaths::GenericDataLocation);
    const QString conf = QStandardPaths::writableLocation(
        QStandardPaths::ConfigLocation);

    // Search source fixtures (Glass app data shapes).
    writeFile(data + "/GlassOS/glass-contacts/contacts.json",
        "[{\"name\":\"Ada Lovelace\",\"email\":\"ada@example.com\","
        "\"phone\":\"\",\"org\":\"Analytical Engines\"}]");
    writeFile(data + "/GlassOS/glass-dictionary/dictionary.json",
        "[{\"word\":\"serendipity\",\"definition\":"
        "\"finding something good by chance\"}]");
    writeFile(data + "/GlassOS/glass-mail/drafts.json",
        "[{\"subject\":\"Quarterly report\",\"to\":\"team\","
        "\"body\":\"numbers attached\"}]");
    writeFile(data + "/GlassOS/glass-messages/conversations.json",
        "[{\"name\":\"Mum\",\"messages\":[{\"text\":"
        "\"dinner on Sunday?\"}]}]");
    SystemController sys;
    expect(sys.contactResults("ada", 3).size() == 1, "contact hit");
    expect(sys.contactResults("zzz", 3).isEmpty(), "contact miss");
    expect(sys.contactResults("a", 3).isEmpty(), "contact short term");
    auto dict = sys.dictionaryResults("seren", 3);
    expect(dict.size() == 1
           && dict[0].toMap().value("definition").toString()
                  .contains("chance"), "dictionary definition");
    auto mm = sys.mailMessageResults("quarterly", 3);
    expect(mm.size() == 1
           && mm[0].toMap().value("app").toString() == "glass-mail",
           "mail draft hit");
    mm = sys.mailMessageResults("dinner", 3);
    expect(mm.size() == 1
           && mm[0].toMap().value("app").toString()
                  == "glass-messages", "message hit");

    // Apps sort-by + recent Dock.
    writeFile(data + "/applications/aaa.desktop",
        "[Desktop Entry]\nType=Application\nName=Alpha\n"
        "Exec=/bin/true\n");
    writeFile(data + "/applications/zzz.desktop",
        "[Desktop Entry]\nType=Application\nName=Zeta\n"
        "Exec=/bin/false\n");
    // Make Zeta the recently added one (explicit mtimes: same-ms
    // writes would tie and fall back to name order).
    QFile aaa(data + "/applications/aaa.desktop");
    aaa.open(QIODevice::ReadWrite);
    aaa.setFileTime(QDateTime::fromSecsSinceEpoch(1700000000),
                    QFileDevice::FileModificationTime);
    aaa.close();
    auto indexOf = [](const QVariantList& list, const QString& name) {
        for (int i = 0; i < list.size(); ++i)
            if (list[i].toMap().value("name").toString() == name)
                return i;
        return -1;
    };
    sharedSet("customize/apps-sort-by", "Recently added");
    AppsModel apps;
    auto entries = apps.entries();
    // System apps are scanned too; assert relative order only.
    expect(indexOf(entries, "Zeta") >= 0
           && indexOf(entries, "Zeta") < indexOf(entries, "Alpha"),
           "sort recently added first");
    sharedSet("customize/apps-sort-by", "Name");
    entries = apps.entries();
    expect(indexOf(entries, "Alpha") >= 0
           && indexOf(entries, "Alpha") < indexOf(entries, "Zeta"),
           "sort by name");
    expect(apps.launchExec("/bin/false"), "launch records recent");
    spin(100);
    bool recentInDock = false;
    for (const QVariant& v : apps.dock())
        if (v.toMap().value("name").toString() == "Zeta"
                && v.toMap().value("recent").toBool())
            recentInDock = true;
    expect(recentInDock, "recent app in dock");
    sharedSet("customize/desktop-dock-show-suggested-and-recent-apps-in-dock",
              false);
    recentInDock = false;
    for (const QVariant& v : apps.dock())
        if (v.toMap().value("recent").toBool()) recentInDock = true;
    expect(!recentInDock, "recent off hides dock recents");
    sharedSet("customize/desktop-dock-show-suggested-and-recent-apps-in-dock",
              true);

    // Scheduled summary: normal held, critical banners, off releases.
    sharedSet("notifications/notifications-scheduled-summary", true);
    NotificationServer server;
    server.notify("Mail", 0, "", "Digest ready", "body", {},
                  {{"urgency", 1}}, -1);
    expect(server.count() == 1, "summary item in centre");
    expect(server.banners().isEmpty(), "summary holds normal banner");
    server.notify("Alarm", 0, "", "Wake up", "body", {},
                  {{"urgency", 2}}, -1);
    expect(server.banners().size() == 1, "critical banners in summary");
    sharedSet("notifications/notifications-scheduled-summary", false);
    spin(600);
    expect(server.banners().size() == 2,
           "summary off releases held banner");

    // Login-item banner on new autostart entry.
    const int before = server.count();
    writeFile(conf + "/autostart/newthing.desktop",
        "[Desktop Entry]\nType=Application\nName=New Thing\n"
        "Exec=/bin/true\n");
    spin(800);
    bool loginBanner = false;
    for (const QVariant& v : server.items())
        if (v.toMap().value("summary").toString()
                == "Login item added")
            loginBanner = true;
    expect(server.count() > before && loginBanner,
           "login item added banners");
    sharedSet("customize/login-items-notify", false);
    const int before2 = server.count();
    writeFile(conf + "/autostart/other.desktop",
        "[Desktop Entry]\nType=Application\nName=Other\n"
        "Exec=/bin/true\n");
    spin(800);
    expect(server.count() == before2, "login notify off stays quiet");

    // Sharing/mirroring: hide previews + hold banners (fixture).
    sharedSet("notifications/notifications-hide-previews-while-screen-sharing",
              true);
    sharedSet("notifications/notifications-when-mirroring-or-sharing-the-display",
              false);
    qputenv("GLASS_SHELL_SHARING_FIXTURE", "1");
    spin(1200); // fixture is read on the 1s tick
    const int bannersBeforeShare = server.banners().size();
    server.notify("Mail", 0, "", "Secret subject", "secret body", {},
                  {{"urgency", 1}}, -1);
    expect(server.banners().size() == bannersBeforeShare,
           "sharing holds normal banner");
    bool previewHidden = false;
    for (const QVariant& v : server.items())
        if (v.toMap().value("summary").toString() == "Secret subject")
            previewHidden =
                v.toMap().value("body").toString().isEmpty();
    expect(previewHidden, "sharing hides preview body in centre");
    server.notify("Alarm", 0, "", "Urgent share", "urgent body", {},
                  {{"urgency", 2}}, -1);
    expect(server.banners().size() == bannersBeforeShare + 1,
           "critical banners while sharing");
    bool critPreviewHidden = false;
    for (const QVariant& v : server.banners())
        if (v.toMap().value("summary").toString() == "Urgent share")
            critPreviewHidden =
                v.toMap().value("body").toString().isEmpty();
    expect(critPreviewHidden, "critical preview hidden while sharing");
    // Allow row on: held banner delivers even mid-share.
    sharedSet("notifications/notifications-when-mirroring-or-sharing-the-display",
              true);
    spin(1200);
    bool heldDelivered = false;
    for (const QVariant& v : server.banners())
        if (v.toMap().value("summary").toString() == "Secret subject")
            heldDelivered = true;
    expect(heldDelivered, "allow-while-sharing releases held banner");
    // Sharing ends: previews come back.
    qputenv("GLASS_SHELL_SHARING_FIXTURE", "0");
    spin(1200);
    bool previewBack = false;
    for (const QVariant& v : server.items())
        if (v.toMap().value("summary").toString() == "Secret subject")
            previewBack =
                v.toMap().value("body").toString() == "secret body";
    expect(previewBack, "preview returns when sharing ends");
    qunsetenv("GLASS_SHELL_SHARING_FIXTURE");

    // Speak typing feedback gate: off (default) never speaks.
    expect(!sys.speakTypingFeedback("hello"),
           "typing feedback off stays silent");
    sharedSet("a11y/a11y-speech-speak-typing-feedback", false);
    expect(!sys.speakTypingFeedback("hello"),
           "typing feedback explicitly off stays silent");

    // Accessibility panel consumers: Type to speak gate, Zoom
    // (kwinrc) and Screen reader (kaccessrc + autostart) toggles.
    // Fake spd-say/orca on PATH record/sleep instead of speaking.
    const QString fakeBin = conf + "/fake-bin";
    writeFile(fakeBin + "/spd-say",
              "#!/bin/sh\necho \"$@\" >> \"$GLASS_TEST_SPEECH_LOG\"\n");
    writeFile(fakeBin + "/orca", "#!/bin/sh\nexec sleep 5\n");
    for (const char* tool : {"spd-say", "orca"})
        QFile::setPermissions(fakeBin + "/" + tool,
                              QFileDevice::ReadOwner
                                  | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner);
    const QString speechLog = conf + "/speech.log";
    qputenv("GLASS_TEST_SPEECH_LOG", speechLog.toUtf8());
    qputenv("PATH", (fakeBin + ":"
                     + QString::fromUtf8(qgetenv("PATH"))).toUtf8());
    sharedSet("a11y/accessibility-type-to-speak", false);
    expect(!sys.speakTyped("hello typed"),
           "type to speak off stays silent");
    sharedSet("a11y/accessibility-type-to-speak", true);
    expect(!sys.speakTyped("   "), "type to speak empty stays silent");
    expect(sys.speakTyped("hello typed"),
           "type to speak on speaks via spd-say");
    spin(500);
    QFile log(speechLog);
    expect(log.open(QIODevice::ReadOnly)
               && QString::fromUtf8(log.readAll())
                      .contains("hello typed"),
           "spd-say received the typed text");

    const QString a11yRoot = conf + "/a11y-fixture";
    qputenv("GLASS_SHELL_CONFIG_ROOT", a11yRoot.toUtf8());
    expect(!sys.zoomEffectEnabled(), "zoom starts off");
    expect(sys.setZoomEffect(true) && sys.zoomEffectEnabled(),
           "zoom toggle writes kwinrc zoomEnabled");
    QFile kwinrc(a11yRoot + "/kwinrc");
    expect(kwinrc.open(QIODevice::ReadOnly)
               && QString::fromUtf8(kwinrc.readAll())
                      .contains("zoomEnabled=true"),
           "kwinrc carries zoomEnabled=true");
    expect(sys.setZoomEffect(false) && !sys.zoomEffectEnabled(),
           "zoom toggle off re-reads as off");
    expect(!sys.screenReaderEnabled(), "screen reader starts off");
    expect(sys.setScreenReader(true) && sys.screenReaderEnabled(),
           "screen reader on writes kaccessrc + autostart");
    expect(QFile::exists(a11yRoot
                         + "/autostart/org.glassos.screen-reader"
                           ".desktop"),
           "screen reader autostart entry exists");
    expect(sys.setScreenReader(false) && !sys.screenReaderEnabled(),
           "screen reader off removes autostart, re-reads off");
    qunsetenv("GLASS_SHELL_CONFIG_ROOT");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
