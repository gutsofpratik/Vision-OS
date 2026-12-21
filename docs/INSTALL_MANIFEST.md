# Dependency-manifest installation

Pratik, Dec 21, 2026: *"Fix name mat rakho na, ek dependency
list banao GitHub me, usse fetch krte rahega na bhai"* — the
installer hardcodes **no package names, filenames or versions**.
A dependency list lives on GitHub; the installer fetches it
fresh at install start and installs exactly what it says.

Why: package filenames are generation-versioned and every
publish replaces the previous files, so pacstrapping from the
rolling repo races the publish — a database fetched minutes
earlier points at deleted files and install dies on
`requested URL returned error: 404` at 18% (Dec 20/21). With a
manifest, a generation flip mid-install is handled by
re-fetching the list and resuming from the new filenames
automatically; the user never sees that failure.

## Flow (installer side, implemented)

1. Fetch `https://gutsofpratik.github.io/Vision-OS/x86_64/install-dependencies.json`
   fresh at install start, before any destructive step.
2. Download every listed file (database + full closure) into
   `/var/cache/glass-installer/install-repo`, skipping files
   already there at exact size (resume).
3. Verify sha256 of every file against the manifest. A
   mismatch deletes the bad file, re-fetches the manifest and
   resumes (max 5 re-fetches).
4. A download 404 (generation flipped) likewise re-fetches the
   manifest and resumes from the new list; unchanged files are
   kept, only changed files move.
5. Only after every file verifies: erase/partition/mount, then
   `pacstrap -C <file://-only config> /mnt <manifest targets>`.
   No `pacman -Sy`, no rolling mirrors during install. The
   rolling `[visionos]` repo remains for post-install updates.
6. Offline fallback only: a complete install repo on the
   ISO/live medium (`glassos/install-repo/x86_64` on the ISO or
   `/usr/share/glass-installer/install-repo/x86_64`) with the
   same `install-dependencies.json` layout, used only if the manifest
   cannot be fetched.

## Manifest schema (packaging publishes this)

Published every generation by
`scripts/build-dependency-manifest.py` (packaging lane,
8aa0e85) at the stable URL above; targets come from
`scripts/install-targets.txt`, the single source of truth.
The installer consumes exactly this schema:

```json
{
  "schema": 1,
  "generation": "561.1",
  "created_utc": "2026-12-21T00:00:00Z",
  "pacstrap_targets": ["base", "linux", "glass-shell", "..."],
  "packages": [
    {"name": "glass-shell",
     "filename": "glass-shell-0.1.0.561.1-1-x86_64.pkg.tar.zst",
     "download_url": "https://gutsofpratik.github.io/Vision-OS/x86_64/glass-shell-0.1.0.561.1-1-x86_64.pkg.tar.zst",
     "sha256": "<64 hex>", "size": 3531912, "source": "visionos"},
    {"name": "linux", "filename": "linux-<ver>-x86_64.pkg.tar.zst",
     "download_url": "https://archive.archlinux.org/packages/l/linux/linux-<ver>-x86_64.pkg.tar.zst",
     "mirror_url": "https://<mirror>/linux-<ver>-x86_64.pkg.tar.zst",
     "sha256": "<64 hex>", "size": 123456789, "source": "arch"}
  ],
  "package_count": 0, "total_bytes": 0,
  "installer_self_update": [
    {"name": "glass-installer",
     "filename": "glass-installer-0.1.0.561.1-1-x86_64.pkg.tar.zst",
     "download_url": "https://gutsofpratik.github.io/Vision-OS/x86_64/glass-installer-0.1.0.561.1-1-x86_64.pkg.tar.zst",
     "sha256": "<64 hex>", "size": 1234567, "source": "visionos"},
    {"name": "glass-ui", "...": "same entry shape"},
    {"name": "glass-icon-theme", "...": "same entry shape"}
  ]
}
```

Rules the installer enforces: schema 1; `pacstrap_targets`
non-empty, unique, every target present in `packages`; exact
basename filenames, no duplicates, no path traversal; sha256
+ size per file; every `download_url`/`mirror_url` https and
ending in `/<exact filename>`. `mirror_url` is optional —
absent on `visionos` entries, present on `arch` entries.
Filenames are exact Arch basenames, so an **epoch colon is
part of the filename** (`avahi-1:0.9rc5-2-x86_64.pkg.tar.zst`;
gen571.1 carries 51 such entries) and parsers must accept
`:` — rejecting it was the Dec 21 12:44 "manifest package
entry invalid" failure on a conformant manifest. Packaging
validates every generation against this schema before deploy
(`scripts/validate-install-manifest.py`, wired into the
packages workflow; a deviation fails the publish).
`packages` is the **full
pacstrap closure**. There is no database entry: after
checksum verification the installer runs `repo-add` locally
over the downloaded files, then pacstraps the manifest
targets from that `file://` repo. Download failure tries
`mirror_url` first, then re-fetches the manifest and resumes.
Publish order (packaging): package files first, manifest
last, previous generations retained — a manifest fetched just
before a flip still completes.

`installer_self_update` (additive, Dec 21 19:52 IST) lists
`glass-installer` + its Vision deps at this generation so the
live installer can update **itself** on launch: fetch manifest,
compare versions, download exactly those files, sha256-verify,
`pacman -U`, re-exec — once per boot, offline proceeds with the
bundled build. It is **not** part of the pacstrap closure (the
installed system never gets the installer), older installers
ignore it, and a malformed set disables only self-update, never
the install. The publish-time validator checks it when present.

## Publishing checklist (packaging lane)

1. Each generation build: assemble the closure (glass packages
   of that generation + Arch packages at the mirror state used),
   `repo-add visionos-install.db.tar.gz *.pkg.tar.zst`.
2. Emit `install-dependencies.json` with exact current
   filenames/URLs/sha256/sizes and publish it at the Pages root
   alongside the repo, in the same deploy as the package files
   it names, so a fetched manifest always matches live files.
3. Arch package URLs: point at a mirror/archive location that
   serves the exact filename; if it rotates, the installer's
   re-fetch picks up the next manifest automatically.
4. For ISOs: place the same repo directory + `install-dependencies.json`
   at `glassos/install-repo/x86_64` on the ISO for the offline
   fallback. No ISO is cut by this change.
