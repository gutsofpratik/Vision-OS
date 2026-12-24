#!/usr/bin/env python3
"""Click-outside crash audit (Pratik Dec 25 2026).

Sequence: open app from Dock -> icon scaled up (stuck
magnification, combined patch) -> click outside -> shell
crash. The magnification root is covered by
dock-mag-pin-drag-test.py; this pins the click-outside half
that remained at gen726.1 + combined patch:

1. Wallpaper desktop click-away called System.showDesktop(),
   a SYNCHRONOUS QDBusInterface::call inside MouseArea click
   delivery, blocking the GUI thread while KWin minimised /
   refocused windows and FocusedApp churn queued behind it
   (delegate-destruction-mid-handler family, Dec 23 audits).
   Same for Dock minimise-into-icon. Both must dispatch async.
2. The Dock window-preview is not an overlay owner, and
   ShellState.closeOverlays() only notified the recorded
   owner, so desktop click-away never dismissed a shown
   preview (grown surface + input mask left mapped), and
   Wallpaper only called closeOverlays() when an owner was
   recorded at all.
3. closePreview() cleared previewWindows synchronously: the
   preview card's own MouseArea delivers through a delegate
   of that list. It also never republished rects/input mask
   when context/stack kept the surface grown.
"""
import pathlib, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []
n = 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)
    else:
        print("ok -", name)
def read(p): return (ROOT / p).read_text()

syscpp = read("shell/src/systemcontroller.cpp")
state = read("shell/qml/ShellState.qml")
dock = read("shell/qml/Dock.qml")
wall = read("shell/qml/Wallpaper.qml")

def body(src, start, end):
    i = src.index(start)
    return src[i:src.index(end, i)]

# --- 1. async D-Bus dispatch, no blocking call in click stack ---
show = body(syscpp, "bool SystemController::showDesktop()",
            "bool SystemController::minimiseFocusedWindow()")
check("showDesktop async dispatch", "asyncCall" in show)
check("showDesktop no sync call", ".call(" not in show)
check("showDesktop fallback kept on error",
      "QDBusPendingCallWatcher" in show and "isError" in show
      and show.count("showDesktop") >= 2)
mini = body(syscpp, "bool SystemController::minimiseFocusedWindow()",
            "void SystemController::noteDesktopVisit")
check("minimiseFocusedWindow async dispatch", "asyncCall" in mini)
check("minimiseFocusedWindow no sync call", ".call(" not in mini)

# --- 2. closeOverlays dismisses every family incl. preview ---
close = body(state, "function closeOverlays()",
             "function requestSystemDialog")
for owner in ("menu", "desktop", "dock"):
    check(f"closeOverlays notifies {owner}",
          f'closeOverlayRequested("{owner}")' in close)
check("closeOverlays clears owner before notify",
      close.index('overlayOwner = ""')
      < close.index("closeOverlayRequested"))
check("dock close-request closes preview",
      "win.closePreview()" in dock[dock.index(
          "function onCloseOverlayRequested"):])
check("openContext closes preview",
      "win.closePreview()" in body(
          dock, "function openContext", "function closeContext"))
check("activateStack closes preview",
      "win.closePreview()" in body(
          dock, "function activateStack", "function stackCentreFor"))

# Wallpaper: dismiss runs even with no recorded owner; only
# the reveal is gated.
i = wall.index("var hadOverlay")
seg = wall[i:wall.index("System.showDesktop()", i)]
check("wallpaper always dismisses on desktop click",
      "ShellState.closeOverlays()" in seg
      and "if (hadOverlay) return" in seg
      and seg.index("ShellState.closeOverlays()")
      < seg.index("if (hadOverlay) return"))

# --- 3. closePreview: deferred delegate clear + rects/mask ---
cp = body(dock, "function closePreview()",
          "Connections { target: FocusedApp")
check("closePreview defers delegate clear",
      "Qt.callLater" in cp and "win.previewWindows = []" in cp)
check("closePreview deferred clear owner-checked",
      "if (!win.previewShown) win.previewWindows = []" in cp)
check("closePreview republishes rects/mask",
      "win.trackRects()" in cp)

# --- simulation: preview-only state, desktop click ---
class Shell:
    def __init__(self):
        self.owner = ""          # preview is not an owner
        self.preview_shown = True
        self.magnified = True    # stuck pointerX
        self.revealed = False
    def close_overlays(self, notify_all):
        self.owner = ""
        owners = ["menu", "desktop", "dock"] if notify_all else []
        if "dock" in owners:
            self.preview_shown = False
            self.magnified = False   # clearHover on dock close
    def desktop_click(self, always_dismiss, notify_all):
        had_overlay = self.owner != ""
        if always_dismiss or had_overlay:
            self.close_overlays(notify_all)
        if had_overlay:
            return
        self.revealed = True         # showDesktop reveal

old = Shell(); old.desktop_click(False, False)
check("sim old: preview survives desktop click (bug)",
      old.preview_shown and old.magnified)
new = Shell(); new.desktop_click(True, True)
check("sim new: preview + magnification dismissed",
      not new.preview_shown and not new.magnified)
check("sim new: reveal still runs with no overlay", new.revealed)

for p in ("shell/qml/Dock.qml", "shell/qml/ShellState.qml",
          "shell/qml/Wallpaper.qml"):
    s = read(p)
    check(f"brace balance {p}", s.count("{") == s.count("}"))

print(f"{'PASS' if not fails else 'FAIL'}: {n} checks, "
      f"{len(fails)} failures")
sys.exit(1 if fails else 0)
