// Security batch741: Settings iniSet (both backends) treated
// "exists but unreadable" exactly like "absent": it started
// from an empty line list and QSaveFile-renamed a one-key file
// over kdeglobals/kwinrc/kcminputrc/..., silently destroying
// every other key. A FIFO planted at the config path blocked
// QFile::open on the GUI thread forever, and a symlinked
// config (dotfiles) was replaced by a regular file, leaving
// the real target stale. iniRemoveKey/Section likewise
// reported success for an unreadable existing file.
// Drives the real SettingsBackend::setDoubleClickSpeed ->
// iniSet(kdeglobals) path. Run via
// tests/run-ini-write-safety-test.sh (timeout-guarded: the
// FIFO case hangs on the unfixed code).
#include "settingsbackend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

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
        "glass-settings-ini-write-safety-test");
    const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString kdeglobals = cfg + QStringLiteral("/kdeglobals");
    QDir().mkpath(cfg);
    SettingsBackend backend;
    QCoreApplication::processEvents();

    // 1. Normal existing file: other keys survive, key lands.
    writeAll(kdeglobals,
             QStringLiteral("[General]\nName=KeepMe\n[KDE]\n"
                            "DoubleClickInterval=400\n"));
    backend.setDoubleClickSpeed(0.5);
    QString text = readAll(kdeglobals);
    check(text.contains(QStringLiteral("Name=KeepMe"))
              && text.contains(
                     QStringLiteral("DoubleClickInterval=600")),
          "normal iniSet keeps other keys and writes the key");

    // 2. Unreadable existing file: refuse, file byte-identical,
    //    honest error (never a one-key clobber).
    const QString original = QStringLiteral(
        "[General]\nName=KeepMe\n[KDE]\n"
        "DoubleClickInterval=400\n");
    writeAll(kdeglobals, original);
    ::chmod(QFile::encodeName(kdeglobals).constData(), 0000);
    backend.setDoubleClickSpeed(0.5);
    ::chmod(QFile::encodeName(kdeglobals).constData(), 0644);
    check(readAll(kdeglobals) == original,
          "unreadable kdeglobals is left byte-identical");
    check(!backend.wiredError().isEmpty(),
          "unreadable kdeglobals surfaces an honest error");

    // 3. Symlinked config (dotfiles): link preserved, target
    //    updated, other keys kept.
    const QString target = cfg + QStringLiteral("/dotfiles-kdeglobals");
    writeAll(target, original);
    QFile::remove(kdeglobals);
    QFile::link(target, kdeglobals);
    backend.setDoubleClickSpeed(0.5);
    check(QFileInfo(kdeglobals).isSymLink(),
          "symlinked kdeglobals stays a symlink");
    text = readAll(target);
    check(text.contains(QStringLiteral("Name=KeepMe"))
              && text.contains(
                     QStringLiteral("DoubleClickInterval=600")),
          "symlink target receives the key, other keys kept");

    // 4. FIFO at the config path: refuse promptly (the runner
    //    timeout kills a hang), FIFO left in place, error set.
    QFile::remove(kdeglobals);
    ::mkfifo(QFile::encodeName(kdeglobals).constData(), 0644);
    backend.setDoubleClickSpeed(0.5);
    struct stat st {};
    check(::lstat(QFile::encodeName(kdeglobals).constData(), &st) == 0
              && S_ISFIFO(st.st_mode),
          "FIFO kdeglobals refused, left in place");
    check(!backend.wiredError().isEmpty(),
          "FIFO kdeglobals surfaces an honest error");
    QFile::remove(kdeglobals);

    // 5. Absent file: created with the key, no error.
    backend.setDoubleClickSpeed(0.5);
    check(readAll(kdeglobals).contains(
              QStringLiteral("DoubleClickInterval=600")),
          "absent kdeglobals is created with the key");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
