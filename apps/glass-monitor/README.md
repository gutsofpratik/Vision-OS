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
