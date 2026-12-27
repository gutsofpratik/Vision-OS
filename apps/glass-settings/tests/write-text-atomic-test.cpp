// Backend harness (security batch1165): Settings' central
// writeTextFile must never write through a planted symlink.
// It backs 21 call sites (systemd user units, helper scripts,
// ini configs, xdg-terminals.list, Screen Time, wayvnc conf)
// and used a bare QFile WriteOnly|Truncate: a symlink at e.g.
// ~/.config/systemd/user/glass-inhibit-sleep.service was
// followed and its target overwritten when the user merely
// toggled Prevent automatic sleeping, a dangling link created
// its target, and a FIFO entry blocked the toggle in open().
// The fix writes via QSaveFile (rename replaces the entry
// itself), size-checked, preserving an existing regular
// file's permissions. Run via run-write-text-atomic-test.sh.
#include "settingsbackend.h"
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
static bool writeFile(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && f.write(data) == data.size();
}
static QByteArray readFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static bool makeLink(const QString& target, const QString& path) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    return ::symlink(target.toUtf8().constData(),
                     path.toUtf8().constData()) == 0;
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-write-text-atomic-test");
    const QString config = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString home = qEnvironmentVariable("HOME");
    const QString unit = config
        + "/systemd/user/glass-inhibit-sleep.service";

    SettingsBackend backend;
    QCoreApplication::processEvents();

    // Live symlink: target byte-exact, entry becomes the unit.
    const QString victim = home + "/victim.txt";
    const QByteArray victimBody = "do not overwrite\n";
    check(writeFile(victim, victimBody), "fixture victim");
    check(makeLink(victim, unit), "fixture live unit symlink");
    backend.setPreventSleep(true);
    check(readFile(victim) == victimBody,
          "live link: target not overwritten");
    check(!QFileInfo(unit).isSymLink() && QFileInfo(unit).isFile(),
          "live link: unit entry is a regular unit file");
    check(readFile(unit).contains("[Service]"),
          "live link: unit content written at the entry");

    // Dangling symlink: target not created.
    QFile::remove(unit);
    const QString danglingVictim = home + "/dangling-victim.txt";
    check(makeLink(danglingVictim, unit), "fixture dangling link");
    backend.setPreventSleep(true);
    check(!QFileInfo::exists(danglingVictim),
          "dangling link: target not created");
    check(!QFileInfo(unit).isSymLink()
              && readFile(unit).contains("[Service]"),
          "dangling link: unit entry is a regular unit file");

    // Normal overwrite preserves an existing file's mode.
    check(QFile::setPermissions(unit, QFileDevice::ReadOwner
                                          | QFileDevice::WriteOwner),
          "fixture unit mode 0600");
    backend.setPreventSleep(true);
    struct stat st {};
    check(::stat(unit.toUtf8().constData(), &st) == 0
              && (st.st_mode & 0777) == 0600,
          "overwrite: existing 0600 mode preserved");
    check(readFile(unit).contains("[Service]"),
          "overwrite: unit content still written");

    // FIFO entry: replaced, never opened (red blocks here).
    QFile::remove(unit);
    check(::mkfifo(unit.toUtf8().constData(), 0600) == 0,
          "fixture FIFO unit entry");
    backend.setPreventSleep(true);
    check(QFileInfo(unit).isFile() && !QFileInfo(unit).isSymLink()
              && readFile(unit).contains("[Service]"),
          "FIFO: entry replaced by regular unit file");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
