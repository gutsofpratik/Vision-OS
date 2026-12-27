// Harness for backend batch919: Font Book search matched the
// whole query as one substring of the family name, so a
// multi-word family was unfindable unless typed verbatim in
// order with single spaces: "display playfair" missed
// "Playfair Display", "mono noto" missed "Noto Sans Mono", and
// a double space ("noto  sans") missed everything. Every token
// must match (order-free), like Help/Music search. Harness,
// NOT VM proof.
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QThread>
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>

static int checks = 0, failures = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QStringList names(const QVariantList& rows) {
    QStringList out;
    for (const QVariant& v : rows)
        out << v.toMap().value(QStringLiteral("family")).toString();
    return out;
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    char tmpl[] = "/tmp/glass-fonts-search-test-XXXXXX";
    const char* made = ::mkdtemp(tmpl);
    if (!made) { std::printf("FAIL mkdtemp\n"); return 1; }
    const QString fakeDir = QString::fromLatin1(made);
    QFile f(fakeDir + QStringLiteral("/fc-list"));
    if (!f.open(QIODevice::WriteOnly)) return 1;
    f.write("#!/bin/sh\n"
            "printf 'Playfair Display\\nNoto Sans Mono\\n"
            "Noto Serif\\nInter\\n"
            "S\\303\\266hne\\n"
            "\\305\\201\\303\\263d\\305\\272 Sans\\n"
            "\\303\\206ther\\nDejaVu Sans\\nM PLUS 1p\\n"
            "\\340\\244\\271\\340\\244\\277\\340\\244\\202"
            "\\340\\244\\246\\340\\245\\200 Sans\\n'\n");
    f.close();
    ::chmod(qPrintable(fakeDir + QStringLiteral("/fc-list")), 0755);
    qputenv("PATH", (fakeDir + QStringLiteral(":/usr/bin:/bin")).toUtf8());
    qputenv("GLASS_FONTS_TEST_HARNESS", "1");

    FontsBackend b;
    // batch688 made refresh async; batch1183 waits for it the
    // way fclist-test does (the fixture read raced it).
    for (int i = 0; i < 2000 && b.busy(); ++i) {
        app.processEvents();
        QThread::msleep(1);
    }
    check(names(b.families()).size() == 10,
          QStringLiteral("fixture families loaded: ")
              + names(b.families()).join(QStringLiteral(",")));
    check(names(b.search(QStringLiteral("playfair display")))
              == QStringList{QStringLiteral("Playfair Display")},
          QStringLiteral("verbatim query still matches"));
    check(names(b.search(QStringLiteral("display playfair")))
              == QStringList{QStringLiteral("Playfair Display")},
          QStringLiteral("reversed tokens match Playfair Display"));
    check(names(b.search(QStringLiteral("mono noto")))
              == QStringList{QStringLiteral("Noto Sans Mono")},
          QStringLiteral("mono noto matches only Noto Sans Mono"));
    check(names(b.search(QStringLiteral("noto  sans")))
              == QStringList{QStringLiteral("Noto Sans Mono")},
          QStringLiteral("double-space query matches"));
    check(names(b.search(QStringLiteral("  NOTO "))).size() == 2,
          QStringLiteral("single token case-insensitive, both Notos"));
    check(b.search(QStringLiteral("noto inter")).isEmpty(),
          QStringLiteral("tokens across families do not match"));
    check(names(b.search(QString())).size() == 10,
          QStringLiteral("empty query returns all"));

    // batch1183 (fontfold1183): diacritic/punctuation fold.
    check(names(b.search(QStringLiteral("sohne")))
              == QStringList{QString::fromUtf8("S\xc3\xb6hne")},
          QStringLiteral("sohne matches Söhne"));
    check(names(b.search(QString::fromUtf8("so\xcc\x88hne")))
              == QStringList{QString::fromUtf8("S\xc3\xb6hne")},
          QStringLiteral("decomposed query matches Söhne"));
    check(names(b.search(QStringLiteral("lodz sans")))
              .contains(QString::fromUtf8("\xc5\x81\xc3\xb3" "d\xc5\xba Sans")),
          QStringLiteral("lodz matches Łódź Sans"));
    check(names(b.search(QStringLiteral("aether")))
              == QStringList{QString::fromUtf8("\xc3\x86ther")},
          QStringLiteral("aether matches Æther"));
    check(names(b.search(QStringLiteral("dejavu-sans")))
              == QStringList{QStringLiteral("DejaVu Sans")},
          QStringLiteral("hyphen query matches DejaVu Sans"));
    check(names(b.search(QStringLiteral("sans-dejavu")))
              == QStringList{QStringLiteral("DejaVu Sans")},
          QStringLiteral("reversed hyphen query matches"));
    check(names(b.search(QStringLiteral("noto_sans")))
              == QStringList{QStringLiteral("Noto Sans Mono")},
          QStringLiteral("underscore query matches Noto Sans Mono"));
    check(names(b.search(QStringLiteral("m+plus 1p")))
              == QStringList{QStringLiteral("M PLUS 1p")},
          QStringLiteral("plus query matches M PLUS 1p"));
    check(b.search(QString::fromUtf8("\xcc\x81")).isEmpty(),
          QStringLiteral("combining-mark-only query matches nothing"));
    check(b.search(QStringLiteral("+++")).isEmpty(),
          QStringLiteral("punctuation-only query matches nothing"));
    check(names(b.search(QString::fromUtf8(
                  "\xe0\xa4\xb9\xe0\xa4\xbf\xe0\xa4\x82"
                  "\xe0\xa4\xa6\xe0\xa5\x80")))
              .size() == 1,
          QStringLiteral("Hindi family exact query matches"));
    check(b.search(QString::fromUtf8(
                  "\xe0\xa4\xb9\xe0\xa4\xbf"
                  "\xe0\xa4\xa6\xe0\xa5\x80")).isEmpty(),
          QStringLiteral("Hindi mark is part of the word, not stripped"));
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
