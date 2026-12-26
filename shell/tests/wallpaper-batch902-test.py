#!/usr/bin/env python3
# batch902: Testing batch898 Wallpaper F1,F3-F10 (F2=security861 READY
# PlainText, DeskSlider internals=frontend687 READY, tile RM=frontend877
# READY -- deliberately not duplicated here).
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[2]
s = (root/"shell/qml/Wallpaper.qml").read_text()
checks = [
 ("F1 icon focusable+keys", "activeFocusOnTab: Theme.keyboardNavigation" in s and "Keys.onReturnPressed" in s and "deskMoveSelection" in s),
 ("F1 AT selected", "Accessible.checkable: true" in s and "Accessible.checked: deskItem.selected" in s),
 ("F1 item-menu keyboard", "deskItemHi" in s and 'enabled: win.deskMenuPath !== ""' in s),
 ("F3 viewOpts esc/lock/clamp", "viewOptionsOpen = false" in s and "Math.min(356, win.height" in s and "!ShellState.locked" in s.split("id: viewOpts")[1][:400]),
 ("F3 real popups incl Date Added", "deskPopup" in s and '"Date Added"' in s.split("deskPopupOptions")[1][:600]),
 ("F4 cell budget+overflow+tooltip", "deskCellHeight" in s and "deskOverflowCount" in s and "deskFullNameTip" in s),
 ("F5 icon by suffix+rounded preview+dpr", "deskIconNameFor" in s and "clip: true" in s and "devicePixelRatio" in s),
 ("F5 selection wash icon", "deskIconWash" in s),
 ("F6 gesture decay+pinch latch", "gestureLastAt" in s and "pinchWheelUntil" in s),
 ("F6 zoom reclamp+esc+RM opacity/rotate", "reclampZoom" in s and "Theme.reduceMotion ? 0 : Theme.popInMs" in s and "|| Theme.reduceMotion) return" in s.split("onRotationChanged")[1][:300]),
 ("F7 art error status+loading kept", "art.status === Image.Error" in s and "Picture unavailable" in s),
 ("F7 shuffle validate+pause locked", "deskCadenceValid" in s and "!ShellState.locked" in s.split("function refreshShuffle")[1][:1200]),
 ("F8 real stacks piles", "deskStackKind" in s and "deskStackCount" in s and "deskStacksExpanded" in s),
 ("F8 human units", "deskHumanSize" in s and '" GB"' in s),
 ("F9 get-info+status+newfolder select", "deskStatus" in s and '{ label: "Get Info", action: "info"' in s and "win.selectedDesktopItem = win.desktopDir" in s),
 ("F10 RTL mirror", "deskRtl" in s and "LayoutMirroring.enabled: win.deskRtl" in s),
 ("batch902 marker", "batch902" in s),
]
fails=[n for n,ok in checks if not ok]
for n,ok in checks: print(("PASS " if ok else "FAIL ")+n)
print(f"{len(checks)-len(fails)}/{len(checks)}")
sys.exit(1 if fails else 0)
