// Backend batch828: Dictionary search was case-insensitive only
// (word.toLower().startsWith(query.toLower())), so an unaccented
// query never found an accented word: "cafe" missed the user's
// own "café", "resume" missed "résumé", "naive" missed "naïve"
// -- in both the user-word loop and the system-wordlist loop
// (hunspell en_US carries café/résumé/naïve). macOS Dictionary
// lookup is diacritic-insensitive. Prefix semantics, the 60-row
// cap and result order must stay exactly as they were.
#include "backend.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static bool hasWord(const QVariantList& list, const QString& word) {
    for (const QVariant& v : list)
        if (v.toMap().value(QStringLiteral("word")).toString() == word)
            return true;
    return false;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-dictionary"));

    DictionaryBackend b;
    b.addWord(QStringLiteral("café"), QStringLiteral("coffee house"));
    b.addWord(QStringLiteral("résumé"), QStringLiteral("cv"));
    b.addWord(QStringLiteral("naïve"), QStringLiteral("innocent"));
    b.addWord(QStringLiteral("Æsop"), QStringLiteral("fables"));
    b.addWord(QStringLiteral("straße"), QStringLiteral("street"));
    b.addWord(QStringLiteral("plain"), QStringLiteral("simple"));
    // Backend batch1168 (searchkey1168): punctuation variants and
    // non-Latin marks. A word pasted from the web carries a curly
    // apostrophe; the system list carries ASCII. Both spellings
    // must find both. Dash variants likewise. And a Hindi vowel
    // sign is part of the word, never folded away (batch863/894
    // precedent in Contacts/Books): "कत" must not match "किताब".
    b.addWord(QStringLiteral("don\u2019t"), QStringLiteral("do not"));
    b.addWord(QStringLiteral("well\u2011known"), QStringLiteral("famous"));
    b.addWord(QStringLiteral("\u0915\u093f\u0924\u093e\u092c"),
              QStringLiteral("book"));

    check(hasWord(b.search(QStringLiteral("cafe")), QStringLiteral("café")),
          "unaccented cafe finds café");
    check(hasWord(b.search(QStringLiteral("CAFÉ")), QStringLiteral("café")),
          "accented uppercase CAFÉ finds café");
    check(hasWord(b.search(QStringLiteral("resume")), QStringLiteral("résumé")),
          "resume finds résumé");
    check(hasWord(b.search(QStringLiteral("naive")), QStringLiteral("naïve")),
          "naive finds naïve");
    check(hasWord(b.search(QStringLiteral("aesop")), QStringLiteral("Æsop")),
          "aesop finds Æsop");
    check(hasWord(b.search(QStringLiteral("strasse")), QStringLiteral("straße")),
          "strasse finds straße");
    check(hasWord(b.search(QStringLiteral("pla")), QStringLiteral("plain")),
          "plain prefix still works");
    check(b.search(QStringLiteral("afe")).isEmpty()
              || !hasWord(b.search(QStringLiteral("afe")), QStringLiteral("café")),
          "prefix semantics kept (afe does not match café)");
    check(b.search(QStringLiteral("")).isEmpty(), "empty query still empty");
    check(!hasWord(b.search(QStringLiteral("cafe")), QStringLiteral("plain")),
          "cafe does not match unrelated plain");
    check(hasWord(b.search(QStringLiteral("don't")),
                  QStringLiteral("don\u2019t")),
          "ASCII don't finds curly don\u2019t");
    check(hasWord(b.search(QStringLiteral("don\u2019")),
                  QStringLiteral("don\u2019t")),
          "curly query finds curly word");
    check(hasWord(b.search(QStringLiteral("don\u02bc")),
                  QStringLiteral("don\u2019t")),
          "modifier-apostrophe query finds curly word");
    check(hasWord(b.search(QStringLiteral("well-known")),
                  QStringLiteral("well\u2011known")),
          "ASCII hyphen finds non-breaking hyphen word");
    check(hasWord(b.search(QStringLiteral("well\u2013k")),
                  QStringLiteral("well\u2011known")),
          "en-dash query finds non-breaking hyphen word");
    check(hasWord(b.search(QStringLiteral("\u0915\u093f\u0924")),
                  QStringLiteral("\u0915\u093f\u0924\u093e\u092c")),
          "Hindi query with vowel sign finds the word");
    check(!hasWord(b.search(QStringLiteral("\u0915\u0924")),
                   QStringLiteral("\u0915\u093f\u0924\u093e\u092c")),
          "Hindi query without vowel sign does not match");
    std::printf(failures ? "%d FAILURES\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
