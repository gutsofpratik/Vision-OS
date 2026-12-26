// Security batch1010: Settings Privacy > Full Disk Access
// master. Full Disk Access has no portal table in
// kPrivacyCaps, so Settings enforces OFF against nothing
// (saved choice only); StoreBackend::setPermission never
// read customize/privacy-cap-allow-apps-to-request-app-
// full-disk-access, so with the master OFF the Permissions
// sheet still granted an installed Flatpak app
// --filesystem=host ("Whole host filesystem -- every file
// on this computer") or --filesystem=home ("Your home
// folder") via flatpak override. Mode arg = scenario.
#include "fulldiskprivacy.h"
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
    const bool on = fulldiskprivacy::fullDiskAccessMasterOn();
    const bool expectOn = mode == QStringLiteral("on")
        || mode == QStringLiteral("unset")
        || mode == QStringLiteral("shared-on-legacy-off");
    expect(on == expectOn, "master state matches scenario");
    // Grant classification: only host/home turned ON is a
    // full-disk grant; revoking stays allowed, other doors
    // are not Full Disk Access.
    expect(fulldiskprivacy::isFullDiskGrant(QStringLiteral("host"), true),
           "host on is a full-disk grant");
    expect(fulldiskprivacy::isFullDiskGrant(QStringLiteral("home"), true),
           "home on is a full-disk grant");
    expect(!fulldiskprivacy::isFullDiskGrant(QStringLiteral("host"), false),
           "host off (revoke) is not gated");
    expect(!fulldiskprivacy::isFullDiskGrant(QStringLiteral("home"), false),
           "home off (revoke) is not gated");
    expect(!fulldiskprivacy::isFullDiskGrant(QStringLiteral("network"), true),
           "network on is not full-disk");
    expect(!fulldiskprivacy::isFullDiskGrant(QStringLiteral("devices-all"), true),
           "devices-all on is not full-disk");
    std::printf("%d/%d %s\n", total - fails, total,
                fails ? "FAIL" : "ALL PASS");
    return fails ? 1 : 0;
}
