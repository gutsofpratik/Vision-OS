#include "gpu.h"
#include <QSet>
#include <cmath>
#include <limits>

namespace monitorgpu {
namespace {

// "<n> <unit>" with the units the kernel uses in fdinfo. Returns
// -1 for anything unparseable. time=true: ns/us/ms/s -> ns;
// time=false: B/KiB/MiB/GiB (plain number = bytes) -> bytes.
qint64 parseScaled(const QByteArray& value, bool time) {
    const QList<QByteArray> parts = value.simplified().split(' ');
    if (parts.isEmpty() || parts.size() > 2) return -1;
    bool ok = false;
    const double n = parts.value(0).toDouble(&ok);
    if (!ok || !std::isfinite(n) || n < 0) return -1;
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
    const double scaled = n * scale + 0.5;
    // Converting a double at/above 2^63 (or inf/NaN) to qint64 is
    // undefined behaviour, not a skip: refuse anything that does
    // not fit, per the header's "malformed lines are skipped".
    if (!std::isfinite(scaled)
        || scaled >= 9223372036854775808.0) // 2^63
        return -1;
    return qint64(scaled);
}

// Checked accumulation: a sum past INT64_MAX must read unknown
// (-1), never wrap to a plausible smaller figure (or, via the -1
// sentinel in aggregate(), restart from the next client).
bool addChecked(qint64& total, qint64 add) {
    if (add > std::numeric_limits<qint64>::max() - total)
        return false;
    total += add;
    return true;
}

} // namespace

Client parseFdinfo(const QByteArray& text) {
    Client c;
    qint64 engine = 0;
    bool haveEngine = false;
    qint64 resident = 0, memory = 0;
    bool haveResident = false, haveMemory = false;
    bool engineOverflow = false, residentOverflow = false,
         memoryOverflow = false;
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
            if (ns >= 0) {
                haveEngine = true;
                if (!addChecked(engine, ns)) engineOverflow = true;
            }
        } else if (key.startsWith("drm-resident-")) {
            const qint64 bytes = parseScaled(value, false);
            if (bytes >= 0) {
                haveResident = true;
                if (!addChecked(resident, bytes))
                    residentOverflow = true;
            }
        } else if (key.startsWith("drm-memory-")) {
            const qint64 bytes = parseScaled(value, false);
            if (bytes >= 0) {
                haveMemory = true;
                if (!addChecked(memory, bytes)) memoryOverflow = true;
            }
        }
        // drm-total-*/drm-shared-* are deliberately not used:
        // total double-counts shared pages across clients, and
        // resident (or amdgpu's memory-*) is the honest figure.
    }
    if (!c.isDrm) return Client{};
    if (haveEngine && !engineOverflow) c.engineNs = engine;
    // Resident present but overflowed stays unknown: falling back
    // to memory-* would under-report a figure we know is huge.
    if (haveResident) {
        if (!residentOverflow) c.memoryBytes = resident;
    } else if (haveMemory && !memoryOverflow) {
        c.memoryBytes = memory;
    }
    return c;
}

Totals aggregate(const QList<Client>& clients) {
    Totals t;
    QSet<QString> seen;
    qint64 engine = 0, memory = 0;
    bool haveEngine = false, haveMemory = false;
    bool engineOverflow = false, memoryOverflow = false;
    for (const Client& c : clients) {
        if (!c.isDrm) continue;
        if (!c.clientId.isEmpty()) {
            const QString id = c.driver + QLatin1Char('|') + c.pdev
                + QLatin1Char('|') + c.clientId;
            if (seen.contains(id)) continue;
            seen.insert(id);
        }
        t.clients++;
        if (c.engineNs >= 0) {
            haveEngine = true;
            if (!addChecked(engine, c.engineNs))
                engineOverflow = true;
        }
        if (c.memoryBytes >= 0) {
            haveMemory = true;
            if (!addChecked(memory, c.memoryBytes))
                memoryOverflow = true;
        }
    }
    if (haveEngine && !engineOverflow) t.engineNs = engine;
    if (haveMemory && !memoryOverflow) t.memoryBytes = memory;
    return t;
}

double percent(qint64 prevEngineNs, qint64 curEngineNs,
               double elapsedSec) {
    if (prevEngineNs < 0 || curEngineNs < prevEngineNs
        || !std::isfinite(elapsedSec) || elapsedSec <= 0)
        return -1.0;
    const double result = 100.0
        * double(curEngineNs - prevEngineNs) / (elapsedSec * 1e9);
    return std::isfinite(result) ? result : -1.0;
}

} // namespace monitorgpu
