// Harness for src/astro.* — computed sun/moon times checked
// against published values (London solstice, Pune/NYC winter,
// Tromsø polar day/night, Reykjavík white nights) and known moon
// phases (new moon 2000-01-06, full moon 2026-01-03, the
// 2024-04-08 eclipse new moon). Tolerances are minutes, matching
// the low-precision series' honest accuracy.
#include "astro.h"
#include <QCoreApplication>
#include <cmath>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
static int minutesOf(const QString& hhmm) {
    if (hhmm.size() != 5) return -1;
    return hhmm.left(2).toInt() * 60 + hhmm.right(2).toInt();
}
static void checkClockNear(const QString& got, const char* want,
                           int tolMin, const char* what) {
    checks++;
    int g = minutesOf(got), w = minutesOf(QString::fromLatin1(want));
    int diff = std::abs(g - w);
    if (diff > 720) diff = 1440 - diff; // wrap past midnight
    if (g < 0 || diff > tolMin) {
        failures++;
        std::printf("FAIL: %s\n  got:  %s\n  want: %s ±%d min\n",
                    what, qPrintable(got), want, tolMin);
    }
}

using namespace weatherastro;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // London, summer solstice 2026 (BST, UTC+1): published
    // sunrise 04:43, sunset 21:21; civil twilight 03:55–22:09.
    SunDay london = sunDay(QDate(2026, 6, 21), 51.5074, -0.1278, 3600);
    check(london.valid, "london valid");
    checkClockNear(london.sunrise, "04:43", 3, "london solstice sunrise");
    checkClockNear(london.sunset, "21:21", 3, "london solstice sunset");
    checkClockNear(london.civilDawn, "03:55", 4, "london civil dawn");
    checkClockNear(london.civilDusk, "22:09", 4, "london civil dusk");
    check(london.polar.isEmpty(), "london not polar");
    check(london.daylightMinutes > 16 * 60
              && london.daylightMinutes < 17 * 60,
          "london daylight ~16h38");
    // London never reaches astronomical darkness at solstice
    // (min altitude about -15 deg): astronomical twilight all
    // night, i.e. it gets past nautical but never fully dark.
    check(london.astroDawn.isEmpty() && london.astroDusk.isEmpty(),
          "london no astro night at solstice");
    check(london.nightKind.contains(QStringLiteral("Astronomical")),
          "london astronomical twilight all night");
    check(!london.goldenMorning.isEmpty()
              && !london.goldenEvening.isEmpty()
              && !london.blueEvening.isEmpty(),
          "london golden/blue ranges present");

    // Pune 2026-12-19 (IST, UTC+5:30): sunrise ~07:02, sunset ~18:02.
    SunDay pune = sunDay(QDate(2026, 12, 19), 18.5204, 73.8567,
                         5 * 3600 + 1800);
    checkClockNear(pune.sunrise, "07:02", 4, "pune sunrise");
    checkClockNear(pune.sunset, "18:02", 4, "pune sunset");
    check(pune.nightKind.isEmpty(), "pune true darkness");
    check(!pune.astroDawn.isEmpty() && !pune.nauticalDawn.isEmpty(),
          "pune all twilight phases");
    checkClockNear(pune.solarNoon, "12:32", 6, "pune solar noon");

    // New York 2026-12-19 (EST, UTC-5): sunrise 07:16, sunset 16:31.
    SunDay nyc = sunDay(QDate(2026, 12, 19), 40.7128, -74.0060,
                        -5 * 3600);
    checkClockNear(nyc.sunrise, "07:16", 4, "nyc sunrise");
    checkClockNear(nyc.sunset, "16:31", 4, "nyc sunset");

    // Tromsø: polar day at June solstice, polar night in December
    // (with midday civil twilight, no sunrise/sunset).
    SunDay tromsoJun = sunDay(QDate(2026, 6, 21), 69.6492, 18.9553,
                              2 * 3600);
    check(tromsoJun.polar == QStringLiteral("polar-day"),
          "tromso polar day");
    check(tromsoJun.sunrise.isEmpty() && tromsoJun.sunset.isEmpty(),
          "tromso polar day no rise/set");
    check(tromsoJun.daylightMinutes == 1440, "tromso 24h daylight");
    SunDay tromsoDec = sunDay(QDate(2026, 12, 19), 69.6492, 18.9553,
                              3600);
    check(tromsoDec.polar == QStringLiteral("polar-night"),
          "tromso polar night");
    check(tromsoDec.sunrise.isEmpty() && tromsoDec.sunset.isEmpty(),
          "tromso polar night no rise/set");
    check(tromsoDec.daylightMinutes == 0, "tromso 0 daylight");
    check(!tromsoDec.civilDawn.isEmpty()
              && !tromsoDec.civilDusk.isEmpty(),
          "tromso polar night still has civil twilight");
    check(tromsoDec.maxAltitude < -0.833 && tromsoDec.maxAltitude > -6.0,
          "tromso midday sun in civil twilight band");

    // Reykjavík solstice: sun sets after midnight, civil twilight
    // all night, daylight over 21 h.
    SunDay reyk = sunDay(QDate(2026, 6, 21), 64.1466, -21.9426, 0);
    check(reyk.polar.isEmpty(), "reykjavik not polar day");
    check(reyk.nightKind.contains(QStringLiteral("Civil")),
          "reykjavik civil twilight all night");
    check(reyk.daylightMinutes > 21 * 60, "reykjavik >21h daylight");

    // batch368: evening crossings after local midnight belong
    // to this solar day. Helsinki solstice: civil dusk falls
    // ~00:42 the NEXT calendar day, so the evening blue hour
    // (golden ends ~23:44, sun reaches -6 deg after midnight)
    // exists even though no -6 deg setting crossing falls
    // inside the calendar day. Anchorage: golden evening ends
    // at -4 deg after midnight; -6 deg is never reached, so
    // blue evening stays honestly empty.
    SunDay helsinki = sunDay(QDate(2026, 6, 21), 60.1699, 24.9384,
                             3 * 3600);
    checkClockNear(helsinki.civilDawn, "02:02", 4,
                   "batch368 helsinki civil dawn");
    checkClockNear(helsinki.civilDusk, "00:42", 4,
                   "batch368 helsinki civil dusk after midnight");
    check(helsinki.blueEvening.startsWith(QStringLiteral("23:"))
              && helsinki.blueEvening.mid(6).startsWith(
                     QStringLiteral("00:")),
          qPrintable(QStringLiteral("batch368 helsinki blue evening crosses midnight (") + helsinki.blueEvening + QStringLiteral(")")));
    check(!helsinki.goldenEvening.isEmpty()
              && !helsinki.blueMorning.isEmpty(),
          "batch368 helsinki golden/blue morning+evening present");
    SunDay anchorage = sunDay(QDate(2026, 6, 21), 61.2181,
                              -149.9003, -8 * 3600);
    check(!anchorage.goldenEvening.isEmpty()
              && anchorage.goldenEvening.mid(6).startsWith(
                     QStringLiteral("00:")),
          qPrintable(QStringLiteral("batch368 anchorage golden evening crosses midnight (") + anchorage.goldenEvening + QStringLiteral(")")));
    check(anchorage.blueEvening.isEmpty(),
          "batch368 anchorage blue evening honestly absent");

    // Invalid input is invalid, never guessed.
    check(!sunDay(QDate(), 0, 0, 0).valid, "invalid date rejected");
    check(!sunDay(QDate(2026, 1, 1), 91, 0, 0).valid,
          "invalid latitude rejected");
    check(!moonDay(QDate(2026, 1, 1), 0, 181, 0).valid,
          "invalid longitude rejected");
    check(std::isnan(sunAltitudeDeg(0, 100, 0)),
          "altitude NaN for invalid coords");

    // Moon phase at known instants (UTC epochs).
    auto epoch = [](int y, int mo, int d, int h) {
        return QDateTime(QDate(y, mo, d), QTime(h, 0), Qt::UTC)
            .toSecsSinceEpoch();
    };
    MoonPhase newMoon = moonPhaseAt(epoch(2000, 1, 6, 18));
    check(newMoon.illumination < 0.02, "2000-01-06 new moon dark");
    check(newMoon.name == QStringLiteral("New Moon"),
          "2000-01-06 named new");
    MoonPhase full = moonPhaseAt(epoch(2026, 1, 3, 12));
    check(full.illumination > 0.98, "2026-01-03 full moon lit");
    check(full.name == QStringLiteral("Full Moon"),
          "2026-01-03 named full");
    check(full.ageDays > 13.5 && full.ageDays < 16.0,
          "full moon age ~14.8d");
    MoonPhase eclipse = moonPhaseAt(epoch(2024, 4, 8, 18));
    check(eclipse.illumination < 0.02,
          "2024-04-08 eclipse new moon dark");
    MoonPhase quarter = moonPhaseAt(epoch(2026, 1, 10, 12));
    check(quarter.illumination > 0.35 && quarter.illumination < 0.7,
          "2026-01-10 near last quarter half lit");

    // Moonrise/set: full moon rises around sunset (London,
    // 2026-01-03, sunset ~16:05 GMT); a moon that rises today
    // gives a real clock, and next full/new dates are ordered.
    MoonDay londonMoon = moonDay(QDate(2026, 1, 3), 51.5074,
                                 -0.1278, 0);
    check(londonMoon.valid, "london moon valid");
    check(!londonMoon.moonrise.isEmpty(), "full moon rises");
    checkClockNear(londonMoon.moonrise, "16:00", 75,
                   "full moon rises near sunset");
    check(londonMoon.phase.illumination > 0.95,
          "london moon day illumination");
    check(londonMoon.nextNewMoon > QStringLiteral("2026-01-03")
              && londonMoon.nextNewMoon < QStringLiteral("2026-02-05"),
          "next new moon within a month");
    // Pune December: moonrise in the afternoon (waning, age ~10d
    // on 2026-12-19 by the synodic count from Jan 2026 phases is
    // not assumed — just require a rise or set or honest note).
    MoonDay puneMoon = moonDay(QDate(2026, 12, 19), 18.5204,
                               73.8567, 5 * 3600 + 1800);
    check(!puneMoon.moonrise.isEmpty() || !puneMoon.moonset.isEmpty()
              || puneMoon.alwaysUp || puneMoon.alwaysDown,
          "pune moon rise/set or honest always state");
    check(puneMoon.phase.distanceKm > 340000
              && puneMoon.phase.distanceKm < 430000,
          "moon distance in physical range");

    std::printf("astro: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
