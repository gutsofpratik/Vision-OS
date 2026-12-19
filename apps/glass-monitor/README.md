# glass-monitor — Activity Monitor (B3)

Status: **round-2 code written 2026-12-18, NOT compiled or booted this round** (structural lint only; the 2026-12-17 compile predates these changes and no longer covers them). NOT in the ISO yet; Arch/VM build is still the real session test. Arch/VM build is still the real session test.

macOS-first: unified toolbar + traffic lights, 13px density, glass chrome
via `glass-ui`, original icon. Replaces interim placeholder:
`plasma-systemmonitor` (placeholder stays until this builds +
passes the VM checklist).

Real /proc data: memory from meminfo, process list (pid, name, RSS) sorted by memory, refresh timer, quit-process with explicit button. CPU% per process needs two samples — labelled pending. plasma-systemmonitor stays interim.

Build order: `glass-ui` first, then this package
(`packaging/glass-monitor/PKGBUILD`). Joins `profile/packages.x86_64` and the
`glass-apps` metapackage only after build + VM pass.

Round 2 (2026-12-18): CPU total + per-core from /proc/stat deltas, 60-sample graph, memory/swap/load, per-process CPU% (utime+stime deltas) + RSS, filter, sort CPU/memory, quit with confirm + force quit and errno reporting. First sample labelled sampling.

B3 (2026-12-18): macOS five tabs — CPU / Memory / Energy / Disk / Network —
segmented control, click-to-sort table headers (name/CPU/memory/CPU-time/
threads/user/pid; disk bytes read/written + I/O rate), search, row
selection, Quit via GlassAlert confirm + Force Quit in the status bar.
Bottom summary per tab: 60-sample graph + stat grid + detail column
(per-core bars; meminfo breakdown + PSI pressure; battery/AC/cpufreq/
thermal when hardware reports them, honestly absent otherwise — per-process
energy is CPU time, Linux has no per-process watts; volumes via
QStorageInfo + /proc/diskstats rates; per-interface /proc/net/dev rates,
per-process network not claimed — needs eBPF/root).

Team-2 pass (Dec 18, 2026): My Processes / All Processes view filter
(real uid), update interval menu (1/2/5s/paused, honest status bar),
Process Inspector sheet (state/parent/threads/memory/open files/
executable/cwd/command from /proc; double-click or info button),
Suspend/Resume (SIGSTOP/SIGCONT with errno reporting), CSV export to
~/Documents, tab fade + row colour transitions. Still missing:
per-process network/GPU (needs eBPF/root accounting — not claimed),
sample-process stack traces, column chooser persistence.

Debugging team 2 (Dec 18, 2026): fixed CPU total double-counting
guest/guest_nice (already inside user/nice, so % read low),
battery capacity unreadable showing a fake 0% (now unknown),
governor sticking forever after cpufreq disappears, Quit/Suspend
accepting Activity Monitor's own pid. Still missing
(backend-pending): per-process network/GPU (eBPF/root accounting),
sample-process stack traces, column-chooser persistence.

Polish8 team3 (Dec 18, 2026): Process Inspector sheet regrouped —
name + pid/ppid header with state pill, grouped rows on one label
column with hairline separators (width follows the sheet, no fixed
520px overflow), Suspend/Resume left, Refresh (re-queries the real
process) + Done right. No other dialogs added; quit/suspend keep
their existing paths.

Column chooser (Dec 19, 2026): right-click any column header (or
View options > Columns…) for a checkmarked per-tab chooser, macOS
grammar — Process Name/Interface locked ("Always shown"), Reset
Columns returns to the shipped defaults, hiding the sorted column
falls back to the tab's default sort. Choices persist per tab in
QSettings (`columns/<tab>`, src/columns.* owns catalog/defaults/
sanitize; stored values are never trusted — unknown/duplicate keys
dropped, locked column re-added, catalog order). Defaults are
exactly the pre-chooser columns, so nothing changes until touched.
New optional columns from data the sampler already collects:
process tabs gain Memory/% Memory/% CPU/CPU Time/Bytes Read/Bytes
Written/I/O rate cross-tab plus State (Running/Sleeping/… words)
and Parent PID; Network gains Errors, Dropped (in · out from
/proc/net/dev), MTU and Link State (sysfs, "—" when absent).
Header sorting is now by numeric value everywhere (humanised
strings sorted lexically before: "9 KB/s" beat "10 MB/s") via
numeric companion keys. With every column on at minimum window
width the name column keeps 140px and the rightmost columns clip
until the window widens. Harness: tests/run-columns-test.sh (94 checks). Verified Dec 19:
harness 94/94, full app build clean (Qt 6.4, against build/prefix
glass-ui), qmllint 0 warnings, offscreen smoke 5 s with seeded
column settings (incl. a bogus key) — no QML errors. Right-click
menu interaction itself still needs a real session.
Still missing: per-process network/GPU (eBPF/root accounting),
sample-process stack traces.

Sample Process (Dec 19, 2026, app-depth chunk): View options /
inspector Sample button / Ctrl+Shift+S opens a sample sheet —
per-thread name+tid, state (Running first), CPU time, processor,
and kernel wait channel or syscall number from
/proc/<pid>/task/* (src/sample.* parsers: comm with parens/spaces,
wchan 0/- and syscall -1 read as "—", never invented), a state
summary ("1 Running · 12 Sleeping"), sampled-at time, and a
256-thread cap stated when it bites. Refresh with Sample Again.
Honest limit, stated in the sheet: no stack frames — kernel stacks
need root/perf, user stacks need ptrace unwinding. Harness:
tests/run-sample-test.sh (22 checks). Still missing: per-process
network/GPU (eBPF/root accounting), symbolised stack traces.
