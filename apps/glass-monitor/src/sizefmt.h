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
    if (kb >= 1024 * 1024)
        return QString::number(kb / 1048576.0, 'f', 2) + QStringLiteral(" GB");
    if (kb >= 1024) {
        const double mb = kb / 1024.0;
        if (std::round(mb) >= 1024.0)
            return QString::number(kb / 1048576.0, 'f', 2) + QStringLiteral(" GB");
        return QString::number(mb, 'f', 0) + QStringLiteral(" MB");
    }
    return QString::number(kb) + QStringLiteral(" KB");
}
inline QString humanBytes(qint64 b) {
    if (b < 0) return QStringLiteral("—");
    if (b >= qint64(1) << 30)
        return QString::number(b / 1073741824.0, 'f', 2) + QStringLiteral(" GB");
    if (b >= qint64(1) << 20) {
        const double mb = b / 1048576.0;
        if (std::round(mb * 10.0) >= 10240.0)
            return QString::number(b / 1073741824.0, 'f', 2) + QStringLiteral(" GB");
        return QString::number(mb, 'f', 1) + QStringLiteral(" MB");
    }
    if (b >= 1024) {
        const double kb = b / 1024.0;
        if (std::round(kb) >= 1024.0)
            return QString::number(b / 1048576.0, 'f', 1) + QStringLiteral(" MB");
        return QString::number(kb, 'f', 0) + QStringLiteral(" KB");
    }
    return QString::number(b) + QStringLiteral(" B");
}

} // namespace monitorsize
