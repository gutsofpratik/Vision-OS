#pragma once
#include <QString>
#include <QStringList>

// Security batch1065: manual DNS, the Screen Time web-content
// family filter and "Ignore automatic DNS" wrote only the
// IPv4 fields (ipv4.dns / ipv4.ignore-auto-dns). On a
// dual-stack network the router-advertised IPv6 resolvers
// (RA RDNSS / DHCPv6) stayed in the profile and in use, so
// queries could bypass the family filter / manual servers
// the pane claimed were the only ones -- while
// webContentFilter() still reported "Limit adult websites"
// from the IPv4 list alone. Every DNS write is now a
// both-families plan, and the Limit label is only claimed
// when IPv6 auto DNS is ignored too.
namespace GlassDns {

struct Plan {
    QString ipv4;
    QString ipv6;
    bool ignore4 = false;
    bool ignore6 = false;
};

// Cloudflare for Families (malware + adult), both families.
inline Plan familyPlan(bool limit) {
    if (!limit) return {};
    return {QStringLiteral("1.1.1.3,1.0.0.3"),
            QStringLiteral("2606:4700:4700::1113,"
                           "2606:4700:4700::1003"),
            true, true};
}

// Servers arrive already validated as IP addresses
// (setDnsServers); a colon means IPv6. Manual servers of
// one family still ignore auto DNS of BOTH families: an
// IPv4 resolver answers AAAA fine, and leaving IPv6 auto
// on would keep the network's resolvers in use beside the
// manual ones. Clearing (no servers) restores auto both.
inline Plan manualPlan(const QStringList& servers) {
    QStringList v4, v6;
    for (const QString& s : servers)
        (s.contains(QLatin1Char(':')) ? v6 : v4).append(s);
    const bool manual = !servers.isEmpty();
    return {v4.join(QLatin1Char(',')),
            v6.join(QLatin1Char(',')), manual, manual};
}

inline bool hasServer(const QString& dns, const QString& server) {
    for (const QString& tok :
         dns.split(QLatin1Char(','), Qt::SkipEmptyParts))
        if (tok.trimmed() == server) return true;
    return false;
}
inline bool isFamily4(const QString& dns) {
    return hasServer(dns, QStringLiteral("1.1.1.3"))
        || hasServer(dns, QStringLiteral("1.0.0.3"));
}
inline bool isFamily6(const QString& dns) {
    return hasServer(dns, QStringLiteral("2606:4700:4700::1113"))
        || hasServer(dns, QStringLiteral("2606:4700:4700::1003"));
}
// Only family resolvers (either family, possibly a legacy
// IPv4-only profile from before batch1065): safe for
// Unrestricted to clear without wiping a custom DNS.
inline bool onlyFamilyResolvers(const QString& dns4,
                                const QString& dns6) {
    const bool any = !dns4.trimmed().isEmpty()
        || !dns6.trimmed().isEmpty();
    return any
        && (dns4.trimmed().isEmpty() || isFamily4(dns4))
        && (dns6.trimmed().isEmpty() || isFamily6(dns6));
}

enum class WebContent { Limit, Unrestricted, Custom };
inline WebContent webContent(const QString& dns4,
                             const QString& dns6,
                             bool ignore4, bool ignore6) {
    // Limit only when no network-offered resolver can still
    // answer: family servers set AND auto DNS ignored on
    // both families. A legacy IPv4-only profile (ignore6
    // off) reads Custom, never Limit, until re-applied.
    if (isFamily4(dns4) && ignore4 && ignore6
            && (isFamily6(dns6) || dns6.trimmed().isEmpty()))
        return WebContent::Limit;
    if (dns4.trimmed().isEmpty() && dns6.trimmed().isEmpty())
        return WebContent::Unrestricted;
    return WebContent::Custom;
}

} // namespace GlassDns
