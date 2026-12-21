#!/usr/bin/env python3
"""Validate install-dependencies.json against docs/INSTALL_MANIFEST.md.

Publish-time gate (packaging lane, Dec 21 2026): the packages
workflow runs this immediately after building the manifest, so a
manifest that deviates from the documented schema fails the
publish instead of reaching the installer on Pratik's VM.

Schema 1 (docs/INSTALL_MANIFEST.md):
  {schema: 1, generation, created_utc, pacstrap_targets[],
   packages[{name, filename, download_url, mirror_url?,
             sha256, size, source}], package_count, total_bytes}

Rules enforced, entry by entry:
  * pacstrap_targets non-empty, unique, every target present in
    packages (full pacstrap closure);
  * filenames are exact basenames, no duplicates, no path
    traversal -- an Arch epoch colon IS part of the exact
    filename (avahi-1:0.9rc5-2-x86_64.pkg.tar.zst) and is
    allowed; gen571.1 carries 51 such entries and the
    installer's filename regex rejecting ':' was the Dec 21
    12:44 "manifest package entry invalid" failure, not a
    manifest deviation;
  * sha256 is 64 lowercase hex, size a positive int;
  * source is "visionos" or "arch"; mirror_url is optional
    (absent on visionos entries, present on arch entries) and,
    when present, a string;
  * every download_url/mirror_url is https and ends with
    "/<exact filename>";
  * package_count/total_bytes agree with the entries.

Usage: validate-install-manifest.py <manifest.json> [generation]
Exit 0 = conforms; exit 1 = deviations listed on stderr.
"""
import json
import re
import sys

NAME_RE = re.compile(r"^[a-z0-9][a-z0-9@._+-]*$")
# Exact Arch/Vision basename. ':' is the epoch separator and is
# part of real filenames; '/' and '..' stay forbidden.
FILE_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9@._+:-]*$")
SHA_RE = re.compile(r"^[0-9a-f]{64}$")
CREATED_RE = re.compile(r"^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}Z$")


def validate(manifest, generation=None):
    errors = []
    if not isinstance(manifest, dict):
        return ["manifest is not a JSON object"]
    if manifest.get("schema") != 1:
        errors.append(f"schema is {manifest.get('schema')!r}, not 1")
    gen = manifest.get("generation")
    if not isinstance(gen, str) or not gen:
        errors.append("generation missing/not a string")
    elif generation is not None and gen != generation:
        errors.append(f"generation {gen!r} != expected {generation!r}")
    created = manifest.get("created_utc")
    if not isinstance(created, str) or not CREATED_RE.match(created):
        errors.append(f"created_utc {created!r} not ISO-8601 UTC")

    targets = manifest.get("pacstrap_targets")
    if not isinstance(targets, list) or not targets:
        errors.append("pacstrap_targets missing/empty")
        targets = []
    for t in targets:
        if not isinstance(t, str) or not NAME_RE.match(t):
            errors.append(f"target {t!r} invalid")
    if len(targets) != len(set(targets)):
        errors.append("pacstrap_targets has duplicates")

    packages = manifest.get("packages")
    if not isinstance(packages, list) or not packages:
        errors.append("packages missing/empty")
        packages = []

    seen_names, seen_files = set(), set()
    for i, p in enumerate(packages):
        where = f"packages[{i}]"
        if not isinstance(p, dict):
            errors.append(f"{where}: not an object")
            continue
        name = p.get("name")
        if isinstance(name, str) and name:
            where = f"packages[{i}] {name}"
        if not isinstance(name, str) or not NAME_RE.match(name):
            errors.append(f"{where}: name {name!r} invalid")
        elif name in seen_names:
            errors.append(f"{where}: duplicate name")
        else:
            seen_names.add(name)

        filename = p.get("filename")
        if (not isinstance(filename, str) or not FILE_RE.match(filename)
                or ".." in filename or "/" in filename
                or not filename.endswith((".pkg.tar.zst", ".pkg.tar.xz"))):
            errors.append(f"{where}: filename {filename!r} invalid")
            filename = None
        elif filename in seen_files:
            errors.append(f"{where}: duplicate filename {filename}")
        else:
            seen_files.add(filename)

        sha = p.get("sha256")
        if not isinstance(sha, str) or not SHA_RE.match(sha):
            errors.append(f"{where}: sha256 {sha!r} not 64 lowercase hex")
        size = p.get("size")
        if not isinstance(size, int) or isinstance(size, bool) or size <= 0:
            errors.append(f"{where}: size {size!r} not a positive int")
        source = p.get("source")
        if source not in ("visionos", "arch"):
            errors.append(f"{where}: source {source!r} not visionos/arch")

        for key in ("download_url", "mirror_url"):
            if key not in p:
                if key == "download_url":
                    errors.append(f"{where}: download_url missing")
                continue  # mirror_url is optional (visionos entries)
            url = p[key]
            if not isinstance(url, str) or not url.startswith("https://"):
                errors.append(f"{where}: {key} {url!r} not https")
            elif filename and not url.endswith("/" + filename):
                errors.append(
                    f"{where}: {key} does not end with /<filename>: {url}")

    # Installer self-update set: additive, optional for older
    # manifests; when present it must be a valid entry list
    # carrying glass-installer (Pratik, Dec 21 19:52 IST).
    su = manifest.get("installer_self_update")
    if su is not None:
        if not isinstance(su, list) or not su:
            errors.append("installer_self_update not a non-empty list")
            su = []
        su_names = set()
        for i, p in enumerate(su):
            where = f"installer_self_update[{i}]"
            if not isinstance(p, dict):
                errors.append(f"{where}: not an object")
                continue
            name = p.get("name")
            if not isinstance(name, str) or not NAME_RE.match(name):
                errors.append(f"{where}: name {name!r} invalid")
            elif name in su_names:
                errors.append(f"{where}: duplicate name")
            else:
                su_names.add(name)
            filename = p.get("filename")
            if (not isinstance(filename, str)
                    or not FILE_RE.match(filename)
                    or ".." in filename or "/" in filename
                    or not filename.endswith(
                        (".pkg.tar.zst", ".pkg.tar.xz"))):
                errors.append(f"{where}: filename {filename!r} invalid")
                filename = None
            sha = p.get("sha256")
            if not isinstance(sha, str) or not SHA_RE.match(sha):
                errors.append(f"{where}: sha256 invalid")
            size = p.get("size")
            if (not isinstance(size, int) or isinstance(size, bool)
                    or size <= 0):
                errors.append(f"{where}: size invalid")
            if p.get("source") != "visionos":
                errors.append(f"{where}: source not visionos")
            url = p.get("download_url")
            if not isinstance(url, str) or not url.startswith("https://"):
                errors.append(f"{where}: download_url not https")
            elif filename and not url.endswith("/" + filename):
                errors.append(
                    f"{where}: download_url does not end with "
                    f"/<filename>: {url}")
        if su and "glass-installer" not in su_names:
            errors.append(
                "installer_self_update has no glass-installer")

    for t in targets:
        if t not in seen_names:
            errors.append(f"target {t!r} missing from packages closure")
    if manifest.get("package_count") != len(packages):
        errors.append(
            f"package_count {manifest.get('package_count')!r} "
            f"!= {len(packages)} entries")
    total = sum(p["size"] for p in packages
                if isinstance(p, dict) and isinstance(p.get("size"), int)
                and not isinstance(p.get("size"), bool))
    if manifest.get("total_bytes") != total:
        errors.append(
            f"total_bytes {manifest.get('total_bytes')!r} != {total}")
    return errors


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    with open(sys.argv[1]) as fh:
        manifest = json.load(fh)
    errors = validate(manifest, sys.argv[2] if len(sys.argv) == 3 else None)
    if errors:
        for e in errors:
            print(f"::error::manifest deviation: {e}", file=sys.stderr)
        sys.exit(1)
    pkgs = manifest["packages"]
    print(f"manifest ok: generation {manifest['generation']}, "
          f"{len(pkgs)}/{len(pkgs)} entries conform "
          f"({sum(1 for p in pkgs if p['source'] == 'visionos')} visionos, "
          f"{sum(1 for p in pkgs if p['source'] == 'arch')} arch, "
          f"{sum(1 for p in pkgs if ':' in p['filename'])} epoch filenames)")


if __name__ == "__main__":
    main()
