// Backend batch873: Messages search was diacritic-blind --
// contains(CaseInsensitive) only, so "zoe" never found the
// "Zoë" conversation, "cafe" missed a message about the café,
// and a composed query missed decomposed stored text (and vice
// versa). Search must fold Latin diacritics on both sides
// (macOS Messages grammar) without mangling non-Latin text,
// and plain substring behaviour must stay exactly as before.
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
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-messages-diacritic-test");

    MessagesBackend b;
    const QString zoe = b.createConversation(QStringLiteral("Zoë Saldaña"));
    const QString jose = b.createConversation(
        QString::fromUtf8("Jose\xcc\x81 A\xcc\x81lvarez")); // decomposed
    const QString plain = b.createConversation(QStringLiteral("Alice"));
    const QString hindi = b.createConversation(
        QString::fromUtf8("\xe0\xa4\x95\xe0\xa4\xbf\xe0\xa4\xb0\xe0\xa4\xa3")); // किरण
    check(!zoe.isEmpty() && !jose.isEmpty() && !plain.isEmpty()
              && !hindi.isEmpty(),
          "seed conversations created");
    b.sendMessage(zoe, QStringLiteral("Meet at the café mañana"));
    b.sendMessage(plain, QStringLiteral("Straße Æsop œuvre"));
    b.sendMessage(hindi, QString::fromUtf8(
        "\xe0\xa4\x95\xe0\xa4\xbf\xe0\xa4\xb0\xe0\xa4\xa3 "
        "\xe0\xa4\x86\xe0\xa4\x88")); // किरण आई

    check(has(b.search(QStringLiteral("zoe")), QStringLiteral("Zoë Saldaña")),
          "zoe finds Zoë");
    check(has(b.search(QStringLiteral("SALDANA")),
              QStringLiteral("Zoë Saldaña")),
          "SALDANA finds Saldaña");
    check(b.search(QStringLiteral("alvarez")).size() == 1,
          "alvarez finds decomposed Álvarez");
    check(b.search(QStringLiteral("José")).size() == 1,
          "composed query finds decomposed José");
    check(has(b.search(QStringLiteral("cafe")), QStringLiteral("Zoë Saldaña")),
          "cafe finds café in message body");
    check(has(b.search(QStringLiteral("manana")),
              QStringLiteral("Zoë Saldaña")),
          "manana finds mañana in message body");
    check(has(b.search(QStringLiteral("strasse")), QStringLiteral("Alice")),
          "strasse finds Straße");
    check(has(b.search(QStringLiteral("aesop")), QStringLiteral("Alice")),
          "aesop finds Æsop");
    check(has(b.search(QStringLiteral("oeuvre")), QStringLiteral("Alice")),
          "oeuvre finds œuvre");
    check(has(b.search(QStringLiteral("alice")), QStringLiteral("Alice")),
          "plain substring still works");
    check(b.search(QString()).size() == 4, "empty query returns all");
    check(b.search(QStringLiteral("xyzzy")).isEmpty(),
          "non-match returns none");
    // Non-Latin combining marks are part of the text: the exact
    // Hindi name still matches, a stripped query must not be
    // invented into a match for a different spelling.
    check(b.search(QString::fromUtf8(
              "\xe0\xa4\x95\xe0\xa4\xbf\xe0\xa4\xb0\xe0\xa4\xa3")).size() == 1,
          "exact Hindi name still matches");
    check(b.search(QString::fromUtf8("\xcc\x81")).isEmpty(),
          "combining-mark-only query matches nothing");

    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
