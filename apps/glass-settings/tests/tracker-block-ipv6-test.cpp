// Security batch1130: Limit IP address tracking (tracker block)
// wrote only IPv4 0.0.0.0 entries into /etc/hosts. On a
// dual-stack network a tracker domain still resolves over
// IPv6 (AAAA from DNS, no hosts entry to override it), so the
// toggle settled ON clean while trackers stayed reachable
// over IPv6. The block must carry both families, and a
// legacy IPv4-only block must not read as fully ON.
#include "settingsbackend.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QThread>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QString readAll(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    return QString::fromUtf8(f.readAll());
}
static void writeAll(const QString& path, const QString& text) {
    QFile f(path);
    f.open(QIODevice::WriteOnly | QIODevice::Truncate);
    f.write(text.toUtf8());
}
// setTrackerBlock settles asynchronously through pkexec; wait
// for the wired/network error + state to stop changing.
static void settle(SettingsBackend& b, bool want) {
    QElapsedTimer t; t.start();
    while (t.elapsed() < 15000) {
        QCoreApplication::processEvents();
        if (!b.wiredBusy() && b.trackerBlockKnown()
            && b.trackerBlock() == want
            && b.wiredError().isEmpty())
            return;
        QThread::msleep(10);
    }
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-tracker-block-ipv6-test");
    const QString etc =
        qEnvironmentVariable("GLASS_SETTINGS_ETC_ROOT");
    const QString hosts = etc + QStringLiteral("/hosts");
    QDir().mkpath(etc);

    // Legacy block exactly as the old setter wrote it: marker
    // plus IPv4 entries only.
    writeAll(hosts,
             QStringLiteral("127.0.0.1 localhost\n"
                            "# vision-tracker-block begin\n"
                            "0.0.0.0 doubleclick.net\n"
                            "0.0.0.0 google-analytics.com\n"
                            "# vision-tracker-block end\n"));
    SettingsBackend b;
    b.refreshSecurityExtras();
    check(b.trackerBlockKnown(),
          "legacy IPv4-only block: state known");
    check(!b.trackerBlock(),
          "legacy IPv4-only block: does not read ON "
          "(IPv6 still resolves trackers)");

    // Turning ON rewrites the block with both families for
    // every curated domain and settles ON with no error.
    b.setTrackerBlock(true);
    settle(b, true);
    const QString on = readAll(hosts);
    check(b.trackerBlock() && b.wiredError().isEmpty(),
          "turn ON: settles ON, no error ("
          + b.wiredError() + ")");
    check(on.contains(QStringLiteral("0.0.0.0 doubleclick.net")),
          "turn ON: IPv4 entry present");
    check(on.contains(QStringLiteral(":: doubleclick.net")),
          "turn ON: IPv6 entry present");
    check(on.contains(
              QStringLiteral(":: www.google-analytics.com")),
          "turn ON: IPv6 entry for every domain (spot check)");
    check(on.contains(QStringLiteral("127.0.0.1 localhost")),
          "turn ON: unrelated hosts lines preserved");
    check(on.count(QStringLiteral("# vision-tracker-block begin"))
              == 1,
          "turn ON: exactly one managed block");

    // Re-read from disk agrees.
    b.refreshSecurityExtras();
    check(b.trackerBlockKnown() && b.trackerBlock(),
          "re-read: dual-stack block reads ON");

    // Turning OFF removes the whole block, both families.
    b.setTrackerBlock(false);
    settle(b, false);
    const QString off = readAll(hosts);
    check(!b.trackerBlock() && b.wiredError().isEmpty(),
          "turn OFF: settles OFF, no error ("
          + b.wiredError() + ")");
    check(!off.contains(QStringLiteral("vision-tracker-block"))
              && !off.contains(QStringLiteral("doubleclick.net")),
          "turn OFF: block and entries gone");
    check(off.contains(QStringLiteral("127.0.0.1 localhost")),
          "turn OFF: unrelated hosts lines preserved");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
