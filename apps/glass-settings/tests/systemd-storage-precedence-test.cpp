// Backend harness: security batch1140. The crash-report and
// journal-storage readers grouped systemd drop-ins by directory
// (/usr/lib, then /run, then /etc, last wins), but systemd sorts
// drop-ins lexicographically by filename regardless of directory
// (a same-named file in a stronger directory masks the weaker
// one), reads the vendor main file when no /etc main exists, and
// honours Storage= only inside [Coredump]/[Journal]. So a vendor
// 99-*.conf Storage=external overrode Settings' own
// /etc 49-vision-*.conf Storage=none in reality while the row
// settled OFF -- crash dumps kept being retained after the user
// turned retention off. Fixture roots via
// tests/run-systemd-storage-precedence-test.sh.
// Run via tests/run-systemd-storage-precedence-test.sh.
#include "settingsbackend.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <cstdio>

static int checks = 0;
static int failures = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL",
                qPrintable(what));
    if (!ok) ++failures;
}
static void writeFile(const QString& path, const QString& text) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    f.open(QIODevice::WriteOnly | QIODevice::Truncate);
    f.write(text.toUtf8());
}
static void clearTree(const QString& root) {
    QDir(root).removeRecursively();
    QDir().mkpath(root);
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-systemd-storage-test");
    if (argc < 2) return 2;
    const QString work = QString::fromUtf8(argv[1]);
    const QString etc = work + "/etc";
    const QString run = work + "/run";
    const QString usrlib = work + "/usrlib";
    qputenv("GLASS_SETTINGS_TEST_HARNESS", "1");
    qputenv("GLASS_SETTINGS_ETC_ROOT", etc.toUtf8());
    qputenv("GLASS_SETTINGS_RUN_ROOT", run.toUtf8());
    qputenv("GLASS_SETTINGS_USRLIB_ROOT", usrlib.toUtf8());
    SettingsBackend backend;
    auto refresh = [&] { backend.refreshSecurityExtras(); };
    auto reset = [&] {
        clearTree(etc); clearTree(run); clearTree(usrlib);
    };

    // Vendor drop-in sorting after Settings' /etc drop-in wins
    // in systemd, so retention is really ON; the row must not
    // settle OFF.
    reset();
    writeFile(etc + "/systemd/coredump.conf.d/"
                    "49-vision-crash-reports.conf",
              "[Coredump]\nStorage=none\n");
    writeFile(usrlib + "/systemd/coredump.conf.d/99-vendor.conf",
              "[Coredump]\nStorage=external\n");
    refresh();
    check(backend.crashReportsKnown() && backend.crashReports(),
          "vendor 99 external beats etc 49 none: crash ON");

    // Same shape for the journal picker.
    reset();
    writeFile(etc + "/systemd/journald.conf.d/"
                    "49-vision-journal-storage.conf",
              "[Journal]\nStorage=persistent\n");
    writeFile(usrlib + "/systemd/journald.conf.d/99-vendor.conf",
              "[Journal]\nStorage=volatile\n");
    refresh();
    check(backend.journalStorage() == QStringLiteral("Volatile"),
          "vendor 99 volatile beats etc 49 persistent, got: "
              + backend.journalStorage());

    // /run drop-in sorting after the /etc one also wins.
    reset();
    writeFile(etc + "/systemd/coredump.conf.d/"
                    "49-vision-crash-reports.conf",
              "[Coredump]\nStorage=none\n");
    writeFile(run + "/systemd/coredump.conf.d/60-runtime.conf",
              "[Coredump]\nStorage=external\n");
    refresh();
    check(backend.crashReports(),
          "run 60 external beats etc 49 none: crash ON");

    // Same basename: the stronger directory masks the weaker.
    reset();
    writeFile(etc + "/systemd/coredump.conf.d/50-mask.conf",
              "[Coredump]\nStorage=none\n");
    writeFile(usrlib + "/systemd/coredump.conf.d/50-mask.conf",
              "[Coredump]\nStorage=external\n");
    refresh();
    check(!backend.crashReports(),
          "etc 50-mask masks usrlib 50-mask: crash OFF");

    // Vendor main file counts when no /etc main exists.
    reset();
    writeFile(usrlib + "/systemd/coredump.conf",
              "[Coredump]\nStorage=none\n");
    refresh();
    check(!backend.crashReports(),
          "vendor main Storage=none: crash OFF");

    // /etc main masks the vendor main entirely.
    reset();
    writeFile(etc + "/systemd/coredump.conf",
              "[Coredump]\n#Storage=none\n");
    writeFile(usrlib + "/systemd/coredump.conf",
              "[Coredump]\nStorage=none\n");
    refresh();
    check(backend.crashReports(),
          "etc main masks vendor main: crash ON (default)");

    // Storage= outside the honoured section is ignored.
    reset();
    writeFile(etc + "/systemd/coredump.conf.d/50-other.conf",
              "[Other]\nStorage=none\n");
    refresh();
    check(backend.crashReports(),
          "Storage=none under [Other] ignored: crash ON");

    // Settings' own (new) 99 drop-in beats a vendor 50.
    reset();
    writeFile(etc + "/systemd/coredump.conf.d/"
                    "99-vision-crash-reports.conf",
              "[Coredump]\nStorage=none\n");
    writeFile(usrlib + "/systemd/coredump.conf.d/50-vendor.conf",
              "[Coredump]\nStorage=external\n");
    refresh();
    check(!backend.crashReports(),
          "etc 99-vision none beats vendor 50: crash OFF");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
