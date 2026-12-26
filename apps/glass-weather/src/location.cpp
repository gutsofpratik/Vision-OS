#include "location.h"
#include <QJsonValue>
#include <QtMath>

namespace weatherlocation {
namespace {

QString clean(const QJsonObject& root, const char* key) {
    return cleanPlaceName(
        root.value(QLatin1String(key)).toString());
}

// A coordinate must be a JSON number, finite and in range. Strings
// that merely look numeric are rejected: the endpoints document
// numbers, and guessing at a drifted shape risks a wrong city.
bool coord(const QJsonObject& root, const char* key, double lo,
           double hi, double& out) {
    QJsonValue v = root.value(QLatin1String(key));
    if (!v.isDouble()) return false;
    out = v.toDouble();
    return qIsFinite(out) && out >= lo && out <= hi;
}

std::optional<Fix> parseIp(const QJsonObject& root,
                           const char* countryKey) {
    Fix fix;
    fix.source = Source::IpApproximate;
    fix.accuracyM = 0; // unknown; labelled approximate, never ±km
    if (!coord(root, "latitude", -90.0, 90.0, fix.lat)
        || !coord(root, "longitude", -180.0, 180.0, fix.lon))
        return std::nullopt;
    // (0, 0) is the Gulf of Guinea: every IP database uses it as
    // "unknown", so it is not a fix.
    if (fix.lat == 0.0 && fix.lon == 0.0) return std::nullopt;
    fix.city = clean(root, "city");
    fix.region = clean(root, "region");
    fix.country = clean(root, countryKey);
    return fix;
}

} // namespace

// batch713: see location.h — untrusted fix names, bounded.
QString cleanPlaceName(const QString& name) {
    QString out;
    out.reserve(qMin<qsizetype>(name.size(), 128));
    for (const QChar c : name) {
        const ushort u = c.unicode();
        // Bidi overrides/isolates and directional marks can
        // spoof the displayed place; other controls (newline,
        // tab, bell) break the one-line name/region. Whitespace
        // controls become a space so words stay separated.
        if ((u >= 0x202a && u <= 0x202e)
            || (u >= 0x2066 && u <= 0x2069)
            || u == 0x200e || u == 0x200f || u == 0x061c)
            continue;
        if (c.category() == QChar::Other_Control) {
            out += QLatin1Char(' ');
            continue;
        }
        out += c;
    }
    out = out.simplified();
    if (out.size() > 120) {
        out = out.left(120);
        if (!out.isEmpty() && out.back().isHighSurrogate())
            out.chop(1);
        out = out.trimmed();
    }
    return out;
}

double saneAccuracyM(double accuracyM) {
    return qIsFinite(accuracyM) && accuracyM > 0
            && accuracyM <= 100000.0
        ? accuracyM
        : 0.0;
}

bool validCoords(double lat, double lon) {
    return qIsFinite(lat) && qIsFinite(lon) && lat >= -90.0
        && lat <= 90.0 && lon >= -180.0 && lon <= 180.0;
}

std::optional<Fix> parseIpWho(const QJsonObject& root) {
    if (!root.value(QStringLiteral("success")).toBool())
        return std::nullopt;
    return parseIp(root, "country");
}

std::optional<Fix> parseIpApi(const QJsonObject& root) {
    if (root.value(QStringLiteral("error")).toBool())
        return std::nullopt;
    return parseIp(root, "country_name");
}

Failure failureForDbusName(const QString& name) {
    if (name.contains(QStringLiteral("NotAuthorized"))
        || name.contains(QStringLiteral("AccessDenied")))
        return Failure::PermissionDenied;
    if (name.contains(QStringLiteral("NoGeolocationAvailable")))
        return Failure::NoSource;
    if (name.contains(QStringLiteral("ServiceUnknown"))
        || name.contains(QStringLiteral("NameHasNoOwner"))
        || name.contains(QStringLiteral("NoReply"))
        || name.contains(QStringLiteral("UnknownObject"))
        || name.contains(QStringLiteral("Disconnected")))
        return Failure::Unavailable;
    if (name.contains(QStringLiteral("TimedOut"))
        || name.contains(QStringLiteral("Timeout")))
        return Failure::Timeout;
    return Failure::Unavailable;
}

QString sourceTag(Source source) {
    return source == Source::IpApproximate
        ? QStringLiteral("ip") : QStringLiteral("system");
}

Source sourceFromTag(const QString& tag) {
    return tag == QStringLiteral("ip") ? Source::IpApproximate
                                       : Source::System;
}

QString regionLabel(Source source, double accuracyM,
                    const QString& region, const QString& country) {
    QString label = QStringLiteral("Current Location");
    if (source == Source::IpApproximate) {
        label += QStringLiteral(" · Approximate");
        QStringList parts;
        const QString cleanRegion = cleanPlaceName(region);
        const QString cleanCountry = cleanPlaceName(country);
        if (!cleanRegion.isEmpty()) parts << cleanRegion;
        if (!cleanCountry.isEmpty()) parts << cleanCountry;
        if (!parts.isEmpty())
            label += QStringLiteral(" · ")
                + parts.join(QStringLiteral(", "));
        return label;
    }
    const double sane = saneAccuracyM(accuracyM);
    if (sane >= 1000)
        label += QStringLiteral(" · ±%1 km")
                     .arg(sane / 1000.0, 0, 'f', 1);
    else if (sane > 0)
        label += QStringLiteral(" · ±%1 m").arg(qRound(sane));
    return label;
}

QString sourceLabel(Source source, bool stale) {
    if (stale)
        return QStringLiteral(
            "Last known location — tap Current Location to update");
    if (source == Source::IpApproximate)
        return QStringLiteral(
            "Approximate location · from your internet connection");
    return QStringLiteral("Current location");
}

QString locatingNote() {
    return QStringLiteral("Finding your location…");
}

QString locationMasterOffNote() {
    return QStringLiteral(
        "Location Services is off in Settings, so Weather can't "
        "find your current location. Turn it on in Settings, "
        "under Privacy, or search for a city.");
}

QString approximateNote() {
    return QStringLiteral(
        "Showing your approximate location from your internet "
        "connection. Search for a city if this isn't right.");
}

QString permissionNote() {
    return QStringLiteral(
        "Weather doesn't have permission to use your precise "
        "location, so this is your approximate location from your "
        "internet connection. Search for a city if this isn't "
        "right.");
}

QString failureNote(Failure failure, bool hasCached) {
    QString lead;
    switch (failure) {
    case Failure::PermissionDenied:
        lead = QStringLiteral(
            "Weather doesn't have permission to use your location.");
        break;
    case Failure::Network:
        lead = QStringLiteral(
            "Weather couldn't reach the network to find your "
            "location.");
        break;
    case Failure::Timeout:
        lead = QStringLiteral(
            "Finding your location is taking too long.");
        break;
    case Failure::None:
    case Failure::Unavailable:
    case Failure::NoSource:
    case Failure::Invalid:
        lead = QStringLiteral(
            "Weather couldn't find your current location.");
        break;
    }
    if (hasCached)
        return lead + QStringLiteral(
            " Showing your last known location — search for a "
            "city, or try again.");
    return lead + QStringLiteral(
        " Search for a city to add it, or try again.");
}

bool containsTechnicalJargon(const QString& text) {
    static const char* const jargon[] = {
        "geoclue", "d-bus", "dbus", "org.freedesktop", "http",
        "ip address", "api.", "error:", "exception", "null",
    };
    const QString lower = text.toLower();
    for (const char* word : jargon)
        if (lower.contains(QLatin1String(word))) return true;
    return false;
}

} // namespace weatherlocation
