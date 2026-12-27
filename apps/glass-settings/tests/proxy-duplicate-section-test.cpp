// Security batch1160: iniGet returned the FIRST matching key and
// iniSet edited only the FIRST matching section, but KConfig (KIO,
// KWin, ...) uses the LAST entry when a key/group is defined
// multiple times in one file. A kioslaverc with a second
// [Proxy Settings] section (ProxyType=1 + httpProxy) therefore
// showed "Off" in Settings, and turning the proxy Off settled
// clean while KIO kept routing through the manual proxy.
// Drives the real SettingsBackend proxySettings/setProxyMode.
// Run via tests/run-proxy-duplicate-section-test.sh.
#include "settingsbackend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <cstdio>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static QString readAll(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()) : QString();
}
static bool writeAll(const QString& path, const QString& text) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && f.write(text.toUtf8()) == text.toUtf8().size();
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-proxy-duplicate-test");
    const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString kio = cfg + QStringLiteral("/kioslaverc");
    QDir().mkpath(cfg);
    SettingsBackend backend;
    QCoreApplication::processEvents();

    // 1. Duplicate section: KConfig last entry wins, so the
    //    effective mode is Manual, not the first section's Off.
    writeAll(kio, QStringLiteral(
        "[Proxy Settings]\nProxyType=0\n"
        "[Other]\nName=KeepMe\n"
        "[Proxy Settings]\nProxyType=1\n"
        "httpProxy=http://proxy.example.com 8080\n"));
    QVariantMap p = backend.proxySettings();
    check(p.value(QStringLiteral("mode")).toString()
              == QStringLiteral("Manual"),
          "duplicate section reads last-wins (Manual)");
    check(p.value(QStringLiteral("http")).toString()
              == QStringLiteral("proxy.example.com:8080"),
          "duplicate section http proxy is shown");

    // 2. Turning Off must remove the effective manual proxy:
    //    no ProxyType=1 may survive anywhere in the file.
    backend.setProxyMode(QStringLiteral("Off"));
    QString text = readAll(kio);
    check(!text.contains(QStringLiteral("ProxyType=1")),
          "Off leaves no surviving ProxyType=1");
    check(backend.proxySettings()
                  .value(QStringLiteral("mode")).toString()
              == QStringLiteral("Off")
              && backend.proxyError().isEmpty(),
          "Off settles clean and reads Off");
    check(text.contains(QStringLiteral("Name=KeepMe")),
          "unrelated keys survive the rewrite");

    // 3. Duplicate key in one section: last wins on read, and a
    //    write converges the file to a single entry.
    writeAll(kio, QStringLiteral(
        "[Proxy Settings]\nProxyType=0\nProxyType=1\n"
        "httpProxy=http://proxy.example.com 8080\n"));
    check(backend.proxySettings()
                  .value(QStringLiteral("mode")).toString()
              == QStringLiteral("Manual"),
          "duplicate key reads last-wins (Manual)");
    backend.setProxyMode(QStringLiteral("Off"));
    text = readAll(kio);
    check(text.count(QStringLiteral("ProxyType=")) == 1
              && text.contains(QStringLiteral("ProxyType=0")),
          "write converges duplicate keys to one Off entry");

    // 4. Normal single-section file still works both ways.
    writeAll(kio, QStringLiteral("[Proxy Settings]\nProxyType=0\n"));
    backend.setProxyMode(QStringLiteral("Manual"));
    check(backend.proxySettings()
                  .value(QStringLiteral("mode")).toString()
              == QStringLiteral("Manual")
              && backend.proxyError().isEmpty(),
          "normal file Manual settles clean");
    backend.setProxyMode(QStringLiteral("Off"));
    check(backend.proxySettings()
                  .value(QStringLiteral("mode")).toString()
              == QStringLiteral("Off")
              && backend.proxyError().isEmpty(),
          "normal file Off settles clean");

    std::printf("%d checks, %d failure(s)\n", checks, failures);
    return failures ? 1 : 0;
}
