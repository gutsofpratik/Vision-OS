// Backend harness: app-source SigLevel honesty. A per-repository
// SigLevel overrides [options] in pacman, so while [visionos]
// stays Optional (Vision packages unsigned) the label must name
// the Vision repo exempt instead of claiming plain "Store only";
// setAppSource must not flip [visionos] before signed packages
// exist; and the /tmp fake-pkexec fallback must refuse to run
// without the explicit GLASS_SETTINGS_TEST_HARNESS=1 opt-in.
// Fixture etc root via GLASS_SETTINGS_ETC_ROOT, fake pkexec in
// PATH. Run via tests/run-app-source-siglevel-test.sh.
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
// Pump the event loop until pred() or ~5 s pass.
template <typename Pred> static bool waitFor(Pred pred) {
    for (int i = 0; i < 100 && !pred(); ++i) {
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
        "glass-settings-app-source-test");
    const QString etc =
        qEnvironmentVariable("GLASS_SETTINGS_ETC_ROOT");
    const QString conf = etc + "/pacman.conf";
    SettingsBackend backend;

    // Shipped shape: global Required, [visionos] Optional.
    writeFile(conf,
              "[options]\nSigLevel = Required DatabaseOptional\n"
              "LocalFileSigLevel = Optional\n"
              "[core]\nInclude = /etc/pacman.d/mirrorlist\n"
              "[visionos]\nSigLevel = Optional\n"
              "Server = https://example.invalid/$arch\n");
    backend.refreshSecurityExtras();
    check(waitFor([&] {
              return backend.appSource()
                  == QStringLiteral(
                         "Store & known developers "
                         "(Vision repo exempt)");
          }),
          "global Required + visionos Optional reads exempt, "
          "not plain Store & known developers: "
          + backend.appSource());

    // Without the harness opt-in, the /tmp fake pkexec in PATH
    // must never run: the write is refused, file untouched.
    qunsetenv("GLASS_SETTINGS_TEST_HARNESS");
    backend.setAppSource(QStringLiteral("Store only"));
    check(waitFor([&] { return !backend.wiredError().isEmpty(); }),
          "no harness flag: /tmp pkexec refused ("
          + backend.wiredError() + ")");
    check(readFile(conf).contains(
              "SigLevel = Required DatabaseOptional"),
          "no harness flag: pacman.conf unchanged");

    // With the explicit opt-in the fake pkexec runs: [options]
    // becomes Required TrustedOnly, [visionos] stays Optional
    // (not flipped before signed Vision packages exist), the
    // label stays qualified and the exemption is disclosed.
    qputenv("GLASS_SETTINGS_TEST_HARNESS", "1");
    backend.setAppSource(QStringLiteral("Store only"));
    check(waitFor([&] {
              return backend.appSource()
                  == QStringLiteral(
                         "Store only (Vision repo exempt)");
          }),
          "Store only + visionos Optional reads qualified: "
          + backend.appSource());
    const QString after = readFile(conf);
    check(after.contains("SigLevel = Required TrustedOnly"),
          "[options] SigLevel set to Required TrustedOnly");
    check(after.contains("[visionos]\nSigLevel = Optional"),
          "[visionos] SigLevel left Optional (unsigned repo "
          "not flipped)");
    // Disclosure lands in the same re-read that clears busy,
    // after appSource itself updates: wait for it.
    const bool disclosed = waitFor([&] {
        return backend.wiredError().contains(
            QStringLiteral("not signature-checked"));
    });
    check(disclosed,
          "exemption disclosed after set: "
          + backend.wiredError());

    // Once the repository itself requires trusted signatures,
    // the plain label is earned again.
    writeFile(conf,
              "[options]\nSigLevel = Required TrustedOnly\n"
              "[visionos]\n"
              "SigLevel = Required TrustedOnly\n");
    backend.refreshSecurityExtras();
    check(waitFor([&] {
              return backend.appSource()
                  == QStringLiteral("Store only");
          }),
          "visionos Required TrustedOnly reads plain "
          "Store only: " + backend.appSource());

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
