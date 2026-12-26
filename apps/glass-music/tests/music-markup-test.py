#!/usr/bin/env python3
# Security batch756: Music renders file-tag / remote-radio text
# (track title/artist/album, playlist/station names, lyrics,
# ICY StreamTitle via Music.radioTitle/metaTitle, playback
# error, tag-sheet path/error/report). QML Text defaults to
# AutoText, so a title like
#   <img src="http://127.0.0.1:8080/x.png">Song
# in a downloaded file's tags or a radio stream's ICY title
# was parsed as markup and the img fetched on display
# (loopback/LAN presence beacon; same class as shell MPRIS
# batch701 / radio-name batch706 / Mirror batch711, fresh
# surface: the Music app itself). Every Text sink carrying
# backend/file/remote strings must set textFormat PlainText.
# Static audit (no Qt in the harness env); the guard D450 in
# scripts/security-guards-test.py pins the same contract.
import pathlib
import re
import sys

root = pathlib.Path(__file__).resolve().parents[3]
qml = (root / "apps/glass-music/qml/Main.qml").read_text()
backend = (root / "apps/glass-music/src/backend.cpp").read_text()

failures = []
checks = 0


def check(name, cond):
    global checks
    checks += 1
    print(("ok   " if cond else "FAIL ") + name)
    if not cond:
        failures.append(name)


# Split into Text { ... } blocks by brace balance.
blocks = []
for m in re.finditer(r"\bText\s*\{", qml):
    i = m.end()
    depth = 1
    while i < len(qml) and depth:
        if qml[i] == "{":
            depth += 1
        elif qml[i] == "}":
            depth -= 1
        i += 1
    line = qml.count("\n", 0, m.start()) + 1
    blocks.append((line, qml[m.start():i]))

check("Text blocks found", len(blocks) >= 60)
check("no RichText/StyledText anywhere in Music QML",
      "RichText" not in qml and "StyledText" not in qml)

# Sinks whose text expression carries backend/file/remote data.
dynamic = re.compile(
    r"text:\s*[^}]*?(modelData|Music\.|win\.trackByPath|"
    r"sideRow\.label|btn\.label|tagSheet\.|batchSheet\.|"
    r"lyricsSourceName)", re.S)
bad = [(ln, b) for ln, b in blocks
       if dynamic.search(b) and "textFormat: Text.PlainText" not in b]
for ln, _ in bad:
    print(f"FAIL dynamic Text sink at Main.qml:{ln} lacks PlainText")
check(f"all dynamic Text sinks PlainText ({len(bad)} bad)",
      not bad)

for needle, name in [
    ("Music.radioTitle", "ICY radio title sink present"),
    ("trackRow.modelData.title", "track title sink present"),
    ("lyricRow.modelData.text", "lyrics sink present"),
    ("Music.playbackError", "playback error sink present"),
]:
    check(name, needle in qml)
check("backend consumer contract documented",
      "batch756" in backend and "PlainText" in backend)

print(f"{checks} checks, {len(failures)} failure(s)")
sys.exit(1 if failures else 0)
