#!/usr/bin/env python3
# batch977: Testing batch974 F1-F10 static regression checks.
import pathlib, re, sys
src=(pathlib.Path(__file__).resolve().parents[1]/"qml/Main.qml").read_text()
checks=[]
def c(name,cond): checks.append((name,bool(cond)))
c("F1 online reply text guard", "onlineRequestText" in src and src.count("input.text !== win.onlineRequestText")>=2 and "Translator.cancelOnline()" in src.split("function runOnline")[1].split("function translateOnlineNow")[0])
c("F2 shortcuts guarded", 'sequence: "Ctrl+Z"' in src and "enabled: !win.textFieldFocused" in src and 'win.section = "dictionary"' in src.split('Ctrl+Shift+G')[1][:200] and "Translator.ocrAvailable" in src.split('Ctrl+O')[1][:300] and "Translator.dictationAvailable" in src.split('Ctrl+Shift+D')[1][:300])
c("F3 antonym parenthesised", 'win.section === "translate" && (win.antonym.known === true' in src)
c("F4 Esc resigns not clears", "Keys.onEscapePressed: input.focus = false" in src and "Keys.onEscapePressed: win.clearInput()" not in src)
c("F5 focus transitions + quiz disabled", "function focusSection" in src and "enabled: win.quizPicked < 0" in src and "quizNextBtn.forceActiveFocus" in src and "flashRevealBtn.forceActiveFocus" in src)
c("F6 swap disabled state", "readonly property bool canSwap" in src and "activeFocusOnTab: win.canSwap" in src and "Detect a language first" in src)
c("F7 RTL mirroring", "LayoutMirroring.enabled" in src and "function isRtlLang" in src and "horizontalAlignment: win.isRtlLang(" in src and "Qt.locale().dateTimeFormat" in src)
c("F8 AT live + labels", "liveRegion" in src and "function announce" in src and "Accessible.ignored: opacity <= 0" in src and "cursorVisible: resultEdit.activeFocus" in src)
# F9: every duration gated (allow resultFade/sideFade gated too)
durs=[l for l in src.splitlines() if "duration:" in l]
c("F9 reduceMotion all durations", all(("reduceMotion" in l or "duration: 0" in l) for l in durs) and 'color: "white"' not in src)
c("F10 context/scroll/overlay", "GlassContextMenu" in src and src.count("GlassScrollBar")>=4 and "minimumWidth: 820" in src and "sideOverlay" in src)
bad=[n for n,ok in checks if not ok]
for n,ok in checks: print(("PASS " if ok else "FAIL ")+n)
print(f"{len(checks)-len(bad)}/{len(checks)}")
sys.exit(1 if bad else 0)
