// Backend batch843: Help search was one whole-query substring,
// so a multi-word query only matched when the exact phrase
// appeared verbatim: "memo recording", "dock windows" and
// "offline handbook" returned nothing even though one topic
// contains both words. Every whitespace-separated word must
// now match the topic (title or body, case-insensitive
// substring as before); punctuation clinging to a word
// ("dock,") must not defeat it. Single-word, empty and
// no-match behaviour is unchanged.
#include "backend.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static QStringList titles(const QVariantList& rows) {
    QStringList out;
    for (const QVariant& v : rows)
        out << v.toMap().value(QStringLiteral("title")).toString();
    return out;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    HelpBackend help;
    const int all = help.topics().size();
    check(all > 0, "topics present");
    check(help.search(QString()).size() == all,
          "empty query returns every topic");
    check(help.search(QStringLiteral("   ")).size() == all,
          "blank query returns every topic");
    check(titles(help.search(QStringLiteral("dock")))
              .contains(QStringLiteral("Desktop, Dock and windows")),
          "single word still matches");
    check(titles(help.search(QStringLiteral("DOCK WINDOWS")))
              .contains(QStringLiteral("Desktop, Dock and windows")),
          "two title words match in any case");
    check(titles(help.search(QStringLiteral("windows dock")))
              .contains(QStringLiteral("Desktop, Dock and windows")),
          "word order does not matter");
    check(titles(help.search(QStringLiteral("memo recording")))
              .contains(QStringLiteral("Voice Memos")),
          "title word + body word match one topic");
    check(titles(help.search(QStringLiteral("offline handbook")))
              .contains(QStringLiteral("About this build")),
          "two body words match one topic");
    check(titles(help.search(QStringLiteral("dock, windows")))
              .contains(QStringLiteral("Desktop, Dock and windows")),
          "punctuation on a word does not defeat the match");
    check(titles(help.search(QStringLiteral("  dock   windows  ")))
              .contains(QStringLiteral("Desktop, Dock and windows")),
          "extra spacing does not defeat the match");
    check(help.search(QStringLiteral("dock zzznope")).isEmpty(),
          "every word must match (no partial-topic hits)");
    check(help.search(QStringLiteral("zzznope")).isEmpty(),
          "unknown word matches nothing");
    std::printf("%s %d/%d\n", failures ? "FAILURES" : "ALL PASS",
                checks - failures, checks);
    return failures ? 1 : 0;
}
