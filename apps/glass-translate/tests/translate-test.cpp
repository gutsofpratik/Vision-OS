// Harness for the offline dictionary backend: phrase matching,
// contraction expansion, derived-form (stem) fallback marked
// derived, sentence capitalisation, unknown marking, numbers,
// romanised Hindi input, did-you-mean corrections for unknown
// words, and the new function-word entries.
// Plus Listen: the speech pure core (src/speech.*) and the
// backend process handling against a fake spd-say on PATH —
// no real speech tool or audio device needed.
#include "backend.h"
#include "speech.h"
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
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

    check(b.entryCount() >= 354, "dictionary grew past 332 entries");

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
    QTemporaryDir fakeDir;
    check(fakeDir.isValid(), "fake tool dir");
    const QString logPath = fakeDir.path() + QStringLiteral("/speech.log");
    qputenv("GLASS_SPEECH_LOG", logPath.toUtf8());
    {
        QFile script(fakeDir.path() + QStringLiteral("/spd-say"));
        check(script.open(QIODevice::WriteOnly), "fake spd-say written");
        script.write("#!/bin/sh\n"
                     "if [ \"$1\" = \"-S\" ]; then echo STOP >> "
                     "\"$GLASS_SPEECH_LOG\"; exit 0; fi\n"
                     "printf '%s\\n' \"$@\" > \"$GLASS_SPEECH_LOG\"\n"
                     "if [ -n \"$GLASS_SPEECH_SLEEP\" ]; then "
                     "exec sleep 30; fi\n"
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

    // Tool failure surfaces, speaking does not stick.
    qputenv("GLASS_SPEECH_SLEEP", "");
    qputenv("GLASS_SPEECH_EXIT", "3");
    check(b.speak(QStringLiteral("hello"), QStringLiteral("en"),
                  QStringLiteral("source")),
          "failing tool still starts");
    check(waitFor(app, [&] { return !b.speaking(); })
              && b.error().contains(QStringLiteral("code 3")),
          "nonzero exit reported with its code");

    std::printf("%s: %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
