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

    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
