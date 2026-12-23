#!/usr/bin/env python3
"""Dock Apps icon + Launcher category chips guards (Dec 23).

Pratik photo: Dock second cell was a grey letter tile "A"
(Files face, A, Settings gear). Root: the synthetic Apps
entry resolves its icon live while real apps carry scan-
resolved paths, so a resolution race / missing alias stranded
only that cell on the fallback letter; a cached icon miss
then stuck for the session. Chips: substring bucketing left
Entertainment/Other empty on the shipped set (blank grid),
Music in Creativity, Mail in Productivity; equal-width pills
vs f-0208 content-width pills.
"""
import pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
fails, n = [], 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)
def read(p): return (ROOT / p).read_text()

dock = read("shell/qml/Dock.qml")
launcher = read("shell/qml/Launcher.qml")
apps_cpp = read("shell/src/appsmodel.cpp")
aliases = read("assets/icon-theme-src/aliases.tsv")

# --- Dock Apps icon: fallback chain, never letter-only ---
check("dock launchpadIcon fn", "function launchpadIcon()" in dock)
check("dock alias resolve", 'resolveIconName(\n            "org.glassos.Launchpad")' in dock
      or '"org.glassos.Launchpad"' in dock)
check("dock upstream name fallback",
      'resolveIconName("view-app-grid")' in dock)
check("dock direct theme path fallback",
      '"/usr/share/icons/MacTahoe/apps/scalable/"' in dock
      and '"view-app-grid.svg"' in dock)
check("dock qa icon path kept",
      '"/apps/scalable/view-app-grid.svg"' in dock)
check("dock entry uses launchpadIcon",
      "icon: win.launchpadIcon()" in dock)
check("dock entry name Apps", 'name: "Apps"' in dock)
check("dock entry exec launcher", 'exec: "glass-launcher"' in dock)
check("dock late-resolve refresh",
      "onLaunchpadEntryChanged: win.refreshEntries()" in dock)
check("dock sig includes launchpad icon",
      "var sig = win.launchpadEntry.icon" in dock)
check("dock inserted second",
      "out.splice(Math.min(1, out.length), 0, win.launchpadEntry)" in dock)
check("dock tooltip from name",
      "win.hoverLabel = cell.modelData.name" in dock)
check("dock running dot launcherOpen only",
      'cell.modelData.exec === "glass-launcher"\n                            ? ShellState.launcherOpen' in dock)
check("alias tsv launchpad",
      "org.glassos.Launchpad\tapps/view-app-grid" in aliases)
check("alias tsv appmenu",
      "org.glassos.AppMenu\tapps/view-app-grid" in aliases)
check("appsmodel no cache miss",
      "if(!found.isEmpty()) m_iconCache.insert(icon,found);"
      in apps_cpp)
check("appsmodel miss comment", "Never cache a miss" in apps_cpp)

# --- Launcher chips: shape vs f-0208 ---
check("chip names exact frame order",
      '["Utilities",\n        "Productivity & Finance", "Entertainment", "Creativity",\n        "Social", "Other"]' in launcher)
check("chipWidth fn", "function chipWidth(label, rowWidth)" in launcher)
check("chip width weighted", "win.chipWidth(catChip.modelData," in launcher)
check("chip no equal division", "(chipRow.width - 20) / 6" not in launcher)
check("chip height 26", "height: 26\n" in launcher)
check("chip radius pill", "radius: 13" in launcher)
check("chip spacing 6", "Row { id: chipRow; spacing: 6" in launcher)
check("chip pressed selection wash",
      "color: catMouse.pressed\n                            ? Theme.selection" in launcher)
check("chip hover card", "catHover.hovered" in launcher)
check("chip text only, count a11y only",
      "function categoryCount(label)" in launcher
      and '", " + win.categoryCount(' in launcher)
check("dock unconditional scan dependency",
      "var scanTick = Apps.count" in dock)
check("notification scan dependency",
      "var scanTick = Apps.count"
      in read("shell/qml/NotificationCard.qml"))
check("wallpaper scan dependency",
      "var scanTick = Apps.count"
      in read("shell/qml/Wallpaper.qml"))
check("chip font 12", "font.pixelSize: 12" in launcher)
check("qa fixture real categories",
      '"AudioVideo;Video"' in launcher
      and '"Utility;TextEditor"' in launcher
      and '"Network;Utility"' in launcher)
check("chip accessible name", '"Show " + catChip.modelData' in launcher)
check("chip click filters",
      "onClicked: win.category =\n                                catChip.modelData" in launcher)
check("empty category honest",
      '"No apps in " + win.category' in launcher)
check("empty query kept", "No apps match" in launcher)
check("token morph kept", "chipsShown" in launcher
      and "categoryToken" in launcher)

# chip width math: sums within row, longest widest, no squeeze
names = ["Utilities", "Productivity & Finance", "Entertainment",
         "Creativity", "Social", "Other"]
for row in (824, 700, 560):
    total = sum(len(x) + 9 for x in names)
    widths = [int((row - 30) * (len(x) + 9) / total) for x in names]
    check(f"chip widths fit row {row}", sum(widths) + 30 <= row)
    check(f"chip longest widest {row}", widths[1] == max(widths))
    check(f"chip other narrowest {row}", widths[5] == min(widths))
    # 11px subhead ~5.6px/char + 12 pad must fit every label
    check(f"chip labels no elide {row}",
          all(w - 12 > len(x) * 5.6 for w, x in zip(widths, names)))

# --- bucketOf: extract token lists from QML, replay in python ---
body = launcher.split("function bucketOf(a) {")[1].split(
    "function chipWidth")[0]
groups = re.findall(r'has\(\[([^\]]+)\]\)\)\s*\n\s*return "([^"]+)"',
                    body)
check("bucket groups five + Other fallback", len(groups) == 5)
parsed = [([t.strip().strip('"') for t in g.split(",") if t.strip()],
           label) for g, label in groups]
check("bucket order", [label for _, label in parsed] ==
      ["Creativity", "Entertainment", "Social",
       "Productivity & Finance", "Utilities"])
def bucket(cats):
    toks = [t for t in re.split(r"[;\s]+", cats.lower()) if t]
    for tokens, label in parsed:
        if any(t in toks for t in tokens):
            return label
    return "Other"

cases = {
    "AudioVideo;Audio": "Entertainment",       # Music
    "AudioVideo;Network": "Entertainment",     # Podcasts
    "AudioVideo;Video": "Creativity",          # Camera
    "AudioVideo;Audio;Recorder": "Creativity", # Voice Memos
    "Graphics;Photography": "Creativity",      # Photos
    "Utility;Graphics": "Creativity",          # Font Book
    "Network;WebBrowser": "Social",            # Browser
    "Network;Email": "Social",                 # Mail
    "Network;Chat": "Social",                  # Messages
    "Network;Utility": "Utilities",            # Maps/Weather
    "Office;Calendar": "Productivity & Finance",
    "Office;Spreadsheet": "Productivity & Finance",
    "Development;IDE;TextEditor": "Productivity & Finance",
    "Utility;TextEditor": "Productivity & Finance",
    "System;FileManager": "Utilities",
    "Settings": "Utilities",
    "Utility;Security": "Utilities",
    "Education": "Utilities",
    "Science": "Other",
    "": "Other",
}
for cats, want in cases.items():
    check(f"bucket {cats!r} -> {want}", bucket(cats) == want)

# every shipped .desktop lands in a real bucket; the five
# frame categories are all reachable from shipped apps
from collections import Counter
counts = Counter()
desktops = sorted((ROOT / "apps").glob("*/data/*.desktop"))
check("shipped desktops found", len(desktops) >= 30)
for d in desktops:
    m = re.search(r"^Categories=(.*)$", d.read_text(), re.M)
    counts[bucket(m.group(1) if m else "")] += 1
for label in names[:-1]:
    check(f"shipped bucket non-empty {label}", counts[label] > 0)
print("shipped buckets:", dict(counts))

print(f"{n - len(fails)}/{n} checks passed")
sys.exit(1 if fails else 0)
