// Standalone harness for the Settings download-policy decisions
// (src/downloadpolicy.h): metered parsing/combining, the pause
// gate, and the exact weekly offload unit text.
// Build: cmake -DGLASS_STORE_TESTS=ON .. && ctest -R downloadpolicy
// or:    g++ -std=c++20 -Isrc tests/downloadpolicy_test.cpp \
//          $(pkg-config --cflags --libs Qt6Core) -fPIC -o /tmp/dp_test
#include "downloadpolicy.h"
#include <cstdio>

using namespace StoreDownloadPolicy;
static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);  \
            ++failures;                                                 \
        }                                                               \
    } while (0)

int main() {
    // NetworkManager GENERAL.METERED values.
    CHECK(parseMeteredValue(QStringLiteral("yes")) == MeteredState::Metered);
    CHECK(parseMeteredValue(QStringLiteral("guess-yes")) == MeteredState::Metered);
    CHECK(parseMeteredValue(QStringLiteral("no")) == MeteredState::Unmetered);
    CHECK(parseMeteredValue(QStringLiteral("guess-no")) == MeteredState::Unmetered);
    CHECK(parseMeteredValue(QStringLiteral("unknown")) == MeteredState::Unknown);
    CHECK(parseMeteredValue(QStringLiteral("")) == MeteredState::Unknown);
    CHECK(parseMeteredValue(QStringLiteral(" YES \n")) == MeteredState::Metered);
    CHECK(parseMeteredValue(QStringLiteral("banana")) == MeteredState::Unknown);

    // Combining connected devices: metered anywhere pauses.
    CHECK(combineMetered({}) == MeteredState::Unknown);
    CHECK(combineMetered({MeteredState::Unknown}) == MeteredState::Unknown);
    CHECK(combineMetered({MeteredState::Unmetered}) == MeteredState::Unmetered);
    CHECK(combineMetered({MeteredState::Unmetered, MeteredState::Unknown})
          == MeteredState::Unmetered);
    CHECK(combineMetered({MeteredState::Unmetered, MeteredState::Metered})
          == MeteredState::Metered);
    CHECK(combineMetered({MeteredState::Unknown, MeteredState::Metered})
          == MeteredState::Metered);

    // The gate: pause only when disallowed AND positively metered.
    CHECK(shouldPauseDownloads(false, MeteredState::Metered));
    CHECK(!shouldPauseDownloads(true, MeteredState::Metered));
    CHECK(!shouldPauseDownloads(false, MeteredState::Unmetered));
    CHECK(!shouldPauseDownloads(true, MeteredState::Unmetered));
    CHECK(!shouldPauseDownloads(false, MeteredState::Unknown));
    CHECK(!shouldPauseDownloads(true, MeteredState::Unknown));

    // Offload units: weekly, persistent, unused runtimes only.
    const QString service =
        offloadServiceUnit(QStringLiteral("/usr/bin/flatpak"));
    CHECK(service.contains(QStringLiteral(
        "ExecStart=/usr/bin/flatpak uninstall --unused --user -y")));
    CHECK(!service.contains(QStringLiteral("--delete-data")));
    // Batch86: offload unit cannot be redirected by user env.
    CHECK(service.contains(QStringLiteral(
        "UnsetEnvironment=FLATPAK_USER_DIR")));
    CHECK(service.contains(QStringLiteral("XDG_DATA_HOME")));
    CHECK(service.contains(
        QStringLiteral("Environment=HOME=%h")));
    const QString timer = offloadTimerUnit();
    CHECK(timer.contains(QStringLiteral("OnCalendar=weekly")));
    CHECK(timer.contains(QStringLiteral("Persistent=true")));
    CHECK(timer.contains(QStringLiteral("WantedBy=timers.target")));

    if (failures == 0) std::printf("downloadpolicy: all checks passed\n");
    return failures ? 1 : 0;
}
