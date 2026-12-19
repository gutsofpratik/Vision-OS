#pragma once
#include <QByteArray>
#include <QString>

// Verification codes (TOTP, RFC 6238 over HOTP RFC 4226).
// Pure functions, no vault access: the backend stores the
// base32 secret on the entry (same plain-JSON honesty as the
// rest of the vault) and asks here for the current code.
//
// Accepted secret input: a base32 secret (spaces/hyphens and
// lower case tolerated, padding optional) or a full
// otpauth://totp/... URL, from which the secret, digits,
// period and algorithm parameters are read. SHA1 is the
// default; SHA256/SHA512 are honoured when the URL asks.
namespace Totp {

struct Params {
    QByteArray key;      // decoded secret bytes
    int digits = 6;      // 6 or 8 (others clamp into 6..8)
    int period = 30;     // seconds per code
    QString algorithm = QStringLiteral("SHA1");
    bool valid() const { return !key.isEmpty(); }
};

// Parse a raw base32 secret or otpauth:// URL. Invalid input
// returns Params with an empty key (valid() == false).
Params parse(const QString& secretOrUrl);

// Base32 decode (RFC 4648, padding optional). Empty on error.
QByteArray base32Decode(const QString& text);

// HOTP for one counter value, zero-padded to digits.
QString hotp(const Params& params, quint64 counter);

// TOTP code at a Unix time (seconds), zero-padded.
QString codeAt(const Params& params, qint64 unixSeconds);

// Seconds left in the current period at a Unix time.
int secondsRemaining(const Params& params, qint64 unixSeconds);

} // namespace Totp
