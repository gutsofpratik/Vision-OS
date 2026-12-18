#!/usr/bin/env python3
"""Structural lint for kwin-glass shaders. NOT a GLSL compiler.

Checks what can be checked without glslang: #version present, balanced
delimiters (comments stripped), every declared uniform actually used,
main() present, no banned asset references. Real compilation happens on
the Arch host with glslangValidator — see effects/kwin-glass/README.md.
"""
import re
import sys
from pathlib import Path

SHADER_DIR = Path(__file__).resolve().parent.parent / "effects/kwin-glass/shaders"
BANNED = re.compile(r"apple|microsoft|sf[- ]?pro|segoe", re.I)


def strip_comments(src: str) -> str:
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    return re.sub(r"//[^\n]*", "", src)


def lint(path: Path) -> list[str]:
    errors = []
    raw = path.read_text()
    src = strip_comments(raw)
    if "#version" not in src:
        errors.append("missing #version")
    if "void main" not in src:
        errors.append("missing main()")
    for open_c, close_c in [("{", "}"), ("(", ")"), ("[", "]")]:
        if src.count(open_c) != src.count(close_c):
            errors.append(f"unbalanced {open_c}{close_c}: "
                          f"{src.count(open_c)} vs {src.count(close_c)}")
    for m in re.finditer(r"uniform\s+\w+\s+(\w+)\s*;", src):
        name = m.group(1)
        if len(re.findall(rf"\b{name}\b", src)) < 2:
            errors.append(f"uniform {name} declared but never used")
    # Banned references only count outside comments explaining the ban.
    if BANNED.search(src):
        errors.append("banned asset reference in code")
    return errors


def main() -> int:
    shaders = sorted(SHADER_DIR.glob("*.frag")) + sorted(SHADER_DIR.glob("*.vert"))
    if not shaders:
        print(f"error: no shaders under {SHADER_DIR}", file=sys.stderr)
        return 1
    failed = 0
    for shader in shaders:
        errors = lint(shader)
        if errors:
            failed += 1
            for e in errors:
                print(f"{shader.name}: {e}")
        else:
            print(f"{shader.name}: ok (structural only)")
    print(f"{len(shaders)} shaders, {failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
