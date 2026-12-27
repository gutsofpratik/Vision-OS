// Backend harness: Stealth mode / Lockdown ping honesty
// (security batch1105). The rows promise "Do not respond to
// ping probes", but Settings wrote and read only the IPv4
// sysctl net.ipv4.icmp_echo_ignore_all: with stealth ON the
// computer still answered ICMPv6 echo requests on every IPv6
// address, and the read settled clean ON because it never
// looked at net.ipv6.icmp.echo_ignore_all. Lockdown's stealth
// half shared the same IPv4-only write/read. Fixture proc/etc/
// sys roots via GLASS_SETTINGS_*_ROOT, fake pkexec in PATH
// (refuses any script still naming the real /proc or /etc).
// Run via tests/run-stealth-ipv6-test.sh.
#include "settingsbackend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QThread>
#include <cstdio>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static void writeFile(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(data);
}
static QString readFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()) : QString();
}
template <typename Pred> static bool waitFor(Pred pred) {
    for (int i = 0; i < 600 && !pred(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(50);
    }
    QCoreApplication::processEvents();
    return pred();
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-stealth-ipv6-test");
    qputenv("GLASS_SETTINGS_TEST_HARNESS", "1");
    const QString proc =
        qEnvironmentVariable("GLASS_SETTINGS_PROC_ROOT");
    const QString etc =
        qEnvironmentVariable("GLASS_SETTINGS_ETC_ROOT");
    const QString v4 = proc + "/sys/net/ipv4/icmp_echo_ignore_all";
    const QString v6 = proc + "/sys/net/ipv6/icmp/echo_ignore_all";
    const QString conf = etc + "/sysctl.d/99-vision-stealth.conf";
    SettingsBackend backend;
    auto waitFirewallIdle = [&] {
        return waitFor([&] { return !backend.firewallBusy(); });
    };
    auto waitWiredIdle = [&] {
        return waitFor([&] { return !backend.wiredBusy(); });
    };

    // IPv4 ignored, IPv6 still answering: stealth is NOT on,
    // however the v4 sysctl reads.
    writeFile(v4, "1\n");
    writeFile(v6, "0\n");
    backend.refreshFirewall();
    check(waitFirewallIdle() && backend.stealthKnown()
              && !backend.stealthEnabled(),
          "v4=1 v6=0 reads stealth off, not on");

    // Both ignored: stealth on.
    writeFile(v6, "1\n");
    backend.refreshFirewall();
    check(waitFirewallIdle() && backend.stealthKnown()
              && backend.stealthEnabled(),
          "v4=1 v6=1 reads stealth on");

    // IPv6 disabled (no sysctl node): v4 alone decides, and
    // the state stays known instead of unknown.
    QFile::remove(v6);
    backend.refreshFirewall();
    check(waitFirewallIdle() && backend.stealthKnown()
              && backend.stealthEnabled(),
          "v6 node absent: v4=1 reads stealth on, known");

    // Turning stealth on writes BOTH live sysctls and
    // persists both, then settles clean.
    writeFile(v4, "0\n");
    writeFile(v6, "0\n");
    backend.setStealthMode(true);
    check(waitFor([&] {
              return !backend.firewallBusy()
                  && backend.stealthEnabled()
                  && backend.firewallError().isEmpty();
          }),
          "stealth on settles clean: "
              + backend.firewallError());
    check(readFile(v4).trimmed() == QStringLiteral("1"),
          "stealth on writes IPv4 sysctl");
    check(readFile(v6).trimmed() == QStringLiteral("1"),
          "stealth on writes IPv6 sysctl");
    check(readFile(conf).contains(
              QStringLiteral("net.ipv4.icmp_echo_ignore_all = 1"))
              && readFile(conf).contains(QStringLiteral(
                     "net.ipv6.icmp.echo_ignore_all = 1")),
          "stealth on persists both families: "
              + readFile(conf));

    // Turning it off restores replies on both families.
    backend.setStealthMode(false);
    check(waitFor([&] {
              return !backend.firewallBusy()
                  && !backend.stealthEnabled()
                  && backend.firewallError().isEmpty();
          }),
          "stealth off settles clean: "
              + backend.firewallError());
    check(readFile(v4).trimmed() == QStringLiteral("0")
              && readFile(v6).trimmed() == QStringLiteral("0"),
          "stealth off restores both families");
    check(readFile(conf).contains(
              QStringLiteral("net.ipv6.icmp.echo_ignore_all = 0")),
          "stealth off persists IPv6 = 0");

    // Lockdown's stealth half is the same composite: on
    // writes both families, off restores both. No USB buses
    // in the fixture sys root, so USB half is vacuously met.
    waitWiredIdle();
    backend.setLockdown(true);
    check(waitFor([&] {
              return !backend.wiredBusy() && backend.lockdown()
                  && backend.wiredError().isEmpty();
          }),
          "lockdown on settles clean: "
              + backend.wiredError());
    check(readFile(v4).trimmed() == QStringLiteral("1")
              && readFile(v6).trimmed() == QStringLiteral("1"),
          "lockdown on writes both families");
    waitWiredIdle();
    backend.setLockdown(false);
    check(waitFor([&] {
              return !backend.wiredBusy() && !backend.lockdown()
                  && backend.wiredError().isEmpty();
          }),
          "lockdown off settles clean: "
              + backend.wiredError());
    check(readFile(v4).trimmed() == QStringLiteral("0")
              && readFile(v6).trimmed() == QStringLiteral("0"),
          "lockdown off restores both families");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
