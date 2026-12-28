#!/usr/bin/env python3
"""batch997: Main.qml whole-surface F1-F10 (batch994)."""
import pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
fails=[]; n=0
def check(name, cond):
    global n; n+=1
    if not cond: fails.append(name); print("FAIL",name)
def read(p): return (ROOT/p).read_text()
m=read("shell/qml/Main.qml"); s=read("shell/qml/SearchOverlay.qml")
c=read("shell/src/systemcontroller.cpp"); h=read("shell/src/systemcontroller.h")
p=read("shell/src/shellprefs.h")
check("F1 watchdog retries+reconfigures (gen735)", "_panelWatchdogLogged" in m and "SurfaceHost.reconfigureFrame(wins[id])" in m and "_panelOpenMs[id] = 0" in m)
check("F1 hide clears state", "else if (!root._panelRemapping[id])" in m)
check("F2 debounce+dialog/welcome grace", "outsideCloseTimer" in m and m.count("ShellState.systemDialogAction === \"\"")>=1 and "_panelRemapMs" in m and "welcomeLoader.item.entered" in m)
check("F3 try/finally sync", "try {" in m and "} catch (e) {" in m and "} finally {" in m)
check("F4 search verify-hide", "searchVerifyTimer" in m and "sp.closing = false" in m and 'root.panels["search"]' in m)  # gen745 deferred panel
check("F5 emoji live apply", "applyPendingSearchText" in s and ".applyPendingSearchText()" in m and 'root.panels["search"]' in m and "pendingSearchClearTimer" in m)  # gen745 deferred panel
check("F6 lock all outputs", "for (QScreen* screen : screens)" in c and "QGuiApplication::screens()" in c and "m_lockPresented.contains(screen->name())" in c and "!m_lockPresented.isEmpty()" not in c)
check("F6 wall time", "lockedSinceMs" in m and "lockedSecs" not in m)
check("F7 welcome recheck+error", "Loader.Error" in m and "welcome hello load failed" in m)
check("F8 scroll whitelist+accent+asBool", "_scrollBarModes" in m and "_scrollBarClicks" in m and "{3}|[0-9a-fA-F]{4}" in m and '"yes"' in m and '"on"' in m)
check("F9 qa env gate+finite", "qaEnabled" in p and 'qgetenv("GLASS_QA")' in p and "isFinite(pointerValue)" in m and "root._qaEnabled" in m)
check("F10 dialog watchdog", "systemDialogWatchTimer" in m and "systemdialog no surface" in m)
check("F10 earcon after welcome/lock", m.index('playEarcon("startup")') > m.index('var surface =') and "ShellPrefs.welcomeDone()" in m.split('playEarcon("startup")')[0][-500:])
print(f"{n-len(fails)}/{n} pass" if not fails else f"{len(fails)} failure(s)")
sys.exit(1 if fails else 0)
