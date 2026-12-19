#include "permissions.h"

namespace FilePermissions {
namespace {
int bitFor(const QString& who, const QString& kind) {
    const int shift = who == QStringLiteral("owner") ? 6
                    : who == QStringLiteral("group") ? 3
                    : who == QStringLiteral("everyone") ? 0 : -1;
    const int bit = kind == QStringLiteral("read") ? 4
                  : kind == QStringLiteral("write") ? 2
                  : kind == QStringLiteral("execute") ? 1 : 0;
    if (shift < 0 || bit == 0) return 0;
    return bit << shift;
}
} // namespace

bool has(int mode, const QString& who, const QString& kind) {
    const int bit = bitFor(who, kind);
    return bit != 0 && (mode & bit) != 0;
}

int withBit(int mode, const QString& who, const QString& kind, bool on) {
    const int bit = bitFor(who, kind);
    if (bit == 0) return mode;
    return on ? (mode | bit) : (mode & ~bit);
}

QString accessLabel(int mode, const QString& who) {
    const bool r = has(mode, who, QStringLiteral("read"));
    const bool w = has(mode, who, QStringLiteral("write"));
    if (r && w) return QStringLiteral("Read & Write");
    if (r) return QStringLiteral("Read only");
    if (w) return QStringLiteral("Write only");
    return QStringLiteral("No Access");
}

QString symbolic(int mode) {
    mode &= 07777;
    QString out;
    const char* kinds = "rwx";
    for (int cls = 0; cls < 3; ++cls) {
        const int shift = 6 - cls * 3;
        for (int k = 0; k < 3; ++k) {
            const int bit = (4 >> k) << shift;
            char c = (mode & bit) ? kinds[k] : '-';
            if (k == 2) { // execute slot carries the special bits
                const int special = cls == 0 ? 04000
                                  : cls == 1 ? 02000 : 01000;
                if (mode & special)
                    c = (mode & bit)
                        ? (cls == 2 ? 't' : 's')
                        : (cls == 2 ? 'T' : 'S');
            }
            out += QLatin1Char(c);
        }
    }
    return out;
}

QString octal(int mode) {
    mode &= 07777;
    return mode > 0777
        ? QString::number(mode, 8)
        : QStringLiteral("%1").arg(mode, 3, 8, QLatin1Char('0'));
}

} // namespace FilePermissions
