#include "gpu.h"
#include <QSet>

namespace monitorgpu {
namespace {

// "<n> <unit>" with the units the kernel uses in fdinfo. Returns
// -1 for anything unparseable. time=true: ns/us/ms/s -> ns;
// time=false: B/KiB/MiB/GiB (plain number = bytes) -> bytes.
qint64 parseScaled(const QByteArray& value, bool time) {
    const QList<QByteArray> parts = value.simplified().split(' ');
    if (parts.isEmpty()) return -1;
    bool ok = false;
    const double n = parts.value(0).toDouble(&ok);
    if (!ok || n < 0) return -1;
    const QByteArray unit = parts.value(1);
    double scale = 1.0;
    if (time) {
        if (unit.isEmpty() || unit == "ns") scale = 1.0;
        else if (unit == "us") scale = 1e3;
        else if (unit == "ms") scale = 1e6;
        else if (unit == "s") scale = 1e9;
        else return -1;
    } else {
        if (unit.isEmpty() || unit == "B") scale = 1.0;
        else if (unit == "KiB") scale = 1024.0;
        else if (unit == "MiB") scale = 1024.0 * 1024.0;
        else if (unit == "GiB") scale = 1024.0 * 1024.0 * 1024.0;
        else return -1;
    }
    return qint64(n * scale + 0.5);
}

} // namespace

Client parseFdinfo(const QByteArray& text) {
    Client c;
    qint64 engine = 0;
    bool haveEngine = false;
    qint64 resident = 0, memory = 0;
    bool haveResident = false, haveMemory = false;
    for (const QByteArray& raw : text.split('\n')) {
        const int colon = raw.indexOf(':');
        if (colon <= 0) continue;
        const QByteArray key = raw.left(colon).trimmed();
        const QByteArray value = raw.mid(colon + 1).trimmed();
        if (key == "drm-driver") {
            c.isDrm = true;
            c.driver = QString::fromUtf8(value);
        } else if (key == "drm-pdev") {
            c.pdev = QString::fromUtf8(value);
        } else if (key == "drm-client-id") {
            c.clientId = QString::fromUtf8(value);
        } else if (key.startsWith("drm-engine-")
                   && !key.startsWith("drm-engine-capacity-")) {
            const qint64 ns = parseScaled(value, true);
            if (ns >= 0) { engine += ns; haveEngine = true; }
        } else if (key.startsWith("drm-resident-")) {
            const qint64 bytes = parseScaled(value, false);
            if (bytes >= 0) { resident += bytes; haveResident = true; }
        } else if (key.startsWith("drm-memory-")) {
            const qint64 bytes = parseScaled(value, false);
            if (bytes >= 0) { memory += bytes; haveMemory = true; }
        }
        // drm-total-*/drm-shared-* are deliberately not used:
        // total double-counts shared pages across clients, and
        // resident (or amdgpu's memory-*) is the honest figure.
    }
    if (!c.isDrm) return Client{};
    if (haveEngine) c.engineNs = engine;
    if (haveResident) c.memoryBytes = resident;
    else if (haveMemory) c.memoryBytes = memory;
    return c;
}

Totals aggregate(const QList<Client>& clients) {
    Totals t;
    QSet<QString> seen;
    for (const Client& c : clients) {
        if (!c.isDrm) continue;
        if (!c.clientId.isEmpty()) {
            const QString id = c.driver + QLatin1Char('|') + c.pdev
                + QLatin1Char('|') + c.clientId;
            if (seen.contains(id)) continue;
            seen.insert(id);
        }
        t.clients++;
        if (c.engineNs >= 0)
            t.engineNs = (t.engineNs < 0 ? 0 : t.engineNs) + c.engineNs;
        if (c.memoryBytes >= 0)
            t.memoryBytes = (t.memoryBytes < 0 ? 0 : t.memoryBytes)
                + c.memoryBytes;
    }
    return t;
}

double percent(qint64 prevEngineNs, qint64 curEngineNs,
               double elapsedSec) {
    if (prevEngineNs < 0 || curEngineNs < prevEngineNs
        || elapsedSec <= 0)
        return -1.0;
    return 100.0 * double(curEngineNs - prevEngineNs)
        / (elapsedSec * 1e9);
}

} // namespace monitorgpu
