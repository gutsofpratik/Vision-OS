// Harness: TOTP core against the RFC 4226 Appendix D and
// RFC 6238 Appendix B test vectors, plus base32/otpauth
// parsing edges. Pure functions; no vault, no clock mocking
// (codeAt takes the Unix time). Run via tests/run-totp-test.sh.
#include "totp.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static void checkEq(const QString& got, const QString& want,
                    const QString& what) {
    check(got == want,
          what + QStringLiteral(" (got %1 want %2)").arg(got, want));
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    // RFC 4226 secret: ASCII "12345678901234567890".
    const QString secret =
        QStringLiteral("GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ");
    const Totp::Params p = Totp::parse(secret);
    check(p.valid(), "rfc secret parses");
    check(p.key == QByteArray("12345678901234567890"),
          "base32 decodes to RFC key");
    const char* hotpWant[10] = {
        "755224", "287082", "359152", "969429", "338314",
        "254676", "287922", "162583", "399871", "520489"};
    for (quint64 i = 0; i < 10; ++i)
        checkEq(Totp::hotp(p, i), QString::fromLatin1(hotpWant[i]),
                QStringLiteral("RFC4226 counter %1").arg(i));

    // RFC 6238 SHA1, 8 digits.
    Totp::Params p8 = p;
    p8.digits = 8;
    checkEq(Totp::codeAt(p8, 59), QStringLiteral("94287082"),
            "RFC6238 t=59");
    checkEq(Totp::codeAt(p8, 1111111109),
            QStringLiteral("07081804"), "RFC6238 t=1111111109");
    checkEq(Totp::codeAt(p8, 1234567890),
            QStringLiteral("89005924"), "RFC6238 t=1234567890");
    check(Totp::secondsRemaining(p, 59) == 1,
          "seconds remaining at t=59");
    check(Totp::secondsRemaining(p, 60) == 30,
          "seconds remaining at period start");

    // Parsing tolerance: lower case, spaces, hyphens, padding.
    check(Totp::parse(secret.toLower()).key == p.key,
          "lowercase secret");
    check(Totp::parse(QStringLiteral(
              "gezd gnbv-gy3t qojq gezd gnbv gy3t qojq")).key
              == p.key,
          "spaced/hyphenated secret");
    check(Totp::base32Decode(QStringLiteral("MY======"))
              == QByteArray("f"),
          "padded base32");
    check(Totp::base32Decode(QStringLiteral("MY"))
              == QByteArray("f"),
          "unpadded base32");
    check(!Totp::parse(QStringLiteral("not!base32")).valid(),
          "invalid characters rejected");
    check(!Totp::parse(QString()).valid(), "empty rejected");
    check(!Totp::parse(QStringLiteral("   ")).valid(),
          "blank rejected");

    // otpauth URL: secret/digits/period/algorithm honoured.
    const Totp::Params url = Totp::parse(QStringLiteral(
        "otpauth://totp/Example:me@example.com?secret=%1"
        "&issuer=Example&digits=8&period=60").arg(secret));
    check(url.valid() && url.key == p.key, "otpauth secret");
    check(url.digits == 8 && url.period == 60,
          "otpauth digits/period");
    checkEq(Totp::codeAt(url, 59), Totp::hotp(p8, 0),
            "otpauth period drives counter");
    const Totp::Params sha256 = Totp::parse(QStringLiteral(
        "otpauth://totp/X?secret=%1&algorithm=SHA256")
        .arg(secret));
    check(sha256.algorithm == QStringLiteral("SHA256"),
          "otpauth algorithm");
    check(Totp::codeAt(sha256, 59) != Totp::codeAt(p, 59),
          "SHA256 code differs from SHA1");
    check(!Totp::parse(QStringLiteral(
               "otpauth://hotp/X?secret=%1&counter=1").arg(secret))
               .valid(),
          "hotp URL refused (no counter stored)");
    check(!Totp::parse(QStringLiteral(
               "otpauth://totp/X")).valid(),
          "otpauth without secret refused");

    std::printf("%d/%d checks passed\n", checks - failures,
                checks);
    return failures == 0 ? 0 : 1;
}
