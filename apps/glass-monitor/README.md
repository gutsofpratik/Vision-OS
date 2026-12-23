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

Round 2 (2026-12-18): CPU total + per-core from /proc/stat deltas, 60-sample graph, memory/swap/load, per-process CPU% (utime+stime deltas) + RSS, filter, sort CPU/memory, quit with confirm + force quit and errno reporting. Baseline primed at startup; figures live on first paint.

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

Per-process GPU (Dec 19, 2026): the documented GPU gap is
partly closed without eBPF — % GPU and GPU Memory are new
opt-in columns (right-click header, every process tab, never
defaults) fed by DRM fdinfo (/proc/<pid>/fdinfo, the kernel's
documented usage-stats interface; pure parser in src/gpu.*).
% GPU is summed engine busy time (gfx/render/compute/video/…)
over the refresh interval, so parallel engines can pass 100
like % CPU across cores; GPU Memory is resident regions
(amdgpu memory-* fallback; total/shared deliberately unused —
they double-count shared pages). Same client via several fds
counts once (drm-client-id dedupe). The fd-table scan runs
only while a GPU column is visible; hiding it drops prev
samples so re-enabling starts honest. Unknown stays "—":
first sample, another user's process (fdinfo unreadable), or
a driver without fdinfo stats — never a fake 0; a scanned
process with no GPU client reads 0.0. CSV export gains
gpu_percent/gpu_memory (empty when unknown). Harnesses:
tests/run-gpu-test.sh 24 checks (amdgpu/i915/xe spellings,
capacity excluded, dedupe, percent rules), columns harness
now 105. Verified: full build clean, qmllint 0 warnings,
5 s offscreen smoke with GPU columns seeded. Honest limit:
this sandbox has no /dev/dri, so no live DRM client was
sampled — parser is fixture-tested against the documented
format; a real GPU session (and clients opened via a
non-/dev/dri path, which the scan skips) still owed.
Per-process network still needs eBPF/root — not claimed.

Table keyboard/Accessible (Dec 19, 2026): the process table was
mouse-only. The table itself now takes Tab (delegates recreate
on every refresh, so no row holds focus): Up/Down move the
selection, PageUp/PageDown jump ten, Home/End hit the ends,
Return/keypad-Enter inspects (the double-click), with a focus
ring; on the Network tab arrows scroll instead (interface rows
have no pid to select, as with click). Column headers are
Accessible Buttons — press sorts like a left click, description
carries Sorted ascending/descending and names View options for
the column chooser; rows are Accessible ListItems (name + pid,
visible-column values in the description, Selected state, press
selects). Search capsule gains keypad-Enter + Accessible press,
its clear icon an Accessible "Clear search" press. One
selectRow/sortBy/inspectSelected path for mouse, keys and press.
Verified: full build clean, qmllint 0 warnings, columns harness
105 checks, 5 s offscreen smoke clean. Live keyboard/SR
traversal in a real session still owed.

Polish pass (Dec 19, 2026, team 2): Force Quit now confirms like
Quit (was instant), empty state uses the monitor glyph, row/card
radii and specular inset on Theme tokens, inspector separator
insets match, title on the type ramp.

Mac-closer columns/footers (Dec 19, 2026; patterns from macOS
Activity Monitor grammar as also reflected in
wieslawsoltes/ActivityMonitor, original implementation): CPU
defaults gain Wake Ups /s in the Idle Wake Ups slot (voluntary +
nonvoluntary context-switch delta from /proc/<pid>/status, "—" on
the first sample — labelled for what Linux counts, not "idle");
Memory defaults gain Swap in the Compressed Mem slot (VmSwap;
per-process zswap residency is not exposed) and its footer is now
Physical / Memory Used / Cached Files · Swap Used / App Memory
(AnonPages) / Compressed (Zswapped, "Not reported" when the kernel
has no such line), with PSI Pressure moved to the detail strip.
Disk footer: Reads/Writes /s (completed-operation deltas from
/proc/diskstats) · Data Read/Written /s. Network footer: Packets
In/Out /s (/proc/net/dev packet deltas, loopback excluded) · Data
Received/Sent /s, and its columns lead with Sent before Received
(mac order). CSV gains swap + wake_ups_per_sec (empty when
unknown). Stored column choices are untouched; only defaults
changed. Still not claimed: Energy Impact / App Nap / Preventing
Sleep and per-process network (no honest Linux source), Wired
Memory (no equivalent figure), per-process Compressed Mem.
Verified: columns harness 109 checks, backend/columns/gpu/sample
compile clean (-Wall -Wextra), qmllint parse with no new warning
class (GlassUI/GlassActivityMonitor imports unresolved in this
sandbox, as before). VM/session proof still owed.
