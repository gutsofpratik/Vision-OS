import pathlib,sys
root=pathlib.Path(__file__).resolve().parents[3]
cpp=(root/"shell/decoration/visionglassdecoration.cpp").read_text()
checks={
"F1 left-only clicks": cpp.count("Qt::LeftButton")>=4,
"F2 enabled sync": all(s in cpp for s in ["isCloseable()","isMinimizeable()","isMaximizeable()","setChecked("]),
"F2 changed signals": all(s in cpp for s in ["closeableChanged","minimizeableChanged","maximizeableChanged"]),
"F3 tile active-only": "isResizeable() && window()->isActive()" in cpp,
"F4 storedBool parity": "bool storedBool(" in cpp and "banana" in cpp and ".toBool()" not in cpp.split("reloadAppearance")[1].split("titleBarColor")[0],
"F5 clear floor lowered": "0.30 + 0.62 * tint" in cpp,
"F5 IC caption": "m_increaseContrast ? 1.0" in cpp,
"F6 outline both branches": cpp.count("applyOutline(")>=3,
"F7 newline strip": "captionClean" in cpp and r"\n" in cpp,
"F7 centred symmetric": "symMargin" in cpp,
"F8 narrow priority": "kTileMinWidth" in cpp and "cornerRadii(" in cpp,
"F9 glyph active only": "clusterHovered() && isEnabled() && active" in cpp,
"F9 names": "accessibleName" in cpp and "Tile window" in cpp,
}
for k,v in checks.items(): print(("PASS " if v else "FAIL ")+k)
sys.exit(0 if all(checks.values()) else 1)
