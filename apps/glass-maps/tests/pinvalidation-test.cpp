// Security batch351: pin coordinate validation. QML feeds
// parseFloat(latField.text) straight into addPin/updatePin, so a
// blank or non-numeric field arrives as NaN. NaN fails every
// < / > range comparison, so validate() used to accept it, save
// it (JSON null), and reload it as 0,0. A hand-edited/corrupt
// pins.json likewise loaded out-of-range / wrong-type entries
// unchecked, and a FIFO/device at pins.json blocked or streamed
// unbounded in load()'s readAll().
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>
#include <limits>
#include <sys/stat.h>
static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QString storeDir() {
    return QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
}
static bool writeStore(const QByteArray& bytes) {
    QDir().mkpath(storeDir());
    QFile f(storeDir() + QStringLiteral("/pins.json"));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    return f.write(bytes) == bytes.size();
}

int main(int argc, char* argv[]) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    QCoreApplication app(argc, argv);
    app.setOrganizationName("GlassOS");
    app.setApplicationName("glass-maps-test");
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 1;
    qputenv("HOME", (tmp.path() + "/home").toLocal8Bit());
    QDir().mkpath(tmp.path() + "/home");
    qputenv("XDG_DATA_HOME", (tmp.path() + "/data").toLocal8Bit());
    qputenv("XDG_CONFIG_HOME", (tmp.path() + "/config").toLocal8Bit());
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();

    // Malformed pins.json: only the valid entry may load.
    check(writeStore(
        "[{\"name\":\"Home\",\"lat\":18.52,\"lon\":73.85,\"note\":\"\"},"
        "{\"name\":\"BadLat\",\"lat\":999,\"lon\":0,\"note\":\"\"},"
        "{\"name\":\"BadLon\",\"lat\":0,\"lon\":-999,\"note\":\"\"},"
        "{\"name\":\"StrLat\",\"lat\":\"abc\",\"lon\":0,\"note\":\"\"},"
        "{\"name\":\"NullLat\",\"lat\":null,\"lon\":0,\"note\":\"\"},"
        "{\"name\":\"\",\"lat\":10,\"lon\":10,\"note\":\"\"},"
        "\"not-an-object\",42]"),
        "planted malformed pins.json");
    {
        MapsBackend m;
        check(m.pins().size() == 1,
              "load keeps only valid pin, drops out-of-range/"
              "wrong-type/empty-name entries (got "
                  + QString::number(m.pins().size()) + ")");
        check(!m.pins().isEmpty()
                  && m.pins().first().toMap()
                             .value(QStringLiteral("name")).toString()
                         == QStringLiteral("Home"),
              "valid pin survives load exact");

        // NaN (blank/garbage QML field) must be rejected honestly.
        check(!m.addPin("Nowhere", nan, 73.85, ""),
              "addPin NaN latitude rejected");
        check(m.error().contains(QStringLiteral("Latitude")),
              "NaN latitude error names latitude (" + m.error() + ")");
        check(!m.addPin("Nowhere", 18.52, nan, ""),
              "addPin NaN longitude rejected");
        check(m.error().contains(QStringLiteral("Longitude")),
              "NaN longitude error names longitude (" + m.error() + ")");
        check(!m.addPin("Nowhere", inf, 0, "")
                  && !m.addPin("Nowhere", 0, -inf, ""),
              "addPin infinite coordinates rejected");
        check(m.pins().size() == 1, "rejected pins not stored");

        check(!m.updatePin(0, "Home", nan, 73.85, ""),
              "updatePin NaN latitude rejected");
        check(m.pins().first().toMap()
                      .value(QStringLiteral("lat")).toDouble() == 18.52,
              "rejected update leaves original pin exact");

        // Boundaries and normal pins still work.
        check(m.addPin("Pole", 90, 180, ""), "boundary 90/180 accepted");
        check(m.addPin("Pole2", -90, -180, ""),
              "boundary -90/-180 accepted");
        check(!m.addPin("Over", 90.0001, 0, "")
                  && !m.addPin("Over", 0, 180.0001, ""),
              "just-over-boundary rejected");
    }
    {
        MapsBackend m; // reload what save() wrote
        check(m.pins().size() == 3,
              "saved pins reload exact count (got "
                  + QString::number(m.pins().size()) + ")");
    }

    // FIFO at pins.json must not block load() forever.
    QFile::remove(storeDir() + QStringLiteral("/pins.json"));
    check(::mkfifo(QFile::encodeName(
                       storeDir() + QStringLiteral("/pins.json"))
                       .constData(), 0600) == 0,
          "planted FIFO pins.json");
    {
        MapsBackend m;
        check(m.pins().isEmpty(), "FIFO pins.json refused, load returns");
    }

    std::printf(failures ? "\n%d failure(s)\n" : "\nALL PASS\n", failures);
    return failures ? 1 : 0;
}
