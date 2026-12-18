#!/usr/bin/env python3
"""Structural QML lint fallback when qmllint is unavailable.
Checks balanced braces/brackets/parens (string/comment aware), import lines,
and that every QML file is listed in shell/CMakeLists.txt. This is NOT a
QML compiler and does not type-check — labelled honestly in check-shell.sh.
"""
import pathlib, re, sys
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "shell/qml")
cmake = (root.parent / "CMakeLists.txt").read_text()
errors = []
for f in sorted(root.glob("*.qml")):
    src = f.read_text()
    if f"qml/{f.name}" not in cmake:
        errors.append(f"{f.name}: not listed in CMakeLists.txt QML_FILES")
    if "import QtQuick" not in src:
        errors.append(f"{f.name}: missing 'import QtQuick'")
    # strip strings and line comments, then balance-check
    stripped = re.sub(r'"(?:\\.|[^"\\])*"', '""', src)
    stripped = re.sub(r"//.*", "", stripped)
    stack = []
    pairs = {"}": "{", "]": "[", ")": "("}
    for i, ch in enumerate(stripped):
        if ch in "{[(": stack.append(ch)
        elif ch in pairs:
            if not stack or stack.pop() != pairs[ch]:
                errors.append(f"{f.name}: unbalanced '{ch}' near offset {i}"); break
    if stack:
        errors.append(f"{f.name}: unclosed {stack}")
    if "pragma Singleton" in src and "QT_QML_SINGLETON_TYPE" not in cmake:
        errors.append(f"{f.name}: singleton not marked in CMakeLists.txt")
for e in errors: print("LINT:", e)
print(f"structural lint: {len(list(root.glob('*.qml')))} QML files, {len(errors)} error(s)")
sys.exit(1 if errors else 0)
