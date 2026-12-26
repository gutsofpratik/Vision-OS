#pragma once
#include <QJsonObject>
#include <QString>
#include <optional>

// Current-location policy (pure; the backend owns D-Bus + network).
//
// Order of attempts, macOS Weather grammar: a real system fix first
// (GeoClue2), and when the system cannot produce one — no agent, no
// Wi-Fi/GPS source (the common VM case), a refusal, or a timeout —
// an honest approximate location from the internet connection
// (IP-based, always labelled approximate, city-level at best).
// The last known current-location place is shown instantly while a
// fresh fix is fetched; it is never replaced by an error screen.
//
// User-facing text here is plain language only. Raw service names,
// D-Bus error names and HTTP codes never reach the UI: they told
// the user nothing actionable and read as a broken app.
namespace weatherlocation {

enum class Source { System, IpApproximate };

enum class Failure {
    None,
    PermissionDenied, // system refused: not authorised / access denied
    Unavailable,      // no location service on this system at all
    NoSource,         // service present, no source can produce a fix
    Timeout,          // service never answered with a fix
    Invalid,          // a fix arrived but was unusable
    Network,          // approximate lookup could not reach the network
};

struct Fix {
    double lat = 0;
    double lon = 0;
    // Metres, system fixes only. IP fixes report 0 = unknown; the
    // UI says "approximate" instead of inventing a radius.
    double accuracyM = 0;
    QString city;    // IP fixes carry their city; system fixes may not
    QString region;  // state / province, may be empty
    QString country; // may be empty
    Source source = Source::System;
};

bool validCoords(double lat, double lon);

// batch713: a fix's names are untrusted input (IP-service and
// reverse-geocode replies, a system location Description) that
// is persisted as the place name/region and shown in the
// sidebar/hero. Clean to one bounded line: controls and bidi
// overrides/isolates dropped, whitespace collapsed, capped at
// 120 chars (past the longest real city names) without
// splitting a surrogate pair. "" stays "".
QString cleanPlaceName(const QString& name);

// batch713: accuracy is likewise untrusted (a system location
// source can report anything). Only a finite radius up to
// 100 km is a claim worth showing/persisting; anything else
// (negative, NaN, infinite, absurd) reads as 0 = unknown, so
// no label ever says "±inf km" and no qRound sees it.
double saneAccuracyM(double accuracyM);

// ipwho.is shape: {success, latitude, longitude, city, region,
// country}. ipapi.co shape: {latitude, longitude, city, region,
// country_name} or {error: true, ...}. Anything missing, mistyped
// or out of range is rejected whole — a half-parsed location is
// worse than none.
std::optional<Fix> parseIpWho(const QJsonObject& root);
std::optional<Fix> parseIpApi(const QJsonObject& root);

// Map a D-Bus error name to a plain failure kind. The name itself
// is for logs only; it must never be shown.
Failure failureForDbusName(const QString& name);

// Persisted per-place source tag ("system" / "ip"); unknown or
// missing tags (stores from before IP fallback) read as system,
// which is what those fixes were.
QString sourceTag(Source source);
Source sourceFromTag(const QString& tag);

// Sidebar/hero region line for the current-location place, e.g.
// "Current Location", "Current Location · ±2.0 km", or
// "Current Location · Approximate · Maharashtra, India".
QString regionLabel(Source source, double accuracyM,
                    const QString& region, const QString& country);

// Hero source line under the condition, e.g. "Current location",
// "Approximate location · from your internet connection", or the
// last-known wording when the shown fix is stale.
QString sourceLabel(Source source, bool stale);

QString locatingNote();
// Settings Privacy > Location Services master switch is off
// (security batch910): no system fix and no approximate lookup
// may run at all until the user turns it back on.
QString locationMasterOffNote();
QString approximateNote();   // IP fix applied, plain disclosure
QString permissionNote();    // denied, but approximate fix applied
// Final failure (system + approximate both failed). hasCached:
// a last-known place is on screen, so the note reassures instead
// of presenting an error as the whole result.
QString failureNote(Failure failure, bool hasCached);

// Guard helper: true when text leaks implementation jargon that
// must never reach the UI. Used by the location test harness over
// every note/label above.
bool containsTechnicalJargon(const QString& text);

} // namespace weatherlocation
