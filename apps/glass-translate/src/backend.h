#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include "glassqa.h"

class QNetworkAccessManager;
class QNetworkReply;
class QProcess;
class QTimer;

// Bundled offline English / Hindi / Marathi word-and-phrase dictionary.
// This is dictionary lookup with longest-phrase matching, NOT sentence
// machine translation: word order and grammar are not transformed, and
// the UI says so plainly. Unknown words are marked [?word], never
// guessed. Romanisation is stored per entry (not generated), so it is
// only shown where the dictionary actually knows it. History and
// favourites persist in QSettings (local only). Pairs outside
// English/Hindi/Marathi (and explicit full-sentence requests)
// use the online service in src/languages.* and are labelled
// online in the UI; the offline trio never touches the network.
// Listen speaks the source or the translation through the system
// speech tool (spd-say / espeak-ng / espeak, src/speech.*); with no
// tool installed it says so instead of faking a speaking state.
// Image OCR reads text from a still image through the system
// tesseract (src/ocr.*) into the source pane; a missing tool,
// missing language data, or a text-free image is stated, and the
// typed text is never wiped by a failed read. Dictation records
// the microphone with pw-record and transcribes on-device with
// whisper-cli + a ggml model (src/dictation.*), the same tools
// shell dictation uses; a missing recorder, recogniser or model
// (or an English-only model for Hindi/Marathi) is named, the
// temp audio is deleted after transcription, and a silent
// recording inserts nothing. No network anywhere.
class TranslateBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Translator) // not "Translate": QtQuick already has a Translate transform type
    QML_SINGLETON
    Q_PROPERTY(int entryCount READ entryCount CONSTANT)
    Q_PROPERTY(int phraseCount READ phraseCount CONSTANT)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QVariantList history READ history NOTIFY changed)
    Q_PROPERTY(QVariantList favourites READ favourites NOTIFY changed)
    // True when a system speech tool (spd-say/espeak) is installed.
    Q_PROPERTY(bool speechAvailable READ speechAvailable NOTIFY speechChanged)
    Q_PROPERTY(bool speaking READ speaking NOTIFY speechChanged)
    // Which pane is speaking: "source", "target", or "".
    Q_PROPERTY(QString speakingSide READ speakingSide NOTIFY speechChanged)
    // True when the system OCR tool (tesseract) is installed.
    Q_PROPERTY(bool ocrAvailable READ ocrAvailable NOTIFY ocrChanged)
    Q_PROPERTY(bool ocrBusy READ ocrBusy NOTIFY ocrChanged)
    // True when pw-record, whisper-cli and a ggml model are all
    // present (any language; per-language model fit is checked
    // when dictation starts and named if it fails).
    Q_PROPERTY(bool dictationAvailable READ dictationAvailable
               NOTIFY dictationChanged)
    // "idle", "recording" or "transcribing" — the real process
    // state, never a pretend listening indicator.
    Q_PROPERTY(QString dictationState READ dictationState
               NOTIFY dictationChanged)
    // Last language pair the user chose, persisted in QSettings
    // so the window reopens the way it was left; recentPairs is
    // the same idea for the last few pairs ({from,to}, newest
    // first, max 5) for one-tap switching back.
    Q_PROPERTY(QString savedFromLang READ savedFromLang NOTIFY changed)
    Q_PROPERTY(QString savedToLang READ savedToLang NOTIFY changed)
    Q_PROPERTY(QVariantList recentPairs READ recentPairs NOTIFY changed)
    // The user's own glossary entries ({en,hi,roman,mr,mrRoman,at}),
    // persisted locally; they take precedence over the bundled
    // dictionary in translation, suggestions and dictionary search.
    Q_PROPERTY(QVariantList glossary READ glossary NOTIFY changed)
    Q_PROPERTY(int glossaryCount READ glossaryCount NOTIFY changed)
    // When on, text copied in other apps is offered to the UI via
    // clipboardTextChanged (the window loads it as the source).
    // Persisted; off by default; our own copies never retrigger it.
    Q_PROPERTY(bool clipboardWatch READ clipboardWatch NOTIFY changed)
    // Pane text size (14-28, persisted) so the source/result
    // panes can be enlarged without zooming the whole window.
    Q_PROPERTY(int paneFontSize READ paneFontSize NOTIFY changed)
    // True after Clear History/Favourites until the snapshot is
    // restored or replaced, so an accidental clear is undoable.
    Q_PROPERTY(bool canUndoClear READ canUndoClear NOTIFY changed)
    // True while an online translation request is in flight.
    Q_PROPERTY(bool onlineBusy READ onlineBusy NOTIFY onlineChanged)
public:
    explicit TranslateBackend(QObject* parent = nullptr);
    ~TranslateBackend() override;
    int entryCount() const;
    int phraseCount() const;
    QString error() const { return m_error; }
    QVariantList history() const { return m_history; }
    QVariantList favourites() const { return m_favourites; }
    // Languages: "en", "hi", "mr". Returns {result, roman, known,
    // total, derived, words:[{source,target,roman,known,derived}],
    // unknown:[...]}. English contractions expand first (don't ->
    // do not); derived forms (books, reading) match via a root
    // word the dictionary contains and are flagged derived, with
    // the root's gloss — no inflection is invented. Hindi/Marathi
    // input may also be typed in romanised form (namaste, dhanyavaad)
    // when translating from hi/mr.
    Q_INVOKABLE QVariant translateEx(const QString& text, const QString& from,
                                     const QString& to) const;
    // Compat: toHindi=true English->Hindi, false Hindi->English.
    Q_INVOKABLE QVariant translate(const QString& text, bool toHindi) const;
    // Autocomplete: dictionary entries starting with prefix, in `lang`.
    // Returns [{word, gloss, roman}] (max 8).
    Q_INVOKABLE QVariant suggest(const QString& prefix, const QString& lang) const;
    // Did-you-mean fixes for one unknown word: dictionary entries
    // within a small Damerau edit distance (transpositions count
    // once), plus phrases typed as one compound word ("thankyou"
    // -> "thank you"). Returns [{word, gloss, roman, distance}]
    // (max 3, best first). Empty for known words, words under 4
    // characters, and anything with no close dictionary entry —
    // a correction is only ever offered, never applied or guessed.
    // Romanised hi/mr input is matched against romanised forms;
    // Devanagari input against Devanagari forms. translateEx also
    // attaches this list as "suggestions" on each unknown word.
    Q_INVOKABLE QVariant corrections(const QString& word,
                                     const QString& lang) const;
    // Dictionary browser search: substring match across every
    // field the dictionary actually stores (English, Hindi,
    // Marathi, and both romanisations), so an entry can be found
    // by meaning in any of the three languages — not only by
    // typing it into the source pane. Ranked exact, then prefix,
    // then word-prefix inside a phrase, then substring; ties by
    // shorter English form, then dictionary order. Returns
    // [{en, hi, mr, roman, mrRoman, matched}] (max 24), where
    // matched names the field that matched ("en"/"hi"/"mr"/
    // "roman"/"mrRoman"). Empty query returns nothing (the UI
    // shows a hint instead of dumping all entries); no match
    // returns nothing — entries are never invented.
    Q_INVOKABLE QVariant searchDictionary(const QString& query) const;
    Q_INVOKABLE QStringList phrasebook() const;
    // Phrasebook grouped for browsing: [{category, phrases}].
    // Every phrase is a real dictionary entry (the harness
    // checks each one translates fully known en->hi and en->mr).
    Q_INVOKABLE QVariant phrasebookCategories() const;
    QString savedFromLang() const { return m_savedFrom; }
    QString savedToLang() const { return m_savedTo; }
    QVariantList recentPairs() const { return m_recentPairs; }
    // Remember a language pair (validated: en/hi/mr, distinct).
    // Also moves the pair to the front of recentPairs.
    Q_INVOKABLE bool setLanguagePair(const QString& from,
                                     const QString& to);
    // Heuristic language guess for typed/pasted text, from
    // script plus dictionary hits and characteristic function
    // words (है/नहीं vs आहे/नाही, hai/nahin vs aahe/naahi).
    // Returns {lang, script, score, runnerUp, confident};
    // lang is "" when nothing recognisable is present or the
    // top two tie (e.g. bare "namaste" is Hindi and Marathi).
    // A guess is only ever offered in the UI, never auto-applied.
    Q_INVOKABLE QVariant detectLanguage(const QString& text) const;
    // Spoken form of an integer the dictionary honestly knows:
    // exact table 0-99 plus hundred/thousand/lakh/crore/arab,
    // composed from those exact parts (दो सौ पचास, दोनशे
    // पन्नास); English composes on the thousand/million scale.
    // Returns {value, word, roman, known}; known is false
    // outside the composed range — no form is invented.
    Q_INVOKABLE QVariant numberWord(qint64 value,
                                    const QString& lang) const;
    // Plain-text share block ("English: ...\nHindi: ...",
    // roman line only when known). Empty when either side is.
    Q_INVOKABLE QString shareText(const QString& source,
                                  const QString& target,
                                  const QString& from,
                                  const QString& to,
                                  const QString& roman) const;
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void clearFavourites();
    Q_INVOKABLE void recordHistory(const QString& source, const QString& target,
                                   const QString& from, const QString& to);
    Q_INVOKABLE void clearHistory();
    Q_INVOKABLE void removeHistory(int index);
    Q_INVOKABLE bool toggleFavourite(const QString& source, const QString& target,
                                     const QString& from, const QString& to);
    Q_INVOKABLE void removeFavourite(int index);
    Q_INVOKABLE bool copyText(const QString& text);
    Q_INVOKABLE QString clipboardText() const;
    QVariantList glossary() const { return m_glossary; }
    int glossaryCount() const { return int(m_glossary.size()); }
    bool clipboardWatch() const { return m_clipboardWatch; }
    Q_INVOKABLE void setClipboardWatch(bool on);
    // Add or replace (same English headword, case-insensitive) a
    // glossary entry. English plus Hindi or Marathi is required;
    // a missing Marathi form falls back to the Hindi form, as in
    // the bundled dictionary. Returns false on invalid input.
    Q_INVOKABLE bool addGlossaryEntry(const QString& en,
                                      const QString& hi,
                                      const QString& roman,
                                      const QString& mr,
                                      const QString& mrRoman);
    Q_INVOKABLE void removeGlossaryEntry(int index);
    Q_INVOKABLE void clearGlossary();
    // Glossary as tab-separated text (en, hi, roman, mr, mrRoman),
    // one entry per line; import accepts that shape, comma rows,
    // and "english = hindi" lines, skipping blanks/comments and
    // reporting {added, skipped}. Existing headwords are replaced.
    Q_INVOKABLE QString exportGlossary() const;
    // Returns {added, updated, skipped, duplicates, problems}
    // where problems lists {line, reason} for skipped or
    // duplicated rows (no-separator / missing-english /
    // missing-meaning / duplicate-in-file), capped at 20.
    Q_INVOKABLE QVariant importGlossary(const QString& text);
    // Glossary health notes [{en, kind, detail}]: entries
    // overriding a bundled headword, and headwords sharing one
    // Hindi/Marathi gloss. Notes only; nothing is changed.
    Q_INVOKABLE QVariant glossaryIssues() const;
    // History/favourites ("history"/"favourites") as a readable
    // text block for export; empty string for an empty list.
    Q_INVOKABLE QString exportList(const QString& kind,
                                   const QString& format = QStringLiteral("text")) const;
    // Plain-text file import/export for the dialogs. Reads cap at
    // 256 KiB and refuse binary (NUL) content; failures set error
    // and return {ok:false}. Writes report success honestly.
    Q_INVOKABLE QVariant readTextFile(const QString& pathOrUrl);
    Q_INVOKABLE bool writeTextFile(const QString& pathOrUrl,
                                   const QString& content);
    // Spaced-repetition flashcards over the favourites (Leitner
    // boxes 0-5, persisted per favourite). Queue is due-first;
    // grading known promotes a box (1/3/7/14/30 days), unknown
    // returns to box 0 due in 10 minutes.
    Q_INVOKABLE QVariant flashcardQueue();
    Q_INVOKABLE QVariant gradeFlashcard(const QString& source,
                                        const QString& from,
                                        const QString& to, bool known);
    Q_INVOKABLE QVariant flashcardStats() const;
    // Ordinal spoken form (first/पहला/पहिला): stored Hindi/
    // Marathi 1-30, tens, 100, 1000; English composes beyond.
    // Decimal/fraction/time/date/unit spoken
    // forms compose only from forms the dictionary knows and
    // return {word, roman, known} with known=false otherwise.
    Q_INVOKABLE QVariant ordinalWord(qint64 value,
                                     const QString& lang) const;
    Q_INVOKABLE QVariant decimalWord(const QString& text,
                                     const QString& lang) const;
    Q_INVOKABLE QVariant fractionWord(const QString& text,
                                      const QString& lang) const;
    Q_INVOKABLE QVariant timeWord(const QString& text,
                                  const QString& lang) const;
    Q_INVOKABLE QVariant dateWord(const QString& text,
                                  const QString& lang) const;
    Q_INVOKABLE QVariant unitWord(const QString& text,
                                  const QString& lang) const;
    // Stored pronunciation (IPA) for English headwords the
    // dictionary actually lists one for; "" otherwise — never
    // generated. Example sentence for common headwords, or an
    // empty map. Alternatives: other headwords sharing the same
    // gloss (hello/hi), dictionary-only.
    // Both other languages at once: [{lang, result, roman,
    // known, total}] for the two languages that are not `from`.
    Q_INVOKABLE QVariant translateAll(const QString& text,
                                      const QString& from) const;
    // Deterministic word of the day (same all day, from stored
    // single-word entries) and a seeded random entry for
    // practice; both return {en,hi,mr,roman,mrRoman,ipa}.
    Q_INVOKABLE QVariant wordOfDay() const;
    Q_INVOKABLE QVariant randomEntry(qint64 seed) const;
    // Unknown words in `text` for `from`, deduplicated with
    // counts and did-you-mean fixes: [{word,count,suggestions}].
    Q_INVOKABLE QVariant unknownWords(const QString& text,
                                      const QString& from) const;
    // {characters, words, sentences, lines} for the source pane.
    Q_INVOKABLE QVariant textStats(const QString& text) const;
    // {entries, phrases, distinctMarathi, glossary} — what the
    // dictionary browser header reports, counted not claimed.
    Q_INVOKABLE QVariant dictionaryStats() const;
    // Sidebar search in the backend: rows carry origIndex so a
    // filtered remove still removes the right entry.
    Q_INVOKABLE QVariant searchList(const QString& kind,
                                    const QString& query) const;
    // Import a list previously written by exportList (text
    // blocks or TSV). Returns {added, skipped}; existing
    // source+pair rows are not duplicated.
    Q_INVOKABLE QVariant importList(const QString& kind,
                                    const QString& text);
    // Restore the history/favourites snapshot taken by the last
    // clear. Returns false when there is nothing to restore.
    Q_INVOKABLE bool undoClear();
    bool canUndoClear() const { return !m_undoKind.isEmpty(); }
    int paneFontSize() const { return m_paneFontSize; }
    Q_INVOKABLE void setPaneFontSize(int size);
    // Flashcard grading with a middle "hard" grade (quality
    // 0 unknown / 1 hard / 2 known) and a full progress reset.
    Q_INVOKABLE QVariant gradeFlashcardQuality(
        const QString& source, const QString& from,
        const QString& to, int quality);
    Q_INVOKABLE void resetFlashcards();
    Q_INVOKABLE QString ipaFor(const QString& word) const;
    Q_INVOKABLE QVariant exampleFor(const QString& word) const;
    Q_INVOKABLE QVariant alternativesFor(const QString& word,
                                         const QString& lang) const;
    // Stored grammar tables: verb forms (base/past/participle/
    // -ing/third) and adjective comparative/superlative for
    // listed words only, with the dictionary gloss of the base.
    // A past form resolves to its base (went -> go); anything
    // unlisted returns {known:false} — forms are never generated.
    Q_INVOKABLE QVariant verbForms(const QString& word) const;
    Q_INVOKABLE QVariant adjectiveForms(const QString& word) const;
    // Stored antonym pair for an English word ({known, word,
    // antonym, hi, roman, mr, mrRoman} — the antonym's own
    // gloss) and stored synonym group members
    // ([{en,hi,roman,mr,mrRoman}]). Hand-listed pairs/groups
    // only; unlisted words return known=false / empty.
    Q_INVOKABLE QVariant antonymFor(const QString& word) const;
    Q_INVOKABLE QVariant synonymsFor(const QString& word) const;
    // Reverse quiz question: stored Hindi/Marathi gloss as
    // prompt, four English options with exactly one correct
    // (distractors have a different gloss in that language).
    // Deterministic per seed. {prompt, roman, lang, options,
    // answer, en, hi, mr}; empty map for other languages.
    Q_INVOKABLE QVariant quizQuestion(qint64 seed,
                                      const QString& lang) const;
    // Possessive pronouns (my/mine/your/yours/his/hers/ours/
    // theirs) from stored entries: [{en,hi,roman,mr,mrRoman}].
    Q_INVOKABLE QVariant possessiveTable() const;
    // Negation helper: detects stored negation markers in the
    // source (not/no/never/n't, नहीं/मत, नाही/नको) and lists the
    // target language's stored negation words. The sentence is
    // never rewritten — dictionary lookup stays word by word.
    Q_INVOKABLE QVariant negationInfo(const QString& text,
                                      const QString& from,
                                      const QString& to) const;
    // Flashcards as TSV (source, target, from, to, box, due ISO,
    // seen, known, hard) for export.
    Q_INVOKABLE QString exportFlashcards() const;
    // Convert ASCII digits to Devanagari digits (०-९) or back;
    // every other character is untouched.
    Q_INVOKABLE QString convertDigits(const QString& text,
                                      bool toDevanagari) const;
    bool speechAvailable() const;
    bool speaking() const;
    QString speakingSide() const { return m_speakingSide; }
    // Speak `text` in `lang` ("en"/"hi"/"mr") for pane `side`
    // ("source"/"target"), replacing any current utterance.
    // Returns false (and sets error) when there is nothing to say
    // or no speech tool is installed.
    Q_INVOKABLE bool speak(const QString& text, const QString& lang,
                           const QString& side);
    Q_INVOKABLE void stopSpeaking();
    bool ocrAvailable() const;
    bool ocrBusy() const;
    // Read text from a still image (plain path or file:// URL,
    // as the file dialog and drag-and-drop hand over) in `lang`
    // ("en"/"hi"/"mr"), replacing any read already running.
    // Asynchronous: ocrFinished(text, lang) fires with the
    // cleaned text on success; every failure sets error and
    // fires nothing, leaving the source pane untouched.
    // Returns false when the read cannot even start (missing
    // file, unsupported format, no OCR tool installed).
    Q_INVOKABLE bool recognizeImage(const QString& pathOrUrl,
                                    const QString& lang);
    Q_INVOKABLE void cancelOcr();
    bool dictationAvailable() const;
    QString dictationState() const { return m_dictationState; }
    // Start recording the microphone for dictation in `lang`
    // ("en"/"hi"/"mr"). Recording stops on stopDictation()
    // (which transcribes), cancelDictation() (which discards),
    // or automatically after GlassDictation::kMaxRecordingMs.
    // Asynchronous: dictationFinished(text, lang) fires with
    // the cleaned transcript on success; every failure sets
    // error and fires nothing, leaving the source pane
    // untouched. Returns false when recording cannot even
    // start (already dictating, or a missing piece, named).
    Q_INVOKABLE bool startDictation(const QString& lang);
    // Stop recording and transcribe what was captured. No-op
    // unless recording.
    Q_INVOKABLE void stopDictation();
    // Discard the recording, or abandon a transcription in
    // flight. No text is inserted either way.
    Q_INVOKABLE void cancelDictation();
    // Dev-only: true when GLASS_DEMO_SEED is set, so screenshot QA
    // seeds a representative example instead of an empty window.
    // Full language catalog for the searchable dropdowns
    // ([{code,name,native,offline}], src/languages.*). Only
    // English/Hindi/Marathi are offline (bundled dictionary);
    // every other pair is translated by the online service and
    // labelled as such in the UI. Source may also be "auto"
    // (detect language, online only).
    Q_INVOKABLE QVariant languages() const;
    Q_INVOKABLE QVariant searchLanguages(const QString& query) const;
    Q_INVOKABLE QString languageName(const QString& code) const;
    Q_INVOKABLE QString languageNative(const QString& code) const;
    Q_INVOKABLE bool isOfflineLang(const QString& code) const;
    bool onlineBusy() const { return m_onlineReply != nullptr; }
    // Translate `text` from `from` ("auto" detects) to `to` via
    // the online service. Asynchronous: onlineFinished(result,
    // detected, from, to) on success, onlineFailed(message,
    // from, to) on any failure (no network, service error,
    // unreadable reply) — a result is never invented. A new
    // request replaces one in flight. Text over 2000 characters
    // is refused up front (service request limit), not truncated.
    Q_INVOKABLE bool translateOnline(const QString& text,
                                     const QString& from,
                                     const QString& to);
    Q_INVOKABLE void cancelOnline();
    Q_INVOKABLE bool screenshotDemo() const { return !qgetenv("GLASS_DEMO_SEED").isEmpty(); }
    Q_INVOKABLE bool screenshotMode() const { return glassScreenshotHookArmed(); } // batch481
signals:
    void changed();
    void onlineChanged();
    void onlineFinished(const QString& result,
                        const QString& detected,
                        const QString& from, const QString& to);
    void onlineFailed(const QString& message,
                      const QString& from, const QString& to);
    void speechChanged();
    void ocrChanged();
    void dictationChanged();
    // Image text read successfully, in `lang` ("en"/"hi"/"mr").
    void ocrFinished(const QString& text, const QString& lang);
    // Speech transcribed successfully, in `lang` ("en"/"hi"/"mr").
    void dictationFinished(const QString& text, const QString& lang);
    // New clipboard text from another app, only while the
    // clipboard watch is on and never for our own copies.
    void clipboardTextChanged(const QString& text);
private:
    void save() const;
    // Kill the current speech process, if any. `tellTool` also
    // sends spd-say its own stop command (-S), owned and
    // awaited: an unconfirmed stop lands in error (queued
    // speech may continue) instead of reading as stopped.
    // Skipped when a replacement utterance is about to start,
    // so the stop cannot land on the new message.
    void endSpeech(bool tellTool);
    // Start candidate `index` of `tools` (trusted speech tools in
    // preference order) for one utterance; on FailedToStart the
    // next candidate is tried, so a present-but-broken spd-say
    // does not silence Listen while espeak works.
    void startSpeechAttempt(const QString& text,
                            const QString& lang,
                            const QString& side,
                            const QStringList& tools, int index);
    QString m_error;
    QVariantList m_history;     // {source,target,from,to}, newest first
    QVariantList m_favourites;  // same shape
    QString m_savedFrom = QStringLiteral("en");
    QString m_savedTo = QStringLiteral("hi");
    QVariantList m_recentPairs; // {from,to}, newest first
    QVariantList m_glossary;    // {en,hi,roman,mr,mrRoman,at}
    bool m_clipboardWatch = false;
    int m_paneFontSize = 20;
    QString m_undoKind;         // "history"/"favourites"/""
    QVariantList m_undoSnapshot;
    QString m_lastCopied;       // suppress watch echo of own copies
    QString m_lastClipboard;    // last text the watch reported
    QVariantMap m_flashcards;   // key -> {box,due,seen,known}
    int m_flashStreak = 0;      // consecutive grading days
    int m_flashBestStreak = 0;
    QString m_flashLastDay;     // ISO date of last grade
    QNetworkAccessManager* m_net = nullptr;
    QNetworkReply* m_onlineReply = nullptr;
    QString m_onlineFrom, m_onlineTo;
    QProcess* m_speech = nullptr;
    QString m_speechTool;       // executable path of m_speech
    QString m_speakingSide;
    bool m_speechStopping = false; // our kill, not a tool failure
    QProcess* m_ocr = nullptr;
    QTimer* m_ocrTimeout = nullptr; // hung-tesseract watchdog
    // Dictation: one process at a time (recorder, then
    // recogniser), one temp wav, deleted on every exit path.
    QProcess* m_dictation = nullptr;
    QTimer* m_dictationCap = nullptr;
    QTimer* m_dictationTimeout = nullptr; // hung-whisper watchdog
    QString m_dictationState = QStringLiteral("idle");
    QString m_dictationLang;
    QString m_dictationWav;
    bool m_dictationStopping = false; // our stop, then transcribe
    void noteFlashGrade(); // streak bookkeeping, once per day
    void setDictationState(const QString& state);
    void endDictation(const QString& error); // idle + cleanup
    void transcribeDictation();
};
