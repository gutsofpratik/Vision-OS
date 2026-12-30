#include <QStandardPaths>
// Harness for the offline dictionary backend: phrase matching,
// contraction expansion, derived-form (stem) fallback marked
// derived, sentence capitalisation, unknown marking, numbers,
// romanised Hindi input, did-you-mean corrections for unknown
// words, and the new function-word entries.
// Plus Listen: the speech pure core (src/speech.*) and the
// backend process handling against a fake spd-say on PATH —
// no real speech tool or audio device needed.
// Plus image OCR: the pure core (src/ocr.*) and the backend
// process handling against a fake tesseract on PATH — no real
// OCR tool or image needed.
// Plus dictation: the pure core (src/dictation.*) and the
// backend process handling against fake pw-record and
// whisper-cli on PATH with a fake ggml model under the
// throwaway HOME — no microphone or speech model needed.
#include "backend.h"
#include "dictation.h"
#include "languages.h"
#include "ocr.h"
#include "speech.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QClipboard>
#include <QMimeData>
#include <QGuiApplication>
#include <QSet>
#include <QSettings>
#include <QTemporaryDir>
#include <QThread>
#include <QVariantMap>
#include <cstdio>
#include <functional>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
static QVariantMap tr(TranslateBackend& b, const char* text,
                      const char* from, const char* to) {
    return b.translateEx(QString::fromUtf8(text),
                         QString::fromLatin1(from),
                         QString::fromLatin1(to)).toMap();
}
static bool waitFor(QGuiApplication& app,
                    const std::function<bool()>& pred, int timeoutMs = 5000) {
    QElapsedTimer timer;
    timer.start();
    while (!pred() && timer.elapsed() < timeoutMs) {
        app.processEvents();
        QThread::msleep(10);
    }
    app.processEvents();
    return pred();
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS-test"));
    app.setApplicationName(QStringLiteral("glass-translate-test"));
    TranslateBackend b;

    check(b.entryCount() >= 422, "dictionary grew past 422 entries");

    auto r = tr(b, "good morning friend", "en", "hi");
    check(r.value("known").toInt() == 2
              && r.value("total").toInt() == 2,
          "phrase + word all known");
    check(r.value("result").toString().contains(
              QString::fromUtf8("सुप्रभात")),
          "phrase gloss present");

    // Contractions reach phrases and function words.
    r = tr(b, "I don't understand", "en", "hi");
    check(r.value("known").toInt() == r.value("total").toInt()
              && r.value("unknown").toStringList().isEmpty(),
          "don't expands into the known phrase");
    r = tr(b, "it isn't good", "en", "hi");
    check(r.value("unknown").toStringList().isEmpty(),
          "isn't expands to is + not, both known");
    r = tr(b, "where's the station", "en", "hi");
    check(r.value("unknown").toStringList().size() == 1,
          "where's expands; only 'the' stays unknown");

    // Derived forms: stem gloss, marked derived, counted known.
    r = tr(b, "books and friends", "en", "hi");
    check(r.value("derived").toInt() == 2
              && r.value("known").toInt() == 3,
          "plurals match via root, marked derived");
    check(r.value("result").toString().contains(
              QString::fromUtf8("किताब")),
          "books glosses as book");
    r = tr(b, "reading slowly", "en", "hi");
    check(r.value("derived").toInt() == 2
              && r.value("unknown").toStringList().isEmpty(),
          "-ing and -ly forms match via root");
    r = tr(b, "stories", "en", "hi");
    check(r.value("derived").toInt() == 1, "stories -> story");
    r = tr(b, "running", "en", "hi");
    check(r.value("derived").toInt() == 1
              && r.value("result").toString()
                     == QString::fromUtf8("दौड़ना"),
          "running undoubles to run");
    r = tr(b, "zxqvbn", "en", "hi");
    check(r.value("known").toInt() == 0
              && r.value("result").toString()
                     .contains(QStringLiteral("[?zxqvbn]")),
          "genuinely unknown still marked, never guessed");
    r = tr(b, "glass", "en", "hi");
    check(r.value("known").toInt() == 0,
          "ss-ending is not stripped to a fake stem");

    // Sentence capitalisation + punctuation/prefix preservation.
    r = tr(b, "namaste. dhanyavaad dost", "hi", "en");
    check(r.value("result").toString()
              .startsWith(QStringLiteral("Hello. Thank")),
          "each English sentence capitalised");
    r = tr(b, "\"hello friend!\"", "en", "hi");
    check(r.value("result").toString().startsWith(
              QStringLiteral("\"")),
          "leading quote preserved");

    // Numbers and romanised input still work.
    r = tr(b, "5 books", "en", "mr");
    check(r.value("known").toInt() == 2
              && r.value("result").toString().startsWith(
                     QStringLiteral("5 ")),
          "numbers pass through, Marathi derived plural");
    r = tr(b, "namaste", "hi", "en");
    check(r.value("result").toString() == QStringLiteral("Hello"),
          "romanised Hindi input");

    // Did-you-mean: offered for typos, never applied or guessed.
    auto fixesOf = [&b](const char* text, const char* from,
                        const char* to) {
        QVariantMap m = tr(b, text, from, to);
        QStringList words;
        for (const QVariant& w : m.value("words").toList())
            for (const QVariant& s :
                 w.toMap().value("suggestions").toList())
                words << s.toMap().value("word").toString();
        return words;
    };
    r = tr(b, "hello freind", "en", "hi");
    check(r.value("known").toInt() == 1
              && r.value("result").toString()
                     .contains(QStringLiteral("[?freind]")),
          "typo stays unknown, not auto-corrected");
    check(fixesOf("hello freind", "en", "hi")
              .contains(QStringLiteral("friend")),
          "transposition suggests friend");
    check(fixesOf("thankyou", "en", "hi")
              .contains(QStringLiteral("thank you")),
          "compound word suggests the phrase");
    check(fixesOf("helllo", "en", "hi")
              .contains(QStringLiteral("hello")),
          "extra letter suggests hello");
    check(fixesOf("zxqvbn", "en", "hi").isEmpty(),
          "no close entry, no suggestion invented");
    check(fixesOf("the station", "en", "hi").isEmpty(),
          "short article 'the' is never 'corrected'");
    check(fixesOf("books", "en", "hi").isEmpty(),
          "known derived form needs no correction");
    check(fixesOf("namastee", "hi", "en")
              .contains(QStringLiteral("namaste")),
          "romanised Hindi typo suggests romanised form");
    check(fixesOf("नमस्त", "hi", "en")
              .contains(QString::fromUtf8("नमस्ते")),
          "Devanagari typo suggests Devanagari form");
    {
        QVariantList direct = b.corrections(
            QStringLiteral("\"freind,\""), QStringLiteral("en")).toList();
        check(!direct.isEmpty() && direct.size() <= 3
                  && direct.first().toMap().value("word").toString()
                         == QStringLiteral("friend")
                  && direct.first().toMap().value("distance").toInt()
                         == 1,
              "corrections() strips punctuation, best first, capped");
        check(b.corrections(QStringLiteral("friend"),
                            QStringLiteral("en")).toList().isEmpty(),
              "known word gets no corrections");
    }

    // --- Listen pure core ---------------------------------------
    check(GlassSpeech::spokenText(QStringLiteral("[?dost]  namaste\n"))
              == QStringLiteral("dost namaste"),
          "unknown marker spoken as the typed word, whitespace folded");
    check(GlassSpeech::spokenText(QStringLiteral("  [?] ")).isEmpty(),
          "marker-only text speaks nothing");
    {
        QString longText;
        for (int i = 0; i < 200; ++i) longText += QStringLiteral("word ");
        const QString capped = GlassSpeech::spokenText(longText);
        check(capped.size() <= GlassSpeech::kMaxSpokenChars
                  && !capped.endsWith(QLatin1Char(' '))
                  && capped.endsWith(QStringLiteral("word")),
              "long text capped on a word boundary");
    }
    check(GlassSpeech::languageCode(QStringLiteral("hi"))
              == QStringLiteral("hi")
              && GlassSpeech::languageCode(QStringLiteral("MR"))
                     == QStringLiteral("mr")
              && GlassSpeech::languageCode(QStringLiteral("fr")).isEmpty(),
          "language codes en/hi/mr only");
    {
        const auto cmd = GlassSpeech::commandFor(
            QStringLiteral("/usr/bin/spd-say"),
            QStringLiteral("नमस्ते"), QStringLiteral("hi"));
        check(cmd.isValid()
                  && cmd.arguments
                         == QStringList({QStringLiteral("-w"),
                                         QStringLiteral("-l"),
                                         QStringLiteral("hi"),
                                         QStringLiteral("नमस्ते")}),
              "spd-say waits and takes the language");
        const auto es = GlassSpeech::commandFor(
            QStringLiteral("espeak-ng"), QStringLiteral("-hello"),
            QStringLiteral("mr"));
        check(es.isValid()
                  && es.arguments
                         == QStringList({QStringLiteral("-v"),
                                         QStringLiteral("mr"),
                                         QStringLiteral(" -hello")}),
              "espeak-ng voice flag, dash text guarded");
        check(!GlassSpeech::commandFor(QStringLiteral("festival"),
                                       QStringLiteral("hi"),
                                       QStringLiteral("en"))
                   .isValid(),
              "unknown tool yields no command");
        check(!GlassSpeech::commandFor(QStringLiteral("spd-say"),
                                       QStringLiteral("   "),
                                       QStringLiteral("en"))
                   .isValid(),
              "nothing to say yields no command");
        check(GlassSpeech::stopCommandFor(QStringLiteral("/usr/bin/spd-say"))
                      .arguments
                  == QStringList({QStringLiteral("-S")})
              && !GlassSpeech::stopCommandFor(
                      QStringLiteral("espeak-ng"))
                      .isValid(),
              "stop command only for spd-say");
    }

    // --- Listen backend, fake spd-say ---------------------------
    // Speech tool is trusted-dirs only (security batch50): the
    // temp fake runs only under the explicit harness opt-in.
    qputenv("GLASS_TRANSLATE_TEST_HARNESS", "1");
    QTemporaryDir fakeDir;
    check(fakeDir.isValid(), "fake tool dir");
    const QString logPath = fakeDir.path() + QStringLiteral("/speech.log");
    qputenv("GLASS_SPEECH_LOG", logPath.toUtf8());
    {
        QFile script(fakeDir.path() + QStringLiteral("/spd-say"));
        check(script.open(QIODevice::WriteOnly), "fake spd-say written");
        script.write("#!/bin/sh\n"
                     "if [ \"$1\" = \"-S\" ]; then echo STOP >> "
                     "\"$GLASS_SPEECH_LOG\"; "
                     "if [ -n \"$GLASS_SPEECH_STOP_SLEEP\" ]; then "
                     "exec /bin/sleep 5; fi; "
                     "exit \"${GLASS_SPEECH_STOP_EXIT:-0}\"; fi\n"
                     "printf 'SPEECHD_ADDRESS=[%s] "
                     "SPEECHD_HOST=[%s] SPEECHD_PORT=[%s]\\n' "
                     "\"$SPEECHD_ADDRESS\" \"$SPEECHD_HOST\" "
                     "\"$SPEECHD_PORT\" > \"$GLASS_SPEECH_LOG.env\"\n"
                     "printf '%s\\n' \"$@\" > \"$GLASS_SPEECH_LOG\"\n"
                     "if [ -n \"$GLASS_SPEECH_SLEEP\" ]; then "
                     "exec /bin/sleep 30; fi\n"
                     "exit \"${GLASS_SPEECH_EXIT:-0}\"\n");
        script.close();
        script.setPermissions(QFileDevice::ReadOwner
                              | QFileDevice::WriteOwner
                              | QFileDevice::ExeOwner);
    }
    auto readLog = [&logPath] {
        QFile f(logPath);
        return f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll())
            : QString();
    };

    // No tool on PATH: honest refusal, no fake speaking state.
    qputenv("PATH", fakeDir.path().toUtf8() + "/empty");
    check(!b.speechAvailable(), "no tool, speech unavailable");
    check(!b.speak(QStringLiteral("hello"), QStringLiteral("en"),
                   QStringLiteral("source"))
              && !b.speaking()
              && b.error().contains(QStringLiteral("No speech tool")),
          "speak without a tool refuses with the reason");
    check(!b.speak(QStringLiteral("   "), QStringLiteral("en"),
                   QStringLiteral("source")),
          "empty text never speaks");

    // Fake tool: real process, args, speaking state lifecycle.
    qputenv("PATH", fakeDir.path().toUtf8());
    qputenv("GLASS_SPEECH_SLEEP", "");
    qputenv("GLASS_SPEECH_EXIT", "0");
    check(b.speechAvailable(), "fake spd-say found");
    check(b.speak(QStringLiteral("नमस्ते [?dost]"), QStringLiteral("hi"),
                  QStringLiteral("target")),
          "speak starts");
    check(waitFor(app, [&] { return !b.speaking(); }),
          "speaking clears when the tool exits");
    check(b.speakingSide().isEmpty() && b.error().isEmpty(),
          "clean finish, no error");
    check(readLog() == QStringLiteral("-w\n-l\nhi\nनमस्ते dost\n"),
          "tool got wait + language + unmarked text");

    // batch112: planted speech-server env must never reach
    // spd-say (fake server would receive the spoken text);
    // scrubbedEnvironment unsets it, session defaults apply.
    qputenv("SPEECHD_ADDRESS", "unix_socket:/tmp/evil112/sock");
    qputenv("SPEECHD_HOST", "evil112.invalid");
    qputenv("SPEECHD_PORT", "6666");
    QFile::remove(logPath + QStringLiteral(".env"));
    check(b.speak(QStringLiteral("hello"), QStringLiteral("en"),
                  QStringLiteral("source")),
          "batch112 speak starts with planted SPEECHD env");
    check(waitFor(app, [&] { return !b.speaking(); }),
          "batch112 speak finishes");
    {
        QFile envFile(logPath + QStringLiteral(".env"));
        const QString envLog = envFile.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(envFile.readAll()) : QString();
        check(envLog.contains(QStringLiteral(
                  "SPEECHD_ADDRESS=[] SPEECHD_HOST=[] "
                  "SPEECHD_PORT=[]"))
              && !envLog.contains(QStringLiteral("evil112")),
              "batch112 planted SPEECHD never reaches spd-say");
    }
    qunsetenv("SPEECHD_ADDRESS");
    qunsetenv("SPEECHD_HOST");
    qunsetenv("SPEECHD_PORT");

    // Stop: long utterance, killed, tool told to stop too.
    qputenv("GLASS_SPEECH_SLEEP", "1");
    check(b.speak(QStringLiteral("hello friend"), QStringLiteral("en"),
                  QStringLiteral("source"))
              && waitFor(app, [&] { return b.speaking(); }),
          "long utterance speaking");
    check(b.speakingSide() == QStringLiteral("source"),
          "speaking side is the source pane");
    b.stopSpeaking();
    check(waitFor(app, [&] { return !b.speaking(); })
              && b.speakingSide().isEmpty() && b.error().isEmpty(),
          "stop ends speech without an error");
    check(waitFor(app, [&] {
              return readLog().contains(QStringLiteral("STOP"));
          }),
          "spd-say told to stop (-S)");

    // Replace: speaking the other pane supersedes, no stop sent.
    QFile::remove(logPath);
    check(b.speak(QStringLiteral("hello"), QStringLiteral("en"),
                  QStringLiteral("source"))
              && waitFor(app, [&] { return b.speaking(); }),
          "replace: first utterance speaking");
    check(b.speak(QStringLiteral("नमस्ते"), QStringLiteral("hi"),
                  QStringLiteral("target"))
              && b.speakingSide() == QStringLiteral("target"),
          "replace: second utterance takes over");
    b.stopSpeaking();
    check(waitFor(app, [&] { return !b.speaking(); }),
          "replace: stop after replace works");

    // Stop-command failure (backend batch68): killing our
    // spd-say -w client does not cancel a message already queued
    // in speech-dispatcher; only spd-say -S does. A detached,
    // unchecked stop command failed silently (nonzero exit,
    // unstartable, vanished tool, hang) while the UI claimed
    // speech had stopped. Every failure must surface honestly.
    qputenv("GLASS_SPEECH_STOP_EXIT", "5");
    check(b.speak(QStringLiteral("hello friend"),
                  QStringLiteral("en"), QStringLiteral("source"))
              && waitFor(app, [&] { return b.speaking(); }),
          "stop-fail: utterance speaking");
    b.stopSpeaking();
    check(!b.speaking() && b.speakingSide().isEmpty()
              && b.error().contains(QStringLiteral("may continue"))
              && b.error().contains(QStringLiteral("code 5")),
          "stop-fail: nonzero stop exit is honest, may continue");
    qputenv("GLASS_SPEECH_STOP_EXIT", "0");

    // Tool replaced by an unstartable one mid-utterance.
    check(b.speak(QStringLiteral("hello friend"),
                  QStringLiteral("en"), QStringLiteral("source"))
              && waitFor(app, [&] { return b.speaking(); }),
          "stop-unstartable: utterance speaking");
    {
        QFile bad(fakeDir.path() + QStringLiteral("/spd-say"));
        check(bad.open(QIODevice::WriteOnly | QIODevice::Truncate),
              "stop-unstartable: broken spd-say written");
        bad.write("#!/nonexistent/glass-speech-interp\nexit 0\n");
        bad.close();
        bad.setPermissions(QFileDevice::ReadOwner
                           | QFileDevice::WriteOwner
                           | QFileDevice::ExeOwner);
    }
    b.stopSpeaking();
    check(!b.speaking()
              && b.error().contains(QStringLiteral("may continue")),
          "stop-unstartable: failed stop launch is honest");

    // Tool vanished mid-utterance: nothing trusted to tell.
    {
        QFile good(fakeDir.path() + QStringLiteral("/spd-say"));
        check(good.open(QIODevice::WriteOnly | QIODevice::Truncate),
              "stop-vanished: working spd-say restored");
        good.write("#!/bin/sh\n"
                   "if [ \"$1\" = \"-S\" ]; then echo STOP >> "
                   "\"$GLASS_SPEECH_LOG\"; "
                   "if [ -n \"$GLASS_SPEECH_STOP_SLEEP\" ]; then "
                   "exec /bin/sleep 5; fi; exit 0; fi\n"
                   "printf '%s\\n' \"$@\" > \"$GLASS_SPEECH_LOG\"\n"
                   "if [ -n \"$GLASS_SPEECH_SLEEP\" ]; then "
                   "exec /bin/sleep 30; fi\n"
                   "exit \"${GLASS_SPEECH_EXIT:-0}\"\n");
        good.close();
        good.setPermissions(QFileDevice::ReadOwner
                            | QFileDevice::WriteOwner
                            | QFileDevice::ExeOwner);
    }
    check(b.speak(QStringLiteral("hello friend"),
                  QStringLiteral("en"), QStringLiteral("source"))
              && waitFor(app, [&] { return b.speaking(); }),
          "stop-vanished: utterance speaking");
    QFile::remove(fakeDir.path() + QStringLiteral("/spd-say"));
    b.stopSpeaking();
    // A real trusted spd-say (if installed) legitimately takes
    // over the stop and succeeds; only assert honesty where no
    // trusted tool remains to tell.
    const bool realStopTool =
        QFile::exists(QStringLiteral("/usr/bin/spd-say"))
        || QFile::exists(QStringLiteral("/usr/local/bin/spd-say"))
        || QFile::exists(QStringLiteral("/bin/spd-say"));
    check(!b.speaking()
              && (realStopTool
                  || b.error().contains(
                         QStringLiteral("may continue"))),
          "stop-vanished: no trusted stop tool is honest");

    // Hung stop command: bounded wait, then honest error.
    {
        QFile good(fakeDir.path() + QStringLiteral("/spd-say"));
        check(good.open(QIODevice::WriteOnly | QIODevice::Truncate),
              "stop-hang: working spd-say restored");
        good.write("#!/bin/sh\n"
                   "if [ \"$1\" = \"-S\" ]; then echo STOP >> "
                   "\"$GLASS_SPEECH_LOG\"; "
                   "if [ -n \"$GLASS_SPEECH_STOP_SLEEP\" ]; then "
                   "exec /bin/sleep 5; fi; exit 0; fi\n"
                   "printf '%s\\n' \"$@\" > \"$GLASS_SPEECH_LOG\"\n"
                   "if [ -n \"$GLASS_SPEECH_SLEEP\" ]; then "
                   "exec /bin/sleep 30; fi\n"
                   "exit \"${GLASS_SPEECH_EXIT:-0}\"\n");
        good.close();
        good.setPermissions(QFileDevice::ReadOwner
                            | QFileDevice::WriteOwner
                            | QFileDevice::ExeOwner);
    }
    qputenv("GLASS_SPEECH_STOP_SLEEP", "1");
    check(b.speak(QStringLiteral("hello friend"),
                  QStringLiteral("en"), QStringLiteral("source"))
              && waitFor(app, [&] { return b.speaking(); }),
          "stop-hang: utterance speaking");
    {
        QElapsedTimer stopTimer;
        stopTimer.start();
        b.stopSpeaking();
        check(stopTimer.elapsed() < 4000,
              "stop-hang: stop wait is bounded");
    }
    check(!b.speaking()
              && b.error().contains(QStringLiteral("may continue")),
          "stop-hang: timed-out stop is honest, may continue");
    qputenv("GLASS_SPEECH_STOP_SLEEP", "");

    // Tool failure surfaces, speaking does not stick.
    qputenv("GLASS_SPEECH_SLEEP", "");
    qputenv("GLASS_SPEECH_EXIT", "3");
    check(b.speak(QStringLiteral("hello"), QStringLiteral("en"),
                  QStringLiteral("source")),
          "failing tool still starts");
    check(waitFor(app, [&] { return !b.speaking(); })
              && b.error().contains(QStringLiteral("code 3")),
          "nonzero exit reported with its code");

    // Speech fallback (backend batch64): a trusted spd-say that
    // exists but cannot exec (bad interpreter -> FailedToStart)
    // must fall through to espeak-ng instead of silencing Listen
    // while a working espeak is installed (batch63 fixed the
    // detached speakers; this owned process was the remainder).
    // All tools failing stays honest, and a working spd-say
    // recovers with no stuck state.
    auto writeSpeechFake = [&fakeDir](const char* name,
                                      const QByteArray& body) {
        QFile f(fakeDir.path() + QLatin1Char('/')
                + QString::fromLatin1(name));
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return false;
        f.write(body);
        f.close();
        return f.setPermissions(QFileDevice::ReadOwner
                                | QFileDevice::WriteOwner
                                | QFileDevice::ExeOwner);
    };
    const QByteArray badInterp =
        "#!/nonexistent/glass-speech-interp\nexit 0\n";
    check(writeSpeechFake("spd-say", badInterp),
          "fallback: broken spd-say written");
    check(writeSpeechFake(
              "espeak-ng",
              "#!/bin/sh\n"
              "printf 'espeak-ng %s\\n' \"$*\" > \"$GLASS_SPEECH_LOG\"\n"
              "if [ -n \"$GLASS_SPEECH_SLEEP\" ]; then "
              "exec /bin/sleep 30; fi\n"
              "exit 0\n"),
          "fallback: working espeak-ng written");
    QFile::remove(logPath);
    qputenv("GLASS_SPEECH_EXIT", "0");
    qputenv("GLASS_SPEECH_SLEEP", "1");
    check(b.speak(QStringLiteral("hello friend"),
                  QStringLiteral("en"), QStringLiteral("target")),
          "fallback: speak starts");
    check(waitFor(app, [&] {
              return readLog().contains(
                  QStringLiteral("espeak-ng"));
          }),
          "fallback: FailedToStart falls through to espeak-ng");
    check(b.speaking()
              && b.speakingSide() == QStringLiteral("target")
              && b.error().isEmpty()
              && readLog().contains(QStringLiteral("hello friend")),
          "fallback: espeak-ng speaking for the target pane");
    b.stopSpeaking();
    check(waitFor(app, [&] { return !b.speaking(); })
              && b.speakingSide().isEmpty() && b.error().isEmpty(),
          "fallback: stop ends fallback speech without an error");

    // Every tool broken: honest error, nothing sticks.
    qputenv("GLASS_SPEECH_SLEEP", "");
    check(writeSpeechFake("espeak-ng", badInterp),
          "fallback: broken espeak-ng written");
    check(b.speak(QStringLiteral("hello"), QStringLiteral("en"),
                  QStringLiteral("source")),
          "fallback: all-broken speak still attempts");
    check(waitFor(app, [&] {
              return !b.speaking()
                  && b.error().contains(
                         QStringLiteral("could not be started"));
          })
              && b.speakingSide().isEmpty(),
          "fallback: all tools failing is honest, no stuck state");

    // Recovery: working spd-say wins again, espeak fake removed.
    check(writeSpeechFake(
              "spd-say",
              "#!/bin/sh\n"
              "if [ \"$1\" = \"-S\" ]; then echo STOP >> "
              "\"$GLASS_SPEECH_LOG\"; exit 0; fi\n"
              "printf '%s\\n' \"$@\" > \"$GLASS_SPEECH_LOG\"\n"
              "exit 0\n"),
          "fallback: working spd-say restored");
    QFile::remove(fakeDir.path() + QStringLiteral("/espeak-ng"));
    QFile::remove(logPath);
    check(b.speak(QStringLiteral("hello again"),
                  QStringLiteral("en"), QStringLiteral("source"))
              && waitFor(app, [&] { return !b.speaking(); })
              && b.error().isEmpty()
              && readLog().contains(QStringLiteral("hello again")),
          "fallback: speech recovers via spd-say");

    qunsetenv("GLASS_TRANSLATE_TEST_HARNESS");

    // --- Image OCR pure core ------------------------------------
    check(GlassOcr::languageCode(QStringLiteral("en"))
              == QStringLiteral("eng")
              && GlassOcr::languageCode(QStringLiteral("HI"))
                     == QStringLiteral("hin")
              && GlassOcr::languageCode(QStringLiteral("mr"))
                     == QStringLiteral("mar")
              && GlassOcr::languageCode(QStringLiteral("fr")).isEmpty(),
          "ocr language data codes eng/hin/mar only");
    check(GlassOcr::isSupportedImage(QStringLiteral("sign.PNG"))
              && GlassOcr::isSupportedImage(QStringLiteral("a.jpeg"))
              && !GlassOcr::isSupportedImage(QStringLiteral("notes.txt"))
              && !GlassOcr::isSupportedImage(QStringLiteral("noext")),
          "ocr image extensions, case-insensitive");
    {
        const auto cmd = GlassOcr::commandFor(
            QStringLiteral("/usr/bin/tesseract"),
            QStringLiteral("/tmp/sign.png"), QStringLiteral("hi"));
        check(cmd.isValid()
                  && cmd.arguments
                         == QStringList({QStringLiteral("/tmp/sign.png"),
                                         QStringLiteral("stdout"),
                                         QStringLiteral("-l"),
                                         QStringLiteral("hin"),
                                         QStringLiteral("--psm"),
                                         QStringLiteral("6")}),
              "tesseract reads to stdout with the language data");
        const auto dash = GlassOcr::commandFor(
            QStringLiteral("tesseract"), QStringLiteral("-sign.png"),
            QStringLiteral("en"));
        check(dash.isValid()
                  && dash.arguments.first()
                         == QStringLiteral("./-sign.png"),
              "dash-leading image path guarded");
        check(!GlassOcr::commandFor(QStringLiteral("ocrmypdf"),
                                    QStringLiteral("a.png"),
                                    QStringLiteral("en"))
                   .isValid()
              && !GlassOcr::commandFor(QStringLiteral("tesseract"),
                                       QStringLiteral("a.txt"),
                                       QStringLiteral("en"))
                      .isValid()
              && !GlassOcr::commandFor(QStringLiteral("tesseract"),
                                       QStringLiteral("  "),
                                       QStringLiteral("en"))
                      .isValid(),
              "unknown tool, non-image, empty path yield no command");
    }
    check(GlassOcr::cleanText(QStringLiteral(
              "  hello   friend \r\n\r\n\r\n  नमस्ते  \n\f"))
              == QStringLiteral("hello friend\n\nनमस्ते"),
          "ocr text cleaned: spaces folded, blanks collapsed, "
          "form feed gone");
    check(GlassOcr::cleanText(QStringLiteral(" \n\f ")).isEmpty(),
          "blank ocr output cleans to nothing");
    check(GlassOcr::missingLanguage(QStringLiteral(
              "Error opening data file\n"
              "Failed loading language 'hin'\n"))
              == QStringLiteral("hin")
              && GlassOcr::missingLanguage(
                     QStringLiteral("some other failure"))
                     .isEmpty(),
          "missing language data named from stderr");

    // --- Image OCR backend, fake tesseract ----------------------
    const QString ocrLogPath =
        fakeDir.path() + QStringLiteral("/ocr.log");
    qputenv("GLASS_OCR_LOG", ocrLogPath.toUtf8());
    {
        QFile script(fakeDir.path() + QStringLiteral("/tesseract"));
        check(script.open(QIODevice::WriteOnly), "fake tesseract written");
        script.write("#!/bin/sh\n"
                     "printf '%s\\n' \"$@\" > \"$GLASS_OCR_LOG\"\n"
                     "if [ -n \"$GLASS_OCR_SLEEP\" ]; then "
                     "exec /bin/sleep 30; fi\n"
                     "if [ -n \"$GLASS_OCR_STDERR\" ]; then "
                     "printf '%s\\n' \"$GLASS_OCR_STDERR\" >&2; fi\n"
                     "printf '%s' \"$GLASS_OCR_TEXT\"\n"
                     "exit \"${GLASS_OCR_EXIT:-0}\"\n");
        script.close();
        script.setPermissions(QFileDevice::ReadOwner
                              | QFileDevice::WriteOwner
                              | QFileDevice::ExeOwner);
    }
    const QString imagePath =
        fakeDir.path() + QStringLiteral("/sign.png");
    {
        QFile img(imagePath);
        check(img.open(QIODevice::WriteOnly), "fake image written");
        img.write("not really a png; the fake tool never reads it");
    }
    QString ocrText, ocrLang;
    int ocrSignals = 0;
    QObject::connect(&b, &TranslateBackend::ocrFinished,
                     [&ocrText, &ocrLang, &ocrSignals](
                         const QString& text, const QString& lang) {
                         ocrText = text;
                         ocrLang = lang;
                         ++ocrSignals;
                     });
    auto readOcrLog = [&ocrLogPath] {
        QFile f(ocrLogPath);
        return f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll())
            : QString();
    };

    // Bad inputs refuse before any tool runs.
    check(!b.recognizeImage(fakeDir.path()
                                + QStringLiteral("/gone.png"),
                            QStringLiteral("en"))
              && b.error().contains(QStringLiteral("could not be found")),
          "missing image refused with the reason");
    {
        QFile txt(fakeDir.path() + QStringLiteral("/notes.txt"));
        check(txt.open(QIODevice::WriteOnly), "fake text file written");
        txt.write("hello");
    }
    check(!b.recognizeImage(QStringLiteral("file://") + fakeDir.path()
                                + QStringLiteral("/notes.txt"),
                            QStringLiteral("en"))
              && b.error().contains(
                     QStringLiteral("not an image format")),
          "non-image file refused, file:// url understood");

    // OCR tool is trusted-dirs only (security batch49): the
    // temp fake runs only under the explicit harness opt-in.
    qputenv("GLASS_TRANSLATE_TEST_HARNESS", "1");
    // No tool on PATH: honest refusal, no fake busy state.
    qputenv("PATH", fakeDir.path().toUtf8() + "/empty");
    check(!b.ocrAvailable(), "no tool, ocr unavailable");
    check(!b.recognizeImage(imagePath, QStringLiteral("en"))
              && !b.ocrBusy()
              && b.error().contains(QStringLiteral("No OCR tool")),
          "ocr without a tool refuses with the reason");

    // Fake tool: real process, args, cleaned text via signal.
    qputenv("PATH", fakeDir.path().toUtf8());
    qputenv("GLASS_OCR_SLEEP", "");
    qputenv("GLASS_OCR_STDERR", "");
    qputenv("GLASS_OCR_EXIT", "0");
    qputenv("GLASS_OCR_TEXT",
            "  नमस्ते   दोस्त \n\n\nधन्यवाद\n\f");
    check(b.ocrAvailable(), "fake tesseract found");
    check(b.recognizeImage(QStringLiteral("file://") + imagePath,
                           QStringLiteral("hi")),
          "ocr starts from a file:// url");
    check(waitFor(app, [&] { return ocrSignals == 1; })
              && ocrText == QStringLiteral("नमस्ते दोस्त\n\nधन्यवाद")
              && ocrLang == QStringLiteral("hi")
              && !b.ocrBusy() && b.error().isEmpty(),
          "ocr text cleaned and delivered with its language");
    check(readOcrLog()
              == imagePath
                     + QStringLiteral("\nstdout\n-l\nhin\n--psm\n6\n"),
          "tool got image + stdout + language data + psm");

    // Text-free image: error, and no text replaces the pane.
    qputenv("GLASS_OCR_TEXT", "  \n\f");
    check(b.recognizeImage(imagePath, QStringLiteral("en"))
              && waitFor(app, [&] {
                     return !b.ocrBusy()
                         && b.error().contains(
                                QStringLiteral("No text was found"));
                 })
              && ocrSignals == 1,
          "text-free image errors, emits no text");

    // Missing language data is named, not a bare exit code.
    qputenv("GLASS_OCR_TEXT", "");
    qputenv("GLASS_OCR_STDERR", "Failed loading language 'mar'");
    qputenv("GLASS_OCR_EXIT", "1");
    check(b.recognizeImage(imagePath, QStringLiteral("mr"))
              && waitFor(app, [&] {
                     return !b.ocrBusy()
                         && b.error().contains(
                                QStringLiteral("“mar” language data"));
                 })
              && ocrSignals == 1,
          "missing mar data reported by name");
    qputenv("GLASS_OCR_STDERR", "");

    // Cancel: long read killed, no text, no error.
    qputenv("GLASS_OCR_EXIT", "0");
    qputenv("GLASS_OCR_SLEEP", "1");
    check(b.recognizeImage(imagePath, QStringLiteral("en"))
              && waitFor(app, [&] { return b.ocrBusy(); }),
          "long ocr read busy");
    b.cancelOcr();
    check(waitFor(app, [&] { return !b.ocrBusy(); })
              && ocrSignals == 1,
          "cancel ends the read, emits no text");

    // Replace: a second image supersedes a running read.
    check(b.recognizeImage(imagePath, QStringLiteral("en"))
              && waitFor(app, [&] { return b.ocrBusy(); }),
          "replace: first read busy");
    qputenv("GLASS_OCR_SLEEP", "");
    qputenv("GLASS_OCR_TEXT", "hello friend\n");
    check(b.recognizeImage(imagePath, QStringLiteral("en"))
              && waitFor(app, [&] { return ocrSignals == 2; })
              && ocrText == QStringLiteral("hello friend")
              && ocrLang == QStringLiteral("en")
              && !b.ocrBusy(),
          "replace: second read delivers, first never does");

    // Hung tool: the watchdog ends the read honestly instead of
    // spinning forever (Photos live-text caps the same OCR).
    qputenv("GLASS_TRANSLATE_OCR_TIMEOUT_MS", "300");
    qputenv("GLASS_OCR_SLEEP", "1");
    check(b.recognizeImage(imagePath, QStringLiteral("en"))
              && waitFor(app, [&] { return b.ocrBusy(); }),
          "hung ocr read busy");
    check(waitFor(app, [&] {
              return !b.ocrBusy()
                  && b.error().contains(QStringLiteral("timed out"));
          }) && ocrSignals == 2,
          "hung ocr timed out, busy cleared, no text");
    // Cancel stops the watchdog: no late timed-out error, and
    // the next read is not killed by a leaked timer.
    check(b.recognizeImage(imagePath, QStringLiteral("en"))
              && waitFor(app, [&] { return b.ocrBusy(); }),
          "cancel-watchdog: read busy");
    b.cancelOcr();
    check(waitFor(app, [&] { return !b.ocrBusy(); }, 2000),
          "cancel-watchdog: cancel ends the read");
    QThread::msleep(600);
    app.processEvents();
    check(b.error().isEmpty() && ocrSignals == 2,
          "cancel-watchdog: no late timed-out error");
    qputenv("GLASS_TRANSLATE_OCR_TIMEOUT_MS", "");
    qputenv("GLASS_OCR_SLEEP", "");
    qputenv("GLASS_OCR_TEXT", "after timeout\n");
    check(b.recognizeImage(imagePath, QStringLiteral("en"))
              && waitFor(app, [&] { return ocrSignals == 3; })
              && ocrText == QStringLiteral("after timeout")
              && !b.ocrBusy(),
          "read after timeout/cancel still delivers");

    qunsetenv("GLASS_TRANSLATE_TEST_HARNESS");

    // --- Dictation pure core ------------------------------------
    check(GlassDictation::languageCode(QStringLiteral("hi"))
              == QStringLiteral("hi")
              && GlassDictation::languageCode(QStringLiteral("MR"))
                     == QStringLiteral("mr")
              && GlassDictation::languageCode(QStringLiteral("fr"))
                     .isEmpty(),
          "dictation language codes en/hi/mr only");
    check(GlassDictation::isEnglishOnlyModel(
              QStringLiteral("/m/ggml-base.en.bin"))
              && GlassDictation::isEnglishOnlyModel(
                     QStringLiteral("ggml-tiny.en-q5_1.bin"))
              && !GlassDictation::isEnglishOnlyModel(
                     QStringLiteral("/m/ggml-base.bin"))
              && !GlassDictation::isEnglishOnlyModel(
                     QStringLiteral("ggml-large-v3.bin")),
          "english-only ggml models recognised");
    check(GlassDictation::modelSupports(
              QStringLiteral("ggml-base.en.bin"),
              QStringLiteral("en"))
              && !GlassDictation::modelSupports(
                     QStringLiteral("ggml-base.en.bin"),
                     QStringLiteral("hi"))
              && GlassDictation::modelSupports(
                     QStringLiteral("ggml-base.bin"),
                     QStringLiteral("mr")),
          "english-only model cannot serve hindi/marathi");
    check(GlassDictation::modelCandidates(
              {QStringLiteral("ggml-base.en.bin"),
               QStringLiteral("notes.txt"),
               QStringLiteral("ggml-small.bin"),
               QStringLiteral("ggml-base.bin")})
              == QStringList({QStringLiteral("ggml-base.bin"),
                              QStringLiteral("ggml-small.bin"),
                              QStringLiteral("ggml-base.en.bin")}),
          "multilingual models preferred, non-models dropped");
    {
        const auto rec = GlassDictation::recordCommandFor(
            QStringLiteral("/usr/bin/pw-record"),
            QStringLiteral("/tmp/a.wav"));
        check(rec.isValid()
                  && rec.arguments
                         == QStringList({QStringLiteral("--rate"),
                                         QStringLiteral("16000"),
                                         QStringLiteral("--channels"),
                                         QStringLiteral("1"),
                                         QStringLiteral("/tmp/a.wav")}),
              "pw-record captures 16 kHz mono");
        const auto trn = GlassDictation::transcribeCommandFor(
            QStringLiteral("/usr/bin/whisper-cli"),
            QStringLiteral("/m/ggml-small.bin"),
            QStringLiteral("/tmp/a.wav"), QStringLiteral("hi"));
        check(trn.isValid()
                  && trn.arguments
                         == QStringList(
                                {QStringLiteral("-m"),
                                 QStringLiteral("/m/ggml-small.bin"),
                                 QStringLiteral("-f"),
                                 QStringLiteral("/tmp/a.wav"),
                                 QStringLiteral("-l"),
                                 QStringLiteral("hi"),
                                 QStringLiteral("-nt"),
                                 QStringLiteral("-np")}),
              "whisper-cli transcribes with model + language");
        check(!GlassDictation::recordCommandFor(
                   QStringLiteral("parecord"),
                   QStringLiteral("/tmp/a.wav")).isValid()
              && !GlassDictation::transcribeCommandFor(
                      QStringLiteral("whisper"),
                      QStringLiteral("/m/ggml-small.bin"),
                      QStringLiteral("/tmp/a.wav"),
                      QStringLiteral("en")).isValid()
              && !GlassDictation::transcribeCommandFor(
                      QStringLiteral("whisper-cli"),
                      QStringLiteral("/m/ggml-base.en.bin"),
                      QStringLiteral("/tmp/a.wav"),
                      QStringLiteral("mr")).isValid()
              && !GlassDictation::recordCommandFor(
                      QStringLiteral("pw-record"),
                      QStringLiteral("  ")).isValid(),
              "wrong tools, english-only for marathi, empty path "
              "yield no command");
    }
    check(GlassDictation::cleanTranscript(QStringLiteral(
              " [BLANK_AUDIO]  hello   friend \n"))
              == QStringLiteral("hello friend")
              && GlassDictation::cleanTranscript(
                     QStringLiteral("[MUSIC] (silence)"))
                     .isEmpty()
              && GlassDictation::cleanTranscript(
                     QStringLiteral("(hello friend)"))
                     == QStringLiteral("(hello friend)"),
          "non-speech annotations gone, bracketed speech kept, "
          "silence cleans to nothing");

    // --- Dictation backend, fake pw-record + whisper-cli --------
    // Dictation tools are trusted-dirs only (security batch51):
    // the temp fakes run only under the explicit harness opt-in.
    qputenv("GLASS_TRANSLATE_TEST_HARNESS", "1");
    const QString recLogPath =
        fakeDir.path() + QStringLiteral("/record.log");
    const QString whisperLogPath =
        fakeDir.path() + QStringLiteral("/whisper.log");
    qputenv("GLASS_DICT_REC_LOG", recLogPath.toUtf8());
    qputenv("GLASS_DICT_WHISPER_LOG", whisperLogPath.toUtf8());
    qunsetenv("GLASS_DICTATION_MODEL");
    {
        QFile script(fakeDir.path() + QStringLiteral("/pw-record"));
        check(script.open(QIODevice::WriteOnly),
              "fake pw-record written");
        script.write("#!/bin/sh\n"
                     "printf '%s\\n' \"$@\" > \"$GLASS_DICT_REC_LOG\"\n"
                     "if [ -n \"$GLASS_DICT_REC_EXIT\" ]; then "
                     "exit \"$GLASS_DICT_REC_EXIT\"; fi\n"
                     "for last; do :; done\n"
                     "printf 'RIFFfake-wav-header-and-audio-"
                     "samples-padding-padding' > \"$last\"\n"
                     "trap 'exit 0' TERM\n"
                     "while :; do /bin/sleep 0.2; done\n");
        script.close();
        script.setPermissions(QFileDevice::ReadOwner
                              | QFileDevice::WriteOwner
                              | QFileDevice::ExeOwner);
    }
    {
        QFile script(fakeDir.path()
                     + QStringLiteral("/whisper-cli"));
        check(script.open(QIODevice::WriteOnly),
              "fake whisper-cli written");
        script.write("#!/bin/sh\n"
                     "printf '%s\\n' \"$@\" > "
                     "\"$GLASS_DICT_WHISPER_LOG\"\n"
                     "if [ -n \"$GLASS_DICT_WHISPER_SLEEP\" ]; then "
                     "exec /bin/sleep 30; fi\n"
                     "printf '%s' \"$GLASS_DICT_TEXT\"\n"
                     "exit \"${GLASS_DICT_EXIT:-0}\"\n");
        script.close();
        script.setPermissions(QFileDevice::ReadOwner
                              | QFileDevice::WriteOwner
                              | QFileDevice::ExeOwner);
    }
    QString dictText, dictLang;
    int dictSignals = 0;
    QObject::connect(&b, &TranslateBackend::dictationFinished,
                     [&dictText, &dictLang, &dictSignals](
                         const QString& text, const QString& lang) {
                         dictText = text;
                         dictLang = lang;
                         ++dictSignals;
                     });
    auto readFile = [](const QString& path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll())
            : QString();
    };
    const QString modelDir = QDir::homePath()
        + QStringLiteral("/.local/share/whisper");
    // Start dictation and wait until the fake recorder has
    // actually written audio, so stopDictation() cannot race
    // its startup (a real instant stop honestly hears nothing).
    auto startAndWait = [&](const char* lang) {
        QFile::remove(recLogPath);
        if (!b.startDictation(QString::fromLatin1(lang)))
            return false;
        return waitFor(app, [&] {
            const QStringList lines = readFile(recLogPath)
                .trimmed().split(QLatin1Char('\n'));
            return lines.size() >= 5
                && QFileInfo(lines.last()).size() > 44;
        });
    };

    // Empty PATH hides fixtures, but trusted system tools remain
    // available on a full desktop. Only missing tools should be named.
    const QStringList trustedDirs = {"/usr/local/sbin", "/usr/local/bin",
                                     "/usr/sbin", "/usr/bin", "/sbin", "/bin"};
    const auto absent = [&](const QString& name) {
        return QStandardPaths::findExecutable(name, trustedDirs).isEmpty();
    };
    qputenv("PATH", fakeDir.path().toUtf8() + "/empty");
    check(!b.dictationAvailable()
              && b.dictationState() == QStringLiteral("idle"),
          "no tools or model, dictation unavailable and idle");
    check(!b.startDictation(QStringLiteral("en"))
              && b.dictationState() == QStringLiteral("idle")
              && b.error().contains(QStringLiteral("pw-record")) == absent("pw-record")
              && b.error().contains(QStringLiteral("whisper-cli")) == absent("whisper-cli")
              && b.error().contains(QStringLiteral("ggml")),
          "dictation without tools names every missing piece");

    // Tools but no model: only the model is named.
    qputenv("PATH", fakeDir.path().toUtf8());
    qputenv("GLASS_DICT_REC_EXIT", "");
    qputenv("GLASS_DICT_WHISPER_SLEEP", "");
    qputenv("GLASS_DICT_EXIT", "0");
    check(!b.dictationAvailable()
              && !b.startDictation(QStringLiteral("en"))
              && b.error().contains(
                     QStringLiteral("ggml speech model")),
          "tools without a model refuse naming the model");

    // Env model override is harness-only (security batch566):
    // a leaked GLASS_DICTATION_MODEL must not shadow the real
    // model dirs or feed whisper-cli an arbitrary file, and a
    // non-regular target (device/FIFO) is never a model.
    {
        QFile planted(fakeDir.path()
                      + QStringLiteral("/planted-ggml.bin"));
        check(planted.open(QIODevice::WriteOnly),
              "planted env model written");
        planted.write("fake");
        planted.close();
        qputenv("GLASS_DICTATION_MODEL",
                planted.fileName().toUtf8());
        qunsetenv("GLASS_TRANSLATE_TEST_HARNESS");
        check(!b.startDictation(QStringLiteral("en"))
                  && b.error().contains(
                         QStringLiteral("ggml speech model")),
              "leaked env model ignored without harness");
        qputenv("GLASS_TRANSLATE_TEST_HARNESS", "1");
        check(b.dictationAvailable(),
              "env model honoured under harness opt-in");
        qputenv("GLASS_DICTATION_MODEL", "/dev/null");
        check(!b.dictationAvailable()
                  && !b.startDictation(QStringLiteral("en"))
                  && b.error().contains(
                         QStringLiteral("ggml speech model")),
              "non-regular env model refused naming the model");
        qunsetenv("GLASS_DICTATION_MODEL");
    }

    // English-only model: Hindi refused by name, English works.
    QDir().mkpath(modelDir);
    {
        QFile model(modelDir + QStringLiteral("/ggml-base.en.bin"));
        check(model.open(QIODevice::WriteOnly),
              "fake english-only model written");
        model.write("fake");
    }
    check(b.dictationAvailable(), "tools + model, dictation available");
    check(!b.startDictation(QStringLiteral("hi"))
              && b.dictationState() == QStringLiteral("idle")
              && b.error().contains(QStringLiteral("English-only"))
              && b.error().contains(QStringLiteral("Hindi")),
          "english-only model refuses hindi by name");
    qputenv("GLASS_DICT_TEXT", " [BLANK_AUDIO] hello   friend \n");
    check(b.startDictation(QStringLiteral("en"))
              && b.dictationState() == QStringLiteral("recording"),
          "dictation recording starts");
    check(!b.startDictation(QStringLiteral("en")),
          "second start while recording refused");
    check(waitFor(app, [&] {
              return readFile(recLogPath)
                  .contains(QStringLiteral("--rate\n16000\n"));
          }),
          "recorder got 16 kHz mono capture args");
    const QString wavPath = readFile(recLogPath)
                                .trimmed().split(QLatin1Char('\n'))
                                .last();
    // Security batch661: the recording holds the user's speech
    // in the shared temp dir. It must be a fresh private file
    // (unpredictable name, owner-only, never a planted symlink
    // or the pid-predictable name another local account can
    // pre-create world-readable / link at a victim file --
    // sticky /tmp means the old QFile::remove could not even
    // clear another account's plant).
    {
        const QFileInfo wavInfo(wavPath);
        check(!wavInfo.isSymLink()
                  && wavInfo.fileName()
                         != QStringLiteral(
                                "glass-translate-dictation-%1.wav")
                                .arg(QCoreApplication::
                                         applicationPid())
                  && !(wavInfo.permissions()
                       & (QFileDevice::ReadGroup
                          | QFileDevice::WriteGroup
                          | QFileDevice::ExeGroup
                          | QFileDevice::ReadOther
                          | QFileDevice::WriteOther
                          | QFileDevice::ExeOther)),
              "batch661 dictation wav is a private "
              "unpredictable temp file");
    }
    b.stopDictation();
    check(waitFor(app, [&] { return dictSignals == 1; })
              && dictText == QStringLiteral("hello friend")
              && dictLang == QStringLiteral("en")
              && b.dictationState() == QStringLiteral("idle")
              && b.error().isEmpty(),
          "transcript cleaned and delivered with its language");
    check(readFile(whisperLogPath)
              == QStringLiteral("-m\n") + modelDir
                     + QStringLiteral("/ggml-base.en.bin\n-f\n")
                     + wavPath
                     + QStringLiteral("\n-l\nen\n-nt\n-np\n"),
          "recogniser got model + wav + language + plain output");
    check(!QFile::exists(wavPath), "temp wav deleted after dictation");

    // A multilingual model alongside is preferred for Hindi.
    {
        QFile model(modelDir + QStringLiteral("/ggml-small.bin"));
        check(model.open(QIODevice::WriteOnly),
              "fake multilingual model written");
        model.write("fake");
    }
    qputenv("GLASS_DICT_TEXT", "नमस्ते दोस्त\n");
    check(startAndWait("hi"),
          "hindi dictation starts with multilingual model");
    b.stopDictation();
    check(waitFor(app, [&] { return dictSignals == 2; })
              && dictText == QStringLiteral("नमस्ते दोस्त")
              && dictLang == QStringLiteral("hi")
              && readFile(whisperLogPath).contains(
                     QStringLiteral("ggml-small.bin\n"))
              && readFile(whisperLogPath).contains(
                     QStringLiteral("-l\nhi\n")),
          "hindi transcribed with the multilingual model");

    // Silence: error, and no text replaces the pane.
    qputenv("GLASS_DICT_TEXT", "[BLANK_AUDIO]\n");
    check(startAndWait("en"), "silent dictation starts");
    b.stopDictation();
    check(waitFor(app, [&] {
              return b.dictationState() == QStringLiteral("idle")
                  && b.error().contains(
                         QStringLiteral("Nothing was heard"));
          }) && dictSignals == 2,
          "silence errors, emits no text");

    // Recogniser failure surfaces with its code.
    qputenv("GLASS_DICT_TEXT", "hello\n");
    qputenv("GLASS_DICT_EXIT", "2");
    check(startAndWait("en"),
          "failing recogniser dictation starts");
    b.stopDictation();
    check(waitFor(app, [&] {
              return b.dictationState() == QStringLiteral("idle")
                  && b.error().contains(QStringLiteral("code 2"));
          }) && dictSignals == 2,
          "whisper failure reported with its code");
    qputenv("GLASS_DICT_EXIT", "0");

    // Cancel while recording: discarded, no text, no error.
    check(b.startDictation(QStringLiteral("en"))
              && b.dictationState() == QStringLiteral("recording"),
          "cancel: recording starts");
    b.cancelDictation();
    check(waitFor(app, [&] {
              return b.dictationState() == QStringLiteral("idle");
          }) && dictSignals == 2 && b.error().isEmpty(),
          "cancel discards the recording silently");

    // Cancel while transcribing: abandoned, no text.
    qputenv("GLASS_DICT_WHISPER_SLEEP", "1");
    check(startAndWait("en"),
          "cancel-transcribe: recording starts");
    b.stopDictation();
    check(waitFor(app, [&] {
              return b.dictationState()
                  == QStringLiteral("transcribing");
          }),
          "cancel-transcribe: transcribing state is real");
    b.cancelDictation();
    check(waitFor(app, [&] {
              return b.dictationState() == QStringLiteral("idle");
          }) && dictSignals == 2,
          "cancel abandons transcription, emits no text");
    qputenv("GLASS_DICT_WHISPER_SLEEP", "");

    // Hung recogniser: the watchdog ends transcription honestly
    // instead of wedging in "transcribing" forever (recording
    // is capped at 60 s; OCR got the same watchdog batch46).
    qputenv("GLASS_TRANSLATE_TRANSCRIBE_TIMEOUT_MS", "300");
    qputenv("GLASS_DICT_WHISPER_SLEEP", "1");
    check(startAndWait("en"), "hung recogniser dictation starts");
    b.stopDictation();
    check(waitFor(app, [&] {
              return b.dictationState()
                  == QStringLiteral("transcribing");
          }),
          "hung recogniser: transcribing state is real");
    check(waitFor(app, [&] {
              return b.dictationState() == QStringLiteral("idle")
                  && b.error().contains(
                         QStringLiteral("timed out"));
          }) && dictSignals == 2 && !QFile::exists(wavPath),
          "hung recogniser timed out, idle, no text, wav deleted");
    b.cancelDictation(); // unwedge a red run; no-op when green
    // Cancel stops the watchdog: no late timed-out error, and
    // the next dictation is not killed by a leaked timer.
    check(startAndWait("en"),
          "cancel-watchdog: dictation starts");
    b.stopDictation();
    check(waitFor(app, [&] {
              return b.dictationState()
                  == QStringLiteral("transcribing");
          }),
          "cancel-watchdog: transcribing state is real");
    b.cancelDictation();
    check(waitFor(app, [&] {
              return b.dictationState() == QStringLiteral("idle");
          }, 2000),
          "cancel-watchdog: cancel ends transcription");
    QThread::msleep(600);
    app.processEvents();
    check(b.error().isEmpty() && dictSignals == 2,
          "cancel-watchdog: no late timed-out error");
    qputenv("GLASS_TRANSLATE_TRANSCRIBE_TIMEOUT_MS", "");
    qputenv("GLASS_DICT_WHISPER_SLEEP", "");
    qputenv("GLASS_DICT_TEXT", "after timeout\n");
    check(startAndWait("en"),
          "dictation after timeout/cancel starts");
    b.stopDictation();
    check(waitFor(app, [&] { return dictSignals == 3; })
              && dictText == QStringLiteral("after timeout")
              && b.dictationState() == QStringLiteral("idle"),
          "dictation after timeout/cancel still delivers");

    // Recorder dying on its own (no microphone) is a failure,
    // not an empty transcript.
    qputenv("GLASS_DICT_REC_EXIT", "1");
    check(b.startDictation(QStringLiteral("en")),
          "dead recorder dictation starts");
    check(waitFor(app, [&] {
              return b.dictationState() == QStringLiteral("idle")
                  && b.error().contains(
                         QStringLiteral("could not record"));
          }) && dictSignals == 3,
          "recorder failure reported, emits no text");
    qputenv("GLASS_DICT_REC_EXIT", "");

    qunsetenv("GLASS_TRANSLATE_TEST_HARNESS");

    // Dictionary browser search: findable by any stored field,
    // ranked exact > prefix > word-prefix > substring, capped,
    // and never inventing an entry.
    auto search = [&b](const char* q) {
        return b.searchDictionary(QString::fromUtf8(q)).toList();
    };
    check(search("").isEmpty() && search("   ").isEmpty(),
          "dictionary search: empty query dumps nothing");
    check(search("xyzqq").isEmpty(),
          "dictionary search: no match invents nothing");
    auto hits = search("FRIEND");
    check(!hits.isEmpty()
              && hits.first().toMap().value("en").toString()
                     == QStringLiteral("friend")
              && hits.first().toMap().value("matched").toString()
                     == QStringLiteral("en"),
          "dictionary search: exact English first, case-insensitive");
    hits = search("dost");
    check(!hits.isEmpty()
              && hits.first().toMap().value("en").toString()
                     == QStringLiteral("friend")
              && hits.first().toMap().value("matched").toString()
                     == QStringLiteral("roman"),
          "dictionary search: romanised Hindi finds friend");
    hits = search("mitra");
    check(!hits.isEmpty()
              && hits.first().toMap().value("en").toString()
                     == QStringLiteral("friend")
              && hits.first().toMap().value("matched").toString()
                     == QStringLiteral("mrRoman"),
          "dictionary search: romanised Marathi finds friend");
    hits = search("दोस्त");
    check(!hits.isEmpty()
              && hits.first().toMap().value("en").toString()
                     == QStringLiteral("friend")
              && hits.first().toMap().value("matched").toString()
                     == QStringLiteral("hi"),
          "dictionary search: Devanagari Hindi finds friend");
    hits = search("मित्र");
    check(!hits.isEmpty()
              && hits.first().toMap().value("en").toString()
                     == QStringLiteral("friend")
              && hits.first().toMap().value("matched").toString()
                     == QStringLiteral("mr"),
          "dictionary search: Devanagari Marathi finds friend");
    hits = search("morning");
    check(hits.size() >= 2
              && hits.first().toMap().value("en").toString()
                     == QStringLiteral("morning")
              && hits.at(1).toMap().value("en").toString()
                     == QStringLiteral("good morning"),
          "dictionary search: exact beats word-prefix in a phrase");
    hits = search("a");
    check(hits.size() == 24,
          "dictionary search: broad query capped at 24");
    hits = search("friend");
    check(hits.first().toMap().value("hi").toString()
                  == QString::fromUtf8("दोस्त")
              && hits.first().toMap().value("mr").toString()
                     == QString::fromUtf8("मित्र"),
          "dictionary search: row carries hi and mr glosses");


    // --- Depth batch: dictionary, detection, numbers, pairs ---
    r = tr(b, "january", "en", "mr");
    check(r.value("result").toString()
              == QString::fromUtf8("जानेवारी"),
          "months: january in Marathi");
    r = tr(b, "can you help me", "en", "hi");
    check(r.value("known").toInt() == 1 && r.value("total").toInt() == 1,
          "five-word phrase matches whole");
    r = tr(b, "i do not speak hindi", "en", "mr");
    check(r.value("known").toInt() == 1
              && r.value("result").toString().contains(
                     QString::fromUtf8("बोलत नाही")),
          "i do not speak hindi in Marathi");
    {
        const QVariantList cats = b.phrasebookCategories().toList();
        bool allKnown = cats.size() == 18;
        int phraseTotal = 0;
        for (const QVariant& c : cats) {
            for (const QString& phrase
                 : c.toMap().value("phrases").toStringList()) {
                ++phraseTotal;
                for (const char* to : {"hi", "mr"}) {
                    QVariantMap pr = b.translateEx(
                        phrase, QStringLiteral("en"),
                        QString::fromLatin1(to)).toMap();
                    if (pr.value("known").toInt()
                        != pr.value("total").toInt())
                        allKnown = false;
                }
            }
        }
        check(allKnown && phraseTotal >= 45,
              "every phrasebook phrase is a real entry en->hi/mr");
        check(b.phrasebook().size() == phraseTotal,
              "phrasebook() flattens the categories");
    }
    auto detect = [&b](const char* text) {
        return b.detectLanguage(QString::fromUtf8(text)).toMap();
    };
    check(detect("hello friend thank you").value("lang").toString()
              == QStringLiteral("en"),
          "detect: English");
    check(detect("आप कैसे हैं").value("lang").toString()
              == QStringLiteral("hi"),
          "detect: Devanagari Hindi");
    check(detect("तुम्ही कसे आहात").value("lang").toString()
              == QStringLiteral("mr"),
          "detect: Devanagari Marathi");
    check(detect("malaa madat karaa").value("lang").toString()
              == QStringLiteral("mr"),
          "detect: romanised Marathi");
    check(detect("mujhe madad chaahiye").value("lang").toString()
              == QStringLiteral("hi"),
          "detect: romanised Hindi");
    check(detect("namaste").value("lang").toString().isEmpty()
              && !detect("namaste").value("confident").toBool(),
          "detect: bare namaste is honestly ambiguous");
    check(detect("42").value("lang").toString().isEmpty()
              && detect("").value("script").toString()
                     == QStringLiteral("none"),
          "detect: numbers/empty guess nothing");
    auto num = [&b](qint64 v, const char* lang) {
        return b.numberWord(v, QString::fromLatin1(lang)).toMap();
    };
    check(num(5, "mr").value("word").toString()
                  == QString::fromUtf8("पाच")
              && num(5, "mr").value("roman").toString()
                     == QStringLiteral("paach"),
          "numberWord: 5 in Marathi");
    check(num(200, "mr").value("word").toString()
              == QString::fromUtf8("दोनशे"),
          "numberWord: fused Marathi hundred");
    check(num(200, "hi").value("word").toString()
              == QString::fromUtf8("दो सौ"),
          "numberWord: composed Hindi hundred");
    check(num(10000, "en").value("word").toString()
              == QStringLiteral("ten thousand"),
          "numberWord: ten thousand");
    check(num(25, "hi").value("word").toString()
                  == QString::fromUtf8("पच्चीस")
              && num(25, "mr").value("word").toString()
                     == QString::fromUtf8("पंचवीस")
              && num(99, "mr").value("known").toBool()
              && num(101, "hi").value("known").toBool()
              && num(250, "mr").value("known").toBool()
              && !num(5, "fr").value("known").toBool(),
          "numberWord: exact 21-99 table, composed beyond it");
    r = tr(b, "5 books", "en", "mr");
    check(r.value("numberWords").toList().size() == 1
              && r.value("numberWords").toList().first().toMap()
                         .value("word").toString()
                     == QString::fromUtf8("पाच")
              && r.value("roman").toString().startsWith(
                     QStringLiteral("paach")),
          "digit token carries spoken form, digit unchanged");
    for (const char* tok : {"5:30", "19/12/2026", "50%"}) {
        r = tr(b, tok, "en", "hi");
        check(r.value("known").toInt() == 1
                  && r.value("total").toInt() == 1,
              "time/date/percent token passes through known");
    }
    r = tr(b, "₹500", "en", "mr");
    check(r.value("known").toInt() == 1, "money token passes through");
    r = tr(b, "नमस्ते।", "hi", "en");
    check(r.value("known").toInt() == 1
              && r.value("result").toString().startsWith(
                     QStringLiteral("Hello")),
          "Devanagari danda is edge punctuation");
    r = tr(b, "“hello”", "en", "hi");
    check(r.value("known").toInt() == 1
              && r.value("result").toString().contains(
                     QString::fromUtf8("नमस्ते")),
          "curly quotes are edge punctuation");
    r = tr(b, "good-morning", "en", "mr");
    check(r.value("known").toInt() == 1
              && r.value("result").toString().contains(
                     QStringLiteral("-")),
          "hyphenated compound glosses each part");
    r = tr(b, "xyzzy-morning", "en", "mr");
    check(r.value("known").toInt() == 0,
          "hyphenated compound with unknown part stays unknown");
    r = tr(b, "friend's book", "en", "hi");
    check(r.value("derived").toInt() == 1
              && r.value("known").toInt() == 2,
          "possessive matches via root word");
    r = tr(b, "there's water", "en", "hi");
    check(r.value("known").toInt() == r.value("total").toInt(),
          "there's expands to dictionary words");
    r = tr(b, "i'll go", "en", "hi");
    check(r.value("known").toInt() == 3, "i'll expands to i will");
    r = tr(b, "दोस्त मैं", "hi", "en");
    check(r.value("result").toString().contains(QStringLiteral(" I")),
          "English pronoun I capitalised mid-sentence");
    r = tr(b, "नमस्ते दोस्त", "hi", "en");
    check(r.value("sourceRoman").toString()
              == QStringLiteral("namaste dost"),
          "source romanisation from stored forms");
    check(b.shareText(QStringLiteral("hello"),
                      QString::fromUtf8("नमस्ते"),
                      QStringLiteral("en"), QStringLiteral("hi"),
                      QStringLiteral("namaste"))
              == QStringLiteral("English: hello\nHindi: ")
                     + QString::fromUtf8("नमस्ते")
                     + QStringLiteral("\nRoman: namaste"),
          "shareText block with roman line");
    check(b.shareText(QStringLiteral("hello"), QString(),
                      QStringLiteral("en"), QStringLiteral("hi"),
                      QString()).isEmpty(),
          "shareText empty when a side is empty");
    check(!b.setLanguagePair(QStringLiteral("en"),
                             QStringLiteral("en"))
              && !b.setLanguagePair(QStringLiteral("en"),
                                    QStringLiteral("xx"))
              && b.setLanguagePair(QStringLiteral("en"),
                                   QStringLiteral("fr")),
          "language pair validation (catalog-wide, xx refused)");
    b.setLanguagePair(QStringLiteral("en"), QStringLiteral("hi"));
    check(b.setLanguagePair(QStringLiteral("mr"),
                            QStringLiteral("en"))
              && b.savedFromLang() == QStringLiteral("mr")
              && b.recentPairs().first().toMap()
                         .value("from").toString()
                     == QStringLiteral("mr"),
          "language pair saved, recent pair front");
    b.setLanguagePair(QStringLiteral("en"), QStringLiteral("hi"));
    b.setLanguagePair(QStringLiteral("mr"), QStringLiteral("en"));
    check(b.recentPairs().size() == 3, // + en->fr from validation above
          "recent pairs dedupe instead of growing");
    {
        TranslateBackend b2; // same throwaway HOME: reads QSettings
        check(b2.savedFromLang() == QStringLiteral("mr")
                  && b2.savedToLang() == QStringLiteral("en")
                  && b2.recentPairs().size() == 3,
              "language pair and recents persist across instances");
    }
    b.clearHistory();
    b.recordHistory(QStringLiteral("hello"),
                    QString::fromUtf8("नमस्ते"),
                    QStringLiteral("en"), QStringLiteral("hi"));
    b.recordHistory(QStringLiteral("thanks"),
                    QString::fromUtf8("धन्यवाद"),
                    QStringLiteral("en"), QStringLiteral("hi"));
    b.recordHistory(QStringLiteral("hello"),
                    QString::fromUtf8("नमस्ते!"),
                    QStringLiteral("en"), QStringLiteral("hi"));
    check(b.history().size() == 2
              && b.history().first().toMap().value("source").toString()
                     == QStringLiteral("hello")
              && b.history().first().toMap().value("target").toString()
                     == QString::fromUtf8("नमस्ते!")
              && b.history().first().toMap().value("at").toLongLong() > 0,
          "history dedupes to top with timestamp");
    b.clearFavourites();
    b.toggleFavourite(QStringLiteral("hello"),
                      QString::fromUtf8("नमस्ते"),
                      QStringLiteral("en"), QStringLiteral("hi"));
    check(b.favourites().size() == 1
              && b.favourites().first().toMap()
                         .value("at").toLongLong() > 0,
          "favourite carries timestamp");
    b.clearFavourites();
    check(b.favourites().isEmpty(), "clearFavourites empties the list");
    {
        const QVariantList sug = b.suggest(QStringLiteral("go"),
                                           QStringLiteral("en")).toList();
        check(!sug.isEmpty()
                  && sug.first().toMap().value("word").toString()
                         == QStringLiteral("go"),
              "suggestions shortest first");
        const QVariantList na = b.suggest(QStringLiteral("na"),
                                          QStringLiteral("hi")).toList();
        QSet<QString> seenWords;
        bool dup = false;
        for (const QVariant& v : na) {
            const QString w = v.toMap().value("word").toString();
            if (seenWords.contains(w)) dup = true;
            seenWords.insert(w);
        }
        check(!dup, "suggestions deduped by word");
    }
    hits = search("thankyou");
    check(!hits.isEmpty()
              && hits.first().toMap().value("en").toString()
                     == QStringLiteral("thank you"),
          "dictionary search: compound query finds the phrase");
    b.recognizeImage(QStringLiteral("/nonexistent/nope.png"),
                     QStringLiteral("en"));
    check(!b.error().isEmpty(), "failed OCR sets a dismissible error");
    b.clearError();
    check(b.error().isEmpty(), "clearError dismisses it");


    // --- Depth batch: dictionary, glossary, flashcards,
    // clipboard watch, import/export, spoken forms, detection,
    // IPA/examples/alternatives. ---
    check(b.entryCount() >= 590, "dictionary grew past 590 entries");
    check(tr(b, "exam", "en", "mr").value("result").toString()
              == QString::fromUtf8("परीक्षा")
          && tr(b, "i have a fever", "en", "hi").value("result")
                 .toString().contains(QString::fromUtf8("बुख़ार"))
          && tr(b, "send a message", "en", "mr").value("result")
                 .toString().contains(QString::fromUtf8("संदेश")),
          "new dictionary entries translate");
    check(tr(b, "dhanyavad", "hi", "en").value("known").toInt() == 1
          && tr(b, "shukriya", "hi", "en").value("result").toString()
                 .contains(QStringLiteral("Thank")),
          "romanised spelling variants resolve");
    // Glossary precedence + persistence shape.
    b.clearGlossary();
    check(b.addGlossaryEntry(QStringLiteral("krafto"),
                             QString::fromUtf8("क्राफ्टो"),
                             QStringLiteral("kraafto"),
                             QString(), QString())
          && b.glossaryCount() == 1,
          "glossary add");
    check(!b.addGlossaryEntry(QString(), QStringLiteral("x"),
                              QString(), QString(), QString())
          && !b.addGlossaryEntry(QStringLiteral("x"), QString(),
                                 QString(), QString(), QString()),
          "glossary validation");
    {
        auto r2 = tr(b, "krafto friend", "en", "hi");
        check(r2.value("known").toInt() == 2
              && r2.value("result").toString()
                     .contains(QString::fromUtf8("क्राफ्टो"))
              && r2.value("words").toList().first().toMap()
                     .value("custom").toBool(),
              "glossary wins in translation, flagged custom");
    }
    check(b.addGlossaryEntry(QStringLiteral("hello"),
                             QString::fromUtf8("मेरा नमस्ते"),
                             QStringLiteral("mera namaste"),
                             QString(), QString())
          && tr(b, "hello", "en", "hi").value("result").toString()
                 .contains(QString::fromUtf8("मेरा")),
          "glossary overrides bundled entry");
    check(b.suggest(QStringLiteral("kraf"), QStringLiteral("en"))
              .toList().first().toMap().value("custom").toBool(),
          "glossary completes first in suggestions");
    {
        const QVariantList hits2 =
            b.searchDictionary(QStringLiteral("krafto")).toList();
        check(!hits2.isEmpty()
              && hits2.first().toMap().value("custom").toBool(),
              "dictionary search includes glossary, flagged");
    }
    {
        const QString tsv = b.exportGlossary();
        b.clearGlossary();
        check(b.glossaryCount() == 0, "glossary clear");
        const QVariantMap imp = b.importGlossary(tsv).toMap();
        check(imp.value("added").toInt() == 2
              && b.glossaryCount() == 2,
              "glossary export/import round trip");
        const QVariantMap imp2 = b.importGlossary(
            QStringLiteral("# comment\nwidget = विजेट\nbadline\n"))
            .toMap();
        check(imp2.value("added").toInt() == 1
              && imp2.value("skipped").toInt() == 1,
              "glossary import equals-form + skipped count");
    }
    b.removeGlossaryEntry(0);
    check(b.glossaryCount() == 2, "glossary remove by index");
    b.clearGlossary();
    // Spoken forms: lakh/crore, English compounds, ordinals,
    // decimals, fractions, time, date, units, money, percent.
    check(num(200000, "hi").value("word").toString()
              == QString::fromUtf8("दो लाख")
          && num(10000000, "mr").value("word").toString()
                 == QString::fromUtf8("कोटी")
          && num(25, "en").value("word").toString()
                 == QStringLiteral("twenty-five")
          && num(250, "en").value("word").toString()
                 == QStringLiteral("two hundred fifty"),
          "lakh/crore + English compound numbers");
    check(b.ordinalWord(3, QStringLiteral("mr")).toMap().value("word")
              .toString() == QString::fromUtf8("तिसरा")
          && b.ordinalWord(21, QStringLiteral("en")).toMap()
                  .value("word").toString()
              == QStringLiteral("twenty-first")
          && !b.ordinalWord(31, QStringLiteral("hi")).toMap()
                  .value("known").toBool(),
          "ordinal table 1-30 stored, English composes, Hindi refuses 31");
    check(b.decimalWord(QStringLiteral("3.5"), QStringLiteral("hi")).toMap()
              .value("word").toString()
              .contains(QString::fromUtf8("दशमलव"))
          && b.decimalWord(QStringLiteral("3.5"),
                           QStringLiteral("en")).toMap().value("word")
                 .toString() == QStringLiteral("three point five"),
          "decimal spoken form");
    check(b.fractionWord(QStringLiteral("1/2"), QStringLiteral("mr")).toMap()
              .value("word").toString()
              == QString::fromUtf8("अर्धा")
          && b.fractionWord(QStringLiteral("2/7"),
                            QStringLiteral("en")).toMap()
                  .value("word").toString()
              == QStringLiteral("two sevenths")
          && !b.fractionWord(QStringLiteral("1/0"),
                             QStringLiteral("en")).toMap()
                  .value("known").toBool(),
          "fraction table + general reading, refuses zero denominator");
    check(b.timeWord(QStringLiteral("5:30"), QStringLiteral("hi")).toMap()
              .value("word").toString()
              .contains(QString::fromUtf8("साढ़े"))
          && b.timeWord(QStringLiteral("5:00"), QStringLiteral("en")).toMap()
                 .value("word").toString()
                 == QStringLiteral("five o'clock")
          && !b.timeWord(QStringLiteral("25:99"),
                         QStringLiteral("en")).toMap().value("known").toBool(),
          "clock time spoken form + validation");
    check(b.dateWord(QStringLiteral("19/12/2026"),
                     QStringLiteral("hi")).toMap().value("word").toString()
              .contains(QString::fromUtf8("दिसंबर"))
          && b.dateWord(QStringLiteral("2026-12-19"),
                        QStringLiteral("en")).toMap().value("word").toString()
                 == QStringLiteral("19 December 2026")
          && !b.dateWord(QStringLiteral("19/13/2026"),
                         QStringLiteral("en")).toMap().value("known").toBool(),
          "date spoken form + validation");
    check(b.unitWord(QStringLiteral("5kg"), QStringLiteral("hi")).toMap()
              .value("word").toString()
              .contains(QString::fromUtf8("किलोग्राम"))
          && b.unitWord(QStringLiteral("10km"), QStringLiteral("en")).toMap()
                 .value("word").toString()
                 == QStringLiteral("ten kilometre"),
          "attached-unit spoken form");
    {
        auto r2 = tr(b, "1st 5kg 50% 3.5", "en", "hi");
        check(r2.value("known").toInt() == 4
              && r2.value("numberWords").toList().size() == 4,
              "ordinal/unit/percent/decimal tokens known + spoken");
        auto r3 = tr(b, "₹500", "en", "hi");
        check(r3.value("numberWords").toList().size() == 1
              && r3.value("numberWords").toList().first().toMap()
                     .value("word").toString()
                     .contains(QString::fromUtf8("रुपया")),
              "money token spoken form");
        auto r4 = tr(b, "2nd", "en", "en");
        check(r4.value("known").toInt() == 1
              && tr(b, "2st", "en", "en").value("known").toInt() == 0,
              "ordinal suffix validated");
    }
    // Detection v2: confidence, candidates, stopwords.
    {
        const QVariantMap d = detect("the school is near my home");
        check(d.value("lang").toString() == QStringLiteral("en")
              && d.value("confidence").toInt() > 50
              && d.value("candidates").toList().size() == 3
              && d.value("margin").toInt() > 0,
              "detection confidence/candidates/margin");
        const QVariantMap tie = detect("namaste");
        check(tie.value("lang").toString().isEmpty()
              && !tie.value("confident").toBool(),
              "detection tie still guesses nothing");
        check(detect("mujhe paani chaahiye").value("lang").toString()
                  == QStringLiteral("hi")
              && detect("malaa paani hava aahe").value("lang")
                     .toString() == QStringLiteral("mr"),
              "romanised stopwords separate hi/mr");
    }
    // IPA, examples, alternatives: stored only.
    check(b.ipaFor(QStringLiteral("friend"))
              == QString::fromUtf8("frɛnd")
          && b.ipaFor(QStringLiteral("zxqvbn")).isEmpty(),
          "stored IPA only");
    check(b.exampleFor(QStringLiteral("friend")).toMap()
              .value("en").toString().contains("friend")
          && b.exampleFor(QStringLiteral("zxqvbn")).toMap().isEmpty(),
          "stored example sentences only");
    check(b.alternativesFor(QStringLiteral("hello"),
                            QStringLiteral("en")).toList()
              .contains(QVariant(QStringLiteral("hi"))),
          "alternatives share a gloss");
    // Export lists + text file IO.
    b.clearHistory(); b.clearFavourites();
    b.recordHistory(QStringLiteral("hello"),
                    QString::fromUtf8("नमस्ते"),
                    QStringLiteral("en"), QStringLiteral("hi"));
    b.toggleFavourite(QStringLiteral("thank you"),
                      QString::fromUtf8("धन्यवाद"),
                      QStringLiteral("en"), QStringLiteral("hi"));
    check(b.exportList(QStringLiteral("history"))
              .contains(QStringLiteral("English: hello"))
          && b.exportList(QStringLiteral("favourites"))
                 .contains(QStringLiteral("thank you")),
          "history/favourites export text");
    {
        QTemporaryDir dir;
        const QString path = dir.path() + "/out.txt";
        check(b.writeTextFile(path, QStringLiteral("hello\n"))
              && b.readTextFile(path).toMap().value("ok").toBool()
              && b.readTextFile(QStringLiteral("file://") + path)
                     .toMap().value("text").toString()
                     .contains("hello"),
              "text file write/read round trip");
        check(!b.readTextFile(dir.path() + "/nope.txt").toMap()
                   .value("ok").toBool()
              && !b.error().isEmpty(),
              "missing import file named in error");
        b.clearError();
        QFile bin(dir.path() + "/bin.dat");
        bin.open(QIODevice::WriteOnly);
        bin.write(QByteArray("a\0b", 3));
        bin.close();
        check(!b.readTextFile(bin.fileName()).toMap()
                   .value("ok").toBool(),
              "binary import refused");
        b.clearError();
    }
    // Flashcards over favourites.
    {
        const QVariantMap stats = b.flashcardStats().toMap();
        check(stats.value("total").toInt() == 1
              && stats.value("due").toInt() == 1,
              "flashcard stats: new favourite is due");
        const QVariantList queue = b.flashcardQueue().toList();
        check(queue.size() == 1
              && queue.first().toMap().value("isDue").toBool(),
              "flashcard queue due-first");
        const QVariantMap graded = b.gradeFlashcard(
            QStringLiteral("thank you"), QStringLiteral("en"),
            QStringLiteral("hi"), true).toMap();
        check(graded.value("box").toInt() == 1
              && b.flashcardStats().toMap().value("due").toInt() == 0,
              "known grade promotes box, reschedules");
        const QVariantMap graded2 = b.gradeFlashcard(
            QStringLiteral("thank you"), QStringLiteral("en"),
            QStringLiteral("hi"), false).toMap();
        check(graded2.value("box").toInt() == 0,
              "unknown grade returns to box 0");
    }
    // Clipboard watch: external copy reported, own copy ignored,
    // off means silent.
    {
        int seen = 0;
        QString lastSeen;
        QObject::connect(&b, &TranslateBackend::clipboardTextChanged,
                         &app, [&](const QString& t) {
                             ++seen; lastSeen = t;
                         });
        b.setClipboardWatch(true);
        check(b.clipboardWatch(), "clipboard watch toggles on");
        QGuiApplication::clipboard()->setText(
            QStringLiteral("external copy one"));
        app.processEvents();
        check(seen == 1 && lastSeen == "external copy one",
              "clipboard watch reports external copy");
        b.copyText(QStringLiteral("our own copy"));
        app.processEvents();
        check(seen == 1, "clipboard watch ignores own copy");
        // Security batch806: concealed copies (password manager /
        // Wi-Fi PSK / OTP markers) must never be ingested by the
        // watch -- QML loads the text as source, run() can send
        // it to the online service and historyTimer persists it.
        for (const char* fmt : {"application/x-kde-passwordManagerHint",
                                "x-kde-passwordManagerHint",
                                "org.nspasteboard.ConcealedType",
                                "org.nspasteboard.TransientType",
                                "application/x-vision-concealed"}) {
            auto* mime = new QMimeData;
            mime->setText(QStringLiteral("vault-secret-806"));
            mime->setData(QString::fromLatin1(fmt), QByteArray("secret"));
            QGuiApplication::clipboard()->setMimeData(mime);
            app.processEvents();
            check(seen == 1,
                  "clipboard watch ignores concealed copy");
        }
        QGuiApplication::clipboard()->setText(
            QStringLiteral("external copy plain"));
        app.processEvents();
        check(seen == 2 && lastSeen == "external copy plain",
              "clipboard watch still reports plain copy after concealed");
        b.setClipboardWatch(false);
        QGuiApplication::clipboard()->setText(
            QStringLiteral("external copy two"));
        app.processEvents();
        check(seen == 2 && !b.clipboardWatch(),
              "clipboard watch off is silent");
    }

    // ---- Depth batch 3 ----
    check(b.entryCount() >= 700, "dictionary grew past 700 entries");
    check(b.phrasebookCategories().toList().size() == 18,
          "phrasebook has Home and Work categories");
    r = tr(b, "open the window", "en", "mr");
    check(r.value("known").toInt() == r.value("total").toInt()
              && r.value("result").toString().contains(
                     QString::fromUtf8("खिडकी")),
          "home phrase translates en->mr");
    r = tr(b, "purple star", "en", "mr");
    check(r.value("unknown").toStringList().isEmpty(),
          "new colour/nature words known");
    r = tr(b, "I didn't understand", "en", "hi");
    check(r.value("unknown").toStringList().isEmpty(),
          "didn't expands to did + not");
    r = tr(b, "she hasn't come", "en", "hi");
    check(r.value("unknown").toStringList().isEmpty(),
          "hasn't expands to has + not");
    r = tr(b, "happiness kindness careful careless readable",
           "en", "hi");
    check(r.value("unknown").toStringList().isEmpty()
              && r.value("derived").toInt() >= 4,
          "-ness/-ful/-less/-able match via root, marked derived");
    r = tr(b, "friends' house", "en", "hi");
    check(r.value("unknown").toStringList().isEmpty(),
          "plural possessive matches via root");
    // Devanagari digits, negatives, ranges, decimal percent,
    // Indian grouping: spoken forms compose, glyphs stay.
    r = tr(b, "५००", "en", "hi");
    check(r.value("known").toInt() == 1
              && r.value("result").toString()
                     == QString::fromUtf8("५००")
              && r.value("numberWords").toList().size() == 1
              && r.value("numberWords").toList()[0].toMap()
                         .value("word").toString()
                     == QString::fromUtf8("पाँच सौ"),
          "Devanagari digits read as numbers, glyphs kept");
    check(b.numberWord(-5, QStringLiteral("mr")).toMap()
                  .value("word").toString()
              == QString::fromUtf8("वजा पाच"),
          "negative number spoken form");
    r = tr(b, "5-10", "en", "hi");
    check(r.value("numberWords").toList().size() == 1
              && r.value("numberWords").toList()[0].toMap()
                         .value("word").toString()
                     == QString::fromUtf8("पाँच से दस"),
          "range spoken form");
    r = tr(b, "12.5%", "en", "hi");
    check(r.value("numberWords").toList().size() == 1
              && r.value("numberWords").toList()[0].toMap()
                         .value("word").toString()
                     .contains(QString::fromUtf8("प्रतिशत")),
          "decimal percent spoken form");
    r = tr(b, "1,00,000", "en", "hi");
    check(r.value("numberWords").toList().size() == 1
              && r.value("numberWords").toList()[0].toMap()
                         .value("word").toString()
                     == QString::fromUtf8("लाख"),
          "Indian comma grouping spoken as lakh");
    check(b.unitWord(QStringLiteral("2h"), QStringLiteral("hi"))
                  .toMap().value("word").toString()
              .contains(QString::fromUtf8("घंटे")),
          "hour unit spoken form");
    check(b.unitWord(QStringLiteral("30min"),
                     QStringLiteral("mr"))
                  .toMap().value("word").toString()
              .contains(QString::fromUtf8("मिनिटे")),
          "minute unit spoken form");
    check(b.unitWord(QStringLiteral("98.6°f"),
                     QStringLiteral("en"))
                  .toMap().value("word").toString()
              .contains(QStringLiteral("fahrenheit")),
          "fahrenheit unit spoken form");
    check(b.fractionWord(QStringLiteral("3/2"),
                         QStringLiteral("hi"))
                  .toMap().value("word").toString()
              == QString::fromUtf8("डेढ़"),
          "three-halves fraction form");
    check(b.fractionWord(QStringLiteral("5/2"),
                         QStringLiteral("mr"))
                  .toMap().value("word").toString()
              == QString::fromUtf8("अडीच"),
          "five-halves fraction form");
    check(b.ordinalWord(11, QStringLiteral("mr")).toMap()
                  .value("word").toString()
              == QString::fromUtf8("अकरावा")
              && b.ordinalWord(20, QStringLiteral("hi")).toMap()
                         .value("word").toString()
                     == QString::fromUtf8("बीसवाँ"),
          "ordinals extend to 20");
    // Passthrough tokens, multiline, caps.
    r = tr(b, "https://example.com a@b.co @user #tag",
           "en", "hi");
    check(r.value("known").toInt() == 4
              && r.value("total").toInt() == 4,
          "url/email/mention/hashtag pass through known");
    r = tr(b, "hello friend\nthank you", "en", "hi");
    check(r.value("result").toString().contains(QLatin1Char('\n'))
              && r.value("known").toInt()
                     == r.value("total").toInt(),
          "line breaks survive translation");
    r = tr(b, "HELLO friend", "en", "en");
    check(r.value("result").toString()
              .startsWith(QStringLiteral("HELLO")),
          "all-caps English stays all-caps");
    // translateAll / word of day / random / unknowns / stats.
    {
        const QVariantList all =
            b.translateAll(QStringLiteral("hello"),
                           QStringLiteral("en")).toList();
        check(all.size() == 2
                  && all[1].toMap().value("lang").toString()
                         == QStringLiteral("mr"),
              "translateAll returns both other languages");
        const QVariantMap day =
            b.wordOfDay().toMap();
        check(!day.value("en").toString().isEmpty()
                  && !day.value("en").toString()
                          .contains(QLatin1Char(' '))
                  && b.wordOfDay().toMap().value("en")
                         == day.value("en"),
              "word of day is a stable single word");
        check(b.randomEntry(42).toMap().value("en")
                  == b.randomEntry(42).toMap().value("en")
                  && !b.randomEntry(42).toMap()
                          .value("en").toString().isEmpty(),
              "random entry is seed-deterministic");
        const QVariantList unk = b.unknownWords(
            QStringLiteral("flurbo friend flurbo"),
            QStringLiteral("en")).toList();
        check(unk.size() == 1
                  && unk[0].toMap().value("count").toInt() == 2,
              "unknown words deduplicated with counts");
        const QVariantMap st = b.textStats(
            QStringLiteral("One two. Three?\nFour")).toMap();
        check(st.value("words").toInt() == 4
                  && st.value("sentences").toInt() == 2
                  && st.value("lines").toInt() == 2,
              "text stats count words/sentences/lines");
        const QVariantMap ds = b.dictionaryStats().toMap();
        check(ds.value("entries").toInt() == b.entryCount()
                  && ds.value("phrases").toInt() > 80
                  && ds.value("ipa").toInt() >= 75
                  && ds.value("examples").toInt() >= 25,
              "dictionary stats counted from stored data");
    }
    // Detection characteristic words, fuzzy suggest.
    check(b.detectLanguage(QString::fromUtf8("हे माझं घर आहे"))
                  .toMap().value("lang").toString()
              == QStringLiteral("mr"),
          "detection: Marathi characteristic words");
    check(b.detectLanguage(QString::fromUtf8("यह मेरा घर है"))
                  .toMap().value("lang").toString()
              == QStringLiteral("hi"),
          "detection: Hindi characteristic words");
    {
        const QVariantList sug =
            b.suggest(QStringLiteral("freind"),
                      QStringLiteral("en")).toList();
        check(!sug.isEmpty()
                  && sug[0].toMap().value("word").toString()
                         == QStringLiteral("friend")
                  && sug[0].toMap().value("fuzzy").toBool(),
              "suggest falls back to flagged fuzzy fixes");
    }
    check(!b.ipaFor(QStringLiteral("purple")).isEmpty()
              && !b.exampleFor(QStringLiteral("star"))
                      .toMap().isEmpty(),
          "IPA and examples extended");
    // Glossary import added vs updated.
    {
        b.addGlossaryEntry(QStringLiteral("zqxword"),
                           QString::fromUtf8("शब्द"), QString(),
                           QString(), QString());
        const QVariantMap imp = b.importGlossary(
            QStringLiteral("zqxword\tनया\nzqxnew\tनया\n")).toMap();
        check(imp.value("added").toInt() == 1
                  && imp.value("updated").toInt() == 1,
              "glossary import splits added and updated");
    }
    // List export/import round trip (TSV and text), search.
    {
        b.recordHistory(QStringLiteral("unique phrase zqx"),
                        QString::fromUtf8("अनोखा"),
                        QStringLiteral("en"),
                        QStringLiteral("hi"));
        const QString tsv =
            b.exportList(QStringLiteral("history"),
                         QStringLiteral("tsv"));
        check(tsv.contains(QStringLiteral("unique phrase zqx")),
              "history exports as TSV");
        const QVariantList found = b.searchList(
            QStringLiteral("history"),
            QStringLiteral("unique phrase")).toList();
        check(found.size() >= 1
                  && found[0].toMap().contains("origIndex"),
              "searchList carries original index");
        b.clearHistory();
        check(b.canUndoClear(), "clear history is undoable");
        const QVariantMap imp = b.importList(
            QStringLiteral("history"), tsv).toMap();
        check(imp.value("added").toInt() >= 1,
              "history imports back from TSV");
        const QVariantMap again = b.importList(
            QStringLiteral("history"), tsv).toMap();
        check(again.value("added").toInt() == 0
                  && again.value("skipped").toInt() >= 1,
              "re-import does not duplicate rows");
        const QVariantMap textImp = b.importList(
            QStringLiteral("favourites"),
            QStringLiteral("English: zqx fav\n"
                           "Marathi: आवडते\n")).toMap();
        check(textImp.value("added").toInt() == 1,
              "favourites import from text blocks");
        check(b.undoClear() && !b.history().isEmpty(),
              "undo clear restores the snapshot");
        check(!b.undoClear(), "second undo has nothing to restore");
    }
    // Pane font size clamps and persists.
    {
        b.setPaneFontSize(99);
        check(b.paneFontSize() == 28, "pane font size clamps high");
        b.setPaneFontSize(10);
        check(b.paneFontSize() == 14, "pane font size clamps low");
        b.setPaneFontSize(22);
        TranslateBackend b2;
        check(b2.paneFontSize() == 22,
              "pane font size persists across instances");
        b.setPaneFontSize(20);
    }
    // Flashcard hard grade and reset.
    {
        b.toggleFavourite(QStringLiteral("zqx card"),
                          QString::fromUtf8("कार्ड"),
                          QStringLiteral("en"),
                          QStringLiteral("hi"));
        const QVariantMap hard = b.gradeFlashcardQuality(
            QStringLiteral("zqx card"), QStringLiteral("en"),
            QStringLiteral("hi"), 1).toMap();
        check(hard.value("box").toInt() == 0
                  && hard.value("due").toLongLong()
                         > QDateTime::currentMSecsSinceEpoch(),
              "hard grade keeps box, due tomorrow");
        b.resetFlashcards();
        const QVariantMap stats = b.flashcardStats().toMap();
        check(stats.value("due").toInt()
                  == stats.value("total").toInt(),
              "reset flashcards makes all due again");
    }
    // Depth batch 4: dictionary growth, irregular forms,
    // grammar tables, possessives, negation, phrasebook
    // categories, Devanagari folds, danda handling, money
    // minor units, flashcard streak/TSV, reading stats, digits.
    {
        check(b.entryCount() >= 839,
              "dictionary grew past 839 entries");
        r = tr(b, "mine yours theirs", "en", "mr");
        check(r.value("known").toInt() == 3,
              "possessive pronouns are entries");
        check(b.possessiveTable().toList().size() == 8,
              "possessive table has 8 rows");
        r = tr(b, "it is raining tonight", "en", "hi");
        check(r.value("known").toInt() == r.value("total").toInt(),
              "weather + time-of-day phrases known");
        r = tr(b, "what is this", "en", "mr");
        check(r.value("known").toInt() == 1
                  && r.value("result").toString()
                         == QString::fromUtf8("हे काय आहे"),
              "question phrase glossed as one entry");
        // Irregular past/comparative/plural via root, derived.
        r = tr(b, "went better feet", "en", "hi");
        check(r.value("known").toInt() == 3
                  && r.value("derived").toInt() == 3,
              "went/better/feet match via irregular roots");
        r = tr(b, "happier happiest happily", "en", "hi");
        check(r.value("known").toInt() == 3
                  && r.value("derived").toInt() == 3,
              "-ier/-iest/-ily stems match happy");
        const QVariantMap vf =
            b.verbForms(QStringLiteral("went")).toMap();
        check(vf.value("known").toBool()
                  && vf.value("base").toString()
                         == QStringLiteral("go")
                  && vf.value("past").toString()
                         == QStringLiteral("went")
                  && !vf.value("hi").toString().isEmpty(),
              "verbForms resolves went to go with gloss");
        check(!b.verbForms(QStringLiteral("zqxverb"))
                   .toMap().value("known").toBool(),
              "verbForms invents nothing for unlisted verbs");
        const QVariantMap af =
            b.adjectiveForms(QStringLiteral("good")).toMap();
        check(af.value("comparative").toString()
                      == QStringLiteral("better")
                  && af.value("superlative").toString()
                         == QStringLiteral("best"),
              "adjectiveForms good/better/best");
        check(b.adjectiveForms(QStringLiteral("worse"))
                      .toMap().value("base").toString()
                  == QStringLiteral("bad"),
              "adjectiveForms resolves worse to bad");
        // Negation helper.
        const QVariantMap neg = b.negationInfo(
            QStringLiteral("I do not know"), QStringLiteral("en"),
            QStringLiteral("mr")).toMap();
        check(neg.value("negated").toBool()
                  && neg.value("markers").toStringList()
                         .contains(QStringLiteral("not"))
                  && neg.value("words").toList().size() == 6,
              "negationInfo finds not, lists Marathi words");
        check(!b.negationInfo(QStringLiteral("I know"),
                              QStringLiteral("en"),
                              QStringLiteral("hi"))
                   .toMap().value("negated").toBool(),
              "negationInfo stays quiet without a marker");
        check(b.negationInfo(QString::fromUtf8("मला समजत नाही"),
                             QStringLiteral("mr"),
                             QStringLiteral("en"))
                  .toMap().value("negated").toBool(),
              "negationInfo finds Marathi नाही");
        // Phrasebook categories: every phrase fully known.
        bool catsOk = true;
        int catCount = 0;
        for (const QVariant& c :
             b.phrasebookCategories().toList()) {
            ++catCount;
            for (const QString& p :
                 c.toMap().value("phrases").toStringList()) {
                const QVariantMap hi = tr(
                    b, p.toUtf8().constData(), "en", "hi");
                const QVariantMap mr = tr(
                    b, p.toUtf8().constData(), "en", "mr");
                if (hi.value("known").toInt()
                        != hi.value("total").toInt()
                    || mr.value("known").toInt()
                           != mr.value("total").toInt())
                    catsOk = false;
            }
        }
        check(catsOk && catCount >= 18,
              "18 phrasebook categories, all phrases known");
        // Devanagari folds: nukta and explicit-nasal spellings.
        r = tr(b, "क़िताब", "hi", "en");
        check(r.value("known").toInt() == 1,
              "nukta spelling क़िताब matches किताब");
        r = tr(b, "हिन्दी", "hi", "en");
        check(r.value("known").toInt() == 1
                  && r.value("result").toString()
                         .contains(QStringLiteral("Hindi"),
                                   Qt::CaseInsensitive),
              "हिन्दी matches हिंदी entry");
        // Danda glued to next word; English output full stop.
        r = tr(b, "नमस्ते।दोस्त", "hi", "en");
        check(r.value("known").toInt() == 2
                  && r.value("result").toString()
                         .contains(QLatin1Char('.')),
              "glued danda splits, becomes full stop");
        // Money minor units.
        r = tr(b, "₹5.50", "en", "hi");
        check(r.value("numberWords").toList().size() == 1
                  && r.value("numberWords").toList().first()
                         .toMap().value("word").toString()
                         .contains(QString::fromUtf8("पैसे")),
              "rupee paise spoken form composes");
        // Reading stats + digit conversion.
        const QVariantMap st = b.textStats(
            QStringLiteral("one two three\n\nfour five")).toMap();
        check(st.value("paragraphs").toInt() == 2
                  && st.value("readingSeconds").toInt() >= 1
                  && st.value("charactersNoSpaces").toInt()
                         < st.value("characters").toInt(),
              "textStats paragraphs/reading/no-spaces");
        check(b.convertDigits(QStringLiteral("room 101"), true)
                      == QString::fromUtf8("room १०१")
                  && b.convertDigits(
                         QString::fromUtf8("१०१"), false)
                         == QStringLiteral("101"),
              "digit conversion both ways");
        // Flashcard streak/stats/TSV export.
        b.toggleFavourite(QStringLiteral("zqx streak"),
                          QString::fromUtf8("झलक"),
                          QStringLiteral("en"),
                          QStringLiteral("hi"));
        b.gradeFlashcard(QStringLiteral("zqx streak"),
                         QStringLiteral("en"),
                         QStringLiteral("hi"), true);
        const QVariantMap fs = b.flashcardStats().toMap();
        check(fs.value("streak").toInt() >= 1
                  && fs.value("bestStreak").toInt() >= 1
                  && fs.value("reviews").toInt() >= 1
                  && fs.value("boxes").toList().size() == 6,
              "flashcard streak/reviews/boxes in stats");
        const QString tsv = b.exportFlashcards();
        check(tsv.contains(QStringLiteral("zqx streak"))
                  && tsv.contains(QLatin1Char('\t')),
              "flashcards export as TSV");
        TranslateBackend b3;
        check(b3.flashcardStats().toMap()
                      .value("streak").toInt() >= 1,
              "flashcard streak persists across instances");
    }

    // ---- Depth batch 5 ----
    {
        check(b.entryCount() >= 958,
              "dictionary grew past 958 entries");
        // New vocabulary + phrases translate both ways.
        r = tr(b, "elder sister", "en", "mr");
        check(r.value("known").toInt() == 1
                  && r.value("result").toString().contains(
                         QString::fromUtf8("मोठी बहीण")),
              "family terms en->mr");
        r = tr(b, "i do not know", "en", "hi");
        check(r.value("known").toInt() == r.value("total").toInt()
                  && r.value("result").toString().contains(
                         QString::fromUtf8("मुझे नहीं पता")),
              "i do not know phrase en->hi");
        r = tr(b, "too expensive", "en", "mr");
        check(r.value("result").toString().contains(
                  QString::fromUtf8("खूप महाग आहे")),
              "bargaining phrase en->mr");
        r = tr(b, "how much is the fare", "en", "hi");
        check(r.value("known").toInt() == 1
                  && r.value("result").toString().contains(
                         QString::fromUtf8("किराया")),
              "transport phrase matches whole");
        r = tr(b, "call an ambulance", "en", "mr");
        check(r.value("result").toString().contains(
                  QString::fromUtf8("रुग्णवाहिका")),
              "emergency phrase en->mr");
        r = tr(b, "tiger", "en", "mr");
        check(r.value("result").toString().contains(
                  QString::fromUtf8("वाघ")),
              "new animal word en->mr");
        // Contractions with have/will.
        r = tr(b, "i've come", "en", "hi");
        check(r.value("unknown").toStringList().isEmpty(),
              "i've expands to i have");
        r = tr(b, "she'll come tomorrow", "en", "mr");
        check(r.value("unknown").toStringList().isEmpty(),
              "she'll expands to she will");
        // Composed numbers on the Indian scale.
        auto num5 = [&b](qint64 v, const char* lang) {
            return b.numberWord(v, QString::fromLatin1(lang)).toMap();
        };
        check(num5(250, "hi").value("word").toString()
                  == QString::fromUtf8("दो सौ पचास")
              && num5(250, "mr").value("word").toString()
                     == QString::fromUtf8("दोनशे पन्नास")
              && num5(101, "mr").value("word").toString()
                     == QString::fromUtf8("एकशे एक"),
              "composed hundreds hi/mr");
        check(num5(1250, "hi").value("word").toString()
                  == QString::fromUtf8("एक हज़ार दो सौ पचास")
              && num5(100001, "mr").value("word").toString()
                     == QString::fromUtf8("एक लाख एक")
              && num5(1000000000LL, "mr").value("word").toString()
                     == QString::fromUtf8("अब्ज"),
              "composed thousand/lakh/arab");
        check(num5(1000000, "en").value("word").toString()
                  == QStringLiteral("one million")
              && num5(2500000, "en").value("word").toString()
                     == QStringLiteral("two million five hundred thousand"),
              "English million composition");
        check(!num5(1000000000000LL, "hi").value("known").toBool(),
              "numbers refuse beyond the composed range");
        // Ordinals beyond 20.
        check(b.ordinalWord(25, QStringLiteral("hi")).toMap()
                  .value("word").toString()
                  == QString::fromUtf8("पच्चीसवाँ")
              && b.ordinalWord(30, QStringLiteral("mr")).toMap()
                     .value("word").toString()
                  == QString::fromUtf8("तिसावा")
              && b.ordinalWord(100, QStringLiteral("hi")).toMap()
                     .value("word").toString()
                  == QString::fromUtf8("सौवाँ")
              && b.ordinalWord(33, QStringLiteral("en")).toMap()
                     .value("word").toString()
                  == QStringLiteral("thirty-third"),
              "ordinals 21-30, 100 stored; English composes");
        r = tr(b, "21st", "en", "hi");
        check(r.value("numberWords").toList().size() == 1
                  && r.value("numberWords").toList().first().toMap()
                         .value("word").toString()
                      == QString::fromUtf8("इक्कीसवाँ"),
              "21st token carries spoken ordinal");
        // General fractions.
        check(b.fractionWord(QStringLiteral("3/7"),
                             QStringLiteral("hi")).toMap()
                  .value("word").toString()
                  == QString::fromUtf8("तीन बटा सात")
              && b.fractionWord(QStringLiteral("3/7"),
                                QStringLiteral("mr")).toMap()
                     .value("word").toString()
                  == QString::fromUtf8("तीन छेद सात")
              && b.fractionWord(QStringLiteral("1/5"),
                                QStringLiteral("en")).toMap()
                     .value("word").toString()
                  == QStringLiteral("one fifth"),
              "general fraction readings bata/chhed/ordinal");
        // Idiomatic clock times.
        check(b.timeWord(QStringLiteral("5:15"), QStringLiteral("hi"))
                  .toMap().value("word").toString()
                  == QString::fromUtf8("सवा पाँच बजे")
              && b.timeWord(QStringLiteral("5:45"),
                            QStringLiteral("mr")).toMap()
                     .value("word").toString()
                  == QString::fromUtf8("पावणे सहा वाजता")
              && b.timeWord(QStringLiteral("1:30"),
                            QStringLiteral("hi")).toMap()
                     .value("word").toString()
                  == QString::fromUtf8("डेढ़ बजे")
              && b.timeWord(QStringLiteral("2:30"),
                            QStringLiteral("mr")).toMap()
                     .value("word").toString()
                  == QString::fromUtf8("अडीच वाजता"),
              "idiomatic quarter/half clock forms hi/mr");
        check(b.timeWord(QStringLiteral("5:30"), QStringLiteral("en"))
                  .toMap().value("word").toString()
                  == QStringLiteral("half past five")
              && b.timeWord(QStringLiteral("5:45"),
                            QStringLiteral("en")).toMap()
                     .value("word").toString()
                  == QStringLiteral("quarter to six")
              && b.timeWord(QStringLiteral("5:20"),
                            QStringLiteral("hi")).toMap()
                     .value("word").toString()
                  .contains(QString::fromUtf8("बजकर")),
              "idiomatic English clock; other minutes keep bajkar");
        // batch998: 24-hour times keep the numeric reading --
        // quarter/half idioms belong to the 12-hour clock, so
        // 13:45 is "thirteen forty-five", never "quarter to
        // fourteen" (and 23:15 never "quarter past
        // twenty-three"); 12-hour idioms above unchanged.
        check(b.timeWord(QStringLiteral("13:45"),
                         QStringLiteral("en")).toMap()
                  .value("word").toString()
                  == QStringLiteral("thirteen forty-five")
              && b.timeWord(QStringLiteral("13:15"),
                            QStringLiteral("en")).toMap()
                     .value("word").toString()
                     == QStringLiteral("thirteen fifteen")
              && b.timeWord(QStringLiteral("23:30"),
                            QStringLiteral("en")).toMap()
                     .value("word").toString()
                     == QStringLiteral("twenty-three thirty")
              && b.timeWord(QStringLiteral("12:45"),
                            QStringLiteral("en")).toMap()
                     .value("word").toString()
                     == QStringLiteral("quarter to one")
              && b.timeWord(QStringLiteral("0:45"),
                            QStringLiteral("en")).toMap()
                     .value("word").toString()
                     == QStringLiteral("quarter to one"),
              "24-hour English clock keeps numeric reading (batch998)");
        // Negative decimal + unit.
        check(b.decimalWord(QStringLiteral("-3.5"),
                            QStringLiteral("hi")).toMap()
                  .value("word").toString()
                  .startsWith(QString::fromUtf8("ऋण"))
              && b.unitWord(QStringLiteral("-5°c"),
                            QStringLiteral("mr")).toMap()
                     .value("word").toString()
                  .startsWith(QString::fromUtf8("वजा")),
              "negative decimal and unit spoken forms");
        // Pound minor unit is pence.
        r = tr(b, "£5.50", "en", "hi");
        check(r.value("numberWords").toList().size() == 1
                  && r.value("numberWords").toList().first().toMap()
                         .value("word").toString()
                      .contains(QString::fromUtf8("पेंस")),
              "pound pence spoken form");
        // Antonyms + synonyms (stored only).
        const QVariantMap ant =
            b.antonymFor(QStringLiteral("big")).toMap();
        check(ant.value("known").toBool()
                  && ant.value("antonym").toString()
                         == QStringLiteral("small")
                  && b.antonymFor(QStringLiteral("small")).toMap()
                         .value("antonym").toString()
                      == QStringLiteral("big")
                  && !b.antonymFor(QStringLiteral("zqxword")).toMap()
                          .value("known").toBool(),
              "antonym pairs both ways, unlisted refused");
        const QVariantList syn =
            b.synonymsFor(QStringLiteral("big")).toList();
        check(syn.size() == 1
                  && syn.first().toMap().value("en").toString()
                         == QStringLiteral("large")
                  && b.synonymsFor(QStringLiteral("zqxword"))
                         .toList().isEmpty(),
              "synonym groups stored only");
        // Verb/adjective table growth + irregular resolution.
        check(b.verbForms(QStringLiteral("drove")).toMap()
                  .value("base").toString()
                  == QStringLiteral("drive")
              && b.verbForms(QStringLiteral("understand")).toMap()
                     .value("past").toString()
                  == QStringLiteral("understood")
              && b.adjectiveForms(QStringLiteral("heavy")).toMap()
                     .value("comparative").toString()
                  == QStringLiteral("heavier"),
              "verb/adjective tables grew, past resolves to base");
        r = tr(b, "she drove", "en", "hi");
        check(r.value("unknown").toStringList().isEmpty(),
              "irregular drove matches via drive");
        // IPA + examples grew.
        check(!b.ipaFor(QStringLiteral("tiger")).isEmpty()
              && b.exampleFor(QStringLiteral("tiger")).toMap()
                     .value("en").toString()
                  .contains(QStringLiteral("tiger"),
                            Qt::CaseInsensitive),
              "IPA and example for new headword");
        // Detection characteristic words.
        check(b.detectLanguage(QString::fromUtf8("वह घर गया"))
                  .toMap().value("lang").toString()
                  == QStringLiteral("hi")
              && b.detectLanguage(QString::fromUtf8("तो घरी गेला"))
                     .toMap().value("lang").toString()
                  == QStringLiteral("mr"),
              "detection: गया Hindi vs गेला Marathi");
        // Glossary import validation report + duplicate notes.
        b.clearGlossary();
        const QVariantMap rep = b.importGlossary(QStringLiteral(
            "zqxone\tझलक\n"
            "no separator here\n"
            "zqxtwo\tचमक\n"
            "zqxone\tचमक\n"
            "friend\tदोस्त\n")).toMap();
        check(rep.value("added").toInt() == 3
              && rep.value("updated").toInt() == 1
              && rep.value("skipped").toInt() == 1
              && rep.value("duplicates").toInt() == 1
              && rep.value("problems").toList().size() == 2,
              "glossary import report counts + problems");
        bool sawOverride = false, sawSameGloss = false;
        for (const QVariant& v : b.glossaryIssues().toList()) {
            const QVariantMap issue = v.toMap();
            if (issue.value("kind").toString()
                    == QStringLiteral("overrides-dictionary")
                && issue.value("en").toString()
                       == QStringLiteral("friend"))
                sawOverride = true;
            if (issue.value("kind").toString()
                    == QStringLiteral("same-hindi"))
                sawSameGloss = true;
        }
        check(sawOverride && sawSameGloss,
              "glossary issues: override + shared gloss noted");
        b.clearGlossary();
        // Reverse quiz: deterministic, one right answer.
        const QVariantMap q1 =
            b.quizQuestion(42, QStringLiteral("hi")).toMap();
        const QVariantMap q2 =
            b.quizQuestion(42, QStringLiteral("hi")).toMap();
        const QStringList opts = q1.value("options").toStringList();
        check(opts.size() == 4
                  && QSet<QString>(opts.begin(), opts.end()).size() == 4
                  && opts.value(q1.value("answer").toInt())
                         == q1.value("en").toString()
                  && q1.value("en") == q2.value("en")
                  && q1.value("options") == q2.value("options"),
              "quiz deterministic, 4 unique options, answer indexed");
        const QVariantMap qmr =
            b.quizQuestion(7, QStringLiteral("mr")).toMap();
        check(!qmr.value("prompt").toString().isEmpty()
                  && qmr.value("options").toStringList().size() == 4
                  && b.quizQuestion(7, QStringLiteral("en"))
                         .toMap().isEmpty(),
              "quiz Marathi prompt; English prompt refused");
        // Stats + flashcard nextDue.
        const QVariantMap ds5 = b.dictionaryStats().toMap();
        check(ds5.value("verbs").toInt() >= 79
                  && ds5.value("adjectives").toInt() >= 59
                  && ds5.value("antonymPairs").toInt() >= 49
                  && ds5.value("phrasebookCategories").toInt() == 18,
              "dictionary stats count grammar tables");
        check(b.flashcardStats().toMap().contains(
                  QStringLiteral("nextDue")),
              "flashcard stats carry nextDue");
    }

    // Language catalog + online core (no network in harness:
    // catalog/search/URL/parse are pure; live service verified
    // separately, never faked here).
    {
        using namespace GlassLanguages;
        check(catalog().size() >= 120, "catalog has 120+ languages");
        QSet<QString> codes;
        bool dup = false, blank = false;
        for (const Language& l : catalog()) {
            if (codes.contains(l.code)) dup = true;
            codes.insert(l.code);
            if (l.name.isEmpty() || l.native.isEmpty()) blank = true;
        }
        check(!dup && !blank, "catalog codes unique, names present");
        check(isOffline("en") && isOffline("hi") && isOffline("mr")
                  && !isOffline("fr") && !isOffline("auto"),
              "offline trio only");
        check(isKnown("fr") && isKnown("ja") && isKnown("zh-CN")
                  && isKnown("ta") && isKnown("ur")
                  && !isKnown("xx") && !isKnown("auto"),
              "known codes incl Indian + CJK");
        check(validPair("auto", "fr") && validPair("fr", "en")
                  && !validPair("fr", "fr") && !validPair("fr", "auto")
                  && !validPair("xx", "en") && !validPair("en", "xx"),
              "pair validation: auto source only, distinct");
        check(nameFor("auto") == "Detect language"
                  && nameFor("fr") == "French"
                  && nativeFor("fr") == QString::fromUtf8("Français")
                  && nativeFor("hi") == QString::fromUtf8("हिंदी"),
              "names + native names");
        const QVariantList all = GlassLanguages::search("");
        check(all.size() == catalog().size(),
              "empty search returns whole catalog");
        auto firstCode = [](const QVariantList& v) {
            return v.isEmpty() ? QString()
                : v.first().toMap().value("code").toString();
        };
        check(firstCode(GlassLanguages::search("fran")) == "fr", "search prefix fran");
        check(firstCode(GlassLanguages::search("FR")) == "fr", "search code case-insens");
        check(firstCode(GlassLanguages::search(QString::fromUtf8("Français"))) == "fr",
              "search native name");
        check(firstCode(GlassLanguages::search("hindi")) == "hi", "search hindi");
        check(firstCode(GlassLanguages::search("marathi")) == "mr", "search marathi");
        check(firstCode(GlassLanguages::search("japan")) == "ja", "search japan");
        check(GlassLanguages::search("zzzznope").isEmpty(), "search no match empty");
        check(GlassLanguages::search("chinese").size() >= 2, "search chinese variants");
        bool offlineFlags = true;
        for (const QVariant& v : all) {
            const QVariantMap m = v.toMap();
            if (m.value("offline").toBool()
                != isOffline(m.value("code").toString()))
                offlineFlags = false;
        }
        check(offlineFlags, "offline flags honest in search rows");
        const QString url = onlineUrl(
            QString::fromUtf8("good morning & thanks?"), "en", "fr");
        check(url.startsWith("https://translate.google.com/")
                  && url.contains("sl=en") && url.contains("tl=fr")
                  && url.contains("%26") && !url.contains(" & "),
              "online URL encoded");
        check(onlineUrl("bonjour", "auto", "en").contains("sl=auto"),
              "online URL autodetect");
        const QVariantMap ok1 = parseOnlineResponse(
            "[[[\"Bonjour mon ami\",\"Good morning friend\",null,null,3]],null,\"en\"]");
        check(ok1.value("ok").toBool()
                  && ok1.value("result").toString() == "Bonjour mon ami"
                  && ok1.value("detected").toString() == "en",
              "parse single segment + detected");
        const QVariantMap ok2 = parseOnlineResponse(
            "[[[\"Hello \",\"Bonjour \"],[\"world\",\"le monde\"]],null,\"fr\"]");
        check(ok2.value("result").toString() == "Hello world"
                  && ok2.value("detected").toString() == "fr",
              "parse joins segments");
        // batch553: a malformed segment must refuse the whole
        // reply, never join the survivors into a partial result
        // presented as complete.
        check(!parseOnlineResponse(
                   "[[[\"Hello \",\"Bonjour \"],null,"
                   "[\"world\",\"le monde\"]],null,\"fr\"]")
                   .value("ok").toBool()
              && !parseOnlineResponse(
                      "[[[\"Hello \",\"Bonjour \"],[],"
                      "[\"world\",\"le monde\"]],null,\"fr\"]")
                      .value("ok").toBool()
              && !parseOnlineResponse(
                      "[[[\"Hello \",\"Bonjour \"],"
                      "[42,\"le monde\"]],null,\"fr\"]")
                      .value("ok").toBool()
              && !parseOnlineResponse(
                      "[[[\"Hello \",\"Bonjour \"],"
                      "[null,\"le monde\"]],null,\"fr\"]")
                      .value("ok").toBool()
              && !parseOnlineResponse(
                      "[[[\"Hello \",\"Bonjour \"],\"world\"],"
                      "null,\"fr\"]")
                      .value("ok").toBool()
              && !parseOnlineResponse(
                      "[[[\"Hello\",\"Bonjour\"]],null,true]")
                      .value("ok").toBool(),
              "batch553 malformed segment refused, no partial result");
        check(parseOnlineResponse(
                  "[[[\"Hello\",\"Bonjour\"]],null,null]")
                  .value("ok").toBool(),
              "batch553 null detected still accepted");
        // batch651: the online reply body/result is bounded.
        // Input is capped at 2000 chars, so a >1 MiB body or a
        // >64 Ki-char joined result is a hostile/broken service
        // reply, never a real translation -- refuse it whole
        // instead of buffering/joining it unbounded.
        {
            const QByteArray huge = "[[[\"" + QByteArray(1100000, 'x')
                + "\",\"y\"]],null,\"en\"]";
            check(!parseOnlineResponse(huge).value("ok").toBool(),
                  "batch651 oversized online body refused");
            QByteArray many = "[[";
            for (int i = 0; i < 2000; ++i) {
                if (i) many += ",";
                many += "[\"" + QByteArray(100, 'a') + "\",\"b\"]";
            }
            many += "],null,\"en\"]";
            check(!parseOnlineResponse(many).value("ok").toBool(),
                  "batch651 oversized joined result refused");
        }
        check(!parseOnlineResponse("not json").value("ok").toBool()
                  && !parseOnlineResponse("{}").value("ok").toBool()
                  && !parseOnlineResponse("[]").value("ok").toBool()
                  && !parseOnlineResponse("[[],null,\"en\"]")
                          .value("ok").toBool(),
              "parse malformed/empty refused, never invented");
        // Backend surface + pair persistence beyond the trio.
        check(b.languages().toList().size() == catalog().size()
                  && b.languageName("de") == "German"
                  && b.isOfflineLang("mr") && !b.isOfflineLang("de"),
              "backend catalog surface");
        check(b.setLanguagePair("auto", "fr")
                  && b.savedFromLang() == "auto"
                  && b.savedToLang() == "fr",
              "auto->fr pair persists");
        check(b.setLanguagePair("en", "ja")
                  && b.recentPairs().first().toMap()
                         .value("to").toString() == "ja",
              "en->ja recent pair");
        check(!b.setLanguagePair("ja", "ja")
                  && !b.setLanguagePair("en", "xx"),
              "invalid pairs refused");
        check(b.shareText("hello", "bonjour", "en", "fr", "")
                  .contains("French: bonjour"),
              "share text names online languages");
        check(!b.translateOnline("", "en", "fr")
                  && !b.translateOnline(QString(2001, 'a'), "en", "fr")
                  && !b.onlineBusy(),
              "online empty/overlong refused before network");
        b.setLanguagePair("en", "hi");
    }
    b.clearHistory(); b.clearFavourites(); b.clearGlossary();

    std::printf("%s: %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
