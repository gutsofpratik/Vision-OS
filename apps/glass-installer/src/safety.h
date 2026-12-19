#pragma once
// Installer input safety: every value that reaches a root command,
// a passwd/shadow field, or a target config file is validated here,
// never trusted from the QML caller. Header-only + QtCore-only so
// tests/safety-test.cpp can exercise it without the full backend.
//
// Contract: commands are argv lists end to end (no shell anywhere
// in the installer). These helpers are the second line of defence
// for the places argv alone is not enough:
//  - chpasswd reads "user:password" LINES on stdin, so a newline
//    in the password would inject a second line (e.g. root:...).
//  - useradd -c writes the full name into /etc/passwd, where ':'
//    and control characters corrupt the field structure.
//  - diskOp partition paths must belong to the selected disk
//    exactly, not merely share a string prefix (/dev/sda is a
//    prefix of /dev/sdab1, a different disk's partition).
#include <QRegularExpression>
#include <QString>
#include <cmath>

namespace installer_safety {

inline bool hasControl(const QString& s) {
    for (const QChar c : s)
        if (c.unicode() < 0x20 || c.unicode() == 0x7f) return true;
    return false;
}

inline bool validUsername(const QString& u) {
    static const QRegularExpression re(R"(^[a-z_][a-z0-9_-]{0,31}$)");
    return re.match(u).hasMatch() && u != QStringLiteral("root");
}

// Password policy: at least 8 characters (NIST SP 800-63B floor;
// no composition rules), at most 128, no control characters
// (newline = chpasswd line injection, see header), and not the
// account name itself. Returns "" when acceptable, else a
// user-facing reason. The caller wraps it in tr() contexts by
// matching on the returned key strings below.
inline QString passwordError(const QString& password,
                             const QString& username) {
    if (hasControl(password))
        return QStringLiteral("control");
    if (password.size() < 8)
        return QStringLiteral("short");
    if (password.size() > 128)
        return QStringLiteral("long");
    if (!username.isEmpty()
        && password.compare(username, Qt::CaseInsensitive) == 0)
        return QStringLiteral("username");
    return {};
}

// Full name for the GECOS field: free text, but ':' is the passwd
// field separator and control characters (incl. newline) corrupt
// /etc/passwd. Returns the trimmed name capped at 64 chars, or ""
// when the input is unusable (caller falls back to the username).
inline QString cleanFullName(const QString& fullName) {
    const QString name = fullName.trimmed();
    if (name.isEmpty() || hasControl(name)
        || name.contains(QLatin1Char(':')))
        return {};
    return name.left(64);
}

// Password hint: shown on the login screen, stored in a file in
// the new home. Single line, bounded.
inline bool validHint(const QString& hint) {
    return hint.size() <= 256 && !hasControl(hint);
}

inline bool validTimezone(const QString& tz) {
    static const QRegularExpression re(
        R"(^(UTC|[A-Za-z]+/[A-Za-z_+-]+(/[A-Za-z_+-]+)?)$)");
    return re.match(tz).hasMatch();
}

inline bool validAvatarColor(const QString& color) {
    static const QRegularExpression re(R"(^#[0-9A-Fa-f]{6}$)");
    return re.match(color).hasMatch();
}

// Whole-disk device path shape (/dev/sda, /dev/nvme0n1,
// /dev/mmcblk0, /dev/vda). Membership in the lsblk list is checked
// separately by the backend; this only rejects shell/path junk.
inline bool validDiskPath(const QString& disk) {
    static const QRegularExpression re(
        R"(^/dev/(nvme\d+n\d+|mmcblk\d+|[a-z]+)$)");
    return re.match(disk).hasMatch();
}

// True only when `part` is partition N>=1 of exactly `disk`:
// /dev/sda1 of /dev/sda, /dev/nvme0n1p2 of /dev/nvme0n1.
// Prefix lookalikes (/dev/sdab1, /dev/nvme0n12p1) are rejected.
inline bool partitionBelongs(const QString& disk, const QString& part) {
    if (!validDiskPath(disk) || !part.startsWith(disk)) return false;
    QString rest = part.mid(disk.size());
    const bool pSep = disk.contains(QStringLiteral("nvme"))
                   || disk.contains(QStringLiteral("mmcblk"));
    if (pSep) {
        if (!rest.startsWith(QLatin1Char('p'))) return false;
        rest = rest.mid(1);
    }
    if (rest.isEmpty() || rest.size() > 3) return false;
    for (const QChar c : rest)
        if (!c.isDigit()) return false;
    return rest.toInt() >= 1 && !rest.startsWith(QLatin1Char('0'));
}

// Partition size from QML is a double: reject NaN/inf/absurd
// values and format it for sgdisk without locale or scientific
// notation ("+1.50GiB" style input sgdisk accepts; we emit the
// bare number). Returns "" when out of range.
inline QString sizeGiBArg(double sizeGiB) {
    if (!std::isfinite(sizeGiB) || sizeGiB < 1.0 || sizeGiB > 65536.0)
        return {};
    QString s = QString::number(sizeGiB, 'f', 2);
    while (s.endsWith(QLatin1Char('0'))) s.chop(1);
    if (s.endsWith(QLatin1Char('.'))) s.chop(1);
    return s;
}

// Partition label for sgdisk -c: keep it to a conservative set.
inline QString cleanPartitionName(const QString& name) {
    QString out = QString(name).replace(
        QRegularExpression(R"([^A-Za-z0-9 _-])"), QStringLiteral("_"));
    out = out.trimmed().left(32);
    return out.isEmpty() ? QStringLiteral("VISION") : out;
}

// Compose the TARGET /etc/pacman.conf from the live system's:
// drop any [glassos] section (build-time file:// repo that does
// not exist on the installed system) and guarantee a [visionos]
// section is present and last, so Store/System Update can always
// reach the Vision repo even if the live config was stock.
inline QString targetPacmanConf(const QString& liveConf) {
    QStringList kept;
    bool skipping = false;
    bool hasVisionos = false;
    for (const QString& line : liveConf.split(QLatin1Char('\n'))) {
        const QString t = line.trimmed();
        if (t.startsWith(QLatin1Char('[')) && t.endsWith(QLatin1Char(']'))) {
            skipping = (t == QStringLiteral("[glassos]"));
            if (t == QStringLiteral("[visionos]")) hasVisionos = true;
        }
        if (!skipping) kept << line;
    }
    QString out = kept.join(QLatin1Char('\n'));
    if (!out.endsWith(QLatin1Char('\n'))) out += QLatin1Char('\n');
    if (!hasVisionos) {
        out += QStringLiteral(
            "\n# Vision OS updates (Actions-built pacman repo on\n"
            "# GitHub Pages), last so it never shadows official repos.\n"
            "[visionos]\n"
            "SigLevel = Optional TrustAll\n"
            "Server = https://gutsofpratik.github.io/Vision-OS/$arch\n");
    }
    return out;
}

} // namespace installer_safety
