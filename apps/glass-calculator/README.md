# glass-calculator — Calculator (macOS-grammar redesign, Dec 18)

Compact window per Pratik's reference screenshots: traffic lights +
history-sidebar toggle top-left, circular mode button top-right,
right-aligned display, circular keys (light-grey functions, dark
digits, orange operators). The mode menu offers **Basic, Scientific,
Programmer, Convert, RPN Mode, Math Notes…** with checkmarks.

- **Basic** (268×452): ⌫/C/AC/%/÷ top row, ± bottom-left, live preview,
  pending-operator highlight (white key, orange glyph), memory via
  Scientific grid, persistent history tape in the toggleable sidebar.
- **Scientific** (693×408): 10-column oval keys — parentheses, memory,
  2nd (inverse trig/hyperbolic), powers/roots, ln/log₁₀, EE, Rand,
  π/e, Rad/Deg toggle key.
- **Programmer** (534×588): ASCII/Unicode toggle, Hide/Show Binary,
  base 8/10/16 selector, 64-bit binary strip (click a bit to flip it,
  63/47/32 + 31/15/0 labels), hex A–F, AND/OR/XOR/NOR/NOT, shifts,
  X<<Y/X>>Y, NEG, RoL/RoR — real signed 32-bit arithmetic, decimal +
  character readout under the display. Keys above the base disable.
- **Convert**: 12 categories (length/mass/temperature/volume/area/
  speed/time/data/pressure/energy/power/angle), exact factors, swap,
  formula line, copy; Enter or "Add to history" records. SI (KB=×1000)
  vs binary (KiB=×1024) data units labelled, not conflated; bit,
  PB/PiB and ft/s included; below-absolute-zero temperatures refused.
- **RPN Mode**: real stack — type, `enter` pushes, operators pop two;
  stack shown above the display, honest error when underfilled.
- **Math Notes**: one calculation per line, answers live on the right
  from the same parser; `rent = 12400` assigns a variable usable on
  later lines (redefinition wins downward, reserved names rejected);
  unit conversion inside expressions — `5 km in miles`, `100 cm to m`,
  `72 f in c` (lowercase ok), `2 kg in lb`, `1 GiB in MiB` (SI GB ≠ binary GiB),
  attached/spelled units (`5km`, `kilometers`, `meters per second`),
  expression left sides, quantity sums (`5 km + 500 m in m`), chains,
  and quantity variables (`trip = 5 km` then `trip in mi`; plain
  reassignment clears the unit). Same exact factors as Convert,
  temperature affine, answers carry the canonical symbol; clicking
  an answer copies it with its unit, as does "Copy answers". Unknown
  or cross-category units, below-absolute-zero temperatures and
  currency (no rates source, never faked) answer `⚠ …` and assign
  nothing; non-calculation lines stay as notes. The keypad evaluator
  converts too (`5 km in mi` typed/pasted, `ans m in km`).
  Spelled-out numbers work everywhere the parser does (`five km in
  miles`, `twenty-five + three`, `one hundred and five`, `three
  point one four`, `a thousand`, `minus forty c in f`, `fifty
  percent`, `five minus three`); a variable of the same name wins,
  and prose with a number word stays a note.
- **Math Notes graphs**: `y = x^2` or `f(x) = ...` lines (variables
  and unit conversions above apply as constants; `y = x km in mi`
  and `y = x °C in °F` sample the affine conversion; an assigned `x`
  stays arithmetic) answer "Graph" and open a sheet plotting up to
  6 equations together — grid/axes, legend with the real equations,
  x-range −5…5 / −10…10 / −20…20, hover trace readout. Sampling is
  backend-side with segment breaks at domain gaps and asymptotes
  (ln x, 1/x, tan never draw through a pole) and Tukey-clipped
  y-range so one pole does not flatten the rest. Screenshot QA:
  `--mode=notes --graph`.
- **Parser** (C++, no eval): implicit multiplication (`2π`, `3(1+2)`),
  factorial, percent-postfix vs modulo, scientific notation, `ans`,
  DEG/RAD, named domain errors (never NaN), grouped formatting.
  Tape + memory + ans persist in QSettings (local only).
- **Keyboard**: type expressions, Enter =, Esc clear/menu-close,
  Ctrl+C copy display, Ctrl+V paste (sanitised), Ctrl+1/2/3/4 modes,
  hex letters in Programmer.

Screenshot QA: `GLASS_DEMO_SEED=1 glass-calculator --mode=basic|
scientific|programmer|convert|notes --theme=dark|light [--menu]
[--tape] [--rpn]` with `GLASS_SCREENSHOT=out.png`. Shots in
`screenshots/calc-*-{dark,light}.png` + `calc-contact-sheet.png`.

Build order: `glass-ui` first, then this package
(`packaging/glass-calculator/PKGBUILD`).

Debugging team 2 (Dec 18, 2026): macOS percent context
(200 + 10% = 220, 200 - 10% = 180; standalone 10% = 0.1,
200 x 10% = 20, 10 % 3 = 1 modulo preserved), tan(90 deg) is a
named domain error instead of 1.6e16, large integers no longer
format as "1e+15" (999,999,999,999,999 grouped). Still missing
(backend-pending): currency conversion (needs a rates source,
never faked).

Math Notes graphs (Dec 19, 2026, app-depth chunk C): as above;
verified tests/run-graph-test.sh 21/21 PASS (points, breaks,
DEG/RAD, variable + unit-converted constants, assigned-x,
truncation honesty), targeted compile, qmllint 0, offscreen
graph-sheet screenshots dark + light. Graph-variable detection
allows a digit directly before x (`y = 2x`, `y = 2x km in mi`);
`x2` / `xy` / `ax` stay names, not the variable. Still missing:
currency conversion (rates source), implicit equations
(x^2 + y^2 = 9), graph export/share image.

Unit conversion depth (Dec 19, 2026): plain `F`/`C`, attached and
spelled units, quantity variables/sums/chains, conversion in the
keypad evaluator and on graph lines, honest `⚠` errors (unknown,
cross-category, below absolute zero, currency without a rates
source) instead of silent notes. Verified tests/run-unit-test.sh
140/140 PASS (incl. lowercase `72 f in c`, volume/time/SI-data
rungs, converted-temperature variable, cross-category volume/time
errors); per-answer click-to-copy includes the unit. Still missing:
currency conversion (needs a rates source, never faked),
spelled-out numbers ("five km"), derived
compound units beyond the table (e.g. m·m → m2), implicit
equations. (Graph export landed below.)

Graph export (Dec 19, 2026, app-depth pass): the graph sheet's
canvas + legend now sit on a solid card, and Save PNG grabs that
card at 2x into Documents as "Calculator Graph.png" (next saves
take "… 2.png", … — never overwriting), with the real path or
error in the sheet's status line. Verified:
tests/run-export-test.sh 6/6 PASS for the path rules; the grab
itself is QML-scene code (qmllint-clean, not harness-run).
Still missing: currency conversion (rates source), spelled-out
numbers, derived compound units, implicit equations.

Spelled-out numbers (Dec 19, 2026, app-depth pass): the parser
reads English number words — zero–nineteen, tens, hundred,
thousand–trillion with strictly decreasing scales, optional
"and" after hundred/a scale, unspaced tens-ones hyphens
("twenty-five" = 25, spaced "twenty - five" stays subtraction),
"point" digit sequences, "a/an" as one only before hundred/a
scale, leading "minus/negative", binary "plus/minus", and the
"percent" postfix word with the same macOS percent context.
Because it lives in the parser, Math Notes quantities,
conversions, quantity variables, graph lines and the keypad
evaluator inherit it ("five km in miles", "trip = five km",
"y = x + five"); digit-free notes lines with a number word now
calculate, while prose that does not parse ("I have five
apples", "chapter five in book") stays a note and shaped
conversions keep their honest errors ("five furlong in m",
"five dollars in rupees"). A variable named like a number word
("five = 3") wins over the word, so existing notes keep their
meaning. Verified: tests/run-unit-test.sh 172/172 PASS (32 new
spelled-number checks). Still missing: currency conversion
(rates source), derived compound units, implicit equations,
word operators beyond plus/minus ("five times three" stays a
note), "half"/fractions in words.

Word operators + fractions (Dec 19, 2026, app-depth pass): the
parser now reads "times", "multiplied by", "divided by" and "over"
at term precedence ("two plus three times four" = 14, word division
by zero is a named error), and fraction words — bare ("half"),
article ("a quarter of 80"), and numerator/denominator ("three
quarters of 100", "one third of nine", "two fifths + one fifth").
"<fraction> of <operand>" scales; quantities inherit it ("half km
in m", "three quarters km in m"). Same honesty gates as spelled
numbers: a variable named half/times wins, a real operand must
follow, and prose ("five times a day", "half day trip", "quarter
past five") stays a note. Verified: tests/run-unit-test.sh 190/190
PASS (18 new checks). Still missing: currency conversion (rates
source), derived compound units, implicit equations.

Manual currency rates (Dec 19, 2026, app-depth chunk): currency
conversion closes its "needs a rates source" gap without ever
fetching or inventing one — the source is the user. Convert
gains a Currency category (USD/EUR/GBP/INR/JPY/AUD/CAD/CHF/CNY/
KRW/AED/SAR/MXN/BRL/ZAR/TRY) with a "Your manual rate — 1 USD =
[rate] [code]" editor: Save/Clear persist rates (units per
1 USD) in QSettings with the date of the last change, shown in
the saved-rates line; USD is the base and takes no rate.
Conversion then works everywhere units do — Math Notes
("100 usd in inr", "five dollars in rupees", "50 $ in inr",
quantity variables), the keypad evaluator, graph lines and
Convert itself, whose formula is labelled "your manual rate".
Honesty gates: with no rates saved, behaviour is byte-for-byte
the old refusal; a code with no saved rate errors by name
("no manual rate for GBP — save one below; rates are never
fetched"); base/unknown/non-positive rates save nothing;
clearing the last rate turns currency off again; cross-category
("5 km in dollars") is incompatible once USD is active; "peso"
reads as MXN and the answer label says so. Rates are re-read
from QSettings on every conversion, so no cached copy can go
stale. Verified: tests/run-unit-test.sh 213/213 PASS (23 new),
full app build against build/prefix glass-ui, qmllint no
warnings on the new lines, offscreen smoke 5 s clean. Still
missing: derived compound units, implicit equations; rates go
stale silently apart from the saved date (no fetching, by
design), and prefix symbols ("$50") are not read — suffix
("50 $") is.
