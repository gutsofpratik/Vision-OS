// Contacts search must cover notes (testing579 F5) and the stale
// blank-name error must be clearable on selection (F10).
#include "backend.h"
#include <QCoreApplication>
#include <cstdio>
static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("GlassOS-test582"));
    QCoreApplication::setApplicationName(QStringLiteral("glass-contacts-test582"));
    ContactsBackend b;
    for (const QVariant& v : b.contacts())
        b.removeContact(v.toMap().value(QStringLiteral("id")).toString());
    const QString ada = b.saveContact(QString(), QStringLiteral("Ada Lovelace"),
        QStringLiteral("ada@example.com"), QString(), QStringLiteral("Analytical Engines"),
        QStringLiteral("First programmer"));
    const QString alan = b.saveContact(QString(), QStringLiteral("Alan Turing"),
        QString(), QString(), QStringLiteral("Bletchley"), QStringLiteral("Enigma work"));
    expect(!ada.isEmpty() && !alan.isEmpty(), "contacts saved");
    expect(b.search(QStringLiteral("enigma")).size() == 1, "notes term finds Alan");
    expect(b.search(QStringLiteral("PROGRAMMER")).size() == 1, "notes search case-insensitive");
    expect(b.search(QStringLiteral("bletchley")).size() == 1, "org search still works");
    expect(b.search(QStringLiteral("zzzz")).isEmpty(), "no-results empty");
    expect(b.saveContact(QString(), QStringLiteral("  "), QString(), QString(),
                         QString(), QString()).isEmpty()
           && b.error().contains(QStringLiteral("needs at least")),
           "blank name error set");
    b.clearError();
    expect(b.error().isEmpty(), "clearError clears stale error");
    b.clearError();
    expect(b.error().isEmpty(), "clearError idempotent");
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
