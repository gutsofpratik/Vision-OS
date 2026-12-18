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
  vs binary (KiB=×1024) data units labelled, not conflated.
- **RPN Mode**: real stack — type, `enter` pushes, operators pop two;
  stack shown above the display, honest error when underfilled.
- **Math Notes**: one calculation per line, answers live on the right
  from the same parser; `rent = 12400` assigns a variable usable on
  later lines (redefinition wins downward, reserved names rejected);
  unit conversion inside expressions (`5 km in mi`, `100 °C in °F`,
  assignable, same exact factors as Convert; cross-category lines
  stay notes); non-calculation lines stay as notes.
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
never faked), Math Notes graphs.
