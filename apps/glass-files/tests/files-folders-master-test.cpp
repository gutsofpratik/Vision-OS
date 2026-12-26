// Security batch985: Settings Privacy > Files and Folders master.
// Mode arg selects scenario; runner gives each a throwaway HOME.
#include "portalprivacy.h"
#include <QCoreApplication>
#include <cstdio>
static int fails = 0, total = 0;
static void expect(bool ok, const char* what) {
    ++total; if (!ok) ++fails;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString mode = argc > 1 ? QString::fromLatin1(argv[1]) : QString();
    const bool on = portalprivacy::filesAndFoldersMasterOn();
    if (mode == QStringLiteral("on") || mode == QStringLiteral("unset")
        || mode == QStringLiteral("shared-on-legacy-off"))
        expect(on, "portal request allowed");
    else
        expect(!on, "portal request refused (master OFF)");
    std::printf("%d/%d %s\n", total - fails, total,
                fails ? "FAIL" : "ALL PASS");
    return fails ? 1 : 0;
}
