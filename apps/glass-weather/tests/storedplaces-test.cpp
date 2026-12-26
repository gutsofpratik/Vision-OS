// Harness for WeatherBackend stored-state load (backend batch348):
// places.json is hand-editable / drift-prone, so load() must not
// invent places from wrong-typed or out-of-range coordinates, must
// not coerce string/number flags into pinned/current-location, must
// dedupe like addResolved, cap the list/snapshots, and must not let
// drifted notifiedAlerts suppress alerts forever. Real backend,
// temp XDG data dir; constructor refresh is queued network only and
// the harness exits before any reply can land.
#include "backend.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
static QString storePath() {
    QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/places.json");
}
static void seed(const QJsonObject& root) {
    QFile f(storePath());
    f.open(QIODevice::WriteOnly | QIODevice::Truncate);
    f.write(QJsonDocument(root).toJson());
    f.close();
}
static QVariantMap byName(const QVariantList& places, const QString& n) {
    for (const QVariant& v : places)
        if (v.toMap().value(QStringLiteral("name")).toString() == n)
            return v.toMap();
    return {};
}
static int countName(const QVariantList& places, const QString& n) {
    int c = 0;
    for (const QVariant& v : places)
        if (v.toMap().value(QStringLiteral("name")).toString() == n) c++;
    return c;
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-weather"));
    const qint64 now = QDateTime::currentSecsSinceEpoch();

    QJsonArray hourly;
    for (int i = 0; i < 500; ++i)
        hourly << QJsonObject{{"label", "1 PM"}, {"temp", 30.0}};
    hourly << QJsonValue(QStringLiteral("junk"));
    QJsonArray places{
        QJsonObject{{"name", "Pune"}, {"region", "Maharashtra"},
                    {"lat", 18.52}, {"lon", 73.86},
                    {"hasData", true}, {"temp", 30.0},
                    {"hourly", hourly},
                    {"nickname", QString(500, QLatin1Char('n'))},
                    {"note", 42}},
        // Wrong-typed / out-of-range coordinates: invented places.
        QJsonObject{{"name", "StringLat"}, {"lat", "18.5"}, {"lon", 73.0}},
        QJsonObject{{"name", "FarNorth"}, {"lat", 999.0}, {"lon", 73.0}},
        QJsonObject{{"name", "NullLon"}, {"lat", 18.0},
                    {"lon", QJsonValue::Null}},
        QJsonObject{{"name", 42}, {"lat", 10.0}, {"lon", 10.0}},
        QJsonObject{{"name", "   "}, {"lat", 11.0}, {"lon", 11.0}},
        // Coerced flags: QVariant toBool("true"/1) is true.
        QJsonObject{{"name", "FakePin"}, {"lat", 20.0}, {"lon", 70.0},
                    {"pinned", "true"}},
        QJsonObject{{"name", "FakeCurrent"}, {"lat", 21.0}, {"lon", 71.0},
                    {"isCurrentLocation", 1}, {"hasData", "true"},
                    {"temp", "hot"}},
        // Duplicate saved place (addResolved dedupes within 0.01).
        QJsonObject{{"name", "PuneAgain"}, {"lat", 18.521}, {"lon", 73.861}},
        // Two strict current-location places: second is shadowed.
        QJsonObject{{"name", "CurrentA"}, {"lat", 19.0}, {"lon", 72.0},
                    {"isCurrentLocation", true}},
        QJsonObject{{"name", "CurrentB"}, {"lat", 22.0}, {"lon", 72.0},
                    {"isCurrentLocation", true}},
        QJsonObject{{"name", "Mumbai"}, {"lat", 19.07}, {"lon", 72.87},
                    {"pinned", true}},
    };
    seed(QJsonObject{
        {"fahrenheit", "true"},
        {"selected", 11}, // Mumbai, after dropped rows before it
        {"notifiedAlerts", QJsonObject{
            {"string-ts", QString::number(now)},
            {"future-ts", double(now + 10LL * 365 * 24 * 3600)},
            {"recent-ts", double(now - 3600)}}},
        {"places", places}});
    {
        WeatherBackend b;
        QVariantList got = b.places();
        check(countName(got, QStringLiteral("Pune")) == 1,
              "valid place kept once");
        check(byName(got, QStringLiteral("StringLat")).isEmpty(),
              "string lat dropped, not coerced");
        check(byName(got, QStringLiteral("FarNorth")).isEmpty(),
              "out-of-range lat dropped");
        check(byName(got, QStringLiteral("NullLon")).isEmpty(),
              "null lon dropped, not 0,0");
        check(got.size() == 5,
              "only Pune/FakePin/FakeCurrent/CurrentA/Mumbai kept");
        check(!byName(got, QStringLiteral("FakePin"))
                   .value(QStringLiteral("pinned")).toBool(),
              "pinned \"true\" string does not pin");
        QVariantMap fc = byName(got, QStringLiteral("FakeCurrent"));
        check(!fc.value(QStringLiteral("isCurrentLocation")).toBool()
                  && !fc.contains(QStringLiteral("locationStale")),
              "isCurrentLocation 1 does not invent current place");
        check(!fc.value(QStringLiteral("hasData")).toBool()
                  && !fc.value(QStringLiteral("stale")).toBool(),
              "hasData \"true\"/temp \"hot\" invents no snapshot");
        check(byName(got, QStringLiteral("CurrentB")).isEmpty(),
              "second current-location place dropped");
        QVariantMap pune = byName(got, QStringLiteral("Pune"));
        check(pune.value(QStringLiteral("stale")).toBool(),
              "restored snapshot marked stale");
        check(pune.value(QStringLiteral("nickname")).toString().size()
                  == 40,
              "nickname capped at renamePlace 40");
        check(!pune.contains(QStringLiteral("note")),
              "wrong-typed note removed");
        check(pune.value(QStringLiteral("hourly")).toList().size() <= 48,
              "hourly snapshot capped on load");
        check(!b.fahrenheit(), "fahrenheit \"true\" string stays Celsius");
        check(b.selectedIndex() >= 0 && b.selectedIndex() < got.size()
                  && got.at(b.selectedIndex()).toMap()
                             .value(QStringLiteral("name")).toString()
                         == QStringLiteral("Mumbai"),
              "selection follows its place past dropped rows");
        check(got.first().toMap().value(QStringLiteral("name")).toString()
                  == QStringLiteral("Mumbai"),
              "strict pinned place floats first");
        b.setFahrenheit(true); // forces save(): canonical rewrite
        QFile f(storePath());
        f.open(QIODevice::ReadOnly);
        QJsonObject saved = QJsonDocument::fromJson(f.readAll()).object();
        QJsonObject notified = saved.value(QStringLiteral("notifiedAlerts"))
                                   .toObject();
        check(notified.size() == 1 && notified.contains(
                  QStringLiteral("recent-ts")),
              "drifted notifiedAlerts not persisted (string/future)");
        check(saved.value(QStringLiteral("places")).toArray().size() == 5,
              "invented places not persisted canonically");
    }
    // Unbounded list: refreshAll queues a fetch per place.
    QJsonArray many;
    for (int i = 0; i < 150; ++i)
        many << QJsonObject{{"name", QStringLiteral("P%1").arg(i)},
                            {"lat", -80.0 + i}, {"lon", 0.0}};
    seed(QJsonObject{{"places", many}});
    {
        WeatherBackend b;
        check(b.places().size() == 100, "stored places capped at 100");
    }
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
