// Security batch990: Settings Privacy > Input Monitoring master.
// Input Monitoring has no portal table in kPrivacyCaps, so
// Settings enforces OFF against nothing (saved choice only); the
// shell never read customize/privacy-cap-allow-apps-to-request-
// app-input-monitoring, so with the master OFF its fn/Control/
// Option watcher still opened every readable /dev/input keyboard
// and drained global key events. Mode arg selects the scenario;
// the runner gives each a throwaway HOME.
#include "inputprivacy.h"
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
    const bool on = inputprivacy::inputMonitoringMasterOn();
    if (mode == QStringLiteral("on") || mode == QStringLiteral("unset")
        || mode == QStringLiteral("shared-on-legacy-off"))
        expect(on, "input monitoring allowed (watcher may open keyboards)");
    else
        expect(!on, "input monitoring refused (master OFF, no /dev/input)");
    std::printf("%d/%d %s\n", total - fails, total,
                fails ? "FAIL" : "ALL PASS");
    return fails ? 1 : 0;
}
