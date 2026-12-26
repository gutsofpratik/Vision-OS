// Backend batch863: Contacts search was diacritic-blind --
// contains(CaseInsensitive) only, so "jose" never found the
// user's own "José", "zoe" missed "Zoë", and a decomposed
// query missed the composed stored name (and vice versa).
// Search must fold Latin diacritics on both sides (macOS
// Contacts grammar) without mangling non-Latin names, and
// plain substring behaviour must stay exactly as before.
#include "backend.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static bool has(const QVariantList& list, const QString& name) {
    for (const QVariant& v : list)
        if (v.toMap().value(QStringLiteral("name")).toString() == name)
            return true;
    return false;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-contacts"));

    ContactsBackend backend;
    backend.saveContact(QString(), QStringLiteral("José Álvarez"),
                        QStringLiteral("jose@example.com"),
                        QStringLiteral("+34 600 123 456"),
                        QStringLiteral("Café Central"), QString());
    backend.saveContact(QString(), QStringLiteral("Zoë Saldaña"),
                        QString(), QString(), QString(), QString());
    backend.saveContact(QString(), QStringLiteral("Søren Łukasiewicz"),
                        QString(), QString(), QString(), QString());
    // Decomposed stored spelling: e + combining acute.
    const QString decomposed =
        QStringLiteral("Rene\u0301e Auteuil");
    backend.saveContact(QString(), decomposed, QString(), QString(),
                        QString(), QString());
    backend.saveContact(QString(), QStringLiteral("Plain Bob"),
                        QString(), QString(), QString(), QString());

    check(has(backend.search(QStringLiteral("jose")),
              QStringLiteral("José Álvarez")),
          "unaccented jose finds José");
    check(has(backend.search(QStringLiteral("ALVAREZ")),
              QStringLiteral("José Álvarez")),
          "unaccented ALVAREZ finds Álvarez");
    check(has(backend.search(QStringLiteral("zoe")),
              QStringLiteral("Zoë Saldaña")),
          "unaccented zoe finds Zoë");
    check(has(backend.search(QStringLiteral("saldana")),
              QStringLiteral("Zoë Saldaña")),
          "saldana finds Saldaña (ñ folds to n)");
    check(has(backend.search(QStringLiteral("soren")),
              QStringLiteral("Søren Łukasiewicz")),
          "soren finds Søren (ø has no decomposition)");
    check(has(backend.search(QStringLiteral("lukasiewicz")),
              QStringLiteral("Søren Łukasiewicz")),
          "lukasiewicz finds Łukasiewicz (ł folds to l)");
    check(has(backend.search(QStringLiteral("cafe")),
              QStringLiteral("José Álvarez")),
          "cafe finds org Café Central");
    check(has(backend.search(QStringLiteral("renée")), decomposed),
          "composed query finds decomposed stored name");
    check(has(backend.search(QStringLiteral("renee")), decomposed),
          "unaccented renee finds decomposed stored name");
    check(has(backend.search(QStringLiteral("bob")),
              QStringLiteral("Plain Bob")),
          "plain substring search unchanged");
    check(backend.search(QStringLiteral("xyzzy")).isEmpty(),
          "non-matching query still finds nothing");
    check(backend.search(QStringLiteral("\u0301")).isEmpty(),
          "combining-mark-only query matches nothing, not everything");
    check(backend.search(QString()).size() == 5,
          "empty query still returns every contact");

    std::printf(failures ? "%d FAILURES\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
