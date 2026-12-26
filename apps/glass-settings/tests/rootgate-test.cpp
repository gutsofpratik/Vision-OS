// Security batch561: GLASS_SETTINGS_*_ROOT fixture roots (and
// GLASS_SETTINGS_PROC_MOUNTS) must be inert in production.
// Without GLASS_SETTINGS_TEST_HARNESS=1 a leaked session env
// pointing at a user-writable fixture tree must not redirect
// Settings reads (here: diskEncryption via crypttab + mounts);
// with the explicit opt-in the fixture is honoured as before.
#include "settingsbackend.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <cstdio>

static int checks = 0;
static int failures = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "ok" : "FAIL",
                qPrintable(what));
    if (!ok) ++failures;
}
static void writeFile(const QString& path,
                      const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    f.open(QIODevice::WriteOnly | QIODevice::Truncate);
    f.write(data);
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-rootgate-test");
    if (argc < 2) return 2;
    const QString work = QString::fromUtf8(argv[1]);
    const QString etc = work + "/etc";
    const QString mounts = work + "/mounts";
    writeFile(etc + "/crypttab",
              "luks-root UUID=planted none luks\n");
    writeFile(mounts,
              "/dev/mapper/luks-root / ext4 rw 0 0\n");
    SettingsBackend backend;

    // Leaked env, no harness opt-in: fixture must be ignored.
    qunsetenv("GLASS_SETTINGS_TEST_HARNESS");
    qputenv("GLASS_SETTINGS_ETC_ROOT", etc.toUtf8());
    qunsetenv("GLASS_SETTINGS_PROC_MOUNTS");
    check(!backend.diskEncryption().startsWith(
              QStringLiteral("Encrypted volumes exist")),
          "no harness: planted crypttab ignored, got: "
              + backend.diskEncryption());
    qunsetenv("GLASS_SETTINGS_ETC_ROOT");
    qputenv("GLASS_SETTINGS_PROC_MOUNTS", mounts.toUtf8());
    check(!backend.diskEncryption().startsWith(
              QStringLiteral("On (root volume")),
          "no harness: planted mounts ignored, got: "
              + backend.diskEncryption());

    // Explicit opt-in: fixture honoured exactly as before.
    qputenv("GLASS_SETTINGS_TEST_HARNESS", "1");
    check(backend.diskEncryption().startsWith(
              QStringLiteral("On (root volume")),
          "harness: planted mounts honoured, got: "
              + backend.diskEncryption());
    qunsetenv("GLASS_SETTINGS_PROC_MOUNTS");
    qputenv("GLASS_SETTINGS_ETC_ROOT", etc.toUtf8());
    check(backend.diskEncryption().startsWith(
              QStringLiteral("Encrypted volumes exist")),
          "harness: planted crypttab honoured, got: "
              + backend.diskEncryption());

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
