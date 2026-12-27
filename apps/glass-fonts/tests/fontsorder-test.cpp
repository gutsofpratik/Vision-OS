// Backend batch988: Font Book families were codepoint order.
// refresh() sorted names with QStringList::sort(CaseInsensitive),
// so every accented family (Álvarez, Émile, Åsa, Øyvind) sorted
// after Zebra and numbered families read 10 before 2. The list
// must collate in reading order (user locale, numeric runs by
// value), like Contacts batch968 / Photos People batch978.
// Run via tests/run-fontsorder-test.sh. Harness, NOT VM proof.
#include "backend.h"
#include <QFile>
#include <QGuiApplication>
#include <QThread>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static QStringList names(const QVariantList& list) {
    QStringList out;
    for (const QVariant& v : list)
        out << v.toMap().value(QStringLiteral("family")).toString();
    return out;
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    char tmpl[] = "/tmp/glass-fonts-order-test-XXXXXX";
    const char* made = ::mkdtemp(tmpl);
    if (!made) { std::printf("FAIL mkdtemp\n"); return 1; }
    const QString fakeDir = QString::fromLatin1(made);
    const QString fake = fakeDir + "/fc-list";
    qputenv("PATH", (fakeDir + ":/usr/bin:/bin").toUtf8());
    qputenv("GLASS_FONTS_TEST_HARNESS", "1");

    QFile f(fake);
    const bool wrote = f.open(QIODevice::WriteOnly)
        && f.write("#!/bin/sh\nprintf '%s\\n' "
                   "'Zebra' '\xc3\x89mile' 'Studio 10' "
                   "'\xc3\x85sa' 'bob' 'Studio 2' "
                   "'\xc3\x81lvarez' 'Alice' "
                   "'\xc3\x98yvind' 'Studio 2'\n") > 0;
    f.close();
    check(wrote && ::chmod(qPrintable(fake), 0755) == 0,
          "fake fc-list written");

    FontsBackend b;
    // batch1183: batch688 made refresh async; wait for it
    // (fclist-test pattern) instead of racing the fixture.
    for (int i = 0; i < 2000 && b.busy(); ++i) {
        app.processEvents();
        QThread::msleep(1);
    }
    const QStringList got = names(b.families());
    std::printf("order: %s\n", qPrintable(got.join(QStringLiteral(", "))));
    check(b.error().isEmpty() && got.size() == 9,
          "all families load, duplicates counted once");
    auto idx = [&got](const QString& n) { return got.indexOf(n); };
    check(idx(QStringLiteral("\u00c1lvarez")) >= 0
              && idx(QStringLiteral("\u00c1lvarez")) < idx(QStringLiteral("bob")),
          "Álvarez sorts with A, not after Z");
    check(idx(QStringLiteral("\u00c5sa")) >= 0
              && idx(QStringLiteral("\u00c5sa")) < idx(QStringLiteral("bob")),
          "Åsa sorts with A, not after Z");
    check(idx(QStringLiteral("\u00c9mile")) > idx(QStringLiteral("bob"))
              && idx(QStringLiteral("\u00c9mile")) < idx(QStringLiteral("Zebra")),
          "Émile sorts with E, between bob and Zebra");
    check(idx(QStringLiteral("\u00d8yvind")) > idx(QStringLiteral("bob"))
              && idx(QStringLiteral("\u00d8yvind")) < idx(QStringLiteral("Zebra")),
          "Øyvind sorts with O, not after Z");
    check(idx(QStringLiteral("Studio 2")) >= 0
              && idx(QStringLiteral("Studio 2"))
                     < idx(QStringLiteral("Studio 10")),
          "numbered families order by number (2 before 10)");
    check(idx(QStringLiteral("Alice")) < idx(QStringLiteral("bob")),
          "plain ASCII order unchanged, case-insensitive");
    check(names(b.search(QString())) == got,
          "empty search keeps reading order");
    check(names(b.search(QStringLiteral("studio")))
              == QStringList({QStringLiteral("Studio 2"),
                              QStringLiteral("Studio 10")}),
          "search results keep reading order");

    std::printf(failures ? "\n%d failure(s)\n" : "\nALL PASS\n", failures);
    return failures ? 1 : 0;
}
