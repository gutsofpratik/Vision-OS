#include "location.h"
#include <QJsonValue>
#include <QtMath>

namespace weatherlocation {
namespace {

QString clean(const QJsonObject& root, const char* key) {
    return root.value(QLatin1String(key)).toString().trimmed();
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
        if (!region.trimmed().isEmpty()) parts << region.trimmed();
        if (!country.trimmed().isEmpty()) parts << country.trimmed();
        if (!parts.isEmpty())
            label += QStringLiteral(" · ")
                + parts.join(QStringLiteral(", "));
        return label;
    }
    if (accuracyM >= 1000)
        label += QStringLiteral(" · ±%1 km")
                     .arg(accuracyM / 1000.0, 0, 'f', 1);
    else if (accuracyM > 0)
        label += QStringLiteral(" · ±%1 m").arg(qRound(accuracyM));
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
