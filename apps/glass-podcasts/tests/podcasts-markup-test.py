#!/usr/bin/env python3
# Security batch781: remote RSS/Atom text must never render as
# QML AutoText markup. Feed/episode titles and dates are stored
# verbatim by FeedParse (XML entities decode: &lt;img ...&gt;
# becomes a literal <img ...> string), the feed title is also
# persisted as the subscription title shown in SidebarItem, and
# error embeds network/XML error text. A feed whose title is
# <img src="http://127.0.0.1:8080/x.png">Show was parsed as rich
# text and fetched on display -- a loopback/LAN presence beacon
# from merely opening/refreshing a subscribed feed. Every
# dynamic Text sink must pin textFormat: Text.PlainText.
# Harness is NOT VM proof.
import pathlib, re, sys
import xml.etree.ElementTree as ET

root = pathlib.Path(__file__).resolve().parents[3]
fails = []

def text_blocks(src):
    blocks = []
    for m in re.finditer(r'\bText\s*\{', src):
        i, depth, j = m.end(), 1, m.end()
        while j < len(src) and depth:
            if src[j] == '{': depth += 1
            elif src[j] == '}': depth -= 1
            j += 1
        blocks.append(src[i:j])
    return blocks

def check_file(rel, needles):
    src = (root / rel).read_text()
    blocks = text_blocks(src)
    missing = []
    for n in needles:
        hit = [b for b in blocks if n in b]
        if not hit or not all('textFormat: Text.PlainText' in b for b in hit):
            missing.append(n)
    print(f"{rel}: {len(needles)} dynamic sinks, {len(missing)} lacking PlainText")
    for n in missing:
        print(f"  MISSING: {n}")
    if missing:
        fails.append(rel)
    else:
        print(f"PASS {rel} dynamic Text sinks PlainText")

check_file("apps/glass-podcasts/qml/Main.qml", [
    "text: Podcasts.error",
    "Podcasts.feedTitle.length > 0 ? Podcasts.feedTitle",
    "text: win.plain(epCol.modelData.title)",
    "epCol.modelData.date",
    "epCol.modelData.summary",
])
check_file("apps/glass-ui/qml/SidebarItem.qml", [
    "text: root.label",
    "root._hasBadge ? root.badge",
])

feedparse = (root / "apps/glass-podcasts/src/feedparse.h").read_text()
if "batch781" in feedparse and "PlainText" in feedparse:
    print("PASS feedparse consumer contract comment (batch781)")
else:
    print("FAIL feedparse consumer contract comment (batch781)")
    fails.append("contract")

# Payload proof: entity-escaped markup in a feed title decodes to
# a literal <img> string in the stored title (what QML receives).
title = ET.fromstring(
    '<rss><channel><title>&lt;img src="http://127.0.0.1:8080/x.png"&gt;Show'
    '</title></channel></rss>').findtext('./channel/title')
if title == '<img src="http://127.0.0.1:8080/x.png">Show':
    print("PASS entity-escaped feed title decodes to literal <img> payload")
else:
    print(f"FAIL payload decode: {title!r}")
    fails.append("payload")

print(f"{len(fails)} FAIL" if fails else "ALL PASS")
sys.exit(1 if fails else 0)
