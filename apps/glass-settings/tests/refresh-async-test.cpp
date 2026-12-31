// Backend harness: async refresh (pane-select path).
// Dec 20 2026 (Pratik, VMware): "Settings select karne par
// lag/crash." Root cause: PersonalInput.refresh() ran readAll()
// synchronously on the UI thread on every pane select -- ~17
// subprocess probes (systemctl/busctl/nmcli/avahi-browse/
// bluetoothctl/efibootmgr/firewall-cmd, 3-5 s timeouts each).
// refresh() must now return immediately, coalesce repeat calls,
// and deliver the re-read state via changed() when the worker
// snapshot lands. Run via tests/run-refresh-async-test.sh.
#include "personalinputbackend.h"
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QGuiApplication>
#include <QTimer>
#include <cstdio>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool writeKwinrc(const QString& cfg, bool magicLamp) {
    QDir().mkpath(cfg);
    QFile f(cfg + QStringLiteral("/kwinrc"));
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write("[Plugins]\nmagiclampEnabled=");
    f.write(magicLamp ? "true\n" : "false\n");
    f.write("minimizeanimationEnabled=true\n");
    return true;
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-refresh-async-test");
    const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME");

    writeKwinrc(cfg, true);
    PersonalInputBackend b(nullptr);
    check(b.minimiseEffect() == QStringLiteral("Genie"),
          "ctor: magic lamp reads Genie");

    // External change, then refresh: the call itself must not
    // block on the subprocess probes (old code froze the UI
    // thread here for seconds), and the new value must arrive
    // via changed().
    writeKwinrc(cfg, false);
    QElapsedTimer t;
    t.start();
    b.refresh();
    const qint64 callMs = t.elapsed();
    std::printf("refresh() call took %lld ms\n",
                (long long)callMs);
    check(callMs < 500, "refresh() returns immediately (<500 ms)");

    // Repeat calls while in flight coalesce, never block.
    t.restart();
    b.refresh();
    b.refresh();
    check(t.elapsed() < 500,
          "coalesced refresh() also returns immediately");

    QEventLoop loop;
    bool changed = false;
    QObject::connect(&b, &PersonalInputBackend::changed, &loop,
                     [&] {
                         if (b.minimiseEffect()
                             == QStringLiteral("Scale")) {
                             changed = true;
                             loop.quit();
                         }
                     });
    QTimer::singleShot(60000, &loop, &QEventLoop::quit);
    t.restart();
    loop.exec();
    std::printf("snapshot landed after %lld ms\n",
                (long long)t.elapsed());
    check(changed, "changed() delivers re-read state (Scale)");
    check(b.minimiseEffect() == QStringLiteral("Scale"),
          "property reflects worker snapshot");

    std::printf("%d/%d checks passed\n", checks - failures,
                checks);
    return failures == 0 ? 0 : 1;
}
