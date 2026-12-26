#!/usr/bin/env python3
# Security batch761: archive-controlled text must never render as
# QML AutoText markup. Entry names, the archive file name, source
# paths, conflict names, status and password-sheet text all come
# from an untrusted archive / file name verbatim (backend.cpp row
# "name" is the stored entry name); a name carrying
# <img src="http://127.0.0.1:8080/x.png"> was parsed as rich text
# and fetched on merely listing the archive. Every dynamic Text
# sink in Archive Main.qml, plus the shared GlassTitle title /
# subtitle (Arc.archiveName / archiveInfo), must be PlainText.
# Static audit (no Qt6 dev in sandbox after reboot; disclosed,
# not a fetch probe). scripts/security-guards-test.py D452 pins
# the same contract.
import pathlib
import re
import sys

root = pathlib.Path(__file__).resolve().parents[3]
qml = (root / "apps/glass-archive/qml/Main.qml").read_text()
title = (root / "apps/glass-ui/qml/GlassTitle.qml").read_text()
backend = (root / "apps/glass-archive/src/backend.cpp").read_text()

failures = []


def check(name, ok):
    print(("PASS " if ok else "FAIL ") + name)
    if not ok:
        failures.append(name)


def text_blocks(src):
    """Yield (line, body) for each `Text { ... }` block."""
    for m in re.finditer(r"(?<![\w.])Text\s*\{", src):
        i = m.end() - 1
        depth = 0
        j = i
        while j < len(src):
            c = src[j]
            if c in "\"'":
                j += 1
                while j < len(src) and src[j] != c:
                    j += 2 if src[j] == "\\" else 1
            elif src.startswith("//", j):
                nl = src.find("\n", j)
                j = len(src) if nl < 0 else nl
                continue
            elif c == "{":
                depth += 1
            elif c == "}":
                depth -= 1
                if depth == 0:
                    break
            j += 1
        yield src[: m.start()].count("\n") + 1, src[i : j + 1]


def is_dynamic(body):
    m = re.search(r"(?<![\w.])text:\s*(.+)", body, re.S)
    if not m:
        return False
    # The text expression only: stop at the next property line so
    # colour/visibility bindings cannot make a static label dynamic.
    kept = []
    for line in m.group(1).splitlines():
        if kept and re.match(
            r"\s*(color:|font\.|anchors\.|width:|height:|elide:|"
            r"wrapMode:|visible:|horizontalAlignment:|"
            r"maximumLineCount:|lineHeight:|rightPadding:|"
            r"Accessible\.|id:)",
            line,
        ):
            break
        kept.append(line)
    expr = "\n".join(kept)
    # Pure static qsTr("...") / literal with no interpolation.
    if ".arg(" not in expr and re.match(
            r'qsTr\("[^"]*"\)\s*($|[;\n}])', expr.strip()):
        return False
    if re.match(r'"[^"]*"\s*($|[;\n}])', expr.strip()):
        return False
    # Output-dynamic only: a static label chosen by a dynamic
    # condition (password hint, create note) carries no file text.
    return bool(
        re.search(
            r"modelData|pf\.placeholder|win\.filter|"
            r"win\.formatDetail|Arc\.status|Arc\.passwordError|"
            r"\.arg\(\s*(Arc\.|win\.)",
            expr,
        )
    )


dynamic = [(ln, b) for ln, b in text_blocks(qml) if is_dynamic(b)]
check(f"archive dynamic Text sinks found ({len(dynamic)} >= 18)",
      len(dynamic) >= 18)
missing = [ln for ln, b in dynamic
           if "textFormat: Text.PlainText" not in b]
check(f"every dynamic archive sink is PlainText (missing: {missing})",
      not missing)
for marker in ("row.modelData.name", "srow.modelData.name",
               "srow.modelData.path", "Arc.status",
               "Arc.passwordArchiveName", "Arc.passwordError",
               "Arc.extractConflictDestination"):
    check(f"sink present: {marker}", marker in qml)
check("GlassTitle title+subtitle PlainText (archiveName sink)",
      title.count("textFormat: Text.PlainText") >= 2
      and "batch761" in title)
check("backend consumer contract comment (batch761)",
      "batch761" in backend and "PlainText" in backend)
check("no RichText/AutoText opt-in in archive QML",
      "Text.RichText" not in qml and "Text.AutoText" not in qml
      and "Text.StyledText" not in qml)

print(f"\n{len(failures)} failure(s)" if failures else "\nALL PASS")
sys.exit(1 if failures else 0)
