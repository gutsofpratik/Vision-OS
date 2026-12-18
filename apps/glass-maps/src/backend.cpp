#include "backend.h"
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>
#include <QVariantMap>

MapsBackend::MapsBackend(QObject* parent) : QObject(parent) { load(); }

QString MapsBackend::storePath() const {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/pins.json");
}

void MapsBackend::load() {
    QFile f(storePath());
    if (!f.open(QIODevice::ReadOnly)) return; // first run: no pins yet
    QJsonArray arr = QJsonDocument::fromJson(f.readAll()).array();
    for (const QJsonValue& v : arr) {
        QJsonObject o = v.toObject();
        m_pins << QVariantMap{
            {QStringLiteral("name"), o.value(QStringLiteral("name")).toString()},
            {QStringLiteral("lat"), o.value(QStringLiteral("lat")).toDouble()},
            {QStringLiteral("lon"), o.value(QStringLiteral("lon")).toDouble()},
            {QStringLiteral("note"), o.value(QStringLiteral("note")).toString()}};
    }
}

void MapsBackend::save() const {
    QJsonArray arr;
    for (const QVariant& v : m_pins) {
        QVariantMap p = v.toMap();
        arr << QJsonObject{
            {QStringLiteral("name"), p.value(QStringLiteral("name")).toString()},
            {QStringLiteral("lat"), p.value(QStringLiteral("lat")).toDouble()},
            {QStringLiteral("lon"), p.value(QStringLiteral("lon")).toDouble()},
            {QStringLiteral("note"), p.value(QStringLiteral("note")).toString()}};
    }
    QFile f(storePath());
    if (f.open(QIODevice::WriteOnly))
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
}

bool MapsBackend::validate(const QString& name, double lat, double lon) {
    if (name.trimmed().isEmpty()) {
        m_error = QStringLiteral("Give the pin a name first.");
    } else if (lat < -90.0 || lat > 90.0) {
        m_error = QStringLiteral("Latitude must be between -90 and 90.");
    } else if (lon < -180.0 || lon > 180.0) {
        m_error = QStringLiteral("Longitude must be between -180 and 180.");
    } else {
        m_error.clear();
        return true;
    }
    emit changed();
    return false;
}

bool MapsBackend::addPin(const QString& name, double lat, double lon,
                         const QString& note) {
    if (!validate(name, lat, lon)) return false;
    m_pins << QVariantMap{{QStringLiteral("name"), name.trimmed()},
                          {QStringLiteral("lat"), lat},
                          {QStringLiteral("lon"), lon},
                          {QStringLiteral("note"), note.trimmed()}};
    save();
    emit changed();
    return true;
}

bool MapsBackend::updatePin(int index, const QString& name, double lat,
                            double lon, const QString& note) {
    if (index < 0 || index >= m_pins.size()) return false;
    if (!validate(name, lat, lon)) return false;
    m_pins[index] = QVariantMap{{QStringLiteral("name"), name.trimmed()},
                                {QStringLiteral("lat"), lat},
                                {QStringLiteral("lon"), lon},
                                {QStringLiteral("note"), note.trimmed()}};
    save();
    emit changed();
    return true;
}

void MapsBackend::removePin(int index) {
    if (index < 0 || index >= m_pins.size()) return;
    m_pins.removeAt(index);
    m_error.clear();
    save();
    emit changed();
}

void MapsBackend::openPin(int index) {
    if (index < 0 || index >= m_pins.size()) return;
    QVariantMap p = m_pins.at(index).toMap();
    QString lat = QString::number(p.value(QStringLiteral("lat")).toDouble(), 'f', 6);
    QString lon = QString::number(p.value(QStringLiteral("lon")).toDouble(), 'f', 6);
    QUrl url(QStringLiteral("https://www.openstreetmap.org/"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("mlat"), lat);
    q.addQueryItem(QStringLiteral("mlon"), lon);
    url.setQuery(q);
    url.setFragment(QStringLiteral("map=15/") + lat + QLatin1Char('/') + lon);
    QDesktopServices::openUrl(url);
}

void MapsBackend::openSearch(const QString& query) {
    if (query.trimmed().isEmpty()) return;
    QUrl url(QStringLiteral("https://www.openstreetmap.org/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("query"), query.trimmed());
    url.setQuery(q);
    QDesktopServices::openUrl(url);
}
