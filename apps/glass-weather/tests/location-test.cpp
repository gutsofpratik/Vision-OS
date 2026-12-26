// Harness for src/location.* — current-location policy: system
// fix first, honest approximate fallback, plain-language notes.
// A drifted/error IP shape must never become a place, an IP fix
// must never claim a precise radius, and no note may leak raw
// service/D-Bus/HTTP jargon to the UI.
#include "location.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <cmath>
#include <cstdio>
#include <limits>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
static void checkEq(const QString& got, const QString& want,
                    const char* what) {
    checks++;
    if (got != want) {
        failures++;
        std::printf("FAIL: %s\n  got:  %s\n  want: %s\n", what,
                    qPrintable(got), qPrintable(want));
    }
}
static QJsonObject json(const char* text) {
    return QJsonDocument::fromJson(QByteArray(text)).object();
}

using namespace weatherlocation;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // --- ipwho.is shape -------------------------------------------
    auto who = parseIpWho(json(
        R"({"success":true,"latitude":18.5204,"longitude":73.8567,)"
        R"("city":"Pune","region":"Maharashtra","country":"India"})"));
    check(who.has_value(), "ipwho valid parses");
    check(who && std::abs(who->lat - 18.5204) < 1e-9, "ipwho lat");
    check(who && std::abs(who->lon - 73.8567) < 1e-9, "ipwho lon");
    checkEq(who ? who->city : QString(), QStringLiteral("Pune"),
            "ipwho city");
    checkEq(who ? who->region : QString(),
            QStringLiteral("Maharashtra"), "ipwho region");
    checkEq(who ? who->country : QString(), QStringLiteral("India"),
            "ipwho country");
    check(who && who->source == Source::IpApproximate,
          "ipwho source is approximate");
    check(who && who->accuracyM == 0,
          "ipwho accuracy unknown, never invented");
    check(!parseIpWho(json(
              R"({"success":false,"latitude":18.5,"longitude":73.8})")),
          "ipwho success=false rejected");
    check(!parseIpWho(json(R"({"latitude":18.5,"longitude":73.8})")),
          "ipwho missing success rejected");
    check(!parseIpWho(json(
              R"({"success":true,"latitude":"18.5","longitude":73.8})")),
          "ipwho string latitude rejected");
    check(!parseIpWho(json(
              R"({"success":true,"latitude":91,"longitude":73.8})")),
          "ipwho latitude out of range rejected");
    check(!parseIpWho(json(
              R"({"success":true,"latitude":18.5,"longitude":181})")),
          "ipwho longitude out of range rejected");
    check(!parseIpWho(json(
              R"({"success":true,"latitude":0,"longitude":0})")),
          "ipwho 0,0 unknown rejected");
    check(!parseIpWho(json(R"({"success":true})")),
          "ipwho missing coords rejected");
    auto whoBare = parseIpWho(json(
        R"({"success":true,"latitude":-33.86,"longitude":151.2})"));
    check(whoBare && whoBare->city.isEmpty(),
          "ipwho without city still a fix, city empty");
    auto whoTrim = parseIpWho(json(
        R"({"success":true,"latitude":1,"longitude":2,)"
        R"("city":"  Pune  ","region":" ","country":"India"})"));
    checkEq(whoTrim ? whoTrim->city : QString(),
            QStringLiteral("Pune"), "ipwho city trimmed");
    check(whoTrim && whoTrim->region.isEmpty(),
          "ipwho blank region empty");

    // --- ipapi.co shape -------------------------------------------
    auto api = parseIpApi(json(
        R"({"latitude":19.076,"longitude":72.8777,"city":"Mumbai",)"
        R"("region":"Maharashtra","country_name":"India"})"));
    check(api.has_value(), "ipapi valid parses");
    checkEq(api ? api->city : QString(), QStringLiteral("Mumbai"),
            "ipapi city");
    checkEq(api ? api->country : QString(), QStringLiteral("India"),
            "ipapi country_name");
    check(api && api->source == Source::IpApproximate,
          "ipapi source approximate");
    check(!parseIpApi(json(
              R"({"error":true,"reason":"RateLimited",)"
              R"("latitude":19,"longitude":72})")),
          "ipapi error shape rejected even with coords");
    check(!parseIpApi(json(R"({"latitude":19})")),
          "ipapi missing longitude rejected");
    check(!parseIpApi(json(R"({})")), "ipapi empty rejected");
    check(!parseIpApi(json(
              R"({"latitude":null,"longitude":72})")),
          "ipapi null latitude rejected");

    // --- coordinate validation ------------------------------------
    check(validCoords(0, 0), "0,0 is a valid coordinate pair");
    check(validCoords(-90, -180), "south-west corner valid");
    check(validCoords(90, 180), "north-east corner valid");
    check(!validCoords(90.1, 0), "lat above range invalid");
    check(!validCoords(0, -180.1), "lon below range invalid");
    check(!validCoords(std::numeric_limits<double>::quiet_NaN(), 0),
          "NaN lat invalid");
    check(!validCoords(0, std::numeric_limits<double>::infinity()),
          "infinite lon invalid");

    // --- D-Bus failure mapping (names never shown) ----------------
    check(failureForDbusName(QStringLiteral(
              "org.freedesktop.GeoClue2.Error.NotAuthorized"))
              == Failure::PermissionDenied,
          "NotAuthorized is permission");
    check(failureForDbusName(QStringLiteral(
              "org.freedesktop.DBus.Error.AccessDenied"))
              == Failure::PermissionDenied,
          "AccessDenied is permission");
    check(failureForDbusName(QStringLiteral(
              "org.freedesktop.GeoClue2.Error.NoGeolocationAvailable"))
              == Failure::NoSource,
          "NoGeolocationAvailable is no-source");
    check(failureForDbusName(QStringLiteral(
              "org.freedesktop.DBus.Error.ServiceUnknown"))
              == Failure::Unavailable,
          "ServiceUnknown unavailable");
    check(failureForDbusName(QStringLiteral(
              "org.freedesktop.DBus.Error.NameHasNoOwner"))
              == Failure::Unavailable,
          "NameHasNoOwner unavailable");
    check(failureForDbusName(QStringLiteral(
              "org.freedesktop.DBus.Error.NoReply"))
              == Failure::Unavailable,
          "NoReply unavailable");
    check(failureForDbusName(QStringLiteral("something.else"))
              == Failure::Unavailable,
          "unknown name still plain unavailable");
    check(failureForDbusName(QString()) == Failure::Unavailable,
          "empty name unavailable");

    // --- source tags ----------------------------------------------
    checkEq(sourceTag(Source::System), QStringLiteral("system"),
            "system tag");
    checkEq(sourceTag(Source::IpApproximate), QStringLiteral("ip"),
            "ip tag");
    check(sourceFromTag(QStringLiteral("ip"))
              == Source::IpApproximate,
          "ip tag reads back");
    check(sourceFromTag(QStringLiteral("system")) == Source::System,
          "system tag reads back");
    check(sourceFromTag(QString()) == Source::System,
          "pre-fallback store reads as system");
    check(sourceFromTag(QStringLiteral("junk")) == Source::System,
          "junk tag reads as system");

    // --- labels ----------------------------------------------------
    checkEq(regionLabel(Source::System, 0, QString(), QString()),
            QStringLiteral("Current Location"),
            "system region bare");
    checkEq(regionLabel(Source::System, 250, QString(), QString()),
            QStringLiteral("Current Location · ±250 m"),
            "system region metres");
    checkEq(regionLabel(Source::System, 2500, QString(), QString()),
            QStringLiteral("Current Location · ±2.5 km"),
            "system region km");
    checkEq(regionLabel(Source::IpApproximate, 0,
                        QStringLiteral("Maharashtra"),
                        QStringLiteral("India")),
            QStringLiteral(
                "Current Location · Approximate · Maharashtra, India"),
            "ip region labelled approximate with place");
    checkEq(regionLabel(Source::IpApproximate, 0, QString(),
                        QStringLiteral("India")),
            QStringLiteral("Current Location · Approximate · India"),
            "ip region country only");
    checkEq(regionLabel(Source::IpApproximate, 5000, QString(),
                        QString()),
            QStringLiteral("Current Location · Approximate"),
            "ip region never claims a radius");
    checkEq(sourceLabel(Source::System, false),
            QStringLiteral("Current location"), "hero system label");
    check(sourceLabel(Source::IpApproximate, false)
              .contains(QStringLiteral("Approximate")),
          "hero ip label says approximate");
    check(sourceLabel(Source::System, true)
              .contains(QStringLiteral("Last known")),
          "hero stale label says last known");
    check(sourceLabel(Source::IpApproximate, true)
              .contains(QStringLiteral("Last known")),
          "stale wins over source in hero label");

    // --- notes: plain language, actionable, jargon-free -----------
    const QStringList notes = {
        locatingNote(), approximateNote(), permissionNote(),
        locationMasterOffNote(),
        failureNote(Failure::PermissionDenied, false),
        failureNote(Failure::PermissionDenied, true),
        failureNote(Failure::Unavailable, false),
        failureNote(Failure::Unavailable, true),
        failureNote(Failure::NoSource, false),
        failureNote(Failure::NoSource, true),
        failureNote(Failure::Timeout, false),
        failureNote(Failure::Timeout, true),
        failureNote(Failure::Invalid, false),
        failureNote(Failure::Network, false),
        failureNote(Failure::Network, true),
        regionLabel(Source::IpApproximate, 0,
                    QStringLiteral("Maharashtra"),
                    QStringLiteral("India")),
        sourceLabel(Source::IpApproximate, false),
        sourceLabel(Source::System, true),
    };
    for (const QString& note : notes) {
        check(!note.isEmpty(), "note non-empty");
        check(!containsTechnicalJargon(note),
              qPrintable(QStringLiteral("note jargon-free: ") + note));
    }
    check(approximateNote().contains(
              QStringLiteral("approximate location")),
          "approximate note discloses");
    check(approximateNote().contains(QStringLiteral("Search")),
          "approximate note offers city search");
    check(permissionNote().contains(QStringLiteral("permission")),
          "permission note names permission plainly");
    check(locationMasterOffNote().contains(
              QStringLiteral("Location Services is off")),
          "master-off note names the switch plainly");
    check(locationMasterOffNote().contains(QStringLiteral("Settings")),
          "master-off note says where to turn it back on");
    check(failureNote(Failure::PermissionDenied, false)
              .contains(QStringLiteral("permission")),
          "denied failure names permission");
    check(failureNote(Failure::Unavailable, true)
              .contains(QStringLiteral("last known")),
          "cached failure reassures last known shown");
    check(failureNote(Failure::Unavailable, false)
              .contains(QStringLiteral("Search for a city")),
          "uncached failure offers city search");
    check(containsTechnicalJargon(
              QStringLiteral("GeoClue2 did not return a location")),
          "jargon detector catches service name");
    check(containsTechnicalJargon(QStringLiteral(
              "org.freedesktop.DBus.Error.NoReply")),
          "jargon detector catches dbus name");
    check(containsTechnicalJargon(
              QStringLiteral("replied with HTTP 500")),
          "jargon detector catches http");


    // --- batch713: untrusted fix names/accuracy -------------------
    // The IP services are network input: a drifted/compromised
    // reply must not persist a megabyte, newline- or bidi-laden
    // "city" as the place name/region, and a system fix must not
    // claim an infinite/absurd radius.
    {
        QJsonObject root;
        root[QStringLiteral("success")] = true;
        root[QStringLiteral("latitude")] = 18.5;
        root[QStringLiteral("longitude")] = 73.8;
        root[QStringLiteral("city")] =
            QStringLiteral("Pune\n") + QChar(0x202e)
            + QStringLiteral("evil") + QString(5000, QLatin1Char('x'));
        root[QStringLiteral("region")] =
            QStringLiteral("Maha\trashtra") + QChar(0x2066)
            + QString(5000, QLatin1Char('y'));
        root[QStringLiteral("country")] =
            QStringLiteral("India") + QChar(0x0007);
        auto fix = parseIpWho(root);
        check(fix.has_value(), "batch713 hostile names still a fix");
        check(fix && fix->city.size() <= 120,
              "batch713 city length capped");
        check(fix && !fix->city.contains(QLatin1Char('\n'))
                  && !fix->city.contains(QChar(0x202e)),
              "batch713 city newline/bidi stripped");
        check(fix && fix->city.startsWith(QStringLiteral("Pune")),
              "batch713 city real prefix kept");
        check(fix && fix->region.size() <= 120
                  && !fix->region.contains(QLatin1Char('\t'))
                  && !fix->region.contains(QChar(0x2066)),
              "batch713 region capped, control/bidi stripped");
        checkEq(fix ? fix->country : QString(),
                QStringLiteral("India"),
                "batch713 country control stripped");
    }
    checkEq(regionLabel(Source::System,
                        std::numeric_limits<double>::infinity(),
                        QString(), QString()),
            QStringLiteral("Current Location"),
            "batch713 infinite accuracy claims no radius");
    checkEq(regionLabel(Source::System, 1e15, QString(), QString()),
            QStringLiteral("Current Location"),
            "batch713 absurd accuracy claims no radius");
    checkEq(regionLabel(Source::System,
                        std::numeric_limits<double>::quiet_NaN(),
                        QString(), QString()),
            QStringLiteral("Current Location"),
            "batch713 NaN accuracy claims no radius");
    checkEq(regionLabel(Source::IpApproximate, 0,
                        QStringLiteral("A\nB") + QChar(0x202e)
                            + QString(5000, QLatin1Char('z')),
                        QString()),
            QStringLiteral("Current Location · Approximate · A B")
                + QString(117, QLatin1Char('z')),
            "batch713 region label parts cleaned and capped");

    checkEq(cleanPlaceName(QStringLiteral("  São   Paulo  ")),
            QStringLiteral("São Paulo"),
            "batch713 cleanPlaceName collapses whitespace");
    check(saneAccuracyM(250.0) == 250.0, "batch713 sane accuracy kept");
    check(saneAccuracyM(-5.0) == 0.0, "batch713 negative accuracy unknown");
    check(saneAccuracyM(1e15) == 0.0, "batch713 absurd accuracy unknown");
    check(saneAccuracyM(std::numeric_limits<double>::infinity()) == 0.0,
          "batch713 infinite accuracy unknown");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
