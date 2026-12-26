// Backend harness (batch783): Writer must not save a document it
// then refuses to reopen. readFile caps at 2 MiB, but writeFile
// accepted any size and reported success, so a >2 MiB paste saved
// "fine" and the next Open failed with the editor-limit error --
// the document was trapped outside the app that wrote it. An
// oversize save must fail before touching the file, leaving the
// original byte-exact; at-cap saves still succeed and reopen.
#include "backend.h"
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QByteArray readAll(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-writer"));
    QTemporaryDir dir;
    check(dir.isValid(), "temp dir created");
    const QString doc = dir.path() + QStringLiteral("/note.md");
    WriterBackend b;
    constexpr int kCap = 2 * 1024 * 1024;

    const QString original = QStringLiteral("# keep me\n");
    check(b.writeFile(doc, original).toMap()
              .value(QStringLiteral("ok")).toBool(),
          "normal save succeeds");

    // One byte past the read cap: must be refused, original kept.
    const QString over(kCap + 1, QLatin1Char('x'));
    const QVariantMap refused = b.writeFile(doc, over).toMap();
    check(!refused.value(QStringLiteral("ok")).toBool(),
          "oversize save reports failure, not success");
    check(refused.value(QStringLiteral("error")).toString()
              .contains(QStringLiteral("2 MB")),
          "oversize error names the limit: "
              + refused.value(QStringLiteral("error")).toString());
    check(readAll(doc) == original.toUtf8(),
          "original preserved byte-exact after refused save");

    // Multi-byte text counts bytes, not characters: kCap/2+1
    // two-byte characters exceed the byte cap readFile enforces.
    const QString overUtf8(kCap / 2 + 1, QChar(0x00E9));
    check(!b.writeFile(doc, overUtf8).toMap()
               .value(QStringLiteral("ok")).toBool(),
          "oversize UTF-8 save refused by byte count");
    check(readAll(doc) == original.toUtf8(),
          "original still preserved after UTF-8 refusal");

    // Exactly at cap: saves and reopens through readFile.
    const QString atCap(kCap, QLatin1Char('y'));
    check(b.writeFile(doc, atCap).toMap()
              .value(QStringLiteral("ok")).toBool(),
          "at-cap save succeeds");
    const QVariantMap reopened = b.readFile(doc).toMap();
    check(reopened.value(QStringLiteral("ok")).toBool()
              && reopened.value(QStringLiteral("text")).toString() == atCap,
          "at-cap document reopens exact");

    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
