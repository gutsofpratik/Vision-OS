// Security batch980: Settings Privacy > Focus master switch.
// Focus has no portal table in kPrivacyCaps, so Settings
// enforces OFF against nothing (saved choice only); the shell
// never read customize/privacy-cap-allow-apps-to-request-app-
// focus, so with the master OFF it still published the active
// Focus mode to focus/statusMode in the shared store for any
// app to read, as long as the per-mode Share Focus status
// toggle was on. Mode arg selects the scenario; the runner
// gives each a throwaway HOME.
#include "notificationserver.h"
#include <QCoreApplication>
#include <QGuiApplication>
#include <QSettings>
#include <QThread>
#include <cstdio>
static int fails = 0, total = 0;
static void expect(bool ok, const char* what) {
    ++total; if (!ok) ++fails;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
}
static void sharedSet(const QString& key, const QVariant& v) {
    QSettings s(QStringLiteral("GlassOS"),
                QStringLiteral("glass-ui"));
    s.setValue(key, v);
    s.sync();
}
static QString publishedStatus() {
    QSettings s(QStringLiteral("GlassOS"),
                QStringLiteral("glass-ui"));
    return s.value(QStringLiteral("focus/statusMode")).toString();
}
static const char* kMaster =
    "customize/privacy-cap-allow-apps-to-request-app-focus";
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-shell"));
    const QString mode = argc > 1
        ? QString::fromLatin1(argv[1]) : QString();
    // Do Not Disturb on, per-mode Share Focus status on
    // (the default) unless the scenario says otherwise.
    sharedSet(QStringLiteral("focus/activeMode"),
              QStringLiteral("dnd"));
    if (mode == QStringLiteral("on")
        || mode == QStringLiteral("live-off")
        || mode == QStringLiteral("share-off"))
        sharedSet(QString::fromLatin1(kMaster), true);
    if (mode == QStringLiteral("off")
        || mode == QStringLiteral("off-clears"))
        sharedSet(QString::fromLatin1(kMaster), false);
    if (mode == QStringLiteral("legacy-off")) {
        QSettings legacy(QStringLiteral("GlassOS"),
                         QStringLiteral("glass-settings"));
        legacy.setValue(QStringLiteral(
            "glass-settings-team1/"
            "privacy-cap-allow-apps-to-request-app-focus"), false);
        legacy.sync();
    }
    if (mode == QStringLiteral("off-clears"))
        sharedSet(QStringLiteral("focus/statusMode"),
                  QStringLiteral("work")); // stale published mode
    if (mode == QStringLiteral("share-off"))
        sharedSet(QStringLiteral("focus/dnd/shareStatus"), false);

    NotificationServer server;
    QCoreApplication::processEvents();

    const bool publish = mode == QStringLiteral("unset")
        || mode == QStringLiteral("on")
        || mode == QStringLiteral("live-off");
    expect(server.focusMode(),
           "Focus itself still on (holding unaffected)");
    expect(server.focusModeName()
               == QStringLiteral("Do Not Disturb"),
           "Focus mode name still reported to the shell");
    if (publish)
        expect(publishedStatus() == QStringLiteral("dnd"),
               "statusMode published for apps");
    else
        expect(publishedStatus().isEmpty(),
               "statusMode NOT published (empty/cleared)");

    if (mode == QStringLiteral("live-off")) {
        // User turns Privacy > Focus OFF while Focus is on:
        // the already-published status must be withdrawn.
        sharedSet(QString::fromLatin1(kMaster), false);
        for (int i = 0; i < 200 && !publishedStatus().isEmpty(); ++i) {
            QCoreApplication::processEvents();
            QThread::msleep(10);
        }
        expect(publishedStatus().isEmpty(),
               "live master OFF withdraws published status");
        expect(server.focusMode(),
               "Focus still on after live master OFF");
    }
    std::printf("%d/%d %s\n", total - fails, total,
                fails ? "FAIL" : "ALL PASS");
    return fails ? 1 : 0;
}
