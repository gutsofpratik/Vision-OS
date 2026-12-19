# glass-translate — Translate (deepened, Apps A round)

macOS-first: unified toolbar + traffic lights, 13px chrome density,
glass chrome via `glass-ui`, original icon (owned by icon team).

- **Offline dictionary**: 354 hand-authored entries (words + phrases)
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
