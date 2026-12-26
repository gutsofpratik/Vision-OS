// Store QA env-hook gate harness (security batch491).
// Mode from argv[1]: "inert" (production stand-in: minimal
// platform, no harness opt-in -- every QA var must read empty),
// "harness" (GLASS_STORE_TEST_HARNESS=1 -- values pass through),
// "offscreen" (QT_QPA_PLATFORM=offscreen screenshot QA -- values
// pass through). The runner sets all five QA vars in every mode.
#include <QGuiApplication>
#include <cstdio>
#include "storeqa.h"

static int failures = 0;
static void check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++failures;
}
int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    const QString mode = argc > 1 ? QString::fromUtf8(argv[1])
                                  : QStringLiteral("inert");
    const bool armed = mode != QStringLiteral("inert");
    check("armed state matches mode", storeQaHooksArmed() == armed);
    struct { const char* var; const char* want; } cases[] = {
        {"GLASS_STORE_VAR_ROOT", "/tmp/fake-var"},
        {"GLASS_AUTO_UPDATE_STATUS", "/tmp/fake-status"},
        {"GLASS_STORE_OFFLINE", "1"},
        {"GLASS_STORE_METERED", "1"},
        {"GLASS_STORE_PAGE", "updates"},
    };
    for (const auto& c : cases)
        check(c.var, storeQaEnv(c.var)
                         == (armed ? QString::fromUtf8(c.want)
                                   : QString()));
    std::printf("storeqa %s: %d failure(s)\n",
                qPrintable(mode), failures);
    return failures ? 1 : 0;
}
