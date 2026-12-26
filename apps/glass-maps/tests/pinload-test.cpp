// Backend batch333: MapsBackend::load stored pins.json normalization.
// Load must apply the same rules validate()/addPin() apply: a pin
// the UI could never create (empty name, string/bool/null/missing
// or out-of-range coordinates, non-object entry) must not be
// invented as an empty-name 0,0 pin, shown, opened, or persisted
// back canonically on the next save.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <cstdio>
static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QString storePath() {
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/pins.json");
}
static void seed(const QByteArray& bytes) {
    QFile f(storePath());
    f.open(QIODevice::WriteOnly | QIODevice::Truncate);
    f.write(bytes);
    f.close();
}
static QStringList names(const MapsBackend& m) {
    QStringList out;
    for (const QVariant& v : m.pins())
        out << v.toMap().value(QStringLiteral("name")).toString();
    return out;
}
int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-maps-pinload-test"));

    // Mixed store: 3 real pins among every drift shape.
    seed(R"JSON([
      {"name":"  Pune  ","lat":18.5204,"lon":73.8567,"note":" home "},
      {"name":"SouthPole","lat":-90,"lon":180},
      {"name":"NullIslandReal","lat":0,"lon":0,"note":42},
      "junk", 42, null, [], {},
      {"name":"","lat":10,"lon":10},
      {"name":"   ","lat":10,"lon":10},
      {"name":7,"lat":10,"lon":10},
      {"lat":10,"lon":10},
      {"name":"StrLat","lat":"18.5","lon":73.8},
      {"name":"BoolLat","lat":true,"lon":73.8},
      {"name":"NullLon","lat":18.5,"lon":null},
      {"name":"MissingLon","lat":18.5},
      {"name":"LatHigh","lat":90.0001,"lon":0},
      {"name":"LatLow","lat":-91,"lon":0},
{"lat":0,"lon":180.5,"name":"LonHigh"}    ])JSON");
    {
        MapsBackend m;
        check(names(m) == QStringList{"Pune", "SouthPole", "NullIslandReal"},
              "only UI-creatable pins load, name trimmed (got "
                  + names(m).join(QLatin1Char(',')) + ")");
        if (m.pins().size() == 3) {
            const QVariantMap p0 = m.pins().at(0).toMap();
            check(p0.value(QStringLiteral("lat")).toDouble() == 18.5204
                      && p0.value(QStringLiteral("note")).toString()
                             == QStringLiteral("home"),
                  "valid pin fields preserved, note trimmed like addPin");
            check(m.pins().at(2).toMap().value(QStringLiteral("note"))
                          .toString().isEmpty(),
                  "wrong-typed note loads as empty, pin kept");
        }
        // Next save must not persist invented pins canonically.
        check(m.addPin(QStringLiteral("New"), 1.0, 2.0, QString()),
              "addPin after mixed load works");
        QFile f(storePath());
        f.open(QIODevice::ReadOnly);
        const QJsonArray saved =
            QJsonDocument::fromJson(f.readAll()).array();
        QStringList savedNames;
        for (const QJsonValue& v : saved)
            savedNames << v.toObject().value(QStringLiteral("name")).toString();
        check(savedNames
                  == QStringList{"Pune", "SouthPole", "NullIslandReal", "New"},
              "save persists no invented empty/0,0 pins (got "
                  + savedNames.join(QLatin1Char(',')) + ")");
    }
    // Corrupt / wrong-top-level / empty stores load as no pins.
    for (const QByteArray& bad : {QByteArray("{not json"),
                                  QByteArray(R"({"name":"x"})"),
                                  QByteArray(""), QByteArray("null")}) {
        seed(bad);
        MapsBackend m;
        check(m.pins().isEmpty(),
              "corrupt/wrong-shape store loads empty: " + bad.left(20));
    }
    // Oversize: Repeater in Main.qml instantiates every pin, so an
    // unbounded stored list freezes the sidebar. Cap the load.
    {
        QJsonArray arr;
        for (int i = 0; i < 10001; ++i)
            arr << QJsonObject{{QStringLiteral("name"),
                                QStringLiteral("P%1").arg(i)},
                               {QStringLiteral("lat"), 1.0},
                               {QStringLiteral("lon"), 2.0}};
        seed(QJsonDocument(arr).toJson(QJsonDocument::Compact));
        MapsBackend m;
        check(m.pins().size() == 10000,
              QStringLiteral("oversize store capped at 10000 (got %1)")
                  .arg(m.pins().size()));
    }
    std::printf(failures ? "\n%d failure(s)\n" : "\nALL PASS\n", failures);
    return failures ? 1 : 0;
}
