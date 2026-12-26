// Security batch691 harness: dictation transcript handed to
// wtype must be typed as text, never parsed as a wtype
// option. wtype's grammar is [OPTION_OR_TEXT]... -- [TEXT]...
// with -M/-m modifier, -P/-p/-k named key, -d/-s timing, and
// a bare "-" meaning "read text to type from stdin". The old
// call passed the transcript as the sole argv, so a
// transcript that is exactly "-" made wtype read the shell's
// stdin (blocking to the 4 s timeout, or typing whatever the
// shell's stdin carried into the focused app), and
// option-shaped transcripts ("-k", "-M", "-s", ...) were
// consumed as options instead of being typed.
#include "dictationarg.h"
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static void expect(const QString& text) {
    const QStringList args =
        GlassDictation::wtypeArguments(text);
    check(args.size() == 2
              && args.at(0) == QStringLiteral("--")
              && args.at(1) == text,
          QStringLiteral("wtype args for \"%1\" are [--, text]")
              .arg(text));
}

int main() {
    expect(QStringLiteral("-"));
    expect(QStringLiteral("-k"));
    expect(QStringLiteral("-M"));
    expect(QStringLiteral("-s"));
    expect(QStringLiteral("-d"));
    expect(QStringLiteral("-P"));
    expect(QStringLiteral("--"));
    expect(QStringLiteral("- item one"));
    expect(QStringLiteral("hello world"));
    expect(QString());
    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n",
                failures);
    return failures ? 1 : 0;
}
