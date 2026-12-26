// Backend harness (batch788): Text must not save a document it
// then refuses to reopen. loadFile caps at 16 MiB
// (kMaxTextFileBytes), but saveFile accepted any size and
// reported success, so a >16 MiB paste saved "fine" and the
// next Open failed with the 16 MB limit error -- the document
// was trapped outside the app that wrote it, and the previous
// good file was overwritten. An oversize save must fail before
// touching the file, leaving the original byte-exact; at-cap
// saves still succeed and reopen. Run via
// tests/run-oversizesave-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
    std::fflush(stdout);
}
static QByteArray readAll(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("glass-test"));
    QCoreApplication::setApplicationName(QStringLiteral("glass-text-test"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();
    constexpr int kCap = 16 * 1024 * 1024;
    TextBackend doc;

    const QString p = root + "/note.txt";
    const QString original = QStringLiteral("previous good text\n");
    QVariantMap r = doc.saveFile(p, original).toMap();
    check(r.value("ok").toBool(), "normal save succeeds");
    r = doc.loadFile(p).toMap();
    check(r.value("ok").toBool()
              && r.value("text").toString() == original,
          "normal save reopens exact");

    // One byte past the load cap: refused, original kept.
    const QString over(kCap + 1, QLatin1Char('x'));
    r = doc.saveFile(p, over).toMap();
    check(!r.value("ok").toBool(),
          "oversize save reports failure, not success");
    check(r.value("error").toString().contains(QStringLiteral("16 MB")),
          "oversize error names the limit: "
              + r.value("error").toString());
    check(readAll(p) == original.toUtf8(),
          "original preserved byte-exact after refused save");

    // Multi-byte text counts encoded bytes, not characters:
    // kCap/2+1 two-byte characters exceed the byte cap.
    const QString overUtf8(kCap / 2 + 1, QChar(0x00E9));
    r = doc.saveFile(p, overUtf8).toMap();
    check(!r.value("ok").toBool()
              && r.value("error").toString().contains(QStringLiteral("16 MB")),
          "oversize UTF-8 save refused with limit error");
    check(readAll(p) == original.toUtf8(),
          "original preserved after refused UTF-8 save");

    // Exactly at the cap: saves and reopens exact.
    const QString atCap(kCap, QLatin1Char('y'));
    r = doc.saveFile(p, atCap).toMap();
    check(r.value("ok").toBool(), "at-cap save succeeds");
    r = doc.loadFile(p).toMap();
    check(r.value("ok").toBool() && r.value("text").toString() == atCap,
          "at-cap save reopens exact");

    std::printf(failures ? "%d failure(s)\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
