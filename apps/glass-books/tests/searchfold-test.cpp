// Backend batch894: Books search was diacritic-blind -- contains(
// CaseInsensitive) only, so "cafe" never found "Café with Zoë",
// "sao paulo" missed "São Paulo Guide", and a composed query
// missed a decomposed filename (and vice versa). Real
// BooksBackend over a seeded temp ~/Books (runner sets HOME).
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <cstdio>
static int checks = 0, failures = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; \
    std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)
static bool writeFile(const QString& p) {
    QFile f(p); return f.open(QIODevice::WriteOnly) && f.write("x\n") == 2;
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString books = QDir::homePath() + QStringLiteral("/Books");
    QDir().mkpath(books);
    CHECK(writeFile(books + QStringLiteral("/Café with Zoë.txt")));
    CHECK(writeFile(books + QStringLiteral("/São Paulo Guide.txt")));
    CHECK(writeFile(books + QStringLiteral("/Résumé Søren.txt")));
    // Decomposed (NFD) filename: e + combining acute.
    CHECK(writeFile(books + QStringLiteral("/Café Decomposed.txt")));
    CHECK(writeFile(books + QStringLiteral("/Straße Æsop.txt")));
    CHECK(writeFile(books + QStringLiteral("/Plain Book.txt")));
    BooksBackend b;
    auto hits = [&](const QString& q) { return int(b.search(q).size()); };
    CHECK(b.books().size() == 6);
    // Unchanged behaviour.
    CHECK(hits(QStringLiteral("")) == 6);
    CHECK(hits(QStringLiteral("   ")) == 6);
    CHECK(hits(QStringLiteral("plain")) == 1);
    CHECK(hits(QStringLiteral("PLAIN BOOK")) == 1);
    CHECK(hits(QStringLiteral("xyzzy")) == 0);
    CHECK(hits(QStringLiteral("café")) == 2); // composed + decomposed
    // Backend batch894: unaccented query finds accented titles.
    CHECK(hits(QStringLiteral("cafe")) == 2);
    CHECK(hits(QStringLiteral("zoe")) == 1);
    CHECK(hits(QStringLiteral("sao paulo")) == 1);
    CHECK(hits(QStringLiteral("resume")) == 1);
    CHECK(hits(QStringLiteral("soren")) == 1);
    CHECK(hits(QStringLiteral("strasse")) == 1);
    CHECK(hits(QStringLiteral("aesop")) == 1);
    // Accented query still finds them (fold both sides).
    CHECK(hits(QStringLiteral("são")) == 1);
    CHECK(hits(QStringLiteral("résumé")) == 1);
    // A query of only combining marks folds to nothing: no hits,
    // never everything.
    CHECK(hits(QStringLiteral("́")) == 0);
    // Backend batch1193 (booksfold1193): search matched the whole
    // folded query as one substring, so word order / punctuation
    // joining words defeated it -- "zoe cafe" missed "Café with
    // Zoë", "sao-paulo" missed "São Paulo Guide". Every folded
    // word must match, punctuation is a separator on both sides.
    CHECK(hits(QStringLiteral("zoe cafe")) == 1);
    CHECK(hits(QStringLiteral("sao-paulo")) == 1);
    CHECK(hits(QStringLiteral("cafe,zoe")) == 1);
    CHECK(hits(QStringLiteral("cafe_with_zoe")) == 1);
    CHECK(hits(QStringLiteral("paulo/guide")) == 1);
    CHECK(hits(QStringLiteral("soren resume")) == 1);
    CHECK(hits(QStringLiteral("sao  paulo")) == 1);
    CHECK(hits(QStringLiteral("cafe!")) == 2);
    CHECK(hits(QStringLiteral("!!!")) == 0);
    CHECK(hits(QStringLiteral("cafe xyzzy")) == 0);
    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
