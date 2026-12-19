#include "totp.h"
#include <QMessageAuthenticationCode>
#include <QUrl>
#include <QUrlQuery>

namespace Totp {

QByteArray base32Decode(const QString& text) {
    QString clean;
    for (const QChar c : text) {
        if (c == QLatin1Char(' ') || c == QLatin1Char('-')
            || c == QLatin1Char('='))
            continue;
        clean += c.toUpper();
    }
    if (clean.isEmpty()) return {};
    QByteArray out;
    int buffer = 0, bits = 0;
    for (const QChar c : clean) {
        int value;
        if (c >= QLatin1Char('A') && c <= QLatin1Char('Z'))
            value = c.unicode() - 'A';
        else if (c >= QLatin1Char('2') && c <= QLatin1Char('7'))
            value = c.unicode() - '2' + 26;
        else
            return {}; // not base32
        buffer = (buffer << 5) | value;
        bits += 5;
        if (bits >= 8) {
            bits -= 8;
            out += char((buffer >> bits) & 0xff);
        }
    }
    // Leftover bits must be zero padding, not data.
    if (bits > 0 && (buffer & ((1 << bits) - 1)) != 0) return {};
    return out;
}

Params parse(const QString& secretOrUrl) {
    Params params;
    const QString input = secretOrUrl.trimmed();
    if (input.startsWith(QStringLiteral("otpauth://"),
                         Qt::CaseInsensitive)) {
        const QUrl url(input);
        if (url.host().toLower() != QStringLiteral("totp"))
            return params; // HOTP URLs need a counter we don't store
        const QUrlQuery query(url);
        params.key = base32Decode(
            query.queryItemValue(QStringLiteral("secret")));
        bool ok = false;
        const int digits = query.queryItemValue(
            QStringLiteral("digits")).toInt(&ok);
        if (ok) params.digits = qBound(6, digits, 8);
        const int period = query.queryItemValue(
            QStringLiteral("period")).toInt(&ok);
        if (ok && period > 0) params.period = period;
        const QString algo = query.queryItemValue(
            QStringLiteral("algorithm")).toUpper();
        if (algo == QStringLiteral("SHA256")
            || algo == QStringLiteral("SHA512"))
            params.algorithm = algo;
        return params;
    }
    params.key = base32Decode(input);
    return params;
}

QString hotp(const Params& params, quint64 counter) {
    if (!params.valid()) return QString();
    QByteArray message(8, 0);
    for (int i = 7; i >= 0; --i) {
        message[i] = char(counter & 0xff);
        counter >>= 8;
    }
    const auto algo = params.algorithm == QStringLiteral("SHA256")
            ? QCryptographicHash::Sha256
        : params.algorithm == QStringLiteral("SHA512")
            ? QCryptographicHash::Sha512
            : QCryptographicHash::Sha1;
    const QByteArray mac = QMessageAuthenticationCode::hash(
        message, params.key, algo);
    const int offset = mac.at(mac.size() - 1) & 0x0f;
    const quint32 binary =
        (quint32(quint8(mac.at(offset))) & 0x7f) << 24
        | quint32(quint8(mac.at(offset + 1))) << 16
        | quint32(quint8(mac.at(offset + 2))) << 8
        | quint32(quint8(mac.at(offset + 3)));
    quint32 modulus = 1;
    for (int i = 0; i < params.digits; ++i) modulus *= 10;
    return QStringLiteral("%1").arg(binary % modulus,
                                     params.digits, 10,
                                     QLatin1Char('0'));
}

QString codeAt(const Params& params, qint64 unixSeconds) {
    if (!params.valid() || params.period <= 0) return QString();
    return hotp(params, quint64(unixSeconds / params.period));
}

int secondsRemaining(const Params& params, qint64 unixSeconds) {
    if (params.period <= 0) return 0;
    return int(params.period - (unixSeconds % params.period));
}

} // namespace Totp
