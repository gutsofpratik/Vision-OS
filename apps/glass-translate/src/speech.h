#pragma once
#include <QString>
#include <QStringList>

// Spoken output ("Listen") pure core, QtCore only so the harness
// can test it without a speech tool or an audio device. Speech is
// delegated to the system tool the rest of Vision OS already uses
// (Settings announce-the-time, Photos audio descriptions):
// speech-dispatcher's spd-say first, then espeak-ng / espeak.
// Nothing is synthesised here and no voice is bundled: Hindi and
// Marathi are spoken by whatever matching voice the installed
// tool has, and the UI says so. No tool installed means Listen
// reports that plainly instead of pretending to speak.
namespace GlassSpeech {

// One utterance cap, same as Photos audio descriptions: a pasted
// page should not queue minutes of speech from one tap.
inline constexpr int kMaxSpokenChars = 500;

// Text as it should be spoken: unknown-word markers lose their
// brackets ("[?dost]" is spoken as "dost", the word as typed —
// never a guessed pronunciation gloss), whitespace collapses,
// and the result is capped at kMaxSpokenChars on a word boundary
// where one exists. Empty in, empty out.
QString spokenText(const QString& text);

// Tool language code for "en" / "hi" / "mr"; empty for anything
// else, meaning "pass no language flag, use the tool default".
QString languageCode(const QString& lang);

// Executable names in preference order.
QStringList toolCandidates();

struct Command {
    QString program;
    QStringList arguments;
    bool isValid() const { return !program.isEmpty(); }
};

// Command that speaks `text` (already through spokenText, or raw —
// it is sanitised here too) in `lang` with `tool` (path or bare
// name; the basename picks the flags). spd-say gets -w so the
// process lives as long as the utterance, which is what makes
// the speaking state and Stop real; espeak(-ng) naturally blocks.
// Invalid command when the tool is unknown or nothing would be
// spoken.
Command commandFor(const QString& tool, const QString& text,
                   const QString& lang);

// Command that tells the tool to stop speaking (spd-say -S), for
// tools that have one; invalid otherwise. The caller kills its
// own speech process either way — this covers speech-dispatcher
// continuing a message whose client went away.
Command stopCommandFor(const QString& tool);

} // namespace GlassSpeech
