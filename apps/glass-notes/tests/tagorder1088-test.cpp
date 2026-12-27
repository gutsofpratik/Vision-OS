// Backend batch1088: Notes sidebar tag order was codepoint
// order. tags() sorted display names with
// QString::compare(Qt::CaseInsensitive), so every accented tag
// (emile with E-acute, asa with A-ring, oyvind with O-slash)
// sorted after "zebra", and numbered tags read studio10
// before studio2. The sidebar must collate in reading order
// (user locale, numeric runs by value), like Contacts (968),
// Photos People (978), Font Book (988) and Music (993).
#include "backend.h"
#include <QDir>
#include <QGuiApplication>
#include <QStandardPaths>
#include <cstdio>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static QStringList tagNames(NotesBackend& b) {
    QStringList out;
    for (const QVariant& v : b.tags())
        out << v.toMap().value(QStringLiteral("name")).toString();
    return out;
}
static int indexOf(const QStringList& list, const QString& name) {
    return int(list.indexOf(name));
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName("glass-notes-tagorder1088-test");
    QDir().mkpath(QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation));

    NotesBackend b;
    const QString id = b.createNote(QStringLiteral("Notes"));
    b.updateNote(id, QStringLiteral("Order"), QStringLiteral("body"));
    // Deliberately codepoint-hostile insertion order.
    const QStringList seed = {
        QStringLiteral("zebra"),
        QString::fromUtf8("\xc3\x89mile"),   // Emile, E-acute
        QStringLiteral("studio10"),
        QString::fromUtf8("\xc3\x85sa"),     // Asa, A-ring
        QStringLiteral("bob"),
        QStringLiteral("studio2"),
        QString::fromUtf8("\xc3\x98yvind"),  // Oyvind, O-slash
        QStringLiteral("apple"),
        QString::fromUtf8("\xc3\x81lvarez"), // Alvarez, A-acute
    };
    for (const QString& t : seed) {
        const QVariantMap r = b.addTag(id, t);
        check(r.value(QStringLiteral("ok")).toBool(),
              QStringLiteral("addTag ") + t);
    }
    const QStringList names = tagNames(b);
    std::printf("order: %s\n", qPrintable(names.join(QStringLiteral(", "))));
    check(names.size() == seed.size(), "all tags listed once");
    check(indexOf(names, QString::fromUtf8("\xc3\x81lvarez"))
              < indexOf(names, QStringLiteral("apple")),
          "Alvarez before apple (accent collates with A)");
    check(indexOf(names, QString::fromUtf8("\xc3\x85sa"))
              < indexOf(names, QStringLiteral("bob")),
          "Asa before bob (ring collates with A, not after Z)");
    check(indexOf(names, QString::fromUtf8("\xc3\x89mile"))
              < indexOf(names, QStringLiteral("studio2")),
          "Emile before studio2 (accent collates with E)");
    check(indexOf(names, QString::fromUtf8("\xc3\x98yvind"))
              < indexOf(names, QStringLiteral("zebra")),
          "Oyvind before zebra (slash collates with O)");
    check(indexOf(names, QStringLiteral("studio2"))
              < indexOf(names, QStringLiteral("studio10")),
          "studio2 before studio10 (numeric runs by value)");
    check(indexOf(names, QStringLiteral("apple"))
              < indexOf(names, QStringLiteral("bob"))
              && indexOf(names, QStringLiteral("bob"))
                     < indexOf(names, QStringLiteral("zebra")),
          "plain ASCII order unchanged");
    // Deterministic across calls (hash iteration must not leak).
    check(tagNames(b) == names, "order stable across calls");

    std::printf("%d checks, %d failure(s)\n", checks, failures);
    return failures ? 1 : 0;
}
