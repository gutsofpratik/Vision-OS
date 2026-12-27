#include "backend.h"
#include <cmath>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>
#include <QVariantMap>
#include <cmath>

namespace {
// Handler opens (security batch66): QDesktopServices openUrl
// handed the map link to the user's chosen handler with the full
// inherited env, so LD_PRELOAD/BASH_ENV and a shadow-first PATH
// rode into that handler (often first-party glass-files/
// glass-browser). Trusted xdg-open (xdg-utils is a declared
// dependency) resolves the same mimeapps handler and spawns it
// scrubbed (batch58/65 route); absent/unstartable is the honest
// false, never an env-inheriting fallback. Temp fake only under
// explicit GLASS_MAPS_TEST_HARNESS=1; a home shadow never is.
bool openUrlTrustedHandler(const QUrl& url) {
    QString exe;
    if (qEnvironmentVariable("GLASS_MAPS_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found = QStandardPaths::findExecutable(
            QStringLiteral("xdg-open"));
        if (!found.isEmpty()) {
            const QString canon =
                QFileInfo(found).canonicalFilePath();
            if (canon.startsWith(QStringLiteral("/tmp/"))
                || canon.startsWith(QStringLiteral("/var/tmp/"))
                || canon.startsWith(QStringLiteral("/dev/shm/")))
                exe = canon;
        }
    }
    if (exe.isEmpty())
        for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                              "/usr/sbin", "/usr/bin", "/sbin",
                              "/bin"}) {
            const QString cand = QLatin1String(d)
                + QStringLiteral("/xdg-open");
            if (QFileInfo(cand).isExecutable()) { exe = cand; break; }
        }
    if (exe.isEmpty()) return false;
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    for (const char* key : {"BASH_ENV", "ENV", "SHELLOPTS",
                            "BASHOPTS", "IFS", "CDPATH",
                            "PYTHONPATH", "PYTHONHOME",
                            "PYTHONSTARTUP", "PERL5LIB",
                            "PERL5OPT", "RUBYLIB", "RUBYOPT",
                            "NODE_OPTIONS", "GIT_SSH",
                            "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                            "SSH_ASKPASS",
                            "QT_PLUGIN_PATH", "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "GLIBC_TUNABLES",
                            "OPENSSL_CONF", "OPENSSL_MODULES",
                            "OPENSSL_ENGINES", "GIO_EXTRA_MODULES",
                            "GTK_MODULES", "GTK_PATH",
                            "GST_PLUGIN_PATH", "GST_PLUGIN_SYSTEM_PATH",
                            "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                            "GCONV_PATH", "LOCPATH",
                            "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
                            "VK_LAYER_PATH",
                            "GLIBC_TUNABLES", "FONTCONFIG_FILE",
                            "FONTCONFIG_PATH", "SSL_CERT_FILE",
                            "SSL_CERT_DIR"})
        env.remove(QLatin1String(key));
    env.insert(QStringLiteral("PATH"), QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
        "/sbin:/bin"));
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments({url.toString(QUrl::FullyEncoded)});
    proc.setProcessEnvironment(env);
    return proc.startDetached();
}

// Backend batch1138: load() caps the stored list at 10,000
// pins and refuses a pins.json past 4 MiB whole, but
// addPin()/updatePin() had no intake bound -- the 10,001st
// pin reported success and vanished on the next launch, and
// one pasted multi-megabyte name/note saved "successfully"
// into a store the loader then refused whole, taking every
// existing pin with it. One shared bound, judged on the
// candidate list at intake: never persist a store the loader
// would refuse. Serialise compact (the indented form could
// also expand a near-bound store past the bound on re-save).
constexpr qint64 kMaxPinsBytes = 4 * 1024 * 1024;
constexpr int kMaxStoredPins = 10000;
QByteArray serializePins(const QVariantList& pins) {
    QJsonArray arr;
    for (const QVariant& v : pins) {
        const QVariantMap p = v.toMap();
        arr << QJsonObject{
            {QStringLiteral("name"), p.value(QStringLiteral("name")).toString()},
            {QStringLiteral("lat"), p.value(QStringLiteral("lat")).toDouble()},
            {QStringLiteral("lon"), p.value(QStringLiteral("lon")).toDouble()},
            {QStringLiteral("note"), p.value(QStringLiteral("note")).toString()}};
    }
    return QJsonDocument(arr).toJson(QJsonDocument::Compact);
}
} // namespace

MapsBackend::MapsBackend(QObject* parent) : QObject(parent) { load(); }

QString MapsBackend::storePath() const {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/pins.json");
}

void MapsBackend::load() {
    // Security batch351: pins.json is a local file that can be
    // hand-edited, corrupted, or planted. Opening any path and
    // readAll()ing it blocks forever on a FIFO and streams
    // unbounded from a device. Regular file only, bounded read.
    // Backend batch333: load applies the same rules validate()/
    // addPin() apply. toString()/toDouble() on drifted values
    // invented pins the UI could never create (non-object, empty
    // or non-string name, string/bool/null/missing coordinates
    // -> empty name at 0,0; out-of-range kept verbatim), showed
    // and opened them, then save() persisted them canonically.
    // Only a real stored pin loads: object, non-empty string
    // name, finite in-range JSON-number coordinates. A
    // wrong-typed note loads empty (same as absent), pin kept.
    // The sidebar Repeater instantiates every pin, so the
    // stored list is capped like other stored lists
    // (kMaxPinsBytes/kMaxStoredPins, batch1138).
    const QString path = storePath();
    if (!QFileInfo(path).isFile()) return; // first run / not regular
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return;
    const QByteArray raw = f.read(kMaxPinsBytes + 1);
    if (raw.size() > kMaxPinsBytes) return;
    QJsonParseError e;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) return;
    for (const QJsonValue& v : doc.array()) {
        if (m_pins.size() >= kMaxStoredPins) break;
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        const QJsonValue name = o.value(QStringLiteral("name"));
        const QJsonValue lat = o.value(QStringLiteral("lat"));
        const QJsonValue lon = o.value(QStringLiteral("lon"));
        const QJsonValue note = o.value(QStringLiteral("note"));
        if (!name.isString() || name.toString().trimmed().isEmpty())
            continue;
        if (!lat.isDouble() || !lon.isDouble()) continue;
        const double la = lat.toDouble();
        const double lo = lon.toDouble();
        if (!std::isfinite(la) || la < -90.0 || la > 90.0) continue;
        if (!std::isfinite(lo) || lo < -180.0 || lo > 180.0) continue;
        m_pins << QVariantMap{
            {QStringLiteral("name"), name.toString().trimmed()},
            {QStringLiteral("lat"), la},
            {QStringLiteral("lon"), lo},
            {QStringLiteral("note"),
             note.isString() ? note.toString().trimmed() : QString()}};
    }
}

void MapsBackend::save() const {
    QFile f(storePath());
    if (f.open(QIODevice::WriteOnly))
        f.write(serializePins(m_pins));
}

bool MapsBackend::validate(const QString& name, double lat, double lon) {
    if (name.trimmed().isEmpty()) {
        m_error = QStringLiteral("Give the pin a name first.");
    } else if (!std::isfinite(lat) || lat < -90.0 || lat > 90.0) {
        // QML parseFloat("") / parseFloat("abc") is NaN, and NaN
        // fails every range comparison (security batch351).
        m_error = QStringLiteral("Latitude must be between -90 and 90.");
    } else if (!std::isfinite(lon) || lon < -180.0 || lon > 180.0) {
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
    // Batch1138 intake bound (see serializePins): a full list
    // or a candidate store past the loader's byte bound is
    // refused whole, existing pins untouched.
    if (m_pins.size() >= kMaxStoredPins) {
        m_error = QStringLiteral("Your pin list is full.");
        emit changed();
        return false;
    }
    QVariantList candidate = m_pins;
    candidate << QVariantMap{{QStringLiteral("name"), name.trimmed()},
                             {QStringLiteral("lat"), lat},
                             {QStringLiteral("lon"), lon},
                             {QStringLiteral("note"), note.trimmed()}};
    if (serializePins(candidate).size() > kMaxPinsBytes) {
        m_error = QStringLiteral(
            "That pin name or note is too long to save.");
        emit changed();
        return false;
    }
    m_pins = candidate;
    save();
    emit changed();
    return true;
}

bool MapsBackend::updatePin(int index, const QString& name, double lat,
                            double lon, const QString& note) {
    if (index < 0 || index >= m_pins.size()) return false;
    if (!validate(name, lat, lon)) return false;
    QVariantList candidate = m_pins;
    candidate[index] = QVariantMap{{QStringLiteral("name"), name.trimmed()},
                                   {QStringLiteral("lat"), lat},
                                   {QStringLiteral("lon"), lon},
                                   {QStringLiteral("note"), note.trimmed()}};
    if (serializePins(candidate).size() > kMaxPinsBytes) {
        m_error = QStringLiteral(
            "That pin name or note is too long to save.");
        emit changed();
        return false;
    }
    m_pins = candidate;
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
    if (index < 0 || index >= m_pins.size()) {
        m_error = QStringLiteral("Select a pin first.");
        emit changed();
        return;
    }
    QVariantMap p = m_pins.at(index).toMap();
    QString lat = QString::number(p.value(QStringLiteral("lat")).toDouble(), 'f', 6);
    QString lon = QString::number(p.value(QStringLiteral("lon")).toDouble(), 'f', 6);
    QUrl url(QStringLiteral("https://www.openstreetmap.org/"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("mlat"), lat);
    q.addQueryItem(QStringLiteral("mlon"), lon);
    url.setQuery(q);
    url.setFragment(QStringLiteral("map=15/") + lat + QLatin1Char('/') + lon);
    if (!openUrlTrustedHandler(url)) {
        m_error = QStringLiteral("No browser could be opened for that pin.");
    } else if (!m_error.isEmpty()) {
        m_error.clear(); // success clears a stale error (F10)
    } else {
        return;
    }
    emit changed();
}

void MapsBackend::openSearch(const QString& query) {
    if (query.trimmed().isEmpty()) {
        m_error = QStringLiteral("Type a place to search for first.");
        emit changed();
        return;
    }
    QUrl url(QStringLiteral("https://www.openstreetmap.org/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("query"), query.trimmed());
    url.setQuery(q);
    if (!openUrlTrustedHandler(url)) {
        m_error = QStringLiteral("No browser could be opened for that search.");
    } else if (!m_error.isEmpty()) {
        m_error.clear(); // success clears a stale error (F10)
    } else {
        return;
    }
    emit changed();
}
