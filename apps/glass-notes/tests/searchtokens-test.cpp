// Backend batch929: Notes search (and smart-folder query, which
// shares matchesQuery) matched the whole query as one substring of
// one field, case-insensitively only. Real NotesBackend, temp XDG.
#include "backend.h"
#include <QDir>
#include <QGuiApplication>
#include <QStandardPaths>
#include <cstdio>
static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool hasTitle(const QVariantList& rows, const QString& t) {
    for (const QVariant& v : rows)
        if (v.toMap().value("title").toString() == t) return true;
    return false;
}
int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName("glass-notes-searchtokens-test");
    QDir().mkpath(QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation));
    NotesBackend b;
    const QString a = b.createNote("Notes");
    b.updateNote(a, QStringLiteral("Café budget"),
                 QStringLiteral("Zoë sent the quarterly report"));
    b.addTag(a, "work");
    const QString c = b.createNote("Notes");
    b.updateNote(c, "Shopping", "milk and eggs");
    auto q = [&](const QString& s) { return b.search(s, "All Notes"); };
    check(hasTitle(q("cafe"), QStringLiteral("Café budget")),
          "cafe finds Café (diacritic fold)");
    check(hasTitle(q("zoe"), QStringLiteral("Café budget")),
          "zoe finds Zoë in body");
    check(hasTitle(q("budget report"), QStringLiteral("Café budget")),
          "title word + body word both match");
    check(hasTitle(q("report budget"), QStringLiteral("Café budget")),
          "word order does not matter");
    check(hasTitle(q("cafe  zoe"), QStringLiteral("Café budget")),
          "double space still matches");
    check(hasTitle(q("#work budget"), QStringLiteral("Café budget")),
          "tag token + title token match");
    check(q("budget milk").isEmpty(),
          "words split across notes match neither");
    check(q("cafe absent").isEmpty(), "absent word excludes note");
    check(hasTitle(q("shopping"), "Shopping"), "plain search unchanged");
    check(q("").size() == 2, "empty query lists all");
    // Smart folder query shares matchesQuery.
    QVariantMap r = b.createSmartFolder(
        "Cafe reports", {{"query", "cafe report"}});
    check(r.value("ok").toBool(), "smart folder created");
    const QString view = "smart:" + r.value("id").toString();
    check(hasTitle(b.search("", view), QStringLiteral("Café budget")),
          "smart-folder query folds + tokenises too");
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
