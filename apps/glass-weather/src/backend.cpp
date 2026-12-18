#include "backend.h"
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSaveFile>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>
#include <QVariantMap>

// Place map keys (numeric values are metric; QML converts for °F/mph):
//   name, region, lat, lon, hasData, stale
//   temp, feels, hi, lo            (°C, doubles)
//   condition, code, kind, isDay   (kind drives the drawn glyph)
//   humidity, cloudCover           (%)
//   wind, gusts, windDir, windCompass
//   pressure (hPa), precip (mm, last hour), dewPoint (°C, current hour)
//   visibility (km, current hour; -1 when the API omits it)
//   uvMax (today), sunrise, sunset ("HH:mm" place-local)
//   timezone, elevation (m), updated ("yyyy-MM-dd HH:mm" place-local)
//   hourly: [{label, temp, code, kind, condition, precipProb, isDay}]
//   daily:  [{day, date, hi, lo, code, kind, condition, precipProb,
//             precipSum, uvMax, sunrise, sunset, windMax}]
namespace {
// WMO weather codes as returned by Open-Meteo.
QString conditionFor(int code) {
    switch (code) {
    case 0: return QStringLiteral("Clear sky");
    case 1: return QStringLiteral("Mainly clear");
    case 2: return QStringLiteral("Partly cloudy");
    case 3: return QStringLiteral("Overcast");
    case 45: case 48: return QStringLiteral("Fog");
    case 51: case 53: case 55: return QStringLiteral("Drizzle");
    case 56: case 57: return QStringLiteral("Freezing drizzle");
    case 61: return QStringLiteral("Light rain");
    case 63: return QStringLiteral("Rain");
    case 65: return QStringLiteral("Heavy rain");
    case 66: case 67: return QStringLiteral("Freezing rain");
    case 71: return QStringLiteral("Light snow");
    case 73: return QStringLiteral("Snow");
    case 75: return QStringLiteral("Heavy snow");
    case 77: return QStringLiteral("Snow grains");
    case 80: return QStringLiteral("Light rain showers");
    case 81: return QStringLiteral("Rain showers");
    case 82: return QStringLiteral("Violent rain showers");
    case 85: case 86: return QStringLiteral("Snow showers");
    case 95: return QStringLiteral("Thunderstorm");
    case 96: case 99: return QStringLiteral("Thunderstorm with hail");
    default: return QStringLiteral("Unknown conditions");
    }
}
// Glyph family for the QML-drawn weather icon.
QString kindFor(int code) {
    switch (code) {
    case 0: case 1: return QStringLiteral("clear");
    case 2: return QStringLiteral("partly");
    case 3: return QStringLiteral("cloud");
    case 45: case 48: return QStringLiteral("fog");
    case 51: case 53: case 55: case 56: case 57:
        return QStringLiteral("drizzle");
    case 61: case 63: case 65: case 66: case 67:
    case 80: case 81: case 82: return QStringLiteral("rain");
    case 71: case 73: case 75: case 77: case 85: case 86:
        return QStringLiteral("snow");
    case 95: case 96: case 99: return QStringLiteral("thunder");
    default: return QStringLiteral("cloud");
    }
}
QString compassFor(double deg) {
    static const char* pts[] = {"N", "NE", "E", "SE",
                                "S", "SW", "W", "NW"};
    int i = int((deg + 22.5) / 45.0) % 8;
    if (i < 0) i += 8;
    return QString::fromLatin1(pts[i]);
}
// "2026-12-18T06:58" -> "06:58"
QString timeOf(const QString& iso) {
    int t = iso.indexOf(QLatin1Char('T'));
    return t >= 0 ? iso.mid(t + 1, 5) : iso;
}
double at(const QJsonArray& a, int i, double fallback = 0.0) {
    return i >= 0 && i < a.size() && !a.at(i).isNull()
        ? a.at(i).toDouble() : fallback;
}
// Clean, honest failure text: Qt's errorString() embeds the full URL,
// and a 429 is a rate limit, not "you are offline".
QString failureText(QNetworkReply* reply) {
    int status = reply->attribute(
        QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 429) {
        QString retry = QString::fromLatin1(
            reply->rawHeader(QByteArrayLiteral("Retry-After"))).trimmed();
        return QStringLiteral("Open-Meteo rate limit reached — the free "
                              "quota for this network is used up for now")
            + (retry.isEmpty() ? QStringLiteral(". Try again later")
                               : QStringLiteral("; the server asks to "
                                                "wait ") + retry
                                     + QStringLiteral(" s"));
    }
    if (status >= 400)
        return QStringLiteral("Open-Meteo replied with HTTP ")
            + QString::number(status);
    return QStringLiteral("network error — you may be offline");
}
QNetworkRequest requestFor(const QUrl& url) {
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("GlassOS-Weather/0.1 (Open-Meteo client)"));
    req.setTransferTimeout(15000);
    return req;
}
} // namespace

WeatherBackend::WeatherBackend(QObject* parent) : QObject(parent) {
    load();
    refreshAll(); // real forecasts for saved places; no-op if none
}

QString WeatherBackend::storePath() const {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/places.json");
}

void WeatherBackend::load() {
    QFile f(storePath());
    if (!f.open(QIODevice::ReadOnly)) return; // first run: no places yet
    QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    QJsonArray arr;
    if (doc.isArray()) {
        arr = doc.array(); // v1 format: bare array of places
    } else {
        QJsonObject root = doc.object();
        arr = root.value(QStringLiteral("places")).toArray();
        m_fahrenheit = root.value(QStringLiteral("fahrenheit")).toBool();
        m_selected = root.value(QStringLiteral("selected")).toInt();
    }
    for (const QJsonValue& v : arr) {
        QJsonObject o = v.toObject();
        if (!o.contains(QStringLiteral("lat")) || !o.contains(QStringLiteral("lon")))
            continue;
        QVariantMap p = o.toVariantMap();
        // A restored snapshot is last-known data until a refresh lands.
        if (p.value(QStringLiteral("hasData")).toBool())
            p[QStringLiteral("stale")] = true;
        m_places << p;
    }
    if (m_selected < 0 || m_selected >= m_places.size()) m_selected = 0;
}

void WeatherBackend::save() const {
    QJsonArray arr;
    for (const QVariant& v : m_places)
        arr << QJsonObject::fromVariantMap(v.toMap());
    QJsonObject root{
        {QStringLiteral("fahrenheit"), m_fahrenheit},
        {QStringLiteral("selected"), m_selected},
        {QStringLiteral("places"), arr}};
    QSaveFile f(storePath());
    if (f.open(QIODevice::WriteOnly)) {
        QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
        if (f.write(bytes) == bytes.size()) f.commit();
    }
}

void WeatherBackend::setFahrenheit(bool v) {
    if (m_fahrenheit == v) return;
    m_fahrenheit = v;
    save();
    emit changed();
}

void WeatherBackend::setSelectedIndex(int v) {
    if (v < 0 || v >= m_places.size() || m_selected == v) return;
    m_selected = v;
    save();
    emit changed();
}

void WeatherBackend::beginRequest() { ++m_pending; emit changed(); }
void WeatherBackend::endRequest() { --m_pending; emit changed(); }

void WeatherBackend::clearSearch() {
    ++m_searchSeq; // invalidate any in-flight search reply
