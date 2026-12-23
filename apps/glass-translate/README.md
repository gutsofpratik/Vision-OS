# glass-translate — Translate (deepened, Apps A round)

macOS-first: unified toolbar + traffic lights, 13px chrome density,
glass chrome via `glass-ui`, original icon (owned by icon team).

- **Offline dictionary**: 958 hand-authored entries (words + phrases)
  across English / Hindi / Marathi. Longest-phrase matching first
  ("good morning", "how are you", "i do not understand"), then word by
  word. This is dictionary lookup, **not** sentence machine translation —
  grammar/word order is never rearranged and the UI says so.
- **Romanisation** stored per entry (Hindi + Marathi where it differs),
  shown under the translation with its own copy button.
- **Unknown words** marked `[?word]` and highlighted, never guessed;
  coverage pill ("All N known" / "x of y known"). Numbers pass through.
- Hindi/Marathi input also accepts romanised typing (namaste, dhanyavaad).
- Swap languages (translation becomes the new source), copy, paste,
  clear, character count, "did you mean" suggestions while typing,
  phrasebook chips.
- **Listen**: speaker buttons speak the source or the translation
  via the system speech tool (spd-say / espeak), language passed
  through; missing tool or failure is stated, never faked.
- **From image (OCR)**: pick a still image (File ▸ Translate
  Image…, Ctrl+O, source-pane button) or drop one on the source
  pane; the system tesseract reads it in the source language
  (eng/hin/mar data) into the source pane for translation.
  Missing tool/data or a text-free image is stated and never
  wipes typed text. Live camera capture is not included.
- **Dictate**: "Dictate…" on the source pane (Edit ▸ Dictate,
  Ctrl+Shift+D) records the microphone with pw-record and
  transcribes on-device with whisper-cli + a ggml model — the
  same tools and model locations as shell dictation — appending
  to the source pane in the source language. Missing recorder,
  recogniser or model, an English-only model asked for
  Hindi/Marathi, or a silent recording is stated and never
  wipes typed text; recording stops by itself after a minute
  and the temp audio is deleted after transcription.
- **History + favourites** sidebar, click to restore, per-entry delete,
  clear history; both persist in QSettings (local only). No network.

Build order: `glass-ui` first, then this package
(`packaging/glass-translate/PKGBUILD`).

Polish (2026-12-18, apps8 team5): swap disc half-turn spin, chip
hover/press, suggestions expand/fade, result crossfade on language
change, history/favourites list transitions, exact pane-header
alignment (no magic spacer). Compile + qmllint 0; screenshots
`apps8/team5/translate-{dark,light}.png` (GLASS_DEMO_SEED).
Team 3 audit (2026-12-18): minimum window 820x540. Still missing:
only English/Hindi/Marathi dictionary (354 entries), no sentence
MT, no speech, no camera/OCR translation.

Contractions + derived forms (Dec 19, 2026): English
contractions expand before lookup (don't → do not, where's →
where is), so "I don't understand" reaches its phrase; 22
function words added (do/not/can/is/am/are/was/were/me/us/them/
him/her/to/in/on/for/with/from/at/it/will). Derived forms
(books, stories, reading, running, slowly, bigger) match via a
root word the dictionary actually contains, are underlined in
the result and counted separately in the coverage pill ("via
root word") — the gloss is the root's, no Hindi/Marathi
inflection is invented, and ss-endings are never stripped.
English output capitalises every sentence start, and leading
quotes/brackets are preserved. Harness:
tests/run-translate-test.sh (17 checks). Still missing: sentence
MT, speech, camera/OCR.

Listen / spoken output (Dec 19, 2026, app-depth chunk): the
"no speech" gap is closed for output. Speaker buttons on both
panes (and View ▸ Listen to Source / Translation / Stop
Speaking) speak through the system speech tool the rest of
Vision OS already uses — speech-dispatcher's `spd-say` first
(it ships in the profile), then `espeak-ng` / `espeak` — with
the pane's language passed to the tool (`-l hi` / `-v mr`).
Pure core in `src/speech.*`: unknown-word markers are spoken as
the typed word ("[?dost]" → "dost", never a guessed gloss),
whitespace folds, one utterance caps at 500 chars on a word
boundary. The backend owns the speech process (`spd-say -w`, so
process lifetime is the utterance): the speaking pane's button
becomes Stop, tapping the other pane replaces the utterance,
Stop kills the process and sends `spd-say -S`. No tool
installed, a tool that fails to start, or a nonzero exit all
surface in a red error line under the panes — no fake speaking
state; the footer states whether a speech tool is present and
that Hindi/Marathi need a matching voice in it (no voice is
bundled or invented). Harness: tests/run-translate-test.sh now
45 checks (core flags/sanitising/cap plus backend process
handling against a fake `spd-say` on PATH: args, speaking
lifecycle, stop, replace, failure code, no-tool refusal).
Verified here: harness 45/45 built against archroot Qt 6.12 and
run via its loader, qmllint non-`unqualified` warnings identical
to HEAD (the +28 are the pre-existing unqualified-`Translator`
class, module not built locally). Still needs a session with a
real speech tool + Hindi/Marathi voice to verify live audio.
Still missing: sentence MT, dictation/speech input, camera/OCR.

Keyboard/a11y (Dec 19, 2026): the swap disc and history/favourite
rows were mouse-only, chips missed keypad Enter and Accessible
press, and the row remove button was hover-only yet Tabbable while
invisible. Swap and rows now Tab with focus rings,
Space/Return/keypad-Enter activate, Up/Down walk the list, Delete
removes the focused entry, the remove button shows on row/button
focus with a "Remove <source>" label, and chips/swap/rows all take
Accessible press through the same handlers as click. Verified:
harness 45 checks, full build clean, qmllint only the pre-existing
unqualified-Translator class, 5 s offscreen smoke clean. Live
keyboard traversal in a real session still owed.

Did-you-mean corrections (Dec 19, 2026): a mistyped word was
marked `[?word]` with no recovery — prefix suggestions cannot
catch transpositions or compounds. Unknown words now carry up
to 3 dictionary-only fixes (`corrections()` in the backend,
`suggestions` on each unknown word from `translateEx`): Damerau
edit distance (freind → friend, helllo → hello), phrases typed
as one word (thankyou → thank you), romanised Hindi/Marathi
typos matched against romanised forms (namastee → namaste) and
Devanagari typos against Devanagari forms. Guards: words under
4 characters get nothing (the article "the" is never
"corrected" to "she"), first letter must match or be the
transposed pair, distance cap 1 up to 5 characters / 2 beyond,
known and derived forms get none. The UI shows "Unknown — did
you mean" chips (mistyped → fix · gloss); tapping one replaces
that token in place, keeping edge punctuation and initial
capital. Nothing is auto-corrected — the word stays marked
unknown until the user picks a fix. Harness:
tests/run-translate-test.sh now 56 checks. Still missing:
sentence MT, dictation/speech input, camera/OCR.

Image OCR (Dec 19, 2026): the OCR half of the camera/OCR gap
is closed for still images; live camera capture is not.
"From image…" on the source pane (also File ▸ Translate
Image…, Ctrl+O), or dropping an image file on the source pane
(accent ring while dragging), reads it through the system
tesseract — the same delegate-to-system-tool pattern as
Listen — with the source language passed as its language data
(`-l eng` / `hin` / `mar`, `--psm 6` uniform block, text to
stdout). Pure core in `src/ocr.*`: supported-format check
(PNG/JPEG/WebP/BMP/TIFF/PNM family, refused up front by name
otherwise), dash-path guard, output cleaning (form feed and
carriage returns gone, space runs folded, blank lines
collapsed; wording never altered — misreads stay for the
dictionary to mark `[?word]` or offer did-you-mean fixes),
and missing-language-data detection from tesseract's stderr.
The backend owns the process like speech: `ocrBusy` is real,
the button becomes "Reading image… Cancel" while reading, a
second image replaces a running read, and success lands via
`ocrFinished(text, lang)` so the source picker follows the
language actually read. No tool installed, missing hin/mar
data (named, e.g. "no “mar” language data"), a text-free
image, a missing file, or a nonzero exit all surface in the
red error line and emit no text — typed input is never wiped
by a failed read; the footer states whether tesseract is
present and that Hindi/Marathi need their data installed (no
data is bundled or invented). Harness:
tests/run-translate-test.sh now 81 checks (core codes/formats/
command/cleaning/stderr parsing plus backend process handling
against a fake `tesseract` on PATH: file:// URLs, args,
cleaned delivery, text-free, missing-data naming, no-tool
refusal, cancel, replace). Still needs a session with real
tesseract + hin/mar data and a real sign/page image to verify
live recognition quality. Still missing: sentence MT,
dictation/speech input, live camera capture.

Dictation / speech input (Dec 19, 2026): the dictation half of
the speech gap is closed; live camera capture and sentence MT
are not. "Dictate…" on the source pane (also Edit ▸ Dictate,
Ctrl+Shift+D) records the default microphone through
PipeWire's pw-record at 16 kHz mono and transcribes it
on-device with whisper.cpp's whisper-cli — the same delegate
tools and ggml model locations shell dictation already uses
(GLASS_DICTATION_MODEL, ~/.local/share/whisper,
/usr/share/whisper.cpp, /usr/share/whisper; multilingual
models preferred over English-only ones in the same
directory), with the source language passed as `-l en/hi/mr`.
The button label is the real backend state (Dictate… →
Listening… Stop → Transcribing… Cancel): stopping transcribes,
tapping while transcribing cancels, recording stops by itself
after 60 s and transcribes what it has, and the transcript is
appended to the source pane (typed text is kept, unlike OCR
which replaces). Pure core in `src/dictation.*`: language
codes, English-only model detection (ggml-*.en*.bin cannot
serve Hindi/Marathi and is refused by name before recording,
not after), model candidate ordering, recorder/recogniser
commands, and transcript cleaning (whisper's [BLANK_AUDIO] /
[MUSIC] / (silence) annotations gone, bracketed speech kept,
wording never altered — misheard words stay for the
dictionary to mark `[?word]` or offer did-you-mean fixes).
The backend owns both processes like speech/OCR and deletes
the temp wav on every exit path. No recorder, recogniser or
model (each missing piece named), a recorder that dies on its
own (no microphone), a silent recording, or a nonzero
whisper-cli exit all surface in the red error line and insert
nothing; the footer states whether dictation is available and
that Hindi/Marathi need a multilingual model (no model is
bundled or downloaded). Harness: tests/run-translate-test.sh
now 117 checks (core codes/model fit/ordering/commands/
cleaning plus backend process handling against fake
pw-record/whisper-cli on PATH
and a fake ggml model under the throwaway HOME: missing
pieces named, English-only refusal, args, cleaned delivery,
multilingual preference, silence, recogniser failure, cancel
recording, cancel transcribing, dead recorder, temp wav
deleted). Still needs a session with a real microphone,
pw-record, whisper-cli and a multilingual model to verify
live recognition quality for Hindi/Marathi. Still missing:
sentence MT, live camera capture.

Dictionary browser + icon/layout audit (Dec 19, 2026): the
354 entries were only reachable by typing into the source pane
or the 10 phrasebook chips. A Dictionary section now searches
every stored field — English, Hindi, Marathi and both
romanisations (`searchDictionary()` in the backend) — ranked
exact, then prefix, then word-prefix inside a phrase, then
substring, capped at 24, empty query showing a hint instead of
dumping the dictionary; tapping a result (keyboard and
Accessible press via the shared Chip) loads it as an English
source, and a no-match query says so instead of inventing an
entry. Broken-icon audit fixes within this app: Paste was the
copy glyph (the opposite action; GlassIcon has no clipboard
glyph) and is now a labelled button, Listen-stop was the mute
glyph and is now pause, the swap disc wore the translate globe
and now wears shuffle (crossing arrows) with a soft shadow,
hover wash and an accent focus ring outside the disc instead
of a white border, Favourite's label now states remove when
already favourited, and the error line carries a warning
glyph. Layout: the two language segmented pickers (284px
minimum each) overlapped the swap disc at the 820px minimum
window and are now capped to half the bar; the panes were a
fixed 258px and clipped wrapped action buttons at narrow
widths, so pane height now follows content. Chip and swap
press scale respect Reduce Motion. Metainfo/desktop no longer
claim English–Hindi-only or skeleton, and metainfo carries the
stock icon the audit asked for. Still missing: sentence MT,
live camera capture; the hicolor tile/PNG deletion and the
MacTahoe alias category are icon-team/systemic, not done here.
Harness: tests/run-translate-test.sh now 127 checks (10 new
dictionary-search checks: empty/no-match, exact English,
romanised Hindi/Marathi, Devanagari Hindi/Marathi, exact over
word-prefix, 24 cap, gloss fields) — PASS 127/127 here;
qmllint shows no syntax errors, only the unresolved-GlassUI
class present at HEAD when the module is not built locally.
Live keyboard traversal and narrow-window layout in a real
session still owed.

Depth batch (Dec 19, 2026): the previous dictionary-browser
commit had accidentally deleted the whole source-pane body
(input, clear, character count, Dictate/From-image buttons and
the image DropArea) while leaving every reference to `input` in
place — the window could not load. That body is restored, with
copy-source, word count, source romanisation and a dismissible
error line. On top of it: dictionary 354 → 422 entries (months,
13–19 and the remaining tens, travel/emergency/food/time
phrases, everyday words; phrase matching now reaches six-word
phrases like "can you help me"); categorised phrasebook
(Everyday/Travel/Emergency/Food/Time, every phrase a real entry,
harness-checked en→hi and en→mr); language-pair persistence
with a recent-pairs row (QSettings, validated, max 5);
heuristic language detection from script + dictionary hits +
characteristic function words (है/नहीं vs आहे/नाही, romanised
too) offered as a chip and never auto-applied — bare "namaste"
is honestly ambiguous and guesses nothing; spoken number forms
for digit tokens (exact 0–20/tens table plus hundred/thousand
compounds, दोनशे fused Marathi hundreds; 25 and friends return
unknown rather than an invented form, and the digit in the
result never changes); time/date/money/percent tokens
(5:30, 19/12/2026, ₹500, 50%) pass through known; Devanagari
danda and curly quotes are edge punctuation; hyphenated
compounds gloss per part only when every part is known;
possessives match via root (friend's → friend); there's/here's/
who's and will-contractions expand; English "I" capitalises
mid-sentence; word-by-word breakdown chips (tap copies the
gloss, unknown labelled); copy-both share block with roman
line; history dedupes to the top with timestamps (old entries
show no date), favourites timestamped/capped/clearable with
confirm, both sidebar lists searchable (removing a filtered
row removes the right entry); suggestions deduped and
shortest-first; dictionary search matches compound queries
(thankyou → thank you); shortcuts Ctrl+Shift+C/F/L/Backspace
plus Edit-menu entries. Still missing: sentence MT, live
camera capture; detection is a dictionary heuristic, not a
language model, and number forms stop where the table does.
Harness: tests/run-translate-test.sh now 172 checks (45 new:
dictionary/phrasebook completeness, detection incl. ambiguity,
number forms and refusals, numeric tokens, danda/curly-quote
punctuation, hyphen/possessive/contraction handling, source
romanisation, share block, pair persistence across instances,
history dedupe/timestamps, favourites clear, suggestion
dedupe/order, compound dictionary search, error dismiss) —
PASS 172/172 here; qmllint parses (HEAD failed with a syntax
error from the deleted pane) with only the unresolved-module
warning class present when GlassUI is not built locally.
Live window/keyboard traversal in a real session still owed.

Depth batch 2 (Dec 19, 2026): dictionary 422 → 594 entries
(school/office, health, travel, food, home, digital, nature,
work, verbs, adjectives, everyday phrases; rupee/dollar/euro/
pound/percent/kilogram/kilometre/litre) and four new phrasebook
categories (School/Health/Shopping/Digital, nine total, every
phrase harness-checked en→hi and en→mr). Romanised spelling
variants resolve (dhanyavad, shukriya, namaskar, kripya).
**My glossary**: personal entries (add/edit/delete/clear,
persisted, max 500) override the bundled dictionary in
translation, suggestions and dictionary search, flagged
"my glossary"; TSV/CSV/"english = hindi" import and TSV export
through file dialogs. **Import text** from a plain-text file
(256 KiB cap, binary refused, failures named, typed text kept
on failure) and **export history/favourites/glossary** to a
chosen file. **Clipboard watch** (off by default, persisted):
text copied in other apps loads as the source; Translate's own
copies never retrigger it. **Flashcards**: Leitner spaced
repetition over favourites (boxes 0–5, due-first queue,
known promotes 1/3/7/14/30 days, unknown returns in 10
minutes, progress persisted and pruned with favourites).
Spoken forms extended: lakh/crore compounds, exact English
compounds (twenty-five, two hundred fifty — Hindi/Marathi
21–99 stay unknown, irregular), ordinals 1–10 with suffix
validation (1st/3rd, "2st" refused), decimals (three point
five / तीन दशमलव पाँच), fractions (half/quarter/three
quarters/thirds), clock times (5:30 → पाँच बजकर तीस मिनट,
am/pm stored words), dates (19/12/2026 and ISO, month name
from the dictionary), money (₹500), percents and attached
units (5kg, 10km, 37°c) — all composing only from stored
forms and refusing the rest. Detection v2: English/Hindi/
Marathi stopword scoring, confidence percentage, margin and
per-language candidates; ties still guess nothing and the chip
shows the confidence. Stored IPA for 57 common English
headwords, stored example sentences for 20 headwords (tap to
translate), and same-gloss alternatives (hello/hi) in the
word breakdown and dictionary search — none generated.
Shortcuts: Ctrl+Shift+V paste, Ctrl+1/2/3 source language,
Alt+1/2/3 target, Ctrl+Shift+H history, Ctrl+Shift+K
flashcards, Ctrl+Shift+G glossary, Ctrl+Shift+I import text,
Ctrl+E export favourites; matching File/Edit/View menu entries;
coverage pill and detection/flashcard/glossary controls carry
Accessible names/descriptions. Still missing: sentence MT,
live camera capture; detection is a dictionary heuristic, not
a language model; Hindi/Marathi number forms stop where the
table does; IPA/examples cover listed headwords only.
Harness: tests/run-translate-test.sh now 213 checks (41 new:
dictionary/variants, glossary precedence/validation/
suggest/search/import-export/remove, lakh-crore/English
compounds, ordinal/decimal/fraction/time/date/unit/money
spoken forms and refusals, detection confidence/tie/stopwords,
IPA/example/alternatives, list export, file IO round trip +
missing/binary refusal, flashcard stats/queue/grading,
clipboard watch external/own/off).

Depth batch 3 (Dec 19, 2026): dictionary 594 → 717 entries
(modal/function words had/has/could/should/would/must, colours,
animals, home and everyday adjectives/adverbs, place names)
and two new phrasebook categories (Home/Work, eleven total,
every phrase harness-checked en→hi and en→mr). Contractions
hadn't/hasn't/haven't/didn't/doesn't/couldn't/shouldn't/
wouldn't/mustn't/let's expand; derived stems gain -ness
(happiness → happy), -ful/-less (careful/careless → care),
-able (readable → read) and plural possessives (friends').
**Line breaks survive translation** (each line looked up on
its own, results rejoin with the same breaks). Devanagari
digits (५००) read as numbers with the typed glyphs kept in
the result; negative numbers (-5 → ऋण पाँच / वजा पाच, only
when the rest is in the table), ranges (5-10 → पाँच से दस),
decimal percents (12.5%) and Indian comma grouping
(1,00,000 → लाख) compose spoken forms the same honest way.
Units gain h/min/sec and °f; fractions gain डेढ़/ढाई
(3/2, 5/2); ordinals extend 1–20. URLs, emails, @mentions
and #hashtags pass through untouched, flagged passthrough,
never glossed; all-caps English output stays all-caps.
**Also in the third language** (`translateAll`): the other
target's translation shows under the panes, tap to switch.
**Word of the day** (deterministic from the date, stored
single-word entries only) plus a seeded shuffle-a-word for
practice. Unknown words are deduplicated with counts
(`unknownWords`) and tapping one prefills My glossary.
`textStats` (characters/words/sentences/lines) feeds the
source counter; `dictionaryStats` counts entries/phrases/
distinct-Marathi/IPA/examples for the Dictionary header —
counted, not claimed. Sidebar search moved into the backend
(`searchList`, origIndex preserved). History/favourites
export as TSV too and **import back** (`importList`, text
blocks or TSV, duplicates skipped and reported); glossary
import now reports added vs updated separately. Clearing
history/favourites is **undoable** (snapshot + Undo clear /
Ctrl+Z). Flashcards gain a **Hard** grade (same box, back
tomorrow) and reset-progress. Pane text size (14–28,
persisted, A−/A+ in Tools, View menu, Ctrl+=/Ctrl+-).
Detection gains characteristic words (यह/भी vs हे/आणि/मध्ये,
romanised too); autocomplete with no prefix hit falls back
to did-you-mean fixes flagged fuzzy. Stored IPA +23
headwords, stored examples +8. Still missing: sentence MT,
live camera capture; detection is a dictionary heuristic,
not a language model; Hindi/Marathi number forms stop where
the table does; IPA/examples cover listed headwords only.
Harness: tests/run-translate-test.sh now 259 checks (46 new:
dictionary/phrasebook growth, contractions, derived stems,
Devanagari digits/negative/range/decimal-percent/Indian
grouping, units/fractions/ordinals, passthrough, multiline,
caps, translateAll, word-of-day/random determinism, unknown
counts, text/dictionary stats, detection, fuzzy suggest,
glossary added/updated, TSV+text list round trip and
no-duplicate re-import, undo clear, pane font clamp/persist,
flashcard hard/reset).

Depth batch 4 (Dec 19, 2026): dictionary 717 → 839 entries
(possessive pronouns mine/yours/his/hers/ours/theirs, negation
words nothing/nobody/nowhere, question phrases, time-of-day
dawn/noon/midnight/tonight/this morning/last night, weather,
body, shapes, currency cash/coin/discount/salary/tax/loan,
travel/emergency phrases, common verbs) and three new
phrasebook categories (Questions/Weather/Body, fourteen total,
every phrase harness-checked en→hi and en→mr). **Numbers
21–99 are now exact stored forms** in Hindi and Marathi
(पच्चीस/पंचवीस, निन्यानवे/नव्व्याण्णव); beyond the table
(101, Hindi/Marathi 250) still returns unknown, and money
composes minor units (₹5.50 → पाँच रुपये पचास पैसे). Irregular
English forms match via root, marked derived (went→go,
better→good, feet→foot), plus -ier/-iest/-ily stems
(happier/happiest/happily→happy). **Stored grammar tables**:
verb forms (base/past/participle/-ing/third, 40 verbs) and
adjective comparative/superlative (22 adjectives) shown as
chips for a single English word, past forms resolving to
their base; unlisted words return nothing. **Negation
helper**: a source containing not/no/never/n't, नहीं/मत or
नाही/नको shows the target language's stored negation words —
the sentence is never rewritten. Possessive-pronoun table
API. Devanagari spelling folds: nukta (क़िताब→किताब),
explicit-nasal vs anusvara (हिन्दी→हिंदी), chandrabindu and
zero-width joiners match the stored entry (exact form wins,
stored form shown back); a danda glued to the next word
(नमस्ते।दोस्त) splits, becomes a full stop in English output
and capitalises the next word; Hindi/Marathi results get
danda punctuation spacing. Flashcards gain a **day streak**
(current + best, persisted, stale streaks report 0), review
count/accuracy/box distribution in stats, and **TSV export**
(Tools, Ctrl+Shift+E). `textStats` adds paragraphs,
characters-without-spaces and a reading-time estimate
(180 wpm, labelled ~ in the pane counter). Copy-result with
Devanagari digits from Tools. Still missing: sentence MT,
live camera capture; detection is a dictionary heuristic,
not a language model; number forms stop where the table
does; grammar tables cover listed words only. Harness:
tests/run-translate-test.sh now 283 checks (24 new:
dictionary/possessives, weather/question phrases, irregular
and -ier stems, verb/adjective tables and refusals,
negation en/mr/none, 14-category phrasebook completeness,
nukta/anusvara folds, glued danda, paise money, reading
stats, digit conversion, flashcard streak/stats/TSV/
persistence; the 25-is-unknown and 11-category checks were
updated for the exact number table and new categories) —
PASS 283/283 here; qmllint shows only the unresolved-GlassUI
module class present when the module is not built locally.
Live window/keyboard traversal in a real session still owed.

Depth batch 5 (Dec 19, 2026): dictionary 839 → 958 entries
(family relations incl. elder/younger siblings and
nephew/niece, body/health incl. ambulance and symptom phrases,
transport incl. fare/auto-rickshaw/seat phrases, bargaining,
school/office, directions, animals, food, everyday verbs and
adjectives) and four new phrasebook categories (Transport/
Bargaining/Family/Places, eighteen total, every phrase
harness-checked en→hi and en→mr). **Numbers compose** beyond
the exact table from stored parts only: Hindi/Marathi on the
Indian scale (दो सौ पचास, दोनशे पन्नास, एक लाख एक, अरब/अब्ज)
and English on the thousand/million scale; beyond the composed
range still refuses. Ordinals stored 21–30, the tens, 100 and
1000 (इक्कीसवाँ/एकविसावा, सौवाँ/शंभरावा), English composing
beyond. General fractions read the school way (तीन बटा सात,
तीन छेद सात, three sevenths; stored आधा/अर्धा forms still win,
zero denominator refused). Clock times use the idiomatic
forms for :15/:30/:45 (सवा पाँच बजे, साढ़े पाँच, डेढ़/ढाई बजे,
पौने छह; सव्वा/साडे/पावणे, दीड/अडीच वाजता; quarter/half past,
quarter to), other minutes keeping बजकर/वाजून. Negative
decimals and units compose (ऋण तीन दशमलव पाँच, वजा पाच डिग्री);
£ minor units are pence (पेंस), not cents. **Stored antonym
pairs (51) and synonym groups (15)** show as chips for a
single English word (tap to translate the opposite/similar
word); verb table 40 → 79 and adjective table 22 → 59, with
15 more irregular forms resolving via root (drove→drive,
understood→understand). Contractions i've/we've/they've and
he'll/she'll/it'll expand. **Reverse quiz** (Tools, View menu,
Ctrl+Shift+Q): a stored Hindi/Marathi gloss as prompt, four
stored English options with exactly one right answer
(distractors have a different gloss), deterministic per seed,
session score kept in the window. Glossary import now reports
added/updated/skipped plus duplicate rows in the file and the
first problems with line numbers and reasons, shown in the
glossary section; **glossary notes** flag entries overriding
a bundled headword and headwords sharing one gloss (notes
only, nothing changed). Flashcard stats carry the next review
time; dictionary stats count verb/adjective/antonym tables.
Stored IPA +27 headwords (107), stored examples +12 (40).
Detection gains characteristic past-tense words (गया/गई vs
गेला/गेली/पाहिजे). Still missing: sentence MT, live camera
capture; detection is a dictionary heuristic, not a language
model; Hindi/Marathi ordinals stop at the stored forms;
grammar/antonym/synonym tables cover listed words only.
Harness: tests/run-translate-test.sh now 315 checks
(32 new: dictionary/phrasebook growth, contractions, composed
numbers and refusal, ordinals, general fractions, idiomatic
clock forms, negative decimal/unit, pence, antonym/synonym
tables and refusals, verb/adjective growth, IPA/example,
detection, glossary import report and issues, quiz
determinism/options/refusal, stats/nextDue; the
101-is-unknown, ordinal-21, fraction-2/7, बजकर-at-5:30 and
14-category checks were updated for the composed numbers,
stored ordinals, general fractions, idiomatic clock and new
categories) — PASS 315/315 here; qmllint shows
only the unresolved-GlassUI module class present when the
module is not built locally. Live window/keyboard traversal
in a real session still owed.

All languages + visible tabs (Dec 23, 2026, Pratik): only
English/Hindi/Marathi showed, and Practice/Dictionary sat below
the panes under the fold so only Translate ever appeared. The
section tabs (Translate / Tools / Practice / Dictionary) now sit
at the top, always visible, and each tab is its own screen.
Language pickers are searchable dropdowns (search field +
scrollable list, native names, checkmark, keyboard/Accessible)
over a 130-language catalog (`src/languages.*`), both sides,
with the swap disc between them and **Detect language** as a
source option. English/Hindi/Marathi pairs keep using the
bundled offline dictionary instantly and never touch the
network; every other pair — and Detect, and the explicit
"Full-sentence online translation" button on offline pairs —
goes to the online Google Translate service, debounced, labelled
online in the target pane and the footer, because that text
leaves the device. Failures (no connection, rate limit,
unreadable reply, >2000 characters) are stated and never
replaced with a guessed result; the detected language is shown
in the source pane title. Listen/Dictate/From-image stay
English/Hindi/Marathi-only (their system tools are) and hide
for other languages instead of pretending. Pair persistence and
recent pairs now accept any catalog pair incl. auto. Harness:
tests/run-translate-test.sh gains catalog/search/URL/parse and
pair checks (pure core; the live service was verified by hand,
not in the harness).
