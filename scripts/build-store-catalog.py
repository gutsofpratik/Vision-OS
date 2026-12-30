#!/usr/bin/env python3
"""Publish a compact list of installable desktop apps from Arch AppStream."""
import argparse
import gzip
import json
from pathlib import Path
import re
import xml.etree.ElementTree as ET


def generate(source):
    rows = {}
    for repo in ("core", "extra"):
        with gzip.open(source / (repo + ".xml.gz")) as stream:
            for _, node in ET.iterparse(stream, events=("end",)):
                if node.tag != "component":
                    continue
                if node.get("type") in ("desktop-application", "gui-application", "application"):
                    def field(tag, limit):
                        lang = "{http://www.w3.org/XML/1998/namespace}lang"
                        value = next((v.text for v in node.findall(tag) if lang not in v.attrib), "")
                        return " ".join((value or "").split())[:limit]
                    package = field("pkgname", 256)
                    name, summary = field("name", 160), field("summary", 420)
                    if name and summary and re.fullmatch(r"[a-z0-9][a-z0-9@+._-]{0,254}", package):
                        rows.setdefault(package, dict(package=package, name=name, summary=summary,
                            categories=sorted({c.text for c in node.findall("categories/category")
                                               if c.text and len(c.text) <= 64})[:32]))
                node.clear()
    if not rows:
        raise ValueError("no installable desktop applications")
    return dict(schema=1, apps=sorted(rows.values(), key=lambda r: r["name"].casefold()))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--source", type=Path, default=Path("/usr/share/swcatalog/xml"))
    args = parser.parse_args()
    result = generate(args.source)
    payload = json.dumps(result, ensure_ascii=False, separators=(",", ":")).encode()
    if len(payload) > 4 * 1024 * 1024 or len(result["apps"]) > 20000:
        raise ValueError("catalogue exceeds Store limits")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    tmp = args.output.with_suffix(".tmp")
    tmp.write_bytes(payload)
    tmp.replace(args.output)
    print(f'{len(result["apps"])} packages in {args.output}')
