// Harness for the offline dictionary backend: phrase matching,
// contraction expansion, derived-form (stem) fallback marked
// derived, sentence capitalisation, unknown marking, numbers,
// romanised Hindi input, and the new function-word entries.
#include "backend.h"
#include <QGuiApplication>
#include <QSettings>
#include <QVariantMap>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
static QVariantMap tr(TranslateBackend& b, const char* text,
                      const char* from, const char* to) {
    return b.translateEx(QString::fromUtf8(text),
                         QString::fromLatin1(from),
                         QString::fromLatin1(to)).toMap();
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS-test"));
    app.setApplicationName(QStringLiteral("glass-translate-test"));
    TranslateBackend b;

    check(b.entryCount() >= 354, "dictionary grew past 332 entries");

    auto r = tr(b, "good morning friend", "en", "hi");
    check(r.value("known").toInt() == 2
              && r.value("total").toInt() == 2,
          "phrase + word all known");
    check(r.value("result").toString().contains(
              QString::fromUtf8("सुप्रभात")),
          "phrase gloss present");

    // Contractions reach phrases and function words.
    r = tr(b, "I don't understand", "en", "hi");
    check(r.value("known").toInt() == r.value("total").toInt()
              && r.value("unknown").toStringList().isEmpty(),
          "don't expands into the known phrase");
    r = tr(b, "it isn't good", "en", "hi");
    check(r.value("unknown").toStringList().isEmpty(),
          "isn't expands to is + not, both known");
    r = tr(b, "where's the station", "en", "hi");
    check(r.value("unknown").toStringList().size() == 1,
          "where's expands; only 'the' stays unknown");

    // Derived forms: stem gloss, marked derived, counted known.
    r = tr(b, "books and friends", "en", "hi");
    check(r.value("derived").toInt() == 2
              && r.value("known").toInt() == 3,
          "plurals match via root, marked derived");
    check(r.value("result").toString().contains(
              QString::fromUtf8("किताब")),
          "books glosses as book");
    r = tr(b, "reading slowly", "en", "hi");
    check(r.value("derived").toInt() == 2
              && r.value("unknown").toStringList().isEmpty(),
          "-ing and -ly forms match via root");
    r = tr(b, "stories", "en", "hi");
    check(r.value("derived").toInt() == 1, "stories -> story");
    r = tr(b, "running", "en", "hi");
    check(r.value("derived").toInt() == 1
              && r.value("result").toString()
                     == QString::fromUtf8("दौड़ना"),
          "running undoubles to run");
    r = tr(b, "zxqvbn", "en", "hi");
    check(r.value("known").toInt() == 0
              && r.value("result").toString()
                     .contains(QStringLiteral("[?zxqvbn]")),
          "genuinely unknown still marked, never guessed");
    r = tr(b, "glass", "en", "hi");
    check(r.value("known").toInt() == 0,
          "ss-ending is not stripped to a fake stem");

    // Sentence capitalisation + punctuation/prefix preservation.
    r = tr(b, "namaste. dhanyavaad dost", "hi", "en");
    check(r.value("result").toString()
              .startsWith(QStringLiteral("Hello. Thank")),
          "each English sentence capitalised");
    r = tr(b, "\"hello friend!\"", "en", "hi");
    check(r.value("result").toString().startsWith(
              QStringLiteral("\"")),
          "leading quote preserved");

    // Numbers and romanised input still work.
    r = tr(b, "5 books", "en", "mr");
    check(r.value("known").toInt() == 2
              && r.value("result").toString().startsWith(
                     QStringLiteral("5 ")),
          "numbers pass through, Marathi derived plural");
    r = tr(b, "namaste", "hi", "en");
    check(r.value("result").toString() == QStringLiteral("Hello"),
          "romanised Hindi input");

    std::printf("%s: %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
