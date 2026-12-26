#pragma once
#include <QString>
#include <QUrl>

// batch611: AppStream catalogs are remote-supplied metadata
// (any configured Flatpak remote, app-info cache), yet their
// icon/screenshot/thumbnail URLs went verbatim into QML Image
// sources — a catalog entry could aim the Store at
// http://169.254.169.254/, https://127.0.0.1:8443/,
// https://router.local/, a credentialed URL, or (thumbnail,
// which had no scheme check at all) file:///etc/passwd, and
// merely opening Discover/detail fetched it. A remote image
// URL is therefore only honoured when it is a public https
// URL: no credentials, no loopback/private/link-local/
// reserved IP literal (including inet_aton spellings such as
// 2130706433, 0x7f000001, 0177.0.0.1, 127.1), no localhost /
// *.local / *.internal / single-label intranet host.
// Returns the trimmed URL when honoured, "" when refused.
// DNS names are judged by name only; a public name resolving
// to a private address (rebinding) is the resolver's surface,
// not something a URL string can prove.
namespace storeimageurl {

inline bool ipv4IsPublic(quint32 ip) {
    const quint32 a = ip >> 24, b = (ip >> 16) & 0xff;
    if (a == 0 || a == 10 || a == 127) return false;      // this/priv/loop
    if (a == 100 && b >= 64 && b <= 127) return false;    // CGNAT
    if (a == 169 && b == 254) return false;               // link-local
    if (a == 172 && b >= 16 && b <= 31) return false;     // private
    if (a == 192 && b == 168) return false;               // private
    if (a == 192 && b == 0) return false;                 // 192.0.0/24+TEST
    if (a == 198 && (b == 18 || b == 19)) return false;   // benchmark
    if (a == 198 && b == 51) return false;                // TEST-NET-2
    if (a == 203 && b == 0) return false;                  // TEST-NET-3
    if (a >= 224) return false;                           // mcast/reserved
    return true;
}

// Parse one inet_aton part: decimal, 0-prefixed octal, 0x hex.
inline bool atonPart(const QString& s, quint64& out) {
    if (s.isEmpty()) return false;
    int base = 10;
    QString digits = s;
    if (s.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)) {
        base = 16;
        digits = s.mid(2);
    } else if (s.size() > 1 && s.startsWith(QLatin1Char('0'))) {
        base = 8;
    }
    if (digits.isEmpty()) return false;
    bool ok = false;
    out = digits.toULongLong(&ok, base);
    return ok;
}

// True when host is an IPv4 literal in any inet_aton spelling;
// sets *ip. Numeric-looking but invalid hosts also return
// true with *valid=false so they are refused, not treated as
// DNS names.
inline bool ipv4Literal(const QString& host, quint32& ip, bool& valid) {
    valid = false;
    const QStringList parts = host.split(QLatin1Char('.'));
    for (const QString& p : parts) {
        quint64 v = 0;
        if (!atonPart(p, v)) return false;
    }
    if (parts.size() > 4) return true; // numeric, invalid
    QList<quint64> vals;
    for (const QString& p : parts) {
        quint64 v = 0;
        atonPart(p, v);
        vals.append(v);
    }
    // inet_aton: last part fills the remaining bytes.
    const int n = vals.size();
    for (int i = 0; i < n - 1; ++i)
        if (vals[i] > 255) return true;
    const quint64 lastMax = (n == 4) ? 255
        : (quint64(1) << (8 * (4 - n + 1))) - 1;
    if (vals.last() > lastMax) return true;
    quint32 addr = quint32(vals.last());
    for (int i = 0; i < n - 1; ++i)
        addr |= quint32(vals[i]) << (8 * (3 - i));
    ip = addr;
    valid = true;
    return true;
}

inline bool ipv6IsPublic(const QString& host) {
    // host without brackets, as QUrl::host() returns it.
    QString h = host.toLower();
    const int zone = h.indexOf(QLatin1Char('%'));
    if (zone >= 0) h = h.left(zone); // zone id: judge the address
    // Expand to 8 groups; a trailing dotted quad counts as two.
    quint32 v4 = 0;
    bool v4valid = false;
    bool hasV4 = false;
    if (h.contains(QLatin1Char('.'))) {
        const int colon = h.lastIndexOf(QLatin1Char(':'));
        if (colon < 0) return false;
        if (!ipv4Literal(h.mid(colon + 1), v4, v4valid) || !v4valid)
            return false;
        hasV4 = true;
        h = h.left(colon + 1) + QStringLiteral("0:0");
    }
    const QStringList halves = h.split(QStringLiteral("::"));
    if (halves.size() > 2) return false;
    QList<quint16> groups;
    auto parseSide = [&groups](const QString& side) {
        if (side.isEmpty()) return true;
        for (const QString& g : side.split(QLatin1Char(':'))) {
            bool ok = false;
            const uint v = g.toUInt(&ok, 16);
            if (!ok || v > 0xffff || g.isEmpty() || g.size() > 4)
                return false;
            groups.append(quint16(v));
        }
        return true;
    };
    if (halves.size() == 2) {
        QList<quint16> head, tail;
        // Parse into temporaries via the same rule.
        auto parseInto = [](const QString& side, QList<quint16>& dst) {
            if (side.isEmpty()) return true;
            for (const QString& g : side.split(QLatin1Char(':'))) {
                bool ok = false;
                const uint v = g.toUInt(&ok, 16);
                if (!ok || v > 0xffff || g.isEmpty() || g.size() > 4)
                    return false;
                dst.append(quint16(v));
            }
            return true;
        };
        if (!parseInto(halves[0], head) || !parseInto(halves[1], tail))
            return false;
        if (head.size() + tail.size() > 7) return false;
        groups = head;
        while (groups.size() + tail.size() < 8) groups.append(0);
        groups += tail;
    } else {
        if (!parseSide(h) || groups.size() != 8) return false;
    }
    if (hasV4) {
        groups[6] = quint16(v4 >> 16);
        groups[7] = quint16(v4 & 0xffff);
    }
    const quint16 g0 = groups[0];
    bool allZero = true;
    for (quint16 g : groups) allZero = allZero && g == 0;
    if (allZero) return false;                            // ::
    if (groups[0] == 0 && groups[1] == 0 && groups[2] == 0
        && groups[3] == 0 && groups[4] == 0 && groups[5] == 0
        && groups[6] == 0 && groups[7] == 1)
        return false;                                     // ::1
    if ((g0 & 0xffc0) == 0xfe80) return false;            // link-local
    if ((g0 & 0xfe00) == 0xfc00) return false;            // unique-local
    if ((g0 & 0xff00) == 0xff00) return false;            // multicast
    if (g0 == 0x2001 && groups[1] == 0x0db8) return false; // documentation
    if (g0 == 0x0100 && (groups[1] & 0xffc0) == 0) return false; // discard
    // IPv4-mapped / compatible: judge the embedded address.
    if (groups[0] == 0 && groups[1] == 0 && groups[2] == 0
        && groups[3] == 0 && groups[4] == 0
        && (groups[5] == 0xffff || groups[5] == 0)) {
        const quint32 embedded =
            (quint32(groups[6]) << 16) | groups[7];
        return ipv4IsPublic(embedded);
    }
    return true;
}

inline QString glassStoreImageUrl(const QString& raw) {
    const QString url = raw.trimmed();
    if (url.isEmpty() || url.size() > 2048) return QString();
    for (const QChar c : url)
        if (c.unicode() <= 0x20 || c.unicode() == 0x7f
            || (c.unicode() >= 0x202a && c.unicode() <= 0x202e)
            || (c.unicode() >= 0x2066 && c.unicode() <= 0x2069))
            return QString();
    const QUrl u(url);
    if (!u.isValid() || u.scheme() != QStringLiteral("https"))
        return QString();
    if (!u.userName().isEmpty() || !u.password().isEmpty())
        return QString();
    QString host = u.host().toLower();
    if (host.isEmpty()) return QString();
    if (host.endsWith(QLatin1Char('.'))) host.chop(1);
    if (host.isEmpty()) return QString();
    if (host.contains(QLatin1Char(':'))) // IPv6 literal
        return ipv6IsPublic(host) ? url : QString();
    quint32 ip = 0;
    bool ipValid = false;
    if (ipv4Literal(host, ip, ipValid))
        return (ipValid && ipv4IsPublic(ip)) ? url : QString();
    // DNS name: public names have a dot and are not intranet
    // suffixes; single-label hosts are LAN names by definition.
    if (!host.contains(QLatin1Char('.'))) return QString();
    if (host == QStringLiteral("localhost")
        || host.endsWith(QStringLiteral(".localhost"))
        || host.endsWith(QStringLiteral(".local"))
        || host.endsWith(QStringLiteral(".internal"))
        || host.endsWith(QStringLiteral(".home.arpa")))
        return QString();
    return url;
}

} // namespace storeimageurl
