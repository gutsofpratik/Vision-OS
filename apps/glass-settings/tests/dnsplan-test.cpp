// Security batch1065: manual DNS / family web-content filter /
// Ignore automatic DNS wrote IPv4 fields only, leaving
// router-advertised IPv6 resolvers in use on dual-stack
// networks while the pane claimed Limit/manual-only. The
// both-families plan + label logic in src/dnsplan.h is
// pinned here (real header, no NetworkManager needed).
#include "dnsplan.h"
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

int main() {
    using namespace GlassDns;
    const Plan fam = familyPlan(true);
    check(fam.ipv4 == "1.1.1.3,1.0.0.3", "family IPv4 resolvers");
    check(fam.ipv6 == "2606:4700:4700::1113,"
                      "2606:4700:4700::1003",
          "family IPv6 resolvers set, not left automatic");
    check(fam.ignore4 && fam.ignore6,
          "family plan ignores auto DNS on both families");
    const Plan off = familyPlan(false);
    check(off.ipv4.isEmpty() && off.ipv6.isEmpty()
              && !off.ignore4 && !off.ignore6,
          "Unrestricted clears both families, auto restored");

    const Plan v4only = manualPlan({"1.1.1.1", "9.9.9.9"});
    check(v4only.ipv4 == "1.1.1.1,9.9.9.9" && v4only.ipv6.isEmpty(),
          "manual IPv4 servers split to ipv4.dns");
    check(v4only.ignore4 && v4only.ignore6,
          "manual IPv4 still ignores IPv6 auto DNS (no leak)");
    const Plan mixed = manualPlan(
        {"1.1.1.1", "2606:4700:4700::1111"});
    check(mixed.ipv4 == "1.1.1.1"
              && mixed.ipv6 == "2606:4700:4700::1111"
              && mixed.ignore4 && mixed.ignore6,
          "mixed manual servers split by family");
    const Plan v6only = manualPlan({"2606:4700:4700::1111"});
    check(v6only.ipv4.isEmpty() && v6only.ignore4
              && v6only.ignore6,
          "manual IPv6 still ignores IPv4 auto DNS");
    const Plan cleared = manualPlan({});
    check(cleared.ipv4.isEmpty() && cleared.ipv6.isEmpty()
              && !cleared.ignore4 && !cleared.ignore6,
          "clearing manual DNS restores auto on both");

    check(webContent(fam.ipv4, fam.ipv6, true, true)
              == WebContent::Limit,
          "both-family family profile reads Limit");
    check(webContent("1.1.1.3,1.0.0.3", "", true, false)
              == WebContent::Custom,
          "legacy IPv4-only family profile never reads Limit");
    check(webContent("1.1.1.3", "8.8.8.8", true, true)
              == WebContent::Custom,
          "foreign IPv6 resolver reads Custom");
    check(webContent("", "", false, false)
              == WebContent::Unrestricted,
          "no manual DNS reads Unrestricted");
    check(webContent("", "2606:4700:4700::1111", false, true)
              == WebContent::Custom,
          "IPv6-only manual DNS reads Custom");
    check(onlyFamilyResolvers("1.1.1.3,1.0.0.3", ""),
          "legacy family-only profile may be cleared");
    check(!onlyFamilyResolvers("1.1.1.3", "8.8.8.8"),
          "custom resolver beside family is not clearable");
    check(!onlyFamilyResolvers("", ""),
          "empty profile is not family-only");

    std::printf("%d checks, %d failure(s)\n", checks, failures);
    return failures ? 1 : 0;
}
