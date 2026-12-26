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
            "Noto Serif\\nInter\\n'\n");
    f.close();
    ::chmod(qPrintable(fakeDir + QStringLiteral("/fc-list")), 0755);
    qputenv("PATH", (fakeDir + QStringLiteral(":/usr/bin:/bin")).toUtf8());
    qputenv("GLASS_FONTS_TEST_HARNESS", "1");

    FontsBackend b;
    check(names(b.families()).size() == 4,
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
    check(names(b.search(QString())).size() == 4,
          QStringLiteral("empty query returns all"));
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
