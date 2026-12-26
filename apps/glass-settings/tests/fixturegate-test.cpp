// Batch526: Settings fixture hooks (UFW/PACMAN_LOG/UPOWER)
// honoured only under GLASS_SETTINGS_TEST_HARNESS=1 with a
// canonical temp path of the right kind; bounded reads.
#include "settingsfixturegate.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>
static int fails = 0;
static void check(const char* name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++fails;
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using namespace GlassSettingsFixture;
    const QString real = QStringLiteral("/etc/default/ufw");
    const QString work = QDir::tempPath()
        + QStringLiteral("/glass-fixturegate-%1").arg(::getpid());
    QDir().mkpath(work + QStringLiteral("/upower"));
    QFile f(work + QStringLiteral("/ufw"));
    f.open(QIODevice::WriteOnly);
    f.write("DEFAULT_INPUT_POLICY=\"DROP\"\n");
    f.close();
    ::mkfifo((work + QStringLiteral("/fifo")).toUtf8(), 0600);
    QFile::link(QStringLiteral("/etc/passwd"),
                work + QStringLiteral("/escape"));
    qputenv("GLASS_SETTINGS_UFW_DEFAULT",
            (work + QStringLiteral("/ufw")).toUtf8());
    qputenv("GLASS_SETTINGS_UPOWER_HISTORY_DIR",
            (work + QStringLiteral("/upower")).toUtf8());
    qunsetenv("GLASS_SETTINGS_TEST_HARNESS");
    check("no harness: ufw fixture refused",
          fixtureFilePath("GLASS_SETTINGS_UFW_DEFAULT", real)
              == real);
    check("no harness: upower fixture refused",
          fixtureDirPath("GLASS_SETTINGS_UPOWER_HISTORY_DIR",
                         QStringLiteral("/var/lib/upower"))
              == QStringLiteral("/var/lib/upower"));
    qputenv("GLASS_SETTINGS_TEST_HARNESS", "1");
    check("harness: temp ufw honoured",
          fixtureFilePath("GLASS_SETTINGS_UFW_DEFAULT", real)
              == QFileInfo(work + QStringLiteral("/ufw"))
                     .canonicalFilePath());
    check("harness: temp upower dir honoured",
          fixtureDirPath("GLASS_SETTINGS_UPOWER_HISTORY_DIR",
                         QStringLiteral("/var/lib/upower"))
              == QFileInfo(work + QStringLiteral("/upower"))
                     .canonicalFilePath());
    qputenv("GLASS_SETTINGS_UFW_DEFAULT",
            (work + QStringLiteral("/fifo")).toUtf8());
    check("harness: FIFO refused",
          fixtureFilePath("GLASS_SETTINGS_UFW_DEFAULT", real)
              == real);
    qputenv("GLASS_SETTINGS_UFW_DEFAULT",
            (work + QStringLiteral("/escape")).toUtf8());
    check("harness: symlink escape refused",
          fixtureFilePath("GLASS_SETTINGS_UFW_DEFAULT", real)
              == real);
    qputenv("GLASS_SETTINGS_UFW_DEFAULT", "/etc/passwd");
    check("harness: non-temp refused",
          fixtureFilePath("GLASS_SETTINGS_UFW_DEFAULT", real)
              == real);
    qputenv("GLASS_SETTINGS_UPOWER_HISTORY_DIR",
            (work + QStringLiteral("/ufw")).toUtf8());
    check("harness: file as dir refused",
          fixtureDirPath("GLASS_SETTINGS_UPOWER_HISTORY_DIR",
                         QStringLiteral("/var/lib/upower"))
              == QStringLiteral("/var/lib/upower"));
    check("bounded read caps",
          readBounded(work + QStringLiteral("/ufw"), 4).size()
              == 4);
    check("bounded tail read",
          readBounded(work + QStringLiteral("/ufw"), 5, true)
              == QByteArray("ROP\"\n"));
    QDir(work).removeRecursively();
    printf("%d failure(s)\n", fails);
    return fails ? 1 : 0;
}
