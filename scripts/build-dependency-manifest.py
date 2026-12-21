#!/usr/bin/env python3
"""Build install-dependencies.json: the dependency list the
installer fetches (Pratik, Dec 21 2026: "ek dependency list banao
GitHub me usse fetch krte rahega" -- no fixed names baked into the
installer, it keeps fetching the list).

Published every generation at the stable URL
  https://gutsofpratik.github.io/Vision-OS/x86_64/install-dependencies.json
listing the FULL pacstrap closure (scripts/install-targets.txt
+ every dependency): package name, exact filename, download URL,
sha256, size, and the generation id. The installer downloads
exactly those files, verifies sha256, and pacstraps from the
local set -- it never resolves names against a rolling DB, so a
generation flip or Arch mirror roll cannot 404 it mid-install.

Download URLs:
  * Vision packages: the Pages pacman repo (previous generations'
    files are retained there, so a manifest fetched just before a
    flip still completes).
  * Arch packages: archive.archlinux.org, which keeps every
    published version at a permanent URL, with the current mirror
    URL as fallback. sha256 in the manifest verifies either.

Usage: build-dependency-manifest.py <glass-repo-dir> <out-json> <generation>
Arch host/container only (pacman resolves the closure).
"""
import datetime
import hashlib
import json
import os
import re
import subprocess
import sys
import tarfile
import tempfile

PAGES_BASE = "https://gutsofpratik.github.io/Vision-OS/x86_64/"
ARCHIVE_BASE = "https://archive.archlinux.org/packages/"


def parse_desc(text):
    fields, key = {}, None
    for line in text.splitlines():
        if line.startswith("%") and line.endswith("%"):
            key = line.strip("%")
            fields[key] = []
        elif line.strip() and key:
            fields[key].append(line.strip())
    return {k: v[0] if len(v) == 1 else v for k, v in fields.items()}


def main():
    glass_dir, out_json, generation = sys.argv[1], sys.argv[2], sys.argv[3]
    glass_dir = os.path.abspath(glass_dir)
    targets = [ln.strip() for ln in open("scripts/install-targets.txt")
               if ln.strip() and not ln.strip().startswith("#")]
    if not targets:
        sys.exit("error: no install targets")
    # repo-add the fresh glass packages so pacman can resolve
    # glass deps; the sign job re-creates this DB for publishing.
    pkgs = sorted(f for f in os.listdir(glass_dir)
                  if ".pkg.tar." in f and not f.endswith(".sig"))
    if not pkgs:
        sys.exit("error: no glass packages in " + glass_dir)
    subprocess.run(["repo-add", os.path.join(glass_dir, "visionos.db.tar.gz")]
                   + [os.path.join(glass_dir, p) for p in pkgs],
                   check=True, capture_output=True)

    with tempfile.TemporaryDirectory() as tmp:
        os.makedirs(os.path.join(tmp, "db", "sync"))
        conf = os.path.join(tmp, "pacman.conf")
        with open(conf, "w") as fh:
            fh.write(f"""[options]
Architecture = auto
ParallelDownloads = 10
SigLevel = Required DatabaseOptional
LocalFileSigLevel = Optional
DBPath = {tmp}/db/
CacheDir = {tmp}/cache/
GPGDir = /etc/pacman.d/gnupg/
[core]
Include = /etc/pacman.d/mirrorlist
[extra]
Include = /etc/pacman.d/mirrorlist
[multilib]
Include = /etc/pacman.d/mirrorlist
[visionos]
SigLevel = Optional
Server = file://{glass_dir}
""")
        subprocess.run(["pacman", "--config", conf, "-Sy", "--noconfirm"],
                       check=True)
        # Empty local DB: -Sp prints the download URL of every
        # package in the full closure, not just uninstalled ones.
        out = subprocess.run(
            ["pacman", "--config", conf, "-Sp", "--noconfirm"] + targets,
            check=True, capture_output=True, text=True).stdout
        mirror_url = {}
        for line in out.splitlines():
            line = line.strip()
            if "://" in line:
                mirror_url[os.path.basename(line)] = line
        if not mirror_url:
            sys.exit("error: pacman -Sp resolved an empty closure")

        # sha256/size for Arch packages from the synced DBs.
        db_info = {}
        sync_dir = os.path.join(tmp, "db", "sync")
        for db_name in os.listdir(sync_dir):
            if not db_name.endswith(".db"):
                continue
            with tarfile.open(os.path.join(sync_dir, db_name)) as tar:
                for member in tar.getmembers():
                    if not member.name.endswith("/desc"):
                        continue
                    desc = parse_desc(
                        tar.extractfile(member).read().decode())
                    if "FILENAME" in desc:
                        db_info[desc["FILENAME"]] = desc

    packages, missing = [], []
    for filename in sorted(mirror_url):
        local = os.path.join(glass_dir, filename)
        if os.path.exists(local):
            h = hashlib.sha256()
            with open(local, "rb") as fh:
                for chunk in iter(lambda: fh.read(1 << 20), b""):
                    h.update(chunk)
            name = re.match(r"^(.+?)-\d", filename).group(1)
            packages.append({
                "name": name, "filename": filename,
                "download_url": PAGES_BASE + filename,
                "sha256": h.hexdigest(),
                "size": os.path.getsize(local),
                "source": "visionos"})
        elif filename in db_info:
            desc = db_info[filename]
            name = desc["NAME"]
            packages.append({
                "name": name, "filename": filename,
                "download_url": f"{ARCHIVE_BASE}{name[0]}/{name}/{filename}",
                "mirror_url": mirror_url[filename],
                "sha256": desc["SHA256SUM"],
                "size": int(desc["CSIZE"]),
                "source": "arch"})
        else:
            missing.append(filename)
    if missing:
        sys.exit(f"error: closure files with no DB metadata: {missing}")
    names = {p["name"] for p in packages}
    absent = [t for t in targets if t not in names]
    if absent:
        sys.exit(f"error: install targets missing from closure: {absent}")
    # The installer exists ONLY on the live ISO (Pratik
    # Dec 21 23:17 IST): if it ever enters the pacstrap
    # closure, fail the publish instead of installing it.
    if "glass-installer" in names:
        sys.exit("error: glass-installer in install closure; "
                 "installer must stay live-ISO-only")

    # Installer self-update set (Pratik, Dec 21 19:52 IST):
    # additive schema-1 field so the live installer can update
    # ITSELF on launch (exact files + sha256, same contract).
    # NOT pacstrap targets -- the installed system never gets
    # the installer. glass-ui/glass-icon-theme are already in
    # the closure; reuse those entries. Older installers ignore
    # the field, so in-flight installs are unaffected.
    by_name = {p["name"]: p for p in packages}
    self_update = []
    for name in ("glass-installer", "glass-ui", "glass-icon-theme"):
        if name in by_name:
            self_update.append(by_name[name])
            continue
        candidates = [f for f in pkgs
                      if re.match(rf"^{re.escape(name)}-\d", f)]
        if len(candidates) != 1:
            sys.exit(f"error: self-update package {name}: "
                     f"{len(candidates)} files in {glass_dir}")
        filename = candidates[0]
        local = os.path.join(glass_dir, filename)
        h = hashlib.sha256()
        with open(local, "rb") as fh:
            for chunk in iter(lambda: fh.read(1 << 20), b""):
                h.update(chunk)
        self_update.append({
            "name": name, "filename": filename,
            "download_url": PAGES_BASE + filename,
            "sha256": h.hexdigest(),
            "size": os.path.getsize(local),
            "source": "visionos"})

    manifest = {
        "schema": 1,
        "generation": generation,
        "created_utc": datetime.datetime.now(datetime.timezone.utc)
                       .strftime("%Y-%m-%dT%H:%M:%SZ"),
        "pacstrap_targets": targets,
        "packages": packages,
        "package_count": len(packages),
        "total_bytes": sum(p["size"] for p in packages),
        "installer_self_update": self_update,
    }
    with open(out_json, "w") as fh:
        json.dump(manifest, fh, indent=2)
        fh.write("\n")
    print(f"manifest: generation {generation}, {len(packages)} packages "
          f"({sum(1 for p in packages if p['source'] == 'visionos')} visionos, "
          f"{sum(1 for p in packages if p['source'] == 'arch')} arch), "
          f"{manifest['total_bytes'] / 2**30:.2f} GiB")


if __name__ == "__main__":
    main()
