#!/usr/bin/env python3
"""Publish a compact list of installable desktop apps from Arch AppStream."""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import re
import tarfile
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


def package_index(sync):
    # Read the same official repository databases used by pacman. Stream
    # metadata only, never extract archive paths or download payloads.
    packages = {}
    for repo in ("core", "extra", "multilib"):
        db = sync / (repo + ".db")
        if not db.exists() and repo == "multilib":
            continue
        with tarfile.open(db, "r|*") as archive:
            for entry in archive:
                if not entry.isfile() or not entry.name.endswith("/desc"):
                    continue
                if entry.size > 4 * 1024 * 1024:
                    raise ValueError("oversized repository description")
                fields = {}
                for block in archive.extractfile(entry).read().decode("utf-8").split("\n\n"):
                    key, _, value = block.partition("\n")
                    if key in ("%NAME%", "%DESC%", "%VERSION%"):
                        fields[key] = " ".join(value.split())
                name = fields["%NAME%"]
                if not re.fullmatch(r"[a-z0-9][a-z0-9@+._-]{0,254}", name):
                    raise ValueError(f"invalid package name in {repo}")
                packages.setdefault(name, [name, fields.get("%DESC%", "")[:220],
                                           repo, fields["%VERSION%"][:128]])
    if not packages or len(packages) > 40000:
        raise ValueError("unexpected official package count")
    return sorted(packages.values())


# Discover fetches a single small page at a time. Keep the complete v1
# document for package search and clients installed before paging.
PAGE_SIZE = 48


def publish_pages(output, apps):
    directory = output.parent / "store-paged-v1"
    directory.mkdir(exist_ok=True)
    version = hashlib.sha256(json.dumps(apps, sort_keys=True).encode()).hexdigest()
    for start in range(0, len(apps), PAGE_SIZE):
        page = start // PAGE_SIZE
        block = dict(schema=1, page=page, total=len(apps), revision=version,
                     apps=apps[start:start + PAGE_SIZE])
        dest = directory / f"{page}.json"
        tmp = dest.with_suffix(".tmp")
        tmp.write_text(json.dumps(block, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
        tmp.replace(dest)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--source", type=Path, default=Path("/usr/share/swcatalog/xml"))
    parser.add_argument("--sync", type=Path, help="directory with official pacman sync databases")
    args = parser.parse_args()
    result = generate(args.source)
    if args.sync:
        result["packages"] = package_index(args.sync)
        print(len(result["packages"]), "official Arch packages indexed")
    payload = json.dumps(result, ensure_ascii=False, separators=(",", ":")).encode()
    if len(payload) > 4 * 1024 * 1024 or len(result["apps"]) > 20000:
        raise ValueError("catalogue exceeds Store limits")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    tmp = args.output.with_suffix(".tmp")
    tmp.write_bytes(payload)
    publish_pages(args.output, result["apps"])
    tmp.replace(args.output)
    print(f'{len(result["apps"])} packages in {args.output}')
