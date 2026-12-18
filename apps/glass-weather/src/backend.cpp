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
    m_searchResults.clear();
    m_searchNote.clear();
    m_searching = false;
    emit changed();
}

void WeatherBackend::searchPlaces(const QString& queryRaw) {
    QString query = queryRaw.trimmed();
    if (query.size() < 2) { clearSearch(); return; }
    if (m_searching && query == m_searchQuery) return; // already asking
    m_searchQuery = query;
    const int seq = ++m_searchSeq;
    m_searching = true;
    m_searchNote.clear();
    emit changed();
    QUrl url(QStringLiteral("https://geocoding-api.open-meteo.com/v1/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("name"), query);
    q.addQueryItem(QStringLiteral("count"), QStringLiteral("6"));
    q.addQueryItem(QStringLiteral("language"), QStringLiteral("en"));
    q.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    url.setQuery(q);
    QNetworkReply* reply = m_net.get(requestFor(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply, query, seq] {
        reply->deleteLater();
        if (seq != m_searchSeq) return; // a newer keystroke superseded us
        m_searching = false;
        if (reply->error() != QNetworkReply::NoError) {
            m_searchResults.clear();
            m_searchNote = QStringLiteral("Place search unavailable: ")
                + failureText(reply) + QLatin1Char('.');
            emit changed();
            return;
        }
        QJsonArray results = QJsonDocument::fromJson(reply->readAll())
                                 .object().value(QStringLiteral("results")).toArray();
        m_searchResults.clear();
        for (const QJsonValue& v : results) {
            QJsonObject r = v.toObject();
            QString region = r.value(QStringLiteral("admin1")).toString();
            QString country = r.value(QStringLiteral("country")).toString();
            if (!country.isEmpty())
                region = region.isEmpty() ? country
                                          : region + QStringLiteral(", ") + country;
            m_searchResults << QVariantMap{
                {QStringLiteral("name"), r.value(QStringLiteral("name")).toString()},
                {QStringLiteral("region"), region},
                {QStringLiteral("lat"), r.value(QStringLiteral("latitude")).toDouble()},
                {QStringLiteral("lon"), r.value(QStringLiteral("longitude")).toDouble()},
                {QStringLiteral("tz"), r.value(QStringLiteral("timezone")).toString()}};
        }
        m_searchNote = m_searchResults.isEmpty()
            ? QStringLiteral("No place found for \"") + query
                  + QStringLiteral("\". Try a city name.")
            : QString();
        emit changed();
    });
}

int WeatherBackend::addResolved(const QString& name, const QString& region,
                                double lat, double lon) {
    for (int i = 0; i < m_places.size(); ++i) {
        QVariantMap p = m_places.at(i).toMap();
        if (qAbs(p.value(QStringLiteral("lat")).toDouble() - lat) < 0.01
            && qAbs(p.value(QStringLiteral("lon")).toDouble() - lon) < 0.01) {
            m_selected = i;
            save();
            emit changed();
            return i;
        }
    }
    m_places << QVariantMap{
        {QStringLiteral("name"), name},
        {QStringLiteral("region"), region},
        {QStringLiteral("lat"), lat},
        {QStringLiteral("lon"), lon},
        {QStringLiteral("hasData"), false},
        {QStringLiteral("stale"), false}};
    m_selected = int(m_places.size()) - 1;
    m_error.clear();
    save();
    emit changed();
    fetchForecast(m_selected);
    return m_selected;
}

int WeatherBackend::addSearchResult(int index) {
    if (index < 0 || index >= m_searchResults.size()) return -1;
    QVariantMap r = m_searchResults.at(index).toMap();
    int placeIndex = addResolved(r.value(QStringLiteral("name")).toString(),
                                 r.value(QStringLiteral("region")).toString(),
                                 r.value(QStringLiteral("lat")).toDouble(),
                                 r.value(QStringLiteral("lon")).toDouble());
    clearSearch();
    return placeIndex;
}

void WeatherBackend::addPlace(const QString& name) {
    QString query = name.trimmed();
    if (query.isEmpty()) return;
    m_error.clear();
    QUrl url(QStringLiteral("https://geocoding-api.open-meteo.com/v1/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("name"), query);
    q.addQueryItem(QStringLiteral("count"), QStringLiteral("1"));
    q.addQueryItem(QStringLiteral("language"), QStringLiteral("en"));
    q.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    url.setQuery(q);
    beginRequest();
    QNetworkReply* reply = m_net.get(requestFor(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply, query] {
        reply->deleteLater();
        endRequest();
        if (reply->error() != QNetworkReply::NoError) {
            m_error = QStringLiteral("Could not look up \"") + query
                + QStringLiteral("\": ") + failureText(reply)
                + QStringLiteral(". Nothing was added.");
            emit changed();
            return;
        }
        QJsonArray results = QJsonDocument::fromJson(reply->readAll())
                                 .object().value(QStringLiteral("results")).toArray();
        if (results.isEmpty()) {
            m_error = QStringLiteral("Open-Meteo found no place called \"") + query
                + QStringLiteral("\". Try a city name, e.g. \"Pune\".");
            emit changed();
            return;
        }
        QJsonObject r = results.first().toObject();
        QString region = r.value(QStringLiteral("admin1")).toString();
        QString country = r.value(QStringLiteral("country")).toString();
        if (!country.isEmpty())
            region = region.isEmpty() ? country : region + QStringLiteral(", ") + country;
        addResolved(r.value(QStringLiteral("name")).toString(), region,
                    r.value(QStringLiteral("latitude")).toDouble(),
                    r.value(QStringLiteral("longitude")).toDouble());
    });
}

void WeatherBackend::removePlace(int index) {
    if (index < 0 || index >= m_places.size()) return;
    m_places.removeAt(index);
    if (index < m_selected) --m_selected;
    if (m_selected >= m_places.size())
        m_selected = qMax(0, int(m_places.size()) - 1);
    save();
    emit changed();
}

void WeatherBackend::refreshAll() {
    for (int i = 0; i < m_places.size(); ++i) fetchForecast(i);
    emit changed();
}

void WeatherBackend::refreshPlace(int index) { fetchForecast(index); }

void WeatherBackend::fetchForecast(int index) {
    if (index < 0 || index >= m_places.size()) return;
    QVariantMap place = m_places.at(index).toMap();
    QPair<double, double> key{
        place.value(QStringLiteral("lat")).toDouble(),
        place.value(QStringLiteral("lon")).toDouble()};
    if (!m_fetchQueue.contains(key)) m_fetchQueue << key;
    emit changed();
    processFetchQueue();
}
void WeatherBackend::processFetchQueue() {
    if (m_fetchActive) return;
    while (!m_fetchQueue.isEmpty()) {
        QPair<double, double> key = m_fetchQueue.takeFirst();
        for (int i = 0; i < m_places.size(); ++i) {
            QVariantMap p = m_places.at(i).toMap();
            if (p.value(QStringLiteral("lat")).toDouble() == key.first
                && p.value(QStringLiteral("lon")).toDouble() == key.second) {
                m_fetchActive = true;
                fetchForecastNow(i);
