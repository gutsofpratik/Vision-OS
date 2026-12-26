// Security batch686: shell speech text is attacker-influenced
// (a notification summary any session-bus app supplies, or text
// selected on a web page / typed for type-to-speak). It reached
// spd-say/espeak-ng/espeak as a bare final argv, so dash-leading
// text was parsed as a tool OPTION: espeak "-f/etc/passwd"
// reads and speaks that file, "-w<path>" writes/truncates a WAV
// at that path, spd-say "-S" cancels speech. Translate
// (GlassSpeech::guarded) and Photos (batch188 READY) already
// guard this shape; the two shell twins did not.
#include "speecharg.h"
#include <QStringList>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(const char* name, bool ok) {
    ++checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) ++failures;
}

int main() {
    using GlassShellSpeech::guardedSpeechArgument;
    const QStringList hostile = {
        QStringLiteral("-f/etc/passwd"),
        QStringLiteral("-w/tmp/pwned.wav"),
        QStringLiteral("-S"),
        QStringLiteral("--help"),
        QStringLiteral("-"),
    };
    for (const QString& t : hostile) {
        const QString a = guardedSpeechArgument(t);
        check(qPrintable(QStringLiteral("dash-leading not an option: ") + t),
              !a.startsWith(QLatin1Char('-')) && a.trimmed() == t);
    }
    check("normal text unchanged",
          guardedSpeechArgument(QStringLiteral("Meeting at noon"))
              == QStringLiteral("Meeting at noon"));
    check("empty unchanged", guardedSpeechArgument(QString()).isEmpty());
    check("leading-space text unchanged",
          guardedSpeechArgument(QStringLiteral(" -f/etc/passwd"))
              == QStringLiteral(" -f/etc/passwd"));
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
