// Standalone harness for the install gate (src/installgate.h,
// security batch1095): Settings "Ask to buy" and "Allowed store
// content: None" must bind Store's Flatpak --user install lane,
// which never reaches polkit. Std-only header, so this builds
// without Qt: g++ -std=c++20 -Isrc tests/installgate_test.cpp
#include "installgate.h"
#include <cstdio>
#include <string>

using namespace StoreInstallGate;
static int failures = 0;
static int checks = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++checks;                                                       \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);  \
            ++failures;                                                 \
        }                                                               \
    } while (0)

static const std::string kAskOn =
    "// Managed by Vision Settings — Ask to buy.\n"
    "// vision-ask-to-buy: on=1\n"
    "polkit.addRule(function(action, subject) {\n});\n";
static const std::string kStoreNone =
    "// Managed by Vision Settings — Allowed store\n"
    "// vision-store-content: none\n"
    "polkit.addRule(function(action, subject) {\n});\n";

int main() {
    // No rules files (both absent/empty): installs allowed, the
    // same known state Settings reads (ask off, content All).
    CHECK(decide("", "") == Decision::Allow);
    // Ask to buy on: administrator approval required first.
    CHECK(decide(kAskOn, "") == Decision::NeedAdminApproval);
    // Store content None: refused outright.
    CHECK(decide("", kStoreNone) == Decision::DenyStoreContentNone);
    // None wins over ask: approval cannot override a ban.
    CHECK(decide(kAskOn, kStoreNone)
          == Decision::DenyStoreContentNone);
    // Markers must match exactly what Settings writes; near
    // misses (on=0, none-ish prose, other rules) do not gate.
    CHECK(decide("// vision-ask-to-buy: on=0\n", "")
          == Decision::Allow);
    CHECK(decide("", "// vision-store-content: all\n")
          == Decision::Allow);
    CHECK(decide("ask to buy is on, trust me\n",
                 "store content: none of your business\n")
          == Decision::Allow);
    // Marker anywhere in the file counts (Settings writes it
    // after comment lines; hand edits above it must not ungate).
    CHECK(decide("// hand note\n" + kAskOn, "")
          == Decision::NeedAdminApproval);
    CHECK(decide("", "// hand note\n" + kStoreNone)
          == Decision::DenyStoreContentNone);
    // A marker split across lines is not the marker.
    CHECK(decide("// vision-ask-to-buy:\n on=1\n", "")
          == Decision::Allow);

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
