// Security batch501: GLASS_SETTINGS_PROC_INPUT must be honoured
// only under GLASS_SETTINGS_TEST_HARNESS=1 for a canonical temp
// regular file; otherwise the real /proc/bus/input/devices wins.
// A leaked session env could otherwise point both Settings
// backends (and the trackpad-guard timer script) at a FIFO
// (GUI/timer hang on readAll), an unbounded device stream, or a
// spoofed device list whose names inject kcminputrc sections.
#include "procinput.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++failures;
}
static bool writeFile(const QString& p, const QByteArray& b) {
    QFile f(p);
    return f.open(QIODevice::WriteOnly) && f.write(b) == b.size();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 2;
    const QString real = QStringLiteral("/proc/bus/input/devices");
    const QByteArray fixture =
        "I: Bus=0018 Vendor=1234 Product=5678 Version=0100\n"
        "N: Name=\"Test Touchpad\"\nH: Handlers=mouse0 event5\n\n"
        "I: Bus=0003 Vendor=046d Product=c52b Version=0111\n"
        "N: Name=\"Test Mouse\"\nH: Handlers=mouse1 event6\n";
    const QString fix = tmp.path() + "/proc-input";
    check("fixture written", writeFile(fix, fixture));

    qunsetenv("GLASS_SETTINGS_TEST_HARNESS");
    qputenv("GLASS_SETTINGS_PROC_INPUT", QFile::encodeName(fix));
    check("no harness: env ignored, real proc wins",
          GlassSettingsProcInput::procInputPath() == real);
    check("no harness: devices not spoofed from fixture",
          [&] {
              for (const auto& d :
                   GlassSettingsProcInput::settingsInputDevices())
                  if (d.name.startsWith("Test ")) return false;
              return true;
          }());

    qputenv("GLASS_SETTINGS_TEST_HARNESS", "1");
    check("harness+temp regular: honoured",
          GlassSettingsProcInput::procInputPath() == fix);
    const auto devs = GlassSettingsProcInput::settingsInputDevices();
    check("harness: touchpad+mouse parsed", devs.size() == 2
          && devs[0].touchpad && devs[1].mouse
          && devs[0].section
                 == "Libinput][4660][22136][Test Touchpad");

    // FIFO under temp: must fall back, never block on open/read.
    const QString fifo = tmp.path() + "/fifo";
    check("fifo created", ::mkfifo(QFile::encodeName(fifo), 0600) == 0);
    qputenv("GLASS_SETTINGS_PROC_INPUT", QFile::encodeName(fifo));
    check("harness+FIFO: fallback to real proc",
          GlassSettingsProcInput::procInputPath() == real);

    // Symlink escaping temp to a victim file: fallback, victim exact.
    QTemporaryDir outside;
    // QTemporaryDir is also under /tmp, so use home as "outside".
    const QString victim = QDir::homePath() + "/.glass501-victim-"
        + QString::number(::getpid());
    check("victim written", writeFile(victim, "victim\n"));
    const QString link = tmp.path() + "/escape";
    ::symlink(QFile::encodeName(victim), QFile::encodeName(link));
    qputenv("GLASS_SETTINGS_PROC_INPUT", QFile::encodeName(link));
    check("harness+symlink escaping temp: fallback",
          GlassSettingsProcInput::procInputPath() == real);
    QFile vf(victim);
    check("victim byte-exact",
          vf.open(QIODevice::ReadOnly) && vf.readAll() == "victim\n");
    QFile::remove(victim);

    // INI-section injection via device name is rejected; a name
    // with brackets/control chars never reaches kcminputrc.
    const QString evil = tmp.path() + "/evil";
    check("evil fixture", writeFile(evil,
        "I: Bus=0018 Vendor=1234 Product=5678\n"
        "N: Name=\"Evil Touchpad][Plugins][overviewEnabled\"\n"
        "H: Handlers=mouse0 event5\n"));
    qputenv("GLASS_SETTINGS_PROC_INPUT", QFile::encodeName(evil));
    check("bracket-injection device rejected",
          GlassSettingsProcInput::settingsInputDevices().isEmpty());

    // Oversized fixture: bounded read, no unbounded allocation,
    // trailing valid device past the cap is not parsed.
    const QString big = tmp.path() + "/big";
    QByteArray bigBytes(400 * 1024, 'x');
    bigBytes += "\n\n" + fixture;
    check("big fixture", writeFile(big, bigBytes));
    qputenv("GLASS_SETTINGS_PROC_INPUT", QFile::encodeName(big));
    check("oversized: bounded, past-cap device absent",
          GlassSettingsProcInput::settingsInputDevices().isEmpty());

    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
