// Backend harness: Settings exportSettings fixed-path write
// (security batch341). The export always lands at
// ~/Documents/vision-settings-export.txt, a predictable name in
// a folder shared/downloaded files land in. A planted symlink
// there must never be written through (its target overwritten
// with the settings dump), a FIFO must not block the export
// forever, and a directory must refuse honestly. A normal
// export and overwriting a previous regular export still work.
// Run via tests/run-export-settings-test.sh (temp HOME).
#include "settingsbackend.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QSettings>
#include <cstdio>
#include <sys/stat.h>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static QString readFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()) : QString();
}
static void writeFile(const QString& path, const QString& text) {
    QFile f(path);
    f.open(QIODevice::WriteOnly | QIODevice::Truncate);
    f.write(text.toUtf8());
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName("glass-settings-export-test");
    const QString home = qEnvironmentVariable("HOME");
    const QString docs = home + QStringLiteral("/Documents");
    QDir().mkpath(docs);
    const QString path =
        docs + QStringLiteral("/vision-settings-export.txt");
    const QString important =
        home + QStringLiteral("/important.txt");
    writeFile(important, QStringLiteral("IMPORTANT-ORIGINAL\n"));

    // Seed a probe setting so the dump has recognisable content.
    {
        QSettings local(QStringLiteral("GlassOS"),
                        QStringLiteral("glass-settings"));
        local.setValue(QStringLiteral("batch341Probe"),
                       QStringLiteral("probe-value"));
        local.sync();
    }

    SettingsBackend b;

    // 1. Planted symlink at the fixed export name: refuse,
    //    target byte-exact, link itself left in place.
    QFile::link(important, path);
    b.exportSettings();
    check(readFile(important)
              == QStringLiteral("IMPORTANT-ORIGINAL\n"),
          "symlink: target not overwritten");
    check(QFileInfo(path).isSymLink(),
          "symlink: link left in place, not replaced");
    check(b.exportStatus().isEmpty()
              && !b.wiredError().isEmpty(),
          "symlink: honest refusal, no fake success");

    // 2. Dangling symlink: refuse, target never created.
    QFile::remove(path);
    const QString danglingTarget =
        home + QStringLiteral("/dangling-target.txt");
    QFile::link(danglingTarget, path);
    b.exportSettings();
    check(!QFileInfo::exists(danglingTarget),
          "dangling symlink: target not created");
    check(b.exportStatus().isEmpty()
              && !b.wiredError().isEmpty(),
          "dangling symlink: honest refusal");
    QFile::remove(path);

    // 3. Normal export lands as a regular file with the dump.
    b.exportSettings();
    check(QFileInfo(path).isFile()
              && !QFileInfo(path).isSymLink(),
          "normal: regular export file");
    check(readFile(path).contains(
              QStringLiteral("batch341Probe = probe-value")),
          "normal: dump contains seeded setting");
    check(b.exportStatus() == path && b.wiredError().isEmpty(),
          "normal: success status is the export path");

    // 4. Overwriting a previous regular export still works.
    writeFile(path, QStringLiteral("stale export\n"));
    b.exportSettings();
    check(readFile(path).contains(
              QStringLiteral("Vision OS settings export")),
          "overwrite: previous regular export replaced");
    check(b.exportStatus() == path,
          "overwrite: success status kept");

    // 5. Directory at the fixed name: honest refusal.
    QFile::remove(path);
    QDir().mkpath(path);
    b.exportSettings();
    check(b.exportStatus().isEmpty()
              && !b.wiredError().isEmpty(),
          "directory: honest refusal, no fake success");
    QDir(path).rmdir(path);

    // 6. FIFO at the fixed name: refuse promptly, never block
    //    in open() waiting for a reader.
    ::mkfifo(QFile::encodeName(path).constData(), 0600);
    b.exportSettings();
    check(b.exportStatus().isEmpty()
              && !b.wiredError().isEmpty(),
          "fifo: honest refusal without blocking");
    QFile::remove(path);

    std::printf("%d checks, %d failure(s)\n", checks, failures);
    return failures ? 1 : 0;
}
