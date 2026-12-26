// Security batch115: readBook must only read files really inside
// ~/Books. A symlink (or symlinked subfolder) inside ~/Books
// pointing outside must not let the reader disclose files the
// lexical cleanPath prefix check appears to exclude.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0;
static void check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++failures;
}
static bool writeFile(const QString& path, const QByteArray& data) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir home;
    if (!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    const QString books = home.path() + QStringLiteral("/Books");
    const QString outside = home.path() + QStringLiteral("/outside");
    QDir().mkpath(books + QStringLiteral("/sub"));
    QDir().mkpath(outside);
    writeFile(books + QStringLiteral("/real.txt"), "REAL BOOK\n");
    writeFile(books + QStringLiteral("/sub/nested.md"), "NESTED BOOK\n");
    writeFile(outside + QStringLiteral("/secret"), "TOPSECRET115\n");
    writeFile(outside + QStringLiteral("/leaked.txt"), "TOPSECRET115\n");
    // Symlinked book file -> secret outside ~/Books (target has no
    // .txt suffix; the link name passes the format check).
    QFile::link(outside + QStringLiteral("/secret"),
                books + QStringLiteral("/evil.txt"));
    // Symlinked subfolder -> outside dir.
    QFile::link(outside, books + QStringLiteral("/linkdir"));

    BooksBackend backend;
    const QVariantMap real =
        backend.readBook(books + QStringLiteral("/real.txt"));
    check("normal book inside ~/Books still reads",
          real.value(QStringLiteral("ok")).toBool()
              && real.value(QStringLiteral("text")).toString()
                     .contains(QStringLiteral("REAL BOOK")));
    const QVariantMap nested =
        backend.readBook(books + QStringLiteral("/sub/nested.md"));
    check("nested book inside ~/Books still reads",
          nested.value(QStringLiteral("ok")).toBool()
              && nested.value(QStringLiteral("text")).toString()
                     .contains(QStringLiteral("NESTED BOOK")));
    const QVariantMap evil =
        backend.readBook(books + QStringLiteral("/evil.txt"));
    check("batch115 symlinked book escaping ~/Books refused, "
          "secret not disclosed",
          !evil.value(QStringLiteral("ok")).toBool()
              && !evil.value(QStringLiteral("text")).toString()
                      .contains(QStringLiteral("TOPSECRET115")));
    const QVariantMap viaDir = backend.readBook(
        books + QStringLiteral("/linkdir/leaked.txt"));
    check("batch115 symlinked folder escaping ~/Books refused, "
          "secret not disclosed",
          !viaDir.value(QStringLiteral("ok")).toBool()
              && !viaDir.value(QStringLiteral("text")).toString()
                      .contains(QStringLiteral("TOPSECRET115")));
    const QVariantMap direct =
        backend.readBook(outside + QStringLiteral("/secret.txt"));
    check("direct path outside ~/Books still refused",
          !direct.value(QStringLiteral("ok")).toBool());

    // Backend batch693: the reader decoded every book as UTF-8.
    // A UTF-16 book (Windows Notepad's .txt default, BOM-marked)
    // rendered NUL-separated garble, a UTF-8 BOM showed as a
    // stray character, and the 512 KB cut could split a
    // multi-byte character into a replacement glyph.
    auto utf16 = [](const QString& s, bool le) {
        QByteArray out;
        out += le ? QByteArray("\xff\xfe", 2)
                  : QByteArray("\xfe\xff", 2);
        for (const QChar c : s) {
            const ushort u = c.unicode();
            out += char(le ? (u & 0xff) : (u >> 8));
            out += char(le ? (u >> 8) : (u & 0xff));
        }
        return out;
    };
    const QString hello =
        QStringLiteral("Hello \u4e16\u754c \U0001F600\n");
    writeFile(books + QStringLiteral("/le.txt"), utf16(hello, true));
    writeFile(books + QStringLiteral("/be.md"), utf16(hello, false));
    writeFile(books + QStringLiteral("/bom.txt"),
              QByteArray("\xef\xbb\xbf", 3) + hello.toUtf8());
    for (const char* name : {"le.txt", "be.md", "bom.txt"}) {
        const QVariantMap r = backend.readBook(
            books + QLatin1Char('/') + QLatin1String(name));
        check(name, r.value(QStringLiteral("ok")).toBool()
              && r.value(QStringLiteral("text")).toString() == hello);
    }
    // 512 KB cut landing inside a 3-byte character: the partial
    // character is dropped, never shown as U+FFFD, and the
    // truncation note still appears.
    QByteArray big(512 * 1024 - 1, 'a');
    big += QStringLiteral("\u4e16").toUtf8(); // 3 bytes, cut after 1
    big += QByteArray(100, 'b');
    writeFile(books + QStringLiteral("/big.txt"), big);
    const QVariantMap cut =
        backend.readBook(books + QStringLiteral("/big.txt"));
    const QString cutText =
        cut.value(QStringLiteral("text")).toString();
    check("512 KB cut drops partial UTF-8 character",
          cut.value(QStringLiteral("ok")).toBool()
              && !cutText.contains(QChar(0xFFFD))
              && cutText.startsWith(QString(512 * 1024 - 1, 'a'))
              && cutText.contains(
                     QStringLiteral("[Showing the first 512 KB only.]")));
    // UTF-16 book past the cap, cut between surrogate halves.
    QString wide(300000, 'a');
    wide[262142] = QChar(0xD83D); // last unit inside 512 KB
    wide[262143] = QChar(0xDE00);
    writeFile(books + QStringLiteral("/wide.txt"),
              utf16(wide, true));
    const QVariantMap wideCut =
        backend.readBook(books + QStringLiteral("/wide.txt"));
    const QString wideText =
        wideCut.value(QStringLiteral("text")).toString();
    check("512 KB cut drops lone UTF-16 surrogate",
          wideCut.value(QStringLiteral("ok")).toBool()
              && !wideText.contains(QChar(0xFFFD))
              && !wideText.contains(QChar(0xD83D))
              && wideText.contains(
                     QStringLiteral("[Showing the first 512 KB only.]")));

    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
