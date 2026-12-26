// Backend batch883: Calendar search was diacritic-blind --
// contains(CaseInsensitive) only, so "cafe" never found the
// user's own "Café with Zoë", "sao paulo" missed a São Paulo
// location, and a composed query missed a decomposed stored
// title (and vice versa). Search must fold Latin diacritics on
// both sides (macOS Calendar grammar) across title/location/
// notes without mangling non-Latin text, and plain substring
// behaviour must stay exactly as before.
#include "backend.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static bool has(const QVariantList& list, const QString& title) {
    for (const QVariant& v : list)
        if (v.toMap().value(QStringLiteral("title")).toString() == title)
            return true;
    return false;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-calendar"));

    CalendarBackend backend;
    check(!backend.addEvent(QStringLiteral("Café with Zoë"),
                            QStringLiteral("2027-01-05"),
                            QStringLiteral("10:00"), QStringLiteral("11:00"),
                            QStringLiteral("São Paulo office"),
                            QStringLiteral("Résumé review with Søren"),
                            QStringLiteral("blue")).isEmpty(),
          "accented event created");
    // Decomposed stored spelling: e + combining acute.
    const QString decomposed = QStringLiteral("Rene\u0301e recital");
    check(!backend.addEvent(decomposed, QStringLiteral("2027-01-06"),
                            QString(), QString(), QString(), QString(),
                            QStringLiteral("green")).isEmpty(),
          "decomposed-title event created");
    check(!backend.addEvent(QStringLiteral("Plain standup"),
                            QStringLiteral("2027-01-07"),
                            QStringLiteral("09:00"), QStringLiteral("09:30"),
                            QString(), QString(),
                            QStringLiteral("orange")).isEmpty(),
          "plain event created");

    check(has(backend.search(QStringLiteral("cafe")),
              QStringLiteral("Café with Zoë")),
          "unaccented cafe finds Café title");
    check(has(backend.search(QStringLiteral("ZOE")),
              QStringLiteral("Café with Zoë")),
          "unaccented ZOE finds Zoë title");
    check(has(backend.search(QStringLiteral("sao paulo")),
              QStringLiteral("Café with Zoë")),
          "unaccented sao paulo finds São Paulo location");
    check(has(backend.search(QStringLiteral("resume")),
              QStringLiteral("Café with Zoë")),
          "unaccented resume finds Résumé notes");
    check(has(backend.search(QStringLiteral("soren")),
              QStringLiteral("Café with Zoë")),
          "soren finds Søren notes (ø has no decomposition)");
    check(has(backend.search(QStringLiteral("café")),
              QStringLiteral("Café with Zoë")),
          "accented query still finds accented title");
    check(has(backend.search(QStringLiteral("renée")), decomposed),
          "composed query finds decomposed stored title");
    check(has(backend.search(QStringLiteral("renee")), decomposed),
          "unaccented renee finds decomposed stored title");
    check(has(backend.search(QStringLiteral("standup")),
              QStringLiteral("Plain standup")),
          "plain substring search unchanged");
    check(backend.search(QStringLiteral("xyzzy")).isEmpty(),
          "non-matching query still finds nothing");
    check(backend.search(QStringLiteral("\u0301")).isEmpty(),
          "combining-mark-only query matches nothing, not everything");
    check(backend.search(QString()).isEmpty(),
          "empty query still returns no hits");

    std::printf(failures ? "%d FAILURES\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
