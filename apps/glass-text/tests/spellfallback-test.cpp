// Backend harness: spell checker fallback. spellCheck/
// spellSuggest picked hunspell whenever it merely existed in a
// trusted dir; a present-but-broken hunspell (cannot exec,
// exits nonzero) dead-ended as "unavailable" even with a
// working aspell installed -- same class as the speech-tool
// fallback (batches63/64). A failed checker must fall through
// to the next trusted checker; all failing stays honest.
// Run via tests/run-spellfallback-test.sh. Harness, NOT VM.
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool writeExe(const QString& path, const QByteArray& body) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(body);
    f.close();
    return ::chmod(qPrintable(path), 0755) == 0;
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName("glass-text-spell-test");
    char tmpl[] = "/tmp/glass-text-spell-test-XXXXXX";
    const char* made = ::mkdtemp(tmpl);
    if (!made) { std::printf("FAIL mkdtemp\n"); return 1; }
    const QString dir = QString::fromLatin1(made);
    // Working aspell stand-in: list -> quikc, -a -> the.
    check(writeExe(dir + "/aspell",
        "#!/bin/sh\ncat >/dev/null\n"
        "if [ \"$1\" = list ]; then echo quikc; "
        "else echo '& teh 1 0: the'; fi\n"),
        "fake aspell written");
    qputenv("PATH", (dir + ":/usr/bin:/bin").toUtf8());
    qputenv("GLASS_TEXT_TEST_HARNESS", "1");
    TextBackend b;

    // 1. hunspell present but unstartable (bad interpreter):
    // spellCheck must fall through to aspell, not dead-end.
    check(writeExe(dir + "/hunspell",
                   "#!/nonexistent/interp\nexit 0\n"),
          "bad-interpreter hunspell written");
    QVariantMap r = b.spellCheck("The quikc fox").toMap();
    check(r.value("available").toBool()
              && r.value("checker").toString() == "aspell"
              && !r.value("words").toList().isEmpty()
              && r.value("words").toList().first().toMap()
                     .value("word").toString() == "quikc",
          "unstartable hunspell -> spellCheck via aspell");
    r = b.spellSuggest("teh").toMap();
    check(r.value("available").toBool()
              && r.value("checker").toString() == "aspell"
              && r.value("suggestions").toList().contains(
                     QVariant(QStringLiteral("the"))),
          "unstartable hunspell -> spellSuggest via aspell");

    // 2. hunspell starts but fails (nonzero, partial stdout):
    // partial output must not pass as the result; aspell wins.
    check(writeExe(dir + "/hunspell",
                   "#!/bin/sh\ncat >/dev/null\necho partialword\n"
                   "echo broken >&2\nexit 3\n"),
          "failing hunspell written");
    r = b.spellCheck("The quikc fox").toMap();
    check(r.value("available").toBool()
              && r.value("checker").toString() == "aspell"
              && !r.value("words").toList().isEmpty()
              && r.value("words").toList().first().toMap()
                     .value("word").toString() == "quikc",
          "failing hunspell -> spellCheck via aspell, no partial");
    r = b.spellSuggest("teh").toMap();
    check(r.value("available").toBool()
              && r.value("checker").toString() == "aspell",
          "failing hunspell -> spellSuggest via aspell");

    // 3. Working hunspell still wins (order unchanged).
    check(writeExe(dir + "/hunspell",
        "#!/bin/sh\ncat >/dev/null\n"
        "if [ \"$1\" = -l ]; then echo quikc; "
        "else echo '& teh 1 0: the'; fi\n"),
        "working hunspell written");
    r = b.spellCheck("The quikc fox").toMap();
    check(r.value("available").toBool()
              && r.value("checker").toString() == "hunspell",
          "working hunspell still preferred");

    // 4. Both broken: honest unavailable, never fake success.
    check(writeExe(dir + "/hunspell",
                   "#!/nonexistent/interp\nexit 0\n")
              && writeExe(dir + "/aspell",
                          "#!/bin/sh\nexit 3\n"),
          "both-broken fakes written");
    r = b.spellCheck("The quikc fox").toMap();
    check(!r.value("available").toBool()
              && !r.value("error").toString().isEmpty()
              && r.value("words").toList().isEmpty(),
          "both checkers broken -> honest unavailable");
    r = b.spellSuggest("teh").toMap();
    check(!r.value("available").toBool()
              && !r.value("error").toString().isEmpty(),
          "both checkers broken -> honest no suggestions");

    std::printf(failures ? "\n%d failure(s)\n" : "\nALL PASS\n",
                failures);
    return failures ? 1 : 0;
}
