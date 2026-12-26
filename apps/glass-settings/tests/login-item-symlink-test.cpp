// Backend harness (security batch626): login-item writes must
// never follow a planted symlink out of ~/.config/autostart.
// addLoginItem used QFile::exists (blind to a dangling link)
// plus a truncating write, so a dangling autostart link created
// its target elsewhere; setLoginItemEnabled truncated through
// a link to an existing file; removeLoginItem could not remove
// a dangling link at all. The fix replaces the autostart entry
// itself atomically and leaves every link target byte-exact.
// Run via tests/run-login-item-symlink-test.sh.
#include "settingsbackend.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <cstdio>
#include <unistd.h>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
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
        "glass-settings-login-item-symlink-test");
    const QString data = qEnvironmentVariable("XDG_DATA_HOME");
    const QString config = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString home = qEnvironmentVariable("HOME");
    const QString autostart = config + "/autostart";
    const QString appId = "org.example.LoginTest.desktop";
    check(writeFile(data + "/applications/" + appId,
                    "[Desktop Entry]\nType=Application\n"
                    "Name=Login Test\nExec=/bin/true\n"),
          "fixture application desktop entry");

    SettingsBackend backend;
    QCoreApplication::processEvents();

    // Add: a dangling autostart link must be replaced by the
    // real entry; its target must not be created.
    const QString addVictim = home + "/add-victim.txt";
    check(makeLink(addVictim, autostart + "/" + appId),
          "fixture dangling add link");
    backend.addLoginItem(appId);
    check(!QFileInfo::exists(addVictim),
          "add: dangling link target not created");
    check(!QFileInfo(autostart + "/" + appId).isSymLink()
              && readFile(autostart + "/" + appId)
                     .contains("Name=Login Test"),
          "add: autostart entry is a regular desktop file");
    check(backend.loginError().isEmpty(),
          "add: no error (" + backend.loginError() + ")");

    // Toggle: a link to an existing file must be replaced by an
    // updated copy; the target stays byte-exact.
    const QString toggleVictim = home + "/toggle-victim.txt";
    const QByteArray victimBody =
        "[Desktop Entry]\nType=Application\nName=Victim\n"
        "Exec=/bin/false\n";
    check(writeFile(toggleVictim, victimBody), "fixture toggle victim");
    QFile::remove(autostart + "/" + appId);
    check(makeLink(toggleVictim, autostart + "/" + appId),
          "fixture toggle link");
    backend.setLoginItemEnabled(appId, false);
    check(readFile(toggleVictim) == victimBody,
          "toggle: link target byte-exact");
    check(!QFileInfo(autostart + "/" + appId).isSymLink()
              && readFile(autostart + "/" + appId)
                     .contains("Hidden=true"),
          "toggle: autostart entry replaced and disabled");
    check(backend.loginError().isEmpty(),
          "toggle: no error (" + backend.loginError() + ")");

    // Normal toggle back on still works on the regular file.
    backend.setLoginItemEnabled(appId, true);
    check(readFile(autostart + "/" + appId).contains("Hidden=false")
              && backend.loginError().isEmpty(),
          "toggle: regular entry re-enabled");

    // Remove: a dangling link is a real autostart entry and
    // must be removable; its target must not be created.
    const QString removeVictim = home + "/remove-victim.txt";
    QFile::remove(autostart + "/" + appId);
    check(makeLink(removeVictim, autostart + "/" + appId),
          "fixture dangling remove link");
    backend.removeLoginItem(appId);
    check(!QFileInfo(autostart + "/" + appId).isSymLink()
              && !QFileInfo::exists(autostart + "/" + appId),
          "remove: dangling link removed");
    check(!QFileInfo::exists(removeVictim),
          "remove: link target not created");
    check(backend.loginError().isEmpty(),
          "remove: no error (" + backend.loginError() + ")");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
