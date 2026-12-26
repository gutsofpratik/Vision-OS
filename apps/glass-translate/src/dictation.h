#pragma once
#include <QString>
#include <QStringList>

// Dictation ("speak into the source pane") pure core, QtCore
// only so the harness can test it without a microphone or a
// speech model. Recording and recognition are delegated to the
// system tools the rest of Vision OS already uses for shell
// dictation: PipeWire's pw-record captures 16 kHz mono audio
// and whisper.cpp's whisper-cli transcribes it on-device with
// a ggml model found the same places the shell looks
// (~/.local/share/whisper, /usr/share/whisper.cpp,
// /usr/share/whisper; GLASS_DICTATION_MODEL is a
// test-harness-only override, security batch566). Nothing is
// recorded or recognised here and no model is bundled or
// downloaded: a missing recorder, recogniser or model, an
// English-only model asked for Hindi/Marathi, or a recording
// with no speech in it is reported plainly instead of
// inventing text. Audio lives in one temp file, deleted after
// transcription; no network anywhere.
namespace GlassDictation {

// One recording cap: a forgotten open microphone should not
// run (or transcribe) forever. The backend stops recording
// and transcribes what it has when this elapses.
inline constexpr int kMaxRecordingMs = 60000;

// Whisper language code for "en" / "hi" / "mr"; empty for
// anything else, meaning "pass no -l flag, tool default".
QString languageCode(const QString& lang);

// Executable names, recorder first, then recogniser.
QString recorderCandidate();
QString recogniserCandidate();

// True when `modelPath` names an English-only ggml model
// (ggml-base.en.bin and friends): those cannot transcribe
// Hindi or Marathi, whatever -l says.
bool isEnglishOnlyModel(const QString& modelPath);

// True when this model can honestly be asked for `lang`:
// English-only models only for English (or an unknown code,
// which transcribes as the tool default anyway).
bool modelSupports(const QString& modelPath, const QString& lang);

// ggml model file names in preference order within one
// directory listing: multilingual before English-only, so a
// directory holding both still serves Hindi/Marathi; then by
// name, matching the shell's first-match order otherwise.
// Input is bare file names; non-ggml-*.bin names are dropped.
QStringList modelCandidates(const QStringList& fileNames);

struct Command {
    QString program;
    QStringList arguments;
    bool isValid() const { return !program.isEmpty(); }
};

// Command that records the default microphone to `wavPath`
// at the 16 kHz mono whisper.cpp expects, until terminated.
// Invalid when the tool is not pw-record or the path is empty.
Command recordCommandFor(const QString& tool, const QString& wavPath);

// Command that transcribes `wavPath` in `lang` with `tool`
// (whisper-cli) and `modelPath`, transcript only on stdout
// (-nt no timestamps, -np no progress). Invalid when the
// tool is not whisper-cli, a path is empty, or the model
// cannot honestly serve the language.
Command transcribeCommandFor(const QString& tool,
                             const QString& modelPath,
                             const QString& wavPath,
                             const QString& lang);

// Transcript as it should land in the source pane: whisper's
// bracketed non-speech annotations ("[BLANK_AUDIO]",
// "[MUSIC]", "(silence)" — all-caps tags and known
// non-speech words only) gone, whitespace folded to single
// spaces. Wording is never altered — misheard words stay
// misheard for the dictionary to mark or the user to fix,
// exactly as typed text would be treated. A recording of
// silence cleans to empty, which the backend reports as
// "nothing heard" rather than inserting nothing silently.
QString cleanTranscript(const QString& raw);

} // namespace GlassDictation
