// Standalone harness for the Flatpak permissions editor core
// (src/permedit.h): toggle catalog, override argument building
// (grant/revoke forms), and effective-state parsing of
// `flatpak info --show-permissions` keyfile text incl. `!`
// removals and host-implies-home.
// Build: cmake -DGLASS_STORE_TESTS=ON .. && ctest -R permedit
#include "permedit.h"
#include <cstdio>

using namespace StorePermEdit;
static int failures = 0, checks = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++checks;                                                       \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);  \
            ++failures;                                                 \
        }                                                               \
    } while (0)

int main() {
    CHECK(toggles().size() == 10);
    CHECK(isToggleKey(QStringLiteral("network")));
    CHECK(isToggleKey(QStringLiteral("ssh-auth")));
    CHECK(!isToggleKey(QStringLiteral("banana")));
    CHECK(!isToggleKey(QString()));

    const QString app = QStringLiteral("org.example.App");
    CHECK(overrideArgs(app, QStringLiteral("network"), true)
          == QStringList({QStringLiteral("override"), QStringLiteral("--user"),
                          QStringLiteral("--share=network"), app}));
    CHECK(overrideArgs(app, QStringLiteral("network"), false).at(2)
          == QStringLiteral("--unshare=network"));
    CHECK(overrideArgs(app, QStringLiteral("home"), true).at(2)
          == QStringLiteral("--filesystem=home"));
    CHECK(overrideArgs(app, QStringLiteral("home"), false).at(2)
          == QStringLiteral("--nofilesystem=home"));
    CHECK(overrideArgs(app, QStringLiteral("host"), false).at(2)
          == QStringLiteral("--nofilesystem=host"));
    CHECK(overrideArgs(app, QStringLiteral("devices-all"), true).at(2)
          == QStringLiteral("--device=all"));
    CHECK(overrideArgs(app, QStringLiteral("devices-all"), false).at(2)
          == QStringLiteral("--nodevice=all"));
    CHECK(overrideArgs(app, QStringLiteral("x11"), true).at(2)
          == QStringLiteral("--socket=x11"));
    CHECK(overrideArgs(app, QStringLiteral("session-bus"), false).at(2)
          == QStringLiteral("--nosocket=session-bus"));
    CHECK(overrideArgs(app, QStringLiteral("banana"), true).isEmpty());

    const QString declared = QStringLiteral(
        "[Application]\nname=org.example.App\n"
        "[Context]\nshared=network;ipc;\n"
        "sockets=wayland;pulseaudio;fallback-x11;\n"
        "devices=dri;\nfilesystems=xdg-documents:ro;\n");
    CHECK(effectiveState(declared, QStringLiteral("network")));
    CHECK(effectiveState(declared, QStringLiteral("wayland")));
    CHECK(effectiveState(declared, QStringLiteral("pulseaudio")));
    CHECK(!effectiveState(declared, QStringLiteral("x11")));
    CHECK(!effectiveState(declared, QStringLiteral("home")));
    CHECK(!effectiveState(declared, QStringLiteral("host")));
    CHECK(!effectiveState(declared, QStringLiteral("devices-all")));
    CHECK(!effectiveState(declared, QStringLiteral("session-bus")));

    // Overrides applied: removals win, grants appear, host implies home.
    const QString overridden = QStringLiteral(
        "[Context]\nshared=!network;\nsockets=wayland;!pulseaudio;x11;\n"
        "devices=all;\nfilesystems=host;\n");
    CHECK(!effectiveState(overridden, QStringLiteral("network")));
    CHECK(!effectiveState(overridden, QStringLiteral("pulseaudio")));
    CHECK(effectiveState(overridden, QStringLiteral("x11")));
    CHECK(effectiveState(overridden, QStringLiteral("devices-all")));
    CHECK(effectiveState(overridden, QStringLiteral("host")));
    CHECK(effectiveState(overridden, QStringLiteral("home")));

    // Read-only home is still an open door; other sections ignored.
    CHECK(effectiveState(QStringLiteral("[Context]\nfilesystems=home:ro;\n"),
                         QStringLiteral("home")));
    CHECK(!effectiveState(
        QStringLiteral("[Environment]\nshared=network\n"),
        QStringLiteral("network")));
    CHECK(!effectiveState(QString(), QStringLiteral("network")));
    // Later entry wins within one list.
    CHECK(!effectiveState(
        QStringLiteral("[Context]\nshared=network;!network;\n"),
        QStringLiteral("network")));
    CHECK(effectiveState(
        QStringLiteral("[Context]\nshared=!network;network;\n"),
        QStringLiteral("network")));

    // batch548: host implies home, tracked separately -- revoking
    // only one of home/host never reads the home door OFF while
    // the other still grants it.
    auto fs = [](const char* entries) {
        return QStringLiteral("[Context]\nfilesystems=")
            + QString::fromLatin1(entries) + QStringLiteral(";\n");
    };
    CHECK(effectiveState(fs("host;!home"), QStringLiteral("home")));
    CHECK(effectiveState(fs("host;!home"), QStringLiteral("host")));
    CHECK(effectiveState(fs("home;host;!host"), QStringLiteral("home")));
    CHECK(!effectiveState(fs("home;host;!host"), QStringLiteral("host")));
    CHECK(!effectiveState(fs("host;!host;!home"), QStringLiteral("home")));
    CHECK(!effectiveState(fs("host;!host;!home"), QStringLiteral("host")));
    CHECK(effectiveState(fs("!home;host"), QStringLiteral("home")));
    CHECK(effectiveState(fs("host;!home;home"), QStringLiteral("home")));
    CHECK(!effectiveState(fs("home;!home"), QStringLiteral("home")));
    CHECK(effectiveState(fs("!host;home"), QStringLiteral("home")));
    CHECK(!effectiveState(fs("!host;home"), QStringLiteral("host")));
    CHECK(effectiveState(fs("host:ro;!home"), QStringLiteral("home")));
    CHECK(effectiveState(fs("home:rw;!host"), QStringLiteral("home")));
    CHECK(!effectiveState(fs("xdg-documents;!home"),
                          QStringLiteral("home")));
    CHECK(effectiveState(fs("host"), QStringLiteral("home")));
    CHECK(!effectiveState(fs("home"), QStringLiteral("host")));
    // Split across repeated filesystems lines, later line wins
    // per entry, implication still applies.
    CHECK(effectiveState(
        QStringLiteral("[Context]\nfilesystems=host;\n"
                       "filesystems=!home;\n"),
        QStringLiteral("home")));
    CHECK(!effectiveState(
        QStringLiteral("[Context]\nfilesystems=host;home;\n"
                       "filesystems=!host;!home;\n"),
        QStringLiteral("home")));
    // Unknown keys never read a same-named socket entry.
    CHECK(!effectiveState(QStringLiteral("[Context]\nsockets=banana;\n"),
                          QStringLiteral("banana")));
    CHECK(!effectiveState(declared, QString()));
    CHECK(!effectiveState(declared, QStringLiteral("ipc")));


    // batch1083: "~" is Flatpak's documented alias for the whole
    // home directory (since 1.10), and "~/"/"home/" name the same
    // directory. A package declaring any of them has the home
    // door open, and revoking only the "home" spelling must not
    // read (or leave) it closed while the alias grant stands.
    CHECK(effectiveState(fs("~"), QStringLiteral("home")));
    CHECK(effectiveState(fs("~/"), QStringLiteral("home")));
    CHECK(effectiveState(fs("home/"), QStringLiteral("home")));
    CHECK(effectiveState(fs("~:ro"), QStringLiteral("home")));
    CHECK(effectiveState(fs("~/;!home"), QStringLiteral("home")));
    CHECK(effectiveState(fs("home;!~"), QStringLiteral("home")));
    CHECK(!effectiveState(fs("~;!~"), QStringLiteral("home")));
    // Each spelling is its own entry: removing one alias does
    // not remove another spelling's grant.
    CHECK(effectiveState(fs("~/;!~"), QStringLiteral("home")));
    CHECK(effectiveState(fs("home;!home/"), QStringLiteral("home")));
    CHECK(!effectiveState(fs("~/Documents"), QStringLiteral("home")));
    CHECK(!effectiveState(fs("home/Documents"),
                          QStringLiteral("home")));
    CHECK(!effectiveState(fs("~"), QStringLiteral("host")));
    // Turning home OFF must revoke every spelling, or the sheet
    // re-reads ON forever and the door cannot be closed here.
    const QStringList homeOff =
        overrideArgs(app, QStringLiteral("home"), false);
    CHECK(homeOff.contains(QStringLiteral("--nofilesystem=home")));
    CHECK(homeOff.contains(QStringLiteral("--nofilesystem=~")));
    CHECK(homeOff.contains(QStringLiteral("--nofilesystem=~/")));
    CHECK(homeOff.contains(QStringLiteral("--nofilesystem=home/")));
    CHECK(homeOff.last() == app);

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
