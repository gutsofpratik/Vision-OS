// Backend batch1138 pinintake1138 harness: load() caps the
// stored list at 10,000 pins and refuses a pins.json past
// 4 MiB whole, but addPin()/updatePin() had no intake bound --
// the 10,001st pin reported success and vanished on the next
// launch, and one pasted multi-megabyte name/note saved
// "successfully" into a store the loader then refused whole,
// taking every existing pin with it. Intake must never persist
// a store the loader would refuse.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <cstdio>
static int failures = 0, checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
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
static QString nameAt(const MapsBackend& m, int i) {
    return m.pins().at(i).toMap()
        .value(QStringLiteral("name")).toString();
}
int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-maps-pinintake1138-test"));

    // Normal intake still works and round-trips.
    seed("[]");
    {
        MapsBackend m;
        check(m.addPin(QStringLiteral("Pune"), 18.5204, 73.8567,
                       QStringLiteral("home")),
              "normal addPin accepted");
        check(m.updatePin(0, QStringLiteral("Pune HQ"), 18.5, 73.8,
                          QStringLiteral("office")),
              "normal updatePin accepted");
        MapsBackend reloaded;
        check(reloaded.pins().size() == 1
                  && nameAt(reloaded, 0) == QStringLiteral("Pune HQ"),
              "normal pin survives reload");
    }
    // The defect: oversize name saved, then the whole store
    // was refused on reload and every pin vanished.
    {
        MapsBackend m;
        const QString huge(5 * 1024 * 1024, QLatin1Char('a'));
        check(!m.addPin(huge, 1.0, 2.0, QString()),
              "oversize-name addPin refused");
        check(!m.error().isEmpty(), "oversize refusal names an error");
        check(m.pins().size() == 1, "existing pin kept in memory");
        MapsBackend reloaded;
        check(reloaded.pins().size() == 1
                  && nameAt(reloaded, 0) == QStringLiteral("Pune HQ"),
              "existing pin survives reload after oversize refusal");
    }
    // Same through updatePin with an oversize note.
    {
        MapsBackend m;
        const QString huge(5 * 1024 * 1024, QLatin1Char('n'));
        check(!m.updatePin(0, QStringLiteral("Pune HQ"), 18.5, 73.8,
                           huge),
              "oversize-note updatePin refused");
        check(!m.error().isEmpty(), "update refusal names an error");
        MapsBackend reloaded;
        check(reloaded.pins().size() == 1
                  && nameAt(reloaded, 0) == QStringLiteral("Pune HQ"),
              "original pin survives reload after update refusal");
    }
    // A large-but-legal name still fits and round-trips.
    {
        MapsBackend m;
        const QString big(100 * 1024, QLatin1Char('b'));
        check(m.addPin(big, 3.0, 4.0, QString()),
              "100 KiB name addPin accepted");
        MapsBackend reloaded;
        check(reloaded.pins().size() == 2
                  && nameAt(reloaded, 1).size() == 100 * 1024,
              "100 KiB pin survives reload");
    }
    // The defect: the 10,001st pin reported success, then the
    // load cap silently dropped it on the next launch.
    {
        QJsonArray arr;
        for (int i = 0; i < 10000; ++i)
            arr << QJsonObject{{QStringLiteral("name"),
                                QStringLiteral("P%1").arg(i)},
                               {QStringLiteral("lat"), 1.0},
                               {QStringLiteral("lon"), 2.0}};
        seed(QJsonDocument(arr).toJson(QJsonDocument::Compact));
        MapsBackend m;
        check(m.pins().size() == 10000, "full store loads 10000");
        check(!m.addPin(QStringLiteral("OneTooMany"), 1.0, 2.0,
                        QString()),
              "10001st addPin refused");
        check(!m.error().isEmpty(), "full-list refusal names an error");
        check(m.pins().size() == 10000, "list stays at the cap");
        MapsBackend reloaded;
        check(reloaded.pins().size() == 10000
                  && nameAt(reloaded, 9999) == QStringLiteral("P9999"),
              "full store survives reload unchanged");
    }
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
