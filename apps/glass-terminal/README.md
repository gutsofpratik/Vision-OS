# glass-terminal — Terminal (B3)

Status: **round-2 code written 2026-12-18, NOT compiled or booted this round** (structural lint only; the 2026-12-17 compile predates these changes and no longer covers them). NOT in the ISO yet; Arch/VM build is still the real session test. Arch/VM build is still the real session test.

macOS-first: unified toolbar + traffic lights, 13px density, glass chrome
via `glass-ui`, original icon. Replaces interim placeholder:
`konsole` (placeholder stays until this builds +
passes the VM checklist).

Real command execution via QProcess + user's shell (not a PTY yet: no curses/full-screen apps, labelled in UI). Tabs/split/PTY (forkpty) are the next step; konsole stays interim placeholder.

Build order: `glass-ui` first, then this package
(`packaging/glass-terminal/PKGBUILD`). Joins `profile/packages.x86_64` and the
`glass-apps` metapackage only after build + VM pass.

Round 2 (2026-12-18): real PTY per tab (posix_openpt, interactive shell, job control/Ctrl-C/Ctrl-D, resize via TIOCSWINSZ), tabs (Ctrl+T/W), per-tab command history (↑/↓). No VT screen grid: ANSI stripped, full-screen apps render as scrolling transcript — labelled in UI.

B3 (2026-12-18): split panes (Split Right/Below, Ctrl+Shift+D/E, up to 4
panes, each its own PTY + history + input, active-pane accent border),
5 profiles/themes (Glass Dark/Light, Midnight, Paper, Forest) + font size
persisted in QSettings, find in transcript (Ctrl+F, match count, prev/next
with selection scroll), OSC 0/2 window title + OSC 7 cwd harvested from the
shell, Ctrl+K clear, Ctrl± font. Pane objects mutate in place (revision
counter) so output never recreates a pane and eats typed input. Still no
VT grid — labelled in the footer.

Team-2 pass (Dec 18, 2026): new tab/split inherit cwd (OSC 7);
GLASS_TERMINAL_CWD launch handoff (Files → Open Terminal Here);
broadcast input to all panes; save transcript to ~/Documents
(Ctrl+Shift+S); reopen closed tab (Ctrl+Shift+T); Ctrl+1–4 tab jump;
monospace font cycling + cursor style (block/bar/underline, blinking,
persisted) in the profile panel; visual bell; scrollback cap;
tab-switch fade; real user in title. Still no VT grid (labelled);
paste-warning needs a glass-ui clipboard read API.

Debugging team 2 (Dec 18, 2026): fixed large paste dropping its
tail (PTY master is O_NONBLOCK; write now polls on EAGAIN),
missing/non-executable shell failing silently as exit 127 (now
named before fork, and the child reports exec failure on the tty).
Still missing (backend-pending, labelled in footer): VT screen
grid (full-screen apps are a scrolling transcript), paste-warning
(needs a glass-ui clipboard read API), shell integration marks.

Polish8 team3 (Dec 18, 2026): preferences stay one popover (no
settings window): header + Done, Esc closes and refocuses the pane,
slide/fade from the capsule (reduce-motion aware), aligned 76px
label column for Text size/Font/Cursor, chip hover/press feedback,
and the panel now follows the profile's light/dark (Paper/Glass
Light no longer get a navy slab). Find capsule animates the same way.
