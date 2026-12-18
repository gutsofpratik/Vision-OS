# glass-translate — Translate (deepened, Apps A round)

macOS-first: unified toolbar + traffic lights, 13px chrome density,
glass chrome via `glass-ui`, original icon (owned by icon team).

- **Offline dictionary**: 332 hand-authored entries (words + phrases)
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
only English/Hindi/Marathi dictionary (332 entries), no sentence
MT, no speech, no camera/OCR translation.
