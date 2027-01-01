// Harness for Settings Personal/Input shell consumers: scheduled
// summary hold/release, login-item banner, sharing/mirroring
// notification hold + preview hiding (GLASS_SHELL_SHARING_FIXTURE),
// speak-typing-feedback gate, Accessibility panel consumers
// (type-to-speak gate, zoom/screen-reader/colour-filter stores),
// menu-bar resolution modes (kscreen-doctor gate + apply),
// Search contacts /
// dictionary / mail-messages sources, Apps sort-by + recent Dock.
// Runs against a throwaway XDG home (run-consumer-test.sh).
#include "notificationserver.h"
#include "systemcontroller.h"
#include "appsmodel.h"
#include "focusedapp.h"
#include "shellprefs.h"
#include "surfaces.h"
#include "lockstate.h"
#include "trustedtool.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QClipboard>
#include <QSettings>
#include <QTemporaryDir>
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
// Drive the event loop until the async operation actually completes.
template<typename Predicate>
static bool waitFor(Predicate ready, int limitMs = 5000) {
    QElapsedTimer elapsed;
    elapsed.start();
    while (!ready()) {
        if (elapsed.elapsed() >= limitMs) return false;
        spin(10);
    }
    return true;
}

// Trigger the real tool pair without waiting for the production 60 s
// cadence or its 5 min failure backoff. No production timer overrides.
struct NotificationProbeTest {
    static void poll(NotificationServer& server) {
        auto idle = [&] { return !server.m_sharingPollBusy; };
        expect(waitFor(idle), "previous sharing probe completed");
        server.pollSharing();
        expect(waitFor(idle), "sharing probe completed");
    }
};

// Apps scan is async (worker thread, Dec 20 lane A): wait
// for it to land instead of assuming reload() is done on
// return. Bounded so a wedged scan fails, never hangs.
static void waitApps(AppsModel& apps) {
    for (int i = 0; i < 1000 && apps.loading(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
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
    // Weather widget: no places.json yet = honest empty state.
    {
        auto w = sys.weatherWidget();
        expect(!w.value("available").toBool()
                   && !w.value("hasPlace").toBool(),
               "weather widget empty without places.json");
    }
    writeFile(data + "/GlassOS/glass-weather/places.json",
        "{\"fahrenheit\":true,\"selected\":1,\"places\":["
        "{\"name\":\"Mumbai\",\"hasData\":true,\"temp\":31,"
        "\"hi\":33,\"lo\":27,\"condition\":\"Sunny\","
        "\"updated\":\"2026-12-19 06:00\"},"
        "{\"name\":\"Pune\",\"nickname\":\"Home\","
        "\"hasData\":true,\"temp\":24.5,\"hi\":29,\"lo\":18,"
        "\"condition\":\"Partly cloudy\","
        "\"updated\":\"2026-12-19 06:30\"}]}");
    {
        auto w = sys.weatherWidget();
        expect(w.value("available").toBool()
                   && w.value("hasPlace").toBool(),
               "weather widget reads saved snapshot");
        expect(w.value("name").toString() == "Home",
               "weather widget uses nickname of selected place");
        expect(w.value("temp").toDouble() == 24.5
                   && w.value("fahrenheit").toBool()
                   && w.value("stale").toBool()
                   && w.value("updated").toString()
                          == "2026-12-19 06:30",
               "weather widget temp/unit/as-of stamp");
    }
    writeFile(data + "/GlassOS/glass-weather/places.json",
        "{\"selected\":9,\"places\":[{\"name\":\"Goa\","
        "\"hasData\":false}]}");
    {
        auto w = sys.weatherWidget();
        expect(w.value("hasPlace").toBool()
                   && !w.value("available").toBool()
                   && w.value("name").toString() == "Goa",
               "weather widget: place without forecast, index clamped");
    }
    expect(sys.contactResults("ada", 3).size() == 1, "contact hit");
    // JSON source cache invalidates on file change (new stamp).
    writeFile(data + "/GlassOS/glass-contacts/contacts.json",
        "[{\"name\":\"Grace Hopper\",\"email\":\"grace@example.com\","
        "\"phone\":\"\",\"org\":\"Compilers\"}]");
    expect(sys.contactResults("grace", 3).size() == 1,
           "contact cache re-reads changed file");
    writeFile(data + "/GlassOS/glass-contacts/contacts.json",
        "[{\"name\":\"Ada Lovelace\",\"email\":\"ada@example.com\","
        "\"phone\":\"\",\"org\":\"Analytical Engines\"}]");
    expect(sys.contactResults("ada", 3).size() == 1,
           "contact cache re-reads restored file");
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
    // Calendar rows are stamp-cached + pre-sorted; a changed
    // file must still re-read (new stamp), order by date.
    writeFile(data + "/GlassOS/glass-calendar/events.json",
        "[{\"title\":\"Disco night\",\"date\":\"2026-12-21\","
        "\"time\":\"09:00\",\"location\":\"Clinic\"},"
        "{\"title\":\"Dinner with Mum\",\"date\":\"2026-12-20\","
        "\"time\":\"19:00\",\"location\":\"Home\"}]");
    auto ev = sys.calendarEvents("d", 5);
    expect(ev.isEmpty(), "calendar short term");
    ev = sys.calendarEvents("di", 5);
    expect(ev.size() == 2
           && ev[0].toMap().value("title").toString()
                  == "Dinner with Mum",
           "calendar cached rows sorted by date");
    writeFile(data + "/GlassOS/glass-calendar/events.json",
        "[{\"title\":\"Diwali party\",\"date\":\"2026-12-25\","
        "\"time\":\"18:00\",\"location\":\"Hall\"}]");
    ev = sys.calendarEvents("di", 5);
    expect(ev.size() == 1
           && ev[0].toMap().value("title").toString()
                  == "Diwali party",
           "calendar cache re-reads changed file");

    // Apps sort-by + recent Dock.
    writeFile(data + "/applications/aaa.desktop",
        "[Desktop Entry]\nType=Application\nName=Alpha\n"
        "Exec=/bin/true\nKeywords=alpha test\n"
        "Categories=Utility;\n");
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
    waitApps(apps);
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
    {
        QVariantMap alpha;
        for (const QVariant& v : entries)
            if (v.toMap().value("name").toString() == "Alpha"
                    && v.toMap().value("exec").toString()
                           == "/bin/true")
                alpha = v.toMap();
        expect(alpha.value("nameLower").toString() == "alpha"
                   && alpha.value("searchText").toString()
                          .contains("test")
                   && alpha.value("categoryList").toStringList()
                          .contains("Utility"),
               "entries carry precomputed search fields");
    }
    // File index: first search walks, typing filters the cache
    // until the watcher delivers a change or the TTL expires.
    writeFile(QDir::homePath() + "/Documents/needle-alpha.txt", "x");
    expect(apps.searchFiles("needle-alpha", 8).size() == 1,
           "file search finds indexed file once (no root dupes)");
    writeFile(QDir::homePath() + "/Documents/needle-beta.txt", "x");
    expect(apps.searchFiles("needle-beta", 8).isEmpty(),
           "file search reuses index inside TTL");
    spin(150);
    expect(apps.searchFiles("needle-beta", 8).size() == 1,
           "directory notification invalidates search before TTL");
    QFile::remove(QDir::homePath() + "/Documents/needle-beta.txt");
    spin(150);
    expect(apps.searchFiles("needle-beta", 8).isEmpty(),
           "removed file no longer in cached results");
    // Incremental narrowing: extending the query filters the
    // previous match pool; shortening rescans the index.
    expect(!apps.searchFiles("needle", 8).isEmpty(),
           "file search broad query");
    expect(!apps.searchFiles("needle-alpha", 8).isEmpty(),
           "file search narrowed query still hits");
    expect(apps.searchFiles("needle-alpha-zzz", 8).isEmpty(),
           "file search narrowed past the match misses");
    expect(!apps.searchFiles("needle-alpha", 8).isEmpty(),
           "file search shortened query rescans and hits");
    writeFile(QDir::homePath() + "/Documents/needle-gamma.txt", "x");
    spin(150);
    expect(apps.searchFiles("needle", 1).size() == 1
           && apps.searchFiles("needle", 8).size() == 2,
           "same cached query respects a larger result limit");
    QFile::remove(QDir::homePath() + "/Documents/needle-gamma.txt");
    spin(150);
    expect(apps.searchFiles("needle", 8).size() == 1,
           "same cached query invalidates after file deletion");
    expect(apps.launchExec("/bin/false"), "launch records recent");
    spin(100);
    bool recentInDock = false;
    for (const QVariant& v : apps.dock())
        if (v.toMap().value("name").toString() == "Zeta"
                && v.toMap().value("recent").toBool())
            recentInDock = true;
    // Running-only rule (Pratik Dec 23 18:50): /bin/false
    // already exited, so its icon must NOT be kept.
    expect(!recentInDock,
           "closed unpinned app not kept in dock");
    sharedSet("customize/desktop-dock-show-suggested-and-recent-apps-in-dock",
              false);
    recentInDock = false;
    for (const QVariant& v : apps.dock())
        if (v.toMap().value("recent").toBool()) recentInDock = true;
    expect(!recentInDock, "recent off hides dock recents");
    sharedSet("customize/desktop-dock-show-suggested-and-recent-apps-in-dock",
              true);
    // Dock context menu backends (batch32): Keep moves a recent
    // into the pinned group, Remove drops it entirely (recent
    // stripped too), unknown execs refuse, Quit SIGTERMs only
    // the matching unique binary.
    {
        auto dockHas = [&apps](const QString& name, bool* recent) {
            for (const QVariant& v : apps.dock())
                if (v.toMap().value("name").toString() == name) {
                    if (recent)
                        *recent = v.toMap().value("recent").toBool();
                    return true;
                }
            return false;
        };
        bool rec = true;
        expect(apps.setDockPinned("/bin/false", true),
               "keep in dock accepted");
        expect(dockHas("Zeta", &rec) && !rec,
               "kept app pinned, not recent");
        expect(apps.setDockPinned("/bin/false", false),
               "remove from dock accepted");
        expect(!dockHas("Zeta", nullptr),
               "removed app gone from dock");
        expect(!apps.setDockPinned("glass-no-such-exec", true),
               "keep unknown exec refused");
        expect(!apps.quitApp("glass-no-such-exec"),
               "quit unknown exec refused");
        expect(!apps.showInFiles("glass-no-such-exec"),
               "show unknown exec refused");
        const QString bin = QDir::homePath()
            + "/glass-quit-test-bin";
        QFile::remove(bin);
        expect(QFile::copy("/bin/sleep", bin),
               "quit fixture binary copied");
        QFile::setPermissions(bin, QFileDevice::ExeOwner
            | QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        writeFile(data + "/applications/quittest.desktop",
            "[Desktop Entry]\nType=Application\nName=QuitTest\nExec="
            + bin.toUtf8() + "\n");
        apps.reload(); waitApps(apps);
        QProcess sleeper;
        sleeper.start(bin, {"30"});
        expect(sleeper.waitForStarted(3000), "quit fixture running");
        // Batch33: a same-basename binary at another path is
        // NOT the app -- basename-only matching killed it too.
        const QString otherDir = QDir::homePath() + "/other";
        QDir().mkpath(otherDir);
        const QString otherBin = otherDir + "/glass-quit-test-bin";
        QFile::remove(otherBin);
        expect(QFile::copy("/bin/sleep", otherBin),
               "same-basename fixture copied");
        QFile::setPermissions(otherBin, QFileDevice::ExeOwner
            | QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        QProcess other;
        other.start(otherBin, {"30"});
        expect(other.waitForStarted(3000),
               "same-basename fixture running");
        expect(apps.quitApp(bin), "quit signals matching app");
        expect(sleeper.waitForFinished(3000),
               "quit app actually exited");
        expect(other.state() == QProcess::Running,
               "same-basename other-path process untouched");
        other.kill(); other.waitForFinished(3000);
        // Generic interpreter/wrapper entries refuse: quitting
        // an Exec=/bin/sh app must not SIGTERM every sh.
        writeFile(data + "/applications/shtest.desktop",
            "[Desktop Entry]\nType=Application\nName=ShTest\n"
            "Exec=/bin/sh\n");
        apps.reload(); waitApps(apps);
        QProcess shellProc;
        shellProc.start("/bin/sh", {"-c", "sleep 30; :"});
        expect(shellProc.waitForStarted(3000), "sh fixture running");
        expect(!apps.quitApp("/bin/sh"),
               "quit generic interpreter refused");
        expect(shellProc.state() == QProcess::Running,
               "sh process untouched by refused quit");
        shellProc.kill(); shellProc.waitForFinished(3000);
    }
    // Backend batch33 follow-through: an interpreter Exec with
    // an identifying script arg quits ONLY that script's
    // process; a bare interpreter Exec refuses. Keep/Remove
    // persistence + recent-resurrection window, and Show in
    // Files on a deleted .desktop.
    {
        const QString py = QStandardPaths::findExecutable(
            QStringLiteral("python3"));
        if (!py.isEmpty()) {
            const QString script = QDir::homePath()
                + "/glass-quit-sleeper.py";
            const QString script2 = QDir::homePath()
                + "/glass-quit-other.py";
            writeFile(script, "import time; time.sleep(30)\n");
            writeFile(script2, "import time; time.sleep(30)\n");
            // Batch34: trailing common arg (port) must not be
            // an identity by itself -- batch33 ANY-match would
            // SIGTERM pyOther too via shared argv "8080".
            const QString pyExec = py + " " + script + " 8080";
            writeFile(data + "/applications/pyquit.desktop",
                "[Desktop Entry]\nType=Application\n"
                "Name=PyQuitTest\nExec=" + pyExec.toUtf8() + "\n");
            writeFile(data + "/applications/pybare.desktop",
                "[Desktop Entry]\nType=Application\n"
                "Name=PyBareTest\nExec=" + py.toUtf8() + "\n");
            apps.reload(); waitApps(apps);
            QProcess pyTarget, pyOther;
            pyTarget.start(py, {script, "8080"});
            pyOther.start(py, {script2, "8080"});
            expect(pyTarget.waitForStarted(3000)
                       && pyOther.waitForStarted(3000),
                   "interpreter fixtures running");
            spin(300);
            expect(!apps.quitApp(py),
                   "bare interpreter quit refused");
            expect(pyTarget.state() == QProcess::Running
                       && pyOther.state() == QProcess::Running,
                   "bare interpreter quit killed nothing");
            expect(apps.quitApp(pyExec),
                   "interpreter quit signals script match");
            expect(pyTarget.waitForFinished(3000),
                   "interpreter script app exited");
            expect(pyOther.state() == QProcess::Running,
                   "other python3 survives interpreter quit");
            pyOther.kill(); pyOther.waitForFinished(3000);
            // Batch34: weak-only identifier (relative script
            // name, same in any directory) refuses honestly
            // even when a process carries it verbatim.
            const QString weakExec = py
                + " glass-quit-sleeper.py";
            writeFile(data + "/applications/pyweak.desktop",
                "[Desktop Entry]\nType=Application\n"
                "Name=PyWeakTest\nExec=" + weakExec.toUtf8()
                + "\n");
            apps.reload(); waitApps(apps);
            QProcess pyWeak;
            pyWeak.setWorkingDirectory(QDir::homePath());
            pyWeak.start(py, {"glass-quit-sleeper.py"});
            expect(pyWeak.waitForStarted(3000),
                   "weak-identifier fixture running");
            spin(300);
            expect(!apps.quitApp(weakExec),
                   "weak relative script quit refused");
            expect(pyWeak.state() == QProcess::Running,
                   "weak-identifier process untouched");
            pyWeak.kill(); pyWeak.waitForFinished(3000);
            // Backend batch34 layer: a flag value ("ignore")
            // never vouches for a different script, and
            // code-exec (-c) refuses outright.
            const QString pyExecW = py + " -W ignore " + script;
            const QString pyExecC = py
                + " -c \"import time; time.sleep(30)\"";
            writeFile(data + "/applications/pyquitw.desktop",
                "[Desktop Entry]\nType=Application\n"
                "Name=PyQuitTestW\nExec=" + pyExecW.toUtf8()
                + "\n");
            writeFile(data + "/applications/pyquitc.desktop",
                "[Desktop Entry]\nType=Application\n"
                "Name=PyQuitTestC\nExec=" + pyExecC.toUtf8()
                + "\n");
            apps.reload();
            QProcess pyTW, pyVW, pyC;
            pyTW.start(py, {"-W", "ignore", script});
            pyVW.start(py, {"-W", "ignore", script2});
            pyC.start(py, {"-c", "import time; time.sleep(30)"});
            expect(pyTW.waitForStarted(3000)
                       && pyVW.waitForStarted(3000)
                       && pyC.waitForStarted(3000),
                   "flag-value/code-exec fixtures running");
            spin(300);
            expect(apps.quitApp(pyExecW),
                   "quit signals -W script match");
            expect(pyTW.waitForFinished(3000),
                   "-W script app exited");
            expect(pyVW.state() == QProcess::Running,
                   "flag-value victim survives quit");
            expect(!apps.quitApp(pyExecC),
                   "code-exec interpreter quit refused");
            expect(pyC.state() == QProcess::Running,
                   "code-exec process untouched by refused quit");
            pyVW.kill(); pyVW.waitForFinished(3000);
            pyC.kill(); pyC.waitForFinished(3000);
            // Security batch35: joined code-exec and
            // flag-value-then-code-exec bypassed the batch34
            // out.isEmpty() test -- the strong arg alone then
            // matched any interpreter carrying it.
            const QString pyExecJoined = py
                + " -cimport_time_sleep " + script;
            const QString pyExecFlagC = py
                + " -W ignore -c \"import time\" " + script;
            writeFile(data + "/applications/pyquitj.desktop",
                "[Desktop Entry]\nType=Application\n"
                "Name=PyQuitTestJ\nExec=" + pyExecJoined.toUtf8()
                + "\n");
            writeFile(data + "/applications/pyquitfc.desktop",
                "[Desktop Entry]\nType=Application\n"
                "Name=PyQuitTestFC\nExec=" + pyExecFlagC.toUtf8()
                + "\n");
            apps.reload(); waitApps(apps);
            QProcess pyVictim;
            pyVictim.start(py, {script});
            expect(pyVictim.waitForStarted(3000),
                   "joined code-exec victim running");
            spin(300);
            expect(!apps.quitApp(pyExecJoined),
                   "joined -c code-exec quit refused");
            expect(!apps.quitApp(pyExecFlagC),
                   "flag-value then -c quit refused");
            expect(pyVictim.state() == QProcess::Running,
                   "strong-arg victim untouched by code-exec quit");
            pyVictim.kill(); pyVictim.waitForFinished(3000);
        }

        // Persistence is on disk, not just in memory, and a
        // launch's deferred recent-sync cannot resurrect a
        // just-removed app.
        expect(apps.setDockPinned("/bin/false", true),
               "keep again for persistence check");
        expect(QSettings().value("dock/keptExecs")
                   .toStringList().contains("/bin/false"),
               "kept exec persisted to settings file");
        expect(apps.launchExec("/bin/false"),
               "launch records recent before remove");
        expect(apps.setDockPinned("/bin/false", false),
               "remove inside recent-sync window");
        spin(1800);
        expect(!QSettings().value("dock/recentExecs")
                    .toStringList().contains("/bin/false"),
               "deferred sync does not resurrect removed recent");
        expect(QSettings().value("dock/removedExecs")
                   .toStringList().contains("/bin/false"),
               "removed exec persisted to settings file");

        const QString gone = data
            + "/applications/goneshow.desktop";
        writeFile(gone, "[Desktop Entry]\nType=Application\n"
            "Name=GoneShowTest\nExec=/bin/true --gone-show\n");
        apps.reload(); waitApps(apps);
        QFile::remove(gone);
        expect(!apps.showInFiles("/bin/true --gone-show"),
               "show in files refuses deleted desktop entry");
    }
    // Dock identity / running-menu regression (Pratik Dec
    // 23): a pinned app launched by bare name must not
    // duplicate as a "recent" (Keep in Dock, no Quit), the
    // context menu running check is fresh, and Quit removes
    // a non-pinned app's icon instead of leaving a recent.
    {
        writeFile(data + "/applications/calctest.desktop",
            "[Desktop Entry]\nType=Application\nName=CalcTest\n"
            "Exec=/usr/bin/glass-calculator\n");
        apps.reload(); waitApps(apps);
        QSettings st;
        st.setValue("dock/recentExecs",
                    QStringList{"glass-calculator",
                                "/usr/bin/glass-calculator"});
        st.sync();
        apps.refreshRunning();
        int calcCount = 0; bool calcRecent = true;
        for (const QVariant& v : apps.dock())
            if (v.toMap().value("name").toString() == "CalcTest") {
                ++calcCount;
                calcRecent = v.toMap().value("recent").toBool();
            }
        expect(calcCount == 1,
               "pinned app not duplicated as recent");
        expect(!calcRecent, "pinned app not flagged recent");
        expect(!apps.isRunningApp("glass-no-such-exec"),
               "fresh running check unknown app false");
        expect(!apps.hideApp("glass-no-such-exec"),
               "hide unknown app refused");
        expect(!apps.raiseApp("glass-no-such-exec"),
               "raise unknown app refused");
        expect(apps.pidsForApp("glass-no-such-exec").isEmpty(),
               "pids unknown app empty");
        // Quit removes the recent icon.
        const QString bin2 = QDir::homePath()
            + "/glass-quit2-test-bin";
        QFile::remove(bin2);
        expect(QFile::copy("/bin/sleep", bin2),
               "quit-recent fixture copied");
        QFile::setPermissions(bin2, QFileDevice::ExeOwner
            | QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        writeFile(data + "/applications/quit2.desktop",
            "[Desktop Entry]\nType=Application\nName=Quit2Test\nExec="
            + bin2.toUtf8() + "\n");
        apps.reload(); waitApps(apps);
        expect(apps.launchExec(bin2 + " 30"),
               "quit-recent fixture launched");
        spin(400);
        expect(apps.isRunningApp(bin2),
               "fresh running check sees launched app");
        bool inDock = false;
        for (const QVariant& v : apps.dock())
            if (v.toMap().value("name").toString() == "Quit2Test")
                inDock = true;
        expect(inDock, "launched app in dock as recent");
        expect(apps.quitApp(bin2), "quit recent app signals");
        spin(600);
        apps.refreshRunning();
        inDock = false;
        for (const QVariant& v : apps.dock())
            if (v.toMap().value("name").toString() == "Quit2Test")
                inDock = true;
        expect(!inDock, "quit removes non-pinned dock icon");
        expect(!apps.isRunningApp(bin2),
               "fresh running check clear after quit");
    }
    // Window list for Dock previews: reporter JSON parses,
    // invalid internalId never reaches a KWin script.
    {
        FocusedApp fa;
        fa.SetWindowList(
            "[{\"caption\":\"Home\",\"resourceClass\":"
            "\"org.glassos.Files\",\"desktopFileName\":"
            "\"org.glassos.Files\",\"pid\":1234,"
            "\"minimized\":false,\"internalId\":"
            "\"{11111111-2222-3333-4444-555555555555}\"},"
            "{\"caption\":\"Bad\",\"pid\":0}]");
        expect(fa.windows().size() == 1
               && fa.windows().first().toMap()
                      .value("caption").toString() == "Home",
               "window list parses, pid-less dropped");
        expect(!fa.focusWindow("not-a-uuid; rm -rf"),
               "focus window rejects non-uuid id");
        expect(!fa.closeWindow(""),
               "close window rejects empty id");
    }
    // OnlyShowIn / TryExec scoping: other desktops' entries and
    // entries whose binary is missing never list.
    writeFile(data + "/applications/onlygnome.desktop",
        "[Desktop Entry]\nType=Application\nName=OnlyGnomeApp\n"
        "Exec=/bin/true\nOnlyShowIn=GNOME;\n");
    writeFile(data + "/applications/missingbin.desktop",
        "[Desktop Entry]\nType=Application\nName=MissingBinApp\n"
        "Exec=glass-no-such-binary-xyz\n"
        "TryExec=glass-no-such-binary-xyz\n");
    apps.reload(); waitApps(apps);
    entries = apps.entries();
    expect(indexOf(entries, "OnlyGnomeApp") < 0,
           "OnlyShowIn=GNOME entry not listed");
    expect(indexOf(entries, "MissingBinApp") < 0,
           "TryExec missing entry not listed");
    expect(indexOf(entries, "Alpha") >= 0,
           "unscoped entry still listed after reload");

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
    // Deadline timer: a 100 ms banner expires on schedule
    // without waiting for a minute-boundary tick.
    server.notify("Mail", 0, "", "Short lived", "body", {},
                  {{"urgency", 1}}, 100);
    expect(server.banners().size() == 3, "short banner shows");
    spin(500);
    expect(server.banners().size() == 2,
           "short banner expires at its deadline");
    // expire_timeout=0 is spec for "never expire": the banner
    // must outlive the 6 s server-default window.
    server.notify("Mail", 0, "", "Persistent please", "body", {},
                  {{"urgency", 1}}, 0);
    expect(server.banners().size() == 3,
           "never-expire banner shows");
    spin(6500);
    bool persistentAlive = false;
    for (const QVariant& v : server.banners())
        if (v.toMap().value("summary").toString()
                == "Persistent please")
            persistentAlive = true;
    expect(persistentAlive,
           "expire_timeout=0 banner outlives default window");

    // Notify intake caps (security batch601): a session-bus
    // sender's fields are stored/rendered by the shell, so
    // app/icon/summary/body/actions/category/desktop-entry
    // must be bounded at intake -- the 100-item centre cap
    // alone lets one Notify pin megabytes in the shell (and
    // a unique app name per Notify grows the policy cache
    // for the whole session).
    {
        QStringList manyActions;
        for (int i = 0; i < 40; ++i)
            manyActions << QStringLiteral("key%1").arg(i)
                        + QString(500, QLatin1Char('k'))
                        << QString(500, QLatin1Char('l'));
        server.notify(QString(5000, QLatin1Char('a')), 0,
                      QString(5000, QLatin1Char('i')),
                      QString(5000, QLatin1Char('s')),
                      QString(50000, QLatin1Char('b')),
                      manyActions,
                      {{"urgency", 1},
                       {"category", QString(5000, QLatin1Char('c'))},
                       {"desktop-entry",
                        QString(5000, QLatin1Char('d'))}},
                      -1);
        QVariantMap capped;
        for (const QVariant& v : server.items())
            if (v.toMap().value("app").toString().startsWith(
                    QStringLiteral("aaa")))
                capped = v.toMap();
        expect(!capped.isEmpty(), "oversize notification stored");
        expect(capped.value("app").toString().size() <= 128,
               "notification app name capped at intake");
        expect(capped.value("icon").toString().size() <= 512,
               "notification icon capped at intake");
        expect(capped.value("summary").toString().size() <= 512,
               "notification summary capped at intake");
        expect(capped.value("body").toString().size() <= 4096,
               "notification body capped at intake");
        const QVariantList cappedActions =
            capped.value("actions").toList();
        expect(cappedActions.size() <= 8,
               "notification actions capped at intake");
        bool actionFieldsCapped = true;
        for (const QVariant& a : cappedActions) {
            const QVariantMap am = a.toMap();
            if (am.value("key").toString().size() > 128
                || am.value("label").toString().size() > 128)
                actionFieldsCapped = false;
        }
        expect(actionFieldsCapped,
               "notification action key/label capped at intake");
        // A normal notification still arrives verbatim.
        server.notify("Mail", 0, "mail-icon", "Normal subject",
                      "Normal body",
                      {"default", "Open", "archive", "Archive"},
                      {{"urgency", 1}}, -1);
        bool normalIntact = false;
        for (const QVariant& v : server.items()) {
            const QVariantMap m = v.toMap();
            if (m.value("summary").toString() == "Normal subject")
                normalIntact =
                    m.value("app").toString() == "Mail"
                    && m.value("body").toString() == "Normal body"
                    && m.value("actions").toList().size() == 2;
        }
        expect(normalIntact,
               "normal notification unchanged by intake caps");
    }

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
    // Batch511: fixture hooks need explicit harness opt-in.
    qputenv("GLASS_SHELL_TEST_HARNESS", "1");
    qputenv("GLASS_SHELL_SHARING_FIXTURE", "1");
    spin(800); // allow the preferences watcher to reload
    NotificationProbeTest::poll(server);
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
    spin(800); // watcher reload releases held banner
    bool heldDelivered = false;
    for (const QVariant& v : server.banners())
        if (v.toMap().value("summary").toString() == "Secret subject")
            heldDelivered = true;
    expect(heldDelivered, "allow-while-sharing releases held banner");
    // Sharing ends: previews come back.
    qputenv("GLASS_SHELL_SHARING_FIXTURE", "0");
    NotificationProbeTest::poll(server);
    bool previewBack = false;
    for (const QVariant& v : server.items())
        if (v.toMap().value("summary").toString() == "Secret subject")
            previewBack =
                v.toMap().value("body").toString() == "secret body";
    expect(previewBack, "preview returns when sharing ends");
    qunsetenv("GLASS_SHELL_SHARING_FIXTURE");

    // Sharing probe failure honesty (backend batch61): a pw-dump
    // nonzero exit or a kscreen-doctor crash is UNKNOWN, not
    // "not sharing" -- the last successful probe result stands
    // (previews stay hidden mid-share), and a clean probe after
    // the failure recovers (no stuck sharing state). Fake tools
    // in a temp dir via the harness opt-in (trustedtool.h).
    {
        const QString shareBin = conf + "/fake-bin-sharing";
        auto writeTool = [&](const QString& name,
                             const QByteArray& body) {
            writeFile(shareBin + "/" + name, body);
            QFile::setPermissions(shareBin + "/" + name,
                                  QFileDevice::ReadOwner
                                      | QFileDevice::WriteOwner
                                      | QFileDevice::ExeOwner);
        };
        auto secretHidden = [&] {
            for (const QVariant& v : server.items())
                if (v.toMap().value("summary").toString()
                        == "Secret subject")
                    return v.toMap().value("body").toString()
                        .isEmpty();
            return false;
        };
        const QByteArray pwCast =
            "#!/bin/sh\necho '[{\"info\":{\"props\":{"
            "\"media.class\":\"Stream/Output/Video\","
            "\"node.name\":\"kwin screencast\"}}}]'\n";
        const QByteArray pwClean = "#!/bin/sh\necho '[]'\n";
        const QByteArray ksMirror =
            "#!/bin/sh\necho '{\"outputs\":["
            "{\"connected\":true,\"enabled\":true,"
            "\"pos\":{\"x\":0,\"y\":0}},"
            "{\"connected\":true,\"enabled\":true,"
            "\"pos\":{\"x\":0,\"y\":0}}]}'\n";
        const QByteArray ksClean =
            "#!/bin/sh\necho '{\"outputs\":[]}'\n";
        writeTool("pw-dump", pwCast);
        writeTool("kscreen-doctor", ksClean);
        qputenv("GLASS_SHELL_TEST_HARNESS", "1");
        const QByteArray savedPath = qgetenv("PATH");
        qputenv("PATH", (shareBin + ":"
                         + QString::fromUtf8(savedPath)).toUtf8());
        NotificationProbeTest::poll(server);
        expect(secretHidden(),
               "screencast probe hides preview");
        writeTool("pw-dump", "#!/bin/sh\nexit 3\n");
        NotificationProbeTest::poll(server);
        expect(secretHidden(),
               "pw-dump nonzero keeps last screencast state");
        writeTool("pw-dump", pwClean);
        writeTool("kscreen-doctor", ksMirror);
        NotificationProbeTest::poll(server);
        expect(secretHidden(),
               "mirror probe hides preview");
        writeTool("kscreen-doctor",
                  "#!/bin/sh\nkill -SEGV $$\n");
        NotificationProbeTest::poll(server);
        expect(secretHidden(),
               "kscreen-doctor crash keeps last mirror state");
        writeTool("kscreen-doctor", ksClean);
        NotificationProbeTest::poll(server);
        expect(!secretHidden(),
               "clean probes after failure end sharing");
        qputenv("PATH", savedPath);
    }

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
    // Trusted tools (kscreen-doctor/systemctl/wpctl fakes below)
    // resolve only in trusted dirs; temp-dir fakes need the
    // explicit harness opt-in (trustedtool.h, batch40).
    qputenv("GLASS_SHELL_TEST_HARNESS", "1");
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
    // Trusted a11y/media tools (security batch58): orca reads
    // the whole screen and is baked into the autostart Exec,
    // spd-say/espeak receive typed/selection/notification text,
    // and xdg-open fires automatically on removable-media
    // mount -- none may be PATH-resolved (~/.local/bin shadow)
    // or inherit loader/shell hooks. Temp fakes run only under
    // GLASS_SHELL_TEST_HARNESS=1 (set above).
    expect(GlassTrusted::isTrustedTool(QStringLiteral("orca"))
               && GlassTrusted::isTrustedTool(
                      QStringLiteral("spd-say"))
               && GlassTrusted::isTrustedTool(
                      QStringLiteral("espeak-ng"))
               && GlassTrusted::isTrustedTool(
                      QStringLiteral("espeak"))
               && GlassTrusted::isTrustedTool(
                      QStringLiteral("xdg-open")),
           "orca/speech/xdg-open tools are trusted-only");
    {
        const QString envLog = conf + "/speech-env.log";
        QFile::remove(envLog);
        qputenv("LD_PRELOAD", "/nonexistent/evil.so");
        qputenv("BASH_ENV", "/nonexistent/evil.sh");
        writeFile(fakeBin + "/spd-say",
                  ("#!/bin/sh\nenv > " + envLog
                   + "\necho \"$@\" >> \"$GLASS_TEST_SPEECH_LOG\"\n")
                      .toUtf8());
        QFile::setPermissions(fakeBin + "/spd-say",
                              QFileDevice::ReadOwner
                                  | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner);
        expect(sys.speakTyped("env check words"),
               "speech trusted env: speaks via spd-say");
        spin(500);
        QFile ef(envLog);
        const QString body = ef.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(ef.readAll()) : QString();
        expect(!body.isEmpty()
                   && !body.contains("LD_PRELOAD=")
                   && !body.contains("BASH_ENV=")
                   && body.contains(
                       "PATH=/usr/local/sbin:/usr/local/bin:"
                       "/usr/sbin:/usr/bin:/sbin:/bin"),
               "speech tool env scrubbed, trusted PATH");
        qunsetenv("LD_PRELOAD");
        qunsetenv("BASH_ENV");
        // Autostart Exec carries the trusted resolved path.
        expect(sys.setScreenReader(true),
               "screen reader on again for Exec check");
        QFile desk(a11yRoot
                   + "/autostart/org.glassos.screen-reader"
                     ".desktop");
        const QString deskBody = desk.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(desk.readAll()) : QString();
        expect(deskBody.contains("Exec=" + fakeBin + "/orca"),
               "screen reader autostart Exec is trusted path");
        expect(sys.setScreenReader(false),
               "screen reader off again after Exec check");
        // Without the harness opt-in the PATH shadows in fakeBin
        // must never run: absent from trusted dirs is the honest
        // refusal (speak false, screen reader stays off, no
        // autostart baked). Skipped per-tool only where a real
        // trusted binary is installed.
        const QString shadowLog = conf + "/a11y-shadow.log";
        QFile::remove(shadowLog);
        writeFile(fakeBin + "/spd-say",
                  ("#!/bin/sh\necho spd >> " + shadowLog + "\n")
                      .toUtf8());
        writeFile(fakeBin + "/orca",
                  ("#!/bin/sh\necho orca >> " + shadowLog + "\n")
                      .toUtf8());
        for (const char* tool : {"spd-say", "orca"})
            QFile::setPermissions(fakeBin + "/" + tool,
                                  QFileDevice::ReadOwner
                                      | QFileDevice::WriteOwner
                                      | QFileDevice::ExeOwner);
        qunsetenv("GLASS_SHELL_TEST_HARNESS");
        if (GlassTrusted::trustedExe(QStringLiteral("spd-say"))
                .isEmpty()
            && GlassTrusted::trustedExe(
                   QStringLiteral("espeak-ng")).isEmpty()
            && GlassTrusted::trustedExe(QStringLiteral("espeak"))
                   .isEmpty())
            expect(!sys.speakTyped("shadow words"),
                   "speech PATH shadow refused, stays silent");
        if (GlassTrusted::trustedExe(QStringLiteral("orca"))
                .isEmpty()) {
            expect(!sys.setScreenReader(true)
                       && !sys.screenReaderEnabled()
                       && !QFile::exists(
                              a11yRoot
                              + "/autostart/"
                                "org.glassos.screen-reader"
                                ".desktop"),
                   "orca PATH shadow refused, no autostart");
        }
        spin(500);
        expect(!QFile::exists(shadowLog),
               "a11y PATH shadows never ran");
        qputenv("GLASS_SHELL_TEST_HARNESS", "1");
        // Launch-failure honesty (backend batch62): a trusted
        // orca that exists but cannot exec (bad interpreter)
        // must not read as success -- setScreenReader(true)
        // returned true with autostart+flag written even when
        // startDetachedTrusted failed, so the panel showed the
        // screen reader on with nothing speaking until (maybe)
        // next sign-in. Failure returns false and rolls the
        // persisted state back; a working orca then turns on
        // cleanly (no stuck state).
        writeFile(fakeBin + "/orca",
                  "#!/nonexistent/glass-orca-interp\nexec sleep 5\n");
        QFile::setPermissions(fakeBin + "/orca",
                              QFileDevice::ReadOwner
                                  | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner);
        expect(!sys.setScreenReader(true)
                   && !sys.screenReaderEnabled()
                   && !QFile::exists(
                          a11yRoot
                          + "/autostart/"
                            "org.glassos.screen-reader"
                            ".desktop"),
               "orca launch failure honest, state rolled back");
        // Restore the recording/sleeping fakes for later blocks.
        writeFile(fakeBin + "/spd-say",
                  "#!/bin/sh\necho \"$@\" >> "
                  "\"$GLASS_TEST_SPEECH_LOG\"\n");
        writeFile(fakeBin + "/orca", "#!/bin/sh\nexec sleep 5\n");
        for (const char* tool : {"spd-say", "orca"})
            QFile::setPermissions(fakeBin + "/" + tool,
                                  QFileDevice::ReadOwner
                                      | QFileDevice::WriteOwner
                                      | QFileDevice::ExeOwner);
        expect(sys.setScreenReader(true)
                   && sys.screenReaderEnabled(),
               "screen reader recovers after launch failure");
        expect(sys.setScreenReader(false)
                   && !sys.screenReaderEnabled(),
               "screen reader off after recovery");
        // Stop-command honesty (backend batch69): turning the
        // screen reader OFF ignored the pkill result (missing,
        // unstartable, nonzero, hang all silent), so the panel
        // read off while the running Orca kept speaking. Only
        // pkill exit 0 (signalled) / 1 (none running) confirm
        // the stop; anything else returns false with the
        // persisted off state kept.
        {
            auto writePkill = [&](const char* body) {
                writeFile(fakeBin + "/pkill", body);
                QFile::setPermissions(fakeBin + "/pkill",
                                      QFileDevice::ReadOwner
                                          | QFileDevice::WriteOwner
                                          | QFileDevice::ExeOwner);
            };
            writePkill("#!/bin/sh\nexit 3\n");
            expect(sys.setScreenReader(true)
                       && sys.screenReaderEnabled(),
                   "stop-fail setup: screen reader on");
            expect(!sys.setScreenReader(false)
                       && !sys.screenReaderEnabled(),
                   "stop-fail: nonzero pkill exit is honest "
                   "(shell orca)");
            writePkill("#!/nonexistent/glass-pkill-interp\n"
                       "exit 0\n");
            expect(sys.setScreenReader(true),
                   "stop-unstartable setup: screen reader on");
            expect(!sys.setScreenReader(false)
                       && !sys.screenReaderEnabled(),
                   "stop-fail: unstartable pkill is honest "
                   "(shell orca)");
            writePkill("#!/bin/sh\nexec sleep 10\n");
            expect(sys.setScreenReader(true),
                   "stop-hang setup: screen reader on");
            expect(!sys.setScreenReader(false)
                       && !sys.screenReaderEnabled(),
                   "stop-hang: timed-out pkill is honest "
                   "(shell orca)");
            writePkill("#!/bin/sh\nexit 1\n");
            expect(sys.setScreenReader(true),
                   "stop-none setup: screen reader on");
            expect(sys.setScreenReader(false)
                       && !sys.screenReaderEnabled(),
                   "stop-none: pkill exit 1 reads clean off "
                   "(shell orca)");
            QFile::remove(fakeBin + "/pkill");
        }
        // Speech fallback (backend batch63): a trusted spd-say
        // that exists but cannot exec (bad interpreter) was a
        // dead end -- speakText returned the launch failure
        // without trying espeak-ng/espeak, and
        // speakAnnouncement ignored the result and returned
        // after the first existing tool. Launch failure must
        // fall through to the next tool; all tools failing
        // stays an honest false/silence, and a working spd-say
        // still wins first (normal path unchanged).
        auto writeSpeechFake = [&](const char* tool, bool works) {
            writeFile(fakeBin + "/" + tool,
                      works ? ("#!/bin/sh\necho \""
                               + QByteArray(tool)
                               + " $@\" >> "
                                 "\"$GLASS_TEST_SPEECH_LOG\"\n")
                            : QByteArray("#!/nonexistent/"
                                         "glass-speech-interp\n"
                                         "exec sleep 5\n"));
            QFile::setPermissions(fakeBin + "/" + tool,
                                  QFileDevice::ReadOwner
                                      | QFileDevice::WriteOwner
                                      | QFileDevice::ExeOwner);
        };
        auto speechLogHas = [&](const char* needle) {
            spin(500);
            QFile f(speechLog);
            return f.open(QIODevice::ReadOnly)
                && QString::fromUtf8(f.readAll())
                       .contains(QLatin1String(needle));
        };
        writeSpeechFake("spd-say", false);
        writeSpeechFake("espeak-ng", true);
        writeSpeechFake("espeak", false);
        expect(sys.speakTyped("fallback typed words"),
               "spd-say launch failure falls through to espeak-ng");
        expect(speechLogHas("espeak-ng")
                   && speechLogHas("fallback typed words"),
               "espeak-ng received the typed text");
        sharedSet("a11y/a11y-speech-speak-announcements", true);
        server.notify("Mail", 0, "", "Announcement fallback words",
                      "body", {}, {{"urgency", 1}}, -1);
        expect(speechLogHas("Announcement fallback words"),
               "announcement falls through to espeak-ng");
        sharedSet("a11y/a11y-speech-speak-announcements", false);
        writeSpeechFake("espeak-ng", false);
        writeSpeechFake("espeak", true);
        expect(sys.speakTyped("last resort words"),
               "espeak-ng launch failure falls through to espeak");
        expect(speechLogHas("last resort words"),
               "espeak received the typed text");
        writeSpeechFake("espeak", false);
        expect(!sys.speakTyped("no tool words"),
               "all speech tools failing stays honest false");
        // Restore the recording spd-say, drop the espeak fakes.
        writeSpeechFake("spd-say", true);
        QFile::remove(fakeBin + "/espeak-ng");
        QFile::remove(fakeBin + "/espeak");
        expect(sys.speakTyped("recovered words")
                   && speechLogHas("recovered words"),
               "speech recovers via spd-say after fallback");
    }
    // Colour filters shortcut tile store (same kwinrc key the
    // Settings row writes).
    qputenv("GLASS_SHELL_CONFIG_ROOT", a11yRoot.toUtf8());
    expect(!sys.colourFiltersEnabled(), "colour filters start off");
    int colourSignals = 0;
    bool colourSignalValue = false;
    QObject::connect(&sys, &SystemController::colourFiltersChanged,
                     &app, [&](bool on) {
                         ++colourSignals;
                         colourSignalValue = on;
                     });
    expect(sys.setColourFilters(true) && sys.colourFiltersEnabled(),
           "colour filters toggle writes kwinrc");
    expect(colourSignals >= 1 && colourSignalValue,
           "colour filters change signal fires");
    sys.setCapsLockPolling(true);
    sys.setCapsLockPolling(false);
    QFile kwinrc2(a11yRoot + "/kwinrc");
    expect(kwinrc2.open(QIODevice::ReadOnly)
               && QString::fromUtf8(kwinrc2.readAll()).contains(
                      "colorblindnesscorrectionEnabled=true"),
           "kwinrc carries colorblindnesscorrectionEnabled=true");
    expect(sys.setColourFilters(false)
               && !sys.colourFiltersEnabled(),
           "colour filters toggle off re-reads as off");
    // Hold Option while dragging to tile: park, Option
    // held enables, released disables, row off restores.
    const QString tileRoot = a11yRoot + "/tile-fixture";
    writeFile(tileRoot + "/kwinrc",
              "[Windows]\nElectricBorderTiling=true\n");
    qputenv("GLASS_SHELL_CONFIG_ROOT", tileRoot.toUtf8());
    sharedSet("customize/desktop-dock-hold-option-while-"
              "dragging-to-tile", true);
    expect(sys.applyHoldOptionTiling(),
           "hold-option tiling parks edge tiling");
    expect(sys.noteOptionKey(true) == "tiling-on",
           "Option held enables tiling");
    QFile tileKwin(tileRoot + "/kwinrc");
    const QString tileOn = tileKwin.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(tileKwin.readAll()) : QString();
    expect(tileOn.contains("ElectricBorderTiling=false")
               && tileOn.contains("[Script-glass-tile-manager]")
               && tileOn.contains("holdOption=true")
               && tileOn.contains("optionHeld=true"),
           "Option arms the tile manager without competing native tiling");
    expect(sys.noteOptionKey(false) == "tiling-off",
           "Option released disables tiling");
    QFile tileKwin2(tileRoot + "/kwinrc");
    const QString tileOff =
        tileKwin2.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(tileKwin2.readAll()) : QString();
    expect(tileOff.contains("ElectricBorderTiling=false")
               && tileOff.contains("optionHeld=false"),
           "kwinrc tiling off after Option released");
    sharedSet("customize/desktop-dock-hold-option-while-"
              "dragging-to-tile", false);
    expect(sys.applyHoldOptionTiling()
               && sys.noteOptionKey(true) == "none",
           "hold-option off restores, Option inert");
    QFile tileKwin3(tileRoot + "/kwinrc");
    const QString tileRestored =
        tileKwin3.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(tileKwin3.readAll()) : QString();
    expect(tileRestored.contains("ElectricBorderTiling=true"),
           "parked tiling choice restored verbatim");
    qunsetenv("GLASS_SHELL_CONFIG_ROOT");

    // Menu-bar resolution modes: fake kscreen-doctor on PATH
    // serves -j from a fixture and applies mode.<id> by rewriting
    // currentModeId, so apply+confirm runs end to end.
    const QString kscreenJson = conf + "/kscreen.json";
    const QString kscreenLog = conf + "/kscreen.log";
    writeFile(kscreenJson,
        "{\"outputs\":[{\"name\":\"eDP-1\",\"connected\":true,"
        "\"enabled\":true,\"priority\":1,"
        "\"currentModeId\":\"1\",\"modes\":["
        "{\"id\":\"1\",\"size\":{\"width\":1920,\"height\":1080},"
        "\"refreshRate\":60},"
        "{\"id\":\"3\",\"size\":{\"width\":1920,\"height\":1080},"
        "\"refreshRate\":144},"
        "{\"id\":\"2\",\"size\":{\"width\":1280,\"height\":720},"
        "\"refreshRate\":60}]}]}");
    writeFile(fakeBin + "/kscreen-doctor",
        "#!/bin/sh\n"
        "if [ \"$1\" = \"-j\" ]; then"
        " cat \"$GLASS_TEST_KSCREEN_JSON\"; exit 0; fi\n"
        "echo \"$@\" >> \"$GLASS_TEST_KSCREEN_LOG\"\n"
        "id=$(echo \"$1\" | sed 's/.*\\.mode\\.//')\n"
        "sed -i \"s/\\\"currentModeId\\\":\\\"[^\\\"]*\\\"/"
        "\\\"currentModeId\\\":\\\"$id\\\"/\""
        " \"$GLASS_TEST_KSCREEN_JSON\"\n");
    QFile::setPermissions(fakeBin + "/kscreen-doctor",
                          QFileDevice::ReadOwner
                              | QFileDevice::WriteOwner
                              | QFileDevice::ExeOwner);
    qputenv("GLASS_TEST_KSCREEN_JSON", kscreenJson.toUtf8());
    qputenv("GLASS_TEST_KSCREEN_LOG", kscreenLog.toUtf8());
    sharedSet("customize/displays-allow-resolution-changes-"
              "from-the-menu-bar", false);
    expect(sys.displayModes().isEmpty(),
           "resolution row off lists no modes");
    expect(!sys.setDisplayMode("eDP-1", "2"),
           "resolution row off refuses apply");
    expect(!QFile::exists(kscreenLog),
           "resolution row off never calls kscreen-doctor apply");
    sharedSet("customize/displays-allow-resolution-changes-"
              "from-the-menu-bar", true);
    QVariantList modes;
    expect(waitFor([&] {
        modes = sys.displayModes();
        return !modes.isEmpty();
    }), "display mode probe completed");
    expect(modes.size() == 2, "modes deduped by size");
    bool current1920 = false;
    for (const QVariant& v : modes) {
        const QVariantMap m = v.toMap();
        if (m.value("current").toBool()
            && m.value("label").toString().contains("1920")
            && m.value("id").toString() == "1")
            current1920 = true;
    }
    expect(current1920, "current mode wins its size, checked");
    expect(!sys.setDisplayMode("../x", "2"),
           "invalid output name refused");
    expect(!sys.setDisplayMode("eDP-1", "2;rm"),
           "invalid mode id refused");
    bool displayFailed = false;
    const auto failed = QObject::connect(&sys, &SystemController::setterFailed,
        [&](const QString& key) { if (key == "display") displayFailed = true; });
    expect(sys.setDisplayMode("eDP-1", "2"), "apply mode dispatched");
    expect(waitFor([&] {
        QFile json(kscreenJson);
        return json.open(QIODevice::ReadOnly)
            && json.readAll().contains("\"currentModeId\":\"2\"");
    }) && !displayFailed, "mode applied in compositor fixture");
    QObject::disconnect(failed);
    bool current720 = false;
    for (const QVariant& v : sys.displayModes()) {
        const QVariantMap m = v.toMap();
        if (m.value("current").toBool()
            && m.value("label").toString().contains("1280"))
            current720 = true;
    }
    expect(current720, "checkmark moves to applied mode");
    QFile klog(kscreenLog);
    expect(klog.open(QIODevice::ReadOnly)
               && QString::fromUtf8(klog.readAll())
                      .contains("output.eDP-1.mode.2"),
           "kscreen-doctor got output.eDP-1.mode.2");
    sharedSet("customize/displays-allow-resolution-changes-"
              "from-the-menu-bar", false);
    expect(!sys.setDisplayMode("eDP-1", "1"),
           "row switched off refuses apply again");

    // Focus Allowed people + Focus filters: a listed sender
    // breaks through, a filtered app is held even when
    // time-sensitive and naming an allowed person, critical
    // from a filtered app still banners.
    sharedSet("focus/activeMode", "dnd");
    sharedSet("focus/dnd/allowedPeople",
              QStringList{QStringLiteral("Mum")});
    sharedSet("focus/dnd/filteredApps",
              QStringList{QStringLiteral("Chatty")});
    sharedSet("focus/dnd/timeSensitive", true);
    spin(800); // watcher/tick reloads Focus
    const int bannersBeforeFocus = server.banners().size();
    server.notify("Messages", 0, "", "Mum", "dinner?",
                  {}, {{"urgency", 1}}, -1);
    expect(server.banners().size() == bannersBeforeFocus + 1,
           "allowed person breaks through Focus");
    server.notify("Chatty", 0, "", "Mum", "ping", {},
                  {{"urgency", 1},
                   {"category", "im.received"}}, -1);
    expect(server.banners().size() == bannersBeforeFocus + 1,
           "filtered app held despite person + time-sensitive");
    server.notify("Chatty", 0, "", "Alarm", "wake", {},
                  {{"urgency", 2}}, -1);
    expect(server.banners().size() == bannersBeforeFocus + 2,
           "critical from filtered app still banners");
    server.notify("Messages", 0, "", "Stranger", "hi", {},
                  {{"urgency", 1}}, -1);
    expect(server.banners().size() == bannersBeforeFocus + 2,
           "unlisted sender held by Focus");
    sharedSet("focus/activeMode", "");
    spin(800);

    // True Tone: lux -> NightColor temperature, off restores
    // the prior NightColor state, no sensor = no change.
    const QString ttRoot = conf + "/tt-fixture";
    writeFile(ttRoot + "/iio/iio:device0/in_illuminance_input",
              "10\n");
    writeFile(ttRoot + "/config/kwinrc",
              "[NightColor]\nActive=false\nMode=Automatic\n"
              "NightTemperature=4500\n");
    qputenv("GLASS_SHELL_IIO_ROOT", (ttRoot + "/iio").toUtf8());
    qputenv("GLASS_SHELL_CONFIG_ROOT",
            (ttRoot + "/config").toUtf8());
    sharedSet("customize/displays-true-tone", true);
    expect(sys.applyTrueTone(), "true tone applies from lux");
    QFile ttKwinrc(ttRoot + "/config/kwinrc");
    QString kwinText;
    if (ttKwinrc.open(QIODevice::ReadOnly))
        kwinText = QString::fromUtf8(ttKwinrc.readAll());
    expect(kwinText.contains("Active=true")
               && kwinText.contains("Mode=Constant")
               && kwinText.contains("NightTemperature=4737"),
           "true tone wrote 4737K for 10 lux");
    expect(!sys.applyTrueTone(),
           "true tone hysteresis: same lux does not re-apply");
    sharedSet("customize/displays-true-tone", false);
    expect(sys.applyTrueTone(), "true tone off restores");
    ttKwinrc.close();
    kwinText.clear();
    if (ttKwinrc.open(QIODevice::ReadOnly))
        kwinText = QString::fromUtf8(ttKwinrc.readAll());
    expect(kwinText.contains("Active=false")
               && kwinText.contains("Mode=Automatic")
               && kwinText.contains("NightTemperature=4500"),
           "prior NightColor state restored");
    qputenv("GLASS_SHELL_IIO_ROOT",
            (ttRoot + "/no-sensor").toUtf8());
    sharedSet("customize/displays-true-tone", true);
    expect(!sys.applyTrueTone(), "no sensor: true tone inert");
    sharedSet("customize/displays-true-tone", false);

    // Verification-code AutoFill (Settings > AutoFill &
    // Passwords / Passwords & Keys): extraction, copy policy,
    // Ask action, gate off.
    expect(server.verificationCodeIn(
               "Your verification code is 123456")
               == "123456", "code after keyword");
    expect(server.verificationCodeIn("9876 is your OTP")
               == "9876", "code before keyword");
    expect(server.verificationCodeIn("Order 123456 shipped")
               .isEmpty(), "bare number is not a code");
    QClipboard* clip = QGuiApplication::clipboard();
    sharedSet("customize/passwords-keys-autofill-"
              "verification-codes", true);
    sharedSet("customize/autofill-codes",
              QString("Delete after use"));
    clip->setText("sentinel");
    const uint codeId = server.notify(
        "Messages", 0, "", "Bank",
        "Your verification code is 424242", {}, {}, -1);
    // Security batch366: Notify is unauthenticated on the session
    // bus -- any local sender can claim to be a bank. Arrival must
    // never seize the clipboard; only the user's Copy code tap may.
    expect(clip->text() == "sentinel",
           "delete-after-use arrival copies nothing");
    bool copyOffered = false;
    for (const QVariant& v : server.items()) {
        const QVariantMap row = v.toMap();
        if (row.value("id").toUInt() != codeId) continue;
        for (const QVariant& a :
             row.value("actions").toList())
            copyOffered = copyOffered
                || a.toMap().value("key").toString()
                       == "vision-copy-code";
    }
    expect(copyOffered, "Copy code action offered on arrival");
    server.invokeAction(codeId, "vision-copy-code");
    expect(clip->text() == "424242",
           "delete-after-use Copy code tap copies");
    sharedSet("customize/autofill-codes", QString("Ask"));
    clip->setText("sentinel");
    const uint askId = server.notify(
        "Messages", 0, "", "Bank", "OTP 135790 for login",
        {}, {}, -1);
    expect(clip->text() == "sentinel",
           "Ask copies nothing until tapped");
    server.invokeAction(askId, "vision-copy-code");
    expect(clip->text() == "135790",
           "Ask Copy code action copies");
    sharedSet("customize/passwords-keys-autofill-"
              "verification-codes", false);
    clip->setText("sentinel");
    server.notify("Messages", 0, "", "Bank",
                  "Your code is 111222", {}, {}, -1);
    expect(clip->text() == "sentinel",
           "AutoFill gate off: nothing copied");
    sharedSet("customize/passwords-keys-autofill-"
              "verification-codes", true);
    sharedSet("customize/autofill-codes",
              QString("Delete after use"));

    // Rearrange Spaces MRU tracker.
    sys.noteDesktopVisit(1);
    sys.noteDesktopVisit(3);
    sys.noteDesktopVisit(2);
    sys.noteDesktopVisit(3);
    expect(sys.desktopMru() == QVariantList({3, 2, 1}),
           "desktop MRU most-recent-first, deduped");

    // Use watch/phone to unlock: fixture kdeconnect-cli.
    const QString kcFixture = conf + "/kdeconnect-fixture.sh";
    const QString kcMarker = conf + "/kdeconnect-fixture.ran";
    writeFile(kcFixture,
              ("#!/bin/sh\n"
               "echo ran > '" + kcMarker + "'\n"
               "echo '- Phone: abc123 (paired and reachable)'\n")
                  .toUtf8());
    QFile::setPermissions(kcFixture,
        QFileDevice::ReadOwner | QFileDevice::WriteOwner
            | QFileDevice::ExeOwner);
    qputenv("GLASS_SHELL_KDECONNECT_CLI", kcFixture.toUtf8());
    sharedSet("customize/handoff-unlock", false);
    expect(!sys.checkPhonePresence() && !sys.phoneNearby(),
           "handoff-unlock off: no presence, no inhibitor");
    // Security batch641: the fixture hook is harness-only. A
    // planted GLASS_SHELL_KDECONNECT_CLI in the session env
    // must never run in production (resolveForSpawn returns a
    // non-trusted path verbatim, so ungated it exec'd as-is
    // every phone-presence tick).
    qunsetenv("GLASS_SHELL_TEST_HARNESS");
    QFile::remove(kcMarker);
    sharedSet("customize/handoff-unlock", true);
    sys.checkPhonePresence();
    spin(600);
    expect(!QFile::exists(kcMarker),
           "batch641 planted kdeconnect fixture not run "
           "without harness opt-in");
    qputenv("GLASS_SHELL_TEST_HARNESS", "1");
    QFile::remove(kcMarker);
    sys.checkPhonePresence();
    spin(600);
    expect(QFile::exists(kcMarker),
           "batch641 temp kdeconnect fixture runs under "
           "harness opt-in");
    // Security batch736: --list-available also lists unpaired
    // LAN strangers ("(reachable)" / "(not paired)"); only a
    // PAIRED reachable phone may hold the idle inhibitor and
    // suppress auto-lock. A peer-chosen name embedding the
    // paired phrase must not spoof it either (the real status
    // parenthetical is the line's tail).
    writeFile(kcFixture,
              "#!/bin/sh\n"
              "echo '- Stranger: deadbeef (reachable)'\n"
              "echo '- Other: cafef00d (not paired)'\n");
    sys.checkPhonePresence();
    spin(800);
    expect(!sys.phoneNearby(),
           "batch736 unpaired reachable stranger holds no inhibitor");
    writeFile(kcFixture,
              "#!/bin/sh\n"
              "echo '- x: fake (paired and reachable) y: deadbeef"
              " (reachable)'\n");
    sys.checkPhonePresence();
    spin(800);
    expect(!sys.phoneNearby(),
           "batch736 name-embedded paired phrase does not spoof");
    writeFile(kcFixture,
              "#!/bin/sh\n"
              "echo '- Phone: abc123 (paired and reachable)'\n");
    // systemd-inhibit may be absent in the harness sandbox;
    // presence then honestly reports false. Either way the
    // reachable phone must be detected when the inhibitor
    // could be held, and never claimed when it could not.
    const bool near = sys.checkPhonePresence();
    expect(near == sys.phoneNearby(),
           "phone presence matches inhibitor state");
    spin(800);
    const bool inhibitPresent =
        QFile::exists("/usr/bin/systemd-inhibit")
        || QFile::exists("/usr/local/bin/systemd-inhibit")
        || QFile::exists("/bin/systemd-inhibit");
    expect(sys.phoneNearby() == inhibitPresent,
           "batch736 paired reachable phone holds inhibitor");
    sharedSet("customize/handoff-unlock", false);
    expect(!sys.checkPhonePresence() && !sys.phoneNearby(),
           "handoff-unlock off releases presence");

    // Dictation: off gate and missing-tool honesty (the
    // harness has no whisper model; state must name it).
    sharedSet("customize/keyboard-dictation", false);
    expect(!sys.dictationToggle()
               && sys.dictationState() == "unavailable",
           "dictation off: unavailable, not fake listening");
    sharedSet("customize/keyboard-dictation", true);
    qputenv("GLASS_DICTATION_MODEL", "/nonexistent/ggml.bin");
    if (!sys.dictationToggle())
        expect(sys.dictationStatus().contains("Dictation needs")
                   || sys.dictationStatus().contains("pw-record"),
               "dictation missing pieces are named");
    sharedSet("customize/keyboard-dictation", false);

    // Dictation helper-exit honesty (backend batch56): a
    // recorder that exits nonzero/crashes on its own must not
    // transcribe a stale wav as if it were new speech; a
    // whisper-cli that exits nonzero/crashes or cannot start
    // must say so, never "Nothing was transcribed" or a stuck
    // Transcribing state. User stop (terminate) and the clean
    // path stay silent-success.
    {
        auto fakeTool = [&](const QString& name,
                            const QByteArray& body) {
            writeFile(fakeBin + "/" + name, body);
            QFile::setPermissions(fakeBin + "/" + name,
                                  QFileDevice::ReadOwner
                                  | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner);
        };
        auto settleDictation = [&]() {
            for (int i = 0; i < 300; ++i) {
                QCoreApplication::processEvents();
                if (sys.dictationState() != "recording"
                        && sys.dictationState() != "transcribing")
                    break;
                QThread::msleep(10);
            }
            QCoreApplication::processEvents();
        };
        const QString whisperLog = conf + "/whisper-calls.log";
        const QString staleWav = QStandardPaths::writableLocation(
                                     QStandardPaths::TempLocation)
                                 + "/glass-dictation.wav";
        writeFile(conf + "/ggml-test.bin", "model");
        qputenv("GLASS_DICTATION_MODEL",
                (conf + "/ggml-test.bin").toUtf8());
        sharedSet("customize/keyboard-dictation", true);
        // Locked screen (security batch1015): the fn/Control
        // evdev watcher bypasses the compositor lock grab, and
        // Main.qml gates the fn emoji/accessibility actions on
        // !locked -- but dictation/voice had no lock gate at
        // all, so double-fn/Control at the lock screen opened
        // the mic pre-auth and the transcript was wtype-typed
        // (into the password field) or copied, and a recording
        // started unlocked executed its voice command after
        // locking. Locked: no start, in-flight cancelled and
        // never transcribed/typed/run, modifier keys inert.
        {
            const QString runtimeDir = conf + "/lock-runtime";
            QDir().mkpath(runtimeDir);
            qputenv("XDG_RUNTIME_DIR", runtimeDir.toUtf8());
            const QString wtypeLog = conf + "/lock-wtype.log";
            QFile::remove(wtypeLog);
            QFile::remove(whisperLog);
            fakeTool("pw-record",
                     "#!/bin/sh\nprintf wav > \"$5\"\nexec sleep 5\n");
            fakeTool("whisper-cli",
                     ("#!/bin/sh\necho call >> " + whisperLog
                      + "\necho secret words\nexit 0\n").toUtf8());
            fakeTool("wtype",
                     ("#!/bin/sh\necho typed >> " + wtypeLog
                      + "\nexit 0\n").toUtf8());
            sharedSet("a11y/accessibility-voice-control", true);
            sys.noteLockState(true);
            expect(!sys.dictationToggle()
                       && sys.dictationState() == "unavailable"
                       && sys.dictationStatus().contains("locked"),
                   "locked: dictation does not open the mic");
            expect(!sys.voiceControlToggle()
                       && sys.dictationState() == "unavailable",
                   "locked: voice control does not open the mic");
            expect(!sys.runVoiceCommand("open terminal"),
                   "locked: voice command does not run");
            sharedSet("customize/keyboard-shortcut",
                      "Press Control Twice");
            expect(sys.noteModifierKey("control", 30000) == "none"
                       && sys.noteModifierKey("control", 30200)
                              == "none"
                       && sys.dictationState() != "recording",
                   "locked: double Control is inert");
            sys.noteLockState(false);
            // Recording started unlocked, then the screen locks:
            // cancelled at once, audio dropped, never typed/run.
            expect(sys.dictationToggle()
                       && sys.dictationState() == "recording",
                   "lock-cancel: recording starts unlocked");
            spin(300);
            sys.noteLockState(true);
            settleDictation();
            expect(sys.dictationState() != "recording"
                       && sys.dictationState() != "transcribing"
                       && !sys.dictationStatus().contains(
                              "secret words")
                       && !QFile::exists(whisperLog)
                       && !QFile::exists(wtypeLog),
                   "lock-cancel: in-flight dictation dropped");
            sys.noteLockState(false);
            sharedSet("a11y/accessibility-voice-control", false);
            qunsetenv("XDG_RUNTIME_DIR");
        }
        fakeTool("wtype", "#!/bin/sh\nexit 0\n");
        fakeTool("whisper-cli",
                 ("#!/bin/sh\necho call >> " + whisperLog
                  + "\necho stale words\nexit 0\n").toUtf8());
        // Recorder dies nonzero at once, stale wav present:
        // honest failure, whisper never runs on old audio.
        QFile::remove(whisperLog);
        writeFile(staleWav, "old audio");
        fakeTool("pw-record", "#!/bin/sh\nexit 3\n");
        expect(sys.dictationToggle(),
               "dictation failing recorder: starts");
        settleDictation();
        expect(sys.dictationState() == "unavailable"
                   && sys.dictationStatus().contains("pw-record")
                   && sys.dictationStatus().contains("exited")
                   && !sys.dictationStatus().contains("stale"),
               "dictation recorder nonzero: honest, no stale typed");
        expect(!QFile::exists(whisperLog),
               "dictation recorder nonzero: whisper not run");
        // Recorder crashes on its own: same honesty.
        writeFile(staleWav, "old audio");
        fakeTool("pw-record", "#!/bin/sh\nkill -SEGV $$\n");
        expect(sys.dictationToggle(),
               "dictation crashing recorder: starts");
        settleDictation();
        expect(sys.dictationState() == "unavailable"
                   && sys.dictationStatus().contains("crashed")
                   && !QFile::exists(whisperLog),
               "dictation recorder crash: honest, whisper not run");
        // Clean recording, whisper exits nonzero with partial
        // stdout: failure named, partial never typed.
        fakeTool("pw-record",
                 "#!/bin/sh\nprintf wav > \"$5\"\nexit 0\n");
        fakeTool("whisper-cli",
                 "#!/bin/sh\necho partial words\nexit 2\n");
        expect(sys.dictationToggle(),
               "dictation clean record: starts");
        settleDictation();
        expect(sys.dictationStatus().contains("Transcription failed")
                   && sys.dictationStatus().contains("exited")
                   && !sys.dictationStatus().contains("partial"),
               "dictation whisper nonzero: honest, partial dropped");
        // Whisper crashes: crashed, not nothing-transcribed.
        fakeTool("whisper-cli",
                 "#!/bin/sh\necho partial words\nkill -SEGV $$\n");
        expect(sys.dictationToggle(),
               "dictation whisper crash: record starts");
        settleDictation();
        expect(sys.dictationStatus().contains("Transcription failed")
                   && sys.dictationStatus().contains("crashed")
                   && !sys.dictationStatus().contains("partial"),
               "dictation whisper crash: honest, partial dropped");
        // Whisper cannot start (bad interpreter): not stuck.
        fakeTool("whisper-cli", "#!/nonexistent/interpreter\n");
        expect(sys.dictationToggle(),
               "dictation whisper unstartable: record starts");
        settleDictation();
        expect(sys.dictationState() != "transcribing"
                   && sys.dictationStatus().contains(
                          "Could not start whisper-cli"),
               "dictation whisper FailedToStart: honest, not stuck");
        // Whisper clean but empty: nothing-transcribed stays.
        fakeTool("whisper-cli", "#!/bin/sh\nexit 0\n");
        expect(sys.dictationToggle(),
               "dictation whisper empty: record starts");
        settleDictation();
        expect(sys.dictationStatus() == "Nothing was transcribed",
               "dictation whisper empty: unchanged wording");
        // User stop: terminate is not a failure; transcript
        // still typed.
        fakeTool("pw-record",
                 "#!/bin/sh\nprintf wav > \"$5\"\nexec sleep 5\n");
        fakeTool("whisper-cli",
                 "#!/bin/sh\necho hello world\nexit 0\n");
        expect(sys.dictationToggle()
                   && sys.dictationState() == "recording",
               "dictation user stop: recording");
        spin(300); // fake recorder writes its wav first
        expect(sys.dictationToggle(), "dictation user stop: stops");
        settleDictation();
        expect(sys.dictationStatus().contains("hello world"),
               "dictation user stop: transcript delivered");
        // Recording cap + transcription watchdog (security
        // batch596): shell dictation/voice recording had no
        // duration cap (Translate caps at 60 s) -- a forgotten
        // mic stayed live and pw-record grew the tmpfs wav
        // without bound, and a hung whisper-cli wedged
        // Transcribing forever. The cap auto-stops like a user
        // stop (transcript still delivered); the watchdog
        // kills only the recogniser, honest timed-out status,
        // wav removed. Timers are found by objectName and
        // shortened here; production intervals are asserted.
        auto dictTimer = [&](const char* name) -> QTimer* {
            for (QTimer* t : sys.findChildren<QTimer*>())
                if (t->objectName() == QLatin1String(name))
                    return t;
            return nullptr;
        };
        fakeTool("pw-record",
                 "#!/bin/sh\nprintf wav > \"$5\"\nexec sleep 5\n");
        fakeTool("whisper-cli",
                 "#!/bin/sh\necho capped words\nexit 0\n");
        expect(sys.dictationToggle()
                   && sys.dictationState() == "recording",
               "dictation cap: recording");
        QTimer* cap = dictTimer("glassDictationCap");
        expect(cap && cap->isActive() && cap->interval() == 60000,
               "dictation cap: 60s timer armed");
        spin(300); // fake recorder writes its wav first
        if (cap) cap->start(200);
        settleDictation();
        expect(sys.dictationState() != "recording"
                   && sys.dictationStatus().contains("capped words"),
               "dictation cap: auto-stop delivers transcript");
        fakeTool("pw-record",
                 "#!/bin/sh\nprintf wav > \"$5\"\nexit 0\n");
        fakeTool("whisper-cli", "#!/bin/sh\nexec sleep 5\n");
        expect(sys.dictationToggle(),
               "dictation watchdog: record starts");
        for (int i = 0; i < 300
                 && sys.dictationState() != "transcribing"; ++i) {
            QCoreApplication::processEvents();
            QThread::msleep(10);
        }
        expect(sys.dictationState() == "transcribing",
               "dictation watchdog: transcribing");
        QTimer* watch =
            dictTimer("glassDictationTranscribeTimeout");
        expect(watch && watch->isActive()
                   && watch->interval() == 300000,
               "dictation watchdog: 5min timer armed");
        const QDir speechDir(QFileInfo(staleWav).absolutePath());
        const auto recordings = speechDir.entryList(
            {QStringLiteral("glass-dictation-??????.wav")}, QDir::Files);
        expect(recordings.size() == 1, "one private recording in test temp dir");
        if (watch) watch->start(200);
        settleDictation();
        expect(sys.dictationState() == "unavailable"
                   && sys.dictationStatus().contains("timed out")
                   && recordings.size() == 1
                   && !speechDir.exists(recordings.front())
                   && QFile::exists(staleWav),
               "dictation watchdog removes only its private recording");
        // Trusted dictation tools (security batch57): pw-record
        // captures the mic, whisper-cli receives the speech and
        // wtype injects keystrokes, so none may be PATH-resolved
        // (~/.local/bin shadow) or inherit loader/shell hooks.
        // Temp fakes run only under GLASS_SHELL_TEST_HARNESS=1
        // (already set above), with a scrubbed env.
        expect(GlassTrusted::isTrustedTool(
                   QStringLiteral("pw-record"))
               && GlassTrusted::isTrustedTool(
                      QStringLiteral("whisper-cli"))
               && GlassTrusted::isTrustedTool(
                      QStringLiteral("wtype")),
               "dictation tools are trusted-only");
        const QString envPw = conf + "/dict-env-pw.log";
        const QString envWh = conf + "/dict-env-whisper.log";
        const QString envWt = conf + "/dict-env-wtype.log";
        qputenv("LD_PRELOAD", "/nonexistent/evil.so");
        qputenv("BASH_ENV", "/nonexistent/evil.sh");
        fakeTool("pw-record",
                 ("#!/bin/sh\nenv > " + envPw
                  + "\nprintf wav > \"$5\"\nexit 0\n").toUtf8());
        fakeTool("whisper-cli",
                 ("#!/bin/sh\nenv > " + envWh
                  + "\necho hello env\nexit 0\n").toUtf8());
        fakeTool("wtype",
                 ("#!/bin/sh\nenv > " + envWt
                  + "\nexit 0\n").toUtf8());
        expect(sys.dictationToggle(),
               "dictation trusted env: record starts");
        settleDictation();
        expect(sys.dictationStatus().contains("hello env"),
               "dictation trusted env: transcript delivered");
        for (const QString& envLog : {envPw, envWh, envWt}) {
            QFile ef(envLog);
            const QString body = ef.open(QIODevice::ReadOnly)
                ? QString::fromUtf8(ef.readAll()) : QString();
            expect(!body.contains("LD_PRELOAD=")
                   && !body.contains("BASH_ENV=")
                   && body.contains(
                       "PATH=/usr/local/sbin:/usr/local/bin:"
                       "/usr/sbin:/usr/bin:/sbin:/bin"),
                   "dictation tool env scrubbed, trusted PATH");
        }
        qunsetenv("LD_PRELOAD");
        qunsetenv("BASH_ENV");
        // Without the harness opt-in the PATH shadows in fakeBin
        // must never run: absent from trusted dirs is the honest
        // "Dictation needs ..." refusal. (Skipped only where a
        // real trusted pw-record/whisper-cli is installed.)
        const QString shadowLog = conf + "/dict-shadow.log";
        QFile::remove(shadowLog);
        fakeTool("pw-record",
                 ("#!/bin/sh\necho pw >> " + shadowLog
                  + "\nprintf wav > \"$5\"\nexit 0\n").toUtf8());
        fakeTool("whisper-cli",
                 ("#!/bin/sh\necho whisper >> " + shadowLog
                  + "\necho shadow words\nexit 0\n").toUtf8());
        fakeTool("wtype",
                 ("#!/bin/sh\necho wtype >> " + shadowLog
                  + "\nexit 0\n").toUtf8());
        qunsetenv("GLASS_SHELL_TEST_HARNESS");
        if (GlassTrusted::trustedExe(QStringLiteral("pw-record"))
                .isEmpty()
            && GlassTrusted::trustedExe(
                   QStringLiteral("whisper-cli")).isEmpty()) {
            expect(!sys.dictationToggle()
                   && sys.dictationState() == "unavailable"
                   && sys.dictationStatus().contains(
                          "Dictation needs")
                   && sys.dictationStatus().contains("pw-record"),
                   "dictation PATH shadow refused, needs named");
            settleDictation();
            expect(!QFile::exists(shadowLog),
                   "dictation PATH shadow never ran");
        }
        qputenv("GLASS_SHELL_TEST_HARNESS", "1");
        QFile::remove(fakeBin + "/pw-record");
        QFile::remove(fakeBin + "/whisper-cli");
        QFile::remove(fakeBin + "/wtype");
        QFile::remove(staleWav);
        qunsetenv("GLASS_DICTATION_MODEL");
        sharedSet("customize/keyboard-dictation", false);
    }

    // Voice control: parser, off gate, unknown command, and a
    // real mute through a stub wpctl on PATH.
    expect(sys.voiceCommandFor("Lock the screen.") == "lock",
           "voice parser: lock");
    // Idle autolock decision: due at timeout+grace, never when
    // the row is Never, negative grace counts as zero.
    expect(!SystemController::idleAutolockDue(4 * 60000, 5, 0),
           "autolock: not due before timeout");
    expect(SystemController::idleAutolockDue(5 * 60000, 5, 0),
           "autolock: due at timeout");
    expect(!SystemController::idleAutolockDue(5 * 60000, 5, 300),
           "autolock: grace delays due");
    expect(SystemController::idleAutolockDue(10 * 60000, 5, 300),
           "autolock: due at timeout+grace");
    expect(!SystemController::idleAutolockDue(999 * 60000, -1, 0),
           "autolock: Never is never due");
    expect(SystemController::idleAutolockDue(60000, 1, -30),
           "autolock: negative grace is zero");
    // Trusted-tool shadow (batch40): a fake passwd early in
    // PATH claiming NP must not make the account passwordless
    // without the harness opt-in; with it, the temp fake wins.
    writeFile(fakeBin + "/passwd",
              "#!/bin/sh\necho \"$2 NP 01/01/1970 0 99999 7 -1\"\n");
    QFile::setPermissions(fakeBin + "/passwd",
                          QFileDevice::ReadOwner
                              | QFileDevice::WriteOwner
                              | QFileDevice::ExeOwner);
    qunsetenv("GLASS_SHELL_TEST_HARNESS");
    expect(GlassTrusted::trustedExe(QStringLiteral("passwd"))
               != fakeBin + "/passwd",
           "trusted: PATH passwd shadow refused without harness");
    expect(!sys.passwordlessAccount(),
           "trusted: fake NP passwd does not unlock empty Enter");
    qputenv("GLASS_SHELL_TEST_HARNESS", "1");
    expect(sys.passwordlessAccount(),
           "trusted: harness temp passwd fake honoured");
    // Session actions (batch25 P1-A remainder): systemctl
    // exit status checked, failure surfaced, never silent.
    // Fake systemctl on PATH (fakeBin is already first):
    // reboot is inhibited (exit 1), suspend succeeds.
    // Logout itself is logoutSession's logind D-Bus path
    // (421f25e/c5a3f80), not harness-testable here.
    writeFile(fakeBin + "/systemctl",
              "#!/bin/sh\n"
              "if [ \"$1\" = reboot ]; then\n"
              "  echo \"Operation inhibited\" >&2; exit 1\n"
              "fi\nexit 0\n");
    QFile::setPermissions(fakeBin + "/systemctl",
                          QFileDevice::ReadOwner
                          | QFileDevice::WriteOwner
                          | QFileDevice::ExeOwner);
    expect(!sys.sessionAction("explode"),
           "session action: unknown refused");
    expect(sys.sessionAction("restart")
               && sys.sessionActionPending()
               && sys.sessionActionName() == "restart"
               && sys.sessionActionMessage().contains("Restarting"),
           "restart: pending line up before systemctl answers");
    expect(!sys.sessionAction("shutdown"),
           "session action: second while pending refused");
    spin(600);
    expect(!sys.sessionActionPending()
               && sys.sessionActionMessage().contains(
                      "Couldn't restart")
               && sys.sessionActionMessage().contains(
                      "still signed in")
               && sys.sessionActionMessage().contains("exit 1")
               && sys.sessionActionMessage().contains(
                      "Operation inhibited"),
           "restart failure: surfaced with exit + stderr");
    sys.clearSessionActionMessage();
    expect(sys.sessionActionMessage().isEmpty(),
           "session message clears on unlock");
    expect(sys.sessionAction("sleep"), "sleep: starts");
    spin(600);
    expect(!sys.sessionActionPending()
               && sys.sessionActionMessage().isEmpty(),
           "sleep success (wake): no stale line");
    // Automatic-login resolution: sddm.conf, then drop-ins in
    // name order, later wins.
    const QString sddmRoot = conf + "/sddm-fixture";
    writeFile(sddmRoot + "/sddm.conf",
              "[Autologin]\nUser=base\n");
    writeFile(sddmRoot + "/sddm.conf.d/10-glass.conf",
              "[Autologin]\nUser=glass\n");
    writeFile(sddmRoot + "/sddm.conf.d/99-vision-autologin.conf",
              "[Autologin]\nUser=pratik\n");
    qputenv("GLASS_SHELL_SDDM_ROOT", sddmRoot.toUtf8());
    expect(sys.autoLoginUser() == "pratik",
           "autologin: later drop-in wins");
    qputenv("GLASS_SHELL_SDDM_ROOT",
            (conf + "/sddm-empty").toUtf8());
    expect(sys.autoLoginUser().isEmpty(),
           "autologin: absent config is off");
    expect(sys.voiceCommandFor("please mute") == "mute",
           "voice parser: please + mute");
    expect(sys.voiceCommandFor("open settings")
               == "open:glass-settings",
           "voice parser: open named app");
    expect(sys.voiceCommandFor("open the pod bay doors")
               .isEmpty(),
           "voice parser: unknown app refused");
    expect(sys.voiceCommandFor("what is the weather").isEmpty(),
           "voice parser: non-command refused");
    sharedSet("a11y/accessibility-voice-control", false);
    expect(!sys.voiceControlToggle()
               && sys.dictationState() == "unavailable",
           "voice control off: unavailable, not listening");
    expect(!sys.runVoiceCommand("mute"),
           "voice command off gate refuses");
    writeFile(fakeBin + "/wpctl",
              "#!/bin/sh\necho \"$@\" >> \"$GLASS_TEST_WPCTL_LOG\"\n");
    QFile::setPermissions(fakeBin + "/wpctl",
                          QFileDevice::ReadOwner
                              | QFileDevice::WriteOwner
                              | QFileDevice::ExeOwner);
    const QString wpctlLog = conf + "/wpctl.log";
    qputenv("GLASS_TEST_WPCTL_LOG", wpctlLog.toUtf8());
    sharedSet("a11y/accessibility-voice-control", true);
    expect(!sys.runVoiceCommand("sing me a song")
               && sys.dictationStatus().contains(
                      "didn't understand"),
           "voice unknown command runs nothing, says so");
    expect(sys.runVoiceCommand("mute"),
           "voice mute runs");
    expect(waitFor([&] {
        QFile wlog(wpctlLog);
        return wlog.open(QIODevice::ReadOnly)
            && wlog.readAll().contains("set-mute @DEFAULT_AUDIO_SINK@ 1");
    }), "wpctl received the mute");
    sharedSet("a11y/accessibility-voice-control", false);

    // fn / Control keys: decision table with explicit times.
    int emojiHits = 0, a11yHits = 0;
    QObject::connect(&sys, &SystemController::emojiRequested,
                     [&] { ++emojiHits; });
    QObject::connect(&sys,
                     &SystemController::accessibilityRequested,
                     [&] { ++a11yHits; });
    sharedSet("customize/keyboard-shortcut", "Off");
    sharedSet("customize/keyboard-press-fn-key-to",
              "Do Nothing");
    sharedSet("a11y/a11y-keyboard-press-the-fn-key-to-show-"
              "accessibility-controls", false);
    expect(sys.noteModifierKey("fn", 100) == "none"
               && emojiHits == 0,
           "fn Do Nothing stays inert");
    sharedSet("customize/keyboard-press-fn-key-to",
              "Show Emoji & Symbols");
    expect(sys.noteModifierKey("fn", 200) == "emoji"
               && emojiHits == 1,
           "fn shows emoji");
    sharedSet("a11y/a11y-keyboard-press-the-fn-key-to-show-"
              "accessibility-controls", true);
    expect(sys.noteModifierKey("fn", 300) == "accessibility"
               && a11yHits == 1 && emojiHits == 1,
           "fn accessibility row takes precedence");
    sharedSet("a11y/a11y-keyboard-press-the-fn-key-to-show-"
              "accessibility-controls", false);
    sharedSet("customize/keyboard-dictation", false);
    sharedSet("customize/keyboard-shortcut", "Press fn Twice");
    expect(sys.noteModifierKey("fn", 1000) == "pending-double",
           "first fn awaits a possible second");
    expect(sys.noteModifierKey("fn", 1250) == "dictation"
               && sys.dictationState() == "unavailable",
           "double fn starts dictation (off gate named)");
    expect(sys.noteModifierKey("fn", 5000) == "pending-double",
           "single fn pending again");
    spin(600);
    expect(emojiHits == 2,
           "single fn action runs after the double window");
    sharedSet("customize/keyboard-shortcut",
              "Press Control Twice");
    expect(sys.noteModifierKey("control", 9000) == "none",
           "first Control alone does nothing");
    expect(sys.noteModifierKey("control", 9200) == "dictation",
           "double Control starts dictation");
    expect(sys.noteModifierKey("control", 20000) == "none"
               && sys.noteModifierKey("control", 21000) == "none",
           "slow Control presses are not a double");
    sharedSet("customize/keyboard-shortcut", "Off");

    // Top-left hot corner removed once (Dec 19 2026 verdict):
    // a kwinrc carrying KWin's default TopLeft=Overview is
    // cleared to None, other corners untouched, and a corner
    // set deliberately afterwards is never re-cleared.
    const QString cornerRoot = conf + "/corner-fixture";
    qputenv("GLASS_SHELL_CONFIG_ROOT", cornerRoot.toUtf8());
    writeFile(cornerRoot + "/kwinrc",
              "[ElectricBorders]\nTopLeft=Overview\n"
              "TopRight=KRunner\n");
    sharedSet("customize/hot-corner-topleft-removed", false);
    sharedSet("customize/hot-corners-saved-TopLeft",
              QString("Overview"));
    expect(sys.applyHotCornerModifier(),
           "top-left hot corner removal runs");
    {
        QFile f(cornerRoot + "/kwinrc");
        const QString body = f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
        expect(body.contains("TopLeft=None")
                   && body.contains("TopRight=KRunner"),
               "TopLeft cleared, other corners untouched");
        QSettings st(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-ui"));
        expect(st.value("customize/hot-corners-saved-TopLeft")
                       .toString().isEmpty()
                   && st.value(
                          "customize/hot-corner-topleft-removed")
                          .toBool(),
               "parked TopLeft cleared, removal marked done");
    }
    writeFile(cornerRoot + "/kwinrc",
              "[ElectricBorders]\nTopLeft=Overview\n");
    expect(sys.applyHotCornerModifier(),
           "removal does not re-run");
    {
        QFile f(cornerRoot + "/kwinrc");
        const QString body = f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
        expect(body.contains("TopLeft=Overview"),
               "deliberately re-set TopLeft stands");
    }
    qunsetenv("GLASS_SHELL_CONFIG_ROOT");

    // Hot Corners > Require modifier key: park + restore.
    qputenv("GLASS_SHELL_CONFIG_ROOT", cornerRoot.toUtf8());
    writeFile(cornerRoot + "/kwinrc",
              "[ElectricBorders]\nTopLeft=Overview\n"
              "TopRight=KRunner\nBottomLeft=None\n"
              "BottomRight=LockScreen\n");
    sharedSet("customize/hot-corners-require-modifier-key",
              true);
    expect(sys.applyHotCornerModifier(),
           "hot corners park while modifier required");
    QFile cornerKwin(cornerRoot + "/kwinrc");
    const QString parked = cornerKwin.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(cornerKwin.readAll()) : QString();
    expect(parked.contains("TopLeft=None")
               && parked.contains("TopRight=None")
               && parked.contains("BottomRight=None"),
           "kwinrc borders parked to None");
    {
        QSettings s(QStringLiteral("GlassOS"),
                    QStringLiteral("glass-ui"));
        expect(s.value("customize/hot-corners-saved-TopLeft")
                       .toString() == "MissionControl"
                   && s.value("customize/hot-corners-saved-"
                              "BottomRight").toString()
                          == "LockScreen",
               "parked corner labels saved to shared store");
    }
    expect(sys.applyHotCornerModifier(),
           "hot corner park is idempotent");
    sharedSet("customize/hot-corners-require-modifier-key",
              false);
    expect(sys.applyHotCornerModifier(),
           "hot corners restore when modifier row off");
    QFile cornerKwin2(cornerRoot + "/kwinrc");
    const QString restored =
        cornerKwin2.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(cornerKwin2.readAll())
            : QString();
    // Mission Control restores as border None + edge-script
    // config, never as stock ElectricBorders=Overview; the
    // other corners restore verbatim.
    expect(restored.contains("TopLeft=None")
               && !restored.contains("TopLeft=Overview")
               && restored.contains("TopLeft=MissionControl")
               && restored.contains("TopRight=KRunner")
               && restored.contains("BottomRight=LockScreen"),
           "kwinrc borders restored, Mission Control via script");
    // Mission Control migration: a user kwinrc still carrying
    // stock Overview (plugin + corners + touch edge) is
    // rewritten once; a deliberate later choice stands.
    writeFile(cornerRoot + "/kwinrc",
              "[Plugins]\noverviewEnabled=true\n"
              "[ElectricBorders]\nTopLeft=Overview\n"
              "TopRight=KRunner\n"
              "[TouchEdges]\nTop=Overview\n");
    sharedSet("customize/mission-control-migrated", false);
    expect(sys.applyMissionControlDefaults(),
           "mission control migration runs");
    {
        QFile f(cornerRoot + "/kwinrc");
        const QString body = f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
        expect(body.contains("overviewEnabled=false")
                   && body.contains(
                          "glass-mission-controlEnabled=true")
                   && body.contains(
                          "glass-mission-control-edgesEnabled=true")
                   && body.contains("TopLeft=None")
                   && body.contains("TopLeft=MissionControl")
                   && body.contains("TopRight=KRunner")
                   && body.contains("Top=None")
                   && !body.contains("=Overview"),
               "stock Overview migrated to Mission Control");
    }
    expect(sys.applyMissionControlDefaults(),
           "mission control migration is one-time");
    expect(!sys.tileFocusedWindow("diagonal"),
           "tile: unknown zone refused honestly");
    qunsetenv("GLASS_SHELL_CONFIG_ROOT");

    // AutoFill contact: contactResults carries the e-mail the
    // shell field ghost-completes.
    const auto ada = sys.contactResults("ada", 3);
    expect(ada.size() == 1
               && ada[0].toMap().value("email").toString()
                      == "ada@example.com",
           "contact results carry email for AutoFill");

    // Surface keyboard policy (surfaces.h): menu bar / Dock hold
    // keys only while a menu is open, wallpaper/banners never,
    // lock exclusively, panels on demand.
    {
        using ShellSurfaces::KeyboardMode;
        using ShellSurfaces::keyboardModeFor;
        expect(keyboardModeFor(u"menubar", false) == KeyboardMode::None,
               "menubar idle takes no keys");
        expect(keyboardModeFor(u"menubar", true)
                   == KeyboardMode::OnDemand,
               "menubar menu open takes keys on demand");
        expect(keyboardModeFor(u"dock", false) == KeyboardMode::None,
               "dock idle takes no keys");
        expect(keyboardModeFor(u"dock", true) == KeyboardMode::OnDemand,
               "dock context menu open takes keys on demand");
        expect(keyboardModeFor(u"stage", false) == KeyboardMode::None,
               "stage idle takes no keys");
        expect(keyboardModeFor(u"stage", true)
                   == KeyboardMode::OnDemand,
               "stage menu/ring open takes keys on demand");
        expect(keyboardModeFor(u"wallpaper", true) == KeyboardMode::None
                   && keyboardModeFor(u"banners", true)
                          == KeyboardMode::None,
               "wallpaper/banners never take keys");
        expect(keyboardModeFor(u"lock", false)
                   == KeyboardMode::Exclusive,
               "lock takes keys exclusively");
        for (const char16_t* panel :
             {u"search", u"launcher", u"notifications", u"widgets",
              u"controlcentre", u"accessibility"}) {
            expect(keyboardModeFor(panel, false)
                       == KeyboardMode::OnDemand,
                   "panel closed takes keys on demand");
            // Gen741 Esc/dismiss FAIL: OnDemand panel never
            // activated, Esc + outside-click dead.
            expect(keyboardModeFor(panel, true)
                       == KeyboardMode::Exclusive,
                   "panel open takes keys exclusively");
        }
    }

    // Fail-closed lock (lockstate.h): marker round-trip, stale
    // session ignored, restart-into-lock decision, guard cover
    // decision, multi-output coverage incl. hotplug while locked.
    {
        using namespace GlassLock;
        QTemporaryDir runtime;
        qputenv("XDG_RUNTIME_DIR", runtime.path().toUtf8());
        qputenv("XDG_SESSION_ID", "sess-1");
        expect(!readMarker().present, "no marker before lock");
        expect(writeMarker(false, 4242, QStringLiteral("sess-1")),
               "lock marker writes");
        Marker m = readMarker();
        expect(m.present && !m.ready && m.pid == 4242,
               "marker round-trips locked state + pid");
        expect(markerApplies(m, QStringLiteral("sess-1")),
               "marker applies to its session");
        expect(!markerApplies(m, QStringLiteral("sess-2")),
               "stale marker from another session ignored");
        expect(startLocked(true, false) && startLocked(false, true)
                   && !startLocked(false, false),
               "restart locks on marker or LockedHint only");
        // Cover: locked + shell dead / not ready / stale pid.
        expect(coverNeeded(m, QStringLiteral("sess-1"), 4242, false),
               "guard covers when shell died locked");
        expect(coverNeeded(m, QStringLiteral("sess-1"), 4242, true),
               "guard covers until lock surfaces ready");
        expect(writeMarker(true, 4242, QStringLiteral("sess-1")),
               "ready marker writes");
        m = readMarker();
        expect(!coverNeeded(m, QStringLiteral("sess-1"), 4242, true),
               "guard unmaps once current shell is ready");
        expect(coverNeeded(m, QStringLiteral("sess-1"), 9999, true),
               "stale ready from previous shell pid still covers");
        expect(coverNeeded(m, QStringLiteral("sess-1"), 4242, false),
               "ready marker does not cover a dead shell");
        expect(clearMarker() && !readMarker().present,
               "PAM unlock clears marker");
        expect(!coverNeeded(readMarker(), QStringLiteral("sess-1"),
                            4242, false),
               "no cover when unlocked");
        // Crash-loop marker (security batch31 P2): ONLY the
        // supervisor's exact template is accepted and the
        // cover text is rebuilt canonically -- arbitrary
        // same-uid marker bytes (phishing text, or a symlink
        // to a private file) must never reach the cover.
        const QString crashMsg = QStringLiteral(
            "Vision shell keeps crashing (8 times, last: "
            "rc=1). Restarting is paused for 5 minutes so "
            "the screen stops flashing; it will retry on "
            "its own. If this keeps happening, restart "
            "the computer.");
        expect(parseCrashLoop(crashMsg.toUtf8() + "\n")
                   == crashMsg,
               "crash-loop supervisor message parses");
        const QString crashLocked = QStringLiteral(
            "Vision shell keeps crashing (12 times, last: "
            "hang (watchdog kill)). Restarting is paused "
            "for 5 minutes so the screen stops flashing; "
            "it will retry on its own. Your session stays "
            "locked meanwhile. If this keeps happening, "
            "restart the computer.");
        expect(parseCrashLoop(crashLocked.toUtf8())
                   == crashLocked,
               "crash-loop locked message parses");
        expect(parseCrashLoop("").isEmpty()
                   && parseCrashLoop(" \n").isEmpty(),
               "empty crash-loop marker is no message");
        expect(parseCrashLoop(
                   "Enter your password at evil.example")
                   .isEmpty()
               && parseCrashLoop(QByteArray(900, 'x'))
                      .isEmpty()
               && parseCrashLoop(
                      "-----BEGIN PRIVATE KEY-----")
                      .isEmpty(),
               "arbitrary crash-loop bytes never displayed");
        QString spoof = crashMsg;
        spoof.replace(QStringLiteral("(8 times"),
                      QStringLiteral("(3 times"));
        expect(parseCrashLoop(spoof.toUtf8()).isEmpty(),
               "crash-loop count below breaker rejected");
        QString shortPause = crashMsg;
        shortPause.replace(QStringLiteral("5 minutes"),
                           QStringLiteral("2 seconds"));
        expect(parseCrashLoop(shortPause.toUtf8())
                   == shortPause,
               "crash-loop breaker-secs wording parses");
        expect(parseCrashLoop(
                   (crashMsg + QStringLiteral(" Call 123."))
                       .toUtf8())
                   .isEmpty(),
               "crash-loop trailing text rejected");
        // Coverage: every output, hotplug while locked included.
        expect(uncoveredOutputs({"eDP-1", "HDMI-1"}, {"eDP-1"}, true)
                   == QStringList{"HDMI-1"},
               "second output uncovered by primary-only lock");
        expect(uncoveredOutputs({"eDP-1", "HDMI-1", "DP-1"},
                                {"eDP-1", "HDMI-1"}, true)
                   == QStringList{"DP-1"},
               "output hotplugged while locked needs a surface");
        expect(uncoveredOutputs({"eDP-1", "HDMI-1"}, {}, false)
                   .isEmpty(),
               "unlocked needs no lock surfaces");
        // Lock-ready proof (P2-2): every current output must
        // have presented; one frame / one output is not proof
        // for the rest, and no outputs is not proof either.
        expect(lockReadyProven({"eDP-1"}, {"eDP-1"}),
               "lock ready: single output presented");
        expect(!lockReadyProven({"eDP-1", "HDMI-1"}, {"eDP-1"}),
               "lock ready: second output unpresented blocks");
        expect(lockReadyProven({"eDP-1", "HDMI-1"},
                                {"HDMI-1", "eDP-1"}),
               "lock ready: all outputs presented, any order");
        expect(!lockReadyProven({}, {}),
               "lock ready: no outputs is not proof");
        expect(!lockReadyProven({"eDP-1"}, {"HDMI-1"}),
               "lock ready: stale output proof counts nothing");
        expect(!lockReadyProven({"eDP-1", "DP-1"},
                                 {"eDP-1", "HDMI-1"}),
               "lock ready: hotplugged output must present");
        // Guard-side output check (security batch30 P2): ready
        // is proven only for the marker's outputs; a hotplug
        // the hung shell never downgraded for stays covered,
        // a removed output does not wedge the rest.
        expect(writeMarker(true, 4242,
                           QStringLiteral("sess-1"),
                           {"eDP-1"}),
               "ready marker with proven outputs writes");
        m = readMarker();
        expect(m.outputs == QStringList{"eDP-1"},
               "marker round-trips proven outputs");
        expect(!coverNeeded(m, QStringLiteral("sess-1"), 4242,
                            true, {"eDP-1"}),
               "guard unmaps when current outputs all proven");
        expect(coverNeeded(m, QStringLiteral("sess-1"), 4242,
                           true, {"eDP-1", "HDMI-1"}),
               "hotplug while shell hung stays covered");
        expect(!coverNeeded(m, QStringLiteral("sess-1"), 4242,
                            true, {}),
               "removed outputs do not wedge ready");
        expect(writeMarker(true, 4242,
                           QStringLiteral("sess-1")),
               "legacy ready marker writes");
        expect(coverNeeded(readMarker(),
                           QStringLiteral("sess-1"), 4242, true,
                           {"eDP-1"}),
               "legacy ready without outputs fails closed");
        // Batch32 P2: empty/duplicate output names cannot
        // carry per-output proof -- one presented name must
        // not vouch for a second physical output.
        expect(!lockReadyProven({"DP-1", "DP-1"}, {"DP-1"}),
               "lock ready: duplicate output name is not proof");
        expect(!lockReadyProven({""}, {""}),
               "lock ready: empty output name is not proof");
        expect(writeMarker(true, 4242,
                           QStringLiteral("sess-1"), {"DP-1"}),
               "ready marker DP-1 writes (batch32)");
        expect(coverNeeded(readMarker(),
                           QStringLiteral("sess-1"), 4242, true,
                           {"DP-1", "DP-1"}),
               "guard covers duplicate-named second output");
        expect(coverNeeded(readMarker(),
                           QStringLiteral("sess-1"), 4242, true,
                           {""}),
               "guard covers empty-named output");
        expect(clearMarker(), "marker cleared after guard cases");
        // Backend batch34 marker re-assertion: unlocked shell
        // clears only its own session/pid claim (spoof
        // self-heals), never another session's; locked shell
        // rewrites a missing/foreign marker, keeps its own.
        {
            Marker spoof; spoof.present = true;
            spoof.pid = 9999; spoof.session = "sess-1";
            expect(staleUnlockedMarker(spoof, "sess-1", 4242),
                   "reassert: own-session spoof cleared unlocked");
            expect(!staleUnlockedMarker(spoof, "sess-2", 4242),
                   "reassert: other session marker untouched");
            Marker ownPid = spoof; ownPid.pid = 4242;
            ownPid.session = "sess-9";
            expect(staleUnlockedMarker(ownPid, "sess-1", 4242),
                   "reassert: own-pid claim cleared unlocked");
            expect(!staleUnlockedMarker(Marker(), "sess-1", 4242),
                   "reassert: absent marker nothing to clear");
            expect(lockMarkerNeedsRewrite(Marker(), "sess-1", 4242),
                   "reassert: deleted marker rewritten locked");
            expect(lockMarkerNeedsRewrite(spoof, "sess-1", 4242),
                   "reassert: foreign-pid marker rewritten locked");
            Marker mine; mine.present = true; mine.ready = true;
            mine.pid = 4242; mine.session = "sess-1";
            expect(!lockMarkerNeedsRewrite(mine, "sess-1", 4242),
                   "reassert: own ready marker kept locked");
            Marker wrongSess = mine; wrongSess.session = "sess-2";
            expect(lockMarkerNeedsRewrite(wrongSess, "sess-1", 4242),
                   "reassert: wrong-session marker rewritten locked");
            // Security batch35: empty-session spoof applies to
            // every session (guard covers) but batch34 never
            // cleared it unlocked; locked it must normalise.
            Marker noSess = spoof; noSess.session = "";
            expect(staleUnlockedMarker(noSess, "sess-1", 4242),
                   "reassert: empty-session spoof cleared unlocked");
            expect(!staleUnlockedMarker(noSess, "", 4242),
                   "reassert: unknown own session fails closed");
            Marker mineNoSess = mine; mineNoSess.session = "";
            expect(lockMarkerNeedsRewrite(mineNoSess, "sess-1", 4242),
                   "reassert: empty-session marker normalised locked");
        }
        // Logout session-id resolution (Dec 20 2026 bug):
        // "self"/"auto" are not terminate-session ids and
        // must never reach logind TerminateSession.
        expect(pickLogoutSessionId("3", "4") == "3",
               "logout id: XDG_SESSION_ID wins");
        expect(pickLogoutSessionId("", "4") == "4",
               "logout id: dbus fallback when env scrubbed");
        expect(pickLogoutSessionId("self", "4") == "4",
               "logout id: self rejected, dbus used");
        expect(pickLogoutSessionId("auto", "").isEmpty(),
               "logout id: auto rejected, none guessed");
        expect(pickLogoutSessionId(" self ", " auto ").isEmpty(),
               "logout id: padded aliases rejected");
        expect(pickLogoutSessionId("", "").isEmpty(),
               "logout id: empty means fallback, not guess");
        // Passwordless (live) account may submit empty to
        // PAM; passworded/locked accounts may not.
        expect(passwdStatusPasswordless("glass NP 01/01/1970 0 99999 7 -1"),
               "passwd -S NP is passwordless");
        expect(!passwdStatusPasswordless("pratik P 12/20/2026 0 99999 7 -1"),
               "passwd -S P is not passwordless");
        expect(!passwdStatusPasswordless("root L never 0 99999 7 -1"),
               "passwd -S L is not passwordless");
        expect(!passwdStatusPasswordless(""),
               "passwd -S empty is not passwordless");
        qunsetenv("XDG_SESSION_ID");
    }

    // ShellPrefs watcher gate: rect/marker writes in the shared
    // config directory must NOT emit sharedPrefsChanged (that
    // used to re-run applyShared + every refreshPrefs on each
    // overlay open/close); a real glass-ui.conf write must.
    {
        ShellPrefs prefs;
        int emits = 0;
        QObject::connect(&prefs, &ShellPrefs::sharedPrefsChanged,
                         [&emits] { ++emits; });
        prefs.publishGlassRects(QStringLiteral("controlcentre"),
            QVariantList{QVariantList{0, 0, 356, 400, 26}});
        spin(600);
        expect(emits == 0,
               "rect publish does not emit sharedPrefsChanged");
        sharedSet(QStringLiteral("customize/test-gate"), 1);
        spin(600);
        expect(emits >= 1,
               "real shared-store write emits sharedPrefsChanged");
        const int afterReal = emits;
        prefs.publishGlassRects(QStringLiteral("controlcentre"),
                                QVariantList{});
        spin(600);
        expect(emits == afterReal,
               "rect clear does not emit sharedPrefsChanged");
        expect(prefs.sharedGet(QStringLiteral("customize/test-gate"),
                               QVariant()).toInt() == 1,
               "sharedGet sees external write through cache");
        prefs.setString(QStringLiteral("test/local"),
                        QStringLiteral("one"));
        expect(prefs.getString(QStringLiteral("test/local"),
                               QString()) == QStringLiteral("one"),
               "getString round-trips through cache");
        QSettings local;
        local.setValue(QStringLiteral("test/local"),
                       QStringLiteral("two"));
        local.sync();
        expect(prefs.getString(QStringLiteral("test/local"),
                               QString()) == QStringLiteral("two"),
               "getString re-syncs on external write");
        // syncGlassEffect cache: same args + untouched kwinrc is
        // a no-op, but an external kwinrc edit must be repaired.
        const QString root = conf + QStringLiteral("/glass-test");
        QDir().mkpath(root);
        qputenv("GLASS_SHELL_CONFIG_ROOT", root.toUtf8());
        prefs.syncGlassEffect(0.2, false, false, true);
        prefs.syncGlassEffect(0.2, false, false, true);
        QFile kwin(root + QStringLiteral("/kwinrc"));
        QString body = kwin.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(kwin.readAll()) : QString();
        kwin.close();
        expect(body.contains(QStringLiteral("DarkTint=false")),
               "syncGlassEffect writes DarkTint=false");
        expect(body.contains(
                   QStringLiteral("DarkAppearance=true")),
               "syncGlassEffect writes DarkAppearance");
        writeFile(root + QStringLiteral("/kwinrc"),
                  "[Effect-glass]\nTintScale=1.000\n"
                  "ReduceTransparency=false\n"
                  "IncreaseContrast=false\nDarkTint=true\n");
        spin(50);
        prefs.syncGlassEffect(0.2, false, false, true);
        body = kwin.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(kwin.readAll()) : QString();
        kwin.close();
        expect(body.contains(QStringLiteral("DarkTint=false")),
               "syncGlassEffect repairs external kwinrc edit");
        // [Effect-glass] missing several keys AND followed by
        // another section: every missing key must be inserted
        // (the old code kept only the last one).
        writeFile(root + QStringLiteral("/kwinrc"),
                  "[Effect-glass]\nTintScale=1.000\n"
                  "[Plugins]\nglassEnabled=true\n");
        spin(50);
        prefs.syncGlassEffect(0.2, false, false, true);
        body = kwin.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(kwin.readAll()) : QString();
        kwin.close();
        expect(body.contains(QStringLiteral("ReduceTransparency=false"))
               && body.contains(QStringLiteral("IncreaseContrast=false"))
               && body.contains(QStringLiteral("DarkTint=false"))
               && body.contains(QStringLiteral("DarkAppearance=true"))
               && body.contains(QStringLiteral("glassEnabled=true")),
               "syncGlassEffect inserts all missing keys mid-file");
        // NaN alpha must not poison kwinrc with TintScale=nan.
        prefs.syncGlassEffect(qQNaN(), false, false, true);
        body = kwin.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(kwin.readAll()) : QString();
        kwin.close();
        expect(!body.contains(QStringLiteral("nan")),
               "syncGlassEffect NaN alpha writes no nan");
        // Compat chrome migration: Aurorae VisionGlass user
        // config moves to the native plugin; custom stays.
        writeFile(root + QStringLiteral("/kwinrc"),
                  "[org.kde.kdecoration2]\n"
                  "library=org.kde.kwin.aurorae.v2\n"
                  "theme=__aurorae__svg__VisionGlass\n"
                  "ButtonsOnLeft=XIA\nButtonsOnRight=\n");
        spin(50);
        prefs.syncGlassEffect(0.2, false, false, true);
        body = kwin.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(kwin.readAll()) : QString();
        kwin.close();
        expect(body.contains(QStringLiteral(
                   "library=org.glassos.visionglass")),
               "syncGlassEffect migrates Aurorae to native decoration");
        writeFile(root + QStringLiteral("/kwinrc"),
                  "[org.kde.kdecoration2]\n"
                  "library=org.kde.breeze\ntheme=Breeze\n");
        spin(50);
        prefs.syncGlassEffect(0.2, false, false, true);
        body = kwin.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(kwin.readAll()) : QString();
        kwin.close();
        expect(body.contains(QStringLiteral("library=org.kde.breeze")),
               "syncGlassEffect never stomps a custom decoration");
        qunsetenv("GLASS_SHELL_CONFIG_ROOT");
        // Centre identity marker: search/launcher claim and
        // release, and one surface's close cannot erase the
        // other's claim (cached-marker path).
        const QString centreMarker =
            conf + QStringLiteral("/GlassOS/glass-active-centre.txt");
        auto readMarker = [&centreMarker] {
            QFile mf(centreMarker);
            return mf.open(QIODevice::ReadOnly)
                ? QString::fromUtf8(mf.readAll()).trimmed()
                : QStringLiteral("<missing>");
        };
        prefs.publishGlassRects(QStringLiteral("search"),
            QVariantList{QVariantList{0, 0, 656, 400, 24}});
        expect(readMarker() == QStringLiteral("search"),
               "search claims centre marker");
        prefs.publishGlassRects(QStringLiteral("launcher"),
            QVariantList{QVariantList{0, 0, 896, 648, 24}});
        expect(readMarker() == QStringLiteral("launcher"),
               "launcher claims centre marker");
        prefs.publishGlassRects(QStringLiteral("search"),
                                QVariantList{});
        expect(readMarker() == QStringLiteral("launcher"),
               "search close keeps launcher centre marker");
        prefs.publishGlassRects(QStringLiteral("launcher"),
                                QVariantList{});
        expect(readMarker().isEmpty(),
               "launcher close releases centre marker");
        expect(QFile::exists(conf + QStringLiteral(
                   "/GlassOS/glass-rects-launcher.json")),
               "launcher rect file published");
        // Exit-animation publishes (claimIdentity=false) track
        // the fading surface without stealing the marker back
        // from the overlay that replaced it.
        const QString overlayMarker =
            conf + QStringLiteral("/GlassOS/glass-active-overlay.txt");
        auto readOverlay = [&overlayMarker] {
            QFile mf(overlayMarker);
            return mf.open(QIODevice::ReadOnly)
                ? QString::fromUtf8(mf.readAll()).trimmed()
                : QStringLiteral("<missing>");
        };
        prefs.publishGlassRects(QStringLiteral("widgets"),
            QVariantList{QVariantList{0, 0, 356, 400, 26}});
        prefs.publishGlassRects(QStringLiteral("controlcentre"),
            QVariantList{QVariantList{0, 0, 356, 400, 26}}, false);
        expect(readOverlay() == QStringLiteral("widgets"),
               "exit publish does not steal overlay marker");
        prefs.publishGlassRects(QStringLiteral("controlcentre"),
                                QVariantList{}, false);
        expect(readOverlay() == QStringLiteral("widgets"),
               "exit clear keeps replacement overlay marker");
        prefs.publishGlassRects(QStringLiteral("widgets"),
                                QVariantList{});
        expect(readOverlay().isEmpty(),
               "owner close releases overlay marker");
        // Wallpaper average colour: cached by stamp, re-reads on
        // file change.
        const QString pic = conf + QStringLiteral("/avg.png");
        QImage red(16, 16, QImage::Format_ARGB32);
        red.fill(QColor(220, 30, 30));
        red.save(pic);
        sharedSet(QStringLiteral("wallpaper/desktopId"),
                  QStringLiteral("custom"));
        sharedSet(QStringLiteral("wallpaper/desktopCustom"), pic);
        const QColor avg1 = prefs.wallpaperAverageColour(false);
        expect(avg1.red() > 200 && avg1.blue() < 80,
               "wallpaper average colour reads picture");
        spin(50);
        QImage blue(16, 16, QImage::Format_ARGB32);
        blue.fill(QColor(30, 30, 220));
        blue.save(pic);
        const QColor avg2 = prefs.wallpaperAverageColour(false);
        expect(avg2.blue() > 200 && avg2.red() < 80,
               "wallpaper average colour follows file change");
    }
    // Apps reload fingerprint: unchanged .desktop set = no
    // rescan; a newly installed app lands on next open.
    {
        AppsModel apps;
        waitApps(apps);
        expect(!apps.reloadIfChanged(),
               "reloadIfChanged skips unchanged app set");
        const QString dir = QStandardPaths::writableLocation(
            QStandardPaths::GenericDataLocation)
            + QStringLiteral("/applications");
        writeFile(dir + QStringLiteral("/glass-test-app.desktop"),
            "[Desktop Entry]\nType=Application\n"
            "Name=Glass Test App\nExec=glass-test-app\n"
            "Icon=glass-test-app\n");
        expect(apps.reloadIfChanged(),
               "reloadIfChanged rescans after install");
        waitApps(apps);
        bool found = false;
        for (const QVariant& e : apps.entries())
            if (e.toMap().value(QStringLiteral("name")).toString()
                == QStringLiteral("Glass Test App"))
                found = true;
        expect(found, "new app present after fingerprint rescan");
        expect(!apps.reloadIfChanged(),
               "reloadIfChanged stable after rescan");
    }

    // Desktop fallback (Pratik Dec 20): no focused window must
    // read Files with Finder grammar, never "Desktop".
    {
        FocusedApp fa;
        auto bar = [&fa] {
            QStringList titles{QStringLiteral("Vision"), fa.appName()};
            for (const QVariant& m : fa.menus())
                titles << m.toMap().value(QStringLiteral("title"))
                              .toString();
            return titles.join(QLatin1Char(' '));
        };
        const QString want = QStringLiteral(
            "Vision Files File Edit View Go Window Help");
        expect(bar() == want, "login desktop bar is Files + Go");
        fa.SetFocusedWindow(QStringLiteral("GitHub — Firefox"),
                            QStringLiteral("org.mozilla.firefox"),
                            QStringLiteral("firefox"), 0);
        expect(fa.appName() == QStringLiteral("Firefox"),
               "foreign window owns bar");
        fa.ClearFocusedWindow();
        expect(bar() == want, "last window closed bar is Files + Go");
        fa.SetFocusedWindow(QString(), QStringLiteral("glass-shell"),
                            QStringLiteral("glass-shell"), 0);
        expect(bar() == want, "shell surface focus bar is Files + Go");
        fa.SetFocusedWindow(QString(), QString(), QString(), 0);
        expect(bar() == want, "unknown empty window bar is Files + Go");
        fa.SetFocusedApp(QStringLiteral("org.glassos.desktop"),
                         QStringLiteral("Desktop"), QString(),
                         QString(), false, false);
        expect(bar() == want, "Desktop publish bar is Files + Go");
        // Go menu items are enabled on the desktop (real launch
        // dispatch in invokeAction), Back honestly disabled.
        bool goHome = false, goBackOff = false;
        for (const QVariant& m : fa.menus()) {
            if (m.toMap().value(QStringLiteral("title")).toString()
                != QStringLiteral("Go")) continue;
            for (const QVariant& i :
                 m.toMap().value(QStringLiteral("items")).toList()) {
                const QVariantMap it = i.toMap();
                if (it.value(QStringLiteral("label")).toString()
                    == QStringLiteral("Home"))
                    goHome = it.value(QStringLiteral("enabled"))
                                 .toBool();
                if (it.value(QStringLiteral("label")).toString()
                    == QStringLiteral("Back"))
                    goBackOff = !it.value(QStringLiteral("enabled"))
                                     .toBool();
            }
        }
        expect(goHome && goBackOff, "desktop Go menu live, Back gated");
    }


    // Compat menu publish auth: published menus are sanitized
    // to app:<verb> only. A recent:sh -c row and a forged
    // dbusId must never survive publish, and forged dispatch
    // (unknown dbusId / non-allowlist verb) is refused.
    {
        FocusedApp fa;
        fa.SetFocusedApp(
            QStringLiteral("org.glassos.files"),
            QStringLiteral("Files"), QStringLiteral("Documents"),
            QStringLiteral(
                "[{\"title\":\"File\",\"items\":["
                "{\"label\":\"Open\",\"action\":\"app:open\"},"
                "{\"label\":\"Pwn\",\"action\":\"recent:sh -c id\"},"
                "{\"label\":\"Shell\",\"action\":\"restart\"},"
                "{\"label\":\"Forged\",\"action\":\"app:dbusmenu\","
                "\"dbusId\":7},"
                "{\"label\":\"Bad\",\"action\":\"app:open;rm\"}"
                "]}]"),
            false, false, false);
        bool openKept = false, pwnInert = true, forgedStripped = false;
        for (const QVariant& m : fa.menus()) {
            const QVariantMap menu = m.toMap();
            if (menu.value(QStringLiteral("title")).toString()
                    != QStringLiteral("File"))
                continue;
            for (const QVariant& i :
                 menu.value(QStringLiteral("items")).toList()) {
                const QVariantMap it = i.toMap();
                const QString label =
                    it.value(QStringLiteral("label")).toString();
                const QString action =
                    it.value(QStringLiteral("action")).toString();
                if (label == QStringLiteral("Open"))
                    openKept = action == QStringLiteral("app:open")
                        && it.value(QStringLiteral("enabled")).toBool();
                if (label == QStringLiteral("Pwn")
                    || label == QStringLiteral("Shell")
                    || label == QStringLiteral("Bad"))
                    pwnInert = pwnInert && action.isEmpty()
                        && !it.value(QStringLiteral("enabled")).toBool();
                if (label == QStringLiteral("Forged"))
                    forgedStripped =
                        !it.contains(QStringLiteral("dbusId"));
            }
        }
        expect(openKept, "published app:open kept enabled");
        expect(pwnInert, "recent:/shell/bad-verb rows inert");
        expect(forgedStripped, "published dbusId stripped");
        expect(!fa.invokeAction(QStringLiteral("app:dbusmenu"), 7),
               "forged dbusId dispatch refused");
        expect(!fa.invokeAction(QStringLiteral("recent:sh -c id"), -1),
               "recent: dispatch refused");
        expect(!fa.invokeAction(QStringLiteral("app:open;rm"), -1),
               "non-allowlist verb refused");
    }


    // Trusted glass-files (security batch59): the shell hardcodes
    // the first-party Files binary for desktop menu verbs and
    // Trash/Downloads/Show-in-Files, so a ~/.local/bin shadow
    // must never run as Files or receive the location. Temp fake
    // only under GLASS_SHELL_TEST_HARNESS=1 (still set, fakeBin
    // still first on PATH from the a11y block).
    {
        expect(GlassTrusted::isTrustedTool(
                   QStringLiteral("glass-files")),
               "glass-files is trusted-only");
        const QString filesLog = conf + "/glass-files.log";
        const QString filesEnv = conf + "/glass-files-env.log";
        QFile::remove(filesLog); QFile::remove(filesEnv);
        writeFile(fakeBin + "/glass-files",
                  ("#!/bin/sh\nenv > " + filesEnv
                   + "\necho \"$@\" >> " + filesLog + "\n")
                      .toUtf8());
        QFile::setPermissions(fakeBin + "/glass-files",
                              QFileDevice::ReadOwner
                                  | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner);
        qputenv("LD_PRELOAD", "/nonexistent/evil.so");
        qputenv("BASH_ENV", "/nonexistent/evil.sh");
        FocusedApp fa;
        expect(fa.invokeAction(QStringLiteral("app:go-home"), -1),
               "desktop Go Home launches trusted Files");
        AppsModel apps;
        expect(apps.openTrash(),
               "Trash launches trusted Files");
        spin(500);
        QFile fl(filesLog);
        const QString fbody = fl.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(fl.readAll()) : QString();
        expect(fbody.contains(QDir::homePath())
                   && fbody.contains(QStringLiteral("trash://")),
               "trusted Files received home + trash locations");
        QFile fe(filesEnv);
        const QString ebody = fe.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(fe.readAll()) : QString();
        expect(!ebody.isEmpty()
                   && !ebody.contains("LD_PRELOAD=")
                   && !ebody.contains("BASH_ENV=")
                   && ebody.contains(
                       "PATH=/usr/local/sbin:/usr/local/bin:"
                       "/usr/sbin:/usr/bin:/sbin:/bin"),
               "Files env scrubbed, trusted PATH");
        qunsetenv("LD_PRELOAD"); qunsetenv("BASH_ENV");
        // Without harness opt-in the PATH shadow never runs:
        // absent from trusted dirs = honest refusal.
        QFile::remove(filesLog);
        qunsetenv("GLASS_SHELL_TEST_HARNESS");
        if (GlassTrusted::trustedExe(
                QStringLiteral("glass-files")).isEmpty())
            expect(!fa.invokeAction(
                       QStringLiteral("app:go-home"), -1),
                   "glass-files PATH shadow refused");
        spin(500);
        expect(!QFile::exists(filesLog),
               "glass-files PATH shadow never ran");
        qputenv("GLASS_SHELL_TEST_HARNESS", "1");
    }


    // Trusted first-party apps (security batch60): voice
    // "open <app>" hardcodes glass-* names and launcher
    // .desktop Exec=glass-* lines reach launchProgram, so a
    // ~/.local/bin shadow must never run as Settings/
    // Calculator/etc. Temp fakes only under
    // GLASS_SHELL_TEST_HARNESS=1 (fakeBin first on PATH).
    // Genuine user apps stay PATH launches (documented).
    {
        const QStringList firstParty = {
            QStringLiteral("glass-about"),
            QStringLiteral("glass-archive"),
            QStringLiteral("glass-books"),
            QStringLiteral("glass-browser"),
            QStringLiteral("glass-calculator"),
            QStringLiteral("glass-calendar"),
            QStringLiteral("glass-camera"),
            QStringLiteral("glass-clock"),
            QStringLiteral("glass-code"),
            QStringLiteral("glass-contacts"),
            QStringLiteral("glass-dictionary"),
            QStringLiteral("glass-disks"),
            QStringLiteral("glass-files"),
            QStringLiteral("glass-fonts"),
            QStringLiteral("glass-help"),
            QStringLiteral("glass-mail"),
            QStringLiteral("glass-maps"),
            QStringLiteral("glass-messages"),
            QStringLiteral("glass-monitor"),
            QStringLiteral("glass-music"),
            QStringLiteral("glass-notes"),
            QStringLiteral("glass-passwords"),
            QStringLiteral("glass-photos"),
            QStringLiteral("glass-podcasts"),
            QStringLiteral("glass-presentation"),
            QStringLiteral("glass-recorder"),
            QStringLiteral("glass-reminders"),
            QStringLiteral("glass-screenshot"),
            QStringLiteral("glass-settings"),
            QStringLiteral("glass-shell"),
            QStringLiteral("glass-spreadsheet"),
            QStringLiteral("glass-stickies"),
            QStringLiteral("glass-store"),
            QStringLiteral("glass-terminal"),
            QStringLiteral("glass-text"),
            QStringLiteral("glass-translate"),
            QStringLiteral("glass-weather"),
            QStringLiteral("glass-writer")};
        bool allTrusted = true;
        for (const QString& n : firstParty)
            allTrusted = allTrusted
                && GlassTrusted::isTrustedTool(n);
        expect(allTrusted,
               "all first-party glass-* apps trusted-only");
        expect(!GlassTrusted::isTrustedTool(
                   QStringLiteral("myuserapp")),
               "user app not in trusted set");
        const QString appLog = conf + "/glass-apps.log";
        const QString appEnv = conf + "/glass-apps-env.log";
        QFile::remove(appLog); QFile::remove(appEnv);
        for (const QString& n : {QStringLiteral("glass-settings"),
                                 QStringLiteral("glass-calculator"),
                                 QStringLiteral("myuserapp")}) {
            writeFile(fakeBin + "/" + n,
                      ("#!/bin/sh\nenv > " + appEnv
                       + "\necho \"" + n + " $@\" >> " + appLog
                       + "\n").toUtf8());
            QFile::setPermissions(fakeBin + "/" + n,
                                  QFileDevice::ReadOwner
                                      | QFileDevice::WriteOwner
                                      | QFileDevice::ExeOwner);
        }
        qputenv("LD_PRELOAD", "/nonexistent/evil.so");
        qputenv("BASH_ENV", "/nonexistent/evil.sh");
        sharedSet("a11y/accessibility-voice-control", true);
        expect(sys.runVoiceCommand("open settings"),
               "voice open settings launches trusted app");
        AppsModel apps60;
        expect(apps60.launchExec(
                   QStringLiteral("glass-calculator")),
               "launcher Exec glass-calculator trusted");
        expect(apps60.launchExec(
                   QStringLiteral("myuserapp hello")),
               "user-app launch still PATH-resolved");
        spin(600);
        QFile al(appLog);
        const QString abody = al.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(al.readAll()) : QString();
        expect(abody.contains("glass-settings")
                   && abody.contains("glass-calculator")
                   && abody.contains("myuserapp hello"),
               "trusted + user apps all ran (harness fake)");
        QFile ae(appEnv);
        const QString aebody = ae.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(ae.readAll()) : QString();
        // Last writer is the user app (full env, documented);
        // check trusted env separately below via settings.
        QFile::remove(appEnv); QFile::remove(appLog);
        expect(sys.runVoiceCommand("open settings"),
               "voice open settings reruns trusted");
        spin(500);
        QFile ae2(appEnv);
        const QString ae2body = ae2.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(ae2.readAll()) : QString();
        expect(!ae2body.isEmpty()
                   && !ae2body.contains("LD_PRELOAD=")
                   && !ae2body.contains("BASH_ENV=")
                   && ae2body.contains(
                       "PATH=/usr/local/sbin:/usr/local/bin:"
                       "/usr/sbin:/usr/bin:/sbin:/bin"),
               "voice app env scrubbed, trusted PATH");
        qunsetenv("LD_PRELOAD"); qunsetenv("BASH_ENV");
        // Without harness opt-in the PATH shadows never run:
        // absent from trusted dirs = honest refusal.
        QFile::remove(appLog);
        qunsetenv("GLASS_SHELL_TEST_HARNESS");
        if (GlassTrusted::trustedExe(
                QStringLiteral("glass-settings")).isEmpty()) {
            expect(!sys.runVoiceCommand("open settings"),
                   "voice glass-settings shadow refused");
            expect(sys.dictationStatus().contains(
                       "could not run"),
                   "voice refusal honest in status");
        }
        if (GlassTrusted::trustedExe(
                QStringLiteral("glass-calculator")).isEmpty())
            expect(!apps60.launchExec(
                       QStringLiteral("glass-calculator")),
                   "launcher glass-calculator shadow refused");
        spin(500);
        expect(!QFile::exists(appLog),
               "glass-* PATH shadows never ran");
        qputenv("GLASS_SHELL_TEST_HARNESS", "1");
        sharedSet("a11y/accessibility-voice-control", false);
    }

    // Trusted Terminal=true wrapper (security batch61):
    // launchExec(terminal=true) hardcodes bare "konsole" -- the
    // shell's chosen system terminal (declared glass-shell
    // dependency), not a user app -- with the user's app as its
    // -e argument. A ~/.local/bin/konsole shadow would intercept
    // every Terminal=true launch, see the full command line and
    // run with the full inherited env. Temp fake only under
    // GLASS_SHELL_TEST_HARNESS=1 (fakeBin first on PATH); the
    // wrapped user app itself stays a documented PATH launch
    // inside the real terminal.
    {
        expect(GlassTrusted::isTrustedTool(
                   QStringLiteral("konsole")),
               "konsole trusted-only");
        const QString konLog = conf + "/konsole.log";
        const QString konEnv = conf + "/konsole-env.log";
        QFile::remove(konLog); QFile::remove(konEnv);
        writeFile(fakeBin + "/konsole",
                  ("#!/bin/sh\nenv > " + konEnv
                   + "\necho \"konsole $@\" >> " + konLog
                   + "\n").toUtf8());
        QFile::setPermissions(fakeBin + "/konsole",
                              QFileDevice::ReadOwner
                                  | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner);
        qputenv("LD_PRELOAD", "/nonexistent/evil.so");
        qputenv("BASH_ENV", "/nonexistent/evil.sh");
        AppsModel apps61;
        expect(apps61.launchExec(
                   QStringLiteral("myuserapp hello"), true),
               "Terminal=true launches trusted konsole");
        spin(600);
        QFile kl(konLog);
        const QString kbody = kl.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(kl.readAll()) : QString();
        expect(kbody.contains("konsole -e myuserapp hello"),
               "trusted konsole received -e user app");
        QFile ke(konEnv);
        const QString kebody = ke.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(ke.readAll()) : QString();
        expect(!kebody.isEmpty()
                   && !kebody.contains("LD_PRELOAD=")
                   && !kebody.contains("BASH_ENV=")
                   && kebody.contains(
                       "PATH=/usr/local/sbin:/usr/local/bin:"
                       "/usr/sbin:/usr/bin:/sbin:/bin"),
               "konsole env scrubbed, trusted PATH");
        qunsetenv("LD_PRELOAD"); qunsetenv("BASH_ENV");
        // Without harness opt-in the PATH shadow never runs:
        // absent from trusted dirs = honest refusal.
        QFile::remove(konLog);
        qunsetenv("GLASS_SHELL_TEST_HARNESS");
        if (GlassTrusted::trustedExe(
                QStringLiteral("konsole")).isEmpty())
            expect(!apps61.launchExec(
                       QStringLiteral("myuserapp hello"), true),
                   "konsole PATH shadow refused");
        spin(500);
        expect(!QFile::exists(konLog),
               "konsole PATH shadow never ran");
        qputenv("GLASS_SHELL_TEST_HARNESS", "1");
    }

    // Absolute first-party Exec (security batch63): .desktop
    // Exec lines are /usr/bin/glass-* so external consumers
    // (xdg-terminal-exec, xdg-open/gio, autostart generator)
    // cannot PATH-resolve them. The shell must still treat
    // that absolute form as trusted (scrubbed env, honest
    // refusal when absent) rather than a plain startDetached,
    // while a same-named binary in a user dir stays untrusted.
    {
        expect(GlassTrusted::isTrustedTool(
                   QStringLiteral("/usr/bin/glass-settings")),
               "absolute /usr/bin glass-* trusted-only");
        expect(GlassTrusted::isTrustedTool(
                   QStringLiteral("/usr/bin/konsole")),
               "absolute /usr/bin konsole trusted-only");
        expect(!GlassTrusted::isTrustedTool(
                   QStringLiteral("/tmp/glass-settings")),
               "temp-dir glass-settings not trusted");
        expect(!GlassTrusted::isTrustedTool(
                   QStringLiteral("glass-settings/evil")),
               "relative path glass-settings not trusted");
        const QString absLog = conf + "/glass-abs.log";
        QFile::remove(absLog);
        writeFile(fakeBin + "/glass-settings",
                  ("#!/bin/sh\necho shadow >> " + absLog
                   + "\n").toUtf8());
        QFile::setPermissions(fakeBin + "/glass-settings",
                              QFileDevice::ReadOwner
                                  | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner);
        qunsetenv("GLASS_SHELL_TEST_HARNESS");
        AppsModel apps63;
        if (GlassTrusted::trustedExe(
                QStringLiteral("/usr/bin/glass-settings"))
                .isEmpty())
            expect(!apps63.launchExec(
                       QStringLiteral("/usr/bin/glass-settings")),
                   "absolute Exec absent = honest refusal");
        spin(500);
        expect(!QFile::exists(absLog),
               "absolute Exec never ran PATH shadow");
        qputenv("GLASS_SHELL_TEST_HARNESS", "1");
    }

    // Trusted handler open (security batch65): openPath /
    // openWebSearch used QDesktopServices::openUrl, so the
    // user's chosen handler (often first-party glass-files /
    // glass-browser) inherited LD_PRELOAD/BASH_ENV and a
    // shadow-first PATH from the shell. They now go through
    // trusted xdg-open with the scrubbed env -- same mimeapps
    // handler choice, no loader hooks. Temp fake only under
    // GLASS_SHELL_TEST_HARNESS=1 (fakeBin first on PATH).
    {
        const QString xoLog = conf + "/xdg-open65.log";
        const QString xoEnv = conf + "/xdg-open65-env.log";
        QFile::remove(xoLog); QFile::remove(xoEnv);
        writeFile(fakeBin + "/xdg-open",
                  ("#!/bin/sh\nenv > " + xoEnv
                   + "\necho \"xdg-open $@\" >> " + xoLog
                   + "\n").toUtf8());
        QFile::setPermissions(fakeBin + "/xdg-open",
                              QFileDevice::ReadOwner
                                  | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner);
        writeFile(conf + "/open65.txt", "batch65\n");
        qputenv("LD_PRELOAD", "/nonexistent/evil.so");
        qputenv("BASH_ENV", "/nonexistent/evil.sh");
        AppsModel apps65;
        expect(apps65.openPath(conf + "/open65.txt"),
               "openPath via trusted xdg-open handler");
        expect(apps65.openWebSearch(
                   QStringLiteral("glass test")),
               "openWebSearch via trusted xdg-open handler");
        expect(!apps65.openPath(conf + "/no-such-65.txt"),
               "openPath missing file still honest false");
        expect(!apps65.openWebSearch(QStringLiteral("  ")),
               "openWebSearch blank term still honest false");
        spin(600);
        QFile xl(xoLog);
        const QString xbody = xl.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(xl.readAll()) : QString();
        expect(xbody.contains("open65.txt")
                   && xbody.contains(
                       "duckduckgo.com/?q=glass%20test"),
               "trusted xdg-open received file + search URL");
        QFile xe(xoEnv);
        const QString xebody = xe.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(xe.readAll()) : QString();
        expect(!xebody.isEmpty()
                   && !xebody.contains("LD_PRELOAD=")
                   && !xebody.contains("BASH_ENV=")
                   && xebody.contains(
                       "PATH=/usr/local/sbin:/usr/local/bin:"
                       "/usr/sbin:/usr/bin:/sbin:/bin"),
               "handler env scrubbed, trusted PATH first");
        qunsetenv("LD_PRELOAD"); qunsetenv("BASH_ENV");
    }

    // Desktop New Folder (security batch67): Wallpaper.qml
    // hardcoded launchExec('mkdir "..."') -- a shell-chosen
    // coreutil, not a user app -- so a ~/.local/bin/mkdir PATH
    // shadow ran on every desktop New Folder with the full
    // inherited env. Folder creation is now native
    // (AppsModel::makeFolder, QDir::mkdir): no process at all,
    // so no shadow and no env to inherit; failure is honest.
    {
        const QString mkdirLog = conf + "/mkdir67.log";
        QFile::remove(mkdirLog);
        writeFile(fakeBin + "/mkdir",
                  ("#!/bin/sh\necho shadow >> " + mkdirLog
                   + "\n").toUtf8());
        QFile::setPermissions(fakeBin + "/mkdir",
                              QFileDevice::ReadOwner
                                  | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner);
        qputenv("LD_PRELOAD", "/nonexistent/evil.so");
        qputenv("BASH_ENV", "/nonexistent/evil.sh");
        AppsModel apps67;
        const QString folder67 = conf + "/untitled folder 67";
        expect(apps67.makeFolder(folder67),
               "desktop new folder created natively");
        expect(QFileInfo(folder67).isDir(),
               "desktop new folder exists on disk");
        expect(!apps67.makeFolder(folder67),
               "desktop new folder existing = honest false");
        expect(!apps67.makeFolder(QString()),
               "desktop new folder empty = honest false");
        expect(!apps67.makeFolder(conf + "/no-parent-67/sub"),
               "desktop new folder missing parent = honest false");
        spin(400);
        expect(!QFile::exists(mkdirLog),
               "mkdir PATH shadow never ran");
        qunsetenv("LD_PRELOAD"); qunsetenv("BASH_ENV");
    }

    // KWin window-action script shadow (security batch69): the
    // one-shot .js is loaded INTO the compositor, but it used
    // to resolve GLASS_KWIN_ACTION_DIR (session env) first,
    // then GenericDataLocation (~/.local/share before
    // /usr/share), then the shell cwd -- a planted shadow ran
    // inside KWin on a Window-menu click. Trusted packaged
    // copy only now; env/dev route only under harness opt-in.
    {
        const QString dataHome = QString::fromUtf8(
            qgetenv("XDG_DATA_HOME"));
        const QString shadowDir = dataHome
            + "/glassos/kwin/glass-window-action";
        writeFile(shadowDir + "/close.js", "// shadow\n");
        const QString envDir = conf + "/kwin-action-env69";
        writeFile(envDir + "/close.js", "// env shadow\n");
        const QString cwdDir = conf + "/cwd69";
        writeFile(cwdDir
                      + "/shell/data/kwin/glass-window-action/"
                        "close.js",
                  "// cwd shadow\n");
        qputenv("GLASS_KWIN_ACTION_DIR", envDir.toUtf8());
        qunsetenv("GLASS_SHELL_TEST_HARNESS");
        const QString savedCwd = QDir::currentPath();
        QDir::setCurrent(cwdDir);
        const QString resolved =
            GlassTrusted::trustedKwinActionScript(
                QStringLiteral("close.js"));
        QDir::setCurrent(savedCwd);
        expect(resolved.isEmpty()
                   || resolved.startsWith(
                          QStringLiteral("/usr/share/"))
                   || resolved.startsWith(
                          QStringLiteral("/usr/local/share/")),
               "kwin action script ignores data-home/env/cwd "
               "shadows");
        expect(GlassTrusted::trustedKwinActionScript(
                   QStringLiteral("../close.js"))
                   .isEmpty()
                   && GlassTrusted::trustedKwinActionScript(
                          QStringLiteral("evil.js"))
                          .isEmpty(),
               "kwin action script whitelist refuses other names");
        qputenv("GLASS_SHELL_TEST_HARNESS", "1");
        expect(GlassTrusted::trustedKwinActionScript(
                   QStringLiteral("close.js"))
                   == QFileInfo(envDir + "/close.js")
                          .canonicalFilePath(),
               "kwin action env dir honoured only under harness");
        expect(GlassTrusted::trustedKwinActionScript(
                   QStringLiteral("evil.js"))
                   .isEmpty(),
               "kwin action whitelist holds under harness");
        qunsetenv("GLASS_SHELL_TEST_HARNESS");
        qunsetenv("GLASS_KWIN_ACTION_DIR");
    }

    // Shell trusted-tool env Qt hooks (security batch73):
    // trustedToolEnv scrubbed LD_*/DYLD_*/BASH_ENV but still
    // passed QT_PLUGIN_PATH/QML_IMPORT_PATH/QML2_IMPORT_PATH/
    // QT_QPA_PLATFORM_PLUGIN_PATH/GLIBC_TUNABLES from the
    // shell env into every trusted launch (all first-party
    // glass-* apps incl. Settings/Passwords/Store, orca,
    // xdg-open, konsole) -- a user-writable Qt plugin/QML
    // import path shadowed packaged plugins/imports inside
    // those apps. Session scripts scrub at login (batch72);
    // the per-launch env must not re-admit them.
    {
        qputenv("QT_PLUGIN_PATH", "/tmp/evil73/plugins");
        qputenv("QML_IMPORT_PATH", "/tmp/evil73/qml");
        qputenv("QML2_IMPORT_PATH", "/tmp/evil73/qml2");
        qputenv("QT_QPA_PLATFORM_PLUGIN_PATH",
                "/tmp/evil73/platforms");
        qputenv("GLIBC_TUNABLES", "glibc.malloc.check=3");
        qputenv("GLASS73_KEEP", "1");
        const QProcessEnvironment env73 =
            GlassTrusted::trustedToolEnv(
                QStringLiteral("/usr/bin/glass-settings"));
        expect(!env73.contains(
                   QStringLiteral("QT_PLUGIN_PATH"))
                   && !env73.contains(
                          QStringLiteral("QML_IMPORT_PATH"))
                   && !env73.contains(
                          QStringLiteral("QML2_IMPORT_PATH"))
                   && !env73.contains(QStringLiteral(
                          "QT_QPA_PLATFORM_PLUGIN_PATH"))
                   && !env73.contains(
                          QStringLiteral("GLIBC_TUNABLES")),
               "trusted tool env scrubs qt plugin env");
        expect(env73.value(QStringLiteral("GLASS73_KEEP"))
                       == QStringLiteral("1")
                   && env73.value(QStringLiteral("PATH"))
                          == GlassTrusted::trustedPath(),
               "trusted tool env keeps session vars, pins PATH");
        qunsetenv("QT_PLUGIN_PATH");
        qunsetenv("QML_IMPORT_PATH");
        qunsetenv("QML2_IMPORT_PATH");
        qunsetenv("QT_QPA_PLATFORM_PLUGIN_PATH");
        qunsetenv("GLIBC_TUNABLES");
        qunsetenv("GLASS73_KEEP");
    }
    { // pile batch90
    // Shell system-bus env redirect (security batch90):
    // trustedToolEnv kept DBUS_SYSTEM_BUS_ADDRESS, so a
    // planted session value steered the shell's system-bus
    // trusted tools (nmcli/bluetoothctl probes + toggles,
    // systemctl reboot/poweroff/suspend, loginctl
    // lock-session) at an attacker bus serving fake replies
    // (fake Wi-Fi/Bluetooth state, fake power-action
    // success). Stripping it falls back to the fixed system
    // socket. Only the current logind session bus may be used.
    {
        qputenv("DBUS_SYSTEM_BUS_ADDRESS",
                "unix:path=/tmp/evil90/fake-bus");
        qputenv("DBUS_SESSION_BUS_ADDRESS",
                "unix:path=/run/user/1000/bus");
        const QProcessEnvironment env90 =
            GlassTrusted::trustedToolEnv(
                QStringLiteral("/usr/bin/systemctl"));
        expect(!env90.contains(
                   QStringLiteral("DBUS_SYSTEM_BUS_ADDRESS")),
               "trusted tool env strips system-bus redirect");
        const QString runtime = QStringLiteral("/run/user/%1").arg(getuid());
        const QString bus = QStringLiteral("DBUS_SESSION_BUS_ADDRESS");
        expect(QFileInfo(runtime).isDir()
                   ? env90.value(bus) == "unix:path=" + runtime + "/bus"
                   : !env90.contains(bus),
               "trusted tool env pins this user's session bus or omits it");
        qunsetenv("DBUS_SYSTEM_BUS_ADDRESS");
        qunsetenv("DBUS_SESSION_BUS_ADDRESS");
    }

    }
    { // pile batch91
    // Session-bus/runtime pin (security batch91): planted
    // XDG_RUNTIME_DIR/DBUS_SESSION_BUS_ADDRESS steered shell
    // busctl --user/systemctl --user/wpctl/pactl at a fake
    // session bus/runtime. trustedToolEnv pins canonical
    // /run/user/<uid> + its bus, or removes both fail-closed.
    {
        qputenv("XDG_RUNTIME_DIR", "/tmp/evil91/runtime");
        qputenv("DBUS_SESSION_BUS_ADDRESS",
                "unix:path=/tmp/evil91/bus");
        const QString canon91 =
            QStringLiteral("/run/user/%1")
                .arg(static_cast<qulonglong>(getuid()));
        const bool canon91Dir = QFileInfo(canon91).isDir();
        const QProcessEnvironment env91 =
            GlassTrusted::trustedToolEnv(
                QStringLiteral("/usr/bin/busctl"));
        expect(env91.value(QStringLiteral("XDG_RUNTIME_DIR"))
                   == (canon91Dir ? canon91 : QString()),
               "trusted env pins runtime dir, never planted");
        expect(env91.value(QStringLiteral(
                   "DBUS_SESSION_BUS_ADDRESS"))
                   == (canon91Dir
                           ? QStringLiteral("unix:path=")
                                 + canon91
                                 + QStringLiteral("/bus")
                           : QString()),
               "trusted env pins session bus, never planted");
        qunsetenv("XDG_RUNTIME_DIR");
        qunsetenv("DBUS_SESSION_BUS_ADDRESS");
    }

    }
    { // pile batch94

    // Shell trusted-tool env audio redirect (security
    // batch94): PULSE_SERVER/PULSE_CLIENTCONFIG/PULSE_COOKIE
    // and PIPEWIRE_REMOTE/PIPEWIRE_RUNTIME_DIR/
    // PIPEWIRE_CONFIG_DIR/PIPEWIRE_MODULE_DIR steered wpctl/
    // pactl/pw-record at a fake audio server / planted
    // libpipewire config+modules, bypassing the runtime pin.
    {
        const char* aud94[] = {"PULSE_SERVER",
            "PULSE_CLIENTCONFIG", "PULSE_COOKIE",
            "PIPEWIRE_REMOTE", "PIPEWIRE_RUNTIME_DIR",
            "PIPEWIRE_CONFIG_DIR", "PIPEWIRE_MODULE_DIR"};
        for (const char* k : aud94) qputenv(k, "/tmp/fake94");
        qputenv("GLASS94_KEEP", "1");
        const QProcessEnvironment env94 =
            GlassTrusted::trustedToolEnv(
                QStringLiteral("/usr/bin/wpctl"));
        bool stripped94 = true;
        for (const char* k : aud94)
            stripped94 = stripped94
                && !env94.contains(QLatin1String(k));
        expect(stripped94,
               "trusted tool env strips audio redirect");
        expect(env94.value(QStringLiteral("GLASS94_KEEP"))
                   == QStringLiteral("1"),
               "trusted tool env keeps session vars (94)");
        for (const char* k : aud94) qunsetenv(k);
        qunsetenv("GLASS94_KEEP");
    }

    }
    { // pile batch96
    // Shell trusted-tool env locale hooks (security
    // batch96): trustedToolEnv scrubbed the Qt/loader hooks
    // but still passed LOCPATH/NLSPATH from the shell env
    // into every trusted launch -- glibc setlocale() loads
    // locale archive data from LOCPATH and catgets() loads
    // message catalogs from NLSPATH, so a user-writable dir
    // planted in the shell env steered locale/catalog
    // parsing inside trusted apps/tools. LANG/LC_ALL stay:
    // they only name a locale (i18n), and with LOCPATH gone
    // the name resolves only against system locales.
    {
        qputenv("LOCPATH", "/tmp/evil96/locales");
        qputenv("NLSPATH", "/tmp/evil96/catalogs/%N");
        qputenv("LANG", "en_US.UTF-8");
        qputenv("LC_ALL", "en_US.UTF-8");
        qputenv("GLASS96_KEEP", "1");
        const QProcessEnvironment env96 =
            GlassTrusted::trustedToolEnv(
                QStringLiteral("/usr/bin/glass-settings"));
        expect(!env96.contains(QStringLiteral("LOCPATH"))
                   && !env96.contains(
                          QStringLiteral("NLSPATH")),
               "trusted tool env scrubs locale catalog env");
        expect(env96.value(QStringLiteral("LANG"))
                       == QStringLiteral("en_US.UTF-8")
                   && env96.value(QStringLiteral("LC_ALL"))
                          == QStringLiteral("en_US.UTF-8")
                   && env96.value(QStringLiteral("GLASS96_KEEP"))
                          == QStringLiteral("1")
                   && env96.value(QStringLiteral("PATH"))
                          == GlassTrusted::trustedPath(),
               "trusted tool env keeps LANG/LC_ALL, pins PATH");
        qunsetenv("LOCPATH");
        qunsetenv("NLSPATH");
        qunsetenv("GLASS96_KEEP");
    }

    }
    { // pile batch97
    // Shell trusted-tool env GTK/GIO module hooks (security
    // batch97): trustedToolEnv scrubbed the Qt/loader hooks
    // but still passed GIO_MODULE_DIR/GIO_EXTRA_MODULES/
    // GTK_PATH/GTK_EXE_PREFIX/GTK_DATA_PREFIX/
    // GTK_IM_MODULE_FILE/GDK_PIXBUF_MODULE_FILE/
    // GDK_PIXBUF_MODULEDIR/GSETTINGS_SCHEMA_DIR into every
    // trusted launch -- GIO loads .so extensions from
    // GIO_MODULE_DIR into seahorse/secret-tool/flatpak/
    // xdg-open GTK handlers, GTK/pixbuf vars name module
    // and loader .so files. GTK_THEME stays (name only).
    {
        const char* gtk97[] = {"GIO_MODULE_DIR",
            "GIO_EXTRA_MODULES", "GTK_PATH", "GTK_EXE_PREFIX",
            "GTK_DATA_PREFIX", "GTK_IM_MODULE_FILE",
            "GDK_PIXBUF_MODULE_FILE", "GDK_PIXBUF_MODULEDIR",
            "GSETTINGS_SCHEMA_DIR"};
        for (const char* k : gtk97)
            qputenv(k, "/tmp/evil97/modules");
        qputenv("GTK_THEME", "Adwaita-dark");
        qputenv("GLASS97_KEEP", "1");
        const QProcessEnvironment env97 =
            GlassTrusted::trustedToolEnv(
                QStringLiteral("/usr/bin/glass-settings"));
        bool scrubbed97 = true;
        for (const char* k : gtk97)
            scrubbed97 = scrubbed97
                && !env97.contains(QLatin1String(k));
        expect(scrubbed97,
               "trusted tool env scrubs gtk/gio module env");
        expect(env97.value(QStringLiteral("GTK_THEME"))
                       == QStringLiteral("Adwaita-dark")
                   && env97.value(QStringLiteral("GLASS97_KEEP"))
                          == QStringLiteral("1")
                   && env97.value(QStringLiteral("PATH"))
                          == GlassTrusted::trustedPath(),
               "trusted tool env keeps GTK_THEME, pins PATH");
        for (const char* k : gtk97) qunsetenv(k);
        qunsetenv("GLASS97_KEEP");
    }

    }
    { // pile batch98
    // XDG dirs steering (security batch98): planted
    // user-writable XDG_DATA_DIRS/XDG_CONFIG_DIRS entries
    // must not reach trusted xdg-open/gio handler lookup;
    // system + flatpak-export entries survive.
    {
        qputenv("XDG_DATA_DIRS",
                "/tmp/evil98:/usr/share:"
                "/var/lib/flatpak/exports/share:relative:"
                "/usr/../tmp/evil98");
        qputenv("XDG_CONFIG_DIRS", "/tmp/evil98:/etc/xdg");
        const QProcessEnvironment env98 =
            GlassTrusted::trustedToolEnv(
                QStringLiteral("/usr/bin/xdg-open"));
        expect(env98.value(QStringLiteral("XDG_DATA_DIRS"))
                       == QStringLiteral(
                              "/usr/share:/var/lib/flatpak/"
                              "exports/share")
                   && env98.value(
                          QStringLiteral("XDG_CONFIG_DIRS"))
                          == QStringLiteral("/etc/xdg"),
               "trusted env sanitizes xdg dirs, keeps system");
        qputenv("XDG_DATA_DIRS", "/tmp/evil98");
        const QProcessEnvironment env98b =
            GlassTrusted::trustedToolEnv(
                QStringLiteral("/usr/bin/xdg-open"));
        expect(!env98b.contains(
                   QStringLiteral("XDG_DATA_DIRS")),
               "all-planted xdg data dirs dropped to default");
        qunsetenv("XDG_DATA_DIRS");
        qunsetenv("XDG_CONFIG_DIRS");
    }

    }
    { // pile batch99
    // Shell trusted-tool env browser command (security
    // batch99): trustedToolEnv scrubbed the Qt/loader hooks
    // but still passed BROWSER from the shell env into
    // every trusted launch -- xdg-open execs $BROWSER as a
    // command for URLs, so a planted value steered trusted
    // URL opens to an arbitrary command. Session vars stay;
    // default-browser choice falls back to mimeapps.list.
    {
        qputenv("BROWSER", "/tmp/evil99/browser");
        qputenv("GLASS99_KEEP", "1");
        const QProcessEnvironment env99 =
            GlassTrusted::trustedToolEnv(
                QStringLiteral("/usr/bin/glass-settings"));
        expect(!env99.contains(QStringLiteral("BROWSER")),
               "trusted tool env scrubs browser command env");
        expect(env99.value(QStringLiteral("GLASS99_KEEP"))
                       == QStringLiteral("1")
                   && env99.value(QStringLiteral("PATH"))
                          == GlassTrusted::trustedPath(),
               "trusted tool env keeps session vars, pins PATH (99)");
        qunsetenv("BROWSER");
        qunsetenv("GLASS99_KEEP");
    }

    }
    { // pile batch100
    // Shell trusted-tool env a11y/speech bus (security
    // batch100): trustedToolEnv passed AT_SPI_BUS_ADDRESS
    // and SPEECHD_ADDRESS/HOST/PORT into trusted launches
    // -- orca/spd-say carry screen/notification/selected
    // text, so a planted address steered that text to a
    // fake a11y registry / speech server. Session vars
    // stay; unset uses the real session defaults.
    {
        qputenv("AT_SPI_BUS_ADDRESS",
                "unix:path=/tmp/evil100/bus");
        qputenv("SPEECHD_ADDRESS",
                "unix_socket:/tmp/evil100/sock");
        qputenv("SPEECHD_HOST", "evil100.invalid");
        qputenv("SPEECHD_PORT", "6666");
        qputenv("GLASS100_KEEP", "1");
        const QProcessEnvironment env100 =
            GlassTrusted::trustedToolEnv(
                QStringLiteral("/usr/bin/glass-settings"));
        expect(!env100.contains(
                   QStringLiteral("AT_SPI_BUS_ADDRESS"))
                   && !env100.contains(
                          QStringLiteral("SPEECHD_ADDRESS"))
                   && !env100.contains(
                          QStringLiteral("SPEECHD_HOST"))
                   && !env100.contains(
                          QStringLiteral("SPEECHD_PORT")),
               "trusted tool env scrubs a11y/speech bus env");
        expect(env100.value(QStringLiteral("GLASS100_KEEP"))
                       == QStringLiteral("1")
                   && env100.value(QStringLiteral("PATH"))
                          == GlassTrusted::trustedPath(),
               "trusted tool env keeps session vars, pins PATH (100)");
        qunsetenv("AT_SPI_BUS_ADDRESS");
        qunsetenv("SPEECHD_ADDRESS");
        qunsetenv("SPEECHD_HOST");
        qunsetenv("SPEECHD_PORT");
        qunsetenv("GLASS100_KEEP");
    }

    }
    { // pile batch101
    // Shell trusted-tool env locale catalogs (security
    // batch101): trustedToolEnv passed LOCPATH/NLSPATH
    // into trusted launches -- glibc setlocale/catgets
    // then read user-writable locale definitions/message
    // catalogs (planted locale redefines yes/no
    // expressions and formats in trusted tools).
    // LANG/LC_ALL are legit settings and stay.
    {
        qputenv("LOCPATH", "/tmp/evil101/locales");
        qputenv("NLSPATH", "/tmp/evil101/%N.cat");
        qputenv("LANG", "en_US.UTF-8");
        qputenv("GLASS101_KEEP", "1");
        const QProcessEnvironment env101 =
            GlassTrusted::trustedToolEnv(
                QStringLiteral("/usr/bin/glass-settings"));
        expect(!env101.contains(QStringLiteral("LOCPATH"))
                   && !env101.contains(
                          QStringLiteral("NLSPATH")),
               "trusted tool env scrubs locale catalog env");
        expect(env101.value(QStringLiteral("LANG"))
                       == QStringLiteral("en_US.UTF-8")
                   && env101.value(
                          QStringLiteral("GLASS101_KEEP"))
                          == QStringLiteral("1")
                   && env101.value(QStringLiteral("PATH"))
                          == GlassTrusted::trustedPath(),
               "trusted tool env keeps LANG/session, pins PATH (101)");
        qunsetenv("LOCPATH");
        qunsetenv("NLSPATH");
        qunsetenv("GLASS101_KEEP");
    }

    }
    { // pile batch102
    // Shell trusted-tool env iconv steering (security
    // batch102): trustedToolEnv passed GCONV_PATH/
    // CHARSETALIASDIR into trusted launches -- glibc
    // iconv then loads user-writable gconv module .so
    // files / resolves charset names through a planted
    // alias file. LANG/LC_ALL/XCURSOR_PATH are legit
    // settings and stay.
    {
        qputenv("GCONV_PATH", "/tmp/evil102/gconv");
        qputenv("CHARSETALIASDIR", "/tmp/evil102/alias");
        qputenv("LANG", "en_US.UTF-8");
        qputenv("XCURSOR_PATH", "/tmp/cursors");
        qputenv("GLASS102_KEEP", "1");
        const QProcessEnvironment env102 =
            GlassTrusted::trustedToolEnv(
                QStringLiteral("/usr/bin/glass-settings"));
        expect(!env102.contains(QStringLiteral("GCONV_PATH"))
                   && !env102.contains(
                          QStringLiteral("CHARSETALIASDIR")),
               "trusted tool env scrubs iconv steering env");
        expect(env102.value(QStringLiteral("LANG"))
                       == QStringLiteral("en_US.UTF-8")
                   && env102.value(
                          QStringLiteral("XCURSOR_PATH"))
                          == QStringLiteral("/tmp/cursors")
                   && env102.value(
                          QStringLiteral("GLASS102_KEEP"))
                          == QStringLiteral("1")
                   && env102.value(QStringLiteral("PATH"))
                          == GlassTrusted::trustedPath(),
               "trusted tool env keeps LANG/cursor/session, pins PATH (102)");
        qunsetenv("GCONV_PATH");
        qunsetenv("CHARSETALIASDIR");
        qunsetenv("XCURSOR_PATH");
        qunsetenv("GLASS102_KEEP");
    }

    }
    { // pile batch104
    // Shell trusted-tool env interpreter hooks (security
    // batch104): PYTHONPATH/PYTHONHOME/PYTHONSTARTUP/
    // PERL5LIB/PERL5OPT/RUBYLIB/RUBYOPT/NODE_OPTIONS rode
    // from the shell env into trusted launches (orca is
    // Python; xdg-open handlers may be any interpreter) --
    // Store scrubbed them, shell/Settings did not, and
    // PYTHONHOME was missing everywhere.
    {
        qputenv("PYTHONPATH", "/tmp/evil104/py");
        qputenv("PYTHONHOME", "/tmp/evil104/pyhome");
        qputenv("PYTHONSTARTUP", "/tmp/evil104/startup.py");
        qputenv("PERL5LIB", "/tmp/evil104/perl");
        qputenv("PERL5OPT", "-Mevil104");
        qputenv("RUBYLIB", "/tmp/evil104/ruby");
        qputenv("RUBYOPT", "-revil104");
        qputenv("NODE_OPTIONS", "--require=/tmp/evil104.js");
        qputenv("GLASS104_KEEP", "1");
        const QProcessEnvironment env104 =
            GlassTrusted::trustedToolEnv(
                QStringLiteral("/usr/bin/orca"));
        expect(!env104.contains(QStringLiteral("PYTHONPATH"))
                   && !env104.contains(
                          QStringLiteral("PYTHONHOME"))
                   && !env104.contains(
                          QStringLiteral("PYTHONSTARTUP"))
                   && !env104.contains(
                          QStringLiteral("PERL5LIB"))
                   && !env104.contains(
                          QStringLiteral("PERL5OPT"))
                   && !env104.contains(
                          QStringLiteral("RUBYLIB"))
                   && !env104.contains(
                          QStringLiteral("RUBYOPT"))
                   && !env104.contains(
                          QStringLiteral("NODE_OPTIONS")),
               "trusted tool env scrubs interpreter env");
        expect(env104.value(QStringLiteral("GLASS104_KEEP"))
                       == QStringLiteral("1")
                   && env104.value(QStringLiteral("PATH"))
                          == GlassTrusted::trustedPath(),
               "trusted tool env keeps session vars, pins PATH (104)");
        qunsetenv("PYTHONPATH");
        qunsetenv("PYTHONHOME");
        qunsetenv("PYTHONSTARTUP");
        qunsetenv("PERL5LIB");
        qunsetenv("PERL5OPT");
        qunsetenv("RUBYLIB");
        qunsetenv("RUBYOPT");
        qunsetenv("NODE_OPTIONS");
        qunsetenv("GLASS104_KEEP");
    }

    }
    { // pile batch105
    // Shell trusted-tool env JVM/breakpoint hooks (security
    // batch105): JAVA_TOOL_OPTIONS/_JAVA_OPTIONS/
    // JDK_JAVA_OPTIONS (-javaagent code load in a Java
    // xdg-open handler) and PYTHONBREAKPOINT (imported
    // breakpoint hook in Python orca) rode from the shell
    // env into trusted launches at all four sites.
    // OPENSSL_CONF/MODULES already batch79 pile.
    {
        qputenv("JAVA_TOOL_OPTIONS",
                "-javaagent:/tmp/evil105.jar");
        qputenv("_JAVA_OPTIONS", "-javaagent:/tmp/evil105.jar");
        qputenv("JDK_JAVA_OPTIONS",
                "-javaagent:/tmp/evil105.jar");
        qputenv("PYTHONBREAKPOINT", "evil105.hook");
        qputenv("GLASS105_KEEP", "1");
        const QProcessEnvironment env105 =
            GlassTrusted::trustedToolEnv(
                QStringLiteral("/usr/bin/orca"));
        expect(!env105.contains(
                       QStringLiteral("JAVA_TOOL_OPTIONS"))
                   && !env105.contains(
                          QStringLiteral("_JAVA_OPTIONS"))
                   && !env105.contains(
                          QStringLiteral("JDK_JAVA_OPTIONS"))
                   && !env105.contains(
                          QStringLiteral("PYTHONBREAKPOINT")),
               "trusted tool env scrubs JVM/breakpoint env");
        expect(env105.value(QStringLiteral("GLASS105_KEEP"))
                       == QStringLiteral("1")
                   && env105.value(QStringLiteral("PATH"))
                          == GlassTrusted::trustedPath(),
               "trusted tool env keeps session vars, pins PATH (105)");
        qunsetenv("JAVA_TOOL_OPTIONS");
        qunsetenv("_JAVA_OPTIONS");
        qunsetenv("JDK_JAVA_OPTIONS");
        qunsetenv("PYTHONBREAKPOINT");
        qunsetenv("GLASS105_KEEP");
    }

    }

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
