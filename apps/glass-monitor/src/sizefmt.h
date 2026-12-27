#pragma once
// Activity Monitor size text (backend batch944): extracted from
// backend.cpp so tests/sizeround-test.cpp can pin the rounding
// boundaries through the real formatters. The unit was chosen
// before rounding, so a value just under the next unit printed
// "1024 MB" / "1024.0 MB" / "1024 KB" instead of promoting to
// 1.00 GB / 1.0 MB. monitorSize944: promote when the rounded
// value reaches 1024; every other size is byte-identical.
#include <QString>
#include <QtGlobal>
#include <cmath>

namespace monitorsize {

inline QString human(qint64 kb) { // input KiB
    // batch1178 (sizetb1178): GB was the ceiling in both
    // formatters, so a 2 TB disk and cumulative disk/network
    // totals printed "2048.00 GB" while Disks/Archive promote
    // to TB/PB. Same units and rounding-promotion rule at
    // every step; sizes under 1 TiB are byte-identical.
    static const char* units[] = {"KB", "MB", "GB", "TB", "PB"};
    double v = double(kb);
    int u = 0;
    while (u < 4 && v >= 1024.0) { v /= 1024.0; ++u; }
    const int decimals = u >= 2 ? 2 : 0;
    if (u < 4 && std::round(v * (decimals ? 100.0 : 1.0))
                     >= 1024.0 * (decimals ? 100.0 : 1.0)) {
        v /= 1024.0; ++u;
    }
    return QString::number(v, 'f', u >= 2 ? 2 : 0)
        + QLatin1Char(' ') + QLatin1String(units[u]);
}
inline QString humanBytes(qint64 b) {
    if (b < 0) return QStringLiteral("—");
    static const char* units[] = {"B", "KB", "MB", "GB", "TB", "PB"};
    double v = double(b);
    int u = 0;
    while (u < 5 && v >= 1024.0) { v /= 1024.0; ++u; }
    const int decimals = u >= 3 ? 2 : (u == 2 ? 1 : 0);
    const double scale = decimals == 2 ? 100.0
                       : (decimals == 1 ? 10.0 : 1.0);
    if (u < 5 && std::round(v * scale) >= 1024.0 * scale) {
        v /= 1024.0; ++u;
    }
    return QString::number(v, 'f', u >= 3 ? 2 : (u == 2 ? 1 : 0))
        + QLatin1Char(' ') + QLatin1String(units[u]);
}

} // namespace monitorsize
