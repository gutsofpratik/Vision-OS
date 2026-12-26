// Backend batch1038: Code readFile decoded every file as UTF-8.
// A BOM-marked UTF-16 source file (Windows Notepad / PowerShell
// default) opened as NUL-separated garble, a Latin-1 file with
// U+FFFD replacements, and pressing Save then overwrote the
// original with that garble -- silent destruction. Decode by BOM
// like Writer/Books (UTF-16LE/BE only with a BOM, UTF-8 BOM
// stripped) and refuse undecodable/binary files honestly, leaving
// them byte-exact and out of Recents.
#include "backend.h"
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool writeBytes(const QString& path, const QByteArray& data) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}
static QByteArray readAll(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static QByteArray utf16(const QString& text, bool bigEndian) {
    QByteArray out;
    out += bigEndian ? QByteArray("\xFE\xFF", 2)
                     : QByteArray("\xFF\xFE", 2);
    for (const QChar c : text) {
        const ushort u = c.unicode();
        if (bigEndian) { out += char(u >> 8); out += char(u & 0xFF); }
        else { out += char(u & 0xFF); out += char(u >> 8); }
    }
    return out;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-code"));
    QTemporaryDir dir;
    check(dir.isValid(), "temp dir created");
    CodeBackend b;
    const QString want =
        QStringLiteral("# Café — naïve\nprint('héllo')\n");

    const QString le = dir.path() + QStringLiteral("/le.py");
    check(writeBytes(le, utf16(want, false)), "utf16le written");
    QVariantMap r = b.readFile(le).toMap();
    check(r.value(QStringLiteral("ok")).toBool()
              && r.value(QStringLiteral("text")).toString() == want,
          "UTF-16LE BOM source opens as its real text");

    const QString be = dir.path() + QStringLiteral("/be.py");
    check(writeBytes(be, utf16(want, true)), "utf16be written");
    r = b.readFile(be).toMap();
    check(r.value(QStringLiteral("ok")).toBool()
              && r.value(QStringLiteral("text")).toString() == want,
          "UTF-16BE BOM source opens as its real text");

    const QString bom8 = dir.path() + QStringLiteral("/bom8.py");
    check(writeBytes(bom8,
                     QByteArray("\xEF\xBB\xBF", 3) + want.toUtf8()),
          "utf8 bom written");
    r = b.readFile(bom8).toMap();
    check(r.value(QStringLiteral("ok")).toBool()
              && r.value(QStringLiteral("text")).toString() == want,
          "UTF-8 BOM stripped, text exact");

    const QString plain = dir.path() + QStringLiteral("/plain.py");
    check(writeBytes(plain, want.toUtf8()), "plain utf8 written");
    r = b.readFile(plain).toMap();
    check(r.value(QStringLiteral("ok")).toBool()
              && r.value(QStringLiteral("text")).toString() == want,
          "plain UTF-8 unchanged");

    const QString empty = dir.path() + QStringLiteral("/empty.py");
    check(writeBytes(empty, QByteArray()), "empty written");
    r = b.readFile(empty).toMap();
    check(r.value(QStringLiteral("ok")).toBool()
              && r.value(QStringLiteral("text")).toString().isEmpty(),
          "empty file still opens empty");

    // Latin-1: 0xE9 alone is not valid UTF-8. Refuse, do not
    // hand back replacement characters a Save would persist.
    const QString latin = dir.path() + QStringLiteral("/latin.py");
    const QByteArray latinBytes("# Caf\xE9 ferm\xE9\n", 13);
    check(writeBytes(latin, latinBytes), "latin1 written");
    r = b.readFile(latin).toMap();
    check(!r.value(QStringLiteral("ok")).toBool()
              && !r.value(QStringLiteral("error")).toString().isEmpty(),
          "invalid UTF-8 refused with an error");
    check(readAll(latin) == latinBytes, "refused file byte-exact");
    check(!b.recent().contains(latin),
          "refused file not added to Recents");

    const QString trunc = dir.path() + QStringLiteral("/trunc.py");
    check(writeBytes(trunc, utf16(want, false) + QByteArray("x", 1)),
          "truncated utf16 written");
    r = b.readFile(trunc).toMap();
    check(!r.value(QStringLiteral("ok")).toBool(),
          "truncated UTF-16 (odd byte count) refused");

    const QString u32 = dir.path() + QStringLiteral("/u32.py");
    check(writeBytes(u32,
                     QByteArray("\xFF\xFE\x00\x00H\x00\x00\x00", 8)),
          "utf32 written");
    r = b.readFile(u32).toMap();
    check(!r.value(QStringLiteral("ok")).toBool(),
          "UTF-32 refused, not read as UTF-16 garble");

    const QString bin = dir.path() + QStringLiteral("/bin.py");
    check(writeBytes(bin, QByteArray("a\0b\n", 4)), "binary written");
    r = b.readFile(bin).toMap();
    check(!r.value(QStringLiteral("ok")).toBool(),
          "NUL-bearing binary refused");

    std::printf("%d checks, %s\n", checks,
                failures ? "FAILURES" : "ALL PASS");
    return failures ? 1 : 0;
}
