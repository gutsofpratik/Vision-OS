#!/usr/bin/env python3
"""Regression guards for the H3/M3/M1/M2 security fixes.

H3: iso-release.yml token split -- only the publish job (which
    checks out nothing and runs no repository code) may hold
    contents:write; preflight/build stay contents:read.
M3: Settings pkexec staging TOCTOU -- no content may be staged to
    a user-writable cache path for root to install by pathname;
    root installs go through the argv-content vi() helper and
    secrets through stdin.
M1: no click-to-unlock lock fallback; locking is refused without
    PAM and only PAM success clears the lock.
M2: logind Lock/PrepareForSleep engagement + auth backoff exist.
S1: identity from getpwuid(getuid()), never $USER/$LOGNAME --
    Settings userName (pkexec chpasswd + SDDM autologin
    steering), familyLocationDir (pkexec-created shared dir),
    shell userName/userFullName (PAM lock + /run/media path).
S2: GLASS_SETTINGS_*_ROOT test hooks honoured only under the
    real home/temp via gatedTestRoot, else the system path.
Wi-Fi: nmcli password via --ask + stdin, never argv.
Sleep: logind delay inhibitor held/released/reacquired.
N1: Notes decrypted session copies under a per-process
    mkdtemp 0700 root, never the predictable
    /tmp/glass-notes-unlocked path (symlink pre-plant);
    legacy path removed without following a symlink.
F1: Files whole-archive extraction refuses link/special
    entries before extracting, passes
    --no-same-permissions/--no-same-owner, and strips
    setuid/setgid/sticky afterwards.
F2: Files/archivebrowse tool runs drain stdout+stderr
    concurrently (no pipe-buffer deadlock on big listings
    or stderr floods).
D1: idle autolock engages in the shell (kscreenlockerrc
    Autolock/Timeout/LockGrace, evdev timestamps + logind
    IdleHint fallback, watcher reload) -- kscreenlocker is
    disabled, so without this the Settings row never locks.
D2: Settings pkexec + root tool resolved only in trusted
    system dirs, root shell PATH fixed, pkexec env sanitized.
D3: Notes decrypted/.enc writes via mkstemp+rename (never
    follow a planted symlink), attachment/enc names from
    stored metadata basename-sanitised, share PDF O_EXCL.
D4: Wi-Fi password stdin-only (above) + redacted from tool
    output, line-break passwords refused for --ask.
A1: Archive extraction link-entry pre-check (normalised
    write-through, special entries in every format,
    unverifiable zip link listing refuses, pre-existing
    destination symlink ancestor refuses) +
    --no-same-permissions and the 07000 setuid sweep,
    like Files F1.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
failures = []


def check(name, ok, detail=""):
    print(("ok  " if ok else "FAIL") + f" {name}" + (f" -- {detail}" if detail and not ok else ""))
    if not ok:
        failures.append(name)


def read(rel):
    return (ROOT / rel).read_text()


# --- H3 -----------------------------------------------------------------
iso = read(".github/workflows/iso-release.yml")
jobs = re.split(r"\n  (?=\w[\w-]*:\n)", iso.split("jobs:", 1)[1])
by_job = {}
for chunk in jobs:
    m = re.match(r"([\w-]+):", chunk.strip())
    if m:
        by_job[m.group(1)] = chunk
check("H3 jobs split", set(by_job) == {"preflight", "build", "publish"},
      str(sorted(by_job)))
for job in ("preflight", "build"):
    check(f"H3 {job} read-only",
          "contents: read" in by_job.get(job, "")
          and "contents: write" not in by_job.get(job, ""))
check("H3 publish write-only job",
      "contents: write" in by_job.get("publish", ""))
check("H3 publish checks out nothing",
      "actions/checkout" not in by_job.get("publish", ""))
check("H3 publish verifies parts sha256",
      "sha256sum" in by_job.get("publish", ""))
check("H3 existing-ISO check matches split parts",
      "startswith(want)" in iso)

# --- M3 -----------------------------------------------------------------
for rel in ("apps/glass-settings/src/settingsbackend.cpp",
            "apps/glass-settings/src/personalinputbackend.cpp"):
    src = read(rel)
    check(f"M3 {pathlib.Path(rel).name} no cache staging",
          "CacheLocation" not in src)
    check(f"M3 {pathlib.Path(rel).name} no root install-by-pathname",
          "install -D" not in src and '"-D"' not in src)
    check(f"M3 {pathlib.Path(rel).name} vi() helper present",
          "kRootInstallFn" in src and "mktemp" in src)
settings = read("apps/glass-settings/src/settingsbackend.cpp")
check("M3 no staged secret file", "stageSecretFile" not in settings
      and "vision-secret" not in settings)
check("M3 chpasswd secret on stdin", "stdinData" in settings)

# --- M1/M2 --------------------------------------------------------------
lock_qml = read("shell/qml/LockScreen.qml")
check("M1 no prototype unlock", "prototypeUnlock" not in lock_qml)
unlocks = []
for qml in (ROOT / "shell/qml").glob("*.qml"):
    if qml.name == "ShellState.qml":
        continue  # forceUnlock() definition (batch737 F8)
    if "ShellState.forceUnlock()" in qml.read_text() \
            or "locked = false" in qml.read_text():
        unlocks.append(qml.name)
# D106: Main.qml invisible-lock watchdog is the ONE other
# unlock -- only when no lock surface presented in 8s, logged.
# Pin its exact shape so no other Main unlock can hide here.
_main_m1 = read("shell/qml/Main.qml")
check("M1 only LockScreen (PAM success) unlocks",
      sorted(unlocks) == ["LockScreen.qml", "Main.qml"]
      and _main_m1.count("ShellState.forceUnlock()") == 1  # batch737
      and "invisible lock: no lock surface presented" in _main_m1
      and "lockSurfacePresented" in _main_m1,
      str(unlocks))
state = read("shell/qml/ShellState.qml")
check("M1 requestLock refuses without PAM",
      "requestLock" in state and "System.authAvailable" in state)
for rel in ("shell/qml/MenuBar.qml", "shell/qml/SearchOverlay.qml",
            "shell/qml/Wallpaper.qml"):
    check(f"M1 {pathlib.Path(rel).name} uses requestLock",
          "requestLock()" in read(rel)
          and "locked = true" not in read(rel))
system = read("shell/src/systemcontroller.cpp")
check("M2 logind Lock + PrepareForSleep watched",
      "PrepareForSleep" in system and "lockRequested" in system
      and "session/auto" in system)
check("M2 auth backoff", "m_authCooldownUntilMs" in system)
check("M2 LockedHint mirrored", "SetLockedHint" in system)

# --- C1 signing ---------------------------------------------------------
for rel in ("profile/pacman.conf", "profile/airootfs/etc/pacman.conf",
            "apps/glass-installer/src/safety.h", "README.md"):
    src = read(rel)
    visionos = src.split("[visionos]")[-1]
    check(f"C1 {rel} [visionos] never TrustAll",
          "SigLevel = Optional TrustAll" not in visionos.split("[")[0])
pkgs_yml = read(".github/workflows/packages.yml")
check("C1 sign job isolated (no checkout in sign job)",
      "VISIONOS_SIGNING_KEY" in pkgs_yml
      and pkgs_yml.split("  sign:")[1].split("  publish:")[0]
          .count("actions/checkout") == 0)
installer_root = read("profile/airootfs/usr/local/bin/glass-installer-root")
check("C1 installer-root forwards no caller args to root Qt",
      '"$@"' not in installer_root and "$@" not in installer_root
      # Fixed argv launch (D70 socket-retry loop): binary path is
      # pinned, launched with zero arguments. The GLASS_INSTALLER_*
      # overrides are harness-only -- pkexec strips the env.
      and 'installer_bin="${GLASS_INSTALLER_BIN:-/usr/bin/glass-installer}"'
          in installer_root
      and '"$installer_bin" &' in installer_root)
check("C1 installer-root strips plugin/env code-exec hooks",
      all(k in installer_root for k in
          ("LD_PRELOAD", "QT_PLUGIN_PATH", "QML2_IMPORT_PATH")))
check("installer has no dry-run/preview env (Pratik Dec 20)",
      "VISION_INSTALLER_DRY_RUN" not in installer_root)
installer_src = "".join(read(f"apps/glass-installer/{rel}") for rel in
                        ("src/main.cpp", "src/backend.cpp",
                         "src/backend.h", "qml/Main.qml"))
_backend = read("apps/glass-installer/src/backend.cpp")
check("installer chowns new user in chroot, never host-side (Dec 20)",
      '{"chown", username' not in _backend
      and '"arch-chroot", "/mnt", "chown"' in _backend)
check("installer copies no stale live session/config over package files",
      "sessionSrc" not in _backend and "supervisorSrc" not in _backend
      and '"/etc/xdg/"' not in _backend
      and '"/usr/share/wayland-sessions/glass.desktop",' not in _backend)
check("installer pacstrap never lists nonexistent systemd-boot pkg",
      '"systemd-boot"' not in _backend
      # Dec 21: targets come from the fetched dependency
      # manifest, never a hardcoded list in the installer.
      and '"pacstrap", "-C"' in _backend
      and '"/mnt", "base"' not in _backend)
check("installer failure surfaces real error + drains output",
      "m_stepOutput" in _backend
      and "target not found" in _backend
      and "Step failed: %1 (exit %2)" in _backend)
check("installer log auto-scrolls to newest line",
      "scrollToEnd" in read("apps/glass-installer/qml/Main.qml")
      and "onContentHeightChanged: if (followTail) scrollToEnd()" in  # batch1002
          read("apps/glass-installer/qml/Main.qml"))
check("installer verifies install before finishing (Dec 20)",
      "Verifying the installation" in _backend
      and "/mnt/boot/EFI/BOOT/BOOTX64.EFI" in _backend)
check("installer has no dry-run or typed ERASE (Pratik Dec 20)",
      "dryRun" not in installer_src
      and "VISION_INSTALLER_DRY_RUN" not in installer_src
      and "Type ERASE" not in installer_src
      and "dryRunGate" not in read("apps/glass-installer/src/safety.h"))
sign_job = pkgs_yml.split("  sign:")[1].split("  publish:")[0]
check("C1 sign container pinned by digest",
      "archlinux@sha256:" in sign_job
      and "archlinux:latest" not in sign_job)
# Pratik Dec 20 2026: signing is opportunistic only, never a
# publish gate. Guard the opposite of the old fail-closed check:
# no refusal path, and the unsigned fallback must stay present.
check("C1 sign opportunistic, never blocks publish",
      "refusing unsigned publish" not in sign_job
      and "publishing UNSIGNED" in sign_job
      and "repo-add visionos.db.tar.gz" in sign_job)
# Pratik Dec 21 2026 install design: "ek dependency list banao
# GitHub me usse fetch krte rahega" -- every generation publishes
# install-dependencies.json (full pacstrap closure, exact
# filenames + URLs + sha256) at a stable Pages URL; installer
# fetches the list, never resolves against a rolling DB. Files
# first, manifest last; previous generations retained on Pages so
# a manifest fetched just before a flip still completes.
check("dependency manifest published every generation, manifest last",
      "build-dependency-manifest.py" in pkgs_yml
      and "install-dependencies.json" in pkgs_yml
      and pkgs_yml.index("Attach packages to release")
          < pkgs_yml.index("Attach dependency manifest last")
      and "archive.archlinux.org" in read("scripts/build-dependency-manifest.py"))
check("Pages retains previous generations (flip safeguard)",
      "Retain previous generations in Pages repo" in pkgs_yml
      and 'RETAIN_GENERATIONS: "10"' in pkgs_yml
      and 'PRUNE_KEEP_PREV: "10"' in pkgs_yml
      and 'PRUNE_KEEP_PREV: "0"' not in pkgs_yml)
_targets = [ln.strip() for ln in read("scripts/install-targets.txt").splitlines()
            if ln.strip() and not ln.strip().startswith("#")]
# Dec 21 installer side landed: pacstrap targets come from the
# fetched manifest, so the installer must carry NO hardcoded
# list; packaging/install-targets.txt is the single source the
# manifest builder reads.
check("install targets single source (file, installer list-free)",
      len(_targets) == 68 and "systemd-boot" not in _targets  # 69 - libva-mesa-driver (merged into mesa; Build #730 manifest gate)
      and "grub" in _targets and "efibootmgr" in _targets
      and "plymouth" in _targets
      and '"pacstrap", "-C"' in _backend
      and '"/mnt", "base"' not in _backend
      and "pacstrap_targets" in read("scripts/build-dependency-manifest.py"))
for rel in ("profile/pacman.conf", "profile/airootfs/etc/pacman.conf",
            "apps/glass-installer/src/safety.h", "README.md"):
    visionos = read(rel).split("[visionos]")[-1].split("[")[0]
    # Signing deferred (Pratik, Dec 20, 2026): [visionos] is
    # Optional everywhere client-side; Required locks installs out.
    check(f"C1 {rel} [visionos] Optional (signing deferred)",
          "SigLevel = Optional" in visionos
          and "Required TrustedOnly" not in visionos)
_keyring_install = read("packaging/glass-keyring/glass-keyring.install")
check("C1 glass-keyring scriptlet reverses to Optional, never Required",
      "SigLevel = Optional" in _keyring_install
      and "Required TrustedOnly" not in _keyring_install
      and "PGPSIG" not in _keyring_install
      and "install=glass-keyring.install" in read(
          "packaging/glass-keyring/PKGBUILD"))
check("C1 glass-keyring shipped + trusted fingerprint",
      "glass-keyring" in pkgs_yml
      and "756C1E5EE276672E7F7893DCB25CA2FA0C531761"
          in read("packaging/glass-keyring/visionos-trusted"))

# --- S1 identity ----------------------------------------------------------
for rel in ("apps/glass-settings/src/settingsbackend.cpp",
            "apps/glass-settings/src/personalinputbackend.cpp",
            "shell/src/systemcontroller.cpp",
            "shell/src/shellprefs.h"):
    src = read(rel)
    check(f"S1 {pathlib.Path(rel).name} no $USER/$LOGNAME identity",
          'qEnvironmentVariable("USER")' not in src
          and 'qEnvironmentVariable("LOGNAME")' not in src)
    check(f"S1 {pathlib.Path(rel).name} getpwuid(getuid()) identity",
          "getpwuid(getuid())" in src)
check("S1 /run/media from uid identity",
      '"/run/media/")+user' in system
      and "const QString user=userName()" in system)
check("S1 app-limit script id -un, not $USER",
      '$(\\"$id\\" -un)' in settings and r'\"$USER\"' not in settings)

# --- S2 gated test roots ----------------------------------------------------
for rel in ("apps/glass-settings/src/settingsbackend.cpp",
            "apps/glass-settings/src/personalinputbackend.cpp"):
    src = read(rel)
    name = pathlib.Path(rel).name
    check(f"S2 {name} gatedTestRoot defined",
          "static QString gatedTestRoot(" in src
          and "canonicalFilePath" in src
          and 'QStringLiteral("/tmp")' in src
          and "pw->pw_dir" in src)
    check(f"S2 {name} no direct GLASS_SETTINGS_*_ROOT env read",
          not re.search(r'qEnvironmentVariable\(\s*"GLASS_SETTINGS_[A-Z_]*_ROOT"',
                        src))
    roots = re.findall(r'"(GLASS_SETTINGS_[A-Z_]*_ROOT)"', src)
    gated = re.findall(
        r'gatedTestRoot\(\s*"(GLASS_SETTINGS_[A-Z_]*_ROOT)"', src)
    check(f"S2 {name} every test root gated",
          sorted(roots) == sorted(gated),
          f"roots={sorted(roots)} gated={sorted(gated)}")

# --- Wi-Fi password stdin ---------------------------------------------------
check("Wi-Fi no password in nmcli argv",
      'QStringLiteral("password") <<' not in settings
      and 'QStringLiteral("password"), pw' not in settings
      and 'args << QStringLiteral("password")' not in settings)
check("Wi-Fi nmcli --ask + stdin password",
      settings.count('QStringLiteral("--ask")') >= 3
      and "password.toUtf8()" in settings
      and "hotspotPw.toUtf8()" in settings)

# --- Sleep delay inhibitor ----------------------------------------------------
check("Sleep delay inhibitor held/released/reacquired",
      '"Inhibit"' in system.replace("QStringLiteral(", '"')
      and 'QStringLiteral("delay")' in system
      and "m_sleepInhibitFd" in system
      and "acquireSleepInhibitor" in system
      and "releaseSleepInhibitor" in system)

# --- N1 Notes private temp --------------------------------------------------
notes = read("apps/glass-notes/src/backend.cpp")
check("N1 session root is mkdtemp 0700",
      "makePrivateTempDir" in notes and "::mkdtemp" in notes
      and "0700" in notes and "ensureSessionTempDir" in notes)
check("N1 no predictable session path writes",
      'QStringLiteral("/glass-notes-unlocked/")' not in notes
      and "mkpath(sessionTempDir" not in notes)
check("N1 legacy cleanup never follows symlink",
      "removeTreeNoFollow" in notes and "::lstat" in notes)
check("N1 share PDF dir is mkdtemp, not predictable",
      'makePrivateTempDir(QStringLiteral("glass-notes-share"))'
      in notes)

# --- F1 Files extraction ------------------------------------------------------
files = read("apps/glass-files/src/filesmodel.cpp")
browse = read("apps/glass-files/src/archivebrowse.cpp")
# a82f74c moved the sweep/monitor/removal into extractsweep.h
# (fd-relative, identity-pinned); judge that header, not the
# old filesmodel.cpp literals.
sweep = read("apps/glass-files/src/extractsweep.h")
check("F1 link/special pre-check before extract",
      "hasLinkOrSpecial" in files and "hasLinkOrSpecial" in browse
      and "isHardlink" in browse)
check("F1 no-same-permissions/owner on extract",
      'QStringLiteral("--no-same-permissions")' in files
      and 'QStringLiteral("--no-same-owner")' in files)
check("F1 setuid strip sweep after extract",
      "ExtractSweep::sanitise" in files
      and "sanitise" in sweep and "07000" in sweep
      and "O_NOFOLLOW" in sweep)
check("F1 unzip never keeps setuid/owner (-K/-X absent)",
      'QStringLiteral("-K")' not in files
      and 'QStringLiteral("-X")' not in files)
check("F1 zip-bomb limits (count/total/per-file/ratio/free)",
      "ExtractSweep::Limits" in files and "struct Limits" in sweep
      and "maxEntries" in sweep and "maxTotalBytes" in sweep
      and "maxFileBytes" in sweep and "maxRatio" in sweep
      and "rawEntryCount" in files
      and "totalUncompressed" in files
      and "bytesAvailable" in files)
check("F1 extraction size monitor + partial-tree removal",
      "ExtractSweep::withinLimits" in files
      and "withinLimits" in sweep
      and "watchdogTripped" in files
      and files.count("ExtractSweep::removeTree") >= 3
      and "removeTree" in sweep and "identity" in sweep)
check("F1 tool option env scrubbed (UNZIP/TAR_OPTIONS)",
      # batch81: list form, same removes (see D111)
      '"UNZIP"' in files and '"TAR_OPTIONS"' in files
      and '"UNZIP"' in browse
      and "env.remove(QLatin1String(name))" in files
      and "env.remove(QLatin1String(name))" in browse)
check("F1 EOCD count-lie cannot hide central records",
      "recordsParsed" in browse
      and "recordsParsed != count" in browse)
check("F1 capability xattr stripped in sweep",
      "security.capability" in sweep
      and "fremovexattr" in sweep)

# --- F2 concurrent pipe drain ---------------------------------------------------
check("F2 filesmodel drains both pipes concurrently",
      "runToolDrained" in files
      and files.count("runToolDrained(") >= 4
      and "readAllStandardOutput" in files
      and "readAllStandardError" in files)
check("F2 archivebrowse runTool drains stderr unconditionally",
      "const QByteArray err = proc.readAllStandardError();"
      in browse)

# --- A1 Archive extraction ------------------------------------------------------
archive = read("apps/glass-archive/src/backend.cpp")
check("A1 normalised write-through pre-check",
      "normalisedEntryPath" in archive
      and "writes through link" in archive)
check("A1 special entries refused in every format",
      "attrsTypeChar" in archive
      and "special file entry" in archive)
check("A1 unverifiable zip link listing refuses",
      "could not be verified for link entries" in archive)
check("A1 destination symlink ancestor refuses",
      "is not a real folder" in archive)
check("A1 no-same-permissions/owner on tar extract",
      'QStringLiteral("--no-same-permissions")' in archive
      and 'QStringLiteral("--no-same-owner")' in archive)
check("A1 setuid sweep strips 07000 + removes specials",
      "07000" in archive and "specialRemoved" in archive)
check("A1 unzip never keeps setuid/owner (-K/-X absent)",
      'QStringLiteral("-K")' not in archive
      and 'QStringLiteral("-X")' not in archive)
check("A1 zip-bomb limits (count/total/per-file/ratio/free)",
      "ExtractLimits" in archive and "bombRefusal" in archive
      and "maxRatio" in archive and "bytesAvailable" in archive)
check("A1 extraction size monitor + partial cleanup",
      "extractTreeWithinLimits" in archive
      and "cleanupPartialExtract" in archive
      and "m_extractMonitor" in archive)
check("A1 tool option env scrubbed (UNZIP/TAR_OPTIONS)",
      'env.remove(QString::fromLatin1(name))' in archive
      and '"UNZIP"' in archive and '"TAR_OPTIONS"' in archive
      and "scrubbedEnvironment(exe)" in archive)
check("A1 tar no-acls/no-xattrs + capability strip",
      'QStringLiteral("--no-acls")' in archive
      and 'QStringLiteral("--no-xattrs")' in archive
      and "security.capability" in archive)

# --- D1 idle autolock ---------------------------------------------------------
check("D1 shell reads Autolock/Timeout/LockGrace",
      "Daemon/Autolock" in system and "Daemon/Timeout" in system
      and "Daemon/LockGrace" in system
      and "reloadIdleAutolock" in system
      and "checkIdleAutolock" in system)
check("D1 idle source evdev timestamps + logind IdleHint",
      "drainIdleEvdev" in system and "IdleSinceHintMono" in system
      and "idleAutolockDue" in system)
check("D1 autolock emits lockRequested (PAM gate downstream)",
      system.count("emit lockRequested()") >= 3)
check("D1 Settings row reads shipped /etc/xdg fallback",
      'etcRootDir() + QStringLiteral("/xdg/kscreenlockerrc")'
      in settings)

# --- D2 pkexec hardening --------------------------------------------------------
personal = read("apps/glass-settings/src/personalinputbackend.cpp")
for name, src in (("settingsbackend", settings),
                  ("personalinputbackend", personal)):
    check(f"D2 {name} trustedExe + hardenPkexec",
          "static QString trustedExe(" in src
          and "static bool hardenPkexec(" in src
          and '"/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"'
              in src)
    check(f"D2 {name} sanitized pkexec env",
          "sanitizedPkexecEnv" in src
          and "setProcessEnvironment(sanitizedPkexecEnv())" in src)
check("D2 exeOr trusted-only", "const QString exe = trustedExe(name);"
      in settings)
check("D2 root shell PATH prefixed",
      'QStringLiteral("PATH=") + kTrustedPath' in settings
      and 'QStringLiteral("PATH=") + kTrustedPath' in personal)

# --- D3 Notes no-follow temp writes ---------------------------------------------
check("D3 mkstemp+rename no-follow writes",
      "writeFileNoFollow" in notes and "::mkstemp" in notes
      and "::rename" in notes and "copyFileNoFollow" in notes)
check("D3 stored attachment/enc names sanitised",
      "attachmentFileName" in notes
      and "safeStoredFileName" in notes
      and notes.count("safeStoredFileName(") >= 5)
check("D3 share PDF O_EXCL", "O_EXCL" in notes and "O_NOFOLLOW" in notes)
check("D3 no QFile::copy into session/attachment dirs",
      "QFile::copy(" not in notes)

# --- D4 Wi-Fi secret handling -----------------------------------------------------
check("D4 stdin secrets redacted from tool output",
      "auto redact" in settings and "redact(QString::fromUtf8" in settings)
check("D4 line-break Wi-Fi password refused",
      settings.count("Wi-Fi passwords cannot contain a line break") >= 2)


# --- D5 secret/update tools trusted-only (batch22 P1-3) ---------------------
# nmcli gets the Wi-Fi password on stdin; checkupdates/pacman decide
# the update pane. Neither backend may PATH-resolve them (or the
# fakeroot checkupdates shells out to): trustedExe only, fixed
# trusted PATH for children, honest refusal when absent.
for name, src in (("settingsbackend", settings),
                  ("personalinputbackend", personal)):
    check(f"D5 {name} trustedOnlyTool nmcli/checkupdates/pacman",
          "static bool trustedOnlyTool(" in src
          and 'program == QStringLiteral("nmcli")' in src
          and 'program == QStringLiteral("checkupdates")' in src
          and 'program == QStringLiteral("pacman")' in src
          and "trustedExe(program)" in src
          and "trustedToolEnv(exe)" in src)
    for tool in ("nmcli", "checkupdates", "pacman", "fakeroot"):
        check(f"D5 {name} no PATH lookup for {tool}",
              f'findExecutable(QStringLiteral("{tool}"))' not in src)
check("D5 update pre-checks trusted",
      'trustedExe(QStringLiteral("checkupdates"))' in settings
      and 'trustedExe(QStringLiteral("fakeroot"))' in settings
      and 'trustedExe(QStringLiteral("pacman"))' in settings
      and 'trustedExe(QStringLiteral("nmcli"))' in personal)
check("D5 auto-update unit fixed PATH",
      '"Environment=PATH=%3\\n"' in settings)

# --- D6 lock-ready presented proof + extended trusted list --------
# P2-2: guard unmaps only on per-output frameSwapped proof, never
# a timed callLater assumption; hotplug downgrades ready.
shell_main = read("shell/qml/Main.qml")
lock_qml = read("shell/qml/LockScreen.qml")
lockstate = read("shell/src/lockstate.h")
sysctl = read("shell/src/systemcontroller.cpp")
check("D6 no timed lock-ready assumption",
      "noteLockReady" not in shell_main
      and "noteLockReady" not in sysctl)
check("D6 per-output presented proof",
      "onFrameSwapped" in lock_qml
      and "noteLockSurfacePresented" in lock_qml
      and "lockReadyProven" in lockstate
      and "lockReadyProven" in sysctl
      and "screenAdded" in sysctl)
for name, src in (("settingsbackend", settings),
                  ("personalinputbackend", personal)):
    for tool in ("systemctl", "busctl", "firewall-cmd",
                 "timedatectl", "cupsctl", "cryptsetup",
                 "flatpak", "bluetoothctl", "getent",
                 "resolvectl", "powerprofilesctl",
                 "efibootmgr", "snapper", "secret-tool"):
        check(f"D6 {name} trustedOnly {tool}",
              f'program == QStringLiteral("{tool}")' in src
              and f'findExecutable(QStringLiteral("{tool}"))'
                  not in src)


# --- D7 every runner applies the trusted list (batch30) --------
# D6 checked list membership only; personalinput runTool never
# consulted trustedOnlyTool, so its systemctl/pkill calls stayed
# PATH-resolved. Guard the routing, not just the list.
check("D7 runTool trusted routing",
      "static bool runTool" in personal
      and personal.count("trustedOnlyTool(program)") >= 3
      and "p.start(program, args)" not in personal)
for name, src in (("settingsbackend", settings),
                  ("personalinputbackend", personal)):
    for tool in ("pactl", "wpctl", "parec", "pkill", "lpstat",
                 "lpoptions", "upower", "testparm", "ss",
                 "uxplay"):
        check(f"D7 {name} trustedOnly {tool}",
              f'program == QStringLiteral("{tool}")' in src
              and f'findExecutable(QStringLiteral("{tool}"))'
                  not in src)
check("D7 uxplay no bare unit fallback",
      'uxplay = QStringLiteral("uxplay")' not in personal)
check("D7 lpstat/lpoptions trusted start",
      'trustedExe(QStringLiteral("lpstat"))' in personal
      and 'trustedExe(QStringLiteral("lpoptions"))' in personal
      and "lpstat.setProcessEnvironment(trustedToolEnv" in personal
      and "trustedToolEnv(" in personal
      and "lpoptionsExe" in personal)
# --- D8 input group keylog surface + crash-loop breaker --------
# Batch29 P2: no human user in "input" (persistent evdev read);
# seat ACL + honest evdev degradation instead. Existing installs
# migrated by glass-shell.install. Supervisor breaker stops the
# desktop/black flashing loop with an on-cover honest message.
installer = read("apps/glass-installer/src/backend.cpp")
customize = read("profile/airootfs/root/customize_airootfs.sh")
shell_install = read("packaging/glass-shell/glass-shell.install")
supervisor = read("profile/airootfs/usr/local/bin/glass-session-shell")
guard = read("shell/src/lockguard.cpp")
check("D8 installer useradd has no input group",
      '"wheel,render,video"' in installer
      and "video,input" not in installer)
check("D8 live useradd has no input group",
      "scanner,input" not in customize
      and "scanner input" not in customize)
check("D8 existing installs drop input group",
      "_drop_input_group" in shell_install
      and 'gpasswd -d "$user" input' in shell_install
      and '"$uid" -lt 1000' in shell_install)
check("D8 crash-loop breaker + honest marker",
      '"$crashes" -ge 8' in supervisor
      and "glass-crash-loop" in supervisor
      and "keeps crashing" in supervisor
      and 'breaker_nap "$pause_secs"' in supervisor
      and "crash-loop pause over" in supervisor)
# Lane B Dec 20 (signal 11 x8): live+unlocked breaker must not
# bury the installer under the exclusive-keyboard cover, the
# first pause caps at 60 s, a guard missing at start is
# retried by the main loop, glass-session never execs an
# unchecked supervisor path, and .install refuses a directory
# destination (mv -f into it used to succeed silently).
session = read("profile/airootfs/usr/local/bin/glass-session")
check("D8 live breaker leaves installer usable",
      "live_session" in supervisor
      and "archisolabel" in supervisor
      and "glass-installer-autostart.service" in supervisor
      and "live_unlocked" in supervisor)
check("D8 first breaker pause capped",
      "breaker_trips" in supervisor
      and "pause_secs=60" in supervisor)
check("D8 late guard retried in main loop",
      "lockguard now available" in supervisor)
check("D8 session supervisor fallback checked",
      "SUPERVISOR_STAGED" in session
      and '[[ ! -x "$SUPERVISOR_BIN" ]]' in session)
check("D8 install refuses directory destination",
      '[ -d "$dest" ]' in shell_install
      and "refusing to stage" in shell_install)
check("D8 stable requires heartbeat tick",
      '"$ticked" -eq 1' in supervisor)
check("D8 guard paints crash-loop message",
      "readCrashLoop" in guard and "crashMessage" in guard)



# --- D9 batch31: crash-marker trust + breaker guard watch -----
# Marker is same-uid writable: only the supervisor template may
# reach the cover, rebuilt canonically. Breaker nap must keep
# the guard monitored; marker write must not follow a planted
# symlink. Scriptlet member list is root word-splitting: glob
# off + username validation + primary-group warning.
lockstate = read("shell/src/lockstate.h")
check("D9 crash marker canonical template only",
      "Vision shell keeps crashing (" in lockstate
      and "count < 8" in lockstate
      and "canonicalReason" in lockstate)
check("D9 breaker nap monitors guard",
      'breaker_nap "$pause_secs"' in supervisor
      and "during crash-loop pause" in supervisor
      and "\n    nap \"$pause_secs\"" not in supervisor
      and "\n    nap \"$BREAKER_SECS\"" not in supervisor)
check("D9 crash marker mktemp no symlink tmp",
      'mktemp "$runtime/.glass-crash-loop.XXXXXX"' in supervisor
      and "crashloop.tmp" not in supervisor)
check("D9 scriptlet glob off + username validation",
      "set -f" in shell_install
      and "[a-zA-Z_]*)" in shell_install
      and "has input as PRIMARY" in shell_install)


# --- D10 batch32: clamp normalization + name proof + evdev EOF ---
sysctl = read("shell/src/systemcontroller.cpp")
check("D10 clamp_secs strips leading zeros (octal trap)",
      'case "$v" in 0*) v="${v#0}"' in supervisor
      and '"${#v}" -gt 6' in supervisor)
check("D10 duplicate/empty output names fail closed",
      "currentOutputs.indexOf(name) != i" in lockstate
      and "allOutputs.indexOf(name) != i" in lockstate)
check("D10 evdev EOF treated as dead device",
      sysctl.count("n==0 || (n<0") == 2)


# --- D11 batch33: Dock quit identity + pinned/show honesty -----
apps = read("shell/src/appsmodel.cpp")
focused = read("shell/src/focusedapp.cpp")
check("D11 quitApp full canonical path, no basename match",
      "canonicalFilePath()==expected" in apps
      and "section(QLatin1Char('/'),-1)!=bin" not in apps)
check("D11 quitApp generic interpreter/wrapper refusal",
      "generic(baseName(program))" in apps
      and "generic(baseName(expected))" in apps)
check("D11 quitApp pidfd pins process (no PID-reuse kill)",
      "SYS_pidfd_open" in apps
      and "SYS_pidfd_send_signal" in apps
      and "::kill(pid_t(pid),SIGTERM)" not in apps)
check("D11 setDockPinned sync failure is honest",
      "s.status()!=QSettings::NoError" in apps)
check("D11 showInFiles empty desktopPath refused (no cwd)",
      "desktop.isEmpty()" in apps
      and 'endsWith(QStringLiteral(".desktop"))' in apps)


# --- D12 batch34: interpreter quit AND + strong identifier ---
check("D12 interpreter quit requires ALL identifying args",
      "if(!argv.contains(a.toUtf8())) match=false;" in apps
      and "if(argv.contains(a.toUtf8())) match=true;" not in apps)
check("D12 interpreter quit requires strong identifier",
      "bool strong=false;" in apps
      and "if(!strong) return false;" in apps)
srcinfo = read("scripts/check-srcinfo.py")
check("D12 check-srcinfo catches mangled conflict markers",
      "<{7,}" in srcinfo and "={7,}" in srcinfo)



# --- D13 lane C: watchdog never kills slow-but-alive -------
# Monotonic staleness (no wall-clock kill input), missing
# heartbeat stands down, phase budgets + CPU-advance extension.
shell_main = read("shell/src/main.cpp")
check("D13 supervisor monotonic, no EPOCHSECONDS kill input",
      "/proc/uptime" in supervisor and "EPOCHSECONDS" not in supervisor)
check("D13 missing heartbeat stands down",
      "standing down (absence is not a hang)" in supervisor)
check("D13 phase budgets + CPU extension",
      "LOADED_BUDGET" in supervisor and "EXEC_BUDGET" in supervisor
      and "CPU advancing" in supervisor
      and "phase=$phase_name stuck" in supervisor)
check("D13 shell heartbeat phase+mono record",
      "steady_clock" in shell_main and "writeHeartbeat(3)" in shell_main
      and "writeHeartbeat(0)" in shell_main)

# --- D14 lane A: probe finished() exactly once -------------
# startProbe synthesised finished() for ANY errorOccurred with
# state NotRunning; after the 3 s kill, errorOccurred(Crashed)
# AND the real finished() both fired, the handler ran twice and
# dereferenced the nulled probe member -- SIGSEGV x8 (Dec 20).
sysctl = read("shell/src/systemcontroller.cpp")
check("D14 startProbe synthesises finished only on FailedToStart",
      "if (err == QProcess::FailedToStart)" in sysctl
      and "pr->state() == QProcess::NotRunning)\n                             emit pr->finished" not in sysctl)
check("D14 probe handlers identity-guarded (no nulled deref)",
      all(f"if ({m} != probe) return;" in sysctl
          for m in ("m_wifiProbe", "m_btProbe", "m_volProbe"))
      and "m_wifiProbe->readAllStandardOutput" not in sysctl
      and "m_btProbe->readAllStandardOutput" not in sysctl
      and "m_volProbe->readAllStandardOutput" not in sysctl)

# --- D15 lane A: non-blocking shell startup -----------------
# Slow VMware startup must never read as a hang: bounded
# ticker during load, lazy panels, async Apps scan/icon index.
shell_main = read("shell/src/main.cpp")
check("D15 startup heartbeat ticker bounded + GUI handover",
      "startupTicker" in shell_main
      and "i < 360" in shell_main
      and "guiTicks >= 3" in shell_main)
shell_main_qml = read("shell/qml/Main.qml")
check("D15 panels persistent, no Loader (Dec 23 VM root)",
      "PanelHost {" not in shell_main_qml
      and "SearchOverlay {" in shell_main_qml
      and "ControlCentre {" in shell_main_qml)
check("D15 Apps scan/icon index off GUI thread",
      "scanApps" in apps
      and "buildIconIndex()" in apps
      and "if(!m_iconIndexBuilt) buildIconIndex" not in apps
      and "AppsModel::buildIconIndex" not in apps)


# --- D16 backend batch34: marker re-assertion -----------------
check("D16 lock marker re-asserted by authoritative shell",
      "staleUnlockedMarker" in lockstate
      and "lockMarkerNeedsRewrite" in lockstate
      and "reassertLockMarker" in sysctl
      and "m_markerTimer.start(1000)" in sysctl)
check("D16 crash marker cleared outside breaker only",
      "outside breaker" in supervisor
      and "breaker_nap" in supervisor)
check("D16 quitApp code-exec interpreter refusal",
      'a==QStringLiteral("-c")' in apps
      and 'a==QStringLiteral("--eval")' in apps)

# --- D17 security batch35: delta c46a67a4..3abf3698 --------
installer = read("apps/glass-installer/src/backend.cpp")
check("D17 empty-session lock spoof cleared + normalised",
      "m.session.isEmpty() || m.session == session" in lockstate
      and "return !session.isEmpty() && m.session != session"
      in lockstate)
check("D17 locked reassert re-evaluates ready every tick",
      "re-evaluate EVERY tick" in sysctl)
check("D17 Apps scan gate: no invokeMethod on dead model",
      "ScanGate" in apps and "gate->alive" in apps
      and "~AppsModel" in apps)
check("D17 joined/flag-value code-exec quit refused",
      "joinedCode" in apps and "seenStrong" in apps
      and 'a==QStringLiteral("eval")' in apps)
check("D17 crash-marker clear log rate-limited",
      "crash_clear_log_mono" in supervisor)
check("D17 installer step error line capped",
      "realError.left(300)" in installer)

# --- D18 security batch36: delta 3abf3698..58549c59 --------
settings_be = read("apps/glass-settings/src/settingsbackend.cpp")
store_be = read("apps/glass-store/src/backend.cpp")
check("D18 nothing+ignored not claimed up to date (both apps)",
      "nothingToDo && ignored" in settings_be
      and "nothingToDo && ignored" in store_be
      and "remain outdated" in settings_be
      and "remain outdated" in store_be)
check("D18 pacman outcome parsing line-anchored (both apps)",
      "hasExactLine" in settings_be and "hasExactLine" in store_be
      and "pacmanIgnoredCount" in settings_be
      and "pacmanIgnoredCount" in store_be
      and 'contains(\n                QStringLiteral("there is nothing to do"))'
          not in settings_be)
check("D18 pacman apply pinned LC_ALL=C (both apps, all branches)",
      settings_be.count("LC_ALL=C exec") == 2
      and "LC_ALL=C %3 -Syu" in store_be
      and 'LC_ALL=C exec \\"$1\\" -Syu' in store_be)
check("D18 store nothing-to-do rows not pruned",
      "if (!nothingToDo) pruneUpdateRows" in store_be)

# --- D19 security batch37: delta 5ea8ae23..359650b8 --------
check("D19 partial applied set never reads no-restart (both apps)",
      "applied.complete" in settings_be
      and "applied.complete" in store_be
      and "prevN == prevM" in settings_be
      and "prevN == prevM" in store_be)
check("D19 store parse truncation latches conservatively",
      "m_parseTruncated" in store_be
      and "m_parseTruncated = false" in store_be)
check("D19 settings restart set exact (no linux- prefix wolf)",
      "isRestartPackage" in settings_be
      and "nvidia-lts" in settings_be
      and "if (isCorePackage(n)) restart" not in settings_be)

# --- D20 security batch38: failed apply restart verdict -------
check("D20 failed apply keeps restart advice (settings)",
      "already applied before it failed" in settings_be
      and "pacmanAppliedNames(r.out)" in settings_be)
check("D20 failed apply latches restart (store)",
      "already applied" in store_be
      and store_be.count("restart/bootId") >= 2)
check("D20 nothing-applied failure earns no restart claim",
      "!applied.names.isEmpty()" in settings_be
      and "!applied.names.isEmpty()" in store_be)

# --- D21 security batch39: shared latch never hidden/erased ---
check("D21 settings failure keeps earlier latch note",
      "earlier update" in settings_be
      and settings_be.count("restartLatchActive()") >= 4)
check("D21 store re-reads shared latch (not loadCache only)",
      store_be.count("restartLatchState() == 1") >= 4
      and "st.sync(); // Store may have latched" in settings_be)
check("D21 empty boot id never erases valid latch (both apps)",
      "must not erase" in settings_be
      and "must not erase a valid latch" in store_be)
check("D21 store nothing-to-do surfaces pending restart",
      "nothingToDo && m_restartRequired" in store_be)

# --- D22 backend batch39: failed check keeps latch note -------
check("D22 settings failed check keeps earlier restart note",
      settings_be.count("restartLatchNote()") >= 4
      and "Update check failed" in settings_be)

# --- D23 security batch40: shell trusted tools ---------------
shell_sys = read("shell/src/systemcontroller.cpp")
shell_notif = read("shell/src/notificationserver.cpp")
shell_prefs = read("shell/src/shellprefs.h")
shell_trusted = read("shell/src/trustedtool.h")
settings_pi = read("apps/glass-settings/src/personalinputbackend.cpp")
_bare = re.compile(
    r'(?:start|setProgram|startDetached)\(\s*QStringLiteral\("'
    r'(?:nmcli|bluetoothctl|wpctl|pactl|brightnessctl|'
    r'kscreen-doctor|busctl|systemctl|loginctl|passwd|'
    r'systemd-inhibit|pw-dump)"\)')
check("D23 no bare trusted-tool spawn (shell+settings kwin)",
      not any(_bare.search(s) for s in
              (shell_sys, shell_notif, shell_prefs, settings_pi)))
check("D23 shell run/probe/session resolve trusted",
      shell_sys.count("GlassTrusted::resolveForSpawn") >= 6
      and "GLASS_SHELL_TEST_HARNESS" in shell_trusted
      and '"/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"'
          in shell_trusted)
check("D23 settings kwinReconfigure uses trusted busctl",
      "trustedExe(QStringLiteral(\"busctl\"))" in settings_pi)
# --- D24 backend batch40: preflight refusals keep latch note --
check("D24 settings preflight refusals keep earlier restart note",
      settings_be.count("restartLatchNote()") >= 8  # Dec 23: read-only pkexec check removed (never prompt)
      and "pkexec is not installed" in settings_be
      and "cannot be checked" in settings_be)
check("D24 store apply/check entry refreshes shared latch",
      store_be.count("restartLatchState() == 1") >= 6)
# --- D26 backend batch41: store watchdog never leaks ---------
_err = re.search(r"errorOccurred.*?\n    \}\);", store_be, re.S)
check("D26 store FailedToStart stops read-only watchdog",
      bool(_err) and "m_jobTimer.stop()" in _err.group(0))
_ro = re.search(r"const bool readOnly = (.*?);", store_be, re.S)
check("D26 store watchdog covers every read-only job",
      bool(_ro) and all(j in _ro.group(1) for j in (
          "dry run", "arch installed", "installed list",
          "sources list", "arch repos", "install history",
          "snapshot status")))
check("D26 store cancel kill bound to job instance",
      "m_jobSeq == seq" in store_be
      and "m_job == job" not in store_be)

# --- D25 security batch41: disks/files trusted tools ---------
disks_be = read("apps/glass-disks/src/backend.cpp")
files_be = read("apps/glass-files/src/filesmodel.cpp")
check("D25 disks tools never PATH-resolved",
      "findExecutable(QStringLiteral(\"lsblk\"))" not in disks_be
      and disks_be.count("trustedExe(QStringLiteral(") >= 11
      and "GLASS_DISKS_TEST_HARNESS" in disks_be
      and disks_be.count("trustedToolEnv(exe)") >= 2)
check("D25 files eject uses trusted udisksctl only",
      "trustedUdisksctl()" in files_be
      and "GLASS_FILES_TEST_HARNESS" in files_be
      and "15000, 65536, {}, true" in files_be)

# --- D27 backend batch42: failing check surfaces latch ------
_fail = re.search(r"if \(\(es != QProcess::NormalExit \|\| code != 0\) && !noUpdates\) \{(.*?)if \(m_job == QStringLiteral\(\"aur update check\"\)\)", store_be, re.S)
check("D27 store failure handler refreshes latch before early returns",
      bool(_fail) and "restartLatchState() == 1" in _fail.group(1)
      and "return;" not in _fail.group(1))
check("D27 store check-failure statuses carry latch note",
      store_be.count("m_status += latchNote;") >= 3
      and "restartNote = latchNote" in store_be)
# --- D28 security batch42: archive/files trusted tools -------
archive_be = read("apps/glass-archive/src/backend.cpp")
browse_be = read("apps/glass-files/src/archivebrowse.cpp")
check("D28 archive tools never PATH-resolved",
      all(f'findExecutable(QStringLiteral("{t}"))' not in archive_be
          for t in ("unzip", "tar", "7z", "zip"))
      and archive_be.count("trustedExe(") >= 10
      and "GLASS_ARCHIVE_TEST_HARNESS" in archive_be
      and archive_be.count("scrubbedEnvironment(exe)") >= 2
      and '"LD_"' in archive_be and '"UNZIP"' in archive_be)
check("D28 files archive tools trusted only",
      all(f'findExecutable(QStringLiteral("{t}"))' not in files_be
          for t in ("bsdtar", "unzip", "tar"))
      and files_be.count("trustedToolExe(") >= 3
      and files_be.count("{}, true") >= 3
      and "monitor, true" in files_be)
check("D28 archivebrowse tools trusted only",
      all(f'findExecutable(QStringLiteral("{t}"))' not in browse_be
          for t in ("bsdtar", "unzip", "tar"))
      and browse_be.count("trustedExe(QStringLiteral(") >= 5
      and "GLASS_FILES_TEST_HARNESS" in browse_be
      and '"LD_"' in browse_be and '"TAR_OPTIONS"' in browse_be)

# --- D29 backend batch43: permissions read watchdog ----------
check("D29 store permissions read steps watchdog-armed per step",
      "QTimer m_permTimer" in read("apps/glass-store/src/backend.h")
      and store_be.count("m_permTimer.start(60000)") == 1
      and "m_permProc.kill()" in store_be
      and "m_permEditProc.kill()" not in store_be)
check("D29 store permissions watchdog cannot leak or re-wedge",
      store_be.count("m_permTimer.stop()") >= 2
      and "m_permSteps.clear()" in store_be
      and "timed out after 60 seconds" in store_be)
# --- D30 security batch43: screenshot spectacle trusted only -
shot_be = read("apps/glass-screenshot/src/backend.cpp")
check("D30 screenshot spectacle never PATH-resolved",
      'findExecutable(QStringLiteral("spectacle"))' not in shot_be
      and shot_be.count("trustedSpectacle()") >= 3
      and "GLASS_SCREENSHOT_TEST_HARNESS" in shot_be
      and "scrubbedEnvironment()" in shot_be
      and '"LD_"' in shot_be)
# --- D31 backend batch44: FailedToStart surfaces restart latch -
_fts = re.search(r"connect\(&m_proc, &QProcess::errorOccurred.*?\n    \}\);",
                 store_be, re.S)
check("D31 store FailedToStart refreshes latch before branches",
      bool(_fts)
      and "restartLatchState() == 1" in _fts.group(0)
      and _fts.group(0).index("restartLatchState() == 1")
          < _fts.group(0).index("aur update check")
      and "+ latchNote" in _fts.group(0)
      and "m_restartRequired = false" not in _fts.group(0))
check("D31 store sibling failure exits refresh latch",
      store_be.count("restartLatchState() == 1") >= 11)

# --- D32 security batch44: camera ffmpeg trusted only -------
cam_be = read("apps/glass-camera/src/backend.cpp")
check("D32 camera ffmpeg never PATH-resolved",
      'findExecutable(QStringLiteral("ffmpeg"))' not in cam_be
      and cam_be.count("trustedFfmpeg()") >= 3
      and "GLASS_CAMERA_TEST_HARNESS" in cam_be
      and "setProcessEnvironment(scrubbedEnvironment())" in cam_be
      and '"LD_"' in cam_be)

# --- D33 backend batch45: successful exits surface latch ----
_fin = re.search(r"connect\(&m_proc, &QProcess::finished.*?"
                 r"if \(\(es != QProcess::NormalExit", store_be, re.S)
check("D33 store finished head refreshes latch (success exits too)",
      bool(_fin) and "restartLatchState() == 1" in _fin.group(0)
      and "m_restartRequired = false" not in _fin.group(0)
      and store_be.count("restartLatchState() == 1") >= 12)
check("D33 store success tail carries latch note once",
      "Terminal success status carries the latch note" in store_be
      and 'contains(QStringLiteral(' in store_be
      and "success exit, same as failure" in store_be)
# --- D34 security batch45: recorder tools trusted only -------
rec_be = read("apps/glass-recorder/src/backend.cpp")
check("D34 recorder pw-record/arecord never PATH-resolved",
      'findExecutable(QStringLiteral("pw-record"))' not in rec_be
      and 'findExecutable(QStringLiteral("arecord"))' not in rec_be
      and rec_be.count("trustedRecorderTool()") >= 3
      and "GLASS_RECORDER_TEST_HARNESS" in rec_be
      and "setProcessEnvironment(scrubbedEnvironment())" in rec_be
      and '"LD_"' in rec_be)

# --- D35 security batch46: photos tools trusted only ---------
photos_be = read("apps/glass-photos/src/backend.cpp")
check("D35 photos tesseract/speech never PATH-resolved",
      'findExecutable(\n        QStringLiteral("tesseract"))' not in photos_be
      and "findExecutable(tool)" not in photos_be
      and photos_be.count("trustedPhotosTool(") >= 4
      and "GLASS_PHOTOS_TEST_HARNESS" in photos_be
      and photos_be.count("setProcessEnvironment(scrubbedEnvironment())") >= 3
      and '"LD_"' in photos_be)
# --- D36 backend batch46: translate OCR hang watchdog -------
tr_be = read("apps/glass-translate/src/backend.cpp")
check("D36 translate ocr watchdog armed, stopped on every exit",
      "m_ocrTimeout->start(ocrTimeoutMs())" in tr_be
      and tr_be.count("m_ocrTimeout->stop()") >= 3
      and "hung->kill()" in tr_be
      and "timed out" in tr_be
      and "GLASS_TRANSLATE_OCR_TIMEOUT_MS" in tr_be)

# --- D37 security batch47: fonts fc-list trusted only --------
fonts_be = read("apps/glass-fonts/src/backend.cpp")
check("D37 fonts fc-list never PATH-resolved",
      'findExecutable(QStringLiteral("fc-list"))' not in fonts_be
      and fonts_be.count("trustedFontsTool(") >= 2
      and "GLASS_FONTS_TEST_HARNESS" in fonts_be
      and "setProcessEnvironment(scrubbedEnvironment())" in fonts_be
      and '"LD_"' in fonts_be)

# --- D38 backend batch47: translate transcribe watchdog -----
check("D38 translate transcribe watchdog armed, stopped on exit",
      "m_dictationTimeout->start(transcribeTimeoutMs())" in tr_be
      and "m_dictationTimeout->stop()" in tr_be
      and "hung->kill()" in tr_be
      and "Transcribing that recording timed out" in tr_be
      and "GLASS_TRANSLATE_TRANSCRIBE_TIMEOUT_MS" in tr_be)

# --- D39 security batch48: text spell checker trusted only ---
text_be = read("apps/glass-text/src/backend.cpp")
check("D39 text hunspell/aspell never PATH-resolved",
      'findExecutable(QStringLiteral("hunspell"))' not in text_be
      and 'findExecutable(QStringLiteral("aspell"))' not in text_be
      # batch67 deduped both spell sites into runSpellCheckers
      # (definition + one trusted/scrubbed spawn in the loop).
      and text_be.count("trustedTextTool(") >= 2
      and "GLASS_TEXT_TEST_HARNESS" in text_be
      and text_be.count("setProcessEnvironment(scrubbedEnvironment())") >= 1
      and '"LD_"' in text_be)
# --- D40 backend batch48: clock player FailedToStart ---------
clock_be = read("apps/glass-clock/src/backend.cpp")
check("D40 clock timer/preview FailedToStart clears state + error",
      clock_be.count("&QProcess::errorOccurred") >= 2
      and clock_be.count("QProcess::FailedToStart") >= 2
      and "m_timerRingUntilMs = 0;" in clock_be
      and clock_be.count("Sound player could not start") >= 2)
# --- D42 backend batch49: alarmd ring FailedToStart ----------
alarmd = read("apps/glass-clock/daemon/main.cpp")
check("D42 alarmd ring FailedToStart clears proc + ring deadline",
      "&QProcess::errorOccurred" in alarmd
      and "QProcess::FailedToStart" in alarmd
      and "m_ringProc != proc" in alarmd
      and "sound: player could not start" in alarmd)

# --- D41 security batch49: translate OCR tool trusted only --
check("D41 translate tesseract never PATH-resolved",
      "trustedTranslateTool(tool)" in tr_be
      and "GLASS_TRANSLATE_TEST_HARNESS" in tr_be
      and tr_be.count("setProcessEnvironment(scrubbedEnvironment())") >= 1
      and '"LD_"' in tr_be)

# --- D43 security batch50: translate speech tools trusted only -
check("D43 translate spd-say/espeak never PATH-resolved",
      tr_be.count("trustedTranslateTool(") >= 4
      and "findExecutable(tool)" not in tr_be
      and "stopProc.setProcessEnvironment(scrubbedEnvironment())" in tr_be
      and tr_be.count("setProcessEnvironment(scrubbedEnvironment())") >= 3)
# --- D44 backend batch50: screenshot capture hang watchdog ---
# (renumbered over security50 D43)
shot_be = read("apps/glass-screenshot/src/backend.cpp")
check("D44 screenshot bounded capture watchdog, region exempt",
      "m_captureTimeout.start(" in shot_be
      and shot_be.count("m_captureTimeout.stop()") >= 3
      and 'mode == QStringLiteral("region")' in shot_be
      and "Capture timed out" in shot_be
      and "GLASS_SCREENSHOT_CAPTURE_TIMEOUT_MS" in shot_be)

# --- D45 security batch51: translate dictation tools trusted -
check("D45 translate pw-record/whisper-cli never PATH-resolved",
      tr_be.count("trustedTranslateTool(") >= 7
      and "findExecutable(\n                GlassDictation" not in tr_be
      and "findExecutable(\n        GlassDictation" not in tr_be
      and tr_be.count("setProcessEnvironment(scrubbedEnvironment())") >= 5)
# --- D46 backend batch51 (renumbered over security51 D45): archive FailedToStart clears state --
arc_be = read("apps/glass-archive/src/backend.cpp")
check("D46 archive FailedToStart mirrors finished-failure cleanup",
      "void ArchiveBackend::clearListing()" in arc_be
      and arc_be.count("clearListing();") >= 4
      and "job == Job::Create" in arc_be
      and "m_passwords.remove(m_partialPath)" in arc_be
      and "Could not start archive tool: " in arc_be)

# --- D47 backend batch52: settings parecord trusted env + FTS -
set_be = read("apps/glass-settings/src/settingsbackend.cpp")
check("D47 settings parecord scrubbed env + FailedToStart honest",
      "proc->setProcessEnvironment(trustedToolEnv(exe));" in set_be
      and "parecord \"\n                          \"could not start" in set_be
      and set_be.count("&QProcess::errorOccurred") >= 2)
# Archive probe fixture stays under the zip-bomb ratio floor so
# the dest-appearing-mid-probe case reaches re-resolution
# instead of the (correct) bomb refusal.
probe_t = read("apps/glass-archive/tests/probe-test.cpp")
check("D47 archive probe medium fixture under ratio floor",
      "32LL * 1024 * 1024" in probe_t
      and "160LL * 1024 * 1024" not in probe_t)

# --- D48 backend batch53: notes xdg-email trusted + scrubbed --
notes_be = read("apps/glass-notes/src/backend.cpp")
check("D48 notes xdg-email never PATH-resolved, scrubbed env",
      "QString trustedXdgEmail()" in notes_be
      and "GLASS_NOTES_TEST_HARNESS" in notes_be
      and "proc.setProcessEnvironment(scrubbedMailEnv());" in notes_be
      and 'startDetached(QStringLiteral("xdg-email")' not in notes_be
      and "xdg-email is not installed" in notes_be)

# --- D49 security batch53: clock/alarmd tools trusted only ---
alarmstore = read("apps/glass-clock/src/alarmstore.h")
check("D49 clock players/helpers never PATH-resolved",
      "trustedClockTool(c.name)" in alarmstore
      and "GLASS_CLOCK_TEST_HARNESS" in alarmstore
      and "scrubbedClockEnvironment" in alarmstore
      and alarmstore.count("findExecutable") == 1
      and clock_be.count("scrubbedClockEnvironment())") >= 2
      and "trustedClockTool(fallbackName)" in alarmd
      and "trustedClockTool(m_ringCommand.name)" in alarmd
      and alarmd.count("scrubbedClockEnvironment())") >= 2
      and "findExecutable" not in alarmd)

# --- D50 backend batch54: fonts fc-list failure honesty ------
check("D50 fonts fc-list FTS/timeout/exit-status honest",
      # batch688: async signals replace waitForStarted/exitStatus
      "QProcess::FailedToStart" in fonts_be
      and "fc-list could not start" in fonts_be
      and "m_proc->kill()" in fonts_be
      and "exitStatus != QProcess::NormalExit" in fonts_be
      and "fc-list failed" in fonts_be)
# --- D51 security batch54 (renumbered over backend54 D50): settings a11y/helpers trusted ---
pers_be = read("apps/glass-settings/src/personalinputbackend.cpp")
check("D51 settings orca/xdg-open/whisper/notify/eviaCam/help never PATH-resolved",
      pers_be.count("findExecutable") == 1
      and set_be.count("findExecutable") == 1
      and "QProcess::startDetached" not in pers_be
      and "QProcess::startDetached" not in set_be
      and pers_be.count("startTrustedDetached(") >= 10
      and set_be.count("startTrustedDetached(") >= 2
      and all(f'"{t}"' in pers_be and f'"{t}"' in set_be
              for t in ("orca", "xdg-open", "whisper-cli",
                        "notify-send", "eviacam", "glass-help",
                        "spd-say", "avahi-browse", "pgrep",
                        "xdg-mime", "xdg-settings"))
      and pers_be.count("export PATH") >= 7
      and set_be.count("export PATH") >= 9
      and "trustedExe(program)" in pers_be
      and "trustedExe(program)" in set_be)

# --- D52 backend batch55: clock player exit honesty ----------
check("D52 clock timer/preview player nonzero/crash exit honest",
      clock_be.count("Sound player exited with code %1") == 2
      and clock_be.count("Sound player crashed") == 2
      and "status != QProcess::NormalExit || code != 0" in clock_be
      and "m_timerRingUntilMs = 0;\n                    m_error" in clock_be)

# --- D53 security batch56: files terminal launches trusted --
check("D53 files glass-terminal/xdg-terminal-exec/$TERMINAL never PATH-resolved",
      files_be.count("findExecutable") == 0  # batch64: PATH scan for harness fake
      and 'trustedToolExe(QStringLiteral("glass-terminal"))' in files_be
      and 'trustedToolExe(QStringLiteral("xdg-terminal-exec"))' in files_be
      and "trustedToolExe(envTerm)" in files_be
      and files_be.count("trustedLaunchEnv(") >= 3
      and '"LD_"' in files_be and '"BASH_ENV"' in files_be
      and "GLASS_FILES_TEST_HARNESS" in files_be)
# --- D54 backend batch56: shell dictation helper exit honesty ---
check("D54 dictation recorder/whisper nonzero/crash/FailedToStart honest",
      "Recording failed: pw-record " in system
      and "Transcription failed: " in system
      and "Could not start whisper-cli" in system
      and "m_dictStopRequested" in system
      and system.count("status!=QProcess::NormalExit || code!=0") == 2)
# --- D56 security batch57 (renumbered over backend57 D55): shell dictation tools trusted ---
check("D56 dictation pw-record/whisper-cli/wtype never PATH-resolved",
      system.count("findExecutable") == 0
      and all(f'QStringLiteral("{t}")' in shell_trusted
              for t in ("pw-record", "whisper-cli", "wtype"))
      and system.count("GlassTrusted::trustedExe(") >= 5
      and system.count("GlassTrusted::trustedToolEnv(") == 2
      and 'run(QStringLiteral("wtype")' in system
      and "GLASS_SHELL_TEST_HARNESS" in shell_trusted)
# --- D58 security batch58 (renumbered over backend58 D57): shell a11y/media tools trusted ---
check("D58 orca/spd-say/espeak/xdg-open never PATH-resolved",
      system.count("findExecutable") == 0
      and shell_notif.count("findExecutable") == 0
      and all(f'QStringLiteral("{t}")' in shell_trusted
              for t in ("orca", "spd-say", "espeak-ng",
                        "espeak", "xdg-open"))
      # batch63 unified each speech path into one fallback loop
      # (was spd-say call + espeak-loop call = 2 per file).
      and system.count("startDetachedTrusted") == 4
      and shell_notif.count("startDetachedTrusted") == 1
      and "startDetachedTrusted" in shell_trusted
      and "trustedToolEnv(exe)" in shell_trusted)

# --- D55 backend batch57: recorder helper exit honesty -------
check("D55 recorder spontaneous nonzero/clean/crash exit honest, stop escalates",
      "m_stopRequested" in rec_be
      and "QProcess::FailedToStart" in rec_be
      and "Recorder stopped unexpectedly (exit" in rec_be
      and "Recorder crashed unexpectedly" in rec_be
      and "Recorder stopped on its own" in rec_be
      and "proc->kill()" in rec_be)

# --- D57 backend batch58: recorder memo-name/folder/delete honesty ---
check("D57 recorder same-second memo never overwritten, mkpath + live-delete honest",
      "QIODevice::NewOnly" in rec_be
      and 'QStringLiteral(" (%1).wav")' in rec_be
      and "Could not create the recordings folder" in rec_be
      and "still in progress" in rec_be
      and "m_error.clear(); // a stale error" in rec_be)

# --- D59 backend batch59: installer lsblk trusted + failure honest ---
installer_h = read("apps/glass-installer/src/backend.h")
installer_qml = read("apps/glass-installer/qml/Main.qml")
installer_safety = read("apps/glass-installer/src/safety.h")
check("D59 installer refreshDisks lsblk trusted, exit/timeout/parse honest",
      installer.count("findExecutable") == 1
      and 'trustedExe(QStringLiteral("lsblk"))' in installer
      and "GLASS_INSTALLER_TEST_HARNESS" in installer
      and "trustedToolEnv(exe)" in installer
      and 'p.start(QStringLiteral("lsblk")' not in installer
      and "lsblkDisksError(" in installer
      and "lsblkDisksError(" in installer_safety
      and "p.kill();" in installer
      and "disksError" in installer_h
      and "Installer.disksError" in installer_qml
      and "Could not read disks" in installer)
# --- D60 security batch59 (renumbered over backend59 D59): glass-files trusted ---
check("D60 glass-files never PATH-resolved (desktop verbs + Trash/Downloads)",
      focused.count("findExecutable") == 0
      and 'QStringLiteral("glass-files")' in shell_trusted
      and focused.count("startDetachedTrusted") == 1
      and "GlassTrusted::isTrustedTool(program)" in apps
      and "GlassTrusted::startDetachedTrusted(program,args)" in apps
      and 'trustedPhotosTool(' in photos_be
      and "scrubbedEnvironment()" in photos_be)

# --- D61 backend Dec 21: dependency-manifest installation ---
# Pratik: no fixed package names in the installer; fetch the
# dependency list from GitHub at install start, install exactly
# what it lists, re-fetch + resume on a generation flip (404).
installer_docs = read("docs/INSTALL_MANIFEST.md")
check("D61 installer installs from fetched dependency manifest",
      "install-dependencies.json" in installer
      and "parseInstallManifest" in installer
      and "planManifestDownloads" in installer
      and "manifestChecksumLines" in installer
      and "parseInstallManifest" in installer_safety
      and "fetchedManifestError" in installer_safety
      and "planManifestDownloads" in installer_safety
      and "isRetrieveFailure" in installer_safety
      and '"pacstrap", "-C"' in installer
      and '"pacman", "-Sy"' not in installer
      and '"glass-shell", "glass-ui", "glass-apps"' not in installer
      and "manifest.targets" in installer
      and "install-dependencies.json" in installer_docs)

# --- D62 backend batch60: daemon ring crash/stale honesty ----
# Shell dictation (D54) and Clock app players (D52) already check
# CrashExit; the alarm daemon ring checked exit code only (code
# is undefined on crash) and a superseded ring proc's late
# finished() could clear/double the replacement ring.
check("D62 daemon ring crash/nonzero honest, stale proc ignored",
      "sound: player crashed, not repeating" in alarmd
      and "status != QProcess::NormalExit || code != 0" in alarmd
      and "if (m_ringProc != proc)" in alarmd)
# --- D63 security batch60 (renumbered over backend60 D62): first-party glass-* apps trusted ---
# Voice "open <app>" hardcoded glass-* map + launcher .desktop
# Exec=glass-* via launchProgram were PATH-resolved with full
# env; a ~/.local/bin shadow impersonated Settings/Passwords/
# Store/Terminal/etc. All 38 first-party names trusted-only;
# genuine user apps (paplay etc.) stay PATH launches.
check("D63 voice+launcher glass-* apps never PATH-resolved",
      all(f'QStringLiteral("{t}")' in shell_trusted
          for t in ("glass-about", "glass-archive", "glass-books", "glass-browser", "glass-calculator", "glass-calendar", "glass-camera", "glass-clock", "glass-code", "glass-contacts", "glass-dictionary", "glass-disks", "glass-files", "glass-fonts", "glass-help", "glass-mail", "glass-maps", "glass-messages", "glass-monitor", "glass-music", "glass-notes", "glass-passwords", "glass-photos", "glass-podcasts", "glass-presentation", "glass-recorder", "glass-reminders", "glass-screenshot", "glass-settings", "glass-shell", "glass-spreadsheet", "glass-stickies", "glass-store", "glass-terminal", "glass-text", "glass-translate", "glass-weather", "glass-writer", "glass-mirror"))
      and "startDetachedTrusted(cmd.mid(5),{})" in system
      and 'QProcess::startDetached(cmd.mid(5)' not in system
      and "GlassTrusted::isTrustedTool(program)" in apps
      and "GlassTrusted::startDetachedTrusted(program,args)" in apps
      and 'QProcess::startDetached(QStringLiteral("paplay")' in system)
# --- D67 backend batch61 (renumbered over packaging D64 + backend D65 + security D66): sharing probe exit honesty ---
# pollSharing's pw-dump/kscreen-doctor finished handlers ignored
# exit code+status: a crashed/nonzero probe read as empty output
# = "not sharing", unhiding previews/releasing banners mid-share.
# Failure is unknown: last successful result stands, logged.
check("D67 sharing pw/ks probe crash/nonzero honest, last state kept",
      "pw-dump probe failed, keeping last screencast state"
          in shell_notif
      and "kscreen-doctor probe failed, keeping last mirror state"
          in shell_notif
      and shell_notif.count(
          "status != QProcess::NormalExit || code != 0") == 2
      and "m_lastCast" in shell_notif
      and "m_lastMirror" in shell_notif)

# --- D64 packaging Dec 21: manifest publish-time schema gate ---
# Pratik's VM 12:44: installer fetched gen571.1 manifest 100%
# then failed "manifest package entry invalid" -- the manifest
# conformed 788/788 to docs/INSTALL_MANIFEST.md; 51 Arch
# filenames carry an epoch ':' (avahi-1:0.9rc5-2-...) that the
# installer filename regex rejected. Packaging side: validate
# every generation against the documented schema before deploy
# so a deviating list fails publish, never reaches the VM.
check("D64 manifest validated against schema before publish",
      "validate-install-manifest.py" in pkgs_yml
      and pkgs_yml.index("build-dependency-manifest.py")
          < pkgs_yml.index("validate-install-manifest.py")
          < pkgs_yml.index("Publish repo to GitHub Pages")
      and "epoch" in read("scripts/validate-install-manifest.py")
      and "epoch colon" in installer_docs)
# --- D65 backend Dec 21: manifest epoch filenames parse ---
# Pratik 1% failure: live manifest downloaded fine, parser
# rejected Arch epoch filenames (colon, 51/788 entries).
check("D65 manifest parser accepts epoch/tilde filenames",
      "[A-Za-z0-9@._+:~-]" in installer_safety
      and "alsa-card-profiles-1:1.6.12-1" in read(
          "apps/glass-installer/tests/safety-test.cpp")
      and "manifest package entry invalid: %1" in installer_safety)
# --- D66 security batch61 (renumbered over packaging D64 + backend D65): Terminal=true konsole trusted ---
# launchExec(terminal=true) hardcodes bare "konsole" (the shell's
# chosen system terminal, declared glass-shell dependency) with
# the user app as -e argument; PATH-resolved it let a
# ~/.local/bin/konsole shadow intercept every Terminal=true
# launch with the full env. konsole joins the trusted set so
# launchProgram routes it trusted-only; the wrapped user app
# stays a documented PATH launch inside the real terminal.
check("D66 Terminal=true konsole never PATH-resolved",
      'QStringLiteral("konsole")' in shell_trusted
      and 'parts.prepend(QStringLiteral("konsole"))' in apps
      and "GlassTrusted::isTrustedTool(program)" in apps
      and "GlassTrusted::startDetachedTrusted(program,args)" in apps
      and 'QProcess::startDetached(QStringLiteral("paplay")' in system)


# --- D68 security batch62: session scripts trusted PATH ---
# glass-session/glass-session-shell hardcoded systemctl,
# dbus-update-activation-environment, kwin_wayland, konsole,
# glass-shell and glass-lockguard as bare names resolved
# through the inherited session PATH with the full inherited
# env -- a ~/.local/bin shadow ran as compositor/shell/
# lockguard (fake lock screen, no lock cover), LD_PRELOAD/
# BASH_ENV rode into all of them, and GLASS_*_BIN overrides
# were honoured from the user-writable session env. Both
# scripts now pin the trusted PATH (trustedtool.h list),
# scrub loader/shell hooks and ignore overrides unless
# GLASS_SESSION_TEST_HARNESS=1; inherited PATH returns only
# for the shell/KWin children (user-app launches), with
# kwin/konsole/shell resolved absolute first.
check("D68 session scripts never PATH-resolve hardcoded names",
      supervisor.count('export PATH="$TRUSTED_PATH"') == 1
      and session.count('export PATH="$TRUSTED_PATH"') == 1
      and 'TRUSTED_PATH="/usr/local/sbin:/usr/local/bin:'
          '/usr/sbin:/usr/bin:/sbin:/bin"' in supervisor
      and 'TRUSTED_PATH="/usr/local/sbin:/usr/local/bin:'
          '/usr/sbin:/usr/bin:/sbin:/bin"' in session
      and "GLASS_SESSION_TEST_HARNESS" in supervisor
      and "GLASS_SESSION_TEST_HARNESS" in session
      and "unset GLASS_SHELL_BIN GLASS_LOCKGUARD_BIN" in supervisor
      and "unset GLASS_SUPERVISOR_BIN GLASS_SUPERVISOR_STAGED"
          in session
      and "unset BASH_ENV ENV IFS CDPATH" in supervisor
      and "unset BASH_ENV ENV IFS CDPATH" in session
      and 'shell_exe="$(command -v "$SHELL_BIN" || true)"'
          in supervisor
      and 'exec env PATH="$SESSION_PATH" "$KWIN_BIN"' in session
      and "exec kwin_wayland" not in session
      and "--exit-with-session=konsole" not in session
      and "shadow: supervisor ran no PATH/override shadow"
          in read("shell/tests/run-lock-supervisor-test.sh"))
# --- D69 backend (renumbered over security62 D68, tip moved mid-run) batch62: detached launch failure honesty ---
# setScreenReader(true) ignored startDetachedTrusted(orca):
# autostart+flag written and true returned even if orca failed
# to start now. Removable-media "Open in Files" likewise
# ignored the xdg-open result: mount silently never opened.
check("D69 orca/xdg-open launch failure surfaced, not success",
      "screen reader: orca failed to start" in system
      and "be opened automatically" in system
      and "xdg-open failed to start" in system
      and "The Orca screen reader failed to start" in pers_be
      and "startTrustedDetached(orca, {})" in pers_be)

# --- D70 backend Dec 21 (renumbered over backend62 D69): installer launch chain self-healing ---
# Pratik gen575.1 + logout-login: "installer not even opening".
# Root installer survives logout windowless holding the autostart
# flock; autostart exited "already running"; wrapper picked the
# first wayland-* glob (possibly dead socket) and Qt exited
# invisibly; polkit rule required subject.active, whose lag after
# relogin demanded an auth prompt that never showed; and the
# whole launch chain was airootfs-only, so no package update
# could ever fix it. Now: wrapper kills stale (dead-socket)
# instances, never touches healthy ones, tries sockets
# newest-first with fallthrough, refuses non-live; autostart
# flock-held still asks the wrapper; rule keys on local seat;
# desktop click uses the same autostart path; package stages
# the chain via scriptlet (glass-shell precedent).
_inst_root = read("profile/airootfs/usr/local/bin/glass-installer-root")
_inst_auto = read("profile/airootfs/usr/local/bin/glass-installer-autostart")
_inst_rule = read("profile/airootfs/etc/polkit-1/rules.d/"
                  "49-vision-live-installer.rules")
_inst_pkg = read("packaging/glass-installer/PKGBUILD")
check("D70 installer launch chain self-healing + update-deliverable",
      "terminating stale installer" in _inst_root
      and "installer already open" in _inst_root
      and "trying next socket" in _inst_root
      and "not a live session; refusing" in _inst_root
      and "flock held; asking root wrapper" in _inst_auto
      and "already running, exiting" not in _inst_auto
      and "subject.local == true" in _inst_rule
      and "subject.active == true" not in _inst_rule
      and "Exec=/usr/local/bin/glass-installer-autostart" in read(
          "apps/glass-installer/data/org.glassos.Installer.desktop")
      and "install=glass-installer.install" in _inst_pkg
      and _inst_pkg.count("usr/share/glassos/defaults/") >= 4
      and "_install_launch_defaults" in read(
          "packaging/glass-installer/glass-installer.install")
      and "click after update" in read(
          "apps/glass-installer/tests/launch-test.sh"))

# --- D71 security batch63: first-party .desktop Exec absolute ---
# Bare Exec=glass-* resolved through the caller's PATH for every
# consumer outside the shell's trusted launcher: xdg-terminal-exec
# (xdg-terminals.list first entry org.glassos.Terminal), xdg-open/
# gio default handlers (mimeapps.list Files/Photos/TextEditor/
# Archive/Calendar) and the systemd autostart generator all ran a
# ~/.local/bin shadow as that app. Exec is now /usr/bin/glass-*;
# the shell treats that absolute form as trusted (scrubbed env),
# and profile autostart/wayland-session entries stay absolute.
_desktop_execs = []
for _d in sorted((ROOT / "apps").glob("*/data/*.desktop")) + [
        ROOT / "shell/data/glass-shell.desktop",
        ROOT / "profile/airootfs/etc/xdg/autostart/"
               "org.glassos.Installer.desktop",
        ROOT / "profile/airootfs/usr/share/wayland-sessions/"
               "glass.desktop"]:
    for _line in _d.read_text().splitlines():
        if _line.startswith("Exec="):
            _desktop_execs.append(_line[5:].split()[0])
check("D71 first-party .desktop Exec never PATH-resolved",
      len(_desktop_execs) >= 40
      and all(_e.startswith("/") for _e in _desktop_execs)
      and "org.glassos.Terminal.desktop" in read(
          "profile/airootfs/etc/xdg/xdg-terminals.list")
      and "Exec=/usr/bin/glass-terminal" in read(
          "apps/glass-terminal/data/org.glassos.Terminal.desktop")
      and "absolute /usr/bin glass-* trusted-only" in read(
          "shell/tests/consumer-test.cpp"))
# --- D72 backend batch63 (renumbered over security63 D71): speech fallback on launch failure ---
# speakText returned spd-say's launch failure without trying
# espeak-ng/espeak; speakAnnouncement ignored the launch result
# and returned after the first existing tool; Photos
# speakDescription picked the first existing tool and returned
# its startDetached result. A broken-but-present spd-say meant
# silence even with a working espeak installed. All three now
# fall through on launch failure, warn per failed tool, and
# stay honest (false/silent) when every tool fails.
check("D72 speech launch failure falls through to next tool",
      "failed to start, trying next speech tool" in system
      and "failed to start, trying next speech tool" in shell_notif
      and "failed to start, trying next speech tool" in photos_be
      and "Speech fallback" in read("shell/tests/consumer-test.cpp"))

# --- D73 security batch64: Files/Photos first-party launch env ---
# Files non-terminal desktop launches (Open-With, .desktop,
# default handler) inherited the full env: LD_PRELOAD rode into
# first-party apps and a bare Exec=glass-* PATH-resolved to a
# shadow. First-party form (bare name or absolute trusted dir,
# shell batch60/63 boundary) now re-resolves trusted-only with
# scrubbed env; genuine user apps / explicit home paths plain.
# Photos reveal launched glass-files via openUrl with full env;
# now trusted detached + scrubbed, handler fallback. Notes
# xdg-email and Photos speech detached were already trusted +
# scrubbed (judged, unchanged); installer autostart excluded.
_files_be = read("apps/glass-files/src/filesmodel.cpp")
check("D73 Files/Photos first-party launches scrub env, no shadow",
      "isFirstPartyGlassProgram" in _files_be
      and "launchDefaultFirstParty" in _files_be
      and "trustedLaunchEnv(exe)" in _files_be
      and "glass-installer-autostart is" in _files_be
      and 'trustedPhotosTool({QStringLiteral("glass-files")})'
          in photos_be
      and "scrubbedEnvironment()" in photos_be
      and "scrubbedMailEnv()" in read("apps/glass-notes/src/backend.cpp")
      and "default handler opt-in" in read(
          "apps/glass-files/tests/trusted-terminal-test.cpp"))
# --- D74 backend batch64 (renumbered over security64 D73): Translate Listen + announce-time fallback --
# Translate's owned speech process surfaced FailedToStart honestly
# but never fell through to espeak-ng/espeak (batch63 fixed the
# detached speakers; this async one remained), and Settings
# announce-time baked only the first existing speaker into its
# unit. A present-but-broken spd-say silenced Listen and the
# hourly time despite a working espeak. Translate now tries the
# next tool on FailedToStart (finished-nonzero does not retry:
# the tool started and may have spoken), and the announce unit
# chains every trusted speaker that exists with ||.
check("D74 translate/announce speech fallback on launch failure",
      "failed to start, trying next speech tool" in tr_be
      and "Speech fallback" in read(
          "apps/glass-translate/tests/translate-test.cpp")
      and "announce-time fallback" in read(
          "apps/glass-settings/src/personalinputbackend.cpp")
      and "announce unit chains" in read(
          "apps/glass-settings/tests/trusted-a11y-test.cpp"))

# --- D75 backend batch65: head-pointer launch failure honest ---
# setHeadPointer was the one startTrustedDetached caller still
# ignoring the result (audit: every other caller in Settings +
# shell checks it): a trusted eviacam that cannot exec read as
# on with autostart written and nothing tracking. It now rolls
# the autostart back and fails honestly, like Orca (batch62).
check("D75 head-pointer launch failure honest, rolled back",
      "Head pointer (eviacam) failed to start" in settings_pi
      and "eviacam launch failure honest" in read(
          "apps/glass-settings/tests/trusted-a11y-test.cpp"))
# --- D76 security batch65 (renumbered over backend65 D75): handler-open env scrub ---
# Shell openPath/openWebSearch and Notes mailNote used
# QDesktopServices::openUrl, so the user's chosen handler
# (often first-party glass-files/glass-browser/glass-mail)
# inherited LD_PRELOAD/BASH_ENV + shadow-first PATH. Both now
# route through trusted xdg-open with the scrubbed env (same
# mimeapps handler choice); shell falls back to openUrl only
# when no trusted xdg-open can start, Notes stays honest.
# Store launchApp judged already clean (trusted flatpak +
# sanitizedToolEnv, batch11) -- pinned here so it cannot drift.
check("D76 handler opens scrub env via trusted xdg-open",
      "startDetachedTrusted" in apps
      and 'QStringLiteral("xdg-open")' in apps
      and "handler env scrubbed" in read(
          "shell/tests/consumer-test.cpp")
      and 'trustedXdgTool(QStringLiteral("xdg-open"))' in notes_be
      and "QDesktopServices::openUrl" not in notes_be
      and "mail handler PATH" in read(
          "apps/glass-notes/tests/mailshare-test.cpp")
      and "proc.setProcessEnvironment(sanitizedToolEnv());"
          in read("apps/glass-store/src/backend.cpp"))

# --- D77 backend batch66: QML openUrlExternally env scrub ---
# The last two Qt.openUrlExternally sites (Notes attachment
# chip file://, Text markdown-preview linkActivated) handed
# the user's chosen handler the full inherited env
# (LD_PRELOAD/BASH_ENV, shadow-first PATH), same gap batch65
# closed for shell/Notes C++. Both now route through backend
# invokables -> trusted xdg-open detached + scrubbed env
# (same mimeapps handler choice), honest error, no
# env-inheriting fallback. Text gains the xdg-utils dep
# Notes already declared.
_notes_qml = read("apps/glass-notes/qml/Main.qml")
_text_qml = read("apps/glass-text/qml/Main.qml")
_text_be = read("apps/glass-text/src/backend.cpp")
check("D77 QML handler opens scrub env via trusted xdg-open",
      "openUrlExternally" not in _notes_qml
      and "openUrlExternally" not in _text_qml
      and "Notes.openAttachment(" in _notes_qml
      and "Doc.openLink(" in _text_qml
      and "NotesBackend::openAttachment" in notes_be
      and "TextBackend::openLink" in _text_be
      and "trustedXdgTool" in _text_be
      and "scrubbedLinkEnv" in _text_be
      and 'QStringLiteral("xdg-open")' in _text_be
      and "attachment handler PATH" in read(
          "apps/glass-notes/tests/mailshare-test.cpp")
      and "link handler PATH" in read(
          "apps/glass-text/tests/openlink-test.cpp")
      and "'xdg-utils'" in read("packaging/glass-text/PKGBUILD"))
# --- D78 security batch66 (renumbered over backend66 D77): remaining C++ handler opens scrub env ---
# Browser/Camera/Disks/Maps/Music/Podcasts/Screenshot still used
# QDesktopServices::openUrl (reveal/open-externally/address/link),
# so the user's chosen handler inherited LD_PRELOAD/BASH_ENV +
# shadow-first PATH. All declare xdg-utils, so all route through
# trusted xdg-open detached + scrubbed env, honest error, never
# an env-inheriting fallback (batch58/65 route). QML
# openUrlExternally (Notes/Text) is backend66 D77 above;
# Files genuine-user-default + Photos no-glass-files fallback keep
# their batch64-judged routes.
_d78_apps = ["browser", "camera", "disks", "maps", "music",
             "podcasts", "screenshot"]
check("D78 remaining C++ handler opens scrub env via trusted xdg-open",
      all("QDesktopServices::openUrl" not in read(
              f"apps/glass-{a}/src/backend.cpp")
          and "openUrlTrustedHandler" in read(
              f"apps/glass-{a}/src/backend.cpp")
          and 'QStringLiteral("xdg-open")' in read(
              f"apps/glass-{a}/src/backend.cpp")
          for a in _d78_apps)
      and "browser handler" in read(
          "apps/glass-browser/tests/openhandler-test.cpp")
      and "camera handler PATH" in read(
          "apps/glass-camera/tests/trusted-ffmpeg-test.cpp")
      and "disks handler PATH" in read(
          "apps/glass-disks/tests/backend-test.cpp")
      and "maps handler" in read(
          "apps/glass-maps/tests/openhandler-test.cpp")
      and "music handler" in read(
          "apps/glass-music/tests/openhandler-test.cpp")
      and "podcasts handler" in read(
          "apps/glass-podcasts/tests/openhandler-test.cpp")
      and "screenshot handler PATH" in read(
          "apps/glass-screenshot/tests/trusted-spectacle-test.cpp"))

# --- D79 backend batch67: spell checker fallback ---
# spellCheck/spellSuggest picked hunspell on mere existence;
# a present-but-broken hunspell dead-ended as unavailable
# even with working aspell installed. runSpellCheckers tries
# each trusted checker in order, discards partial output,
# all-failing stays honest (speech fallback class).
check("D79 spell checker falls through to next trusted tool",
      "runSpellCheckers" in _text_be
      and "trying next checker" in _text_be
      and "unstartable hunspell -> spellCheck via aspell" in read(
          "apps/glass-text/tests/spellfallback-test.cpp")
      and "both checkers broken -> honest unavailable" in read(
          "apps/glass-text/tests/spellfallback-test.cpp"))
# --- D80 security batch67 (renumbered over backend67 D79): desktop New Folder spawns no mkdir ---
# Wallpaper.qml hardcoded launchExec('mkdir "..."') -- a
# shell-chosen coreutil, not a user app -- so a ~/.local/bin
# mkdir PATH shadow ran on every desktop New Folder with the
# full inherited env (LD_PRELOAD/BASH_ENV). Creation is native
# now (AppsModel::makeFolder via QDir::mkdir): no process, no
# shadow, no env; existing/empty/missing-parent = honest false.
# Files genuine-user-default + Photos fallback openUrl and the
# judged paplay PATH playback stay untouched (batch64/40).
check("D80 desktop new folder native, no mkdir shadow",
      "mkdir" not in read("shell/qml/Wallpaper.qml")
      and "Apps.makeFolder(" in read("shell/qml/Wallpaper.qml")
      and "AppsModel::makeFolder" in apps
      and "QDir().mkdir" in apps
      and "mkdir PATH shadow never ran" in read(
          "shell/tests/consumer-test.cpp"))

# --- D81 backend batch68: translate stop command confirmed ---
# Killing the spd-say -w client does not cancel speech queued
# in speech-dispatcher; the detached unchecked spd-say -S
# failed silently (nonzero/unstartable/vanished/hang) while
# the UI claimed stopped. Owned + awaited now, scrubbed env,
# trusted re-resolution only, unconfirmed stop = honest
# "may continue" error; espeak kill needs no stop command.
check("D81 translate spd-say stop owned, awaited, honest",
      "stopProc.waitForFinished(2000)" in tr_be
      and "stopProc.startDetached()" not in tr_be
      and "queued speech may" in tr_be
      and "stop-fail: nonzero stop exit is honest" in read(
          "apps/glass-translate/tests/translate-test.cpp")
      and "stop-hang: timed-out stop is honest" in read(
          "apps/glass-translate/tests/translate-test.cpp"))
# --- D82 security batch68 (renumbered over backend68 D81): handler-test receipt race + wake-ping env ---
# testing67: handler-test waitForFile() returned on existence, but
# the fake xdg-open redirection creates record.txt before printf
# flushes, so under load readAll() got an empty receipt and the
# PATH/LD_PRELOAD checks FAILed spuriously (notes-mailshare,
# browser, screenshot first runs; all passed re-run). Handler
# tests now waitForRecord: the trailing BASH_ENV line complete.
# Audit (new surface): glass-alarmd --wake-ping respawned the
# long-lived daemon via static startDetached with the full
# inherited env (LD_PRELOAD/BASH_ENV from the user-manager env
# rode into the daemon); absolute self path, so no shadow, but
# the respawn now uses scrubbedClockEnvironment like every other
# clock child. Terminal $SHELL + Code interpreter stay user
# dev-env (judged, unchanged); Files/Photos batch64, paplay
# batch40 untouched.
_handler_tests = [
    "apps/glass-browser/tests/openhandler-test.cpp",
    "apps/glass-maps/tests/openhandler-test.cpp",
    "apps/glass-music/tests/openhandler-test.cpp",
    "apps/glass-podcasts/tests/openhandler-test.cpp",
    "apps/glass-notes/tests/mailshare-test.cpp",
    "apps/glass-text/tests/openlink-test.cpp",
    "apps/glass-camera/tests/trusted-ffmpeg-test.cpp",
    "apps/glass-screenshot/tests/trusted-spectacle-test.cpp",
    "apps/glass-disks/tests/backend-test.cpp",
]
check("D82 handler tests wait for complete record, wake-ping scrubbed",
      all("waitForRecord" in read(f) and "waitForFile" not in read(f)
          and "exists(record); ++i" not in read(f)
          for f in _handler_tests)
      and "waitForRecord" in read(
          "apps/glass-files/tests/openwith-test.cpp")
      and "QProcess::startDetached(\n            QCoreApplication::applicationFilePath"
          not in read("apps/glass-clock/daemon/main.cpp")
      and "wake-ping: daemon not reachable" in read(
          "apps/glass-clock/daemon/main.cpp"))

# --- D83 security batch69: KWin window-action script trusted only ---
# The one-shot glass-window-action .js is loaded INTO the
# compositor via org.kde.kwin.Scripting, but resolved
# GLASS_KWIN_ACTION_DIR (user-writable session env) first, then
# GenericDataLocation (~/.local/share before /usr/share), then
# dev-tree/cwd -- a planted shadow ran inside KWin on a
# Window-menu click. Whitelisted names, trusted system data
# dirs only, canonical path inside the dir, env/dev only under
# GLASS_SHELL_TEST_HARNESS=1; absent = honest refusal.
_tt = read("shell/src/trustedtool.h")
_fa = read("shell/src/focusedapp.cpp")
check("D83 kwin window-action script trusted resolution only",
      "trustedKwinActionScript" in _tt
      and '"/usr/local/share"' in _tt
      and '"/usr/share"' in _tt
      and "symlink escape" in _tt
      and "GlassTrusted::trustedKwinActionScript(file)" in _fa
      and "GLASS_KWIN_ACTION_DIR" not in _fa
      and "GenericDataLocation, rel" not in _fa
      and "QDir::currentPath" not in _fa.split(
          "runKwinWindowAction")[1].split("invokeAction")[0]
      and "kwin action script ignores data-home/env/cwd"
          in read("shell/tests/consumer-test.cpp"))
# --- D84 backend batch69 (renumbered over security69 D83): a11y stop confirmed ---
# Turning Orca/eviacam OFF ignored the pkill result in shell +
# Settings (missing/unstartable/nonzero/hang silent), so the
# toggle read off while the running reader kept speaking /
# head pointer kept tracking. Only pkill exit 0/1 confirm the
# stop; unconfirmed = honest "may keep ..." / false, persisted
# off kept, trusted resolution + scrubbed env, bounded wait.
_pi = read("apps/glass-settings/src/personalinputbackend.cpp")
_sc = read("shell/src/systemcontroller.cpp")
check("D84 a11y pkill stop owned, awaited, honest",
      "stopA11yProcess" in _pi and "may keep speaking" in _pi
      and "may keep tracking" in _pi
      and "stop-fail: nonzero pkill exit is honest" in read(
          "apps/glass-settings/tests/trusted-a11y-test.cpp")
      and "stop-hang: timed-out pkill is honest" in read(
          "shell/tests/consumer-test.cpp")
      and "may keep speaking" in _sc)

# --- D85 security batch70: SDDM compositor absolute, daemon env ---
# SDDM's greeter CompositorCommand was the bare name
# kwin_wayland in the live profile glass.conf and in the
# installer-generated glass.conf: the root SDDM daemon
# PATH-resolved the greeter compositor (systemd default PATH
# today, but a PATH change/drop-in silently re-points the
# login-screen compositor). Absolute /usr/bin/kwin_wayland,
# flags unchanged. The three daemon units (alarm/calendar/
# reminders) inherited the full user-manager env: LD_PRELOAD/
# LD_AUDIT/LD_LIBRARY_PATH, BASH_ENV/ENV and Qt plugin/QML
# import paths planted via environment.d rode into the
# long-lived daemons (batch68 scrubbed the wake-ping respawn
# for the same reason; the unit start was the remaining door).
# UnsetEnvironment mirrors trustedtool.h's scrub list plus
# the Qt plugin paths; QT_QPA_PLATFORM stays (session imports
# it deliberately). Same-user boundary, defence in depth.
_daemon_units = [
    "apps/glass-clock/daemon/glass-alarmd.service",
    "apps/glass-calendar/daemon/glass-calendard.service",
    "apps/glass-reminders/daemon/glass-remindd.service",
]
_unset = ("UnsetEnvironment=LD_PRELOAD LD_LIBRARY_PATH LD_AUDIT "
          "BASH_ENV ENV SHELLOPTS BASHOPTS IFS CDPATH "
          "QT_PLUGIN_PATH QML_IMPORT_PATH QML2_IMPORT_PATH")
check("D85 sddm compositor absolute, daemon units scrub env",
      "CompositorCommand=/usr/bin/env -u KWIN_COMPOSE "
      "/usr/bin/kwin_wayland "
          in read("profile/airootfs/etc/sddm.conf.d/glass.conf")
      and "\nCompositorCommand=kwin_wayland"
          not in read("profile/airootfs/etc/sddm.conf.d/glass.conf")
      and "CompositorCommand=/usr/bin/env -u KWIN_COMPOSE "
          in read("apps/glass-installer/src/backend.cpp")
      and "CompositorCommand=kwin_wayland"
          not in read("apps/glass-installer/src/backend.cpp")
      and all(_unset in read(f) for f in _daemon_units))
# --- D86 backend batch70 (renumbered over security70 D85): family-location OFF stop confirmed ---
# Turning family location sharing OFF ignored the systemctl
# --user disable --now + daemon-reload results and deleted the
# unit files, so the toggle re-read off and claimed the shared
# file removed while the loaded timer could keep running and
# recreating it. Only disable exit 0 + reload exit 0 + timer
# inactive confirm the stop (trusted systemctl, scrubbed env,
# bounded wait + kill); unconfirmed = honest "may keep
# sharing", persisted off kept for next sign-in.
check("D86 family-location stop owned, awaited, verified, honest",
      "systemctlUserExit" in _pi
      and "may keep sharing" in _pi
      and "family off stop-fail: nonzero disable is honest"
          in read("apps/glass-settings/tests/"
                  "pending-wired-test.cpp")
      and "family off stop-hang: timed-out disable is honest"
          in read("apps/glass-settings/tests/"
                  "pending-wired-test.cpp"))

# --- D87 security batch71: installer autostart env/PATH scrub ---
# Batch70 scouted remainder: glass-installer-autostart (the
# user unit AND the xdg-autostart fallback both exec the same
# wrapper) inherited the full user-manager/session env, and
# the wrapper resolves bare grep/mkdir/date/stat/flock/pkexec
# through the inherited PATH -- a user-writable dir early in
# PATH (environment.d) shadowed pkexec itself, so the live
# installer launch exec'd a planted fake instead of the real
# pkexec -> root wrapper chain, and LD_PRELOAD/BASH_ENV rode
# into every child. Unit gets batch70's UnsetEnvironment;
# the wrapper pins the trusted PATH + scrubs loader/shell/Qt
# hooks itself (covers the xdg fallback, which no unit
# UnsetEnvironment can reach), harness opt-in only.
# GLIBC_TUNABLES (loader var outside the LD_ prefix family)
# joins the unset list on all four units.
_unset71 = _unset + " GLIBC_TUNABLES"
_auto = read("profile/airootfs/usr/local/bin/glass-installer-autostart")
check("D87 installer autostart trusted PATH, env scrubbed",
      _unset71 in read("profile/airootfs/usr/lib/systemd/user/"
                       "glass-installer-autostart.service")
      and all(_unset71 in read(f) for f in _daemon_units)
      and 'export PATH="/usr/local/sbin:/usr/local/bin:'
          '/usr/sbin:/usr/bin:/sbin:/bin"' in _auto
      and "GLASS_INSTALLER_TEST_HARNESS" in _auto
      and "unset BASH_ENV ENV IFS CDPATH GLIBC_TUNABLES" in _auto
      and "shadow pkexec never runs" in read(
          "apps/glass-installer/tests/launch-test.sh"))
# --- D88 backend batch71 (renumbered over security71 D87): remaining user-unit OFF stops confirmed ---
# Batch70 fixed family-location; the other nine OFF paths
# (announce-time, backup-watch, archive-unused, trackpad
# guard, warranty, Screen Time share, live captions,
# diagnostics, family purchase/subscription sharing) still
# ignored disable --now + daemon-reload and deleted the unit
# files, so OFF read clean while the loaded timer/service
# could keep running until sign-out. All route through
# stopUserUnitVerified (disable 0 + reload 0 + inactive);
# unconfirmed = honest "could not be confirmed / may keep
# ...", persisted off kept for next sign-in.
check("D88 remaining user-unit stops owned, awaited, verified, honest",
      _pi.count("stopUserUnitVerified(") >= 10
      and "may keep captioning" in _pi
      and "may keep writing" in _pi
      and "diagnostics off stop-fail: nonzero disable is honest"
          in read("apps/glass-settings/tests/"
                  "pending-wired-test.cpp")
      and "captions off still-active: honest"
          in read("apps/glass-settings/tests/"
                  "pending-wired-test.cpp")
      and "purchase off reload-fail: honest"
          in read("apps/glass-settings/tests/"
                  "pending-wired-test.cpp")
      and "diagnostics off stop-hang: timed-out disable is honest"
          in read("apps/glass-settings/tests/"
                  "pending-wired-test.cpp"))

# --- D89 security batch72: session scripts scrub Qt/loader env ---
# Batch62 pinned the session PATH and scrubbed LD_*/BASH_ENV in
# glass-session + glass-session-shell, but the Qt plugin/QML
# import paths and GLIBC_TUNABLES (the batch70/71 list) still
# rode the inherited session env into kwin_wayland, the shell
# and the lockguard: a user-writable QT_PLUGIN_PATH /
# QML2_IMPORT_PATH (environment.d / session profile) shadowed
# packaged Qt plugins and QML imports inside the compositor
# and the lock screen itself. Both scripts now unset the same
# list the daemon units, installer autostart and installer
# root wrapper already scrub; harness opt-in unchanged.
_sess72 = read("profile/airootfs/usr/local/bin/glass-session")
_sup72 = read("profile/airootfs/usr/local/bin/glass-session-shell")
check("D89 session scripts scrub qt plugin env",
      all("unset BASH_ENV ENV IFS CDPATH GLIBC_TUNABLES" in s
          and "unset QT_PLUGIN_PATH QML_IMPORT_PATH "
              "QML2_IMPORT_PATH QT_QPA_PLATFORM_PLUGIN_PATH" in s
          for s in (_sess72, _sup72))
      and "qt plugin env scrubbed" in read(
          "shell/tests/run-lock-supervisor-test.sh"))
# --- D90 backend batch72 (renumbered over security72 D89): pkexec system-timer OFF stops confirmed ---
# The glass-backup "Manually" and glass-autotz off paths ran
# root `disable 2>/dev/null; rm; daemon-reload`, checking only
# the reload exit -- a failed disable (timer still loaded/
# active) or failed rm read as clean off. Both now verify the
# end state in the root shell (rm + reload ok, files gone,
# not enabled, is-active inactive/failed); unconfirmed =
# honest "could not be confirmed / may still be taken / may
# keep changing ... until you restart", persisted off kept.
check("D90 system-timer stops owned, awaited, verified, honest",
      "glass-backup.timer 2>/dev/null; " not in _pi
      and "glass-autotz.timer 2>/dev/null; " not in _pi
      and "still be taken until you restart" in _pi
      and "changing the time zone until you restart"
          in _pi
      and "backup off stop-fail: nonzero disable is honest"
          in read("apps/glass-settings/tests/"
                  "pending-wired-test.cpp")
      and "autotz off still-active: honest"
          in read("apps/glass-settings/tests/"
                  "pending-wired-test.cpp")
      and "backup off rm-fail: honest"
          in read("apps/glass-settings/tests/"
                  "pending-wired-test.cpp")
      and "autotz off reload-fail: honest"
          in read("apps/glass-settings/tests/"
                  "pending-wired-test.cpp"))

# --- D91 backend batch73: AirPlay + fn-keyd stops/restarts verified ---
# AirPlay allow/PIN discarded daemon-reload + restart results
# (old unrestricted UxPlay kept running under a claimed new
# PIN/access) and receiver on/off never verified is-active
# (disable leaving UxPlay up read clean off; enable dying at
# once read clean on). fn remove masked rm/restart failures
# behind `|| true`. All owned/awaited/verified now, honest
# "still uses the previous" / "may still be receiving" /
# "did not stay running", persisted choices kept.
check("D91 airplay + fn stops/restarts owned, awaited, verified, honest",
      "receiving AirPlay until you sign out" in _pi
      and "stay running, so this computer is not " in _pi
      and "still uses the previous " in _pi
      and "restart keyd || true" not in _pi
      and "airplay pin restart-fail: honest"
          in read("apps/glass-settings/tests/airplay-test.cpp")
      and "airplay off still-active: honest"
          in read("apps/glass-settings/tests/airplay-test.cpp")
      and "airplay on not-active: honest"
          in read("apps/glass-settings/tests/airplay-test.cpp")
      and "fn remove restart-fail: honest"
          in read("apps/glass-settings/tests/"
                  "pending-wired-test.cpp")
      and "fn remove rm-fail: honest"
          in read("apps/glass-settings/tests/"
                  "pending-wired-test.cpp"))
# --- D92 security batch73 (renumbered over backend73 D91): shell trusted-tool env scrubs Qt hooks ---
# Batch72 scrubbed the Qt plugin/QML paths in the session
# scripts, but shell trustedToolEnv (every trusted launch:
# all glass-* apps, orca, xdg-open, konsole, nmcli/systemctl)
# still passed QT_PLUGIN_PATH/QML_IMPORT_PATH/
# QML2_IMPORT_PATH/QT_QPA_PLATFORM_PLUGIN_PATH/GLIBC_TUNABLES
# from the shell env -- a user-writable plugin/import path
# shadowed packaged Qt plugins/QML inside Settings/Passwords/
# Store. Per-launch env now scrubs the batch70/71/72 list.
_tt73 = read("shell/src/trustedtool.h")
check("D92 shell trusted tool env scrubs qt plugin env",
      all(k in _tt73 for k in (
          '"QT_PLUGIN_PATH"', '"QML_IMPORT_PATH"',
          '"QML2_IMPORT_PATH"',
          '"QT_QPA_PLATFORM_PLUGIN_PATH"',
          '"GLIBC_TUNABLES"'))
      and "trusted tool env scrubs qt plugin env" in read(
          "shell/tests/consumer-test.cpp"))

# --- D93 security batch74: per-app trusted env scrubs Qt hooks ---
# Batch73 scrubbed the shell copy; the per-app copies in
# Settings (x2), Store (isHookEnvKey) and Files (x2) still
# passed QT_PLUGIN_PATH/QML_IMPORT_PATH/QML2_IMPORT_PATH/
# QT_QPA_PLATFORM_PLUGIN_PATH/GLIBC_TUNABLES into trusted
# launches (glass-help/orca/xdg-open, kscreen-doctor, Store
# tools/compat, first-party Open-With apps, archive tools).
_qt74 = ('"QT_PLUGIN_PATH"', '"QML_IMPORT_PATH"',
         '"QML2_IMPORT_PATH"',
         '"QT_QPA_PLATFORM_PLUGIN_PATH"',
         '"GLIBC_TUNABLES"')
check("D93 settings/store/files trusted env scrubs qt plugin env",
      all(all(k in read(f) for k in _qt74) for f in (
          "apps/glass-settings/src/settingsbackend.cpp",
          "apps/glass-settings/src/personalinputbackend.cpp",
          "apps/glass-store/src/trustedexe.h",
          "apps/glass-files/src/filesmodel.cpp",
          "apps/glass-files/src/archivebrowse.cpp"))
      and "per-app trusted env scrubs qt plugin env" in read(
          "apps/glass-store/tests/trustedexe_test.cpp"))
# --- D94 backend batch74 (renumbered over security74 D93): wired user-unit switches verify is-active ---
# Prevent-sleep / auto-empty-trash / auto-update-check checked
# enable/disable --now exits and re-read is-enabled only: a
# unit dying at once (no inhibitor held, timer never fires)
# read clean on, a unit still running after disable read clean
# off. All three route through switchWiredUnitVerified
# (reload + switch exit 0, is-active agrees); unconfirmed =
# honest "did not stay running" / "is still running ... until
# you sign out", persisted choice kept.
_sb74 = read("apps/glass-settings/src/settingsbackend.cpp")
_tt74 = read("apps/glass-settings/tests/trusted-tools-test.cpp")
check("D94 wired unit switches owned, awaited, verified, honest",
      _sb74.count("switchWiredUnitVerified(") >= 4
      and "inhibitor did not stay running" in _sb74
      and "may keep preventing" in _sb74
      and "sleep until you sign out" in _sb74
      and "may still erase Trash"
          in _sb74
      and "may still check for"
          in _sb74
      and all(n in _tt74 for n in (
          "prevent-sleep", "auto-empty-trash",
          "auto-update-check"))
      and " on not-active: honest" in _tt74
      and " off still-active: honest" in _tt74)

# --- D95 security batch75: disks/installer/archive/screenshot Qt env ---
# Batch74 scrubbed Settings/Store/Files; the next-highest-risk
# copies still passed QT_PLUGIN_PATH/QML_IMPORT_PATH/
# QML2_IMPORT_PATH/QT_QPA_PLATFORM_PLUGIN_PATH/GLIBC_TUNABLES:
# Disks (xdg-open handler = Qt Files, udisksctl/gio/lsblk),
# Installer (lsblk), Archive (7z/tar/unzip), Screenshot
# (spectacle Qt + xdg-open handler).
check("D95 disks/installer/archive/screenshot trusted env scrubs qt plugin env",
      all(all(k in read(f) for k in _qt74) for f in (
          "apps/glass-disks/src/backend.cpp",
          "apps/glass-installer/src/backend.cpp",
          "apps/glass-archive/src/backend.cpp",
          "apps/glass-screenshot/src/backend.cpp"))
      and "disks trusted env scrubs qt plugin env" in read(
          "apps/glass-disks/tests/backend-test.cpp"))
# --- D96 backend batch75 (renumbered over security75 D95): shared user-unit switches verify is-active ---
# glass-update-apps.timer (setUpdateAutomation installApps) goes
# through setUserUnitTimer, which checked daemon-reload +
# enable/disable --now exits only; settle re-read is-enabled
# only -- same class as batch74: timer dying at once read clean
# on (apps never update), timer still running after disable
# read clean off (apps keep updating until sign-out).
# setUserService shared the flaw. Both helpers now verify via
# verifyUserUnitSwitch (on = active only, off = inactive/failed
# only, unknown = could-not-be-confirmed); unconfirmed = honest
# did-not-stay-running / is-still-running until sign-out,
# persisted choice kept.
_sb75 = read("apps/glass-settings/src/settingsbackend.cpp")
_tt75 = read("apps/glass-settings/tests/trusted-tools-test.cpp")
check("D96 shared user-unit switches verified, honest",
      _sb75.count("verifyUserUnitSwitch(") >= 3
      and "Automatic app updates" in _sb75
      and "did not stay running" in _sb75
      and "running and may keep working until you " in _sb75
      and "running could not be confirmed" in _sb75
      and "update-apps on not-active: honest" in _tt75
      and "update-apps off still-active: honest" in _tt75)


# --- D96 installer progress/ETA (Pratik Dec 21 19:50 IST) ---
# Percent froze at 2% (progress only at step boundaries,
# download weight 20/~155) and ETA elapsed*(1-p)/p climbed
# 126 -> 173 min at a healthy 8 MB/s; curl meter spam filled
# the log; checklist compared label rows to the raw step
# index (Verifying active while status said Downloading) and
# duplicate labels showed twice. Byte-polled download
# progress, parsed verify/pacstrap counts, EMA-rate ETA,
# curl -sS + stall timeout, phaseIndex checklist.
_inst96 = read("apps/glass-installer/src/backend.cpp")
_safe96 = read("apps/glass-installer/src/safety.h")
_qml96 = read("apps/glass-installer/qml/Main.qml")
check("D96 installer byte progress, EMA ETA, no curl spam, phase checklist",
      "elapsed * (1.0 - m_progress)" not in _inst96
      and "etaSeconds(m_progress, m_progressRate)" in _inst96
      and _inst96.count('"-fsSL"') >= 4
      and '"--speed-limit", "1024"' in _inst96
      and '"--parallel-max", "10"' in _inst96
      and "byteFraction(bytes, m_dlTotalBytes)" in _inst96
      and "isCurlProgressLine" in _safe96
      and "phaseLabels" in _safe96
      and "Installer.phaseIndex" in _qml96
      and "Installer.stepIndex" not in _qml96)
# --- D97 installer self-update + boot preference (Pratik Dec 21
# 19:52/19:54 IST): live installer updates itself from the
# manifest set once per boot (marker), sha256-verified pacman
# -U, offline proceeds; installed system gets automatic
# updates ON by default; EFI BootNext prefers installed disk;
# already-installed Vision is announced, not silently redone.
_ib97 = read("apps/glass-installer/src/backend.cpp")
_ih97 = read("apps/glass-installer/src/safety.h")
_iq97 = read("apps/glass-installer/qml/Main.qml")
check("D97 installer self-update, auto-update default, EFI preference",
      "installer_self_update" in _ih97
      and "selfUpdateDecision" in _ih97
      and "glass-installer-selfupdate-attempted" in _ib97
      and '"-U", "--noconfirm"' in _ib97
      and "QCryptographicHash::Sha256" in _ib97
      and "glass-update-install.timer" in _ib97
      and "glass-update-check.timer" in _ib97
      and '"--bootnext"' in _ib97
      and "hasInstalledVision" in _ih97
      and "alreadyInstalled" in _iq97
      and "Restart Anyway" in _iq97
      and "installer_self_update" in read(
          "scripts/build-dependency-manifest.py")
      and "installer_self_update" in read(
          "scripts/validate-install-manifest.py"))

# --- D98 bootloader BIOS+UEFI (Pratik VM Dec 21 19:58/20:00 IST) ---
# BIOS VM got GPT+ESP+bootctl only -> PXE "Operating System not
# found"; first UEFI boot silent black (quiet + console-mode
# max + autodetect initramfs). Universal layout (bios_grub +
# ESP + root), both bootloaders every install, Secure Boot
# refused pre-erase, console-mode keep, generic
# initramfs, MBR/partition-type verification before Done.
# Dec 26 bootanim supersedes "no quiet": normal entry is
# quiet+splash ONLY with the Plymouth vision theme + hook
# installed and a verbose Recovery entry behind the hidden
# menu (timeout 0 / timeout_style hidden, editor no) --
# quiet without splash+recovery was the silent-black trap.
# loaderConf/kernelCmdline/grubCfg live in safety.h now.
_inst97 = read("apps/glass-installer/src/backend.cpp")
_safe97 = read("apps/glass-installer/src/safety.h")
check("D98 installer boots BIOS and UEFI, no silent black boot",
      "1:ef02" in _safe97 and "2:ef00" in _safe97
      and "sgdiskLayoutArgs" in _inst97
      and '"grub-install"' in _inst97
      and '"--target=i386-pc"' in _inst97
      and '"efibootmgr"' in _inst97
      and "firmwareRefusal" in _inst97
      and "Secure Boot is on" in _inst97
      and "console-mode keep\\n" in _safe97
      and "console-mode max" not in _inst97
      and "console-mode max" not in _safe97
      and '"quiet splash loglevel=3 systemd.show_status=false "' in _safe97
      and "plymouth block filesystems" in _inst97
      and '"loglevel=7 systemd.show_status=true nomodeset"' in _safe97
      and "Vision Recovery" in _safe97
      and '"timeout 0\\n"' in _safe97
      and '"editor no\\n"' in _safe97
      and '"set timeout_style=hidden\\n"' in _safe97
      and "autodetect" not in _inst97.split("mkinitcpio.conf.d")[1].split("mkinitcpio")[0]
      and "21686148-6449-6e6f-744e-656564454649" in _inst97
      and '"grep", "-aq", "GRUB"' in _inst97
      and "grubCfg()" in _inst97)

# --- D99 installer sign-in verification (Pratik Dec 21 20:03
# IST: install Done, password rejected at TTY, no login
# screen): pre-Done verify proves password P/hash/unexpired,
# home owned, display-manager + graphical target, greeter
# theme/session/keymap; greeter failure falls back visibly;
# exact sign-in name on Account/Summary/Done; show/hide.
_ib99 = read("apps/glass-installer/src/backend.cpp")
_ih99 = read("apps/glass-installer/src/safety.h")
_iq99 = read("apps/glass-installer/qml/Main.qml")
check("D99 installer sign-in verification, greeter fallback",
      "parseShadowEntry" in _ih99
      and "parsePasswdEntry" in _ih99
      and "sddmGlassConfOk" in _ih99
      and "passwordLayoutSensitive" in _ih99
      and "verifyLogin" in _ib99
      and '"verify-login"' in _ib99
      and "display-manager.service" in _ib99
      and "graphical.target" in _ib99
      and "glass-greeter-fallback.service" in _ib99
      and "OnFailure=glass-greeter-fallback.service" in _ib99
      and "--locale1" in _ib99
      and "00-keyboard.conf" in _ib99
      and "Sign in as" in _iq99
      and "passwordLayoutSensitive" in _iq99
      and "revealed" in _iq99)

# --- D100 security batch76: handler-open apps Qt env ---
# Batch75 scrubbed disks/installer/archive/screenshot; the
# handler-open copies still passed QT_PLUGIN_PATH/
# QML_IMPORT_PATH/QML2_IMPORT_PATH/QT_QPA_PLATFORM_PLUGIN_PATH/
# GLIBC_TUNABLES into trusted xdg-open (handler often Qt
# glass-files/glass-browser) or direct glass-files: browser,
# camera (ffmpeg too), maps, music, podcasts, text (x2,
# hunspell too), notes (mail/attachment), photos (glass-files,
# tesseract, speech).
check("D100 handler-open trusted env scrubs qt plugin env",
      all(all(k in read(f) for k in _qt74) for f in (
          "apps/glass-browser/src/backend.cpp",
          "apps/glass-camera/src/backend.cpp",
          "apps/glass-maps/src/backend.cpp",
          "apps/glass-music/src/backend.cpp",
          "apps/glass-podcasts/src/backend.cpp",
          "apps/glass-text/src/backend.cpp",
          "apps/glass-notes/src/backend.cpp",
          "apps/glass-photos/src/backend.cpp"))
      and read("apps/glass-text/src/backend.cpp").count(
          '"QT_PLUGIN_PATH"') >= 2
      and "handler-open trusted env scrubs qt plugin env" in read(
          "apps/glass-browser/tests/openhandler-test.cpp"))

# --- D101 backend batch76 (renumbered over installer D99 + security76 D100): system timers verify is-active ---
# setSystemTimer (download/installSystem/securityResponses) +
# setBackgroundUpdates checked the pkexec exit and settle
# re-read is-enabled only -- batch74/75 class; off path also
# ignored disable/rm failure (`;` + rm + reload, files deleted
# while the timer may still run). Both now verify system
# is-active after pkexec (on = active only, off =
# inactive/failed only, unknown = could-not-be-confirmed),
# off requires rm + daemon-reload success with the end state
# verified after, root shell gets trusted absolute systemctl.
_sb76 = read("apps/glass-settings/src/settingsbackend.cpp")
_tt76 = read("apps/glass-settings/tests/trusted-tools-test.cpp")
check("D101 system timers verified is-active, honest",
      _sb76.count("verifySystemUnitSwitch(") >= 3
      and "may keep working until you " in _sb76
      and "\"restart.\"" in _sb76
      and "glass-background-updates.timer 2>/dev/null; "
          not in _sb76
      and "2>/dev/null; rm -f" not in _sb76
      and all(n in _tt76 for n in (
          "system-download", "system-install",
          "system-security", "background-updates"))
      and " on not-active: honest" in _tt76
      and " off still-active: honest" in _tt76)

# --- D102 greeter instant-exit (Pratik VM Dec 21 20:20 IST:
# sddm active, greeter started+stopped same second
# HELPER_SUCCESS, blank VT): complete Wayland recipe
# (--drm + layer-shell env) shipped in glass-shell so an
# update fixes installed systems; watchdog recovers
# restart -> X11 greeter -> tty1, never silent blank.
check("D102 greeter recipe + watchdog fallback",
      "--drm" in read("shell/data/sddm/conf.d/zz-vision-greeter.conf")
      and "QT_WAYLAND_SHELL_INTEGRATION=layer-shell" in read(
          "shell/data/sddm/conf.d/zz-vision-greeter.conf")
      and "glass-greeter-watchdog" in read("shell/CMakeLists.txt")
      and "x11-fallback" in read(
          "shell/data/systemd/glass-greeter-watchdog")
      and "getty@tty1" in read(
          "shell/data/systemd/glass-greeter-watchdog")
      and "_enable_greeter_watchdog" in read(
          "packaging/glass-shell/glass-shell.install")
      and "'xorg-server'" in read("packaging/glass-shell/PKGBUILD")
      and "--drm" in read("apps/glass-installer/src/backend.cpp")
      and "--drm" in read(
          "profile/airootfs/etc/sddm.conf.d/glass.conf"))

# --- D103 security batch77: last scrub lists Qt env ---
# Batches 73-76 scrubbed QT_PLUGIN_PATH/QML_IMPORT_PATH/
# QML2_IMPORT_PATH/QT_QPA_PLATFORM_PLUGIN_PATH/GLIBC_TUNABLES
# from every trusted-launch env copy except four: fonts
# (fc-list), recorder (arecord/parecord), translate (speech/
# OCR/dictation tools) and clock -- whose scrubbed env also
# respawns the Qt alarm daemon itself (daemon/main.cpp
# wake-ping), so a planted QT_PLUGIN_PATH rode into the
# long-lived daemon. GLIBC_TUNABLES reached every glibc child.
check("D103 fonts/recorder/translate/clock trusted env scrubs qt plugin env",
      all(all(k in read(f) for k in _qt74) for f in (
          "apps/glass-fonts/src/backend.cpp",
          "apps/glass-recorder/src/backend.cpp",
          "apps/glass-translate/src/backend.cpp",
          "apps/glass-clock/src/alarmstore.h"))
      and "clock trusted env scrubs qt plugin env" in read(
          "apps/glass-clock/tests/trusted-player-test.cpp"))

# --- D104 backend batch77 (renumbered over security77 D103): signed-auto-allow + vpn killswitch verify is-active ---
# setSignedAutoAllow / setVpnKillSwitch checked the pkexec
# exit and settle re-read is-enabled only -- batch74-76
# class; both off paths ignored disable failure
# (`disable ... 2>/dev/null; rm; reload`, files deleted
# while the unit may still run), and the kill switch on
# path only enabled (never started) its boot unit. Both now
# verify system is-active after pkexec (on = active only,
# off = inactive/failed only, unknown =
# could-not-be-confirmed), off requires rm + daemon-reload
# success with the end state verified after, root shell
# gets trusted absolute systemctl, kill switch unit is
# restarted on (ExecStop tolerant of an already-deleted
# table).
_sb77 = read("apps/glass-settings/src/settingsbackend.cpp")
_tt77 = read("apps/glass-settings/tests/trusted-tools-test.cpp")
check("D104 signed-auto-allow + vpn killswitch verified is-active, honest",
      _sb77.count("verifySystemUnitSwitch(") >= 5
      and "glass-signed-auto-allow.timer 2>/dev/null; "
          not in _sb77
      and "glass-vpn-killswitch.service 2>/dev/null; "
          not in _sb77
      and "ExecStop=-%1 delete table" in _sb77
      and all(n in _tt77 for n in (
          "signed-auto-allow", "vpn-killswitch"))
      and " on not-active: honest" in _tt77
      and " off still-active: honest" in _tt77)
# --- D105 greeter round 2 (renumbered over batch77 D103/D104) (Pratik VM Dec 21 20:48 IST:
# still blank at 629.1): watchdog acts first miss at
# sddm-age>25s, 5s timer, stages 25s apart (visible
# <=75s; VM proof: 15s killed slow greeter/Xorg), X11 env cleared + software GL, tty order
# stop->getty->chvt->message, loginctl seat0 graphical
# stand-down only (rescue TTY must not mask), sddm home
# ownership + stale X11 fallback cleared on upgrade.
_wd103 = read("shell/data/systemd/glass-greeter-watchdog")
# Gen742 paint-fast: timer 5s->15s; gen744 gate: even
# 15s respawn burned 1.04-1.18 CPU-s/tick, so resident
# daemon (stage floors/gaps 45/180s, 60/180s unchanged).
check("D105 greeter watchdog v3 tty stand-down, no X11 stage",
      "read -t 15" in _wd103
      and "--daemon" in read(
          "shell/data/systemd/glass-greeter-watchdog.service")
      and "QT_WAYLAND_SHELL_INTEGRATION=layer-shell" in _wd103
      and "DisplayServer=wayland" in _wd103
      and "Type=tty" in _wd103 and "healthy-since" in _wd103
      and "zzzz-vision-fallback.conf" in read(
          "packaging/glass-shell/glass-shell.install")
      and "LIBGL_ALWAYS_SOFTWARE=1" in _wd103
      and "Seat=seat0" in _wd103 and "Remote=no" in _wd103
      and "pgrep -f 'kwin_wayland|glass-shell'" not in _wd103
      and _wd103.index("systemctl stop sddm")
          < _wd103.index("getty@tty1") < _wd103.index("chvt 1")
      and "_fix_sddm_home" in read(
          "packaging/glass-shell/glass-shell.install")
      and "'xf86-input-libinput'" in read(
          "packaging/glass-shell/PKGBUILD"))

# --- D106 invisible lock (Pratik installed VM Dec 21 23:20 IST:
# desktop visible, Control/Search/Wi-Fi dead, Dock not
# transparent, lag/crash): fresh SDDM login clears stale lock
# marker in supervisor (once per session, crash-into-lock
# untouched), Main watchdog force-unlocks+logs if no lock
# surface presents in 8s, PanelHost panels map only
# after layer-shell configure (first click), Dock Clear fallback
# veil when neither effect nor backdrop paints.
_main106 = read("shell/qml/Main.qml")
_sup106 = read("profile/airootfs/usr/local/bin/glass-session-shell")
check("D106 invisible-lock fresh-login clear + watchdog + first-click panels",
      "clearing stale lock marker from previous session" in _sup106
      and _sup106.index("clearing stale lock marker")
          < _sup106.index("start_guard\ncrashes=0")
      and "invisible lock: no lock surface presented" in _main106
      and "lockSurfacePresented" in _main106
      and "force-unlocking" in _main106
      and all(("visible: open && surfaceReady" in read(f)
               or "visible: (open || closing) && surfaceReady"
               in read(f))  # gen745 deferred panels: map only
              # after SurfaceHost.configure() sets surfaceReady
              and "entered && open" not in read(f)
              and "surfaceConfigured" not in read(f) for f in (
          "shell/qml/SearchOverlay.qml",
          "shell/qml/Launcher.qml",
          "shell/qml/ControlCentre.qml",
          "shell/qml/NotificationCentre.qml",
          "shell/qml/WidgetsPanel.qml",
          "shell/qml/AccessibilityPanel.qml"))
      and 'ShellState.closePanel(id, "outside")' in _main106
      and "backdropPainted" in read("shell/qml/Dock.qml")
      and "effectPaintingDock || plate.backdropPainted" in read(
          "shell/qml/Dock.qml"))
# --- D107 auto-update lock + installer live-only (Pratik VM
# Dec 21 23:10/23:17 IST): raw-pacman Persistent-timer unit
# held db.lck invisibly at boot, manual -Syu blocked; stale
# lock would block forever. Script-backed units, yield to
# manual, stale-only cleanup, hard timeout, status file,
# /etc shadow migration, installer never in installed system.
_au106 = read("shell/data/systemd/glass-auto-update")
check("D107 auto-update lock safety + installer live-only",
      "clean_stale_lock" in _au106
      # BE110/D165: contention waits bounded, then yields --
      # the old immediate-yield string is superseded.
      and "manual pacman running" in _au106
      and "automatic $MODE update yields" in _au106
      and "timeout --signal=TERM" in _au106
      and "auto-update-status" in _au106
      and "ExecStart=/usr/lib/glassos/glass-auto-update install" in read(
          "shell/data/systemd/glass-update-install.service")
      and "Persistent=true" not in read(
          "shell/data/systemd/glass-update-install.timer")
      and "_migrate_auto_update" in read(
          "packaging/glass-shell/glass-shell.install")
      and "glass-auto-update %2" in read(
          "apps/glass-settings/src/settingsbackend.cpp")
      and "glass-installer in install closure" in read(
          "scripts/build-dependency-manifest.py")
      and "ConditionPathExists=!/run/archiso/bootmnt" in read(
          "shell/data/systemd/glass-remove-installer.service"))

# --- D108 menu disabled fade (Pratik Dec 22 01:12 IST: top-bar
# dialog options that cannot be used must fade). Disabled rows
# used legibility-boosted menuMuted (dark white 0.88 + halo,
# DemiBold) so they read enabled. Every menu delegate now
# fades the whole disabled row to Theme.menuDisabledOpacity
# (0.38, 0.5 Increase Contrast) of primary ink, no hover
# pill/white ink, click inert (pre-existing).
_mb108 = read("shell/qml/MenuBar.qml")
_dk108 = read("shell/qml/Dock.qml")
_cm108 = read("apps/glass-ui/qml/GlassContextMenu.qml")
check("D108 disabled menu rows fade in every menu",
      "menuDisabledOpacity" in read("shell/qml/Theme.qml")
      and "menuDisabledOpacity" in read("apps/glass-ui/qml/Theme.qml")
      and _mb108.count("Theme.menuDisabledOpacity") >= 2
      and "menuItem.modelData.enabled === false ? win.menuMuted" not in _mb108
      and "subItem.modelData.enabled === false" in _mb108
      and "Theme.menuDisabledOpacity" in _dk108
      and "ctxItem.modelData.enabled === false\n                                  ? win.ctxMuted" not in _dk108
      and _cm108.count("Theme.menuDisabledOpacity") >= 10
      and "enabledRow ? 1 : 0.6" not in _cm108
      and "enabledRow ? 1 : 0.85" not in _cm108
      and "Theme.menuDisabledOpacity" in read(
          "apps/glass-ui/qml/GlassSharePopover.qml")
      and "Theme.menuDisabledOpacity" in read(
          "apps/glass-calendar/qml/Main.qml")
      and "Theme.menuDisabledOpacity" in read(
          "apps/glass-notes/qml/Main.qml"))

# --- D105 backend batch78: last bare systemctl in pkexec root shells ---
# Idle logout + lid/power-key policy (kill -s HUP
# systemd-logind), journal storage (restart
# systemd-journald) and guest shared folders (reload smb,
# failure swallowed by `|| true`) ran bare systemctl in the
# root shell and settle re-read config only -- a daemon dying
# on restart/reload, or a running smb refusing the reload,
# read clean. All four now pass trusted absolute systemctl
# as argv (absent = refusal before pkexec), logind/journald
# verify is-active after, and the smb reload must succeed
# when smb is running (inactive stays tolerant: next start
# picks the config up).
_sb78 = read("apps/glass-settings/src/settingsbackend.cpp")
_tt78 = read("apps/glass-settings/tests/trusted-tools-test.cpp")
check("D138 logind/journald/smb pkexec systemctl trusted + verified",
      "systemctl kill -s HUP" not in _sb78
      and "systemctl restart systemd-journald" not in _sb78
      and "systemctl reload smb" not in _sb78
      and _sb78.count("verifySystemUnitRunning(") >= 4
      and all(n in _tt78 for n in (
          "journal-storage journald-not-active",
          "idle-logout logind-not-active",
          "sleep-policy logind-not-active",
          "guest-folders smb-reload-fails")))

# --- D105 security batch78: interpreter hooks + daemon QPA ---
# Store isHookEnvKey stripped PYTHONPATH/PERL5LIB/NODE_OPTIONS
# etc. (pkexec allowlists drop all), but every other trusted
# scrub list (shell trustedtool, settings x2 incl. Python orca
# + xdg-open handlers, files x2, handler-open apps) passed
# them into trusted children: xdg-open handlers and orca are
# Python, so a planted PYTHONPATH/PYTHONHOME in the session
# env rode into them. PYTHONHOME was absent even from Store.
# All non-installer scrub lists now strip the Store hook set;
# daemon units (alarm/calendar/reminders) also unset
# QT_QPA_PLATFORM_PLUGIN_PATH (Qt platform plugin steering
# into long-lived daemons; installer unit untouched).
_interp78 = ('"PYTHONPATH"', '"PYTHONHOME"', '"PYTHONSTARTUP"',
             '"PERL5LIB"', '"PERL5OPT"', '"RUBYLIB"', '"RUBYOPT"',
             '"NODE_OPTIONS"', '"GIT_SSH"', '"GIT_SSH_COMMAND"',
             '"SUDO_ASKPASS"', '"SSH_ASKPASS"')
_scrub78 = (
    "shell/src/trustedtool.h",
    "apps/glass-settings/src/settingsbackend.cpp",
    "apps/glass-settings/src/personalinputbackend.cpp",
    "apps/glass-files/src/filesmodel.cpp",
    "apps/glass-files/src/archivebrowse.cpp",
    "apps/glass-archive/src/backend.cpp",
    "apps/glass-browser/src/backend.cpp",
    "apps/glass-camera/src/backend.cpp",
    "apps/glass-clock/src/alarmstore.h",
    "apps/glass-disks/src/backend.cpp",
    "apps/glass-fonts/src/backend.cpp",
    "apps/glass-maps/src/backend.cpp",
    "apps/glass-music/src/backend.cpp",
    "apps/glass-notes/src/backend.cpp",
    "apps/glass-photos/src/backend.cpp",
    "apps/glass-podcasts/src/backend.cpp",
    "apps/glass-recorder/src/backend.cpp",
    "apps/glass-screenshot/src/backend.cpp",
    "apps/glass-text/src/backend.cpp",
    "apps/glass-translate/src/backend.cpp")
check("D139 trusted env scrubs interpreter hooks, daemons unset QPA plugin path",
      all(all(k in read(f) for k in _interp78) for f in _scrub78)
      and read("apps/glass-text/src/backend.cpp").count(
          '"PYTHONPATH"') >= 2
      and '"PYTHONHOME"' in read("apps/glass-store/src/trustedexe.h")
      and all("QT_QPA_PLATFORM_PLUGIN_PATH" in read(f)
              for f in _daemon_units))


# --- D108 backend batch79 (D106/D107 reserved for the two
# unpushed batch78 D105s: security + backend): personal-input
# pkexec root shells ran bare systemctl/firewall-cmd/ufw
# (backup timer on, backup-on-battery reload, autotz on,
# firewall block-all) and settle re-read file/is-enabled/
# zone only -- a timer/firewall dying at once read clean on.
# The comm-limits user script ran bare systemctl under a
# pinned PATH, silently dropping the Downtime level on a
# shadow/failure. All now trusted absolute argv/embedded,
# on verified is-active (ufw Status: active in root shell),
# unknown = could-not-be-confirmed.
_pi79 = read("apps/glass-settings/src/personalinputbackend.cpp")
_sb79 = read("apps/glass-settings/src/settingsbackend.cpp")
_tt79 = read("apps/glass-settings/tests/trusted-tools-test.cpp")
check("D140 personal timers/firewall + comm-limits verified, honest",
      _pi79.count("verifySystemUnitRunning(") >= 4
      and "systemctl daemon-reload" not in _pi79
      and "systemctl enable --now" not in _pi79
      and "systemctl start glass-autotz" not in _pi79
      and "firewall-cmd --set-default-zone" not in _pi79
      and "\"ufw default" not in _pi79
      and "vision-ufw-inactive" in _pi79
      and "if systemctl --user is-enabled" not in _sb79
      and all(n in _tt79 for n in (
          "backup-auto", "autotz", "firewall-block-all",
          "comm-limits script"))
      and " on not-active: honest" in _tt79)

# --- D108 security batch79: plugin/module loader env scrub ---
# Batches 73-78 scrubbed Qt/QML + interpreter hooks, but no
# list stripped the other .so-loader env classes trusted
# children actually load: OPENSSL_CONF/OPENSSL_MODULES/
# OPENSSL_ENGINES (curl in settings, python handlers),
# GIO_EXTRA_MODULES/GTK_MODULES/GTK_PATH (gio in disks,
# xdg-open/gtk-launch handlers), GST_PLUGIN_PATH/
# GST_PLUGIN_SYSTEM_PATH, SPA_PLUGIN_DIR (pw-record),
# ALSA_PLUGIN_DIR (arecord/parecord), GCONV_PATH/LOCPATH
# (every glibc child), LIBGL_DRIVERS_PATH/VK_ICD_FILENAMES/
# VK_LAYER_PATH (Qt GUI children kscreen-doctor/first-party
# apps). Planted in session env they rode into every trusted
# launch. All 21 scrub lists + Store isHookEnvKey + 3 daemon
# units now strip them. (D106/D107 reserved: batch78 security
# + backend78 both claimed D105 unpushed, renumber on rebase.)
_mod79 = ("OPENSSL_CONF", "OPENSSL_MODULES", "OPENSSL_ENGINES",
          "GIO_EXTRA_MODULES", "GTK_MODULES", "GTK_PATH",
          "GST_PLUGIN_PATH", "GST_PLUGIN_SYSTEM_PATH",
          "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR", "GCONV_PATH",
          "LOCPATH", "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
          "VK_LAYER_PATH")
_files79 = (
    "apps/glass-archive/src/backend.cpp",
    "apps/glass-browser/src/backend.cpp",
    "apps/glass-camera/src/backend.cpp",
    "apps/glass-clock/src/alarmstore.h",
    "apps/glass-disks/src/backend.cpp",
    "apps/glass-files/src/archivebrowse.cpp",
    "apps/glass-files/src/filesmodel.cpp",
    "apps/glass-fonts/src/backend.cpp",
    "apps/glass-maps/src/backend.cpp",
    "apps/glass-music/src/backend.cpp",
    "apps/glass-notes/src/backend.cpp",
    "apps/glass-photos/src/backend.cpp",
    "apps/glass-podcasts/src/backend.cpp",
    "apps/glass-recorder/src/backend.cpp",
    "apps/glass-screenshot/src/backend.cpp",
    "apps/glass-settings/src/personalinputbackend.cpp",
    "apps/glass-settings/src/settingsbackend.cpp",
    "apps/glass-translate/src/backend.cpp",
    "shell/src/trustedtool.h",
    "apps/glass-store/src/trustedexe.h")
check("D141 trusted env scrubs plugin/module loader env",
      all(all(k in read(f) for k in _mod79) for f in _files79)
      and all(read("apps/glass-text/src/backend.cpp").count(k) >= 2
              for k in _mod79)
      and all(all(k in read(f) for k in _mod79) for f in (
          "apps/glass-clock/daemon/glass-alarmd.service",
          "apps/glass-calendar/daemon/glass-calendard.service",
          "apps/glass-reminders/daemon/glass-remindd.service"))
      and "clock trusted env scrubs module loader env" in read(
          "apps/glass-clock/tests/trusted-player-test.cpp"))


# --- D109 backend batch80 (D105 greeter on tip; D106/D107
# reserved for the two unpushed batch78 D105s, D108 claimed
# by batch79 security+backend): diagnostics weekly script
# ran bare systemctl/journalctl/coreutils under a pinned
# PATH (/usr/local first), masked section failure behind a
# final echo (exit 0 with no report file), and ON settle
# re-read is-enabled only -- a timer dying at once or a
# first report that never landed read clean on. Trusted
# absolute tools embedded, failure exits nonzero, timer
# verified is-active, unknown = could-not-be-confirmed.
_pi80 = read("apps/glass-settings/src/personalinputbackend.cpp")
_pw80 = read("apps/glass-settings/tests/pending-wired-test.cpp")
check("D109 diagnostics script trusted tools + verified timer, honest",
      "systemctl --failed" not in _pi80
      and "journalctl -p" not in _pi80
      and "hostname; uname" not in _pi80
      and "glass-diagnostics.timer" in _pi80
      and "the timer did not stay running" in _pi80
      and "exit $fail" in _pi80
      and all(n in _pw80 for n in (
          "diagnostics script: trusted",
          "diagnostics on not-active: honest",
          "diagnostics on report-fail: honest")))

# --- D110 security batch80 (renumber on rebase: batch78/79
# lanes reserve D106-D109): config-file env scrub ---
# FONTCONFIG_FILE/PATH redirect fontconfig (fc-list in Fonts,
# every Qt GUI child) to a user config; SSL_CERT_FILE/DIR
# replace the CA trust store for curl/OpenSSL/Qt-network
# trusted children (Store fetches, Podcasts/Maps/Browser
# handlers). Neither was in any scrub list. QT_QPA_PLATFORM
# still stays (session imports it on purpose).
_cfg80 = ("FONTCONFIG_FILE", "FONTCONFIG_PATH",
          "SSL_CERT_FILE", "SSL_CERT_DIR")
check("D110 trusted env scrubs fontconfig/ssl-cert config env",
      all(all(k in read(f) for k in _cfg80) for f in (
          "shell/src/trustedtool.h",
          "apps/glass-archive/src/backend.cpp",
          "apps/glass-browser/src/backend.cpp",
          "apps/glass-camera/src/backend.cpp",
          "apps/glass-clock/src/alarmstore.h",
          "apps/glass-disks/src/backend.cpp",
          "apps/glass-files/src/archivebrowse.cpp",
          "apps/glass-files/src/filesmodel.cpp",
          "apps/glass-fonts/src/backend.cpp",
          "apps/glass-maps/src/backend.cpp",
          "apps/glass-music/src/backend.cpp",
          "apps/glass-notes/src/backend.cpp",
          "apps/glass-photos/src/backend.cpp",
          "apps/glass-podcasts/src/backend.cpp",
          "apps/glass-recorder/src/backend.cpp",
          "apps/glass-screenshot/src/backend.cpp",
          "apps/glass-settings/src/personalinputbackend.cpp",
          "apps/glass-settings/src/settingsbackend.cpp",
          "apps/glass-store/src/trustedexe.h",
          "apps/glass-text/src/backend.cpp",
          "apps/glass-translate/src/backend.cpp"))
      and all(all(k in read(f) for k in _cfg80) for f in (
          "apps/glass-clock/daemon/glass-alarmd.service",
          "apps/glass-calendar/daemon/glass-calendard.service",
          "apps/glass-reminders/daemon/glass-remindd.service")))

# --- D110 backend batch81 (D105 greeter on tip; D106/D107
# reserved for the two unpushed batch78 D105s, D108 claimed
# by batch79, D109 by batch80 diagnostics): backup-watch and
# warranty-remind generated user scripts ran bare coreutils
# (mkdir/awk/sort/mktemp/comm/tr/cp, ls/head/basename/sed/
# cut/date/cat/dirname, bare notify-send) under a pinned
# PATH (/usr/local first), masked failure behind exit 0 /
# unchecked seed, advanced seen-state on notify failure and
# marked the warranty year before notifying (notices lost),
# ON settle re-read is-enabled only. Trusted absolute tools,
# failure exits nonzero without touching state, timer
# verified is-active, first check verified at enable.
_pi81 = read("apps/glass-settings/src/personalinputbackend.cpp")
_pw81 = read("apps/glass-settings/tests/pending-wired-test.cpp")
check("D142 backup-watch + warranty scripts trusted tools + verified timers, honest",
      "tmp=$(mktemp)" not in _pi81
      and "gone=$(comm" not in _pi81
      and "proof=$(ls" not in _pi81
      and "base=$(basename" not in _pi81
      and "month=$(echo" not in _pi81
      and "userTimerNotActiveError" in _pi81
      and "deleted-backup check failed" in _pi81
      and "first warranty check" in _pi81
      and all(n in _pw81 for n in (
          "backup-watch script: trusted",
          "backup-watch notify-fail: honest",
          "backup-watch on not-active: honest",
          "warranty script: trusted",
          "warranty notify-fail: honest",
          "warranty on not-active: honest")))

# --- D111 security batch81 (renumber on rebase: batch78-80
# lanes reserve D106-D110): archive/compression tool-option
# env scrub. Files scrubbed UNZIP/TAR_OPTIONS but not
# UNZIPOPT (unzip reads it identically: -j flatten, -K keep
# setuid -- verified), and no archive env builder scrubbed
# the compressor option vars tar's gzip/xz/bzip2 children
# inherit (GZIP, XZ_OPT, XZ_DEFAULTS, BZIP, BZIP2 -- each
# verified to reach the child and alter/fail the run).
# Scoped to the three env builders that actually spawn
# tar/unzip/bsdtar; other apps never run them.
_arc81 = ('"UNZIPOPT"', '"GZIP"', '"XZ_OPT"',
          '"XZ_DEFAULTS"', '"BZIP"', '"BZIP2"')
check("D111 archive env scrubs unzip/compressor option env",
      all(all(k in read(f) for k in _arc81) for f in (
          "apps/glass-archive/src/backend.cpp",
          "apps/glass-files/src/archivebrowse.cpp",
          "apps/glass-files/src/filesmodel.cpp")))

# --- D112 backend batch82 (D106-D111 claimed by unpushed
# batch78-81 security/backend; renumber on rebase if the
# landing order changes): announce-time/archive-unused/
# trackpad-guard/Screen Time share/live-captions generated
# scripts+units trusted absolute tools + verified is-active
# ON, honest failure (no bare date/busctl/kdeconnect-cli/
# sleep under /usr/local-first PATH, no masked list/ps/
# pactl/whisper/notify failure, archive judged no bare
# tool -- flatpak already absolute, verify only).
_pi112 = read("apps/glass-settings/src/personalinputbackend.cpp")
check("D112 announce/archive/trackpad/share/captions trusted tools + verified ON, honest",
      _pi112.count("userUnitNotActiveError(") >= 6
      and "coreToolPath" in _pi112
      and '"It is $$("' in _pi112
      and "$$(date" not in _pi112
      and '["busctl"' not in _pi112
      and "$(kdeconnect-cli" not in _pi112
      and " sleep 5" not in _pi112
      and "stay running, so it may not run" in _pi112
      and "cannot read %s" in _pi112
      and "KWin reconfigure failed" in _pi112)

# --- D114 security batch82 (renumber on land over unpushed
# batch78-82 pile; backend82 took D112): git/makepkg steering
# env scrubbed from Store tool env. isHookEnvKey already
# scrubbed GIT_SSH_COMMAND/GIT_CONFIG_*/SSH_ASKPASS, but the
# AUR helper's git/makepkg children still inherited
# GIT_ASKPASS (fake credential prompt), GIT_EXEC_PATH/
# GIT_TEMPLATE_DIR/GIT_DIR/GIT_WORK_TREE & friends (shadow
# git subcommands, planted hooks, repo/worktree redirect),
# GIT_ALLOW_PROTOCOL/GIT_PROXY_COMMAND (ext transport / proxy
# command exec), GIT_PAGER/GIT_EXTERNAL_DIFF/GIT_EDITOR
# (exec on pager/diff/edit), and makepkg steering PACMAN
# (sudo $PACMAN), PKGDEST/SRCDEST/SRCPKGDEST/LOGDEST/
# BUILDDIR (output redirect), GNUPGHOME/GPGKEY (signature
# keyring/key redirect). GIT_CONFIG_GLOBAL/SYSTEM already
# covered by the GIT_CONFIG_ prefix -- pinned in the test.
_git82 = ("GIT_ASKPASS", "GIT_SSH_VARIANT", "GIT_EXEC_PATH",
          "GIT_TEMPLATE_DIR", "GIT_DIR", "GIT_WORK_TREE",
          "GIT_INDEX_FILE", "GIT_OBJECT_DIRECTORY",
          "GIT_ALTERNATE_OBJECT_DIRECTORIES", "GIT_COMMON_DIR",
          "GIT_NAMESPACE", "GIT_ALLOW_PROTOCOL",
          "GIT_PROXY_COMMAND", "GIT_PAGER", "GIT_EXTERNAL_DIFF",
          "GIT_EDITOR", "GIT_SEQUENCE_EDITOR",
          "GIT_TERMINAL_PROMPT", "PACMAN", "PKGDEST", "SRCDEST",
          "SRCPKGDEST", "LOGDEST", "BUILDDIR", "GNUPGHOME",
          "GPGKEY")
check("D114 store trusted env scrubs git/makepkg steering env",
      all('"' + k + '"' in read("apps/glass-store/src/trustedexe.h")
          for k in _git82)
      and "git/makepkg steering env scrubbed" in read(
          "apps/glass-store/tests/trustedexe_test.cpp"))

# --- D115 family purchase/subscription sharing honest
# (backend batch83; renumber over unpushed batch78-82 pile
# on land): flatpak failure was masked as an empty shared
# library, first write ran the ~/.local/share script by
# path through runCapture (trustedExe refuses it outside
# the harness, so ON always failed for real), ON never
# verified the timer is-active, pkexec root shell ran bare
# install/chown, ExecStart unquoted, identity from $USER.
_fam83 = read("apps/glass-settings/src/personalinputbackend.cpp")
_fam83 = _fam83[_fam83.index("setFamilyLibrarySharing"):]
_fam83 = _fam83[:_fam83.index("setFamilyPurchaseSharing")]
check("D115 family library sharing trusted + verified ON",
      "returncode" in _fam83
      and "sys.exit(1)" in _fam83
      and "getpwuid" in _fam83
      and 'environ.get(\\"USER\\"' not in _fam83
      and "runCapture(pythonExe" in _fam83
      and "runCapture(scriptPath" not in _fam83
      and "did not stay " in _fam83
      and "is-active" in _fam83
      and 'trustedExe(QStringLiteral("install"))' in _fam83
      and 'trustedExe(QStringLiteral("chown"))' in _fam83
      and 'ExecStart=\\"' in _fam83)

# --- D115 security batch83: AUR helper config redirect ---
# sanitizedToolEnv kept session XDG_CONFIG_HOME, so a planted
# redirect steered yay/paru config (pacmanBin/makepkgBin/
# editor), makepkg.conf (PACMAN/PKGDEST/GPGKEY) and git
# config (core.sshCommand/credential.helper) under
# $XDG_CONFIG_HOME -- bypassing the env scrubs. Stripped for
# yay/paru spawns only (helper falls back to ~/.config);
# flatpak/routed apps keep the user's config home.
_te115 = read("apps/glass-store/src/trustedexe.h")
_be115 = read("apps/glass-store/src/backend.cpp")
check("D143 aur helper xdg config redirect stripped",
      "stripAurConfigRedirect" in _te115
      and 'remove(QStringLiteral("XDG_CONFIG_HOME"))' in _te115
      and "stripAurConfigRedirect(e)" in _be115
      and 'QStringLiteral("yay")' in _be115
      and 'QStringLiteral("paru")' in _be115
      and "aur helper xdg config redirect" in read(
          "apps/glass-store/tests/trustedexe_test.cpp"))

# --- D116 DAV sync generated config/unit (backend batch84):
# password.fetch ran bare secret-tool (PATH lookup inside the
# timer service, keyring reader shadowable; trusted path was
# resolved then discarded), ExecStart unquoted, enable --now
# never verified is-active, and email/url interpolated raw
# into TOML basic strings (quote/backslash break-out).
_dav84 = read("apps/glass-settings/src/personalinputbackend.cpp")
check("D116 DAV sync trusted secret-tool + quoted ExecStart + "
      "verified timer + escaped config",
      "davConfigEscape(secretTool)" in _dav84
      and "davConfigEscape(email)" in _dav84
      and "davConfigEscape(server)" in _dav84
      and '\\"secret-tool\\", \\"lookup\\"' not in _dav84
      and 'ExecStart=\\"%1\\" sync' in _dav84
      and "davActiveExit" in _dav84
      and "glass-dav-sync.timer" in _dav84
      and "stay running" in _dav84)

# --- D116 security batch84: AUR helper cache redirect ---
# sanitizedToolEnv kept session XDG_CACHE_HOME (+ yay's
# AURDEST build-dir env), so a planted redirect pointed
# yay/paru build+clone cache ($XDG_CACHE_HOME/yay,
# $XDG_CACHE_HOME/paru/clone) at attacker-prepared trees:
# devel checks in -Qua run git inside those clones (planted
# .git/config core.fsmonitor/sshCommand/ext remote = exec on
# a read-only update check), and a future AUR install would
# reuse planted PKGBUILD clones instead of fresh AUR ones.
# Stripped for yay/paru spawns only (helper falls back to
# ~/.cache); flatpak/routed apps keep their cache home.
_te116 = read("apps/glass-store/src/trustedexe.h")
_be116 = read("apps/glass-store/src/backend.cpp")
check("D144 aur helper xdg cache redirect stripped",
      "stripAurCacheRedirect" in _te116
      and 'remove(QStringLiteral("XDG_CACHE_HOME"))' in _te116
      and 'remove(QStringLiteral("AURDEST"))' in _te116
      and "stripAurCacheRedirect(e)" in _be116
      and 'QStringLiteral("yay")' in _be116
      and 'QStringLiteral("paru")' in _be116
      and "aur helper xdg cache redirect" in read(
          "apps/glass-store/tests/trustedexe_test.cpp"))

# --- D117 backend batch85 (renumber over unpushed batch78-84
# pile D106-D116 by landing order): generated unit/script bare
# tools in settingsbackend. Auto-empty-trash ExecStart ran bare
# find + rm -rf under PATH=/usr/local first, failure masked by
# "; true"; ask-to-join/ask-hotspots watcher scripts embedded
# trusted nmcli/notify-send but ran bare grep/mktemp/rm/awk/
# sort/mkdir/cksum/cut/date (+tr) and bare glass-settings.
_sb85 = read("apps/glass-settings/src/settingsbackend.cpp")
_tt85 = read("apps/glass-settings/tests/trusted-tools-test.cpp")
check("D117 trash + ask-join generated tools trusted, honest",
      'exeOr(QStringLiteral("find"))' in _sb85
      and 'exeOr(QStringLiteral("rm"))' in _sb85
      and 'exeOr(QStringLiteral("grep"))' in _sb85
      and 'exeOr(QStringLiteral("glass-settings"))' in _sb85
      and '"ExecStart=/bin/sh -c \\"find' not in _sb85
      and "(glass-settings >/dev/null" not in _sb85
      and "batch85 trash unit trusted find/rm" in _tt85
      and "batch85 ask-join script trusted tools only" in _tt85
      and "batch85 ask-hotspots script trusted tools only"
          in _tt85)

# --- D117 security batch85: AUR helper HOME redirect ---
# yay/paru + their git/makepkg children resolve ~/.config,
# ~/.cache, ~/.gitconfig, ~/.makepkg.conf, ~/.gnupg from HOME,
# so a planted session HOME bypasses the XDG_CONFIG_HOME /
# XDG_CACHE_HOME / GNUPGHOME strips (batches 82-84, unpushed).
# Store must pin HOME to the passwd home for yay/paru only,
# after caller env, never QDir::homePath (which reads $HOME).
_te85 = read("apps/glass-store/src/trustedexe.h")
_be85 = read("apps/glass-store/src/backend.cpp")
check("D145 aur helper HOME pinned to passwd home",
      "pinAurHelperHome" in _te85
      and "getpwuid" in _te85 and "pw_dir" in _te85
      and 'env.insert(QStringLiteral("HOME")' in _te85
      and "pinAurHelperHome(e)" in _be85
      and _be85.index("applyCallerEnv(e, env)")
          < _be85.index("pinAurHelperHome(e)")
      and 'QStringLiteral("yay")' in _be85[
          _be85.index("applyCallerEnv(e, env)"):
          _be85.index("pinAurHelperHome(e)") + 40]
      and 'QStringLiteral("paru")' in _be85[
          _be85.index("applyCallerEnv(e, env)"):
          _be85.index("pinAurHelperHome(e)") + 40])

# --- D118 backend batch86 (renumber over unpushed batch78-85
# pile D106-D117 by landing order): remaining generated-script
# bare tools in settingsbackend under pinned PATH=/usr/local
# first -- vpn-disconnect awk, vpn-metered mktemp/rm,
# bt-autoswitch grep, video-battery mkdir/cat/rm, app-limit
# mkdir/date/id, comm-limits mkdir/touch/cat/cut/sed/
# systemctl/grep/head/date/mktemp/rm/id/stat, bt-pause
# grep/awk/sleep; app-limit/comm-limits/bt-pause ExecStart
# unquoted. Restrictions is polkit JS, no script.
_sb86 = read("apps/glass-settings/src/settingsbackend.cpp")
_tt86 = read("apps/glass-settings/tests/trusted-tools-test.cpp")
check("D118 remaining generated-script tools trusted, quoted",
      'exeOr(QStringLiteral("awk"))' in _sb86
      and 'exeOr(QStringLiteral("sleep"))' in _sb86
      and '"id", "stat", "mv"})' in _sb86
      and "commTools" in _sb86
      and "| awk -F: '$2==\\\"vpn" not in _sb86
      and "active=$(mktemp)" not in _sb86
      and "if systemctl --user is-enabled" not in _sb86
      and "sleep 2\\n" not in _sb86
      and "batch86 vpn-disconnect script trusted" in _tt86
      and "batch86 comm-limits script+unit trusted" in _tt86
      and "batch86 bt-pause script+unit trusted" in _tt86)

# --- D118 flatpak installation redirect (security batch86):
# sanitizedToolEnv kept session FLATPAK_USER_DIR/
# FLATPAK_SYSTEM_DIR/FLATPAK_CONFIG_DIR/FLATPAK_RUN_DIR/
# FLATPAK_SYSTEM_CACHE_DIR + XDG_DATA_HOME + HOME, so a planted
# redirect pointed every Store flatpak job (search/install/
# update/remove/launch/permissions, --user first on launch) at
# an attacker-prepared installation shadowing real app ids.
# stripFlatpakRedirect removes the FLATPAK_*/XDG_DATA_HOME keys
# and pins HOME to the passwd home, applied at every flatpak
# launch site; the weekly offload unit unsets them + HOME=%h.
_te118 = read("apps/glass-store/src/trustedexe.h")
_be118 = read("apps/glass-store/src/backend.cpp")
_dp118 = read("apps/glass-store/src/downloadpolicy.h")
check("D146 flatpak env redirect stripped at every launch site",
      "stripFlatpakRedirect" in _te118
      and all(k in _te118 for k in (
          "FLATPAK_USER_DIR", "FLATPAK_SYSTEM_DIR",
          "FLATPAK_CONFIG_DIR", "FLATPAK_RUN_DIR",
          "FLATPAK_SYSTEM_CACHE_DIR", "XDG_DATA_HOME",
          "getpwuid"))
      and _be118.count("stripFlatpakRedirect") >= 2
      and "sanitizedFlatpakEnv" in _be118
      and "UnsetEnvironment=FLATPAK_USER_DIR" in _dp118
      and "Environment=HOME=%h" in _dp118)

# --- D119 backend batch87 (renumbered above unpushed
# batch78-86 claims D106-D118): hotspot-idle ExecStart ran
# bare awk/grep under the systemd user PATH (/usr/local/bin
# first), masked nmcli-down failure behind "; true", and an
# ip failure counted as 0 clients and brought the hotspot
# down. Trusted quoted nmcli/ip/awk/grep only; nmcli/ip/awk
# failure exits nonzero; non-numeric client count exits
# nonzero; down failure is the unit exit.
_sb87 = read("apps/glass-settings/src/settingsbackend.cpp")
_hs87 = _sb87[_sb87.index("void SettingsBackend::setHotspotPowerSaving"):
              _sb87.index("void SettingsBackend::setUserService(")]
check("D119 hotspot-idle trusted tools, failure surfaces",
      'exeOr(QStringLiteral("awk"))' in _hs87
      and 'exeOr(QStringLiteral("grep"))' in _hs87
      and "shellQuote(exeOr" in _hs87
      and "| awk" not in _hs87 and "| grep" not in _hs87
      and "; true" not in _hs87 and "|| true" not in _hs87
      and "|| exit 1" in _hs87
      and "case $$clients" in _hs87
      and "case $$dev in '') exit 0" in _hs87
      and "[ -n $$dev ]" not in _hs87
      and "batch87 hotspot-idle" in read(
          "apps/glass-settings/tests/trusted-tools-test.cpp"))

# --- D119 Settings flatpak env-redirect (security batch87):
# batch86 stripped FLATPAK_*/XDG_DATA_HOME/HOME only in Store.
# Settings trustedToolEnv (both backends) kept them, so a planted
# session redirect steered the Privacy permission ledger
# (flatpak permission-list/set/reset via run()) and the generated
# glass-update-apps / glass-archive-unused / family-sharing units
# at an attacker-prepared installation/permission store -- the
# pane would show/edit a fake ledger while the portal kept using
# the real one. Strip + pin HOME for flatpak launches, and
# UnsetEnvironment + HOME=%h in the generated units; the family
# script scrubs its own env before calling flatpak.
_sb119 = read("apps/glass-settings/src/settingsbackend.cpp")
_pb119 = read("apps/glass-settings/src/personalinputbackend.cpp")
check("D147 settings flatpak env-redirect stripped",
      all(k in _sb119 and k in _pb119 for k in (
          "FLATPAK_USER_DIR", "FLATPAK_SYSTEM_DIR",
          "FLATPAK_CONFIG_DIR", "FLATPAK_RUN_DIR",
          "FLATPAK_SYSTEM_CACHE_DIR", "XDG_DATA_HOME",
          "stripSettingsFlatpakRedirect"))
      and _sb119.count("UnsetEnvironment=FLATPAK_USER_DIR") >= 1
      and _pb119.count("UnsetEnvironment=FLATPAK_USER_DIR") >= 2
      and "Environment=HOME=%h" in _sb119
      and _pb119.count("Environment=HOME=%h") >= 2
      and _pb119.count("os.environ.pop") >= 2)

# --- D120 daily update-check honest failure (backend batch88):
# `checkupdates > glass-updates.txt 2>/dev/null; true` truncated
# the previous good list on network/tool failure and the service
# succeeded, so empty read as up-to-date. Temp file + replace
# only on rc 0/2 + exit rc otherwise; trusted mv/rm; ON refused
# when checkupdates/fakeroot absent from trusted dirs.
_sb120 = read("apps/glass-settings/src/settingsbackend.cpp")
_i120 = _sb120.index("void SettingsBackend::setAutoUpdateCheck")
_seg120 = _sb120[_i120:_sb120.index("void SettingsBackend::emptyTrash", _i120)]
check("D120 auto-update-check failure surfaces, list kept",
      "glass-updates.txt" in _seg120 and '.tmp' in _seg120
      and "rc=$$?" in _seg120 and "-eq 2" in _seg120
      and "exit $$rc" in _seg120
      and 'exeOr(QStringLiteral("mv"))' in _seg120
      and 'exeOr(QStringLiteral("rm"))' in _seg120
      and 'trustedExe(QStringLiteral("checkupdates"))' in _seg120
      and 'trustedExe(QStringLiteral("fakeroot"))' in _seg120
      and "2>/dev/null; " not in _seg120)

# --- D120 Settings system-bus env-redirect (security
# batch88): trustedToolEnv in both Settings backends kept
# DBUS_SYSTEM_BUS_ADDRESS, so a planted session value
# (user manager environment.d import, dbus activation)
# steered every system-bus trusted tool Settings launches
# (timedatectl, systemctl, nmcli, bluetoothctl,
# firewall-cmd, resolvectl, powerprofilesctl) at an
# attacker bus serving fake replies. Stripping it falls
# back to the fixed system socket. Session bus address is
# kept (legit per-session).
_sb120 = read("apps/glass-settings/src/settingsbackend.cpp")
_pb120 = read("apps/glass-settings/src/personalinputbackend.cpp")
check("D148 Settings strips DBUS_SYSTEM_BUS_ADDRESS redirect",
      _sb120.count('"DBUS_SYSTEM_BUS_ADDRESS"') >= 1
      and _pb120.count('"DBUS_SYSTEM_BUS_ADDRESS"') >= 1
      and "batch88" in _sb120 and "batch88" in _pb120)

# --- D121 downtime start honest failure (backend batch89):
# start unit ran `notify-send ...; loginctl lock-session`, so a
# failed notification (no daemon / tool absent baked as
# /usr/bin/notify-send by exeOr) was masked whenever the lock
# succeeded -- session locked with no warning and unit success.
# Capture notify rc, still lock, exit first failure; ON refused
# when notify-send (or loginctl with Block) is not trusted.
_sb121 = read("apps/glass-settings/src/settingsbackend.cpp")
_i121 = _sb121.index("void SettingsBackend::applyDowntime")
_seg121 = _sb121[_i121:_sb121.index("void SettingsBackend::setDowntime(", _i121)]
check("D121 downtime notify failure surfaces, lock still runs",
      "rc=$$?" in _seg121 and "lrc=$$?" in _seg121
      and "exit $$rc" in _seg121 and "exit $$lrc" in _seg121
      and 'trustedExe(QStringLiteral("notify-send"))' in _seg121
      and 'trustedExe(QStringLiteral("loginctl"))' in _seg121
      and 'QStringLiteral("; ")' not in _seg121)

# --- D122 app-limit notify retry (backend batch90): watcher
# ran notify-send then set notified=1 unconditionally, so a
# failed notification was never retried that day and a
# successful block lock masked it (unit success). Mark
# notified only on notify success, still lock, exit the
# first failure; the 1-minute timer then retries.
_sb122 = read("apps/glass-settings/src/settingsbackend.cpp")
_i122 = _sb122.index("void SettingsBackend::applyAppLimit")
_seg122 = _sb122[_i122:_sb122.index(
    "void SettingsBackend::setAppLimit(", _i122)]
check("D122 app-limit notify failure retries, lock still runs",
      "nrc=$?" in _seg122 and "lrc=$?" in _seg122
      and "rc=$nrc" in _seg122 and "exit $rc" in _seg122
      and _seg122.index("nrc=$?")
          < _seg122.index("notified=1")
      and "printf '%%s" not in _seg122
      and "printf '%s %s %s" in _seg122)

# --- D122 shell+Store system-bus env-redirect (security
# batch90): shell trustedToolEnv and Store sanitizedToolEnv
# kept DBUS_SYSTEM_BUS_ADDRESS, so a planted session value
# (user manager environment.d import, dbus activation)
# steered system-bus trusted tools (shell nmcli/
# bluetoothctl/systemctl power actions/loginctl lock;
# Store nmcli metered probe, flatpak system ops) at an
# attacker bus serving fake replies. Stripping it falls
# back to the fixed system socket; session-bus address is
# kept (legit per-session). Store pkexec env was already
# allowlist-clean. Settings side is batch88 pile (D120).
_tt122 = read("shell/src/trustedtool.h")
_te122 = read("apps/glass-store/src/trustedexe.h")
check("D149 shell+Store strip DBUS_SYSTEM_BUS_ADDRESS redirect",
      _tt122.count('"DBUS_SYSTEM_BUS_ADDRESS"') >= 1
      and _te122.count('"DBUS_SYSTEM_BUS_ADDRESS"') >= 1
      and "batch90" in _tt122 and "batch90" in _te122
      and "DBUS_SYSTEM_BUS_ADDRESS" in read(
          "shell/tests/consumer-test.cpp")
      and "DBUS_SYSTEM_BUS_ADDRESS" in read(
          "apps/glass-store/tests/trustedexe_test.cpp"))

# --- D123 app-limit unknown idle (backend batch91): watcher
# counted a minute whenever IdleHint was not "yes", so a
# failed loginctl show-user (empty value) counted as active
# time and could reach the notify/lock limit on no evidence,
# unit success masking it. Only explicit "no" counts;
# unknown does not count and exits the idle-check failure.
_sb123 = read("apps/glass-settings/src/settingsbackend.cpp")
_i123 = _sb123.index("void SettingsBackend::applyAppLimit")
_seg123 = _sb123[_i123:_sb123.index(
    "void SettingsBackend::setAppLimit(", _i123)]
check("D123 app-limit unknown idle does not count, unit fails",
      "irc=$?" in _seg123 and "rc=$irc" in _seg123
      and '[ \\"$idle\\" = \\"no\\" ]' in _seg123
      and '[ \\"$idle\\" != \\"yes\\" ]' in _seg123
      and 'if [ \\"$idle\\" != \\"yes\\" ]; then' not in _seg123)


# --- D123 session-bus/runtime pin (security batch91): shell
# trusted tools (busctl --user, systemctl --user, wpctl/pactl/
# pw-*) and Store tools/pkexec kept inherited
# XDG_RUNTIME_DIR/DBUS_SESSION_BUS_ADDRESS -- a planted value
# (environment.d import, dbus activation, systemctl --user
# set-environment) steered them at a fake session bus/runtime
# (fake unit state/success, fake audio devices, pkexec agent
# lookup). Both env builders now pin the canonical logind
# runtime /run/user/<uid> + unix:path=<runtime>/bus, fail-closed
# (both removed) when that dir does not exist; Store caller env
# cannot re-add either key. Settings pin is the next candidate.
_shell91 = read("shell/src/trustedtool.h")
_store91 = read("apps/glass-store/src/trustedexe.h")
check("D150 shell+Store pin session bus/runtime env",
      "pinSessionBusEnv" in _shell91
      and "pinSessionBusEnv(env)" in _shell91
      and "pinSessionBusEnv" in _store91
      and _store91.count("pinSessionBusEnv(env)") >= 2
      and "/run/user/%1" in _shell91
      and "/run/user/%1" in _store91
      and "getuid()" in _shell91
      and "getuid()" in _store91
      and "unix:path=" in _shell91
      and "unix:path=" in _store91
      and '"XDG_RUNTIME_DIR"' in _store91
      and '"DBUS_SESSION_BUS_ADDRESS"' in _store91)

# --- D124 comm-limits watcher failure masking (backend
# batch92): resume cleared the frozen-PID record even when
# SIGCONT failed (app stopped forever, record gone), the
# exempt path dropped it the same way, a failed downtime
# is-enabled read as "downtime off", state rewrites truncated
# in place, and the script ended `true` so unit + Settings
# settle reported success. Failed resumes keep their record,
# unknown downtime fails the unit, state swaps by rename.
_sb124 = read("apps/glass-settings/src/settingsbackend.cpp")
_i124 = _sb124.index("void SettingsBackend::applyCommLimits")
_seg124 = _sb124[_i124:_sb124.index(
    "void SettingsBackend::setCommLimits(", _i124)]
check("D124 comm-limits failures surface, frozen records kept",
      "exit $rc" in _seg124 and "dt_state=" in _seg124
      and '\\"$mv\\" \\"$tmp\\" \\"$state\\"' in _seg124
      and ': > \\"$state\\"' not in _seg124
      and '"true\\n"' not in _seg124
      and "kill -CONT" in _seg124)


# --- D124 Settings session-bus/runtime pin (security batch92,
# shell+Store batch91 twin): Settings trustedToolEnv kept
# inherited XDG_RUNTIME_DIR/DBUS_SESSION_BUS_ADDRESS and both
# sanitizedPkexecEnv copies copied them -- a planted value
# steered systemctl/busctl --user, wpctl/pactl, secret-tool
# and the pkexec polkit-agent lookup at a fake session
# bus/runtime (fake unit/audio/keyring state, fake success).
# Both backends pin the canonical logind runtime
# /run/user/<uid> + its bus socket, or remove both
# fail-closed when that dir is absent.
_sb124 = read("apps/glass-settings/src/settingsbackend.cpp")
_pb124 = read("apps/glass-settings/src/personalinputbackend.cpp")
check("D151 Settings pins session bus/runtime env",
      _sb124.count("pinSessionBusEnv(env)") >= 2
      and _pb124.count("pinSessionBusEnv(env)") >= 2
      and '"/run/user/%1"' in _sb124
      and '"/run/user/%1"' in _pb124
      and '"XAUTHORITY", "XDG_RUNTIME_DIR"' not in _sb124
      and '"XAUTHORITY", "XDG_RUNTIME_DIR"' not in _pb124)

# --- D125 video-on-battery watcher failure masking (backend
# batch93): restore deleted the previous-profile record even
# when powerprofilesctl set failed (stuck on power-saver,
# record gone), a failed `get` exited 0 (unknown counted as
# success), AC-restore dropped the record the same way, and
# the script ended `true` so unit + Settings settle reported
# success. Failed restores keep their record, unknown profile
# fails the unit.
_sb125 = read("apps/glass-settings/src/settingsbackend.cpp")
_i125 = _sb125.index(
    "void SettingsBackend::setVideoStreamingOnBattery")
_seg125 = _sb125[_i125:_sb125.index(
    "// Firmware power settings", _i125)]
check("D125 video-battery failures surface, profile record kept",
      "exit $rc" in _seg125
      and "cur=$($pp get) || exit 1" in _seg125
      and '"true\\n"' not in _seg125
      and '2>/dev/null\\n"' not in _seg125)

# --- D125 security batch93 (renumber over batch78-92 pile +
# parallel batch93 lanes by landing order, never force):
# DISPLAY/WAYLAND_DISPLAY/XAUTHORITY were copied verbatim into
# every pkexec env (Store trustedexe.h, Settings both
# backends), steering the polkit agent/root tool at a planted
# display or cookie file. All three must validate multi-seat-
# safe (bare wayland-N socket in /run/user/<uid>, local :N
# with /tmp/.X11-unix/X<N>, canonical owned XAUTHORITY under
# runtime or ~/.Xauthority) and drop anything else.
_d125 = [read("apps/glass-store/src/trustedexe.h"),
         read("apps/glass-settings/src/settingsbackend.cpp"),
         read("apps/glass-settings/src/personalinputbackend.cpp")]
check("D152 pkexec display env validated, planted dropped",
      all("insertValidatedDisplayEnv" in t
          and "validatedWaylandDisplay" in t
          and "validatedXauthority" in t
          and "/tmp/.X11-unix/X" in t
          and '"/run/user/"' in t
          and 'for (const char* key : {"DISPLAY", "WAYLAND_DISPLAY",\n                            "XAUTHORITY", "LANG"' not in t
          for t in _d125))


# --- D126 backend batch94 (renumber over batch78-93 pile
# D109-D125 claims by landing order): ask-to-join +
# ask-hotspots watcher scripts wrote throttle state before
# notifying and masked nmcli/notify failures (exit 0 / true),
# so a failed notification read as shown for an hour and a
# dead watcher reported unit success. Scripts must check
# nmcli radio/scan, record state only after notify/connect
# outcome, and exit nonzero on failure. Batch85 pile only
# made helper tools trusted in these scripts -- on landing,
# keep its trusted assignments and these failure checks.
_sb126 = read("apps/glass-settings/src/settingsbackend.cpp")
_tt126 = read("apps/glass-settings/tests/trusted-tools-test.cpp")
check("D126 ask-join/hotspots failures surface, state after notify",
      _sb126.count("radio=$($nm -t -f WIFI radio) || exit 1") == 2
      and _sb126.count('connection show > \\"$raw\\"') == 2
      and _sb126.count('wifi list"') == 2
      and "batch94 ask-join script failure surfaces" in _tt126
      and "batch94 ask-hotspots script failure surfaces" in _tt126)

# --- D126 audio-server env redirect (security batch94): shell +
# Settings trustedToolEnv kept PULSE_SERVER/PULSE_CLIENTCONFIG/
# PULSE_COOKIE + PIPEWIRE_REMOTE/PIPEWIRE_RUNTIME_DIR/
# PIPEWIRE_CONFIG_DIR/PIPEWIRE_MODULE_DIR, so a planted session
# value steered wpctl/pactl/pw-record/parecord/pipewire at a fake
# audio server (fake volume/mute/module success, mic capture to
# attacker remote) and PIPEWIRE_CONFIG_DIR/MODULE_DIR at planted
# client config/modules -- bypassing the batch91/92 runtime pin.
_aud94 = ("PULSE_SERVER", "PULSE_CLIENTCONFIG", "PULSE_COOKIE",
          "PIPEWIRE_REMOTE", "PIPEWIRE_RUNTIME_DIR",
          "PIPEWIRE_CONFIG_DIR", "PIPEWIRE_MODULE_DIR")
check("D153 shell+Settings audio-server env redirect stripped",
      all(f'"{k}"' in read(f) for k in _aud94 for f in (
          "shell/src/trustedtool.h",
          "apps/glass-settings/src/settingsbackend.cpp",
          "apps/glass-settings/src/personalinputbackend.cpp"))
      and '"wpctl"' in read("shell/src/trustedtool.h")
      and '"pactl"' in read(
          "apps/glass-settings/src/settingsbackend.cpp"))

# --- D127 vpn-metered watcher failures surface (backend
# batch95): active-list/probe/down/notify failures must not
# read as "not metered / VPN disconnected" success.
_sb127 = read("apps/glass-settings/src/settingsbackend.cpp")
_tt127 = read("apps/glass-settings/tests/trusted-tools-test.cpp")
check("D127 vpn-metered failures surface, no false disconnected",
      '--active > \\"$active\\" || exit 1' in _sb127
      and 'connection down \\"$name\\" || failed=1' in _sb127
      and "VPN could not be disconnected" in _sb127
      and "batch95 vpn-metered script failure surfaces" in _tt127)

# --- D127 non-pkexec display env validated (security batch95;
# batch93 did pkexec only). trustedToolEnv/sanitizedToolEnv
# inherited DISPLAY/WAYLAND_DISPLAY/XAUTHORITY verbatim, so a
# planted session value steered glass-passwords/kwallet/
# seahorse/Settings/Store launches at an attacker compositor
# or X server (screen+keystroke capture) or cookie file.
for _f95 in ("shell/src/trustedtool.h",
             "apps/glass-store/src/trustedexe.h",
             "apps/glass-settings/src/settingsbackend.cpp",
             "apps/glass-settings/src/personalinputbackend.cpp"):
    _s95 = read(_f95)
    check(f"D127 {_f95} validates display env",
          "insertValidatedDisplayEnv95(env)" in _s95
          and "validatedWaylandDisplay95" in _s95
          and "validatedXauthority95" in _s95)
check("D154 store caller cannot re-add display env",
      '"DISPLAY", "WAYLAND_DISPLAY",' in read(
          "apps/glass-store/src/trustedexe.h"))

# --- D128 vpn-disconnect-on-lock watcher failures surface
# (backend batch96): dbus-monitor EOF / nmcli list / down
# failures must not read as clean success in a
# Restart=on-failure watcher; could-not notify, exit nonzero.
_sb128 = read("apps/glass-settings/src/settingsbackend.cpp")
_tt128 = read("apps/glass-settings/tests/trusted-tools-test.cpp")
check("D128 vpn-disconnect-on-lock failures surface, watcher restarts",
      'show --active) || failed=1' in _sb128
      and 'VPN could not be disconnected' in _sb128
      and 'monitor stream ended' in _sb128
      and "batch96 vpn-disconnect-on-lock failures surface" in _tt128)

# --- D128 security batch96: trusted env scrubs locale catalog hooks ---
# Shell/Settings(x2)/Store trusted-env copies scrubbed Qt/loader
# hooks but passed LOCPATH/NLSPATH -- glibc setlocale() loads
# locale archives from LOCPATH, catgets() message catalogs from
# NLSPATH, so a planted user-writable path steered locale/catalog
# parsing in trusted launches. LANG/LC_ALL stay (name only; i18n).
_loc96 = ('"LOCPATH"', '"NLSPATH"')
check("D155 trusted env scrubs locale catalog env",
      all(all(k in read(f) for k in _loc96) for f in (
          "shell/src/trustedtool.h",
          "apps/glass-settings/src/settingsbackend.cpp",
          "apps/glass-settings/src/personalinputbackend.cpp",
          "apps/glass-store/src/trustedexe.h"))
      and "trusted tool env scrubs locale catalog env" in read(
          "shell/tests/consumer-test.cpp")
      and "per-app trusted env scrubs locale catalog env" in read(
          "apps/glass-store/tests/trustedexe_test.cpp"))

# --- D129 video-battery watcher failures surface (backend
# batch97): pp get/set/mkdir failures must not read as clean
# success, and previous-profile is deleted only after the
# restore set actually lands (never stuck on power-saver
# with the remembered profile thrown away).
_sb129 = read("apps/glass-settings/src/settingsbackend.cpp")
_tt129 = read("apps/glass-settings/tests/trusted-tools-test.cpp")
check("D129 video-battery failures surface, profile kept",
      '\\"$mkdir\\" -p \\"$dir\\" || exit 1' in _sb129
      and 'cur=$($pp get) || exit 1' in _sb129
      and '$pp set power-saver || exit 1' in _sb129
      and "batch97 video-battery failures surface" in _tt129)

# --- D129 security batch97: trusted env scrubs GTK/GIO module hooks ---
# Shell/Settings(x2)/Store trusted-env copies scrubbed Qt/loader
# hooks but passed GIO_MODULE_DIR/GIO_EXTRA_MODULES/GTK_PATH/
# GTK_EXE_PREFIX/GTK_DATA_PREFIX/GTK_IM_MODULE_FILE/
# GDK_PIXBUF_MODULE_FILE/GDK_PIXBUF_MODULEDIR/GSETTINGS_SCHEMA_DIR
# -- GIO loads .so extensions from GIO_MODULE_DIR into seahorse/
# secret-tool/flatpak/xdg-open GTK handlers, GTK/pixbuf vars name
# module/loader .so files. GTK_THEME stays (name only; theming).
_gtk97 = ('"GIO_MODULE_DIR"', '"GIO_EXTRA_MODULES"', '"GTK_PATH"',
          '"GTK_EXE_PREFIX"', '"GTK_DATA_PREFIX"',
          '"GTK_IM_MODULE_FILE"', '"GDK_PIXBUF_MODULE_FILE"',
          '"GDK_PIXBUF_MODULEDIR"', '"GSETTINGS_SCHEMA_DIR"')
check("D156 trusted env scrubs gtk/gio module env",
      all(all(k in read(f) for k in _gtk97) for f in (
          "shell/src/trustedtool.h",
          "apps/glass-settings/src/settingsbackend.cpp",
          "apps/glass-settings/src/personalinputbackend.cpp",
          "apps/glass-store/src/trustedexe.h"))
      and "trusted tool env scrubs gtk/gio module env" in read(
          "shell/tests/consumer-test.cpp")
      and "per-app trusted env scrubs gtk/gio module env" in read(
          "apps/glass-store/tests/trustedexe_test.cpp"))

# --- D130 bt-pause watcher failures (backend batch98): a
# pactl failure must not read as "last Bluetooth sink gone"
# and pause every player; busctl failures keep prev so the
# pause retries instead of being silently dropped.
_sb130 = read("apps/glass-settings/src/settingsbackend.cpp")
_tt130 = read("apps/glass-settings/tests/trusted-tools-test.cpp")
check("D130 bt-pause failures keep prev, no false pause",
      'sinks=$(\\"$pactl\\" list short sinks)' in _sb130
      and "pactl list failed" in _sb130
      and 'names=$(\\"$busctl\\" --user list)' in _sb130
      and "busctl list failed" in _sb130
      and "Pause failed" in _sb130
      and "batch98 bt-pause failures keep prev" in _tt130)

# --- D109 xdg dirs steering (security batch98): planted
# user-writable XDG_DATA_DIRS/XDG_CONFIG_DIRS entries steered
# .desktop/mimeapps/autostart lookup in trusted xdg-open/gio
# launches. All four trusted-env sites sanitize to system
# entries only (/usr, /etc/xdg, flatpak exports).
for _rel109 in ("shell/src/trustedtool.h",
                "apps/glass-settings/src/settingsbackend.cpp",
                "apps/glass-settings/src/personalinputbackend.cpp",
                "apps/glass-store/src/trustedexe.h"):
    _t109 = read(_rel109)
    check(f"D109 xdg dirs sanitized {_rel109}",
          "sanitizeXdgDirs" in _t109
          and '"XDG_DATA_DIRS"' in _t109
          and '"XDG_CONFIG_DIRS"' in _t109
          and "/var/lib/flatpak/exports/share" in _t109)

# D131 (backend batch99): app-limit watcher must surface
# state-persistence failures (mkdir/date/corrupt/write) and
# swap state by rename, never truncate in place or mask a
# failed write behind unit success. Renumber over pile.
_sb131 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D131 app-limit state persistence failures surface",
      '\\"$mkdir\\" -p \\"$state_dir\\" || rc=1' in _sb131
      and "write_state() {" in _sb131
      and '\\"$mv\\" \\"$tmp\\" \\"$file\\"' in _sb131
      and _sb131.count("write_state || rc=1") >= 2
      and "exit $rc" in _sb131
      and '> \\"$file\\"' not in _sb131)

# --- D131 security batch99: trusted env scrubs BROWSER ---
# Shell/Settings(x2)/Store trusted-env copies scrubbed Qt/loader
# hooks but passed BROWSER -- xdg-open execs $BROWSER as a
# command for URLs, so a planted value steered trusted URL
# opens to an arbitrary command. Default-browser choice is
# unaffected (mimeapps.list fallback); HOME/session env stay.
check("D157 trusted env scrubs browser command env",
      all('"BROWSER"' in read(f) for f in (
          "shell/src/trustedtool.h",
          "apps/glass-settings/src/settingsbackend.cpp",
          "apps/glass-settings/src/personalinputbackend.cpp",
          "apps/glass-store/src/trustedexe.h"))
      and "trusted tool env scrubs browser command env" in read(
          "shell/tests/consumer-test.cpp")
      and "per-app trusted env scrubs browser command env" in read(
          "apps/glass-store/tests/trustedexe_test.cpp"))

# --- D132 backend batch100: signed-auto-allow watcher failures
# surface. ss failure emptied the desired set and stripped every
# tracked firewall port; add/remove partial failures orphaned
# ports untracked (permanent-open, never cleaned); cleanup
# truncated state even when removes failed -- all unit success,
# settle only checks the timer. Capture-first ss, record state
# before runtime add, keep failed removes tracked, rc exit.
_sa100 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D132 signed-auto-allow watcher failures surface, ports kept",
      'touch "$state" || exit 1' in _sa100
      and 'listeners=$(ss -tulnpH 2>/dev/null) ||' in _sa100
      and 'echo "$pp" >> "$state" || rc=1' in _sa100
      and _sa100.count('echo "$pp" >> "$kept"') >= 2
      and 'sort -u "$kept" > "$state"' not in _sa100
      and 'mv "$state.tmp.$$" "$state"' in _sa100)

# --- D132 security batch100: trusted env scrubs a11y/speech ---
# Shell/Settings(x2)/Store trusted-env copies scrubbed Qt/loader
# hooks but passed AT_SPI_BUS_ADDRESS + SPEECHD_ADDRESS/HOST/
# PORT -- orca/spd-say trusted launches carry screen/
# notification/selected text, so a planted address steered
# that text to a fake a11y registry / speech server. Unset
# uses session defaults; HOME/session env stay.
check("D158 trusted env scrubs a11y/speech bus env",
      all(all(f'"{k}"' in read(f) for k in (
              "AT_SPI_BUS_ADDRESS", "SPEECHD_ADDRESS",
              "SPEECHD_HOST", "SPEECHD_PORT"))
          for f in (
              "shell/src/trustedtool.h",
              "apps/glass-settings/src/settingsbackend.cpp",
              "apps/glass-settings/src/personalinputbackend.cpp",
              "apps/glass-store/src/trustedexe.h"))
      and "trusted tool env scrubs a11y/speech bus env" in read(
          "shell/tests/consumer-test.cpp")
      and "per-app trusted env scrubs a11y/speech bus env" in read(
          "apps/glass-store/tests/trustedexe_test.cpp"))

# --- D133 deleted-backup watcher failures surface (backend
# batch101): snapper list failure exited 0, seed at turn-on was
# ignored (row claimed hourly notices, nothing checked), and a
# notify failure still advanced the seen state so the deletion
# was lost forever. State advances only after notify, atomic
# mv, seed failure surfaces in the pane.
_pi101 = read("apps/glass-settings/src/personalinputbackend.cpp")
check("D133 backup-watch failures surface, state after notify",
      "backup-watch: snapper list failed" in _pi101
      and "could not check which snapshots" in _pi101
      and "batch101 backup-watch seed failure surfaces" in read(
          "apps/glass-settings/tests/trusted-tools-test.cpp"))

# --- D133 security batch101: trusted env scrubs locale catalogs ---
# Shell/Settings(x2)/Store trusted-env copies scrubbed Qt/loader
# hooks but passed LOCPATH/NLSPATH -- glibc setlocale/catgets in
# trusted launches then read user-writable locale definitions/
# message catalogs (planted locale redefines yes/no expressions
# and formats). LANG/LC_ALL/LANGUAGE/TZ stay (legit settings).
# EDITOR/VISUAL/PAGER/MANPAGER/LESSOPEN/LESSCLOSE judged not
# scrubbed: no man/less/sudoedit/systemctl-edit consumer, piped
# output never pages, shell terminal/code launches legitimately
# carry user editor/pager preference.
check("D159 trusted env scrubs locale catalog env",
      all(all(f'"{k}"' in read(f) for k in (
              "LOCPATH", "NLSPATH"))
          for f in (
              "shell/src/trustedtool.h",
              "apps/glass-settings/src/settingsbackend.cpp",
              "apps/glass-settings/src/personalinputbackend.cpp",
              "apps/glass-store/src/trustedexe.h"))
      and "trusted tool env scrubs locale catalog env" in read(
          "shell/tests/consumer-test.cpp")
      and "per-app trusted env scrubs locale catalog env" in read(
          "apps/glass-store/tests/trustedexe_test.cpp"))

# --- D134 warranty reminder failures surface (backend
# batch102): the reminded year was written before notify-send
# (a failed notice was lost for that anniversary year), the
# monthly timer never checked at turn-on (an anniversary
# inside 30 days could pass before the first run), and an
# unreadable proof date / Feb 29 anniversary exited 0. Year
# records only after notify, first check at turn-on surfaces.
_pi102 = read("apps/glass-settings/src/personalinputbackend.cpp")
check("D134 warranty reminder surfaces, year after notify",
      "warranty-remind: notice failed" in _pi102
      and "could not check the proof-of-purchase"
          in _pi102
      and "batch102 warranty first-check failure surfaces" in read(
          "apps/glass-settings/tests/trusted-tools-test.cpp"))

# --- D134 security batch102: trusted env scrubs iconv steering ---
# Shell/Settings(x2)/Store trusted-env copies scrubbed Qt/loader
# hooks but passed GCONV_PATH/CHARSETALIASDIR -- glibc iconv in
# trusted launches then loads user-writable gconv module .so
# files / resolves charset names through a planted alias file
# (same class as LD_*/GLIBC_TUNABLES). XCURSOR_PATH/
# XKB_CONFIG_ROOT/LANG/LC_ALL/TZ stay (legit user settings:
# cursor theme, keyboard layout data, locale, timezone).
check("D160 trusted env scrubs iconv steering env",
      all(all(f'"{k}"' in read(f) for k in (
              "GCONV_PATH", "CHARSETALIASDIR"))
          for f in (
              "shell/src/trustedtool.h",
              "apps/glass-settings/src/settingsbackend.cpp",
              "apps/glass-settings/src/personalinputbackend.cpp",
              "apps/glass-store/src/trustedexe.h"))
      and "trusted tool env scrubs iconv steering env" in read(
          "shell/tests/consumer-test.cpp")
      and "per-app trusted env scrubs iconv steering env" in read(
          "apps/glass-store/tests/trustedexe_test.cpp"))

# --- D135 diagnostics report write failures surface (backend
# batch103): the generated script ended `{ ... } > "$out";
# echo "$out"`, so a failed report write exited 0 -- the
# first-report check at turn-on claimed weekly reports while
# none existed and the weekly unit succeeded forever.
_pi103 = read("apps/glass-settings/src/personalinputbackend.cpp")
check("D135 diagnostics report write failure surfaces",
      "diagnostics: report " in _pi103
      and "not written" in _pi103
      and "batch103 diagnostics first-report" in read(
              "apps/glass-settings/tests/trusted-tools-test.cpp"))

# --- D136 family-location write failure surfaces (backend
# batch104): printf into $out.tmp was unchecked, chmod&&mv ran
# regardless (a planted tmp directory was renamed onto
# location.json, exit 0), and the first fix at turn-on ignored
# the script exit, so the pane/timer claimed sharing on with
# no location written. Script now exits 1 with a journal line
# and no partial file; turn-on surfaces it, timer stays on.
_pi136 = read("apps/glass-settings/src/personalinputbackend.cpp")
_pw136 = read("apps/glass-settings/tests/pending-wired-test.cpp")
check("D136 family-location write failure surfaces",
      _pi136.count("family-location: location not written") >= 2
      and "first shared " in _pi136
      and "batch104 family location blocked write surfaces"
          in _pw136)

# --- D135 interpreter steering env scrubbed at all four
# trusted-env sites (security batch104, finishing batch103):
# Store scrubbed PYTHONPATH/PYTHONSTARTUP/PERL5LIB/PERL5OPT/
# RUBYLIB/RUBYOPT/NODE_OPTIONS but shell + Settings x2 passed
# them into orca/firewall-cmd/ufw/powerprofilesctl/xdg-open
# handlers; PYTHONHOME missing everywhere.
for _rel104 in ("shell/src/trustedtool.h",
                "apps/glass-settings/src/settingsbackend.cpp",
                "apps/glass-settings/src/personalinputbackend.cpp",
                "apps/glass-store/src/trustedexe.h"):
    _t104 = read(_rel104)
    check(f"D135 {_rel104} scrubs interpreter env",
          all(f'"{k}"' in _t104 for k in (
              "PYTHONPATH", "PYTHONHOME", "PYTHONSTARTUP",
              "PERL5LIB", "PERL5OPT", "RUBYLIB", "RUBYOPT",
              "NODE_OPTIONS")))

# --- D137 family-location JSON injection (backend batch105):
# lat/lon were interpolated unquoted into location.json and
# acc inside quotes unescaped, from the rest of GeoClue's
# lines verbatim -- a non-numeric fix (locale comma, nan,
# crafted) wrote invalid/spoofed JSON other accounts read.
# Extraction is now anchored numeric-only; anything else
# extracts empty and writes the honest no-fix error file.
_pi137 = read("apps/glass-settings/src/personalinputbackend.cpp")
_pw137 = read("apps/glass-settings/tests/pending-wired-test.cpp")
check("D137 family-location numeric-only JSON extraction",
      "s/^Latitude: *(-?[0-9]+" in _pi137
      and "s/^Longitude: *(-?[0-9]+" in _pi137
      and "s/^Accuracy: *([0-9]+" in _pi137
      and "batch105 family location bad fix writes no-fix"
          in _pw137)

# --- D137 JVM/breakpoint hook env scrubbed at all four
# trusted-env sites (security batch105): JAVA_TOOL_OPTIONS/
# _JAVA_OPTIONS/JDK_JAVA_OPTIONS (-javaagent into Java xdg-open
# handlers / Store apps) + PYTHONBREAKPOINT (imported hook in
# Python trusted tools). OPENSSL_CONF/MODULES batch79 pile.
for _rel105 in ("shell/src/trustedtool.h",
                "apps/glass-settings/src/settingsbackend.cpp",
                "apps/glass-settings/src/personalinputbackend.cpp",
                "apps/glass-store/src/trustedexe.h"):
    _t105 = read(_rel105)
    check(f"D137 {_rel105} scrubs JVM/breakpoint env",
          all(f'"{k}"' in _t105 for k in (
              "JAVA_TOOL_OPTIONS", "_JAVA_OPTIONS",
              "JDK_JAVA_OPTIONS", "PYTHONBREAKPOINT")))

# --- D161 backend batch107: backup-watch seed failure reads
# as the first deleted-backup check (state kept, hourly retry
# named); purchase flatpak-fail check establishes its off /
# no-file precondition so a real system flatpak earlier in
# the suite cannot turn it into a re-on.
_pi161 = read("apps/glass-settings/src/personalinputbackend.cpp")
_pw161 = read("apps/glass-settings/tests/pending-wired-test.cpp")
check("D161 backup-watch first-check honest + purchase precondition",
      "the first deleted-backup check failed" in _pi161
      and "until the hourly check succeeds" in _pi161
      and "purchase flatpak-fail precondition: off, no file"
          in _pw161)

# --- D162 trustedexe stale-snapshot + M1 guard order (security
# batch108): pile blocks qputenv then checked the const toolEnv
# snapshot from before those plants, so scrub checks were vacuous
# and kept-key checks (LANG/GTK_THEME/XDG dirs/XCURSOR_PATH, all
# intended kept/sanitized) failed; batch90 also still expected
# DBUS_SESSION_BUS_ADDRESS kept/not-hook, superseded by batch91
# canonical pin + hook. Each pile block must refresh toolEnv.
_te108 = read("apps/glass-store/tests/trustedexe_test.cpp")
check("D162 trustedexe refreshes toolEnv, M1 sorted",
      _te108.count("toolEnv = sanitizedToolEnv();") >= 10
      and "sorted(unlocks) ==" in read(
          "scripts/security-guards-test.py")
      and "session-bus address is legit, kept" not in _te108)

# --- D163 backend batch108: pending-wired last two FAILs
# judged test-side. Cards: refresh() is async (worker
# snapshot + queued apply), the check asserted before the
# snapshot landed. Purchase: removing the flatpak stub only
# proves absence with no system flatpak in the trusted dirs;
# a real one must share honestly. Both branches asserted
# exactly; no product code change.
_pw162 = read("apps/glass-settings/tests/pending-wired-test.cpp")
check("D163 cards refresh pumped + purchase flatpak branch",
      "pump the event loop until the snapshot lands" in _pw162
      and "system flatpak shares" in _pw162
      and "no flatpak fails honestly" in _pw162)

# --- D164 backend batch109: script-unit ExecStart quoting.
# visionScriptPath/warrantyScriptPath derive from
# XDG_DATA_HOME/home, which may contain spaces; the warranty,
# diagnostics and family-location units interpolated the path
# unquoted, so systemd split it and the timer service could
# never run while the first direct run succeeded and the pane
# claimed on. All three must go through systemdQuotedPath
# (quotes + %%/$$ escapes); spaced-XDG checks in the harness.
_pi163 = read("apps/glass-settings/src/personalinputbackend.cpp")
_pw163 = read("apps/glass-settings/tests/pending-wired-test.cpp")
check("D164 script-unit ExecStart quoted+escaped",
      _pi163.count("systemdQuotedPath(scriptPath)") == 3
      and "spaced XDG: ExecStart quoted+escaped" in _pw163)

# --- D165 auto-update wait-retry (backend batch110):
# download+install timers share OnBootSec=20min and
# reschedule OnUnitInactiveSec=24h, so flock/manual-pacman
# contention exiting 0 skipped that mode for a whole day
# (install could lose to download and never install).
# Contention now waits/retries bounded (MAX_WAIT 7200),
# status waiting->skipped only after the bound, and every
# TimeoutStartSec site (packaged x2 + Settings-generated)
# covers wait+snapshot+pacman so a waited run is never
# systemd-killed mid-transaction.
_au110 = read("shell/data/systemd/glass-auto-update")
check("D165 auto-update contention waits, never 24h-skips",
      "GLASS_AUTO_UPDATE_MAX_WAIT:-7200" in _au110
      and 'write_status waiting "$reason"' in _au110
      and "another automatic update running" in _au110
      and "another automatic update is already running; skipping"
          not in _au110
      and "TimeoutStartSec=11400" in read(
          "shell/data/systemd/glass-update-install.service")
      and "TimeoutStartSec=11400" in read(
          "shell/data/systemd/glass-update-download.service")
      and "TimeoutStartSec=11400" in read(
          "apps/glass-settings/src/settingsbackend.cpp")
      and "own-lock loser waits then runs" in read(
          "shell/tests/auto-update-test.py")
      and "manual yield waits then runs" in read(
          "shell/tests/auto-update-test.py"))

# --- D166 clock session-bus pin (security batch111): clock/
# alarmd scrubbedClockEnvironment kept inherited XDG_RUNTIME_DIR/
# DBUS_SESSION_BUS_ADDRESS verbatim and never scrubbed
# DBUS_SYSTEM_BUS_ADDRESS (shell/store batch90/91 twin gap) --
# planted values steered paplay/pw-play + systemctl --user
# helpers at a fake session, system-bus calls at a fake bus.
# Pin canonical /run/user/<uid> + /bus, fail-closed removal
# when absent, system bus scrubbed. Renumber by landing
# Landed D166 by landing order, never force.
_clock111 = read("apps/glass-clock/src/alarmstore.h")
_ctest111 = read("apps/glass-clock/tests/trusted-player-test.cpp")
check("D166 clock pins session runtime/bus, scrubs system bus",
      "pinClockSessionBusEnv" in _clock111
      and "pinClockSessionBusEnv(env)" in _clock111
      and '"/run/user/%1"' in _clock111
      and '"DBUS_SYSTEM_BUS_ADDRESS"' in _clock111
      and "batch111 session runtime/bus pinned canonical"
          in _ctest111
      and "batch111 planted system bus scrubbed" in _ctest111
      and "/run/user/1000" not in _ctest111)

# --- D167 trusted-tools runner heredocs terminated (backend
# batch111): the batch93/101/102 stub heredocs lost their EOF
# terminators in the pile landing, so the runner swallowed
# chmod + the test invocation into the last stub file and
# exited 0 having run zero checks -- a fake green. Every
# heredoc opener needs its terminator and the invocation
# must stay reachable after the last stub.
_tt166 = read("apps/glass-settings/tests/"
              "run-trusted-tools-test.sh")
_open166 = _tt166.count("<<EOF") + _tt166.count("<<'EOF'")
_close166 = sum(1 for _l166 in _tt166.splitlines()
                if _l166 == "EOF")
check("D167 trusted-tools runner heredocs terminated, "
      "invocation reachable",
      _open166 == _close166 and _open166 > 0
      and 'QT_QPA_PLATFORM=offscreen "$work/trusted-tools-test"'
          in _tt166.splitlines()[-1])

# --- D168 Photos/Translate speech-server env scrubbed
# (security batch112): batch100 scrubbed SPEECHD_ADDRESS/HOST/
# PORT at shell/Settings/Store sites, but Photos (audio
# descriptions) + Translate (Listen) launch spd-say through
# their own scrubbedEnvironment() copies, which passed the
# planted values through -- spoken text steered to a fake
# speech server. Unset = session speech-dispatcher defaults.
# Landed D168 by landing order.
def _scrub112(rel):
    _t = read(rel)
    _i = _t.index("scrubbedEnvironment()")
    return _t[_i:_t.index("return env;", _i)]


check("D168 photos/translate scrub speech-server env",
      all(all(f'"{k}"' in _scrub112(f) for k in (
              "SPEECHD_ADDRESS", "SPEECHD_HOST", "SPEECHD_PORT"))
          for f in ("apps/glass-photos/src/backend.cpp",
                    "apps/glass-translate/src/backend.cpp"))
      and "evil112" in read(
          "apps/glass-translate/tests/translate-test.cpp")
      and "batch112 planted SPEECHD never reaches spd-say"
          in read("apps/glass-translate/tests/translate-test.cpp"))

# --- D169 restart-needed marker (packaging Dec 22): in-session
# Syu replaced files on disk while the running shell kept old
# QML in memory ("nothing changed"). post_upgrade writes
# /run/glassos/restart-needed; the shell banners once when the
# marker is newer than its own start. Never force-kill/restart
# the session from a scriptlet.
_shell_install169 = read("packaging/glass-shell/glass-shell.install")
_notif169 = read("shell/src/notificationserver.cpp")
check("D169 restart-needed marker, shell banners, no force-kill",
      "_mark_restart_needed" in _shell_install169
      and "run/glassos" in _shell_install169
      and "restart-needed" in _shell_install169
      and '_mark_restart_needed "$1"' in _shell_install169
      and "killall" not in _shell_install169
      and "pkill" not in _shell_install169
      and "checkRestartMarker" in _notif169
      and "m_shellStartMs" in _notif169
      and "Log out or restart to apply" in _notif169
      and "GLASS_SHELL_RESTART_MARKER" in _notif169)

# --- D170 retention gaps are complete-only by design
# (packaging Dec 22): generations 641-643 404 because those
# runs never published complete (641 shell compile fail); no
# DB/manifest ever pointed at them. Retain/prune must keep
# only COMPLETE generations and say so, never retain partials
# to fake contiguity.
check("D170 retention complete-only, gaps documented",
      "need not be CONTIGUOUS" in pkgs_yml
      and "never published complete" in pkgs_yml
      and "set(pkgs) >= required(v)" in pkgs_yml
      and "ns >= required(v)" in pkgs_yml)

# --- D171 auto-update self-heal (Lane A Dec 22): install timer
# in preset + force-enabled by scriptlet (masked respected),
# mirrorlist with 0 active Server lines repaired at boot /
# pre-pacman / scriptlet, failure surfaced in Settings+Store
# with Retry. Updates must never silently stop.
_au171 = read("shell/data/systemd/glass-auto-update")
_inst171 = read("packaging/glass-shell/glass-shell.install")
check("D171 auto-update self-heal preset+mirror+UI retry",
      "enable glass-update-install.timer"
      in read("shell/data/systemd/90-vision.preset")
      and "heal_mirrorlist" in _au171
      and "geo.mirror.pkgbuild.com" in _au171
      and "mirrorlist has no active Server lines" in _au171
      and "_repair_mirrorlist" in _inst171
      and "masked" in _inst171
      and "systemctl enable glass-update-install.timer" in _inst171
      and "autoUpdateFailed" in read(
          "apps/glass-settings/qml/Team1PersonalPane.qml")
      and "retryAutoUpdate" in read(
          "apps/glass-settings/src/settingsbackend.cpp")
      and "autoUpdateFailed" in read("apps/glass-store/qml/Main.qml")
      and "retryAutoUpdate" in read("apps/glass-store/src/backend.cpp")
      and "/var/lib/glassos/auto-update-status" in read(
          "apps/glass-store/src/backend.cpp"))


# --- D172 backend batch112: settings script-unit ExecStart
# escaping. Nine settingsbackend units (ask-join,
# vpn-disconnect, ask-hotspots, vpn-metered, bt-audio,
# video-battery, app-limit, comm-limits, bt-pause)
# interpolated scriptPath (XDG_DATA_HOME/home) inside
# ExecStart quotes raw: systemd expands %specifiers and
# $variables inside quotes and a quote/backslash breaks the
# string, so the service could never run while the pane
# claimed on. All nine must go through systemdQuotedPath
# (quotes + \\/\"/%%/$$ escapes, batch109 helper);
# landing order over pile D161-D166 claims, never force.
_sb167 = read("apps/glass-settings/src/settingsbackend.cpp")
_tt167 = read("apps/glass-settings/tests/trusted-tools-test.cpp")
check("D172 settings script-unit ExecStart quoted+escaped",
      _sb167.count("systemdQuotedPath(scriptPath)") == 9
      and _tt167.count("batch112 ") == 9
      and "ExecStart quoted+escaped" in _tt167)

# --- D173 podcasts feed download bounded (security batch113):
# fetch() readAll()ed a server-controlled body with no size cap
# and no transfer timeout, so a hostile/broken feed could grow
# Podcasts unbounded in memory / leave it busy forever.
_pod113 = read("apps/glass-podcasts/src/backend.cpp")
check("D173 podcasts feed size cap + transfer timeout",
      "kMaxFeedBytes = 16 * 1024 * 1024" in _pod113
      and "setTransferTimeout(30000)" in _pod113
      and "downloadProgress" in _pod113
      and "body.size() > kMaxFeedBytes" in _pod113
      and "batch113 oversized feed honest too-large error" in read(
              "apps/glass-podcasts/tests/feedlimit-test.cpp"))

# --- D174 CalDAV response body cap (security batch114): the
# user-configured server syncs unattended; unbounded readAll
# let a hostile/broken server OOM Calendar inside the 30 s
# transfer timeout. Cap 64 MiB, abort past it, honest error,
# body discarded, never retried/redirected.
_caldav114 = read("apps/glass-calendar/src/caldav.cpp")
check("D174 caldav body capped, oversized discarded",
      "kMaxBodyBytes = 64LL * 1024 * 1024" in _caldav114
      and "glassBodyTooLarge" in _caldav114
      and "downloadProgress" in _caldav114
      and "too large to" in _caldav114
      and "bodylimit-test" in read(
          "apps/glass-calendar/tests/run-bodylimit-test.sh"))

# --- D175 Books reader symlink containment (security batch115):
# readBook's lexical cleanPath prefix check let a symlink inside
# ~/Books (book file or subfolder) pointing outside disclose
# files the check appears to exclude. Canonical target must sit
# under the canonical Books folder; the judged path is opened.
_books115 = read("apps/glass-books/src/backend.cpp")
check("D175 books readBook canonical containment, no symlink escape",
      "canonicalFilePath" in _books115
      and "canonFolder" in _books115
      and "clean = canon" in _books115
      and "batch115 symlinked book escaping" in read(
          "apps/glass-books/tests/readbook-test.cpp")
      and "batch115 symlinked folder escaping" in read(
          "apps/glass-books/tests/readbook-test.cpp"))

# --- D176 bt-pause template coherent (backend113): the
# generated watcher interleaved the pre-batch98 count/for
# fragment with the batch98 sinks/names fragment (sh -n
# syntax error, watcher never ran) and ran bare grep/awk/
# sleep. Single loop: sinks checked before count, prev kept
# on pactl/busctl/Pause failure, trusted helpers only.
_bt = settings[settings.index("setBtPauseOnDisconnect"):]
check("D176 bt-pause single coherent loop, trusted helpers",
      _bt.index('sinks=$(\\"$pactl\\"')
      < _bt.index('count=$(printf')
      < _bt.index('names=$(\\"$busctl\\"')
      and '| \\"$grep\\" -ci bluez' in _bt
      and '| \\"$awk\\"' in _bt
      and '\\"$sleep\\" 2' in _bt
      and '"    sleep 2; continue' not in _bt
      and '| grep -ci bluez' not in _bt
      and 'list short sinks 2>/dev/null' not in _bt)

# --- D177 banner close badge morphs, no hover pop
# (frontend113 Dec 22): hover-only x badge fades/scales with
# pop tokens, visible gated on opacity, click gated until
# mostly shown; settled badge unchanged.
_notif113 = read("shell/qml/NotificationCard.qml")
check("D177 banner close badge fade/scale, click gated",
      "property real closeEnter" in _notif113
      and "visible: opacity > 0.01" in _notif113
      and "Theme.popInMs" in _notif113
      and "Theme.popOutMs" in _notif113
      and "enabled: badge.opacity > 0.5" in _notif113
      # batch652: header/Options legitimately use
      # visible: root.bannerMode; badge itself stays
      # opacity-gated via shown/closeEnter.
      and "readonly property bool shown: root.bannerMode"
          in _notif113)

# --- D178 Writer short-write save (backend114 Dec 22):
# writeFile ignored f.write()'s result, so a full-disk save
# renamed the truncated QSaveFile temp over the document and
# reported ok -- original destroyed, success claimed. The
# write must be size-checked and cancelled on shortfall
# (original byte-exact, honest error); remember() likewise
# never commits a truncated recents file.
_writer114 = read("apps/glass-writer/src/backend.cpp")
check("D178 writer save short-write cancels, never fake-ok",
      "f.write(bytes) != bytes.size()" in _writer114
      and "f.cancelWriting()" in _writer114
      and "left unchanged" in _writer114
      and "f.write(bytes) == bytes.size()) f.commit()" in _writer114
      and "f.write(text.toUtf8());" not in _writer114
      and "savefailure" in read(
          "apps/glass-writer/tests/savefailure-test.cpp"))

# --- D179 spreadsheet load bounded (security batch116): grid is
# 12x20 but loadFile readAll()ed the whole file and built a full
# CSV grid before truncating -- huge sheet OOMs, /dev/zero symlink
# never ends. Regular files only, 2 MB cap (Writer/Code parity),
_sheet116 = read("apps/glass-spreadsheet/src/backend.cpp")
_load116 = _sheet116[_sheet116.index("SpreadsheetBackend::loadFile"):]
check("D179 spreadsheet loadFile regular-file 2MB bounded read",
      "kMaxSheetBytes = 2 * 1024 * 1024" in _load116
      and "fi.isFile()" in _load116
      and "f.read(kMaxSheetBytes + 1)" in _load116
      and "f.readAll()" not in _load116
      and "batch116 oversized sheet refused" in read(
          "apps/glass-spreadsheet/tests/loadlimit-test.cpp")
      and "batch116 non-regular sheet" in read(
          "apps/glass-spreadsheet/tests/loadlimit-test.cpp"))

# --- D180 Dock running dot morphs, no start/quit pop
# (frontend114 Dec 22): running indicator fades/scales with
# pop tokens, visible gated on opacity, settled dot keeps
# dockIndicatorOpacity; renumber by landing order vs D180/113.
_dock114 = read("shell/qml/Dock.qml")
check("D180 dock running dot fade/scale, no pop",
      "property real runEnter" in _dock114
      and "Theme.dockIndicatorOpacity * runEnter" in _dock114
      and "visible: win.indicators && cell.runningNow" not in _dock114)

# --- D181 presentation deck load bounded (security batch117):
# loadDeck readAll()ed any path, no regular-file/size check -- huge
# deck OOMs, /dev/zero symlink never ends. Regular files only, 2 MB
# by landing order over READY claims.
_deck117 = read("apps/glass-presentation/src/backend.cpp")
_load117 = _deck117[_deck117.index("PresentationBackend::loadDeck"):]
check("D181 presentation loadDeck regular-file 2MB bounded read",
      "kMaxDeckBytes = 2 * 1024 * 1024" in _load117
      and "fi.isFile()" in _load117
      and "f.read(kMaxDeckBytes + 1)" in _load117
      and "f.readAll()" not in _load117
      and "batch117 oversized deck refused" in read(
          "apps/glass-presentation/tests/decklimit-test.cpp")
      and "batch117 non-regular deck" in read(
          "apps/glass-presentation/tests/decklimit-test.cpp"))

# --- D182 text load bounded (security batch118): loadFile and
# diffAgainstDisk readAll()ed any path -- a symlink to /dev/zero
# hung the editor forever, a huge shared/downloaded text file
# OOMed it. Regular files only, 16 MB cap, bounded read(cap+1).
_text118 = read("apps/glass-text/src/backend.cpp")
check("D182 text loadFile/diff regular-file 16MB bounded read",
      "kMaxTextFileBytes = 16 * 1024 * 1024" in _text118
      and "readTextFileBounded(full, bytes, readError)" in _text118
      and "readTextFileBounded(expand(path.trimmed()), bytes, readError)"
          in _text118
      and "f.read(kMaxTextFileBytes + 1)" in _text118
      and "/dev/zero" in read(
          "apps/glass-text/tests/loadlimit-test.cpp"))

# --- D183 weather response body caps (security batch119): all
# replies readAll()ed with timeout but no size cap; tiles
# buffered fully before the 2 MB stored check. guardReply
# bounds read buffer cap+1 + aborts past cap (16 MiB JSON,
# 2 MiB tiles); renumber by landing order vs D181-D183 claims.
_weather119 = read("apps/glass-weather/src/backend.cpp")
_body119 = read("apps/glass-weather/src/bodylimit.h")
check("D183 weather replies body-capped, oversized aborted",
      "kMaxBodyBytes = 16 * 1024 * 1024" in _body119
      and "kMaxTileBytes = 2 * 1024 * 1024" in _body119
      and "setReadBufferSize(cap + 1)" in _body119
      and "bytesAvailable() > cap" in _body119
      and _weather119.count("weatherbody::guardReply(") == 8
      and "guardReply(reply, weatherbody::kMaxTileBytes)" in _weather119
      and "batch119 oversized weather reply aborted" in read(
          "apps/glass-weather/tests/bodylimit-test.cpp"))

# --- D184 calendar ics import bounded (security batch120):
# importIcs readAll()ed any path -- huge shared .ics OOMs,
# /dev/zero symlink never ends. Regular files only, 16 MB cap,
# D181-D184 claims, never force.
_cal120 = read("apps/glass-calendar/src/backend.cpp")
_imp120 = _cal120[_cal120.index("CalendarBackend::importIcs"):_cal120.index("CalendarBackend::loadSyncState")]
check("D184 calendar importIcs regular-file 16MB bounded read",
      "kMaxIcsBytes = 16LL * 1024 * 1024" in _imp120
      and "fi.isFile()" in _imp120
      and "f.read(kMaxIcsBytes + 1)" in _imp120
      and "f.readAll()" not in _imp120
      and "batch120 oversized ics refused" in read(
          "apps/glass-calendar/tests/importlimit-test.cpp")
      and "batch120 non-regular ics refused" in read(
          "apps/glass-calendar/tests/importlimit-test.cpp"))

# --- D185 notes stored-attachment copy bounded (security
# batch121): addAttachment capped 25 MB but duplicateNote /
# encrypt / decrypt readAll()ed stored paths unbounded -- huge
# file OOMs, /dev/zero symlink never ends. Regular files only,
# 25 MB + .enc slack cap, bounded read; renumber by landing
# order vs READY D181-D185.
_notes121 = read("apps/glass-notes/src/backend.cpp")
check("D185 notes attachment copy/encrypt/decrypt bounded",
      "kMaxStoredAttachmentBytes" in _notes121
      and "info.isFile()" in _notes121
      and "in.read(kMaxStoredAttachmentBytes + 1)" in _notes121
      and "writeFileNoFollow(dst, in.readAll())" not in _notes121
      and "encrypt(key, in.readAll()" not in _notes121
      and "batch121 oversized stored attachment" in read(
          "apps/glass-notes/tests/attachlimit-test.cpp")
      and "batch121 non-regular stored attachment" in read(
          "apps/glass-notes/tests/attachlimit-test.cpp"))

# --- D186 Messages short-write save (backend117 Dec 22):
# save() size-checks the QSaveFile write and cancels on a
# shortfall, so a full disk cannot rename a truncated temp
# over conversations.json, clear the error, and defeat the
# callers' rollback; D181/D182/D183 reserved by the READY
# BE115/SEC117/BE116 pile, renumber by landing order.
_msg117 = read("apps/glass-messages/src/backend.cpp")
check("D186 messages save short-write cancels, never fake-ok",
      "if (f.write(bytes) != bytes.size())" in _msg117
      and "f.cancelWriting();" in _msg117
      and "the write came up short" in _msg117
      and "short-write send reports failure" in read(
          "apps/glass-messages/tests/savefailure-test.cpp"))


# --- D187 Reminders short-write save (backend118 Dec 22):
# saveList size-checks the QSaveFile write and cancels on a
# shortfall, so a full disk cannot rename a truncated temp
# over reminders.json, clear persist()'s error, and hand
# addItem a fake id; daemon saveState likewise keeps the
# previous fired/snooze state. D181-D184 reserved by the
# READY BE115/FE115/FE116/SEC118, SEC117, BE116,
# BE117/SEC119 pile, renumber by landing order.
_rem118 = read("apps/glass-reminders/src/backend.cpp")
_remd118 = read("apps/glass-reminders/daemon/main.cpp")
check("D187 reminders save short-write cancels, never fake-ok",
      "if (f.write(bytes) != bytes.size())" in _rem118
      and "f.cancelWriting();" in _rem118
      and "f.write(QJsonDocument(QJsonArray::fromVariantList(list)).toJson());"
          not in _rem118
      and "if (f.write(bytes) == bytes.size())" in _remd118
      and "f.cancelWriting();" in _remd118
      and "short-write add reports failure" in read(
          "apps/glass-reminders/tests/savefailure-test.cpp"))


# --- D188 Passwords vault short-write save (backend119 Dec 22):
# saveList + setPassphrase used QFile Truncate in place and
# ignored f.write()'s result, so a full-disk save destroyed
# vault.json / the passphrase hash and still reported success
# (persist() cleared the error; the truncated vault loaded as
# empty, and no passphrase unlocked again). Both writes are
# QSaveFile size-checked and cancelled on shortfall, previous
# files byte-exact, honest error. D181-D185 reserved by the
# READY pile (BE115/FE115/FE116/SEC118, SEC117, BE116,
# BE117/SEC119, BE118/FE117/SEC120), renumber by landing order.
_pw119 = read("apps/glass-passwords/src/backend.cpp")
check("D188 passwords vault short-write cancels, never fake-ok",
      _pw119.count("f.write(bytes) != bytes.size() || !f.flush()") == 2
      and _pw119.count("f.cancelWriting()") == 2
      and "QIODevice::Truncate" not in _pw119
      and "Could not write vault.json" in _pw119
      and "savefailure" in read(
          "apps/glass-passwords/tests/savefailure-test.cpp"))


# --- D189 calendar saveList + daemon saveState short-write
# (backend batch120): both ignored f.write() and committed the
# truncated QSaveFile temp over events.json / alertd-state.json,
# persist() cleared the error and addEvent returned a fake id;
# next load moved the store aside as .corrupt-*. Size- and
# flush-checked now, cancelWriting() on shortfall, previous
# files byte-exact. Renumber by landing order vs READY D181-D186.
_cal120 = read("apps/glass-calendar/src/backend.cpp")
_cal120d = read("apps/glass-calendar/daemon/main.cpp")
check("D189 calendar saveList/daemon short-write cancels, never fake-ok",
      _cal120.count("f.write(bytes) != bytes.size() || !f.flush()") >= 1
      and "f.cancelWriting()" in _cal120
      and "f.write(QJsonDocument(QJsonArray::fromVariantList(list)).toJson());"
          not in _cal120
      and "f.write(bytes) != bytes.size() || !f.flush()" in _cal120d
      and "f.cancelWriting()" in _cal120d
      and "batch120" in read(
          "apps/glass-calendar/tests/savefailure-test.cpp"))

# --- D190 GlassSlider focus ring returns after mouse use
# (frontend117 Dec 22, testing118 finding): slider carries the
# same noteFocusArrival/noteKeyboard pair as Toggle/Segmented,
# ring still gated on Theme.keyboardNavigation (mouse = no ring).
# Renumber by landing order vs READY D181-D184 pile, never force.
_slider117 = read("apps/glass-ui/qml/GlassSlider.qml")
check("D190 slider focus ring returns for keyboard after mouse",
      "onActiveFocusChanged: if (slider.activeFocus) Theme.noteFocusArrival()" in _slider117
      and "Theme.noteKeyboard()" in _slider117
      and "Theme.noteMouseFocus()" in _slider117
      and "&& Theme.keyboardNavigation" in _slider117)

# --- D191 GlassToggle disabled knob/shadow fade, no snap
# (frontend118 Dec 22): track already faded fadeMs but knob
# colour + knob shadow jumped one frame to ghost/0, unlike
# GlassSlider (frontend116). Renumber by landing order vs
# READY D181-D185 pile, never force.
_tog118 = read("apps/glass-ui/qml/GlassToggle.qml")
check("D191 toggle disabled knob/shadow fade, no snap",
      _tog118.count("Theme.reduceMotionColorMs : Theme.fadeMs") >= 3
      and "Behavior on opacity" in _tog118
      # batch1092 F7: readable disabled knob token replaces
      # disabledCapsule (~1.1:1, position invisible); fade kept.
      and "color: toggle.enabled ? \"white\" : Theme.toggleDisabledKnob"
          in _tog118)

# --- D192 GlassButton press grammar (frontend119, testing120):
# drag-off a held button un-highlights (pressed requires
# containsMouse); Space highlights on key-down, fires on key-up,
# Esc/focus-loss cancels, auto-repeat never repeat-fires.
_btn119 = read("apps/glass-ui/qml/GlassButton.qml")
check("D192 GlassButton drag-off un-highlights, Space fires on key-up",
      "area.pressed && area.containsMouse" in _btn119
      and "property bool _spaceHeld" in _btn119
      and "Keys.onReleased" in _btn119
      and "event.isAutoRepeat" in _btn119
      and "root.enabled && area.pressed" not in _btn119)
# --- D193 panel data layer async cached (panel rebuild
# Dec 22): panel slices are cache reads, probes async,
# >=60 s background + backoff, setters revert, display
# modes no longer sync kscreen-doctor on the GUI thread,
# present-watch bounds black-on-app-close.
_sys193 = read("shell/src/systemcontroller.cpp")
_hdr193 = read("shell/src/systemcontroller.h")
_main193 = read("shell/src/main.cpp")
check("D193 panel data async cached, no probe storm",
      "PANEL DATA API" in _hdr193
      and "wifiNetworks" in _hdr193
      and "refreshPanelData" in _sys193
      and "m_panelTimer.start(60000)" in _sys193
      and "m_netTimer.start(60000)" in _sys193
      and "panelSliceLanded" in _sys193
      and "revert optimistic" in _sys193
      and 'run(QStringLiteral("kscreen-doctor")' not in _sys193
      and "presentWatchStep" in _main193
      and "frameSwapped" in _main193)


# --- D320 refraction/shadows/Dock landing (Dec 24 combined
# lanes A/B/D/E, landing Dec 25): VM Canvas keeps saturation
# + effRimShift lens, glass shadow tokens transparent/empty
# in both Themes, Dock clearHover funnel resets pointerX.
# Renumber by landing order vs READY pile (D319 claimed by
# security batch601 during landing), never force.
_bd320 = read("shell/qml/GlassBackdrop.qml")
_dock320 = read("shell/qml/Dock.qml")
check("D320 refraction lens + no glass shadows + Dock clearHover",
      "effRimShift" in _bd320
      and 'ctx.filter = "saturate("' in _bd320
      and 'readonly property color shadow: "transparent"' in read("shell/qml/Theme.qml")
      and 'readonly property color shadowSoft: "transparent"' in read("apps/glass-ui/qml/Theme.qml")
      and "shadowOpacities: []" in read("shell/qml/Theme.qml")
      and "function clearHover()" in _dock320
      and "win.pointerX = -9999" in _dock320)


# --- READY pile landing (Dec 25): 82 batch patches on
# caee7dd9 (D320), guards renumbered fresh in landing
# order (batch400 retention first, then ascending;
# batch403 carries no guard; 463 block is the merged
# 463+466 check). Claimed D259-D314 labels in patch
# prose are historical only. Harness proof, not VM.
# --- D321 retention completeness is per-generation (packaging
# Dec 24): judging old generations against TODAY's shipped set
# mass-pruned every retained generation when glass-mirror was
# added (gen725: release left with only 725+726, gen<=682 files
# 404 on Pages). Retain and prune must both require only names
# whose first appearance is at/before that generation.
check("D321 retention completeness per-generation first_seen",
      pkgs_yml.count("first_seen.get(n, current) <= v") == 2
      and "set(pkgs) >= shipped" not in pkgs_yml
      and "ns >= set(SHIPPED_NAMES)" not in pkgs_yml
      and "glass-mirror" in pkgs_yml)

# --- D322 GlassSidebarToggle/GlassIconButton press+AT grammar
# (frontend batch357, testing354 F1-F8): Calendar Hide hides
# from invitations too; toggle AT name is the action (not
# checkable) and follows a toolTip override; hidden/disabled
# ancestor inert; Space/Return arm on down, fire once on up,
# auto-repeat never, Esc cancels/releases, arrows walk focus;
# drag-off un-highlights; help tag dismisses on activation;
# glyph clamped to its box. Renumber by landing order vs
# READY D194-D258 pile, never force.
_ib357 = read("apps/glass-ui/qml/GlassIconButton.qml")
_st357 = read("apps/glass-ui/qml/GlassSidebarToggle.qml")
_cal357 = read("apps/glass-calendar/qml/Main.qml")
check("D322 sidebar toggle action/AT/press grammar, inert when hidden",
      'win.sidebarMode === "hidden" ? "calendars" : "hidden"' in _cal357
      and "Accessible.checkable: false" in _st357
      and "Accessible.checked" not in _st357
      and "root.toolTip.length > 0 ? root.toolTip" in _st357
      and "function _computeLive()" in _ib357
      and "activeFocusOnTab: root._tabbable" in _ib357
      and "Accessible.focusable: root._atFocusable" in _ib357
      and "area.pressed && area.containsMouse" in _ib357
      and "event.isAutoRepeat" in _ib357
      and "Keys.onReleased" in _ib357
      and "nextItemInFocusChain" in _ib357
      and "_tipSuppressed" in _ib357
      and "Math.min(root.glyphSize" in _ib357)

# --- D323 contacts stored load normalization (backend batch358):
# contacts.json was loaded raw -- missing/empty ids rendered but
# could never be selected for edit/delete, duplicate ids
# shadowed later copies, blank/non-string names and wrong-typed
# fields reached QML, next persist wrote the junk back; the
# unbounded readAll() blocked on a FIFO and streamed huge
# stores whole. Bounded regular-file load + canonical rows now.
# Renumber by landing order vs READY pile, never force.
_contacts358 = read("apps/glass-contacts/src/backend.cpp")
check("D323 contacts stored load heals ids, drops junk, bounded",
      "normalizeStoredContacts" in _contacts358
      and "kMaxContactsBytes" in _contacts358
      and "info.isFile()" in _contacts358
      and "f.read(kMaxContactsBytes + 1)" in _contacts358
      and "fromJson(f.readAll()" not in _contacts358
      and "batch358" in read(
          "apps/glass-contacts/tests/storedcontacts-test.cpp"))

# --- D324 GlassShare scan bounded + child env scrubbed
# (security batch361): readSection readLine()d any .desktop /
# mimeapps.list path -- a planted FIFO symlink hung every
# share sheet, a huge entry streamed unbounded; shareTo
# stripped only LD_PRELOAD/LD_AUDIT, so hook env + shadow
# PATH rode into the launched target. fd-judged regular-file
# 1 MiB cap + batch74 scrub list + pinned PATH now.
# Renumber by landing order vs READY pile, never force.
_share361 = read("apps/glass-ui/src/glassshare.cpp")
check("D324 GlassShare bounded scan, scrubbed child env",
      "O_RDONLY | O_NONBLOCK | O_CLOEXEC" in _share361
      and "S_ISREG(st.st_mode)" in _share361
      and "kMaxEntryBytes = 1024 * 1024" in _share361
      and "f.readLine()" not in _share361
      and '"QT_PLUGIN_PATH"' in _share361
      and '"BASH_ENV"' in _share361
      and '"/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"' in _share361
      and "batch361" in read(
          "apps/glass-ui/tests/share-targets-test.cpp"))

# --- D325 dictionary stored user-words load normalization
# (backend batch363): dictionary.json was loaded raw -- search()
# QVariant-coerced a stored numeric word 123 into a searchable
# "123", blank/non-object rows inflated the count, wrong-typed
# definitions reached QML, duplicate/missing ids shadowed
# removeWord, user-word search had no 60 cap, next persist wrote
# the junk back; the unbounded readAll() blocked on a FIFO and
# streamed huge stores whole. Bounded regular-file load +
# canonical rows now. Renumber by landing order vs READY pile,
# never force.
_dict363 = read("apps/glass-dictionary/src/backend.cpp")
check("D325 dictionary stored load heals ids, drops junk, bounded",
      "normalizeStoredUserWords" in _dict363
      and "kMaxUserWordsBytes" in _dict363
      and "info.isFile()" in _dict363
      and "kMaxSearchRows" in _dict363
      and "storeduserwords" in read(
          "apps/glass-dictionary/tests/run-storeduserwords-test.sh"))

# --- D326 notification code never auto-copies (batch366):
# Notify senders are unauthenticated; arrival offers Copy code,
# only the user's tap copies (Keep/delete-after-use then applies).
_notif326 = read("shell/src/notificationserver.cpp")
_auto326 = _notif326.split("void NotificationServer::autofillCode", 1)[1].split("\n}", 1)[0]
check("D326 code notification offers Copy code, never auto-copies",
      "vision-copy-code" in _auto326
      and "copyCode(" not in _auto326
      and 'policy != QLatin1String("Keep")' in _notif326)

# --- D327 weather astro evening crossings after midnight
# (backend batch368): sun rise/set + golden/blue ranges pair to
# solar noon (12 h window), not the calendar day, so Helsinki
# blue evening / Anchorage golden evening ending after local
# midnight are reported instead of dropped. Renumber by landing
# order vs READY D194-D260 pile, never force.
_astro368 = read("apps/glass-weather/src/astro.cpp")
check("D327 astro sun crossings pair to solar noon, not calendar day",
      "noonMinute - 720.0" in _astro368
      and "noonMinute + 720.0" in _astro368
      and "riseSetSun" in _astro368
      and "batch368" in read(
          "apps/glass-weather/tests/astro-test.cpp"))

# --- D328 tray reserved glyphs cover current MenuBar cluster
# (security batch371): Widgets/Display/Now Playing/Accessibility/
# Stage Manager/Screen Mirroring/Backup/fast-user/clock-item
# glyphs, identical-glyph aliases (collections/stage=widgets,
# display=mirror, alarm=clock) and freedesktop target names were
# impersonable by any StatusNotifierItem. Renumber by landing
# order vs READY pile, never force.
_tray371 = read("shell/src/trayhost.cpp")
check("D328 tray reserved glyphs cover MenuBar right cluster",
      all(f'"{n}"' in _tray371 for n in (
          "widgets", "collections", "stage", "display", "mirror",
          "music", "accessibility", "backup", "user", "clock",
          "alarm", "hourglass", "view-grid", "video-display",
          "audio-x-generic", "preferences-desktop-accessibility",
          "document-save", "avatar-default"))
      and '"widgets"' in read("shell/tests/compat-dbus-test.cpp")
      and "batch371" in _tray371.lower().replace(" ", ""))

# --- D329 SystemDialog lock-first/modifier/Space/AT grammar
# (frontend372, testing369 F1-F11): lock-or-nothing confirm,
# unmodified Return only, Space arm/release, wash keeps Cancel
# focus, re-request while open refused, stable AT names + body
# description, mac pill (no hover, arrow, drag-off un-highlight),
# keyboardNavigation-gated Tab/ring, RT-solid wash/panel,
# unknown action never shows, no fake shadow/narrow overflow.
# Renumber by landing order vs READY pile, never force.
_sd372 = read("shell/qml/SystemDialog.qml")
_ss372 = read("shell/qml/ShellState.qml")
check("D329 SystemDialog F1-F11 grammar",
      "if (!ShellState.requestLock()) return" in _sd372
      and "event.modifiers === Qt.NoModifier" in _sd372
      and "property bool spaceHeld" in _sd372
      and "Keys.onReleased" in _sd372
      and "!primaryBtn.activeFocus" in _sd372
      and 'if (_systemDialogAction !== "") return false' in _ss372  # batch737
      and "Accessible.description: win.body" in _sd372
      and "accessibleName: win.primaryLabel" in _sd372
      and "cursorShape: Qt.ArrowCursor" in _sd372
      and "PointingHandCursor" not in _sd372
      and "pillArea.pressed && pillArea.containsMouse" in _sd372
      and "activeFocusOnTab: Theme.keyboardNavigation" in _sd372
      and "Theme._solid ? 1" in _sd372
      and 'action === "restart"' in _sd372
      and "Math.min(380, Math.max(0, win.width - 40))" in _sd372
      and "radius: 22" not in _sd372)

# --- D330 reminders duplicate subtask ids re-id'd on load
# (backend373): subtaskIndex returns the first match, so stored
# duplicates within one reminder shadowed later copies --
# toggle/rename/remove hit the first. First keeps its id, ids
# scoped per parent. Renumber by landing order vs READY pile
# (tip D193, claims through D261), never force.
_rem373 = read("apps/glass-reminders/src/backend.cpp")
check("D330 reminders duplicate subtask ids re-id'd on load",
      "QSet<QString> seenSubIds" in _rem373
      and "seenSubIds.contains(subId)" in _rem373
      and "seenSubIds.insert(subId)" in _rem373
      and "subtask-dupid-test.cpp" in read(
          "apps/glass-reminders/tests/run-subtask-dupid-test.sh"))

# --- D331 Monitor desktop scan bounded regular-file read
# (security batch376): AppMap::scan readAll()ed every *.desktop
# unbounded -- planted FIFO hung Monitor, /dev/zero symlink
# streamed unbounded, huge entry read whole. Renumber by
# landing order vs READY pile, never force.
_appmap376 = read("apps/glass-monitor/src/appmap.cpp")
check("D331 monitor desktop scan bounded regular-file read",
      "readBoundedDesktop" in _appmap376
      and "O_NONBLOCK" in _appmap376
      and "S_ISREG" in _appmap376
      and "kMaxDesktopBytes" in _appmap376
      and "parseDesktopEntry(f.readAll()" not in _appmap376
      and "batch376" in _appmap376.lower().replace(" ", "")
      and "hugescan" in read("apps/glass-monitor/tests/appmap-test.cpp"))

# --- D332 TileMenu/GlassContextMenu grammar (frontend377,
# testing374 F1-F4 + batch158): rebuild/re-anchor while open
# on FocusedApp changed() snapshot diff, Ctrl/Alt/Meta chords
# inert (Shift type-select only), AT checked/checkable +
# description + Separator non-focusable, Space arm-on-press
# fire-on-release Esc cancels, submenu glyph gutter only when
# a glyph exists, wheel never dismisses, right/middle dismiss.
# Renumber by landing order vs READY pile, never force.
_tile377 = read("shell/qml/TileMenu.qml")
_menu377 = read("apps/glass-ui/qml/GlassContextMenu.qml")
check("D332 TileMenu F1-F4 + batch158 grammar",
      "function onChanged()" in _tile377
      and "anchorMoved" in _tile377
      and "menu.entryEnabled(keep)" in _tile377
      and "if (menu.shown) menu.close()" in _tile377
      and "Qt.ControlModifier | Qt.AltModifier" in _menu377
      and "property bool _spaceArmed" in _menu377
      and "Keys.onReleased" in _menu377
      and "Accessible.Separator" in _menu377
      and "Accessible.checkable" in _menu377
      and "_atDescription" in _menu377
      and "root._subMetrics.hasGlyph ? 28 : 0" in _menu377
      and "onWheel: root.close()" not in _menu377
      and "mouse.button === Qt.LeftButton" in _menu377)

# --- D333 Music radio identity never enters Previous history
# (backend378): playRadio records the local track it replaces,
# startPlayback records history on the currentPath change (not
# only on playback success), noteHistory drops "radio:<id>", and
# previous() discards any radio identity instead of reopening it
# as a file. Renumber by landing order vs READY pile, never force.
_music378 = read("apps/glass-music/src/backend.cpp")
check("D333 music radio identity never enters Previous history",
      "RadioStations::isRadioPath(path)" in _music378
      and "noteHistory(m_currentPath)" in _music378
      and "isRadioPath(m_history.last())" in _music378
      and "radio-history" in read(
          "apps/glass-music/tests/run-radio-history-test.sh"))

# --- D334 Podcasts subscriptions store bounded load
# (security381 Dec 24): load() must judge the opened fd
# (O_NONBLOCK + fstat regular-file + 1 MiB cap), never
# readAll() whatever sits at subscriptions.json — a planted
# FIFO or /dev/zero symlink hung the constructor forever.
# Renumber by landing order vs READY pile, never force.
_pod381 = read("apps/glass-podcasts/src/backend.cpp")
check("D334 podcasts store load bounded regular-file only",
      "readBoundedStore" in _pod381
      and "O_RDONLY | O_NONBLOCK | O_CLOEXEC" in _pod381
      and "S_ISREG(st.st_mode)" in _pod381
      and "kMaxStoreBytes" in _pod381
      and "batch381" in read(
          "apps/glass-podcasts/tests/loadbound-test.cpp"))

# --- D335 Photos map cluster centroid across antimeridian
# (backend383 Dec 24): clusterPins unwraps longitude relative
# to the existing centroid, so 179.9/-179.9 neighbours average
# near 180, not Greenwich 0. Renumber by landing order vs
# READY D263 pile, never force.
_auto383 = read("apps/glass-photos/src/autolibrary.cpp")
check("D335 photos cluster centroid unwraps antimeridian",
      "normalizeLongitude(lon - oldLon)" in _auto383
      and "antimeridian" in read(
          "apps/glass-photos/tests/autolibrary-test.cpp"))

# --- D336 lock-screen password hint bounded no-follow read
# (security batch386): passwordHint() QFile-opened
# ~/.vision-hint for the unauthenticated lock screen; a
# planted FIFO froze the lock surface and a planted symlink
# showed any readable file's first 200 chars as the hint.
# Installer writes a regular 0600 file, never a link:
# O_NOFOLLOW|O_NONBLOCK + fstat regular-only now.
# Renumber by landing order vs READY pile, never force.
_sys386 = read("shell/src/systemcontroller.cpp")
check("D336 password hint no-follow regular-only bounded read",
      "batch386" in _sys386
      and "O_NOFOLLOW" in _sys386
      and "S_ISREG(st.st_mode)" in _sys386
      and "batch386" in read("shell/tests/passwordhint-test.cpp"))

# --- D337 Weather unit formatters qRound int wrap
# (backend388 Dec 24): formatWind/formatPressure/formatSnow/
# formatElevation route integer display through formatRounded,
# so a finite reading past INT_MAX never shows -2147483648.
# Renumber by landing order vs READY D264 pile, never force.
_units388 = read("apps/glass-weather/src/units.cpp")
check("D337 weather unit formatters never qRound-wrap",
      "formatRounded(v)" in _units388
      and "formatRounded(cm)" in _units388
      and "formatRounded(convertElevation" in _units388
      and "2147483647" in _units388
      and "huge wind does not wrap negative" in read(
          "apps/glass-weather/tests/units-test.cpp"))

# --- D338 Writer recent.json bounded regular-only load
# (security batch391): constructor readAll()ed the store raw --
# planted FIFO//dev/zero symlink hung Writer on open, huge store
# streamed whole, drifted entries invented blank Recent rows.
# Bounded fd read now (O_NONBLOCK + fstat S_ISREG + 64 KiB cap),
# entries string/non-blank/deduped/capped at 12. Renumber by
# landing order vs READY pile (D264 claims), never force.
_writer391 = read("apps/glass-writer/src/backend.cpp")
check("D338 Writer recent load bounded regular-only, entries sane",
      "readBoundedRecent" in _writer391
      and "kMaxRecentBytes = 64 * 1024" in _writer391
      and "O_NONBLOCK" in _writer391
      and "S_ISREG(st.st_mode)" in _writer391
      and "batch391" in read(
          "apps/glass-writer/tests/recentload-test.cpp"))

# --- D339 Files content sniff MP3 header validation
# (backend393 Dec 24): contentsniff requires the whole 4-byte
# MPEG audio header and rejects forbidden/reserved bitrate,
# sampling and emphasis values. Renumber by landing order vs
# READY D265 pile, never force.
_sniff393 = read("apps/glass-files/src/contentsniff.cpp")
check("D339 contentsniff validates full MP3 frame header",
      "head.size() >= 4" in _sniff393
      and "(uchar(head.at(2)) >> 4) != 0xf" in _sniff393
      and "mp3 forbidden bitrate index" in read(
          "apps/glass-files/tests/contentsniff-test.cpp"))

# --- D340 Clock store load bounded regular-only (security
# batch396): loadList() QFile+readAll()ed alarms/zones/settings
# with no type/size bound -- planted FIFO hung Clock on open,
# /dev/zero symlink streamed forever, huge store read whole,
# drifted zone ids loaded as rows. readBoundedList refuses
# non-regular/oversize promptly (regular oversize moved aside
# .corrupt-*, FIFO/symlink left in place), zone ids must be a
# valid QTimeZone like addZone(). Renumber by landing order vs
# READY D264/D265 pile, never force.
_clock396 = read("apps/glass-clock/src/backend.cpp")
check("D340 clock store load bounded regular-only, valid zones",
      "kMaxClockStoreBytes" in _clock396
      and "readBoundedList" in _clock396
      and "O_RDONLY | O_NONBLOCK | O_CLOEXEC" in _clock396
      and "S_ISREG(st.st_mode)" in _clock396
      and "QTimeZone(id.toUtf8()).isValid()" in _clock396
      and "batch396" in read(
          "apps/glass-clock/tests/loadbound-clock-test.cpp"))

# --- D341 DeskMenuRow menu grammar (frontend397 Dec 24,
# testing394 F1-F8): Clean Up By is its own one-off arrange
# list (no None/Snap/checkmarks, never persists Sort By),
# keyboard highlight/Esc/type-ahead, right-click inside the
# menu swallowed, separator AT press inert, checkable +
# submenu AT names, submenu click toggles, checked row check
# takes the glyph slot, press-drag activates release row.
# Renumber by landing order vs READY D266 pile, never force.
_wall397 = read("shell/qml/Wallpaper.qml")
check("D341 DeskMenuRow cleanup/keyboard/press-drag grammar",
      "deskCleanUpItems" in _wall397
      and 'action: "cleanup:Name"' in _wall397
      and "model: win.deskSubItems()" in _wall397
      and 'typeof action !== "string"' in _wall397
      and 'sequence: "Escape"' in _wall397
      and "win.deskMove(1)" in _wall397
      and "win.deskTypeAhead" in _wall397
      and "Qt.RightButton" in _wall397
      and "Accessible.checkable:" in _wall397
      and '", submenu"' in _wall397
      and "win.deskSubMenu === it.submenu" in _wall397
      and "deskIndexAtY" in _wall397
      and "model: win.deskSortItems" not in _wall397)

# --- D342 Weather map tile PNG header (backend batch398):
# isPng accepted signature + "IHDR" alone, so a body with IHDR
# length 0 / 0x0 dimensions (the old test fixture itself) was
# cached and counted usable for 30 days -- blank tile, never
# refetched. IHDR length must be 13 and width/height each
# 1..2^31-1, all within the 24-byte prefix the cache reads.
# Renumber by landing order vs READY D266 pile, never force.
_map398 = read("apps/glass-weather/src/maptiles.cpp")
check("D342 map tile isPng validates IHDR length and dimensions",
      "be32(8) == 13" in _map398
      and "width <= 0x7fffffffu" in _map398
      and "height <= 0x7fffffffu" in _map398
      and "batch398" in read(
          "apps/glass-weather/tests/maptiles-test.cpp"))

# --- D343 security batch401: Reminders store bounded load ---
_rem401 = read("apps/glass-reminders/src/backend.cpp")
_remd401 = read("apps/glass-reminders/daemon/main.cpp")
check("D343 Reminders stores bounded regular-only load (app+daemon)",
      "kMaxRemindersStoreBytes" in _rem401
      and "O_NONBLOCK" in _rem401 and "S_ISREG" in _rem401
      and "f.readAll()" not in _rem401
      and "kMaxRemindersStoreBytes" in _remd401
      and "readBoundedStore" in _remd401
      and "f.readAll()" not in _remd401)

# --- D344 Photos remote bodies capped while streaming
# (security batch406): map-tile and Nominatim place-search
# replies were readAll()ed unbounded (tile 2 MiB check ran only
# after buffering, 6 concurrent; place parse capped only its
# 8-result output). downloadProgress aborts past the caps now,
# parsePlaceSearch caps input/scan/label. Renumber by landing
# order vs READY pile, never force.
_ph406 = read("apps/glass-photos/src/backend.cpp")
_al406 = read("apps/glass-photos/src/autolibrary.cpp")
check("D344 photos tile/place downloads abort past cap, parse bounded",
      _ph406.count("QNetworkReply::downloadProgress") >= 2
      and "glassTileTooLarge" in _ph406
      and "glassPlaceTooLarge" in _ph406
      and "json.size() > 1024 * 1024" in _al406
      and "++scanned > 64" in _al406
      and ".left(512)" in _al406
      and "batch406" in read(
          "apps/glass-photos/tests/autolibrary-test.cpp"))

# --- D345 Text math-eval parser recursion bound (backend
# batch408): parsePower/parseUnary/parseAtom recursed per
# '^'/sign/paren/function with no limit, so a pasted deeply
# nested selection overflowed the stack and crashed the
# editor. DepthGuard caps counted frames; deep input errors.
# Renumber by landing order vs READY pile, never force.
_depth408 = read("apps/glass-text/src/depth2.h")
check("D345 text math parser recursion bounded, deep input errors",
      "kMaxDepth = 1000" in _depth408
      and _depth408.count("DepthGuard guard(*this);") == 3
      and "expression nested too deeply" in _depth408
      and "batch408" in read(
          "apps/glass-text/tests/depth2-test.cpp"))

# --- D346 Mail mailto intake bounded + header-safe
# (security batch411): the x-scheme-handler/mailto argument is
# untrusted (any app/web page picks recipient/subject/body) and
# was persisted verbatim as the user's draft -- oversize links
# bloated drafts.json, CR/LF in recipient/subject stored a
# header-injection payload, bidi spoofed the draft list, ?to=
# was ignored and ?cc=/?bcc= silently dropped. Cap + validate
# + strip + surface now. Renumber by landing order vs READY
# pile (tip tail D193, claims through D269), never force.
_mail411 = read("apps/glass-mail/src/backend.cpp")
check("D346 mail mailto intake bounded, header-safe, cc/bcc surfaced",
      "security batch411" in _mail411
      and "arg.size() > 65536" in _mail411
      and "validRecipientList(recipient)" in _mail411
      and "stripHeaderUnsafe(" in _mail411
      and "cleanMailtoBody(" in _mail411
      and "Cc/Bcc were not added" in _mail411
      and "saveDraft(QString(), url.path()," not in _mail411
      and "batch411" in read(
          "apps/glass-mail/tests/mailto-test.cpp"))

# --- D347 Spreadsheet non-finite formula result (backend413):
# overflow / inf-inf displayed raw "inf"/"nan" as numeric and
# propagated to dependents; plain "inf"/"nan"/"-inf" cells
# parsed as doubles and counted numeric. Non-finite result is
# #ERR, plain non-finite is a text label (#VALUE on reference).
# D194-D270 claimed by READY pile, renumber by landing order.
_sheet413 = read("apps/glass-spreadsheet/src/backend.cpp")
check("D347 spreadsheet non-finite result #ERR, label not numeric",
      "if (e.isEmpty() && !std::isfinite(v)) e = QStringLiteral(\"#ERR\")" in _sheet413
      and "numeric[idx] = ok && std::isfinite(v)" in _sheet413
      and "if (!std::isfinite(v)) return QStringLiteral(\"#ERR\")" in _sheet413
      and "formulanonfinite" in read(
          "apps/glass-spreadsheet/tests/formulanonfinite-test.cpp"))

# --- D348 Fonts fc-list output bounded + family sanitised
# (security batch416): family names are font-file-controlled,
# so fc-list stdout/stderr is untrusted; drain incrementally
# with 4 MiB / 64 KiB caps, refuse over-cap honestly, strip
# control/bidi from family names. Renumber by landing order
# vs READY pile, never force.
_fonts416 = read("apps/glass-fonts/src/backend.cpp")
check("D348 fonts fc-list output capped, family names sanitised",
      "kMaxStdout = 4 * 1024 * 1024" in _fonts416
      and "kMaxStderr = 64 * 1024" in _fonts416
      and "returned too much data" in _fonts416
      and "0x202a" in _fonts416
      and "readAllStandardOutput())" not in _fonts416.split("drain =")[0].split("waitForFinished(timeoutMs)")[-1]
      and "batch416" in read("apps/glass-fonts/tests/fclist-test.cpp"))

# --- D349 Files Kind word echoes only extension-like unknown
# suffixes (batch418): filename/archive-controlled suffixes
# with spaces/newlines/bidi or archive-scale length must not
# reach the Kind column verbatim/unbounded; plain "File".
_fk349 = read("apps/glass-files/src/filekind.cpp")
check("D349 kind word echoes only extension-like suffixes",
      "kMaxEchoedSuffix" in _fk349
      and "isEchoableSuffix" in _fk349
      and "isEchoableSuffix(e)" in _fk349)

# --- D350 Translate TSV export injection (security batch421):
# exportList(tsv)/exportFlashcards/exportGlossary wrote stored
# source/target/glossary text verbatim -- tab/CR/LF forged extra
# cells/rows and a leading = + - @ | % cell became a spreadsheet
# formula when the export was opened. Every text cell now goes
# through tsvCell(). Renumber by landing order vs READY pile.
_tr421 = read("apps/glass-translate/src/backend.cpp")
check("D350 translate TSV exports tsvCell every text cell",
      "QString tsvCell(QString text)" in _tr421
      and _tr421.count("tsvCell(") >= 14
      and "batch421" in read(
          "apps/glass-translate/tests/tsvexport-test.cpp"))

# --- D351 DwellArea grammar (frontend422 Dec 24, testing419
# F1-F7): HoverHandler flipped both DwellAreas to AllButtons so
# right/middle fired the primary action; disabled/opacity-0
# still dwell-fired; arming under a resting pointer never
# started; wheel never cancelled; AT noise; cursor mismatch;
# RT/narrow bar invisible. Renumber by landing order vs READY
# pile (D273 last claimed), never force.
_dwell422 = [read("shell/qml/MenuBar.qml"),
             read("shell/qml/StageStrip.qml")]
check("D351 DwellArea left-only, gated, wheel/right supersede, AT-ignored",
      all("acceptedButtons: Qt.LeftButton" in _d
          and "cursorShape: Qt.ArrowCursor" in _d
          and _d.count("Accessible.ignored: true") >= 2
          and "dwellEffectiveOpacity" in _d
          and "onEnabledChanged" in _d
          and "dwellStartIfHovered" in _d
          and "Qt.RightButton | Qt.MiddleButton" in _d
          and "WheelHandler" in _d
          and "Theme.reduceTransparency || Theme.increaseContrast" in _d
          for _d in _dwell422)
      and "acceptedButtons: Qt.LeftButton | Qt.RightButton"
          in _dwell422[0])

# --- D352 Calculator convertValue intermediate overflow
# (backend batch423): v * factor in double overflowed to inf
# (1e308 km -> mi, even km -> km) or underflowed to 0
# (1e-320 mg -> mg), the affine temperature step likewise
# (9.9e307 C -> F), and a tiny manual currency rate made its
# reciprocal factor inf -- representable results were refused
# as out of range or silently zeroed. Factors and the whole
# conversion compute in long double now; only a result past
# DBL_MAX or a non-finite input is refused. Renumber by
# landing order vs READY pile (D273 last claimed), never force.
_calc423 = read("apps/glass-calculator/src/backend.cpp")
check("D352 calculator conversion computes in long double",
      "long double factor" in _calc423
      and "static_cast<long double>(v) * from.factor() / to.factor()"
          in _calc423
      and "1.0L / rate" in _calc423
      and "v * from.factor() / to.factor()" not in _calc423
      and "batch423" in read(
          "apps/glass-calculator/tests/unit-test.cpp"))

# --- D353 Music lyrics intake opens regular files only
# (security batch426): a FIFO / symlink-to-FIFO / /dev/zero
# planted as the .lrc sidecar or the track itself must not
# block or feed loadForTrack on the GUI thread. Renumber by
# landing order vs READY pile, never force.
_lyr426 = read("apps/glass-music/src/lyrics.cpp")
check("D353 lyrics sidecar/track regular-file-only open",
      "openRegularFile" in _lyr426
      and "O_NONBLOCK" in _lyr426
      and "S_ISREG" in _lyr426
      and "openRegularFile(file, candidate)" in _lyr426
      and "openRegularFile(file, trackPath)" in _lyr426
      and "batch426" in read("apps/glass-music/tests/lyrics-test.cpp"))

# --- D354 Weather comfort metrics non-finite/sub-absolute-zero
# (backend batch428): unbounded API/stored temp made heatIndexC/
# dewPointC/absoluteHumidityGm3 return inf/NaN optionals (1e308 C,
# Magnus poles -237.7/-243.5 C, -273.15 C) and below-absolute-zero
# inputs a negative absolute humidity / fake wind chill; backend
# setOpt stored them instead of omitting. physicalTemp floor +
# finiteResult + Magnus-pole guards now. Renumber by landing
# order vs READY pile (D274 claimed in parallel), never force.
_der428 = read("apps/glass-weather/src/derived.cpp")
check("D354 weather comfort metrics omit non-finite/sub-absolute-zero",
      "bool physicalTemp(double tempC)" in _der428
      and "tempC > -273.15" in _der428
      and _der428.count("finiteResult(") >= 5
      and "if (b + tempC == 0.0) return std::nullopt" in _der428
      and "if (tempC + 243.5 == 0.0) return std::nullopt" in _der428
      and "batch428" in read(
          "apps/glass-weather/tests/derived-test.cpp"))

# --- D355 file-chooser portal app-supplied names (security
# batch431): SaveFiles ".." / "." survived QFileInfo().fileName()
# and joined onto the picked folder, granting the parent/the
# folder itself; SaveFile current_name "../../x.desktop" was
# prefilled verbatim. Names reduce to one plain file name or
# are refused, re-validated at the accept join; caller-named
# handle paths cannot collide with the portal object or an
# in-flight request, only registered handles unregister, and
# the request queue / name / filter / label sizes are bounded.
# Renumber by landing order vs READY pile, never force.
_portal431 = read("apps/glass-files/src/portalmain.cpp")
_pnames431 = read("apps/glass-files/src/portalnames.h")
check("D355 portal names plain-file only, handle/queue bounded",
      "portalnames::plainFileName" in _portal431
      and "portalnames::saveFileUris" in _portal431
      and "handleRegistered" in _portal431
      and "kMaxQueuedRequests" in _portal431
      and 'name == QStringLiteral("..")' in _pnames431
      and "QFileInfo(pathFromBytes(f)).fileName()" not in _portal431
      and "batch431" in read(
          "apps/glass-files/tests/portalnames-test.cpp"))

# --- D356 Files mime icon provider bounds (backend batch433):
# requested side was unbounded (scalable SVG theme icon at 4096
# -> 64 MiB pixmap, side^2 toward OOM; caller asks 192) and
# ".." passed the name charset, serving a planted "...png".
# Side clamped to 512; dot/dotdot/overlong (>255) names refused
# before any theme probe. Renumber by landing order vs READY
# pile (D276 claimed in parallel), never force.
_mip433 = read("apps/glass-files/src/mimeiconprovider.cpp")
check("D356 mime icon provider clamps side, refuses dot names",
      "qMin(requestedSize.width(), 512)" in _mip433
      and 'name == QLatin1String("..")' in _mip433
      and "name.size() > 255" in _mip433
      and "batch433" in read(
          "apps/glass-files/tests/mimeicon-test.cpp"))

# --- D357 CalDAV multistatus hrefs same-origin only
# (security436 Dec 24): server-supplied principal/calendar-home/
# calendar/event hrefs become authenticated request targets and
# are stored across syncs; a foreign-origin href would be
# offered the account password and receive PUT/DELETE traffic.
# parseMultistatus keeps only same-origin hrefs (scheme/host/
# effective port), strips userinfo/fragment, and discovery
# drops empty-href calendars. Renumber by landing order vs
# READY pile (D276 last claimed), never force.
_caldav436 = read("apps/glass-calendar/src/caldav.cpp")
check("D357 CalDAV hrefs same-origin, no foreign auth target",
      "QString sameOriginHref(const QUrl& base" in _caldav436
      and "sameOriginHref(base, value)" in _caldav436
      and "url.setUserInfo(QString())" in _caldav436
      and "holdsEvents(res) && !res.href.isEmpty()" in _caldav436
      and "base.resolved(QUrl(value)).toString()" not in _caldav436
      and "batch436" in read(
          "apps/glass-calendar/tests/hreforigin-test.cpp"))

# --- D358 lock-surface configure latch (backend batch438):
# _glassConfigured was set before the LayerShellQt handle /
# screen checks, so a failed configure latched the lock window
# as configured: main.cpp skipped its SurfaceHost fallback and
# retries returned early, leaving a plain toplevel instead of a
# full-output Overlay lock surface. Latch only after full
# success (handle + screen pin); non-lock windows refused.
# Renumber by landing order vs READY pile, never force.
_ls438 = read("shell/src/locksurfaces.cpp")
check("D358 lock surface latches only after full configure",
      'w->objectName() != QLatin1String("lock")' in _ls438
      and _ls438.index("if (!ls)")
          < _ls438.index('setProperty("_glassConfigured", true)')
      and _ls438.index("if (!w->screen())")
          < _ls438.index('setProperty("_glassConfigured", true)')
      and "batch438" in read("shell/tests/locklatch-test.cpp"))

# --- D359 MPRIS metadata/artUrl intake (security batch441):
# any session-bus client (or a browser republishing web media
# metadata) controls title/artist/album/identity/status/artUrl.
# artUrl must never make the shell fetch loopback/LAN/link-local
# or decode an arbitrary/oversize/FIFO local file; text is
# bounded + bidi/control-stripped; status snaps to the MPRIS
# vocabulary; the player map is capped. Renumber by landing
# order vs READY pile, never force.
_mpris441 = read("shell/src/mpris.cpp")
check("D359 MPRIS artUrl/text intake sanitised, player map capped",
      "safeArtUrl(" in _mpris441
      and "cleanMetaText(" in _mpris441
      and "snapStatus(" in _mpris441
      and "hostIsPrivate(" in _mpris441
      and "numericIpv4(" in _mpris441
      and "kMaxPlayers = 32" in _mpris441
      and "batch441" in read("shell/tests/mpris-metadata-test.cpp"))

# --- D360 music library-watch clock/walk (backend batch443):
# the debounce was fed wall-clock epoch ms and its delay cast
# to int for QTimer, so a clock step backwards armed the
# auto-rescan for the size of the step (negative past 24.8 d)
# and the library went stale; the subdir walk also collected
# every directory in the tree on the GUI thread though only
# 1024 can be watched. Monotonic clock + bounded delay/walk.
# Renumber by landing order vs READY pile, never force.
_lw443 = read("apps/glass-music/src/librarywatch.h")
_mb443 = read("apps/glass-music/src/backend.cpp")
check("D360 music watch monotonic clock, bounded delay/walk",
      "QElapsedTimer" in read("apps/glass-music/src/backend.h")
      and "m_watchClock.elapsed()" in _mb443
      and "currentMSecsSinceEpoch" not in _mb443
      and "kMaxScannedSubdirs" in _lw443
      and "kMaxScannedSubdirs" in _mb443
      and "nowMs < lastChangeAt" in _lw443
      and "batch443" in read(
          "apps/glass-music/tests/librarywatch-test.cpp"))

# --- D361 browser scheme-handler URL intake (security batch446):
# argv URL was persisted verbatim to history.json (credentials,
# bidi/control spoofing, oversize bloat, no 200 trim on intake);
# bookmarks stored any scheme with credentials/spoofed titles.
# Cleaned http/https/file only now. Renumber by landing order
# vs READY pile, never force.
_browser446 = read("apps/glass-browser/src/backend.cpp")
check("D361 browser URL intake cleaned, no credential/spoof persist",
      "cleanIntakeUrl" in _browser446
      and "url.setUserInfo(QString())" in _browser446
      and "kMaxUrlChars = 8192" in _browser446
      and "kMaxHistory = 200" in _browser446
      and "m_initialUrl = arg" not in _browser446
      and "batch446" in read(
          "apps/glass-browser/tests/urlintake-test.cpp"))

# --- D362 weather units finite-but-impossible values (backend
# batch448): formatters rejected only non-finite/negative, so a
# corrupt snapshot/API field of 1e30 reached qRound (out-of-range
# double->int, "-2147483648 km/h") or printed a 30-digit fake
# number. Generous physical ceilings per quantity, dash beyond.
# Renumber by landing order vs READY pile, never force.
_units362 = read("apps/glass-weather/src/units.cpp")
check("D362 weather unit formatters reject impossible values",
      "kmh > 2000.0" in _units362
      and "hpa < 100.0 || hpa > 2000.0" in _units362
      and "mm > 10000.0" in _units362
      and "cm > 10000.0" in _units362
      and "km > 1000.0" in _units362
      and "metres < -20000.0" in _units362
      and "metres > 20000.0" in _units362)

# --- D363 Photos deleted-photos/photo-locations store intake
# (security451): constructor loads are regular-file bounded
# reads (planted FIFO/device cannot hang Photos, oversize store
# cannot stream whole), parse caps count/path, hash must be
# sha256 hex, coordinates must be stored numbers, location
# labels are spoof-stripped/capped on load and on save.
# Renumber by landing order vs READY pile, never force.
_photo451 = read("apps/glass-photos/src/backend.cpp")
_auto451 = read("apps/glass-photos/src/autolibrary.cpp")
check("D363 photos store intake bounded and cleaned",
      "readBoundedStoreFile(tombstonesFile(), &raw)" in _photo451
      and "readBoundedStoreFile(userLocationsFile(), &raw)" in _photo451
      and "parseTombstones(f.readAll())" not in _photo451
      and "parseUserLocations(f.readAll())" not in _photo451
      and "kMaxTombstones" in _auto451
      and "kMaxUserLocations" in _auto451
      and "validTombstoneHash" in _auto451
      and "cleanLocationLabel" in _auto451
      and "cleanLocationLabel(label)" in _photo451
      and "batch451" in read(
          "apps/glass-photos/tests/photostore-test.cpp"))

# --- D364 notes smart-folder/tag-colour stores bounded
# (backend batch453): loadList readAll()ed smartfolders.json /
# tagcolors.json with no regular-file or size check (planted
# FIFO hung Notes in its constructor), counts were unbounded
# (O(n^2) load dedupe + per-folder count scans), and drifted
# entries coerced string numbers/bools, huge ids/stamps and
# bidi/control display text into trusted rules. Bounded
# regular-file reads (4 MiB rule stores), 1024/4096 caps on
# load/sync/create, strict field types + id/stamp shape,
# spoofing chars rejected. Renumber by landing order vs
# READY pile, never force.
_notes453 = read("apps/glass-notes/src/backend.cpp")
check("D364 notes smart/tag stores bounded, strict, capped",
      "kMaxRuleStoreBytes" in _notes453
      and "kMaxSmartFolders = 1024" in _notes453
      and "kMaxTagColors = 4096" in _notes453
      and "readBoundedStoreFile" in _notes453
      and "hasSpoofingChars" in _notes453
      and "batch453" in _notes453
      and "batch453" in read(
          "apps/glass-notes/tests/smart-test.cpp")
      and "batch453" in read(
          "apps/glass-notes/tests/tag-test.cpp"))

# --- D365 screenshot capture name blind to planted dangling
# symlink (security batch456): uniqueCapturePath used
# QFileInfo::exists(), which follows links, so a dangling
# "Glass Screenshot <stamp>.png" in the save folder read as
# free and spectacle -o wrote the PNG through it, creating /
# overwriting the target outside the folder. Name taken =
# exists() || isSymLink(), bounded scan, empty = honest
# refusal in capture(). Renumber by landing order vs READY
# D194-D281 pile, never force.
_shot456 = read("apps/glass-screenshot/src/captureoptions.cpp")
_shot456b = read("apps/glass-screenshot/src/backend.cpp")
check("D365 screenshot capture name skips dangling links, bounded",
      "!info.exists() && !info.isSymLink()" in _shot456
      and "QFileInfo::exists(file)" not in _shot456
      and "n < 10000" in _shot456
      and "file.isEmpty()" in _shot456b
      and "batch456" in read(
          "apps/glass-screenshot/tests/captureoptions-test.cpp"))

# --- D366 Prefs stored-value load validation (backend
# batch458): GlassPreferences loaded glass-ui.conf raw --
# glassAlpha 999/nan/inf reached Theme's Qt.rgba() alpha,
# an invalid/huge accent reached QML colour bindings, and
# QVariant::toBool() invented a11y settings
# (reduceMotion=banana loaded as true). Load now obeys the
# setter rules: exact bool/"true"/"false"/"1"/"0" forms,
# bounded printable QColor-valid accent, finite clamped
# alpha, drift falls back to shipped defaults.
_prefs458 = read("apps/glass-ui/src/glasspreferences.cpp")
check("D366 prefs stored values validated on load",
      "storedBool" in _prefs458
      and "cleanAccent" in _prefs458
      and "storedAlpha" in _prefs458
      and "std::isfinite" in _prefs458
      and ".toBool()" not in _prefs458.split("storedBool")[0]
      and "s.value(kGlassAlpha, m_glassAlpha).toDouble()" not in _prefs458)

# --- D367 Text recovery/session snapshot load bounded
# (security batch461): readRecovery/readSession readAll()ed
# recovery.json/session.json on launch -- planted FIFO or
# /dev/zero symlink hung Text, huge snapshot streamed whole,
# drifted entries coerced (numeric text invented an empty
# recovered doc, bidi/control/oversize paths kept). Bounded
# regular-file reads (64 MiB recovery / 1 MiB session),
# strict field types + path/format shape. Renumber by
# landing order vs READY pile, never force.
_text461 = read("apps/glass-text/src/backend.cpp")
_rec461 = read("apps/glass-text/src/recovery.h")
_depth461 = read("apps/glass-text/src/depth.h")
check("D367 text snapshot load bounded, strict, capped",
      "readBoundedSnapshot" in _text461
      and "kMaxRecoveryBytes" in _text461
      and "kMaxSessionBytes" in _text461
      and "S_ISREG" in _text461
      and "decode(f.readAll())" not in _text461
      and "decodeSession(f.readAll())" not in _text461
      and "validSnapshotPath" in _rec461
      and "sessionPathSpoofing" in _depth461
      and "batch461" in read(
          "apps/glass-text/tests/snapshotload-test.cpp"))

# --- D368 Passwords vault load (batch463+466 merged
# landing): fd-judged O_NONBLOCK regular-file bounded reads
# (466 readBoundedFile) + strict drift cleaning, corrupt
# preserve-aside, no symlink write-through (463), and a
# planted non-regular passphrase counts as SET via lstat
# (466 fail-closed, never offer set-a-new over a live vault).
_pw463 = read("apps/glass-passwords/src/backend.cpp")
check("D368 passwords vault load bounded, drift cleaned, FIFO-safe, no fail-open",
      "kMaxVaultBytes" in _pw463
      and "cleanVaultEntry" in _pw463
      and "readBoundedFile" in _pw463
      and "O_RDONLY | O_NONBLOCK | O_CLOEXEC" in _pw463
      and "S_ISREG(st.st_mode)" in _pw463
      and "::lstat" in _pw463
      and "preserveAside(path)" in _pw463
      and "kMaxVaultEntries = 4096" in _pw463
      and _pw463.count("prepareVaultFile(") == 3
      and "GlassPrivateStore::prepareSave(path)" in _pw463
      and "f.readAll()" not in _pw463
      and "vaultload" in read(
          "apps/glass-passwords/tests/vaultload-test.cpp"))

# --- D369 Books library scan bounded + regular-file reader
# (backend468 Dec 24): refresh() capped scanned entries/books,
# only regular files listed, sizeKb qint64, bidi/control title
# stripped, readBook refuses FIFO/device before opening.
# Renumber by landing order vs READY pile, never force.
_books468 = read("apps/glass-books/src/backend.cpp")
check("D369 Books scan bounded, regular-file only, clean titles",
      "kMaxBooks = 10000" in _books468
      and "kMaxScannedEntries = 50000" in _books468
      and "S_ISREG" in _books468
      and "cleanTitle" in _books468
      and "qint64(fi.size() / 1024)" in _books468
      and "int(fi.size() / 1024)" not in _books468
      and "bookslibrary" in read(
          "apps/glass-books/tests/run-bookslibrary-test.sh"))

# --- D370 lock marker load never blocks / fails closed
# (security471 Dec 24): runtime-dir marker files are same-uid
# writable; a planted FIFO blocked QFile::open in the guard
# poll / shell re-assert / startup recovery (fail-open), and
# a dangling/garbage marker read as absent. Bounded fd-judged
# regular-file reads; existing-but-untrusted marker reads
# locked-not-ready; writes never go through a planted link.
_lock370 = read("shell/src/lockstate.h")
check("D370 lock marker load bounded, FIFO-proof, fail-closed",
      "readBoundedMarkerFile" in _lock370
      and "O_NONBLOCK" in _lock370
      and "S_ISREG" in _lock370
      and "removeNonRegularMarkerEntry" in _lock370
      and "readBoundedMarkerFile(markerPath(), 4096)" in _lock370
      and "readBoundedMarkerFile(crashLoopPath(), 512)" in _lock370
      and "readBoundedMarkerFile(shellPidPath(), 64)" in _lock370)

# --- D371 Recorder recordings list bounded + regular-file only
# (backend473 Dec 24): refresh() capped scanned entries/memos,
# only regular files listed (symlink-to-FIFO excluded), sizeKb
# qint64, bidi/control name stripped, path byte-exact.
# Renumber by landing order vs READY pile, never force.
_rec473 = read("apps/glass-recorder/src/backend.cpp")
check("D371 Recorder list bounded, regular-file only, clean names",
      "kMaxRecordings = 10000" in _rec473
      and "kMaxScannedEntries = 50000" in _rec473
      and "S_ISREG" in _rec473
      and "cleanName" in _rec473
      and "qint64(fi.size() / 1024)" in _rec473
      and "int(fi.size() / 1024)" not in _rec473)

# --- D372 first-run app-profile load/write (security batch476):
# writeFirstRunProfile QFile-opened app-profiles/<id>.json on
# focus publish -- planted FIFO hung the shell, /dev/zero link
# streamed unbounded, victim link was truncated/overwritten,
# dangling link blocked the profile, symlinked app-profiles dir
# redirected writes. Bounded fd-judged read + rename-over write
# now; renumber D288 by landing order vs READY pile, never force.
_fa476 = read("shell/src/focusedapp.cpp")
check("D372 app-profile load bounded, no link write-through",
      "readBoundedProfile" in _fa476
      and "writeProfileAtomic" in _fa476
      and "O_NONBLOCK | O_NOFOLLOW" in _fa476
      and "kMaxProfileBytes" in _fa476
      and "QSaveFile" in _fa476
      and "f.readAll()" not in _fa476.split("writeFirstRunProfile")[1].split("withAuthenticatedSender")[0]
      and "batch476" in read("shell/tests/appprofileload-test.cpp"))

# --- D373 Screenshot recents bounded + regular-file only
# (backend478 Dec 24): refreshRecents() capped scanned
# entries/candidates, only regular files listed
# (symlink-to-FIFO excluded), bidi/control name stripped,
# path byte-exact, truncation honestly reported.
# Renumber by landing order vs READY pile, never force.
_shot478 = read("apps/glass-screenshot/src/backend.cpp")
check("D373 Screenshot recents bounded, regular-file only, clean names",
      "kMaxRecentCandidates = 10000" in _shot478
      and "kMaxScannedEntries = 50000" in _shot478
      and "S_ISREG" in _shot478
      and "cleanRecentName" in _shot478
      and "kRecentsScanNote" in _shot478)

# --- D374 backend batch483: Camera recent-photos scan bounded
# + regular-file-only (symlink-to-FIFO never listed/opened),
# clean display name, honest truncation note. Renumber by
# landing order vs READY pile (D289 claimed by batch481),
# never force.
_cam483 = read("apps/glass-camera/src/backend.cpp")
_recent483 = read("apps/glass-camera/src/recentphotos.h")
check("D374 camera recent-photos scan bounded regular-only",
      "RecentPhotos::scan(picturesDir())" in _cam483
      and "RecentPhotos::cleanName(fi)" in _cam483
      and "recentPhotosNote" in read("apps/glass-camera/src/backend.h")
      and "Camera.recentPhotosNote" in read("apps/glass-camera/qml/Main.qml")
      and "kMaxCandidates = 10000" in _recent483
      and "kMaxScannedEntries = 50000" in _recent483
      and "S_ISREG" in _recent483
      and "may be missing" in _recent483)

# --- D375 Messages sms/share intake capped + stripped
# (security batch486): x-scheme-handler/sms argv is untrusted;
# intake was persisted verbatim (near-ARG_MAX bloat, bidi/control
# bubble spoofing, recipient-only sms: stored the number as a
# message, smsto: stored whole). Cap + strip + body required.
# Renumber by landing order vs READY D194-D289 pile, never force.
_msg486 = read("apps/glass-messages/src/backend.cpp")
check("D375 Messages sms intake capped, stripped, body required",
      "sanitizeIntakeText(" in _msg486
      and "32768" in _msg486
      and "isBidiControl" in _msg486
      and 'QStringLiteral("smsto:")' in _msg486
      and "text = arg.mid(4)" not in _msg486
      and "batch486" in read(
          "apps/glass-messages/tests/smsintake-test.cpp"))

# --- D376 GlassAppMenu publish bounds (backend488): payload
# bounded/sanitised publisher-side to shell caps, oversized
# menus degrade to generic instead of silent whole-drop,
# verify budget not reset per typing flip, owner-change
# generation invalidates in-flight verification.
_appmenu376 = read("apps/glass-ui/src/glassappmenu.cpp")
check("D376 appmenu publish bounded, verify rate/generation",
      "cleanDisplay(appName, 128)" in _appmenu376
      and "cleanDisplay(title, 512)" in _appmenu376
      and "kMaxMenusJson = 262144" in _appmenu376
      and "id.size() > 96" in _appmenu376
      and "0x202a" in _appmenu376
      and "if (!wasPending)" in _appmenu376
      and "m_retryTimer->isActive()" in _appmenu376
      and "++m_verifyGeneration" in _appmenu376
      and _appmenu376.count("generation != m_verifyGeneration") >= 2)

# --- D377 Go to Line bounds (backend493): pasted input bounded
# before any copy/scan, line counting in place (no whole-prefix
# copy on the GUI thread), CRLF CR belongs to the line ending.
_goto377 = read("apps/glass-text/src/goto.h")
check("D377 goto input bounded, no prefix copy, CRLF line end",
      "kMaxInputChars = 128" in _goto377
      and "input.size() > kMaxInputChars" in _goto377
      and "text.left(offset)" not in _goto377
      and "QLatin1Char('\\r')" in _goto377)

# --- D378 Sample Process parsers validate /proc fields
# (backend498 Dec 24): parseStat refuses oversize/no-") "/
# unknown-state/non-numeric/negative/overflowing fields without
# touching outputs (never silent CPU 0 / 0:00), wchan is one
# bounded kernel symbol or a dash, syscall numbers are canonical
# unsigned, unknown thread states never reach the summary
# verbatim. Renumber by landing order vs READY pile, never force.
_sample498 = read("apps/glass-monitor/src/sample.cpp")
check("D378 sample parsers validate proc fields",
      "raw.size() > 8192" in _sample498
      and "isStateChar" in _sample498
      and "numeric_limits<qint64>::max() - stime" in _sample498
      and "w.size() > 128" in _sample498
      and "n > 100000" in _sample498
      and "singleLetter" in _sample498
      and "batch498" in read(
          "apps/glass-monitor/tests/sample-test.cpp"))

# --- D379 Calendar grid helpers never fabricate a calendar fact
# (backend503 Dec 24): daysInMonth invalid year/month is 0 not an
# invented 30, weekDates invalid/oversize date is a blank 7-entry
# week not the current week, dateLabel invalid/oversize date or
# format is empty (input never echoed verbatim, format never
# expanded unbounded), bounded ISO parse shared with daysBetween.
# Renumber by landing order vs READY pile, never force.
_cal503 = read("apps/glass-calendar/src/backend.cpp")
check("D379 calendar grid helpers validate invalid input",
      "parseGridDate" in _cal503
      and "date.size() > 32" in _cal503
      and "first.isValid() ? first.daysInMonth() : 0" in _cal503
      and "if (!d.isValid()) d = QDate::currentDate()" not in _cal503
      and "format.size() > 64" in _cal503
      and "gridhelpers-test.cpp" in read(
          "apps/glass-calendar/tests/run-gridhelpers-test.sh"))

# --- D380 Text samePath alias completeness (backend508):
# hard links, a symlinked parent folder over an uncreated
# file, and a dangling final symlink must all read as the
# same file, or one file opens in two tabs / Save As clobbers
# another tab. Renumber by landing order vs READY pile
# (D294 claimed by batch502/503/506), never force.
_fd508 = read("apps/glass-text/src/filedialog.h")
check("D380 text samePath hardlink/symlink-parent/dangling aliases",
      "resolvedForCompare" in _fd508
      and "st_dev" in _fd508 and "st_ino" in _fd508
      and "batch508" in read(
          "apps/glass-text/tests/file-dialog-test.cpp"))

# --- D381 reminders quick-add Feb 29 (backend batch513): a
# no-year month-name date is the next occurrence, so Feb 29
# scans to the next leap year -- never dropped as invalid in
# a non-leap year, never clamped to Feb 28 by addYears(1).
_rem513 = read("apps/glass-reminders/src/backend.cpp")
_nl513 = read("apps/glass-reminders/tests/nl-test.cpp")
check("D381 quick-add Feb 29 next leap day, no clamp/drop",
      "monthDayDate" in _rem513
      and "today.year() + 8" in _rem513
      and "d = d.addYears(1)" not in _rem513
      and '"2028-02-29"' in _nl513
      and '"Party Feb 29 2026"' in _nl513)

# --- D382 Weather move-by extreme delta cannot overflow
# (backend518 Dec 24): canMove widened to long long before
# index+delta; Q_INVOKABLE movePlaceBy bounds-checks via
# canMove before forming index+delta. Renumber by landing
# order vs READY pile, never force.
_po518 = read("apps/glass-weather/src/placeorder.cpp")
_be518 = read("apps/glass-weather/src/backend.cpp")
check("D382 weather move-by extreme delta overflow-safe",
      "static_cast<long long>(index) + delta" in _po518
      and "weatherplaces::canMove(int(m_places.size()), index, delta)" in _be518
      and "INT_MAX delta cannot move" in read("apps/glass-weather/tests/placeorder-test.cpp"))

# --- D383 Files group-by label integrity (backend batch523):
# grouping labelFor/rankFor had 0 findings mentions. Custom-tag
# case ties made the group depend on stored order and the
# case-insensitive group sort interleaved case-variant tag
# groups (headers repeated); a real "No Tags" tag merged into
# the untagged group; bidi/control/format xattr text spoofed or
# blanked the header; invalid now fabricated Today, negative
# size fabricated Zero Bytes, astral first letters filed "#".
# Renumber by landing order vs READY pile (D297 triple-claimed).
_grp523 = read("apps/glass-files/src/grouping.cpp")
_fm523 = read("apps/glass-files/src/filesmodel.cpp")
check("D383 files grouping labels cannot fabricate/merge/spoof",
      "cleanTag" in _grp523
      and "Other_Format" in _grp523
      and '" (tag)"' in _grp523
      and "Unknown Size" in _grp523
      and "!now.isValid()" in _grp523
      and "surrogateToUcs4" in _grp523
      and _fm523.count("la.compare(lb) < 0") >= 1
      and "la.compare(lb)" in _fm523
      and "batch523" in read(
          "apps/glass-files/tests/grouping-test.cpp")
      and "batch523" in read(
          "apps/glass-files/tests/grouping-model-test.cpp"))

# --- D384 Photos selection union/batch-favourites linear
# (backend batch528): GlassSelection unite/setFavourites had 0
# findings mentions; QStringList::contains/removeAll per path
# made both quadratic -- 40k-path selection/favourites froze
# Photos ~8.5 s per call on the GUI thread (Cmd+A then
# Cmd+Shift range, or batch favourite/unfavourite). Membership
# and removal go through QSet + one filter pass now, order and
# changed/unchanged counts unchanged. Renumber by landing
# order vs READY pile (D298 claimed), never force.
_sel528 = read("apps/glass-photos/src/selection.cpp")
check("D384 photos selection union/favourites not quadratic",
      _sel528.count("Batch528") >= 2
      and "QSet<QString> seen(out.begin(), out.end())" in _sel528
      and "QSet<QString> removing" in _sel528
      and "out.contains(p)" not in _sel528
      and "result.favourites.contains(p)" not in _sel528
      and "result.favourites.removeAll(p)" not in _sel528
      and "batch528" in read(
          "apps/glass-photos/tests/selection-test.cpp"))

# --- D385 stale Team8Controls deleted, no register/swap trap
# (frontend532 Dec 24, testing529 F1): all four Team8 controls
# shipped as canonical glass-ui GlassToggle/GlassSlider/
# GlassSegmented/GlassChevron (formerly Team8*, polish8) with
# every fix since; the docs copy had 0 call sites yet
# DESIGN_ALIGNMENT_ALL still told the coordinator to register
# and swap to it, reverting those fixes. Renumber by landing
# order vs READY D298/D299 pile, never force.
_design532 = read("docs/DESIGN_ALIGNMENT_ALL.md")
_cmake532 = read("apps/glass-ui/CMakeLists.txt")
_settings532 = read("docs/SETTINGS_ALIGNMENT.md")
check("D385 Team8Controls deleted, Glass controls canonical",
      not (ROOT / "docs/team8/Team8Controls.qml").exists()
      and "GlassSlider\u2192Team8Controls" not in _design532
      and "GlassToggle\u2192Team8Controls" not in _design532
      and "GlassSegmented\u2192Team8Controls" not in _design532
      and "`Team8Controls.qml` \u2192 `apps/glass-ui/qml/`" not in _design532
      and "deleted frontend532" in _design532
      and "Swap 68 toggles" not in _settings532
      and "Register Team8Motion/Team8Controls" not in _settings532
      and all(f"qml/{n}.qml" in _cmake532 for n in
              ("GlassToggle", "GlassSlider", "GlassSegmented",
               "GlassChevron"))
      and "formerly Team8Slider" in read("apps/glass-ui/qml/GlassSlider.qml"))

# --- D386 Music playlist resolution linear (backend533
# Dec 24): playlistTracks resolves through the path->rows
# index in playlisttracks.h, never the paths x tracks nested
# scan that froze the GUI thread at library/playlist caps.
# Renumber by landing order vs READY pile (D299 claimed by
# frontend527/backend528/security531), never force.
_pl533 = read("apps/glass-music/src/playlisttracks.h")
_be533 = read("apps/glass-music/src/backend.cpp")
check("D386 playlist resolution linear, semantics pinned",
      "QHash<QString, QVariantList> byPath" in _pl533
      and "out += byPath.value(path)" in _pl533
      and "PlaylistTracks::resolve(m_playlists, m_tracks, name)"
          in _be533
      and "tests/playlisttracks-test.cpp" in _pl533)

# --- D387 Podcasts feed parsing (backend538 Dec 24): Atom link
# rel honoured (alternate=page, enclosure=audio, self ignored),
# relative episode URLs resolved against the feed URL and
# non-http(s) dropped, channel/feed title only, published over
# updated. Renumber by landing order vs READY pile (D300 claimed
# frontend532/backend533, D301 security536), never force.
_fp538 = read("apps/glass-podcasts/src/feedparse.h")
_be538 = read("apps/glass-podcasts/src/backend.cpp")
check("D387 podcasts feedparse rel/resolve/title/date pinned",
      'rel == QStringLiteral("alternate")' in _fp538
      and 'rel == QStringLiteral("enclosure")' in _fp538
      and "base.resolved(QUrl(trimmed))" in _fp538
      and 'parent == QStringLiteral("channel")' in _fp538
      and "FeedParse::parse(" in _be538
      and "tests/feedparse-test.cpp" in _fp538)

# --- D388 WelcomeHello keyboard/RM/entered/small/AT/material
# (frontend batch542, testing539 F1-F9): Tab was swallowed by
# the full-screen key handler (appearance unreachable by
# keyboard), RM mid-fade stranded hello half-invisible, cycle/
# reveal ran before entered, fixed column pushed Get Started
# off small screens, selected appearance + hello word missing
# from AT, content clicks permanently skipped, veil ignored
# Tinted/RT/IC, markup/empty hellos unguarded, Light broken-
# wallpaper bg near-black. Renumber by landing order vs READY
# D300-D302 pile, never force.
_wel542 = read("shell/qml/WelcomeHello.qml")
check("D388 WelcomeHello Tab/RM/entered/fit/AT/veil guards",
      "batch542" in _wel542
      and "lightPill.forceActiveFocus()" in _wel542
      and _wel542.count("activeFocusOnTab: true") >= 3
      and "event.accepted = true\n        }" not in _wel542
      and "onReduceMotionChanged" in _wel542
      and _wel542.count("!win.entered || !win.visible") >= 2
      and "fitScale" in _wel542
      and _wel542.count("Accessible.checkable: true") >= 2
      and "Accessible.name: helloText.text" in _wel542
      and "insideContent" in _wel542
      and "Theme.tintT" in _wel542
      and "Text.PlainText" in _wel542
      and "win.hellos.length === 0" in _wel542
      and 'Theme.light ? "#f5f5f7"' in _wel542)

# --- D389 About os-release quoting (backend batch543): the inline
# parser only stripped double quotes, so spec-legal ID='glassos'
# never matched and About claimed a dev host on Vision OS itself;
# double-quote backslash escapes showed literally. Parser extracted
# to osrelease.h (parseOsRelease). Renumber by landing order vs
# READY pile (D300-D302 claimed), never force.
_osr543 = read("apps/glass-about/src/osrelease.h")
_about543 = read("apps/glass-about/src/backend.cpp")
check("D389 os-release single/double quoting parsed, ID match honest",
      "parseOsRelease" in _osr543
      and "parseOsRelease(readFile" in _about543
      and "batch543" in read(
          "apps/glass-about/tests/osrelease-test.cpp"))

# --- D390 Store home toggle never reads OFF while host grants it
# (backend548 Dec 24): effectiveState tracks home/host separately,
# home = home||host, unknown keys read OFF. Renumber by landing
# order vs READY pile D194-D303 claims, never force.
_perm548 = read("apps/glass-store/src/permedit.h")
check("D390 store permedit home/host tracked separately",
      "bool homeState = false, tildeState = false" in _perm548
      and "|| homeSlashState || hostState" in _perm548
      and "if (!isToggleKey(key)) return false" in _perm548
      and "batch548" in read("apps/glass-store/tests/permedit_test.cpp"))

# --- D391 Translate online-response segments (backend batch553):
# parseOnlineResponse silently skipped null/empty/non-array
# segments and non-string segment text, joining the survivors
# into a partial translation presented as complete. Every
# segment must carry string text now; a malformed segment (or a
# non-string, non-null detected language) refuses the reply.
# Renumber by landing order vs READY D194-D304 pile, never force.
_lang553 = read("apps/glass-translate/src/languages.cpp")
check("D391 translate malformed segment refused, no partial result",
      "!seg.toArray().at(0).isString()" in _lang553
      and "return unreadable();" in _lang553
      and "batch553" in _lang553
      and "batch553" in read(
          "apps/glass-translate/tests/translate-test.cpp"))

# --- D392 installer-root env overrides harness-gated
# (security batch556): GLASS_INSTALLER_BIN/_RUNTIME/
# _LAUNCH_GRACE (and _CMDLINE) were honoured unconditionally
# by the root polkit wrapper -- leaked/manager env could
# bypass the live-only guard with a planted cmdline file and
# point root at a user-writable binary, despite comments
# claiming the overrides are harness-only. Unset unless
# GLASS_INSTALLER_TEST_HARNESS=1, grace bounded, harness vars
# never forwarded to the root Qt child. Renumber by landing
# order vs READY pile, never force.
_inst556 = read("profile/airootfs/usr/local/bin/glass-installer-root")
check("D392 installer-root GLASS_INSTALLER_* harness-gated",
      'if [[ "${GLASS_INSTALLER_TEST_HARNESS:-}" != "1" ]]' in _inst556
      and "unset GLASS_INSTALLER_CMDLINE GLASS_INSTALLER_RUNTIME" in _inst556
      and "GLASS_INSTALLER_BIN GLASS_INSTALLER_LAUNCH_GRACE" in _inst556
      and "batch556" in _inst556
      and 'sleep "$launch_grace"' in _inst556
      and "GLASS_INSTALLER_MANIFEST_URL" in _inst556
      and "leaked GLASS_INSTALLER_* ignored without harness" in read(
          "apps/glass-installer/tests/launch-test.sh"))

# --- D393 Mirroring battery D-Bus read (backend batch558):
# fetchBattery called charge() as a method on service
# org.kde.kdeconnect.daemon; the daemon's bus name is
# org.kde.kdeconnect and charge/isCharging are properties of
# org.kde.kdeconnect.device.battery, so battery stayed -1 and
# charging false forever. One async Properties.GetAll now
# reads both. Renumber by landing order vs READY D194-D306
# pile, never force.
_mir558 = read("apps/glass-mirror/src/backend.cpp")
check("D393 mirror battery via Properties.GetAll on real service",
      'QStringLiteral("org.kde.kdeconnect"),' in _mir558
      and '"org.kde.kdeconnect.daemon"),' not in _mir558
      and "org.freedesktop.DBus.Properties" in _mir558
      and 'QStringLiteral("isCharging")' in _mir558
      and "batch558" in _mir558
      and "batch558" in read(
          "apps/glass-mirror/tests/mirror-test.py"))

# --- D394 Weather alert pending mark never persisted
# (backend563 Dec 24): notifyNewAlerts kept in-flight ids in the
# persisted m_notifiedAlerts, so a save() during delivery (e.g.
# a sibling alert succeeding) wrote a tentative mark to
# places.json; delivery failure unmarked memory only, and the
# severe alert was suppressed for 14 days after restart.
# In-flight ids now live in m_pendingAlerts, recorded into
# m_notifiedAlerts only on delivery success.
# Renumber by landing order vs READY pile through D307, never force.
_weather563 = read("apps/glass-weather/src/backend.cpp")
_weather563h = read("apps/glass-weather/src/backend.h")
check("D394 weather pending alert mark not persisted",
      "QSet<QString> m_pendingAlerts;" in _weather563h
      and "m_pendingAlerts.insert(id);" in _weather563
      and "m_pendingAlerts.contains(id)" in _weather563
      and "m_notifiedAlerts[id] = QDateTime::currentSecsSinceEpoch();"
          in _weather563
      and _weather563.count("m_pendingAlerts.remove(id);") == 3)

# --- D395 Text tableConvert escaped-pipe round trip
# (backend568 Dec 24): the Markdown branch split rows on every
# '|', so a cell pipe the converter itself had escaped tore
# the cell in two on the way back to TSV. Rows now split on
# unescaped pipes only (markdownCells) and generation escapes
# backslash before pipe.
# Renumber by landing order vs READY pile through D309, never force.
_depth2_568 = read("apps/glass-text/src/depth2.h")
check("D395 tableConvert escaped pipe round-trips",
      "markdownCells" in _depth2_568
      and "backslashes % 2 == 0" in _depth2_568)

# --- D396 greeter-watchdog env overrides harness-only
# (security batch571): root glass-greeter-watchdog honours
# GLASS_WD_STATE/_CONF/_TTY/_LOG/_NOW/_SDDM_AGE_SEC only
# under GLASS_WD_TEST_HARNESS=1 and only under a temp root;
# production always uses the real paths/clock.
_wd396 = read("shell/data/systemd/glass-greeter-watchdog")
check("D396 greeter watchdog env harness-gated temp-only",
      'GLASS_WD_TEST_HARNESS' in _wd396
      and "unset GLASS_WD_STATE GLASS_WD_CONF GLASS_WD_TTY" in _wd396
      and "GLASS_WD_LOG GLASS_WD_NOW GLASS_WD_SDDM_AGE_SEC" in _wd396
      and "wd_tmp_path" in _wd396
      and "/tmp/*|/var/tmp/*|/dev/shm/*" in _wd396)

# --- D397 panel clock-step refresh (backend573 Dec 24):
# slice timestamps are wall-clock epoch ms; a backwards clock
# step (NTP/RTC) left them in the future, so isStale read
# fresh, onDemandDue coalesced panel-open refresh away, and
# failure backoff armed into the future -- panels showed stale
# Wi-Fi/Bluetooth/volume for the whole skew. Future stamps now
# count as stale/due and re-stamp on the new clock.
# Renumber by landing order vs READY pile, never force.
_panel573 = read("shell/src/paneldata.h")
check("D397 panel future timestamps refresh after clock step",
      "nowMs < updatedAtMs" in _panel573
      and "nowMs < lastTryMs" in _panel573
      and "lastTryMs <= nowMs" in _panel573)

# --- D398 Photos places dateline wrap (backend578 Dec 24):
# groupPlaces grid cells touching +180/-180 split one place
# (Fiji/Tonga/Chukotka neighbours metres apart) into two,
# and +180 vs -180 spellings of the same meridian split too.
# Easternmost cell folds into westernmost, centroid unwraps
# across the seam. Renumber by landing order vs READY pile,
# never force.
_places578 = read("apps/glass-photos/src/places.cpp")
check("D398 Photos places wrap at the dateline",
      "eastCell" in _places578
      and "lonCell = westCell" in _places578
      and "unwrapped" in _places578)

# --- D399 duplicates scan alias identity (backend583): the
# same file via symlink / symlinked folder / ./ ../ spelling
# is one photo, never a duplicate group whose merge would
# trash the only real copy; canonical path is the identity.
_dup583 = read("apps/glass-photos/src/duplicates.cpp")
check("D399 duplicates scan canonical-alias dedupe",
      "canonicalFilePath()" in _dup583
      and "seenKeys" in _dup583
      and "Hardlinks keep distinct canonical paths" in _dup583)

# --- D400 ACL parser structural validity (backend588): a
# structurally broken posix_acl xattr (duplicate/missing base
# entries, mask without named or named without mask, duplicate
# named ids) parses invalid, never as editable Get Info rows
# whose every edit then fails; same structureValid as
# serialize/edit.
_perm588 = read("apps/glass-files/src/permissions.cpp")
check("D400 ACL parser rejects structurally broken xattr",
      "bool structureValid(const Acl& acl);" in _perm588
      and "if (!structureValid(acl)) return Acl();" in _perm588
      and "shown as editable rows" in _perm588)

# --- D401 resident socket read never wedges GUI thread
# (security batch591): common/glassresident.h accept handler
# ran a blocking read-to-EOF on the GUI thread bounded only
# by byte count -- one silent/slow-drip client froze any of
# the 38 resident apps forever. Non-blocking per-client
# notifier + 1 s deadline now; only EOF payload shows
# windows, timed-out partial discarded. Renumber by landing
# order vs READY pile (D194-D313 claimed), never force.
_res591 = read("common/glassresident.h")
check("D401 resident socket read non-blocking with deadline",
      "O_NONBLOCK" in _res591
      and "state->timer->start(1000)" in _res591
      and "finish(false)" in _res591
      and "batch591" in _res591
      and "while (data.size() < 65536" not in _res591
      and "batch591" in read(
          "common/tests/resident-read-test.cpp"))



# === Pile guards D402-D774 (landing 2026-12-26) ===
# batch311 guard
# --- (renumbered, batch311) monitor CSV export planted-link write-through
# (security batch311): exportCsv chose the predictable
# activity-monitor-<timestamp>.csv name with QFileInfo::exists,
# which follows symlinks — a planted dangling link read as free
# and WriteOnly wrote the CSV through it, creating its target
# outside Documents. NewOnly claims the name atomically now.
# Renumber by landing order vs READY pile (claims through
# D246), never force.
_mon311 = read("apps/glass-monitor/src/backend.cpp")
check("D402 monitor exportCsv NewOnly, no link write-through",
      "QIODevice::NewOnly" in _mon311
      and "activity-monitor-" in _mon311
      and "for (int i = 2; QFileInfo::exists(path); ++i)"
          not in _mon311
      and "batch311" in read(
          "apps/glass-monitor/tests/exportlink-test.cpp"))

# batch316 guard
# --- (renumbered, batch316) terminal transcript export planted-link write-through
# (security batch316): saveTranscript chose the predictable
# Documents/<tab-title>.log name with QFileInfo::exists, which
# follows symlinks — a planted dangling link read as free and
# WriteOnly wrote the transcript through it, creating its
# target outside Documents. NewOnly claims the name atomically
# now. Renumber by landing order vs READY pile (claims through
# D247), never force.
_term316 = read("apps/glass-terminal/src/backend.cpp")
check("D403 terminal saveTranscript NewOnly, no link write-through",
      "QIODevice::NewOnly" in _term316
      and "saveTranscript" in _term316
      and "for (int i = 2; QFileInfo::exists(path); ++i)"
          not in _term316
      and "batch316" in read(
          "apps/glass-terminal/tests/termlink-test.cpp"))

# batch321 guard
# --- (renumbered, batch321) calendar .ics export dangling-symlink name skip
# (security batch321 icslink): exportIcs NewOnly rightly refused
# a planted dangling symlink at the export name, but exists()
# follows the link and read it as free, so the export failed
# outright instead of taking the next name. Skip exists() OR
# isSymLink() names; target never created. Renumber by landing
# order vs READY pile, never force.
_cal321 = read("apps/glass-calendar/src/backend.cpp")
check("D404 calendar ics export skips dangling-symlink names",
      "batch321 icslink" in _cal321
      and "taken.exists() || taken.isSymLink()" in _cal321
      and "batch321" in read(
          "apps/glass-calendar/tests/ics-test.cpp"))

# batch322 guard
# --- (renumbered, batch322) Weather DetailCard grammar (frontend322, testing319):
# grid arrows/Home/End/type-ahead, Space fires on release, held
# Space/Return latch, Enter opens, hover/press brighten +
# pointing hand, click takes mouse focus, double-click opens
# once, empty/ancestor _live gate, truncated tooltip, narrow
# margins drop, ring Theme.focusRing + keyboardNavigation only.
# Renumber by landing order vs READY pile, never force.
_card322 = read("apps/glass-weather/qml/Main.qml")
check("D405 Weather DetailCard grid/ancestor grammar",
      "readonly property bool isDetailCard: true" in _card322
      and "activeFocusOnTab: card._live" in _card322
      and "function _typeAhead" in _card322
      and "card._spaceHeld" in _card322
      and "case Qt.Key_Enter:" in _card322
      and "Qt.PointingHandCursor" in _card322
      and "Theme.noteMouseFocus()" in _card322
      and "card._lastMouseOpen" in _card322
      and "readonly property bool _live: card.enabled" in _card322
      and "labelText.truncated || valueText.truncated" in _card322
      and "card._sideMargin" in _card322
      and "Accessible.focusable: card._live" in _card322
      and "? Theme.focusRing" in _card322
      and 'border.color: card.activeFocus ? "white"' not in _card322)

# batch326 guard
# --- (renumbered, batch326) Notes sync attachment copy bounded (security
# batch326): copyAttachments/atomicCopyFile/fileHash must refuse
# non-regular or oversize sync-folder entries (FIFO symlink
# blocks sync, /dev/zero never ends) instead of opening them.
_notes250 = read("apps/glass-notes/src/backend.cpp")
check("D406 Notes sync attachment copy regular-file bounded",
      "bool syncAttachmentOk" in _notes250
      and "info.isFile() && info.size() <= kMaxStoredAttachmentBytes"
          in _notes250
      and "if (!syncAttachmentOk(src)) return false;" in _notes250
      and "if (!syncAttachmentOk(path)) return QString();"
          in _notes250
      and "total > kMaxStoredAttachmentBytes" in _notes250)

# batch327 guard
# --- (renumbered, batch327) TagChips keyboard/mouse/suggestion grammar
# (frontend327 Dec 23, testing324 F1-F5): add field in Tab order
# with Accessible name, flow arrows + type-ahead, Space fires on
# release with auto-repeat guard, focus hand-off after removal,
# pointing-hand cursors, suggestion pick clears via root (no
# delegate-scope tagInput), suggestions stay up while focus is
# inside TagChips, suggestion colour on dot not text, empty tag
# inert, ancestor visible/enabled walk, ring gated on
# keyboardNavigation. Renumber by landing order vs READY pile
# (D250 claimed twice), never force.
_notes327 = read("apps/glass-notes/qml/Main.qml")
check("D407 TagChips grammar (testing324 F1-F5)",
      "tagChips._clearInput()" in _notes327
      and 'Accessible.name: qsTr("Add tag")' in _notes327
      and "activeFocusOnTab: tagChips._inputLive" in _notes327
      and "_chainLive" in _notes327
      and "_spaceArmed" in _notes327
      and "event.isAutoRepeat" in _notes327
      and "_typeAhead" in _notes327
      and "_pendingIndex" in _notes327
      and "Qt.PointingHandCursor" in _notes327
      and "_suggFocus" in _notes327
      and "visible: tChip.modelData.length > 0" in _notes327)

# batch328 guard
# --- (renumbered, batch328) clock stored alarm enabled coercion (backend328):
# QVariant::toBool read enabled "true"/1/"1"/2 as on in the app
# while glass-alarmd's strict QJsonValue::toBool read it off and
# never rang with Clock closed. Only a real bool true is on:
# normalizeStoredAlarms on load + strict dueAlarmIds. Renumber
# by landing order vs READY pile (claims through D250).
_clock328 = read("apps/glass-clock/src/alarmstore.h")
_clock328b = read("apps/glass-clock/src/backend.cpp")
check("D408 clock stored enabled strict-bool, app agrees with daemon",
      "alarmEnabledValue" in _clock328
      and "normalizeStoredAlarms" in _clock328
      and "alarmEnabledValue(m.value(QStringLiteral(\"enabled\")))" in _clock328
      and "GlassAlarm::normalizeStoredAlarms(" in _clock328b
      and "backend328" in read("apps/glass-clock/tests/alarm-due-test.cpp"))

# batch331 guard
# --- (renumbered, batch331) Mirror child-process trust (security batch331):
# GLASS_MIRROR_KDECONNECT_CLI / GLASS_MIRROR_CONFIG_DIR were
# honoured ungated (planted env ran an arbitrary executable on
# open, redirected per-device config writes) and kdeconnect-cli
# / scrcpy / systemctl children inherited loader/Qt/shell hook
# env. Hooks now need GLASS_MIRROR_TEST_HARNESS=1 + canonical
# temp path; every child runs scrubbedEnvironment(). Renumber
# by landing order vs READY pile, never force.
_mir331 = read("apps/glass-mirror/src/backend.cpp")
check("D409 mirror fixture hooks gated, children scrubbed",
      "GLASS_MIRROR_TEST_HARNESS" in _mir331
      and _mir331.count("scrubbedEnvironment()") >= 4
      and "QProcess::startDetached(scrcpy" not in _mir331
      and "batch331" in read(
          "apps/glass-mirror/tests/mirrorcli-test.cpp"))

# batch332 guard
# --- (renumbered, batch332) Photos SearchPill keyboard/mouse/hidden grammar
# (frontend332 Dec 23, testing329 F1-F5): Tab + Cmd/Ctrl+F reach
# search, Esc clears then blurs, clear fires on key release (held
# Space cannot type into the cleared query), icon zone focuses,
# hover paint + pointing-hand clear, right-click real edit menu,
# ancestor hide/disable releases focus + fades ink, narrow widths
# collapse icon/clear, rings gated on keyboardNavigation, no
# newlines. Renumber by landing order vs READY pile, never force.
_sp332 = read("apps/glass-photos/qml/Main.qml")
check("D410 SearchPill tab/find/esc/release-clear/edit-menu/live-walk",
      "activeFocusOnTab: pill._live" in _sp332
      and 'sequence: "Ctrl+F"' in _sp332
      and 'sequence: "Meta+F"' in _sp332
      and "Keys.onEscapePressed" in _sp332
      and "property bool _keyHeld" in _sp332
      and "event.isAutoRepeat" in _sp332
      and "cursorShape: Qt.PointingHandCursor" in _sp332
      and 'qsTr("Select All")' in _sp332
      and "function _refreshLive()" in _sp332
      and "Theme.keyboardNavigation" in _sp332
      and "replace(/[\\r\\n]+/g" in _sp332)

# batch333 guard
# --- (renumbered, batch333) Maps stored pins load normalization (backend
# batch333): load() coerced drifted pins.json entries with
# toString()/toDouble(), inventing empty-name 0,0 pins and
# keeping out-of-range coordinates validate() would refuse,
# then save() persisted them canonically. Only object entries
# with a non-empty string name and finite in-range JSON-number
# coordinates load, capped at 10000 (sidebar Repeater).
# Renumber by landing order vs READY D194-D251 pile, never force.
_maps333 = read("apps/glass-maps/src/backend.cpp")
check("D411 Maps stored pins load strict, no invented 0,0 pins",
      "kMaxStoredPins = 10000" in _maps333
      and "!lat.isDouble() || !lon.isDouble()" in _maps333
      and "std::isfinite(la)" in _maps333
      and "name.toString().trimmed().isEmpty()" in _maps333
      and "batch333" in read(
          "apps/glass-maps/tests/pinload-test.cpp"))

# batch336 guard
# --- (renumbered, batch336) Text exportPdf symlink write-through + markdown
# local-image embed (security336 Dec 23): QPdfWriter(path)
# truncated through a planted symlink at the Save-dialog
# destination, and QTextDocument loadResource embedded local
# image files named by an untrusted .md into the PDF/printout.
# Export builds in a temp file and rename(2)s over the chosen
# name (QSaveFile follows links too — probe-verified), and
# export/print documents load no external resources. Renumber
# by landing order vs READY pile, never force.
_text336 = read("apps/glass-text/src/backend.cpp")
check("D412 text exportPdf atomic, no symlink write-through or image embed",
      "QPdfWriter writer(&out)" in _text336
      and "std::rename(tempPath" in _text336
      and "QPdfWriter writer(full)" not in _text336
      and "class ExportDocument : public QTextDocument" in _text336
      and _text336.count("ExportDocument doc") == 3
      and "batch336" in read(
          "apps/glass-text/tests/exportpdf-test.cpp"))

# batch337 guard
# --- (renumbered, batch337) About TreeRow keyboard/mouse/off-state grammar
# (frontend337 Dec 23, testing334 F1-F5): roving Up/Down/Home/
# End + type-ahead, Right-descend/Left-ascend, Space/Return
# fire on release with repeat guard, hand cursors, pressed
# gated on containsMouse, noteMouseFocus, chevron focuses row,
# empty label inert, truncated-label tooltip, ancestor
# visible/enabled walk gating focus/ink/AT, focus release on
# collapse/hide without activeFocusOnTab warning, selected
# hover/press accent step, ring gated keyboardNavigation.
# Renumber by landing order vs READY D194-D252 pile, never force.
_about337 = read("apps/glass-about/qml/Main.qml")
check("D413 About TreeRow roving/type-ahead/release-fire/off-state",
      "function _typeAhead" in _about337
      and "Qt.Key_Home" in _about337 and "Qt.Key_End" in _about337
      and "property bool _keyHeld" in _about337
      and "Keys.onReleased" in _about337
      and "event.isAutoRepeat" in _about337
      and _about337.count("Qt.PointingHandCursor") >= 2
      and "trArea.pressed" in _about337
      and "&& trArea.containsMouse" in _about337
      and _about337.count("Theme.noteMouseFocus()") >= 2
      and "function _refreshLive" in _about337
      and "Accessible.focusable: tr._usable" in _about337
      and "activeFocusOnTab: tr._tabFlag" in _about337
      and "labelText.truncated" in _about337
      and "Qt.darker(Theme.accent, 1.12)" in _about337
      and "Theme.keyboardNavigation" in _about337
      and "Theme.focusRingWidth" in _about337
      and "Theme.disabledFill" in _about337)

# batch338 guard
# --- (renumbered, batch338) Browser stored bookmarks/history load normalisation
# (backend338): drifted JSON rows (non-object, blank/wrong-typed
# url, duplicate ids) must not load as blank rows, history keeps
# the 200 cap on load and intake, bookmarks capped. Renumber by
# landing order vs READY D194-D252 pile, never force.
_browser338 = read("apps/glass-browser/src/backend.cpp")
check("D414 browser stored load normalises bookmarks/history",
      "loadBookmarks()" in _browser338
      and "loadHistory()" in _browser338
      and "kMaxHistory = 200" in _browser338
      and "kMaxBookmarks = 10000" in _browser338
      and "storedId(obj, seen)" in _browser338
      and "batch338" in read(
          "apps/glass-browser/tests/storedload-test.cpp"))

# batch341 guard
# --- (renumbered, batch341) Settings exportSettings fixed-path symlink/FIFO
# (security batch341): the fixed Documents export name was
# written with Truncate, so a planted symlink's target was
# overwritten with the settings dump (dangling link created
# its target) and a FIFO blocked in open(). Non-regular names
# refuse honestly, link left in place; regular exports write
# atomically via size-checked QSaveFile. Renumber by landing
# order vs READY pile (D194-D252 claimed), never force.
_sb341 = read("apps/glass-settings/src/settingsbackend.cpp")
_exp341 = _sb341.split("void SettingsBackend::exportSettings() {", 1)[1] \
    .split("QString SettingsBackend::serialNumber()", 1)[0]
check("D415 settings export refuses symlink/FIFO, QSaveFile write",
      "existing.isSymLink()" in _exp341
      and "existing.exists() && !existing.isFile()" in _exp341
      and "that name is not a" in _exp341
      and "QSaveFile f(path);" in _exp341
      and "f.write(bytes) != bytes.size()" in _exp341
      and "writeTextFile(path, out, error)" not in _exp341
      and "batch341" in read(
          "apps/glass-settings/tests/export-settings-test.cpp"))

# batch342 guard
# --- (renumbered, batch342) GlassNavButtons press/focus grammar (frontend342
# Dec 23): chevrons no longer ride GlassIconButton (Space/Return
# fired on key-down + auto-repeat walked history, drag-off kept
# pressed paint, disable/hide under focus stranded invisible
# focus that still fired, blank label = unnamed button). Local
# NavChevron: fire once on key-up, Esc cancels, drag-off
# un-highlights, focus to usable sibling or release, blank
# label falls back. Renumber by landing order vs READY pile
# (D194-D253), never force.
_nav342 = read("apps/glass-ui/qml/GlassNavButtons.qml")
check("D416 nav chevrons key-up fire, no stranded focus",
      "component NavChevron" in _nav342
      and "\n    GlassIconButton {" not in _nav342
      and "area.pressed && area.containsMouse" in _nav342
      and "event.isAutoRepeat" in _nav342
      and "Keys.onReleased" in _nav342
      and "Qt.Key_Escape" in _nav342
      and "s._computeLive()" in _nav342
      and "Accessible.focusable: btn._live" in _nav342  # batch1172
      and "btn.label.trim()" in _nav342)

# batch343 guard
# --- (renumbered, batch343) calculator stored tape/memory/ans load (backend
# batch343): constructor loaded tape JSON raw (non-object/blank/
# wrong-typed rows became blank " = " entries, 60-cap ignored on
# load) and memory/ans via toDouble (stored "inf" poisoned memory,
# junk ans invented ans=0), then save() persisted it canonically.
# Normalized on load now; non-finite memory intake refused.
# Renumber by landing order vs READY D194-D253 pile, never force.
_calc343 = read("apps/glass-calculator/src/backend.cpp")
check("D417 calculator stored tape/memory/ans normalized on load",
      "storedFinite" in _calc343
      and "kMaxTape = 60" in _calc343
      and "m_entries.size() >= kMaxTape" in _calc343
      and 'st.value(QStringLiteral("memory"), 0.0).toDouble()' not in _calc343
      and "batch343" in read(
          "apps/glass-calculator/tests/storedtape-test.cpp"))

# batch346 guard
# --- (renumbered, batch346) Store AppStream catalog read bounds (security
# batch346): readMaybeGzip must judge regular-file before
# open (FIFO catalog blocks, device symlink reports size 0)
# and read bounded, never readAll() past the catalog cap.
_appstream255 = read("apps/glass-store/src/appstream.cpp")
check("D418 store catalog regular-file gate, bounded read",
      "QFileInfo(path).isFile()" in _appstream255
      and "f.read(kMaxFileBytes * 2 + 1)" in _appstream255
      and "f.readAll()" not in _appstream255)

# batch347 guard
# --- (renumbered, batch347) Mirror DeviceRow grammar (frontend347, testing344):
# roving/type-ahead keyboard, release-fire, gated focus ring,
# null/empty rows inert, ancestor hide/disable releases focus,
# AT press + battery name, no pre-painted selection.
_mirror256 = read("apps/glass-mirror/qml/Main.qml")
check("D419 Mirror DeviceRow keyboard/AT/state grammar",
      "isDeviceRow" in _mirror256
      and "_typeAhead" in _mirror256
      and "Qt.Key_Enter" in _mirror256
      and "event.isAutoRepeat" in _mirror256
      and "Theme.focusRingWidth" in _mirror256
      and "Theme.sidebarSelectionHover" in _mirror256
      and "Qt.PointingHandCursor" in _mirror256
      and "_computeLive" in _mirror256
      and "Accessible.onPressAction: row.select()" in _mirror256
      and "Accessible.focusable: row._usable" in _mirror256
      and "win.selectedId === row.device.id" in _mirror256
      and "Keys.onSpacePressed" not in _mirror256)

# batch348 guard
# --- (renumbered, batch348) weather stored places load normalization
# (backend batch348): load() handed raw places.json to QML/fetch —
# string/null/out-of-range lat/lon invented places, QVariant
# toBool coerced pinned:"true"/isCurrentLocation:1, duplicates and
# unbounded lists/snapshots survived, drifted notifiedAlerts
# suppressed alerts forever. normalizeStoredPlaces +
# normalizeNotifiedAlerts now gate load; addResolved caps intake.
# Renumber by landing order vs READY D194-D256 pile, never force.
_wx348 = read("apps/glass-weather/src/backend.cpp")
_wx348p = read("apps/glass-weather/src/placeorder.cpp")
check("D420 weather stored places normalized on load",
      "weatherplaces::normalizeStoredPlaces(arr, m_selected)" in _wx348
      and "weatherplaces::normalizeNotifiedAlerts(" in _wx348
      and "o.toVariantMap()" not in _wx348
      and "kMaxStoredPlaces" in _wx348
      and "normalizeStoredPlaces" in _wx348p
      and "batch348" in read(
          "apps/glass-weather/tests/storedplaces-test.cpp"))

# batch351 guard
# --- (renumbered, batch351) Maps pin coordinate validation (security batch351):
# QML parseFloat("") is NaN and NaN fails every range comparison,
# so addPin/updatePin accepted it (saved as JSON null, reloaded
# as 0,0); load() readAll()ed any pins.json path unchecked
# (FIFO blocks, device streams) and kept out-of-range/wrong-type
# entries. Finite checks + regular-file bounded load + entry
# filtering now. Renumber by landing order vs READY pile.
_maps351 = read("apps/glass-maps/src/backend.cpp")
check("D421 maps pin NaN/range validation + bounded pins load",
      "std::isfinite(lat)" in _maps351
      and "std::isfinite(lon)" in _maps351
      and "kMaxPinsBytes" in _maps351
      and "QFileInfo(path).isFile()" in _maps351
      and "lat.isDouble()" in _maps351
      and "f.readAll()" not in _maps351
      and "batch351" in read(
          "apps/glass-maps/tests/pinvalidation-test.cpp"))

# batch352 guard
# --- (renumbered, batch352) Files DropRow grammar (frontend352, testing349):
# roving/type-ahead keyboard, release-fire, gated focus ring
# (no constant hairline), empty rows inert, ancestor
# hide/disable gates AT/drop, selected hover, mixed drop
# promises copy+move, dest spoken.
_sidebar194 = read("apps/glass-files/qml/Sidebar.qml")
check("D422 Files DropRow keyboard/mouse/AT/drop grammar",
      "isDropRow" in _sidebar194
      and "_typeAhead" in _sidebar194
      and "Keys.onEnterPressed" in _sidebar194  # merged form (was Qt.Key_Enter)
      and "event.isAutoRepeat" in _sidebar194
      and "Theme.focusRingWidth" in _sidebar194
      and "Theme.sidebarSelectionHover" in _sidebar194
      and "Theme.disabledGlyph" in _sidebar194
      and "_computeLive" in _sidebar194
      and "Qt.CopyAction | Qt.MoveAction" in _sidebar194
      and "Accessible.description: dropRow.dest" in _sidebar194
      and "Accessible.focusable: dropRow._usable" in _sidebar194
      and "Accessible.onPressAction: dropRow.activate()"
          in _sidebar194)

# batch353 guard
# --- (renumbered, batch353) code stored recent load validation (backend
# batch353): drifted recent.json entries (123/null/true/[]/{})
# invented blank Recent rows via toString(), duplicates
# shadowed, the 12-entry remember() cap was ignored on load,
# and a FIFO/device store blocked/streamed readAll(). Load
# keeps only distinct non-empty path strings, capped, from a
# regular bounded file. Renumber by landing order vs READY
# D194-D257 pile, never force.
_code353 = read("apps/glass-code/src/backend.cpp")
check("D423 code stored recent load keeps only real capped paths",
      "normalizeStoredRecent" in _code353
      and "kMaxStoredRecent = 12" in _code353
      and "if (!v.isString()) continue;" in _code353
      and "out.contains(path)" in _code353
      and "fi.size() > kMaxStoredRecentBytes" in _code353
      and "m_recent << v.toString()" not in _code353
      and "batch353" in read(
          "apps/glass-code/tests/storedrecent-test.cpp"))

# batch356 guard
# --- (renumbered, batch356) Code runBuffer unpredictable temp file
# (security batch356): fixed run-buffer.py/.js QFile WriteOnly
# followed planted symlinks and blocked on a FIFO. Renumber by
# landing order vs READY pile, never force.
_code356 = read("apps/glass-code/src/backend.cpp")
check("D424 code runBuffer QTemporaryFile, no fixed run-buffer path",
      "QTemporaryFile f(dir + QStringLiteral(\"/run-buffer-XXXXXX.\")" in _code356
      and '/run-buffer.")' not in _code356
      and "f.write(bytes) != bytes.size()" in _code356
      and "batch356" in read("apps/glass-code/tests/runbuffer-test.cpp"))

# batch367 guard
# --- (renumbered, batch367) PassField digits/AT/focus grammar (frontend367,
# testing364 F1-F7): Screen Time passcode fields are Tabbable,
# digits-only enforced, AT-named, inert when hidden/disabled/
# empty-label, GlassTextField paint, Return -> primary.
# Renumber by landing order vs READY pile, never force.
_pf367 = read("apps/glass-settings/qml/Team1SystemPane.qml")
check("D425 PassField tabbable digits-only AT-named inert-hidden",
      "activeFocusOnTab: pf._live" in _pf367
      and "regularExpression: /^[0-9]{0,8}$/" in _pf367
      and 'replace(/[^0-9]/g, "")' in _pf367
      and "Accessible.name: pf.label" in _pf367
      and "Accessible.focusable: pf._live" in _pf367
      and "_ancestorsVisible" in _pf367
      and "Theme.disabledCapsule" in _pf367
      and "radius: Theme.radiusField" in _pf367
      and "selectionColor: Theme.selection" in _pf367
      and "passPrimary.clicked()" in _pf367)

# batch382 guard
# --- (renumbered, batch382) GlassEdge corner/rim grammar (frontend382,
# testing379 F1-F2): corner Canvas repaints on radius +
# Theme.light/increaseContrast flips (not resize only, IC
# honoured in corner alpha), rim margin capped at half
# width + rim/sheen sizes clamped >=0 on small controls.
# Renumber by landing order vs READY pile, never force.
# Dec 26 (Pratik: fake forced refraction border -- remove
# it, make it real): the painted rim/glow/shade/corner arcs
# are GONE; GlassEdge is an intentional no-op keeping only
# its radius/strong API for call sites. Pin NO painted rim
# returning (no Canvas/Rectangle/border/gradient/paint).
_edge382 = read("shell/qml/GlassEdge.qml")
check("D426 GlassEdge no painted rim, API-only no-op",
      "property int radius: Theme.cardRadius" in _edge382
      and "property bool strong: false" in _edge382
      and "Canvas {" not in _edge382
      and "Rectangle" not in _edge382
      and "requestPaint" not in _edge382
      and "border." not in _edge382 and "border:" not in _edge382
      and "gradient" not in _edge382
      and "color:" not in _edge382)

# batch387 guard
# --- (renumbered, batch387) GlassSidebarSection grammar (frontend387,
# testing384 F1-F4): empty header collapses (visible +
# height 0 + Accessible.ignored), disabled fades to 0.45,
# symmetric sidebarPad insets (elision clearance), RTL
# mirrors alignment. Renumber by landing order vs READY
# pile, never force.
_side387 = read("apps/glass-ui/qml/GlassSidebarSection.qml")
check("D427 GlassSidebarSection empty/disabled/inset/RTL grammar",
      "visible: text.length > 0" in _side387
      and "height: text.length > 0 ? implicitHeight : 0" in _side387
      and "Accessible.ignored: text.length === 0" in _side387
      # batch524 merged form: disabled via Theme.off colour,
      # inset padding mirrors via LayoutMirroring/_inset.
      and "color: enabled ? Theme.muted : Theme.off" in _side387
      and "leftPadding: LayoutMirroring.enabled ? 0 : _inset" in _side387
      and "rightPadding: LayoutMirroring.enabled ? _inset : 0" in _side387
      and "horizontalAlignment: Text.AlignLeft" in _side387)

# batch392 guard
# --- (renumbered, batch392) TileColumnsIcon + tileButton grammar
# (frontend392, testing389 F1-F6): keyboard tabbable,
# Space arm/fire-on-release, Return fire, Ctrl/Alt/Meta
# ignored, focus ring keyboard-only, pressed paint,
# 18px glyph centred 5/5, glyph centred in non-square
# cell, disabled fade, negative size clamped.
# Renumber by landing order vs READY pile, never force.
_tile392 = read("apps/glass-ui/qml/TileColumnsIcon.qml")
_win392 = read("apps/glass-ui/qml/GlassWindow.qml")
_tile392sec = _win392.split("id: tileButton", 1)[1].split(
    "// --- Titlebar drag", 1)[0]
check("D428 TileColumnsIcon/tileButton keyboard+paint grammar",
      "opacity: enabled ? 1 : 0.45" in _tile392
      and "if (root.width < 0) root.width = 0" in _tile392
      and "if (root.height < 0) root.height = 0" in _tile392
      and "Math.max(0," in _tile392
      and "ctx.translate((root.width - 24 * s) / 2," in _tile392
      and "activeFocusOnTab: tileButton._live" in _win392
      and "readonly property bool _live: tileButton.enabled" in _win392
      and "property bool _spaceArmed" in _win392
      and "Keys.onReleased" in _win392
      and "event.isAutoRepeat" in _win392
      and "Theme.sidebarSelectionHover" in _win392
      and "width: 18; height: 18" in _tile392sec
      and "width: 17; height: 17" not in _tile392sec)

# batch402 guard
# --- (renumbered, batch402) ProxyField field grammar (frontend402 Dec 24,
# testing399 F1-F6): Settings Proxies/DNS/VPN/802.1X capsule
# fields were mouse-only (no activeFocusOnTab), AT-unnamed,
# disabled read fully live, label click/hover inert, 1px grey
# focus, stock-navy selection, no accepted()/Edit forwarding,
# and overflowed narrow hosts / reserved an empty-label gap.
# Mirrors GlassTextField now; Return fires each editor's
# Apply/Create/Import (enabled-guarded). Renumber by landing
# order vs READY pile (D267 claims), never force.
_pf402 = read("apps/glass-settings/qml/Team1ConnectPane.qml")
check("D429 ProxyField Tab/AT/disabled/hover/focus/selection/accepted/narrow",
      "activeFocusOnTab: pf.enabled" in _pf402
      and "Accessible.role: Accessible.EditableText" in _pf402
      and "Accessible.name: pf.label.length > 0 ? pf.label" in _pf402
      and _pf402.count("Theme.disabledText") >= 3
      and "Theme.disabledCapsule" in _pf402
      and "pfHover.containsMouse ? Theme.capsuleHover" in _pf402
      and "border.width: pfInput.activeFocus && pf.enabled ? 2 : 1" in _pf402
      and "selectionColor: Theme.selection" in _pf402
      and "signal accepted()" in _pf402
      and "onAccepted: pf.accepted()" in _pf402
      and "function copy() { pfInput.copy() }" in _pf402
      and "function paste() { pfInput.paste() }" in _pf402
      and "Math.min(190, Math.max(0, pf.width * 0.4))" in _pf402
      and "Math.max(200, pf.width - 202)" not in _pf402
      and _pf402.count("Apply.clicked()") + _pf402.count("vpnCreate.clicked()") + _pf402.count("vpnImport.clicked()") >= 13)

# batch407 guard
# --- (renumbered, batch407) ProgressRing grammar (frontend407 Dec 24,
# testing404 F1-F6): determinate/Reduce-Motion/hidden/disabled
# arc resets to top, Canvas repaints on Theme dark/accent/
# contrast, AT name is the per-call-site busyLabel verb with
# percent description, hidden/disabled stops spin + fades,
# label scales/hides under 40px + value clamped + radius from
# min(w,h), left click swallowed (wheel passes). Call sites
# gate visible so idle Store windows spin nothing.
# Renumber by landing order vs READY pile, never force.
_ring407 = read("apps/glass-store/qml/Main.qml")
check("D430 ProgressRing spin-reset/repaint/AT/fade/label/click",
      "onSpinningChanged: if (!spinning) ring.rotation = 0" in _ring407
      and "value < 0 && !Theme.reduceMotion" in _ring407
      and "&& visible && enabled" in _ring407
      and "function onDarkChanged() { ring.requestPaint() }" in _ring407
      and "function onAccentChanged() { ring.requestPaint() }" in _ring407
      and "function onIncreaseContrastChanged() { ring.requestPaint() }" in _ring407
      and "property string label:" in _ring407
      and "Accessible.name: label" in _ring407
      and "Accessible.description: shownValue >= 0" in _ring407
      and _ring407.count("label: Store.busyLabel") == 3
      and 'label: qsTr("Downloading")' in _ring407
      and "opacity: enabled ? 1 : 0.45" in _ring407
      and "Theme.disabledText" in _ring407
      and "Theme.disabledGlyph" in _ring407
      and "Math.min(100, value)" in _ring407
      and "Math.min(parent.width, parent.height) >= 40" in _ring407
      and "const d = Math.min(width, height)" in _ring407
      and "acceptedButtons: Qt.LeftButton" in _ring407
      and "visible: busyCluster.visible" in _ring407
      and _ring407.count("visible: Store.busy }") == 2
      and 'label: qsTr("Loading apps' in _ring407
      and "win.discovering ? Store.discoverBusy : Store.loadingResults" in _ring407
      and _ring407.count("visible: win.loadingPage") == 2
      and "visible: win.installing" in _ring407)

# batch412 guard
# --- (renumbered, batch412) Store AppTile identity/mask/blank/AT/disabled/decode
# (frontend412 Dec 24, testing409 F1-F6): fallback gradient +
# initial derive from the app name hash, ready icon paints
# clipped to the rounded tile under a hairline overlay,
# fully transparent ready icons stay on the fallback, tile is
# Accessible.ignored (row names the app), disabled dims,
# loading pulses vs steady error/missing, crossfade respects
# Reduce Motion, decode is tile-size x DPR capped + mipmap,
# radius clamps to half the smaller side. Renumber by landing
# order vs READY D267-D270 pile, never force.
_tile412 = read("apps/glass-store/qml/Main.qml")
check("D431 AppTile name fallback, rounded mask, blank guard, AT ignored",
      "_palette[_hash % _palette.length]" in _tile412
      and 'objectName: "fallbackInitial"' in _tile412
      and "ctx.arcTo(width - 1, 1, width - 1, 1 + r, r)" in _tile412
      and "blank = maxA < 24" in _tile412
      and "Accessible.ignored: true" in _tile412
      and "opacity: enabled ? 1 : 0.45" in _tile412
      and "iconImg.status === Image.Loading && !Theme.reduceMotion"
          in _tile412
      and "appTile.width * Screen.devicePixelRatio" in _tile412
      and "mipmap: true" in _tile412
      and "radius: Math.min(Theme.radiusMedia, width / 2, height / 2)"
          in _tile412
      and "sourceSize.width: 256" not in _tile412)

# batch417 guard
# --- (renumbered, batch417) LaneBadge lane tint/AT/normalise/clamp (frontend417,
# testing414 F1-F7): laneColor returns a string, so .r/.g/.b was
# undefined and every lane tinted black; badge now Qt.colors it,
# canonicalises/hides empty-unknown lanes, clamps score, caps
# width + elides, dims disabled, honours IC/RT, and carries an
# Accessible name + hover tooltip with clicks falling through.
# Renumber by landing order vs READY pile (D271 claimed twice),
# never force.
_lane417 = read("apps/glass-store/qml/Main.qml")
check("D432 LaneBadge tint/AT/normalise/clamp/cap/dim/IC-RT",
      "readonly property color laneCol: Qt.color(" in _lane417
      and "win.laneColor(lane).r" not in _lane417
      and "readonly property string canonicalLane" in _lane417
      and 'visible: canonicalLane !== ""' in _lane417
      and "Math.min(100, score)" in _lane417
      and "Math.min(badgeText.implicitWidth + 14, 180)" in _lane417
      and "elide: Text.ElideRight" in _lane417
      and "opacity: enabled ? 1 : 0.45" in _lane417
      and "Theme.solidGlass ? 0.32 : 0.16" in _lane417
      and "Theme.increaseContrast ? 2 : 1" in _lane417
      and "Accessible.role: Accessible.StaticText" in _lane417
      and "acceptedButtons: Qt.NoButton" in _lane417
      and "GlassTooltip { text: badge.meaning" in _lane417)

# batch427 guard
# --- (renumbered, batch427) SheetButtons grammar (frontend427 Dec 24, testing424
# F1-F5): Return on focused Cancel cancelled instead of firing
# the default button; long labels pushed Cancel off-panel; no
# fire-once latch and the fading sheet footer stayed live;
# empty labels were live blank pills; footer ignored the
# buttonHSmall token with unequal widths. Renumber by landing
# order vs READY pile (D275 last claimed), never force.
_sb427 = read("apps/glass-files/qml/Main.qml")
_sheet427 = read("apps/glass-ui/qml/GlassSheet.qml")
check("D433 SheetButtons default-Return, capped equal small pills, latch, fade gate",
      "Keys.priority: Keys.BeforeItem" in _sb427
      and _sb427.count("small: true") >= 2
      and "width: sb._btnW" in _sb427
      and "Accessible.ignored: !sb._hasCancel" in _sb427
      and "Accessible.ignored: !sb._hasPrimary" in _sb427
      and "function confirm()" in _sb427
      and ".confirmed()" not in _sb427.replace("sb.confirmed()", "")
      and "enabled: root._shown" in _sheet427)

# batch432 guard
# --- (renumbered, batch432) WallpaperPicker radio grammar + guards (frontend432,
# testing429 F1-F7): roving tabindex, arrows/type-ahead skip
# missing/empty, pick() live/pickable/already-selected guards,
# Space on release, choose dialog latch + 3px focus ring,
# narrow-pane tile scaling + long-name tooltip, Reduce Motion
# zero fade, disabled colours. Renumber by landing order vs
# READY pile through D277, never force.
_wp432 = read("apps/glass-settings/qml/Team1PersonalPane.qml")
check("D434 WallpaperPicker roving/arrows/guards/RM (batch432)",
      "function _tabId()" in _wp432
      and "function _move(fromRect, dx, dy)" in _wp432
      and "function _typeAhead(fromRect, text)" in _wp432
      and "readonly property bool live: enabled && visible && opacity > 0"
          in _wp432
      and "if (!wpk.live || !wpTile.pickable" in _wp432
      and "tileImg.status === Image.Error" in _wp432
      and _wp432.count("property bool _spaceArmed") == 3
      and "wpk._chooseLatch" in _wp432
      and "border.width: chooseTileRect.activeFocus ? 3 : 1" in _wp432
      and "readonly property real tileW: Math.min(152" in _wp432
      and "GlassTooltip { text: wpTile.shownName" in _wp432
      and _wp432.count("Theme.reduceMotion") >= 3
      and "Theme.disabledCapsule" in _wp432
      and "Keys.onSpacePressed: tileRect.pick()" not in _wp432)

# batch437 guard
# --- (renumbered, batch437) TextReplacementsSection editor grammar (frontend
# batch437, testing434 F1-F8): Tab stops on both fields,
# Return commits, Remove latch, whitespace/case-duplicate
# validation mirrors the shell consumer, AT names, live
# (enabled/visible/opacity) gate, malformed entries filtered,
# consumer typeof guard. Renumber by landing order vs READY
# pile (D278 last claimed), never force.
_tr437 = read("apps/glass-settings/qml/Team1InputPane.qml")
_tfl437 = read("shell/qml/TextFieldLike.qml")
check("D435 text replacements Tab/Return/latch/validation/AT/live-gate",
      _tr437.count("activeFocusOnTab: true") >= 2
      and "onAccepted: trSec.addReplacement()" in _tr437
      and "onAccepted: trTo.forceActiveFocus()" in _tr437
      and "_lastRemoveMs" in _tr437
      and "fromHasSpace" in _tr437 and "dupIndex" in _tr437
      and 'Accessible.name: qsTr("Shortcut")' in _tr437
      and 'Accessible.name: qsTr("Remove %1")' in _tr437
      and "readonly property bool live" in _tr437
      and 'typeof x.from === "string"' in _tr437
      and 'typeof reps[i].from === "string"' in _tfl437
      and "reps[i].from\n                        && reps[i].from.toLowerCase()" not in _tfl437)

# batch442 guard
# --- (renumbered, batch442) LoginItemsSection batch442 (testing439 F1-F8):
# Add-picker arrows open menu (never instant-add), destructive
# dialog defaults Cancel, focus restored after toggle/add/remove,
# distinct AT names, live gate, no exec/path subtitle, duplicate
# labels, refresh latch + malformed guards, both pane copies.
_login442 = [read("apps/glass-settings/qml/Team1InputPane.qml"),
             read("apps/glass-settings/qml/Team1PersonalPane.qml")]
_dlg442 = read("apps/glass-ui/qml/GlassDialog.qml")
check("D436 login items F1-F8 both panes + destructive default",
      all("pickOnArrow: false" in t and "_queueFocus" in t
          and "open at login" in t and "from login items" in t
          and "addableLabels" in t and "_refreshBusy" in t
          and "Unknown scope" in t and "app-window" in t
          and "~/.config/autostart" not in t.split(
              "component LoginItemsSection")[1].split(
              "BackendError")[0]
          for t in _login442)
      and "focusDefault" in _dlg442
      and "if (root.destructive) root.doCancel()" in _dlg442)

# batch447 guard
# --- (renumbered, batch447) Music Edit Tags rows (frontend447, testing444 F1-F7):
# tick Apply focuses+selects field, per-field AT names, hidden/
# opacity-0 live gate in GlassButton/GlassTextField, batch Return
# saves, label click/elide/tooltip, narrow clamp, unticked
# readOnly-selectable dim. Renumber by landing order vs READY
# pile D280 claims, never force.
_music447 = read("apps/glass-music/qml/Main.qml")
_btn447 = read("apps/glass-ui/qml/GlassButton.qml")
_fld447 = read("apps/glass-ui/qml/GlassTextField.qml")
check("D437 tag rows F1-F7 focus/AT/live/batch-return/narrow",
      "batchField.forceActiveFocus()" in _music447
      and "batchField.selectAll()" in _music447
      and 'qsTr("Apply %1")' in _music447
      and "signal accepted()" in _music447
      and _music447.count("batchSheet.save() }") >= 8
      and "readOnly: !batchRow.apply" in _music447
      and "Math.max(40, batchRow.width" in _music447
      and "property string accessibleName" in _btn447
      and "Accessible.ignored: !root._live" in _btn447
      and "Accessible.ignored: !root._live" in _fld447
      and "on_LiveChanged" in _btn447 and "on_LiveChanged" in _fld447)

# batch452 guard
# --- (renumbered, batch452) AnalogFace theme/AT/malformed/click/geometry/second
# hand (frontend452 Dec 24, testing449 F1-F7): appearance flips
# repaint immediately, AT names city+time, malformed time draws
# the placeholder (never NaN/wrapped hands), clicks swallowed
# while wheel reaches the Flickable, metrics scale with r,
# disabled dims, opacity-0 does not eat clicks, red second
# hand steps with secTick. Renumber by landing order vs READY
# pile, never force.
_clock452 = read("apps/glass-clock/qml/Main.qml")
check("D438 AnalogFace F1-F7 fixed",
      "function onDarkChanged() { face.requestPaint() }" in _clock452
      and "function onIncreaseContrastChanged()" in _clock452
      and "Accessible.role: Accessible.StaticText" in _clock452
      and 'qsTr("%1, %2").arg(cityName)' in _clock452
      and "time unavailable" in _clock452
      and "parseInt(_parts[1]) <= 23" in _clock452
      and "acceptedButtons: Qt.LeftButton | Qt.RightButton" in _clock452
      and "Math.min(width, height) / 2 - 1" in _clock452
      and "opacity: enabled ? 1 : 0.45" in _clock452
      and "property int seconds: win.secTick % 60" in _clock452
      and "cityName: cityRow.modelData.city" in _clock452)

# batch457 guard
# --- (renumbered, batch457) WeatherGlyph empty-state/malformed/AT/click/geometry
# (frontend457 Dec 24, testing454 F1-F7): off-sky slate cloud in
# Light (white was ~1.08:1), unknown kind distinct from cloud,
# Accessible.ignored, right/middle swallowed only, disabled
# fade + opacity-0 gate, centred non-square, strict-bool isDay.
# Renumber by landing order vs READY D282 pile, never force.
_wg457 = read("apps/glass-weather/qml/Main.qml")
_be457 = read("apps/glass-weather/src/backend.cpp")
check("D439 WeatherGlyph F1-F7 fixed",
      "property bool onSky: true" in _wg457
      and "onSky: false" in _wg457
      and "rgba(61,90,115,0.92)" in _wg457
      and "rgba(36,66,92,0.97)" in _wg457
      and 'kind.trim().toLowerCase()' in _wg457
      and 'case "cloud":' in _wg457
      and 'ctx.fillText("?", 15, 24.5)' in _wg457
      and 'default: return QStringLiteral("unknown");' in _be457
      and "Accessible.ignored: true" in _wg457
      and "Qt.RightButton | Qt.MiddleButton" in _wg457
      and "opacity: enabled ? 1 : Theme.menuDisabledOpacity" in _wg457
      and "_ancestorOpacity" in _wg457
      and "ctx.translate((width - 30 * s) / 2," in _wg457
      and "ctx.lineTo(13.5, 28.5)" in _wg457
      and "readonly property bool dayNow: isDay === true" in _wg457)

# batch462 guard
# --- (renumbered, batch462) FieldRow keyboard/AT/re-hide (frontend462 Dec 24,
# testing459 F1-F9): Show is Tab-reachable Button with ring,
# input AT name=label, revealed re-hides on hide/focus-loss,
# label click focuses, right/middle swallowed, disabled
# fades, opacity-0 inert, narrow stacks, strict bools,
# control/bidi stripped, edited() user-typing only.
# Renumber by landing order vs READY pile, never force.
_fr462 = read("apps/glass-installer/qml/Main.qml")
check("D440 FieldRow Show keyboard/AT, re-hide, strict bools",
      'Accessible.name: fieldRow.revealed' in _fr462
      and "activeFocusOnTab: fieldRow.secret && fieldRow._live" in _fr462
      and "Accessible.role: Accessible.EditableText" in _fr462
      and "onVisibleChanged: revealed = false" in _fr462
      and "_rehideIfLeft" in _fr462
      and "opacity: enabled ? 1 : Theme.menuDisabledOpacity" in _fr462
      and "_ancestorOpacity" in _fr462
      and "readonly property bool _stacked: width < 420" in _fr462
      and 'typeof secret !== "boolean"' in _fr462
      and 'typeof revealed !== "boolean"' in _fr462
      and "signal accepted()" in _fr462
      and "fieldRow._keyEdit && activeFocus" in _fr462)

# batch467 guard
# --- (renumbered, batch467) DetailCell plain/copyable/AT (frontend467 Dec 24,
# testing464 F1-F8): backend strings render PlainText, full
# value copyable + tooltip + StaticText name, empty dash,
# control/bidi sanitised, grid-fade pointer gate.
# Renumber by landing order vs READY D285 pile, never force.
_disks467 = read("apps/glass-disks/qml/Main.qml")
check("D441 DetailCell plain text, copyable, AT, fade gate",
      _disks467.count("textFormat: Text.PlainText") >= 2
      and "signal copyRequested(string value, string label)" in _disks467
      and "signal contextRequested(real x, real y, string value," in _disks467
      and "Accessible.role: Accessible.StaticText" in _disks467
      and "interactive: detailsGrid.opacity > 0.99" in _disks467
      and _disks467.count("interactive: detailsGrid.opacity > 0.99") == 10
      and "GlassTooltip { text: cell._value" in _disks467
      and "Theme.menuDisabledOpacity" in _disks467)

# batch472 guard
# --- (renumbered, batch472) Music Artwork batch472 (testing469 F2-F9): canonical
# seed helper at every call site, button mode keyboard/swallow/
# gate, decorative AT-ignored, contrast-capped stops, icon from
# min(w,h), corner clamped. F1 real cover art stays backend.
_mus288 = read("apps/glass-music/qml/Main.qml")
check("D442 Artwork canonical seed + button grammar",
      "function artworkSeed(album, albumArtist)" in _mus288
      and "function artworkSeedForTrack(track)" in _mus288
      and 'return a + "\\u0000" + aa' in _mus288
      and _mus288.count("seed: win.artworkSeed") >= 5
      and _mus288.count("artworkSeedForTrack(") >= 4
      and "modelData.name + " not in _mus288
      and "modelData.album + " not in _mus288
      and "activeFocusOnTab: art.interactive" in _mus288
      and "acceptedButtons: Qt.AllButtons" in _mus288
      and "Accessible.ignored: !art.button" in _mus288
      and "function stopLightness(base, hue)" in _mus288
      and "Theme.increaseContrast ? 0.07 : 0" in _mus288
      and "isFinite(art.corner)" in _mus288
      and "button: true; gate: !!win.nowPath" in _mus288)

# batch477 guard
# --- (renumbered, batch477) SettingsRow is the one grouped-row grammar
# (frontend477, testing474 F1-F8): icon support + Mirroring
# migrated off its private Row2, whole-row activation with
# right/middle/wheel swallow, detail -> AT description,
# disabled dimming, bounded detail, RTL mirroring.
_sr477 = read("apps/glass-ui/qml/SettingsRow.qml")
_mir477 = read("apps/glass-mirror/qml/Main.qml")
check("D443 SettingsRow one row grammar, Mirroring migrated",
      'property string icon: ""' in _sr477
      and "acceptedButtons: Qt.LeftButton" in _sr477  # batch1192 F4
      and "_stampedDesc" in _sr477  # batch1192 F1 tracked stamp
      and "Theme.disabledText" in _sr477
      and "maximumLineCount: 2" in _sr477
      and "LayoutMirroring.enabled" in _sr477
      and _mir477.count("SettingsRow {") == 6  # +1 row landed after batch477
      and "Row2" not in _mir477)

# batch481 guard
# --- (renumbered, batch481) dev/QA env hooks offscreen-only (security batch481):
# GLASS_SCREENSHOT/GLASS_SHOT_STEP/DISK/GLASS_QA_FOCUSED armed on
# any platform, so leaked session env made production shell/apps
# grab windows to an env path (symlink write-through) and exit,
# preselected an installer step/disk, spoofed focused app/menus.
# Renumber by landing order vs READY pile, never force.
_qa481 = read("common/glassqa.h")
_shot481 = read("common/glassscreenshot.h")
check("D444 QA env hooks offscreen-only, no symlink write-through",
      'platformName()' in _qa481
      and 'QStringLiteral("offscreen")' in _qa481
      and "glassQaHooksArmed()" in _shot481
      and "S_ISREG" in _shot481
      and "glassScreenshotHookArmed()" in read("common/glassresident.h")
      and "glassQaHooksArmed()" in read("apps/glass-installer/src/main.cpp")
      and "glassQaHooksArmed()" in read("shell/src/focusedapp.cpp")
      and "glassScreenshotHookArmed()" in read("apps/glass-translate/src/backend.h")
      and "batch481" in read("common/tests/screenshot-hook-test.cpp"))

# batch482 guard
# --- (renumbered, batch482) Disks Legend usage tokens + AT/tooltip (frontend482,
# testing479 F1-F7): bar segment and legend dot share one
# Theme.usage* token per segment (Free explicit opaque, IC
# variants), legend AT-ignored (bar ProgressBar is the AT
# surface), truncated legend hover tooltip, empty collapses,
# text width clamped, invalid dot falls back to muted.
# Renumber by landing order vs READY pile, never force.
_disks482 = read("apps/glass-disks/qml/Main.qml")
_theme482 = read("apps/glass-ui/qml/Theme.qml")
check("D445 disks legend shared usage tokens, AT-ignored, tooltip",
      all(t in _theme482 for t in
          ("usageUsed", "usageOther", "usageFree"))
      and _disks482.count("Theme.usageUsed") >= 2
      and _disks482.count("Theme.usageOther") >= 2
      and _disks482.count("Theme.usageFree") >= 2
      and '"#3a3a42"' not in _disks482
      and "Accessible.ignored: true" in _disks482
      and "GlassTooltip" in _disks482
      and "Math.max(0, width" in _disks482
      and "height: _empty ? 0 : 38" in _disks482)

# batch487 guard
# --- (renumbered, batch487) MetaRow Get Info row (frontend487, testing484
# F1-F6): truncated Where path tooltip + click/right copy
# with wheel rejected, AT StaticText, word wrap cap 4,
# disabled tokens, both-empty collapse, stacked narrow,
# RTL mirror; copyText refuses empty.
_meta487 = read("apps/glass-files/qml/GetInfo.qml")
_fmh487 = read("apps/glass-files/src/filesmodel.h")
_fmc487 = read("apps/glass-files/src/filesmodel.cpp")
check("D446 MetaRow tooltip/copy/AT/wrap/narrow/RTL",
      "component MetaRow: Item" in _meta487
      and "GlassTooltip" in _meta487
      and "wheel.accepted = false" in _meta487
      and "Accessible.StaticText" in _meta487
      and "maximumLineCount: meta.middle ? 1 : 4" in _meta487
      and "Text.WrapAnywhere" not in _meta487
      and "Theme.disabledGlyph" in _meta487
      and "_stacked: width < 180" in _meta487
      and "LayoutMirroring.childrenInherit: true" in _meta487
      and "copyText(const QString& text)" in _fmh487
      and "bool FilesModel::copyText" in _fmc487
      and "text.isEmpty()" in _fmc487)

# batch491 guard
# --- (renumbered, batch491) Store QA env hooks armed only under harness/offscreen
# (security batch491): GLASS_STORE_VAR_ROOT /
# GLASS_AUTO_UPDATE_STATUS / GLASS_STORE_OFFLINE /
# GLASS_STORE_METERED / GLASS_STORE_PAGE were read directly, so a
# leaked session env forged family-shared purchases + auto-update
# status and forced offline/metered on every production launch.
# storeQaEnv() gates them on GLASS_STORE_TEST_HARNESS=1 or the
# offscreen platform. Renumber by landing order vs READY pile.
_store491 = read("apps/glass-store/src/backend.cpp")
_storemain491 = read("apps/glass-store/src/main.cpp")
_storeqa491 = read("apps/glass-store/src/storeqa.h")
check("D447 store QA env hooks gated, never direct",
      all(f'qEnvironmentVariable("{v}")' not in _store491
          and f'storeQaEnv("{v}")' in _store491
          for v in ("GLASS_STORE_VAR_ROOT",
                    "GLASS_AUTO_UPDATE_STATUS",
                    "GLASS_STORE_OFFLINE",
                    "GLASS_STORE_METERED"))
      and 'storeQaEnv("GLASS_STORE_PAGE")' in _storemain491
      and 'value(QStringLiteral("GLASS_STORE_PAGE"))'
          not in _storemain491
      and 'qEnvironmentVariable("GLASS_STORE_TEST_HARNESS")'
          in _storeqa491
      and 'QStringLiteral("offscreen")' in _storeqa491
      and "batch491" in read(
          "apps/glass-store/tests/storeqa-test.cpp"))

# batch492 guard
# --- (renumbered, batch492) StatRow stats-card row (frontend492, testing489
# F1-F5): truncated label/value GlassTooltip + click copy
# via Mon.copyText (empty refused), wheel rejected, AT
# StaticText "Label, value" children ignored, disabled
# tokens, both-empty collapse via shown:, clamped widths
# + stack under 160, RTL mirror; value middle-elides.
_stat492 = read("apps/glass-monitor/qml/Main.qml")
_mbh492 = read("apps/glass-monitor/src/backend.h")
_mbc492 = read("apps/glass-monitor/src/backend.cpp")
check("D448 StatRow tooltip/copy/AT/states/narrow/RTL",
      "component StatRow: Item" in _stat492
      and "GlassTooltip" in _stat492
      and "wheel.accepted = false" in _stat492
      and "Accessible.StaticText" in _stat492
      and "ElideMiddle" in _stat492
      and "shown: win.tab" in _stat492
      and "copyText" in _mbh492
      and "text.isEmpty()" in _mbc492)

# batch496 guard
# --- (renumbered, batch496) alarmd wakealarm env path (security batch496):
# GLASS_ALARMD_WAKEALARM was honoured verbatim in production
# and writeWakealarm opens it WriteOnly|Truncate, so a
# leaked session env truncated any user-writable file to a
# bare epoch on alarm arm/clear. Override is now a temp
# regular file under GLASS_CLOCK_TEST_HARNESS=1 only
# (canonical, symlink-to-non-temp refused); daemon and
# --check both resolve through alarmdWakealarmPath.
# Renumber by landing order vs READY pile (D291 claimed
# by batch491), never force.
_wake496 = read("apps/glass-clock/src/alarmstore.h")
_waked496 = read("apps/glass-clock/daemon/main.cpp")
check("D449 alarmd wakealarm env harness-temp only",
      "alarmdWakealarmPath" in _wake496
      and 'qEnvironmentVariable("GLASS_CLOCK_TEST_HARNESS")' in _wake496
      and "clockExeIsHarnessFake(canon)" in _wake496
      and _waked496.count("alarmdWakealarmPath()") == 2
      and 'qgetenv("GLASS_ALARMD_WAKEALARM")' not in _waked496
      and "batch496" in read(
          "apps/glass-clock/tests/alarmdwake-test.cpp"))

# batch497 guard
# --- (renumbered, batch497) Photos InfoRow cap/tooltip/copy/AT/last (frontend497,
# testing494 F1-F6): 4-line elide, hover full capped value or
# truncated label, click copies via Photos.copyText, wheel not
# swallowed, one StaticText AT name with children ignored, last
# row no hairline, disabled ink, empty collapse, narrow stack +
# RTL mirror. Renumber by landing order vs READY D181-D292 pile
# (incl batch332 glass-photos pkgrel), never force.
_info497 = read("apps/glass-photos/qml/Main.qml")
check("D450 Photos InfoRow cap/tooltip/copy/AT/last/narrow",
      "maximumLineCount: 4; elide: Text.ElideRight" in _info497
      and "Photos.copyText(infoRow.value)" in _info497
      and "Accessible.role: Accessible.StaticText" in _info497
      and 'label + ", " + value' in _info497
      and "visible: !infoRow.last && !infoRow._empty" in _info497
      and 'InfoRow { label: qsTr("Folder"); last: true' in _info497
      and "last: index === exifRepeater.count - 1" in _info497
      and "Theme.disabledGlyph" in _info497
      and "readonly property bool _narrow: width < 180" in _info497
      and "LayoutMirroring.enabled" in _info497)

# batch501 guard
# --- (renumbered, batch501) settings proc-input hook gated (security batch501):
# GLASS_SETTINGS_PROC_INPUT was honoured unconditionally in both
# Settings backends + the trackpad-guard timer script with
# unbounded readAll -- leaked env could hang Settings/guard on a
# FIFO, stream a device, or spoof devices into kcminputrc
# (fake mouse disables real trackpad; "][" name injects a
# section). Harness-temp-regular only now, bounded, name-checked.
# Renumber by landing order vs READY pile, never force.
_pi501 = read("apps/glass-settings/src/procinput.h")
_sb501 = read("apps/glass-settings/src/settingsbackend.cpp")
_pb501 = read("apps/glass-settings/src/personalinputbackend.cpp")
check("D451 proc-input hook harness-temp-regular only, bounded",
      "GLASS_SETTINGS_TEST_HARNESS" in _pi501
      and "S_ISREG" in _pi501 and "f.read(256 * 1024)" in _pi501
      and "settingsInputDevices" in _sb501
      and "settingsInputDevices" in _pb501
      and 'qEnvironmentVariable("GLASS_SETTINGS_PROC_INPUT")' not in _sb501
      and 'qEnvironmentVariable("GLASS_SETTINGS_PROC_INPUT")' not in _pb501
      and "GLASS_SETTINGS_TEST_HARNESS" in _pb501
      and "read(262144)" in _pb501
      and "batch501" in read(
          "apps/glass-settings/tests/procinput-test.cpp"))

# batch502 guard
# --- (renumbered, batch502) installer GroupCard rounded clip (frontend502,
# testing499 F1-F6): content clipped by default, corners cut
# out in flat installer bg, hairline overlay above content,
# AT-ignored container, radius/implicit guards, disabled
# fill/border, installer-local fill (glassAlpha slider must
# not move flat card). Renumber by landing order vs READY
# pile (batch462 also touches installer Main.qml FieldRow +
# pkgrel 49), never force.
_gc502 = read("apps/glass-installer/qml/Main.qml")
check("D452 installer GroupCard rounded clip + local fill",
      "component GroupCard: Item" in _gc502
      and "default property alias content: contentItem.data" in _gc502
      and "Accessible.ignored: true" in _gc502
      and "implicitWidth: 320; implicitHeight: 56" in _gc502
      and "Math.max(0, Math.min(16, width / 2, height / 2))" in _gc502
      and "Theme.disabledGlyph" in _gc502
      and "Qt.rgba(1, 1, 1, 0.06)" in _gc502
      and "import QtQuick.Shapes" in _gc502)

# batch506 guard
# --- (renumbered, batch506) auto-update env gate (security batch506): root
# glass-auto-update honoured GLASS_PACMAN/REFLECTOR/SNAPPER/
# MIRRORLIST/DB_LOCK/status/lock env unconditionally, so a
# leaked/manager environment could point root at a writable
# binary or arbitrary rm/mv target; TIMEOUT was unvalidated
# (0 = no timeout). Overrides now need
# GLASS_AUTO_UPDATE_TEST_HARNESS=1 + canonical temp path,
# numerics bounded. Renumber by landing order vs READY pile.
_au294 = read("shell/data/systemd/glass-auto-update")
check("D453 auto-update env overrides harness+temp gated",
      "GLASS_AUTO_UPDATE_TEST_HARNESS" in _au294
      and "/tmp/*|/var/tmp/*|/dev/shm/*" in _au294
      and "readlink -f" in _au294
      and 'case "$TIMEOUT_SECS"' in _au294
      and "batch506 no-harness fake pacman not run" in read(
          "shell/tests/auto-update-envgate-test.py")
      and '"GLASS_AUTO_UPDATE_TEST_HARNESS": "1"' in read(
          "shell/tests/auto-update-test.py"))

# batch507 guard
# --- (renumbered, batch507) T1Section grouped-section grammar (frontend507,
# testing504 F1-F5): section title is an AT heading with the
# substituted name, card/cutouts/border overlay AT-ignored,
# corner cutouts + border overlay keep row hover/pressed fill
# inside the radius-12 card, {app} substitution is split/join
# (all occurrences, no $-pattern expansion) in title and row
# label/detail/key, disabled title/card use disabled tokens,
# spacing is Theme.sectionHeaderGap in every copy, title
# mirrors under RTL. All four pane copies byte-identical.
_t1 = [read(f"apps/glass-settings/qml/{n}.qml") for n in
       ("Team1ConnectPane", "Team1InputPane",
        "Team1PersonalPane", "Team1SystemPane")]
def _t1sec(src):
    i = src.index("component T1Section")
    return src[i:src.index("\n    }", i)]
check("D454 T1Section AT heading, rounded clip, split/join {app}, disabled/RTL tokens",
      len({_t1sec(x) for x in _t1}) == 1
      and all('Accessible.role: Accessible.Heading' in x
              and 'Accessible.name: text' in x
              and x.count("Accessible.ignored: true") >= 3
              and "import QtQuick.Shapes" in x
              and "fillColor: sec.surfaceColor" in x
              and 'sec.title.split("{app}").join(sec.ctx)' in x
              and '.split("{app}").join(rw.ctx)' in x
              and '.replace("{app}"' not in x
              and "sec.enabled ? Theme.text : Theme.disabledText" in x
              and "Theme.disabledGlyph" in x
              and "spacing: Theme.sectionHeaderGap" in x
              and "Text.AlignRight : Text.AlignLeft" in x
              for x in _t1)
      and "surfaceColor: Theme.panelColor" in _t1[0])

# batch511 guard
# --- (renumbered, batch511) shell fixture env hooks gated (security511):
# GLASS_SHELL_CONFIG_ROOT/_BACKLIGHT_ROOT/_IIO_ROOT/_SDDM_ROOT/
# _MOUNTS/_SHARING_FIXTURE honoured only under
# GLASS_SHELL_TEST_HARNESS=1 + canonical temp path, via
# GlassTrusted::fixtureRoot/fixtureFile/sharingFixture; no
# direct env read of those hooks outside trustedtool.h.
# Renumber by landing order vs READY pile, never force.
_tt295 = read("shell/src/trustedtool.h")
check("D455 shell fixture hooks harness+temp gated",
      "fixtureRoot" in _tt295 and "fixtureFile" in _tt295
      and "sharingFixture" in _tt295
      and "GLASS_SHELL_TEST_HARNESS" in _tt295
      and all("fixtureRoot" in read(f) or "fixtureFile" in read(f)
              or "sharingFixture" in read(f)
              for f in ("shell/src/systemcontroller.cpp",
                        "shell/src/shellprefs.h",
                        "shell/src/appsmodel.cpp",
                        "shell/src/notificationserver.cpp"))
      and all(hook not in read(f)
              for hook in ("qEnvironmentVariable(\"GLASS_SHELL_CONFIG_ROOT\"",
                           "qEnvironmentVariable(\"GLASS_SHELL_BACKLIGHT_ROOT\"",
                           "qEnvironmentVariable(\"GLASS_SHELL_IIO_ROOT\"",
                           "qEnvironmentVariable(\"GLASS_SHELL_SDDM_ROOT\"",
                           "qEnvironmentVariable(\"GLASS_SHELL_MOUNTS\"",
                           "qEnvironmentVariableIsSet(\"GLASS_SHELL_SHARING_FIXTURE\"")
              for f in ("shell/src/systemcontroller.cpp",
                        "shell/src/shellprefs.h",
                        "shell/src/appsmodel.cpp",
                        "shell/src/notificationserver.cpp")))

# batch512 guard
# --- (renumbered, batch512) GlassSectionLabel dedupe (frontend512, testing509
# F1-F4): Calendar/Reminders/Translate/Notes private copies
# replaced by one GlassUI component -- AT StaticText+name,
# width/elide, PlainText, disabled fade, RTL mirror.
# Renumber by landing order vs READY pile, never force.
_sec512 = read("apps/glass-ui/qml/GlassSectionLabel.qml")
check("D456 section label one GlassUI component, AT/elide/plain",
      "Accessible.StaticText" in _sec512
      and "Accessible.name:" in _sec512
      and "textFormat: Text.PlainText" in _sec512
      and "width: parent ? parent.width : implicitWidth" in _sec512
      and "elide: Text.ElideRight" in _sec512
      and "Theme.disabledText.a * 0.85" in _sec512
      and "qml/GlassSectionLabel.qml" in read("apps/glass-ui/CMakeLists.txt")
      and all("component SectionLabel: GlassSectionLabel { }"
              in read(f) for f in (
                  "apps/glass-calendar/qml/Main.qml",
                  "apps/glass-reminders/qml/Main.qml",
                  "apps/glass-translate/qml/Main.qml",
                  "apps/glass-notes/qml/Main.qml")))

# batch516 guard
# --- (renumbered, batch516) wallpaper dir overrides gated (security516):
# $GLASS_WALLPAPER_DIR and the qa/wallpaper-dir dirOverride are
# honoured only under GLASS_WALLPAPER_TEST_HARNESS=1 + canonical
# temp dir, via GlassWallpaper::fixtureWallpaperDir; production
# desktop/lock/greeter-mirror always use the packaged dir.
# Renumber by landing order vs READY pile, never force.
_wp296 = read("common/glasswallpaper.h")
check("D457 wallpaper dir overrides harness+temp gated",
      "fixtureWallpaperDir" in _wp296
      and "GLASS_WALLPAPER_TEST_HARNESS" in _wp296
      and "fixtureWallpaperDir(dirOverride)" in _wp296
      and 'qgetenv("GLASS_WALLPAPER_DIR")' in _wp296
      and "return env.isEmpty()" not in _wp296)

# batch517 guard
# --- (renumbered, batch517) LockGlassSheen instantiated + contained (frontend517
# Dec 24, testing514 F1-F5): sheen was defined but never used, so
# lock pills shipped flat; specular margin was a fixed 28, IC did
# not hide it while pillGlass went solid, gradient radius assumed
# a Rectangle grandparent (NaN in a plain host), tiny fields got
# negative rim width, and the decorative nodes were AT-visible
# and undimmed when disabled/authenticating. Renumber by landing
# order vs READY pile (D296 claimed by batches 512/513/516 and
# glass-shell pkgrel 289 by 506/511/516), never force.
_lock517 = read("shell/qml/LockScreen.qml")
check("D458 lock sheen in both pills, IC/RT flat, contained, AT-ignored",
      _lock517.count("LockGlassSheen { hostRadius: parent.radius") == 2
      and _lock517.count("hostActive: !System.authenticating") == 2
      and "visible: !win.reduceTransparency && !Theme.increaseContrast"
          in _lock517
      and "property real hostRadius" in _lock517
      and "isFinite(sheen.parent.radius)" in _lock517
      and "_specMargin" in _lock517
      and "anchors.leftMargin: 28" not in _lock517
      and _lock517.count("Accessible.ignored: true") >= 3
      and "sheen.enabled && sheen.hostActive ? 1 : 0.35" in _lock517)

# batch521 guard
# --- (renumbered, batch521) clock data/sound env overrides gated (security521):
# GLASS_CLOCK_DATA_DIR/GLASS_ALARMS_FILE/GLASS_ALARM_SOUND/
# GLASS_ALARM_SOUND_DIR honoured only under
# GLASS_CLOCK_TEST_HARNESS=1 + canonical temp path via
# fixtureClockPath in alarmstore.h (shared Clock UI + alarmd);
# no direct ungated env read of those hooks remains.
_as297 = read("apps/glass-clock/src/alarmstore.h")
check("D459 clock data/sound hooks harness+temp gated",
      "fixtureClockPath" in _as297
      and _as297.count("fixtureClockPath(") >= 5
      and "GLASS_CLOCK_TEST_HARNESS" in _as297
      and "batch521" in read(
          "apps/glass-clock/tests/timer-sound-test.cpp"))

# batch522 guard
# --- (renumbered, batch522) GlassDisclosure survivor (frontend522, testing519 F1-F6):
# dead docs/team8 Disclosure deleted, GlassDisclosure registered in
# glass-ui on GlassSpring with About tree call site; RM-midflight
# snap, AT/visible/enabled gates, paused-collapse final geometry,
# implicit/parent width, contentHeight clamp.
# Renumber by landing order vs READY pile (D297 claimed by
# batches 517/518/521), never force.
_disc522 = read("apps/glass-ui/qml/GlassDisclosure.qml")
check("D460 GlassDisclosure survivor + F2-F6 gates",
      "qml/GlassDisclosure.qml" in read("apps/glass-ui/CMakeLists.txt")
      and "property GlassSpring _p" in _disc522
      and "component Disclosure" not in read("docs/team8/Team8Motion.qml")
      and "GlassDisclosure {" in read("apps/glass-about/qml/Main.qml")
      and "onReduceMotionChanged" in _disc522
      and "Accessible.ignored: disc.progress < 0.5" in _disc522
      and "animationsPaused" not in _disc522
      and "implicitWidth: discContent.childrenRect.width" in _disc522
      and "isFinite(disc.contentHeight)" in _disc522)

# batch526 guard
# --- (renumbered, batch526) Settings fixture hooks gated (security batch526):
# UFW/PACMAN_LOG/UPOWER env honoured only under harness with
# canonical temp path; reads bounded (no FIFO hang/spoof).
_gate298 = read("apps/glass-settings/src/settingsfixturegate.h")
_sb298 = read("apps/glass-settings/src/settingsbackend.cpp")
_pb298 = read("apps/glass-settings/src/personalinputbackend.cpp")
check("D461 settings fixture hooks gated + bounded",
      "GLASS_SETTINGS_TEST_HARNESS" in _gate298
      and "S_ISREG" in _gate298 and "S_ISDIR" in _gate298
      and 'fixtureDirPath(\n        "GLASS_SETTINGS_UPOWER_HISTORY_DIR"'
          in _sb298
      and '"GLASS_SETTINGS_PACMAN_LOG",' in _sb298
      and '"GLASS_SETTINGS_UFW_DEFAULT",' in _pb298
      and 'qEnvironmentVariable("GLASS_SETTINGS_UFW_DEFAULT")'
          not in _pb298
      and 'qEnvironmentVariable("GLASS_SETTINGS_PACMAN_LOG")'
          not in _sb298)

# batch527 guard
# --- (renumbered, batch527) GlassSidebarSection header contract (frontend527,
# testing524 F1-F5): compact/first spacing in one place,
# RTL-mirrored inset/alignment/elide, PlainText labels,
# empty/opacity-0 headers collapse out of layout+AT,
# disabled ink, clamped caller padding/width/height, and
# trailing-button headers (text Recent, reminders lists)
# reserve button space mirroring-safely. Renumber by
# landing order vs READY pile (D298 claimed x3), never force.
_sec527 = read("apps/glass-ui/qml/GlassSidebarSection.qml")
_txt527 = read("apps/glass-text/qml/Main.qml")
_nts527 = read("apps/glass-notes/qml/Main.qml")
_rem527 = read("apps/glass-reminders/qml/Main.qml")
_set527 = read("apps/glass-settings/qml/Main.qml")
check("D462 sidebar section compact/first/RTL/plain/AT/clamp",
      "property bool compact: false" in _sec527
      and "(compact ? 0 : 4) : (compact ? 2 : 16)" in _sec527
      and "LayoutMirroring.enabled" in _sec527
      and "horizontalAlignment: Text.AlignLeft" in _sec527
      and "textFormat: Text.PlainText" in _sec527
      and "visible: text.length > 0" in _sec527
      and "opacity === 0" in _sec527
      and "enabled ? Theme.muted : Theme.off" in _sec527
      and "_clampPad" in _sec527
      and "onWidthChanged" in _sec527
      and "compact: true" in _txt527
      and "parent.width - 30" in _txt527
      and _nts527.count("compact: true; inset: 8") == 4
      and _rem527.count("compact: true; inset: 8") == 2
      and _rem527.count("parent.width - 36") == 2
      and "visible: grp.modelData.title.length" not in _set527)

# batch531 guard
# --- (renumbered, batch531) Photos LiveText timeout override harness-gated
# (security batch531): GLASS_PHOTOS_LIVETEXT_TIMEOUT_MS honoured
# only under GLASS_PHOTOS_TEST_HARNESS=1; production always the
# 10 s / 60 s fallbacks, so a leaked env cannot disable the OCR
# watchdog (INT_MAX) or break OCR (1 ms). Renumber by landing
# order vs READY pile, never force.
_lt531 = read("apps/glass-photos/src/livetexttimeout.h")
_be531 = read("apps/glass-photos/src/backend.cpp")
check("D463 photos livetext timeout override harness-gated",
      'qEnvironmentVariable("GLASS_PHOTOS_TEST_HARNESS")' in _lt531
      and "GLASS_PHOTOS_LIVETEXT_TIMEOUT_MS" in _lt531
      and "GlassLiveTextTimeout::timeoutMs(10000)" in _be531
      and "GlassLiveTextTimeout::timeoutMs(60000)" in _be531
      and "GLASS_PHOTOS_LIVETEXT_TIMEOUT_MS" not in _be531
      and "batch531" in read(
          "apps/glass-photos/tests/livetext-test.cpp"))

# batch536 guard
# --- (renumbered, batch536) Archive+Files extract-cap hooks harness-gated
# (security batch536): GLASS_ARCHIVE_EXTRACT_MAX_TOTAL_BYTES /
# GLASS_ARCHIVE_EXTRACT_MAX_ENTRIES honoured only under
# GLASS_ARCHIVE_TEST_HARNESS=1, GLASS_FILES_EXTRACT_MAX_TOTAL_BYTES
# only under GLASS_FILES_TEST_HARNESS=1; production always the
# built-in caps, so a leaked env (=1) cannot break every
# extraction. Renumber by landing order vs READY pile, never force.
_arc536 = read("apps/glass-archive/src/backend.cpp")
_fil536 = read("apps/glass-files/src/filesmodel.cpp")
check("D464 extract cap hooks harness-gated",
      'qEnvironmentVariable("GLASS_ARCHIVE_TEST_HARNESS")' in _arc536
      and "GLASS_ARCHIVE_EXTRACT_MAX_TOTAL_BYTES" in _arc536
      and "GLASS_ARCHIVE_EXTRACT_MAX_ENTRIES" in _arc536
      and 'qEnvironmentVariable("GLASS_FILES_TEST_HARNESS")' in _fil536
      and "GLASS_FILES_EXTRACT_MAX_TOTAL_BYTES" in _fil536
      and "batch536" in read("apps/glass-archive/tests/bomb-test.cpp")
      and "batch536" in read(
          "apps/glass-files/tests/archive-model-test.cpp"))

# batch537 guard
# --- (renumbered, batch537) GlassSegmented testing534 reconciliation (frontend537):
# shipped descendant keeps AT selected-segment description +
# focusable gate, PlainText labels, null/junk options filtered
# instead of throwing, RTL-mirrored click/drag/arrow mapping.
_seg537 = read("apps/glass-ui/qml/GlassSegmented.qml")
check("D465 GlassSegmented AT/plaintext/options/RTL guards",
      "Accessible.description: seg._index >= 0" in _seg537
      and "Accessible.focusable: seg.enabled && seg._count > 0" in _seg537
      and "textFormat: Text.PlainText" in _seg537
      and "readonly property var _opts" in _seg537
      and "seg.options.length" not in _seg537
      and "model: seg._opts" in _seg537
      and _seg537.count("LayoutMirroring.enabled") >= 3)

# batch546 guard
# --- (renumbered, batch546) calendard/remindd timing env harness-gated
# (security batch546): GLASS_CALENDARD_MISSED_MINUTES /
# _SNOOZE_SECONDS and GLASS_REMINDD_* were honoured
# unconditionally (unbounded v>=0) by the long-lived daemons:
# leaked session env resurrects ancient alerts / suppresses
# missed ones / snooze 0s refire loop or INT_MAX dismiss.
# envInt now returns the built-in fallback unless the explicit
# GLASS_CALENDAR_TEST_HARNESS / GLASS_REMINDERS_TEST_HARNESS=1
# opt-in is set; daemon tests set it and add leaked-env phases.
_cal546 = read("apps/glass-calendar/daemon/main.cpp")
_rem546 = read("apps/glass-reminders/daemon/main.cpp")
check("D466 calendard/remindd timing env harness-gated (batch546)",
      'qEnvironmentVariable("GLASS_CALENDAR_TEST_HARNESS")' in _cal546
      and 'qEnvironmentVariable("GLASS_REMINDERS_TEST_HARNESS")' in _rem546
      and "GLASS_CALENDAR_TEST_HARNESS=1" in read(
          "apps/glass-calendar/tests/run-alert-test.sh")
      and "GLASS_REMINDERS_TEST_HARNESS=1" in read(
          "apps/glass-reminders/tests/run-daemon-test.sh")
      and "leaked GLASS_CALENDARD_" in read(
          "apps/glass-calendar/tests/run-alert-test.sh")
      and "leaked GLASS_REMINDD_" in read(
          "apps/glass-reminders/tests/run-daemon-test.sh"))

# batch547 guard
# --- (renumbered, batch547) Vision Help handbook (frontend batch547, testing544
# F1-F8): search reconciles selection (no stale body), live Prefs
# Connections, responsive sidebar/search, search capsule+clear+
# Return/Down/Esc/Find, right-click selects, material law
# (contentSurface + sidebarGlass + sidebarPaneWidth), AT names +
# selectable PlainText body + scrollbars, index-keyed selection +
# sanitised topics. Renumber by landing order vs READY pile.
_help547 = read("apps/glass-help/qml/Main.qml")
check("D467 Help handbook search/prefs/material/AT/plaintext",
      "Connections { target: Prefs" in _help547
      and "function applyPrefs()" in _help547
      and "win.selectTopic(0)" in _help547
      and "selected: win.selectedIndex === rowItem.index" in _help547
      and "search: true; clearButton: true" in _help547
      and "color: Theme.contentSurface" in _help547
      and "color: Theme.sidebarGlass" in _help547
      and "sidebarPaneWidth: Math.round(win.sideWidth)" in _help547
      and _help547.count("GlassScrollBar") >= 2
      and "textFormat: TextEdit.PlainText" in _help547
      and "#17171c" not in _help547 and "#ececf0" not in _help547)

# batch552 guard
# --- (renumbered, batch552) Dictionary add/delete/search grammar (frontend
# batch552, testing549 F1-F9): Add disabled with empty word and
# never clears typed text on a rejected/duplicate add, duplicate
# own words rejected with feedback, own words deletable via
# context menu + Delete key behind a destructive confirm,
# selection by row index, stale selection reconciled on search,
# live Prefs, contentSurface/sidebarGlass material, PlainText.
# Renumber by landing order vs READY pile, never force.
_dict552 = read("apps/glass-dictionary/qml/Main.qml")
check("D468 Dictionary add/delete/search/prefs/material grammar",
      "enabled: fWord.text.trim().length > 0" in _dict552
      and "already in your words" in _dict552
      and "Dictionary.removeWord(win.pendingDeleteId)" in _dict552
      and "Delete Word" in _dict552
      and "selected: win.selectedIndex === rowItem.index" in _dict552
      and "color: Theme.contentSurface" in _dict552
      and "color: Theme.sidebarGlass" in _dict552
      and "search: true; clearButton: true" in _dict552
      and _dict552.count("textFormat: Text.PlainText") >= 5
      and "function onDarkChanged() { win.applyPrefs() }" in _dict552
      and '#17171c' not in _dict552)

# batch557 guard
# --- (renumbered, batch557) Presentation unsaved/sidebar/presenting (frontend557,
# testing554 F1-F12): dirty+Save/Discard/Cancel before Open/close,
# scrolling sidebar pinned buttons, window-level presenting Esc,
# PlainText + fit-to-window present, live Prefs, click/wheel nav,
# undo/context menu, material law. Renumber by landing order vs
# READY pile (D306 double-claimed 552+556), never force.
_pres557 = read("apps/glass-presentation/qml/Main.qml")
check("D469 Presentation dirty guard, scroll sidebar, present keys",
      "property bool dirty" in _pres557
      and "closeGuard" in _pres557
      and "unsavedDialog" in _pres557
      and "id: sideFlick" in _pres557
      and 'sequence: "Escape"' in _pres557
      and "function applyPrefs()" in _pres557
      and "color: Theme.contentSurface" in _pres557
      and "color: Theme.sidebarGlass" in _pres557
      and "minimumWidth: 760" in _pres557
      and _pres557.count("textFormat: Text.PlainText") >= 4
      and "#17171c" not in _pres557 and "#ececf0" not in _pres557)

# batch561 guard
# --- (renumbered, batch561) Settings fixture roots harness-gated
# (security561): gatedTestRoot in both backends honoured
# GLASS_SETTINGS_*_ROOT under /tmp/home from leaked session
# env with no opt-in, redirecting pacman.conf/crypttab/
# passwd/systemd-unit reads+writes; direct
# GLASS_SETTINGS_PROC_MOUNTS reads were ungated too. Both
# now require GLASS_SETTINGS_TEST_HARNESS=1. Renumber by
# landing order vs READY pile (D306 claimed), never force.
_sb561 = read("apps/glass-settings/src/settingsbackend.cpp")
_pb561 = read("apps/glass-settings/src/personalinputbackend.cpp")
check("D470 settings fixture roots harness-gated",
      _sb561.count("Security batch561: fixture roots are harness-only") == 1
      and _pb561.count("Security batch561: fixture roots are harness-only") == 1
      and 'qEnvironmentVariable("GLASS_SETTINGS_PROC_MOUNTS")' not in _sb561
      and 'qEnvironmentVariable("GLASS_SETTINGS_PROC_MOUNTS")' not in _pb561
      and "rootgate-test" in read(
          "apps/glass-settings/tests/run-rootgate-test.sh"))

# batch562 guard
# --- (renumbered, batch562) Books frontend (batch562): Get Info never opens, stale
# selection/body cleared, PlainText reader, live Prefs, minimum size.
_bk308 = read("apps/glass-books/qml/Main.qml")
check("D471 Books info/stale/plaintext/prefs/minimum",
      "win.infoBook = win.menuBook" in _bk308
      and "win.openBook(win.menuBook)" in _bk308
      and "not readable yet" in _bk308
      and _bk308.count("textFormat: Text.PlainText") >= 5
      and "function applyPrefs()" in _bk308
      and "onGlassAlphaChanged" in _bk308
      and "minimumWidth: 760" in _bk308
      and "batch1137" in _bk308  # body paints contentSurface, no duplicate surface
      and "Theme.sidebarGlass" in _bk308
      and "No results for" in _bk308)

# batch566 guard
# --- (renumbered, batch566) dictation model env override harness-only
# (security batch566): GLASS_DICTATION_MODEL honoured only
# under each consumer's test-harness opt-in and only as a
# regular file, in shell dictation/voice control and
# Translate alike; directory candidates likewise regular.
_sys308 = read("shell/src/systemcontroller.cpp")
_tr308 = read("apps/glass-translate/src/backend.cpp")
check("D472 dictation model env harness-gated regular-file",
      'qEnvironmentVariable("GLASS_SHELL_TEST_HARNESS")' in _sys308
      and 'qEnvironmentVariable("GLASS_DICTATION_MODEL")' in _sys308
      and "QFileInfo(env).isFile()" in _sys308
      and 'qEnvironmentVariable("GLASS_TRANSLATE_TEST_HARNESS")'
          in _tr308
      and 'qEnvironmentVariable("GLASS_DICTATION_MODEL")' in _tr308
      and "QFileInfo(env).isFile()" in _tr308
      and "QFile::exists(env)" not in _sys308
      and "QFile::exists(env)" not in _tr308)

# batch567 guard
# --- (renumbered, batch567) Stickies frontend (frontend567 Dec 24, testing564
# F1-F10): createAndEdit clears+focuses editor (no stale-text
# duplication), card click focuses editor, EmptyState overlays
# card area, minimum 560x480, cards keyboard/AT reachable,
# card PlainText+elide, editor Flickable ensureVisible,
# vanished selection reconciled, live Prefs, contentSurface,
# Edit Cut/Redo, error width capped. Renumber D309 + pkgrel
# by landing order vs READY pile (D308 claimed, backend323
# glass-stickies pkgrel 6), never force.
_stk567 = read("apps/glass-stickies/qml/Main.qml")
check("D473 stickies create/select/empty/keyboard/plaintext/editor-scroll/vanished/prefs",
      "function createAndEdit()" in _stk567
      and _stk567.count("win.createAndEdit()") >= 2
      and "minimumWidth: 560; minimumHeight: 480" in _stk567
      and "anchors.centerIn: parent" in _stk567
      and "activeFocusOnTab: true" in _stk567
      and "Accessible.role: Accessible.Button" in _stk567
      and "textFormat: Text.PlainText" in _stk567
      and "maximumLineCount: 8" in _stk567
      and "onCursorRectangleChanged" in _stk567
      and "editorFlick.contentY" in _stk567
      and "Connections { target: Stickies" in _stk567
      and "function applyPrefs()" in _stk567
      and "onGlassAlphaChanged" in _stk567
      and "batch1137" in _stk567
      and '"#17171c"' not in _stk567
      and 'label: qsTr("Cut")' in _stk567
      and 'label: qsTr("Redo")' in _stk567
      and "Math.min(implicitWidth, 360)" in _stk567
      and "Math.max(0, parent.height - 210)" in _stk567)

# batch572 guard
# --- (renumbered, batch572) Font Book material/selection/keyboard (frontend572,
# testing569 F1-F13): pure content + frosted flush sidebar, no
# hardcoded slab colours, selection reconciled to visible family,
# Edit menu, right-click selects, single tab stop, busy refresh.
_fonts572 = read("apps/glass-fonts/qml/Main.qml")
check("D474 Font Book material law + selection + keyboard",
      "Theme.contentSurface" in _fonts572
      and "GlassSidebar" in _fonts572
      and "#17171c" not in _fonts572 and "#ececf0" not in _fonts572
      and "ensureSelectedVisible" in _fonts572
      and 'qsTr("Edit")' in _fonts572
      and "search: true; clearButton: true" in _fonts572
      and "activeFocusOnTab: row.isSelected" in _fonts572
      and "property bool refreshing" in _fonts572
      and "minimumWidth: 680" in _fonts572)

# batch576 guard
# --- (renumbered, batch576) supervisor watchdog timing env gated (security
# batch576): GLASS_SHELL_HANG_SECS/_START_GRACE/_BACKOFF_MAX/
# _BREAKER_SECS were honoured from the leaked session env
# while the BIN overrides beside them were unset -- grace=5
# recreates the slow-VM kill loop, backoff/breaker floors
# make a restart storm. Unset unless harness opt-in.
# Renumber by landing order vs READY pile, never force.
_sup576 = read("profile/airootfs/usr/local/bin/glass-session-shell")
check("D475 supervisor timing env ignored without harness",
      "unset GLASS_SHELL_HANG_SECS GLASS_SHELL_START_GRACE" in _sup576
      and "unset GLASS_SHELL_BACKOFF_MAX GLASS_SHELL_BREAKER_SECS" in _sup576
      and "batch576" in read("shell/tests/run-lock-supervisor-test.sh"))

# batch577 guard
# --- (renumbered, batch577) Writer testing574 F1-F13 (frontend577 Dec 24):
# dirty-guard sheet gates New/Open/recent/close, Save-As overwrite
# confirm via side-effect-free exists(), material law, menus +
# shortcuts, find count/wrap, basename scrollable recents with
# remove, context menus, live Prefs, selectable preview with
# deliberate scrubbed-xdg-open link open, SidebarItem PlainText.
# Renumber by landing order vs READY pile, never force.
_w577 = read("apps/glass-writer/qml/Main.qml")
_wb577 = read("apps/glass-writer/src/backend.cpp")
check("D476 writer dirty guard + overwrite confirm + material + menus",
      "closeGuard: function()" in _w577
      and "discardAlert" in _w577 and "overwriteAlert" in _w577
      and "Writer.exists(pathField.text)" in _w577
      and "batch1137" in _w577  # body paints contentSurface, no duplicate surface
      and "#17171c" not in _w577 and "#ececf0" not in _w577
      and "GlassSidebar" in _w577 and "GlassScrollEdge" in _w577
      and 'action: "app:new"' in _w577
      and 'sequence: "Ctrl+S"' in _w577
      and "Connections { target: Prefs" in _w577
      and "Writer.removeRecent" in _w577
      and "Writer.openLink" in _w577
      and "trustedXdgTool" in _wb577
      and "scrubbedLinkEnv" in _wb577
      and "GLASS_WRITER_TEST_HARNESS" in _wb577
      and "textFormat: Text.PlainText" in read(
          "apps/glass-ui/qml/SidebarItem.qml"))

# batch581 guard
# --- (renumbered, batch581) VM/software-GL stand-down overrides harness-gated
# (security batch581): GLASS_VM_EFFECTS=1 and
# GLASS_CANVAS_BACKDROP=1 were honoured from leaked session
# env, forcing KWin blur trio + GL + Canvas backdrop back
# on in a VM (recapture/CPU storm, panels starved,
# heartbeat kill loop). Scrubbed/gated unless harness.
# Renumber by landing order vs READY pile, never force.
_sess581 = read("profile/airootfs/usr/local/bin/glass-session")
_main581 = read("shell/src/main.cpp")
_prefs581 = read("shell/src/shellprefs.h")
check("D477 VM stand-down overrides ignored without harness",
      "unset GLASS_VM_EFFECTS GLASS_CANVAS_BACKDROP" in _sess581
      and "batch581" in _sess581
      and "GLASS_SHELL_TEST_HARNESS" in _main581
      and "GLASS_SHELL_TEST_HARNESS" in _prefs581
      and "batch581" in read("scripts/check-compat-perf.py"))

# batch582 guard
# --- (renumbered, batch582) Contacts testing579 F1-F13 (frontend batch582):
# unsaved edits auto-save/ask, sidebar+detail scroll, material
# law surfaces, responsive minimum, honest search states +
# notes search + Esc-clear, Ctrl+F/N/Delete/Return, live Prefs,
# elided header + multiline notes, first/neighbour selection,
# stale error cleared, duplicate disambiguator + initials,
# dead menu items fixed, header AT name.
_c582 = read("apps/glass-contacts/qml/Main.qml")
_b582 = read("apps/glass-contacts/src/backend.cpp")
_h582 = read("apps/glass-contacts/src/backend.h")
check("D478 contacts F1-F13 fixes stay",
      "function requestOpen" in _c582 and "discardAlert" in _c582
      and "sideFlick" in _c582 and "detailFlick" in _c582
      and "Theme.contentSurface" in _c582
      and "Theme.sidebarGlass" in _c582
      and "#17171c" not in _c582 and "#ececf0" not in _c582
      and "sidebarW" in _c582 and "No results" in _c582
      and "onEscapePressed" in _c582
      and 'sequence: "Ctrl+F"' in _c582
      and 'sequence: "Ctrl+N"' in _c582
      and "Key_Delete" in _c582 and "onAccepted: win.saveCurrent()" in _c582
      and "Connections { target: Prefs" in _c582
      and "elide: Text.ElideRight" in _c582
      and "TextEdit" in _c582 and "ensureSelectedVisible" in _c582
      and "clearError" in _c582 and "clearError" in _b582
      and "clearError" in _h582
      and 'QStringLiteral("notes")' in _b582
      and "rowLabel" in _c582 and r"split(/\s+/)" in _c582
      and "enabled: win.selectedId.length > 0" in _c582
      and "Accessible.name: text" in _c582)

# batch586 guard
# --- (renumbered, batch586) QA initial-state env hooks offscreen-only
# (security batch586): GLASS_CLOCK_STATE / GLASS_NOTES_STATE /
# GLASS_PHOTOS_STATE / GLASS_REM_STATE were honoured from the
# leaked session env in production (Notes deleted/lock sheet,
# Photos first-photo info/multiselect/Live Text, Reminders
# inspector, Clock alarm editor). Armed only offscreen with
# GLASS_SCREENSHOT, like scripts/screenshots.sh. Renumber by
# landing order vs READY pile, never force.
_qa586 = {
    "apps/glass-clock/src/backend.cpp": "GLASS_CLOCK_STATE",
    "apps/glass-notes/src/backend.cpp": "GLASS_NOTES_STATE",
    "apps/glass-photos/src/backend.h": "GLASS_PHOTOS_STATE",
    "apps/glass-reminders/src/backend.cpp": "GLASS_REM_STATE",
}
check("D479 QA state hooks offscreen+screenshot only (batch586)",
      all("QT_QPA_PLATFORM" in read(f).rsplit(env, 1)[0][-500:]
          and "offscreen" in read(f).rsplit(env, 1)[0][-500:]
          and "GLASS_SCREENSHOT" in read(f).rsplit(env, 1)[0][-500:]
          for f, env in _qa586.items()))

# batch587 guard
# --- (renumbered, batch587) Voice Memos testing584 F1-F13 (frontend587 Dec 24):
# record circle keyboard/AT + Ctrl+R, responsive rows/Delete,
# selection + open/reveal/copy-path, arrow/Delete-key list nav,
# contentSurface + dangerText, live Prefs flip, Stopping state +
# close-while-recording guard, tool NOTIFY + refresh re-probe/
# stale-error clear, SidebarItem PlainText (identical hunk to
# batch577 -- dedupe at landing), hours elapsed, human sizes +
# duplicate disambiguator, Record/Open/Delete menus, per-memo
# Delete AT names + mic icon empty state. Renumber D314 +
# glass-recorder pkgrel 13 by landing order vs READY pile
# (batch473 also claims recorder 13, batch577 glass-ui),
# never force.
_rec587 = read("apps/glass-recorder/qml/Main.qml")
_recb587 = read("apps/glass-recorder/src/backend.cpp")
_rech587 = read("apps/glass-recorder/src/backend.h")
check("D480 Voice Memos F1-F13 keyboard/responsive/material/stopping",
      "activeFocusOnTab: true" in _rec587
      and 'sequence: "Ctrl+R"' in _rec587
      and "Accessible.name: Recorder.stopping" in _rec587
      and "batch1137" in _rec587  # body paints contentSurface, no duplicate surface
      and "#17171c" not in _rec587 and "#ececf0" not in _rec587
      and "Theme.dangerText" in _rec587
      and "Connections { target: Prefs" in _rec587
      and "Stopping…" in _rec587 and "closeGuard" in _rec587
      and "selectedPath" in _rec587 and "Key_Delete" in _rec587
      and "onDoubleClicked" in _rec587
      and "width: 620" not in _rec587 and "width: 640" not in _rec587
      and "sizeText" in _rec587 and "rowLabel" in _rec587
      and 'icon: "mic"' in _rec587
      and "Q_PROPERTY(bool stopping" in _rech587
      and "Q_PROPERTY(QString tool READ tool NOTIFY changed)" in _rech587
      and "tool READ tool CONSTANT" not in _rech587
      and "void RecorderBackend::refreshList()" in _recb587
      and "m_tool = trustedRecorderTool();" in _recb587
      and "sizeBytes" in _recb587
      and "openRecording" in _recb587 and "revealRecording" in _recb587
      and "copyPath" in _recb587
      and "textFormat: Text.PlainText" in read(
          "apps/glass-ui/qml/SidebarItem.qml")
      and "signal doubleClicked()" in read(
          "apps/glass-ui/qml/SidebarItem.qml"))

# batch592 guard
# --- (renumbered, batch592) spreadsheet frontend592 (testing589 F1-F12): no silent
# data loss (undo/dirty/confirms), PlainText cells, sticky headers,
# formula percent/exponent/COUNT semantics, explicit file format.
_sheet592 = read("apps/glass-spreadsheet/qml/Main.qml")
_be592 = read("apps/glass-spreadsheet/src/backend.cpp")
check("D481 spreadsheet undo/dirty/confirms/PlainText/sticky/formula semantics",
      "function undo()" in _sheet592 and "closeGuard" in _sheet592
      and "overwriteAlert" in _sheet592 and "commitPending" in _sheet592
      and _sheet592.count("textFormat: Text.PlainText") >= 5
      and "GlassScrollBar" in _sheet592 and "ensureVisible" in _sheet592
      and "COUNTA" in _be592 and "truncated" in _be592
      and "formula592-test.cpp" in
          read("apps/glass-spreadsheet/tests/run-formula592-test.sh"))

# batch593 guard
# --- (renumbered, batch593) Sort Lines non-ASCII digits (backend593): digit runs
# compare by digitValue(), not code point, so Arabic-Indic /
# Devanagari digits sort by value and their zero strips.
_linesort316 = read("apps/glass-text/src/linesort.h")
check("D482 sort lines digits by value not code point",
      "digitValue() == 0" in _linesort316
      and "fa[iNum + k].digitValue()" in _linesort316
      and "fb[jNum + k].digitValue()" in _linesort316)

# batch596 guard
# --- (renumbered, batch596) shell dictation recording cap + transcribe
# watchdog (security batch596): startRecording had no
# duration cap (Translate caps dictation at 60 s), so a
# forgotten mic stayed live while pw-record grew the
# tmpfs wav without bound, and finishDictation's
# whisper-cli had no watchdog, wedging Transcribing
# forever. 60 s cap auto-stops like a user stop (spoken
# minute still transcribed, SIGTERM-ignoring recorder
# killed after 3 s); 5 min watchdog kills only the
# recogniser, honest timed-out status, wav removed,
# stale finished handler cannot overwrite it.
# Renumber by landing order vs READY pile, never force.
_sys596 = read("shell/src/systemcontroller.cpp")
_hdr596 = read("shell/src/systemcontroller.h")
check("D483 shell dictation cap + transcribe watchdog",
      "m_dictCapTimer" in _hdr596
      and "m_dictTranscribeTimer" in _hdr596
      and "glassDictationCap" in _sys596
      and "m_dictCapTimer.setInterval(60000)" in _sys596
      and "m_dictCapTimer.start()" in _sys596
      and "m_dictCapTimer.stop()" in _sys596
      and "glassDictationTranscribeTimeout" in _sys596
      and "m_dictTranscribeTimer.setInterval(300000)"
          in _sys596
      and "m_dictTranscribeTimer.start()" in _sys596
      and "m_dictTranscribeTimer.stop()" in _sys596
      and "Transcription timed out" in _sys596
      and "batch596" in read("shell/tests/consumer-test.cpp"))

# batch597 guard
# --- (renumbered, batch597) messages frontend597 (testing594 F1-F14): delete
# confirms + honours backend return, per-conversation drafts,
# responsive 420x320, in-window error banner, material law
# (pure content + frosted flush sidebar), search grammar,
# PlainText hugging bubbles, menus/context/shortcuts, duplicate
# hint, no scroll yank + scrollbars, live Prefs, disabled
# states, bubble Accessible, decluttered header/preview.
# Renumber by landing order vs READY pile (D315-D317 claimed),
# glass-messages pkgrel likewise vs security486, never force.
_msg597 = read("apps/glass-messages/qml/Main.qml")
check("D484 messages confirm/drafts/responsive/error/material/search/PlainText",
      "deleteAlert" in _msg597 and "confirmDelete" in _msg597
      and "if (Messages.deleteConversation(id))" in _msg597
      and "property var drafts" in _msg597
      and "sidebarWidth" in _msg597 and "GlassSidebar" in _msg597
      and "Theme.contentSurface" in _msg597
      and "sidebarPaneWidth" in _msg597
      and "errorBanner" in _msg597 and "No results" in _msg597
      and _msg597.count("textFormat: Text.PlainText") >= 8
      and "appMenus" in _msg597 and "convMenu" in _msg597
      and "already exists" in _msg597
      and "_stickBottom" in _msg597
      and _msg597.count("GlassScrollBar") >= 2
      and "function applyPrefs()" in _msg597
      and "Accessible.role: Accessible.StaticText" in _msg597
      and "Messages.storagePath" not in _msg597
      and "· local only" not in _msg597)

# batch598 guard
# --- (renumbered, batch598) identifier acronym boundary (backend598): an acronym
# run ends before the capital starting the next word, so
# XMLHttpRequest converts as XML + Http + Request.
_depth2_318 = read("apps/glass-text/src/depth2.h")
check("D485 identifier words split acronym boundary",
      "acronymEnd" in _depth2_318
      and "in[i + 1].isLower()" in _depth2_318
      and "XMLHttp -> XML + Http" in _depth2_318)

# batch600 guard
# --- (renumbered, batch600) shipped Installer metainfo carries stock icon
# (packaging600 AppStream census): every other shipped app
# metainfo (21/21) has <icon type="stock">id</icon>; the
# Installer's was missing though its icon ships in-package
# and the desktop Icon= names it, so Store metainfo merge
# showed it iconless. Renumber by landing order vs READY
# D315-D317 pile, never force.
_inst600 = read("apps/glass-installer/data/org.glassos.Installer.metainfo.xml")
check("D486 installer metainfo stock icon present",
      '<icon type="stock">org.glassos.Installer</icon>' in _inst600
      and "Icon=org.glassos.Installer" in read(
          "apps/glass-installer/data/org.glassos.Installer.desktop"))

# batch601 guard
# --- (renumbered, batch601) notification Notify intake caps (security
# batch601): sender-controlled app/icon/summary/body/
# actions/category/desktop-entry bounded before storage,
# markup strip, slugify or policy-cache keying; policy
# cache itself bounded. Renumber by landing order.
_notif601 = read("shell/src/notificationserver.cpp")
check("D487 notification intake caps + bounded policy cache",
      "glassNotifCap" in _notif601
      and "appName.left(128)" in _notif601
      and "appIcon.left(512)" in _notif601
      and "summary.left(512)" in _notif601
      and "body.left(4096)" in _notif601
      and "item.actions.size() < 8" in _notif601
      and "m_policyCache.size() >= 256" in _notif601)

# batch602 guard
# --- (renumbered, batch602) Code editor (frontend602, testing599 F1-F14):
# unsaved edits never silently discarded, gutter shares the
# editor line height, output PlainText+selectable, language
# by case-insensitive extension, empty-path check before
# cleanPath, material law sidebar/content, Prefs live flip.
_code602 = read("apps/glass-code/qml/Main.qml")
_codebe602 = read("apps/glass-code/src/backend.cpp")
check("D488 code dirty guard, gutter metric, plain output, material law",
      "dirtyAlert" in _code602 and "closeGuard" in _code602
      and '"Ctrl+S"' in _code602 and '"Ctrl+F"' in _code602
      and "editorLineHeight" in _code602
      and "lineHeightMode: Text.FixedHeight" in _code602
      and "TextEdit.PlainText" in _code602
      and "Theme.contentSurface" in _code602
      and "sidebarPaneWidth" in _code602
      and "appMenus" in _code602 and "recentMenu" in _code602
      and "function applyPrefs()" in _code602
      and "languageForPath" in _code602
      and "path.trimmed().isEmpty()" in _codebe602
      and '"#17171c"' not in _code602)

# batch604 guard
# --- (renumbered, batch604) Camera re-encode exports pad odd dimensions to even
# (backend604 Dec 25): libx264/yuv420p refuses width/height not
# divisible by 2, so odd-sized clips could never effect-export
# or accurate-trim to mp4/mov/mkv/m4v. Both H.264 chains pad
# ceil to even; VP9/copy unchanged. Renumber by landing order
# vs READY pile (D321 claimed in parallel), never force.
_ve604 = read("apps/glass-camera/src/videoeffect.h")
_tr604 = read("apps/glass-camera/src/trim.h")
check("D489 camera x264 exports pad odd dimensions to even",
      "pad=ceil(iw/2)*2:ceil(ih/2)*2" in _ve604
      and "pad=ceil(iw/2)*2:ceil(ih/2)*2" in _tr604
      and "odd-dimension mono export lands"
          in read("apps/glass-camera/tests/videoeffect-test.cpp"))

# batch606 guard
# --- (renumbered, batch606) polkit auth-dialog text intake (security batch606):
# requester-supplied polkit.message/icon_name and PAM
# prompt/error/info render PlainText only, capped and
# bidi/control-stripped via polkittext.h; icon is a bounded
# theme name, never a path. Renumber by landing order vs
# READY pile (D320 landing, D319 batch601), never force.
_pol606 = read("shell/src/polkitagent.cpp")
_polh606 = read("shell/src/polkittext.h")
check("D490 polkit dialog plain capped text, theme icon only",
      _pol606.count("setTextFormat(Qt::PlainText)") >= 6
      and "glassPolkitText(message, 512)" in _pol606
      and "glassPolkitText(actionId, 256)" in _pol606
      and "glassPolkitIconName(iconName)" in _pol606
      and "0x202A" in _polh606 and "0x2066" in _polh606
      and "m_message->setText(message)" not in _pol606
      and "QIcon::fromTheme(iconName)" not in _pol606)

# batch607 guard
# --- (renumbered, batch607) Podcasts frontend batch607 (testing603 F1-F14):
# unsubscribe target snapshot, PlainText feed strings, Prefs
# live-bind, generation-guarded fetch, honest save/load/link
# errors, http warning, refresh wording, truncation note.
_pod607 = read("apps/glass-podcasts/qml/Main.qml")
_pod607b = read("apps/glass-podcasts/src/backend.cpp")
check("D491 podcasts F1-F14 frontend fixes",
      "win.unsubUrl" in _pod607 and "menuSub ?" not in _pod607
      and _pod607.count("Text.PlainText") >= 8
      and "function onDarkChanged" in _pod607
      and "batch1137" in _pod607  # body paints contentSurface, no duplicate surface
      and "GlassSidebar" in _pod607 and "GlassScrollBar" in _pod607
      and "m_generation" in _pod607b
      and "plain http" in _pod607b
      and "episodes were kept" in _pod607b
      and "could not be saved" in _pod607b
      and "m_truncated" in _pod607b)

# batch608 guard
# --- (renumbered, batch608) Music album identity is canonically equivalent
# (backend608 Dec 25): albumgroup key was simplified().toLower()
# only, so NFC vs NFD tags (macOS-origin decomposed accents) and
# sharp s / ff ligature / final sigma variants split one album
# into two. Key now NFC + case-fold + explicit full-fold
# expansions. Renumber by landing order vs READY pile (D320
# landing, D321/D322 claimed in parallel), never force.
_ag608 = read("apps/glass-music/src/albumgroup.h")
check("D492 music album key NFC + case-fold identity",
      "NormalizationForm_C" in _ag608
      and "toCaseFolded()" in _ag608
      and "0x00df" in _ag608
      and "NFC vs NFD tags are one album"
          in read("apps/glass-music/tests/albumgroup-test.cpp"))

# batch610 guard
# --- (renumbered, batch610) mimeapps defaults must resolve on INSTALLED systems
# (packaging610): glass-shell ships etc/xdg/mimeapps.list, but
# mpv/okular/gwenview were profile-only, so 19/43 defaults
# dead-ended after install (live ISO was fine). The handler
# packages must ride glass-shell depends (install closure +
# existing-install updates), not just the ISO profile.
_mime323 = read("profile/airootfs/etc/xdg/mimeapps.list")
_shell323 = read("packaging/glass-shell/PKGBUILD")
check("D493 mimeapps external handlers in glass-shell depends",
      all(h in _mime323 for h in ("mpv.desktop",
                                  "org.kde.gwenview.desktop",
                                  "application/pdf=org.glassos.Preview.desktop",
                                  "application/epub+zip=org.glassos.Preview.desktop"))
      and "org.kde.okular.desktop" not in _mime323
      and all(f"'{p}'" in _shell323 for p in ("mpv", "okular", "gwenview")))

# --- DocViewer Dec 26: hidden system Preview handler ---
# glass-preview must stay NoDisplay (never Launcher/app lists),
# trusted-only like every glass-* program, the mimeapps
# default for documents, and OpenWith must keep NoDisplay
# handlers launchable while allApps excludes them.
check("DocViewer hidden Preview handler, document defaults",
      "NoDisplay=true" in read("apps/glass-files/data/org.glassos.Preview.desktop")
      and 'QStringLiteral("glass-preview")' in shell_trusted
      and "application/pdf=org.glassos.Preview.desktop" in read("profile/airootfs/etc/xdg/mimeapps.list")
      and "org.kde.okular.desktop" not in read("profile/airootfs/etc/xdg/mimeapps.list")
      and "scanCached(roots)" in read("apps/glass-files/src/openwith.cpp")
      and "if (!app.noDisplay) out.append(app)" in read("apps/glass-files/src/openwith.cpp"))

# batch611 guard
# --- (renumbered, batch611) Store catalog image URLs judged (security611):
# remote-supplied AppStream icon/screenshot/thumbnail URLs
# went verbatim into QML Image (thumbnail unchecked: file://,
# http loopback/LAN/link-local, credentialed); Discover rows
# also carried remote icons despite the documented
# withholding. Public-https-only helper + shotRows judging +
# Discover withholding now. Renumber by landing order vs
# READY pile, never force.
_store611 = read("apps/glass-store/src/appstream.cpp")
_store611h = read("apps/glass-store/src/storeimageurl.h")
check("D494 store catalog image URLs public-https judged",
      "glassStoreImageUrl" in _store611h
      and "storeimageurl::glassStoreImageUrl(icon.name)" in _store611
      and _store611.count("shotRows(c)") == 2
      and "s.thumbnail}" not in _store611
      and 'startsWith(QStringLiteral("https://"))' in _store611
      and "batch611" in read(
          "apps/glass-store/tests/appstream_test.cpp"))

# batch612 guard
# --- (renumbered, batch612) Maps pin coordinates finite + strict (frontend612):
# testing609 F1 -- empty/junk/comma coordinates became pins
# (parseFloat NaN/partial, range-only validate() passes NaN).
# QML strict whole-field parse + backend std::isfinite, delete
# confirms naming the pin, success clears stale error (F10).
_maps612 = read("apps/glass-maps/qml/Main.qml")
_maps612b = read("apps/glass-maps/src/backend.cpp")
check("D495 Maps coordinates strict finite, delete confirms",
      "function parseCoord" in _maps612
      and "parseFloat(latField" not in _maps612
      and "std::isfinite(lat)" in _maps612b
      and "std::isfinite(lon)" in _maps612b
      and "function askDelete" in _maps612
      and "success clears a stale error" in _maps612b
      and "batch612" in _maps612)

# batch613 guard
# --- (renumbered, batch613) icalendar date-time exact grammar (backend613):
# parseDateTime prefix-parsed values -- "+0530" offset read as
# floating local, VALUE=DATE dropped a date-time's time into
# all-day, trailing junk ignored. Exact forms only; offset is
# converted to the UTC instant. Renumber by landing order.
_ical613 = read("apps/glass-calendar/src/icalendar.cpp")
check("D496 icalendar date-time exact grammar",
      "batch613" in _ical613
      and "addSecs(-offsetSeconds)" in _ical613
      and "v.left(8)" in _ical613
      and 'QStringLiteral("yyyyMMdd")' in _ical613
      and "batch613" in read(
          "apps/glass-calendar/tests/ics-test.cpp"))

# batch616 guard
# --- (renumbered, batch616) concealed clipboard never archived/spoken
# (security batch616): noteClipboard archived clip->text()
# verbatim into persistent QSettings search/clipboardHistory
# (rendered in Search) and noteSelection would speak it --
# password-manager copies marked x-kde-passwordManagerHint /
# concealed / transient types persisted in plaintext on disk.
# clipboardconceal.h judges the format list; a concealed copy
# also purges the same string archived from an earlier plain
# copy. Renumber by landing order vs READY pile (batch611
# also claims D402+), never force.
_conceal616 = read("shell/src/clipboardconceal.h")
_sys616 = read("shell/src/systemcontroller.cpp")
check("D497 concealed clipboard not archived or spoken",
      "passwordmanagerhint" in _conceal616
      and "concealedtype" in _conceal616
      and "transienttype" in _conceal616
      and "batch616" in _conceal616
      and _sys616.count("glassClipboardConcealed(md->formats())") == 2
      and "hist.removeAll(secret)" in _sys616
      and "batch616" in read(
          "shell/tests/clipboardconceal-test.cpp"))

# batch617 guard
# --- (renumbered, batch617) Browser share/bookmark/history honesty (frontend617):
# testing614 F1/F7/F10 -- Share sent a stale history page for
# bare-host/search/empty input, bookmarks duplicated with raw
# typed titles, failed opens were recorded as visited. One
# normalizeInput for Go/Share/Bookmark, dedupe, history only
# after a successful open. Renumber by landing order.
_br617 = read("apps/glass-browser/qml/Main.qml")
_br617b = read("apps/glass-browser/src/backend.cpp")
check("D498 Browser share normalises, dedupe, history on success",
      "Browser.normalizeInput(address.text)" in _br617
      and "normalizeInput" in _br617b
      and "record history only after" in _br617b
      and "never duplicate a URL" in _br617b
      and "function applyPrefs" in _br617
      and "batch617" in _br617)

# batch618 guard
# --- (renumbered, batch618) podcasts extension-namespace fields (backend618):
# itunes:title/summary/subtitle share local names with core
# RSS fields; matching local names only let extension values
# replace/block core title/description by element order, and
# an empty core title dropped the episode. Core wins,
# extension is fallback only. Renumber by landing order vs
# READY pile (613/616 also claim D402), never force.
_fp618 = read("apps/glass-podcasts/src/feedparse.h")
check("D499 podcasts core feed fields beat extension namespaces",
      "namespaceUri" in _fp618
      and "epFallbackTitle" in _fp618
      and "epFallbackSummary" in _fp618
      and "feedFallbackTitle" in _fp618
      and "batch618" in _fp618
      and "batch618" in read(
          "apps/glass-podcasts/tests/feedparse-test.cpp"))

# batch621 guard
# --- (renumbered, batch621) wayvnc screen sharing never unauthenticated
# (security batch621): the wayvnc fallback unit ran bare
# wayvnc -- all interfaces, no auth, anyone on the network
# could view/control the desktop. Explicit --config with
# enable_auth=true + generated owner-only password now;
# password surfaced in the Sharing row. Renumber by landing
# order vs READY pile (D402 claimed by batch616), never force.
_sb621 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D500 wayvnc screen sharing requires authentication",
      "enable_auth=true" in _sb621
      and "--config=%2" in _sb621
      and "batch621" in _sb621
      and "ExecStart=%1\\n" not in _sb621
      and "batch621" in read(
          "apps/glass-settings/tests/"
          "screensharing-auth-test.cpp"))

# batch622 guard
# --- (renumbered, batch622) Mail save honesty + header safety (frontend622):
# compose/account saves validate like the mailto intake
# (recipient/host, CR/LF stripped), refuse empty/wipe, dedupe
# exact drafts, and roll back + report failure instead of
# faking success; QML prompts on unsaved compose, scrolls the
# draft list with pinned error, PlainText subjects, no faded
# Send. Renumber by landing order vs READY pile (D402/D403
# claimed), never force.
_mail622 = read("apps/glass-mail/src/backend.cpp")
_mailq622 = read("apps/glass-mail/qml/Main.qml")
check("D501 Mail saves honest, validated, unsaved prompt",
      "batch622" in _mail622
      and "validHost" in _mail622
      and "cleanComposeBody" in _mail622
      and "m_drafts = before" in _mail622
      and "bool MailBackend::saveAccount" in _mail622
      and "function applyPrefs" in _mailq622
      and "composeDirty" in _mailq622
      and "GlassSegmented" in _mailq622
      and "Theme.contentSurface" in _mailq622
      and 'label: qsTr("Send")' not in _mailq622)

# batch623 guard
# --- (renumbered, batch623) world-clock meeting gap/overlap (backend623): Qt's
# QDateTime(date, time, zone) is invalid in a spring-forward
# gap and picks the second fall-back occurrence, so meeting
# conversion fabricated gap rows and contradicted its own
# "first occurrence" note. Candidates are now resolved from
# the offsets in force near the wall time; none = refused,
# earliest converts. Renumber by landing order vs READY pile
# (D402 also claimed by 613/616/618), never force.
_wc623 = read("apps/glass-clock/src/worldclock.cpp")
check("D502 world-clock meeting gap refused, overlap first",
      "batch623" in _wc623
      and "nextTransition(cursor)" in _wc623
      and "candidate < picked" in _wc623
      and "QDateTime picked(date, time, source)" not in _wc623
      and "batch623" in read(
          "apps/glass-clock/tests/worldclock-test.cpp"))

# batch626 guard
# --- (renumbered, batch626) login-item symlink write-through (security
# batch626): addLoginItem's QFile::exists was blind to a
# dangling autostart symlink and its truncating write created
# the link target outside ~/.config/autostart;
# setLoginItemEnabled truncated through a link to an existing
# file; removeLoginItem could not remove a dangling link.
# Entries are now replaced themselves (temp + rename, or
# link() no-replace on add) and targets stay byte-exact.
# Renumber by landing order vs READY pile, never force.
_login626 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D503 login-item writes never follow autostart symlinks",
      "writeLoginItemFile" in _login626
      and "autostartEntryExists" in _login626
      and "::rename(tmpl.constData(), dest.constData())" in _login626
      and "::link(tmpl.constData(), dest.constData())" in _login626
      and "batch626" in _login626
      and "batch626" in read(
          "apps/glass-settings/tests/login-item-symlink-test.cpp"))

# batch627 guard
# --- (renumbered, batch627) Passwords testing624 F1-F14 (frontend batch627):
# masked secret/TOTP cleared on lock, Add gated title+secret,
# named purge confirm, code behind auto-hiding reveal, separate
# code-secret surface, live Prefs, contentSurface. Renumber by
# landing order vs READY pile (D402-D404 claimed), never force.
_pw627 = read("apps/glass-passwords/qml/Main.qml")
_pwb627 = read("apps/glass-passwords/src/backend.cpp")
check("D504 Passwords F1-F14 masked/gated/named-confirm",
      "batch627" in _pw627
      and _pw627.count("TextInput.Password") >= 4
      and "function lockVault()" in _pw627
      and "revealTimer" in _pw627
      and "batch1137" in _pw627  # body paints contentSurface, no duplicate surface
      and "Theme.sidebarGlass" in _pw627
      and "Theme.dangerText" in _pw627
      and "#17171c" not in _pw627
      and "⚿" not in _pw627
      and "QString PasswordsBackend::addEntry" in _pwb627
      and "updateEntry" in _pwb627
      and "Give the entry a title first." in _pwb627)

# batch628 guard
# --- (renumbered, batch628) Music lyrics LRC numeric parsing (backend628):
# [offset:] is file-controlled; timeMs - LLONG_MIN signed-
# overflowed and wrapped every line to 0, and non-ASCII
# decimal digits passed QChar::isDigit() then toInt() to 0,
# syncing at 0:00. Saturating shift + ASCII-only digits.
# Renumber by landing order vs READY pile, never force.
_lyr628 = read("apps/glass-music/src/lyrics.cpp")
check("D505 lyrics offset saturates, stamps ASCII digits",
      "batch628" in _lyr628
      and "numeric_limits<qint64>::max()" in _lyr628
      and "c < QLatin1Char('0')" in _lyr628
      and "!c.isDigit()" not in _lyr628
      and "offset extreme saturates" in read(
          "apps/glass-music/tests/lyrics-test.cpp"))

# batch631 guard
# --- (renumbered, batch631) root curl https-only, no curlrc (security batch631):
# installer (root) fetches the UNSIGNED dependency manifest with
# curl -L and the package sha256 values come from that manifest,
# so TLS is the only authenticity; bare curl followed https ->
# http/ftp redirect downgrades and read ~/.curlrc first (planted
# insecure/proxy/output). Settings autotz root timer curl same.
# -q first + --proto/--proto-redir =https at all 7 sites.
# Renumber by landing order vs READY pile, never force.
_inst631 = read("apps/glass-installer/src/backend.cpp")
_pers631 = read("apps/glass-settings/src/personalinputbackend.cpp")
check("D506 root curl https-only no curlrc",
      _inst631.count('"--proto", "=https"') == 6
      and _inst631.count('"--proto-redir", "=https"') == 6
      and _inst631.count('{"curl", "-q", "-fsSL"') == 4
      and _inst631.count('args = {"-q", "-fsSL"') == 2
      and "-q -fsS --proto '=https'" in _pers631
      and "--proto-redir '=https'" in _pers631
      and "batch631" in _inst631 and "batch631" in _pers631
      and "batch631" in read(
          "apps/glass-installer/tests/curl-https-test.py"))

# batch632 guard
# --- (renumbered, batch632) Screenshot testing629 F-items (frontend batch632):
# markup Return opens the overlay (never captures unseen), marks
# normalised to the painted image, both drags handle onCanceled,
# text drafts commit instead of vanishing, inapplicable controls
# removed not faded, Ctrl+C/Z/1-5 cannot steal text/overlay state,
# Prefs flips reach an open window. Renumber by landing order
# vs READY pile (D402-D405 claimed), never force.
_ss632 = read("apps/glass-screenshot/qml/Main.qml")
check("D507 Screenshot Return overlay, image marks, cancel drags",
      _ss632.count("onActivated: win.openOverlay(false)") == 2
      and "onActivated: win.startCapture()" not in _ss632
      and _ss632.count("onCanceled:") >= 2
      and "width: shotImg.paintedWidth; height: shotImg.paintedHeight" in _ss632
      and "function commitTextDraft()" in _ss632
      and "visible: win.imageReady && win.strokes.length > 0" in _ss632
      and "enabled: win.captureOverlay" in _ss632
      and "function onGlassAlphaChanged() { win.applyPrefs() }" in _ss632
      and "minimumWidth: 760" in _ss632)

# batch633 guard
# --- (renumbered, batch633) calculator operand percent (backend633): a percent
# consumed inside an exponent/radical/fraction/modulo operand
# (200 + 2^50%) is not the trailing percent of the additive
# term and must not become a percent of the left operand
# (gave 300, not 201.414...). Renumber by landing order vs
# READY pile, never force.
_calc633 = read("apps/glass-calculator/src/backend.cpp")
check("D508 calculator operand percent not percent-of-base",
      _calc633.count("batch633") >= 4
      and "200 + 2^50%" in _calc633
      and "batch633" in read(
          "apps/glass-calculator/tests/unit-test.cpp"))

# batch636 guard
# --- (renumbered, batch636) installed configuration profile never world-readable
# (security batch636): installProfile root script chmodded the
# .mobileconfig 0644 in a default-umask /etc/vision/profiles --
# Wi-Fi/VPN/PKCS#12 secrets readable by every other local
# account. File 0640 + folder 0750 grouped to the installing
# user's primary group via PKEXEC_UID, root group fail-closed.
# Renumber by landing order vs READY pile (D402-D405 claimed),
# never force.
_pib636 = read("apps/glass-settings/src/personalinputbackend.cpp")
_i636 = _pib636.index("void PersonalInputBackend::installProfile")
_blk636 = _pib636[_i636:_pib636.index("\nvoid PersonalInputBackend::", _i636 + 10)]
check("D509 installed profile 0640 in 0750 folder, PKEXEC_UID group",
      "chmod 0640" in _blk636
      and "chmod 0750" in _blk636
      and "PKEXEC_UID" in _blk636
      and "chmod 0644" not in _blk636
      and "batch636" in _blk636
      and "batch636" in read(
          "apps/glass-settings/tests/profile-permissions-test.py"))

# batch637 guard
# --- (renumbered, batch637) Terminal testing634 F-items (frontend637): broadcast
# typed input, visible paste warning, per-tab resize geometry,
# find in rendered plain-text space, close-focus drift, nested
# split grid, find-field shortcut gate, no auto-repeat, hidden
# chrome tab stops, pane context menu/middle paste, xterm ctrl
# punctuation + IME TextInput, scrollable tab strip, dead-pane
# pill + unique failed sids, live appearance/glassAlpha/IC/RTL.
# Renumber by landing order vs READY pile, never force.
_term637 = read("apps/glass-terminal/qml/Main.qml")
_tal637 = read("apps/glass-terminal/qml/TextAreaLike.qml")
check("D510 Terminal broadcast/status/geometry/find/close/split",
      "function writePane(sid, data)" in _term637
      and "win.writePane(sid, seq)" in _term637
      and "function showStatus(msg)" in _term637
      and "win.pokeChrome(6000)" in _term637
      and "paneColsFor(win.tabs[i])" in _term637
      and "view0.plainText()" in _term637
      and "function plainText()" in _tal637
      and "if (idx < win.current) win.current--" in _term637
      and "if (paneIdx < nt.active) nt.active--" in _term637
      and "Four panes is the limit" in _term637
      and "t.cols" in _term637 and "t.rows" in _term637)
check("D511 Terminal keys/chrome/menu/tabs/theme",
      "enabled: !win.textFieldFocused" in _term637
      and "event.isAutoRepeat" in _term637
      and "activeFocusOnTab: win.chromeShown" in _term637
      and "activeFocusOnTab: win.profileOpen" in _term637
      and "GlassContextMenu { id: paneMenu" in _term637
      and "Qt.MiddleButton" in _term637
      and "Key_BracketLeft" in _term637
      and "TextInput { id: cmd" in _term637
      and "id: tabFlick" in _term637
      and "nextFakeSid" in _term637
      and "onDarkChanged" in _term637
      and "Theme.glassAlpha" in _term637
      and "LayoutMirroring.enabled" in _term637
      and "interval: 450" in _term637)

# batch638 guard
# --- (renumbered, batch638) EXIF rational range checks (backend batch638):
# file-controlled EXIF rationals are range-checked before
# formatting -- the exposure reciprocal must not qRound-wrap
# past INT_MAX ("1/-2147483648 s"), absurd aperture/focal/ISO/
# altitude values are omitted, and GPS minutes/seconds past 59
# never place the photo. Renumber by landing order vs READY
# pile (D402-D407 claimed), never force.
_exif638 = read("apps/glass-photos/src/exif.cpp")
check("D512 EXIF rationals range-checked before formatting",
      "batch638" in _exif638
      and "std::llround(1.0 / v)" in _exif638
      and "qRound(1.0 / v)" not in _exif638
      and "dms[1] >= 60" in _exif638
      and "batch638" in read("apps/glass-photos/tests/exif-test.cpp"))

# batch641 guard
# --- (renumbered, batch641) shell kdeconnect fixture hook harness-gated
# (security batch641): GLASS_SHELL_KDECONNECT_CLI was honoured
# ungated in checkPhonePresence, and resolveForSpawn returns a
# non-trusted path verbatim, so a planted session-env value
# exec'd every presence tick and could hold the idle inhibitor
# (auto-lock suppression) with a fake reachable phone. Fixture
# only under GLASS_SHELL_TEST_HARNESS=1 + canonical temp path;
# production resolves real kdeconnect-cli in trusted dirs.
# Renumber by landing order vs READY pile, never force.
_kc641 = read("shell/src/systemcontroller.cpp")
check("D513 shell kdeconnect fixture harness-gated temp-only",
      "batch641" in _kc641
      and 'qEnvironmentVariable("GLASS_SHELL_TEST_HARNESS")' in _kc641
      and "exeIsHarnessFake(canon)" in _kc641
      and 'cli=qEnvironmentVariable("GLASS_SHELL_KDECONNECT_CLI")'
          not in _kc641
      and "batch641 planted kdeconnect fixture"
          in read("shell/tests/consumer-test.cpp"))

# batch642 guard
# --- (renumbered, batch642) GlassNavButtons batch642 (frontend, testing639 F1-F12):
# history menu/destination/shortcuts/focus-fallback/RTL/safe
# defaults must not regress. Renumber by landing order vs READY
# pile (D402-D409 claimed), never force.
_nav642 = read("apps/glass-ui/qml/GlassNavButtons.qml")
_icon642 = read("apps/glass-ui/qml/GlassIconButton.qml")
check("D514 nav capsule batch642 invariants",
      "property bool canBack: false" in _nav642
      and "backHistoryChosen" in _nav642
      and "LayoutMirroring" in _nav642
      and "focusFallback" in _icon642
      and "BackButton" in _icon642
      and "jumpBack" in read("apps/glass-files/src/filesmodel.cpp"))

# batch643 guard
# --- (renumbered, batch643) dictionary add never persists an unloadable store
# (backend643): loader refuses >8 MiB whole, addWord had no
# size check, so one huge pasted definition wiped every user
# word on next launch. Candidate serialised-size gate +
# compact write. Renumber by landing order vs READY pile,
# never force.
_dict643 = read("apps/glass-dictionary/src/backend.cpp")
check("D515 dictionary add rejects oversize store",
      "serializeList(candidate).size() > kMaxUserWordsBytes" in _dict643
      and "too long to save" in _dict643
      and "QJsonDocument::Compact" in _dict643
      and "batch643" in _dict643
      and "batch643 oversize definition rejected" in read(
          "apps/glass-dictionary/tests/storeduserwords-test.cpp"))

# batch646 guard
# --- (renumbered, batch646) OSC 7 cwd only from a local report (security
# batch646): oscDispatch took QUrl(payload).toLocalFile()
# verbatim, so output from ssh/a hostile file printing
# OSC 7 file://evil.example/<path> set the tab cwd and the
# next tab/split spawned its local shell there. File scheme
# + absolute path + empty/localhost/this-host authority only.
# Renumber by landing order vs READY pile (D402-D409 claimed),
# never force.
_vt646 = read("apps/glass-terminal/src/vtgrid.cpp")
check("D516 OSC 7 cwd local-host only",
      "batch646" in _vt646
      and "gethostname" in _vt646
      and 'url.scheme() == QStringLiteral("file")' in _vt646
      and "m_events.cwds.append(QUrl(payload).toLocalFile())"
          not in _vt646
      and "batch646" in read(
          "apps/glass-terminal/tests/vtgrid-test.cpp"))

# batch647 guard
# --- (renumbered, batch647) PortalPicker batch644 F1-F12 (frontend647): picker
# QML embedded in glass-file-portal (was in no binary, KDE
# fallback), Replace bound to exact path + disarmed on edit/
# folder, save name plain-only both layers, keyboard selection
# sync/type-ahead, directory highlighted=chosen, savefiles
# names+collisions shown, Esc/Return shortcuts, hidden/go/
# new-folder, AT rows/alert, sidebar cut-out + repo icons +
# live prefs, encoded folder URL + empty/error states,
# scrollbar/tooltip/bidi, RTL/drag/right-click/shift-range,
# stem select + filter chooser. Renumber by landing order vs
# READY pile (D402-D410 claimed), never force.
_picker647 = read("apps/glass-files/qml/PortalPicker.qml")
_portal647 = read("apps/glass-files/src/portalmain.cpp")
_cmake647 = read("apps/glass-files/CMakeLists.txt")
check("D517 PortalPicker F1-F12 fixed",
      "qt_add_resources(glass-file-portal" in _cmake647
      and "PortalPicker.qml above" not in _cmake647
      and "replacePath" in _picker647
      and "onFolderChanged" in _picker647
      and "saveTarget" in _portal647
      and "syncSelectionToCurrent" in _picker647
      and "typeAhead" in _picker647
      and "Portal.saveNames" in _picker647
      and "collisions" in _picker647
      and 'Shortcut { sequence: "Escape"' in _picker647
      and "onGlassAlphaChanged" in _picker647
      and "Theme.fileUrl(win.folder)" in _picker647
      and "EmptyState" in _picker647
      and "GlassScrollBar" in _picker647
      and "LayoutMirroring.enabled" in _picker647
      and "startSystemMove" in _picker647
      and "Portal.filterGroups" in _picker647
      and "selectStem" in _picker647
      and '"file://" + win.folder' not in _picker647
      and "saveTarget" in read(
          "apps/glass-files/tests/portalnames-test.cpp"))

# batch648 guard
# --- (renumbered, batch648) epoch converter range/fraction (backend648): a huge
# plain number cast double->qint64 out of range (UB) and showed
# a fabricated date; fractional seconds were dropped both ways.
# Refuse before the cast with the existing out-of-range error,
# keep milliseconds in the ISO output and fractional epoch
# seconds on the way back. Renumber by landing order vs READY
# pile (D402-D411 claimed), never force.
_depth2_648 = read("apps/glass-text/src/depth2.h")
check("D518 epoch converter refuses out-of-range cast",
      "Batch648: refuse before the cast" in _depth2_648
      and "9223372036854775808.0" in _depth2_648
      and "yyyy-MM-ddTHH:mm:ss.zzzZ" in _depth2_648
      and "batch648" in _depth2_648.lower()
      and "epoch huge millis refused" in read(
          "apps/glass-text/tests/depth2-test.cpp"))

# batch651 guard
# --- (renumbered, batch651) Translate online reply bounded (security
# batch651): translateOnline readAll()ed the service reply
# with no size bound and parseOnlineResponse joined every
# segment unbounded, though request text is capped at 2000
# chars. 1 MiB body / 64 Ki-char result / 8192 segments now,
# downloadProgress abort + NoLessSafe redirects. Renumber by
# landing order vs READY pile, never force.
_tr651 = read("apps/glass-translate/src/backend.cpp")
_lg651 = read("apps/glass-translate/src/languages.cpp")
check("D519 Translate online reply body and result bounded",
      "kMaxOnlineBodyBytes" in _tr651
      and "QNetworkReply::downloadProgress" in _tr651
      and "NoLessSafeRedirectPolicy" in _tr651
      and "body.size() > kMaxOnlineBodyBytes" in _lg651
      and "kMaxOnlineResultChars - result.size()" in _lg651
      and "batch651" in read(
          "apps/glass-translate/tests/translate-test.cpp"))

# batch652 guard (edit fragment applied to existing check above; orphan lines dropped: 5)
# --- (renumbered, batch652) banner expiry/AT/actions (frontend batch652):
# hover+lock hold, AT-reachable pills/badge, capped/deduped
# actions, reserved row, Options/swipe, debounce, earcon
# only-new, empty centre-only, RTL/narrow. Renumber D414 +
# glass-shell pkgrel 293 by landing order vs READY pile
# (D402-D413, pkgrel 292 claimed), never force. Hand-merge
# notificationserver.cpp with security601 intake caps.
_bt652 = read("shell/qml/BannerToasts.qml")
_nc652 = read("shell/qml/NotificationCard.qml")
_ns652 = read("shell/src/notificationserver.cpp")
check("D520 banner hold/AT/caps/options/rtl",
      "setBannerHeld" in _ns652 and "setBannersLocked" in _ns652
      and "bannerRemainingMs" in _ns652
      and "seenActionKeys" in _ns652 and "emptyText" in _ns652
      and "previousIds" in _bt652 and "maxStackHeight" in _bt652
      and "reserveActionRow" in _nc652
      and "GlassContextMenu" in _nc652
      and "Accessible.ignored: !root.bannerMode" in _nc652)

# batch653 guard
# --- (renumbered, batch653) Reminders quick-add tonight + explicit time
# (backend653): tonight stamped an explicit-looking 20:00, so
# "tonight 9pm" kept tonight in the title and rolled the bare
# time to tomorrow once past, and "9pm tonight" kept 9pm in
# the title at 20:00. Tonight now anchors today and defaults
# 20:00 only when no explicit time was said. Renumber by
# landing order vs READY pile (D402-D414 claimed), never force.
_rem653 = read("apps/glass-reminders/src/backend.cpp")
check("D521 reminders tonight explicit time wins",
      "bool tonight = false" in _rem653
      and "qp.tonight = true" in _rem653
      and "qp.tonight = probe.tonight" in _rem653
      and "if (qp.tonight && !qp.time.isValid())" in _rem653
      and "batch653" in _rem653
      and "batch653" in read(
          "apps/glass-reminders/tests/nl-test.cpp"))

# batch656 guard
# --- (renumbered, batch656) Terminal OSC 7 cwd percent-encoded (security
# batch656): the bash/zsh/fish shell integrations printed
# $PWD raw inside OSC 7 file://, so a directory name with
# BEL/ESC (extracted/cloned tree) terminated the report and
# injected the rest as terminal escape sequences at every
# prompt. Percent-encode per byte now. Renumber by landing
# order vs READY pile, never force.
for _sh656 in ("bash", "zsh", "fish"):
    _si656 = read(
        f"apps/glass-terminal/shell-integration/"
        f"glass-terminal.{_sh656}")
    check(f"D414 OSC 7 encoded in {_sh656} integration",
          "__glass_terminal_encode" in _si656
          and "batch656" in _si656
          and ']7;file://%s%s' in _si656)
check("D522 OSC 7 encoding test present",
      "batch656" in read(
          "apps/glass-terminal/tests/"
          "run-shell-integration-test.sh"))

# batch657 guard
# --- (renumbered, batch657) ToggleTile keyboard/dwell/AT (frontend batch657,
# testing654 F1-F12): held/modified Space-Return never
# auto-repeat-toggles (Space commits on release, Esc
# cancels), dwell+confirm-click cannot double-toggle,
# click focuses, arrows/Home/End/type-ahead move focus
# (panel scroll shortcuts yield), dwell resets across
# disable/hide/dwell-control flips, disabled tile is
# AT-unavailable with label readable (disc/glyph dim
# only), actionMode never announces checked, optimistic
# pending state stops double-emit, pressed shade RM/key
# safe, focus ring 2px/IC 3px, narrow/long/empty guarded
# with truncation tooltip, RTL mirrored. Renumber D416 +
# glass-shell pkgrel 294 by landing order vs READY pile
# (D402-D415, pkgrel 292/293 claimed), never force.
_tt657 = read("shell/qml/ToggleTile.qml")
_ap657 = read("shell/qml/AccessibilityPanel.qml")
check("D523 ToggleTile F1-F12 keyboard dwell AT RTL",
      "isAutoRepeat" in _tt657
      and "event.modifiers === Qt.NoModifier" in _tt657
      and "spaceHeld" in _tt657
      and "if (!root.dwellDone) root.press()" in _tt657
      and "root.forceActiveFocus()" in _tt657
      and "onDwellControlChanged" in _tt657
      and "Unavailable" in _tt657
      and "Accessible.checked: !root.actionMode" in _tt657
      and "pendingValid" in _tt657 and "displayOn" in _tt657
      and "Theme.pressedShade" in _tt657
      and "Theme.increaseContrast ? 3 : 2" in _tt657
      and "Math.max(0, parent.width - 48)" in _tt657
      and "LayoutMirroring.enabled" in _tt657
      and '"chevron-left"' in _tt657
      and "function moveFocus" in _ap657
      and "function typeAheadTo" in _ap657
      and _ap657.count("!win.anyTileFocused") >= 6
      and "batch657" in _tt657)

# batch658 guard
# --- (renumbered, batch658) collapse repeated words keeps paragraph boundary
# (backend658): depth4 collapseRepeatedWords separator was
# \s+, crossing blank lines -- a paragraph ending in the
# word the next paragraph starts with lost the boundary and
# the second word. Separator is spaces/tabs plus at most
# one line break, never a blank line. Renumber by landing
# order vs READY pile (D402-D415 claimed), never force.
_depth658 = read("apps/glass-text/src/depth4.h")
check("D524 collapse repeated words keeps paragraph boundary",
      "batch658" in _depth658
      and r"[^\\S\\r\\n]*\\r?\\n[^\\S\\r\\n]*" in _depth658
      and r"\\s+\\1\\b" not in _depth658
      and "collapse keeps paragraph boundary" in read(
          "apps/glass-text/tests/depth4-test.cpp"))

# batch660 guard
# --- (renumbered, batch660) DNS/mDNS stack ships to installed systems
# (packaging batch660): live profile staged NM
# dns=systemd-resolved + resolved mDNS/LLMNR off (avahi owns
# 5353) + nsswitch mdns_minimal + tmpfiles stub symlink and
# the installer enables NM+resolved+avahi, but no package
# shipped the configs and nss-mdns was outside the install
# closure -- installed .local/DNS diverged from live.
# glass-shell ships drop-ins, stages glibc-owned nsswitch
# under defaults for the scriptlet, depends avahi/nss-mdns.
# Renumber by landing order vs READY pile, never force.
_pkg660 = read("packaging/glass-shell/PKGBUILD")
check("D525 DNS/mDNS config ships via glass-shell",
      "etc/NetworkManager/conf.d/dns.conf" in _pkg660
      and "etc/systemd/resolved.conf.d/vision.conf" in _pkg660
      and "etc/tmpfiles.d/vision-resolv.conf" in _pkg660
      and "defaults/etc/nsswitch.conf" in _pkg660
      and "'avahi'" in _pkg660 and "'nss-mdns'" in _pkg660
      and "etc/nsswitch.conf" in read(
          "packaging/glass-shell/glass-shell.install")
      and "batch660" in _pkg660)

# batch661 guard
# --- (renumbered, batch661) dictation wav private temp file (security
# batch661): shell + Translate recorded speech to a fixed /
# pid-predictable name in the shared temp dir. Another local
# account could pre-plant that name in sticky /tmp (the
# remove could not clear their plant): world-readable speech
# copy, or a symlink pw-record truncate-writes through onto
# a victim file. Both now start from a QTemporaryFile
# (unpredictable O_EXCL owner-only regular file). Renumber
# by landing order vs READY pile (D402-D415 claimed), never
# force.
_shell661 = read("shell/src/systemcontroller.cpp")
_trans661 = read("apps/glass-translate/src/backend.cpp")
check("D526 dictation wav is a private unpredictable temp file",
      "glass-dictation-XXXXXX.wav" in _shell661
      and '"/glass-dictation.wav"' not in _shell661
      and "glass-translate-dictation-XXXXXX.wav" in _trans661
      and "glass-translate-dictation-%1.wav" not in _trans661
      and _shell661.count("QTemporaryFile") >= 1
      and _trans661.count("QTemporaryFile") >= 1
      and "batch661" in _shell661
      and "batch661" in _trans661
      and "batch661" in read(
          "apps/glass-translate/tests/translate-test.cpp"))

# batch662 guard
# --- (renumbered, batch662) SliderLike testing659 F1-F12 (frontend662):
# hidden-ancestor focus/dwell, Esc drag-cancel revert,
# detail/timer revert instance, unmute on adjust, glyph
# inert + grab offset, FKA focus/ring, modifier keys,
# wheel, AT state, leading Return/AT, RTL, narrow/RM.
# Renumber by landing order vs READY pile, never force.
_sl662 = read("shell/qml/SliderLike.qml")
_cc662 = read("shell/qml/ControlCentre.qml")
check("D527 SliderLike batch662 F1-F12",
      "function effectivelyVisible()" in _sl662
      and "signal cancelled(int v)" in _sl662
      and "function cancelDrag()" in _sl662
      and "function inLeadingZone(x)" in _sl662
      and "grabOffset" in _sl662
      and "function plainOrAlt(event)" in _sl662
      and "wheelAccum" in _sl662
      and "Accessible.focusable: root.enabled && !root.unavailable" in _sl662
      and "Accessible.onPressAction" in _sl662
      and "Qt.RightToLeft" in _sl662
      and "Theme.pressedShade" in _sl662
      and "activeFocus ? 1 : 1" not in _sl662
      and "id: detailSlider" in _cc662
      and "detailSlider.revertToBackend()" in _cc662
      and "brightTimer.source" in _cc662
      and "System.setMuted(false)" in _cc662
      and "cancelInteraction()" in _cc662
      and "Batch662" in _sl662)

# batch663 guard
# --- (renumbered, batch663) fold accents keeps non-Latin scripts (backend663):
# depth3 foldAccents decomposed the whole string (KD) and
# dropped every non-spacing mark -- Hangul syllables split
# into jamo and Thai/Hindi combining marks (letters, not
# accents) were deleted. Folding is per-character Latin
# only; non-Latin passes through byte-exact. Renumber by
# landing order vs READY pile (D402-D417 claimed), never force.
_depth663 = read("apps/glass-text/src/depth3.h")
check("D528 fold accents keeps non-Latin scripts",
      "batch663" in _depth663
      and "afterLatin" in _depth663
      and "in.normalized(QString::NormalizationForm_KD)"
          not in _depth663
      and "fold accents keeps Hangul syllable" in read(
          "apps/glass-text/tests/depth3-test.cpp"))

# batch665 guard
# --- (renumbered, batch665) installed os-release identity (packaging batch665):
# Vision os-release was live-profile-only; installed systems kept
# Arch filesystem identity (ID=arch). glass-shell stages it under
# defaults (filesystem owns /etc/os-release symlink, pacman
# conflict-checks pre-scriptlet) and the scriptlet installs it.
# Renumber by landing order vs READY pile, never force.
check("D529 os-release staged+scriptlet-installed, no (live)",
      "defaults/etc/os-release" in read("packaging/glass-shell/PKGBUILD")
      and "etc/os-release" in read("packaging/glass-shell/glass-shell.install")
      and "ID=glassos" in read("profile/airootfs/etc/os-release")
      and "(live)" not in read("profile/airootfs/etc/os-release")
      and "batch665" in read("packaging/glass-shell/PKGBUILD"))

# batch666 guard
# --- (renumbered, batch666) Store AppStream fixture override harness-gated
# (security batch666): GLASS_STORE_APPSTREAM_DIRS was honoured
# unconditionally, so leaked/planted session env pointing at a
# planted catalog injected fake Discover rows -- kind "override"
# only stopped Flatpak posing, a fixture <pkgname> still became
# an installable Arch row. Inert unless GLASS_STORE_TEST_HARNESS=1.
# Renumber by landing order vs READY pile, never force.
_app666 = read("apps/glass-store/src/appstream.cpp")
check("D530 appstream override harness-gated",
      "batch666" in _app666
      and 'qEnvironmentVariable("GLASS_STORE_TEST_HARNESS")' in _app666
      and '== QStringLiteral("1")' in _app666
      and "batch666" in read(
          "apps/glass-store/tests/appstream-override-gate-test.cpp"))

# batch667 guard
# --- (renumbered, batch667) WidgetsPanel testing664 F1-F12 (frontend667):
# promised edit controls ship (Up/Down/Small-Large writing
# w.large), focus scroll-into-view + Pg keys while editing,
# held-Space auto-repeat guards, Add refocus, grip last-slot
# move-up + Shift+Space, Esc-drag NaN guard, weather click
# dismisses panel, narrow width cap, honest battery empty
# state, locale first-day/24h, battery/temp clamps, RTL
# mirroring + undimmed editing + badge padding. Renumber
# by landing order vs READY pile (D402-D418 claimed).
_wp667 = read("shell/qml/WidgetsPanel.qml")
_pb667 = read("shell/qml/PillButton.qml")
check("D531 WidgetsPanel batch667 F1-F12",
      'label: "Up"' in _wp667 and 'label: "Down"' in _wp667
      and "w.large = !w.large" in _wp667
      and "ensureVisible" in _wp667
      and 'sequence: "PgDown"; enabled: win.open' in _wp667
      and _wp667.count("isAutoRepeat") >= 6
      and "isAutoRepeat" in _pb667
      and "pendingAddFocus" in _wp667
      and "Last widget" in _wp667 and "ShiftModifier" in _wp667
      and "dragCancelled" in _wp667
      and "Math.min(372" in _wp667 and "width: 180" not in _wp667
      and "battery card appears" in _wp667
      and "firstDayOfWeek" in _wp667
      and "datetime-24-hour-time" in _wp667
      and "Math.min(100" in _wp667 and "isFinite" in _wp667
      and "LayoutMirroring" in _wp667
      and "leftPadding: 12" in _wp667)

# batch668 guard
# --- (renumbered, batch668) Code runBuffer output bound + stdin EOF
# (backend668): runBuffer waitForFinished()+readAll() buffered
# a printing program's stdout/stderr without bound, then
# handed it whole to the QML output pane; stdin stayed open
# so input() blocked for the full timeout. Incremental drain
# capped per stream, kill + named truncation over the cap,
# write channel closed. Renumber by landing order vs READY
# pile, never force.
_code668 = read("apps/glass-code/src/backend.cpp")
check("D532 Code runBuffer output capped, stdin closed",
      "kMaxRunOutputBytes" in _code668
      and "closeWriteChannel()" in _code668
      and "batch668" in _code668
      and "batch668" in read(
          "apps/glass-code/tests/runbuffer-output-test.cpp"))

# batch671 guard
# --- (renumbered, batch671) notification replace/close sender-bound (security
# batch671): replaces_id and CloseNotification were honoured
# from any session-bus sender; ids are sequential, so a foreign
# process could hijack or withdraw another app's notification.
# The adaptor passes message().service(), only the owning
# unique name may replace/close, foreign replaces get a fresh
# id. Renumber by landing order vs READY pile, never force.
_notif671 = read("shell/src/notificationserver.cpp")
check("D533 notification replace/close sender-bound",
      "message().service()" in _notif671
      and "ownsReplaced" in _notif671
      and "it->sender != sender" in _notif671
      and "Batch671" in _notif671
      and "batch671" in read(
          "shell/tests/notification-sender-test.cpp"))

# batch672 guard
# --- (renumbered, batch672) NotificationCentre batch672 (frontend, testing669
# F1-F10): Clear removes only visible (unsnoozed+showCentre)
# items keyed app+desktopEntry, plate swallows inert clicks,
# Focus pill always shown+named, widget cards keyboard/hover,
# weather closes before launch, scroll clamped/reset, focus
# restored by id across rebuilds, derived list height,
# honest empty states, wheel forwarded + right-click actions.
# Renumber by landing order vs READY pile, never force.
_nc672 = read("shell/qml/NotificationCentre.qml")
_ns672 = read("shell/src/notificationserver.cpp")
check("D534 NotificationCentre visible-clear/focus/scroll",
      "snoozedUntilMs == 0 && it.showCentre" in _ns672.split(
          "void NotificationServer::clearAll")[1][:400]
      and "it.desktopEntry == desktopEntry" in _ns672
      and "plateSwallow" in _nc672
      and "focusModeName" in _nc672
      and "activeFocusOnTab: card.interactive" in _nc672
      and "clampScroll" in _nc672
      and "focusRestoreId" in _nc672
      and "parent.height - 262" not in _nc672
      and "No new notifications" in _nc672
      and "WheelHandler" in _nc672
      and "contextActions" in read(
          "shell/qml/NotificationCard.qml"))

# batch673 guard
# --- (renumbered, batch673) stickies persist debounce (backend673, testing564
# F11): updateText rewrote stickies.json per keystroke and
# unknown-id update/cycle/remove rewrote the store from stale
# memory. Text edits debounce 300 ms, structural ops and
# destruction flush, unknown ids never touch the file.
# Renumber by landing order vs READY pile (D402-D420 claimed),
# never force.
_stk673 = read("apps/glass-stickies/src/backend.cpp")
check("D535 stickies persist debounced, unknown id no rewrite",
      "schedulePersist" in _stk673
      and "m_persistTimer.setInterval(300)" in _stk673
      and "if (m_dirty) persist();" in _stk673
      and "batch673" in _stk673
      and "batch673" in read(
          "apps/glass-stickies/tests/persistdebounce-test.cpp"))

# batch676 guard
# --- (renumbered, batch676) portal Request.Close sender-bound (security
# batch676): the handle path is caller-named and registered
# request objects are enumerable, so Close() matching only
# the path let any session-bus process cancel another app's
# file picker. Only the opening connection may close.
_portal676 = read("apps/glass-files/src/portalmain.cpp")
_pnames676 = read("apps/glass-files/src/portalnames.h")
check("D536 portal Close sender-bound",
      "portalnames::closeAllowed" in _portal676
      and "r.sender = message().service()" in _portal676
      and "bool closeAllowed" in _pnames676
      and "batch676" in _pnames676
      and "closeAllowed" in read(
          "apps/glass-files/tests/portalnames-test.cpp"))

# batch677 guard
# --- (renumbered, batch677) TextFieldLike search grammar (frontend677, testing674
# F1-F12): RT capsule paints solid fill, prose transforms opt-in
# (search queries literal), typed-only transform edits, clear x +
# Esc-clears-first, right-click edit menu with inapplicable items
# removed, bare focus line, ghost clipped, host opt-in keys,
# look-up gates, cursor-anchored typing feedback, squeezed glyph,
# RTL/I-beam/RM. Renumber by landing order vs READY pile
# (D402-D421 claimed), never force.
_tf677 = read("shell/qml/TextFieldLike.qml")
check("D537 TextFieldLike batch677 F1-F12",
      "property bool proseTransforms: false" in _tf677
      and "proseTransforms: true" in read(
          "shell/qml/AccessibilityPanel.qml")
      and "navigateKeys: true" in read("shell/qml/SearchOverlay.qml")
      and "clipboardText" in read("shell/src/systemcontroller.h")
      and "clearButton" in _tf677 and "bareFocusLine" in _tf677
      and "ghostClip" in _tf677 and "LayoutMirroring" in _tf677
      and "input.text = out + after" not in _tf677
      and "batch677" in _tf677)

# batch678 guard
# --- (renumbered, batch678) presentation deck entries (backend678 Dec 25):
# loadDeck coerced slides[] with toObject()/toString(), so
# non-object entries and numeric title/body loaded as blank
# slides and the next Save overwrote the shared deck with
# blanks; ~100k empty-object slides fit the 2 MB cap.
# Malformed/over-cap decks refused on load and save alike.
_deck678 = read("apps/glass-presentation/src/backend.cpp")
check("D538 presentation deck entries validated, slide cap",
      "kMaxSlides = 2000" in _deck678
      and "jsonTextField" in _deck678
      and "variantTextField" in _deck678
      and "a slide is not title/body text" in _deck678
      and "batch678" in read(
          "apps/glass-presentation/tests/deckentries-test.cpp"))

# batch680 guard
# --- (renumbered, batch680) session-env propagation complete (packaging
# batch680): glass-session exported GBM_BACKEND /
# __GLX_VENDOR_LIBRARY_NAME on NVIDIA but never imported
# them into the systemd user / D-Bus activation
# environments, unlike every other session export, so
# autostart/D-Bus-launched GL apps picked the wrong GLX
# vendor while shell-launched apps worked. Conditional
# extra_env list only (naming an unset variable would
# clear/set-empty it on non-NVIDIA machines). Renumber
# by landing order vs READY pile, never force.
_sess680 = read("profile/airootfs/usr/local/bin/glass-session")
check("D539 NVIDIA session env propagated to systemd/dbus",
      "extra_env+=(GBM_BACKEND)" in _sess680
      and "extra_env+=(__GLX_VENDOR_LIBRARY_NAME)" in _sess680
      and _sess680.count('${extra_env[@]+"${extra_env[@]}"}') == 2
      and "packaging batch680" in _sess680)

# batch681 guard
# --- (renumbered, batch681) file-chooser portal caller is the portal frontend
# (security batch681): impl OpenFile/SaveFile/SaveFiles accepted
# any session-bus caller, so any local process could pop the
# trusted Vision picker with a spoofed title and collect the
# picked path, bypassing xdg-desktop-portal authentication and
# policy. Only the owner of org.freedesktop.portal.Desktop may
# drive the picker. Renumber by landing order vs READY pile
# (D402-D422 claimed), never force.
_portal681 = read("apps/glass-files/src/portalmain.cpp")
check("D540 portal impl caller authenticated as frontend",
      "callerIsPortalFrontend" in _portal681
      and "org.freedesktop.portal.Desktop" in _portal681
      and "GetNameOwner" in _portal681
      and "batch681" in read("apps/glass-files/src/portalnames.h")
      and "foreign session caller refused" in read(
          "apps/glass-files/tests/portalnames-test.cpp"))

# batch682 guard
# --- (renumbered, batch682) GlassBackdrop testing679 F1-F10 (frontend682):
# resize-race blank deadlock, ancestor-move stale sample,
# IC painting blur, fit/centre sampling, screen-edge
# transparent band, narrow-pill rim crossing, multi-monitor/
# DPR misalignment, paint key missing IC/tintT, reopen
# repaint pop-in, AT/anchor/effectPainting traps. Renumber
# by landing order vs READY pile (D402-D423 claimed), never
# force.
_back682 = read("shell/qml/GlassBackdrop.qml")
check("D541 GlassBackdrop F1-F10 fixes",
      "root._plateSlow" in _back682
      and "&& !Theme._solid" in _back682
      and "prefillLayer" in _back682
      and 'effFill === "centre"' in _back682
      and "Math.min(w, h) / 2 - 1" in _back682
      and "devicePixelRatio" in _back682
      and "Theme.tintT" in _back682
      # Dec 26 frozen-frame grammar (was "keep the painted
      # bitmap"): geometry/reopen never clears the frozen
      # front bitmap; flip only after composite completes;
      # corners bend by diagonal content sampling, no stroke.
      and "Geometry change NEVER clears painted" in _back682
      and "frozen front bitmap" in _back682
      and "root.frontMain = canvas === mainA ? 0 : 1" in _back682
      and "sampled DIAGONALLY toward the" in _back682
      and "No stroke, no fringe ghost, no tint" in _back682
      and _back682.count("Accessible.ignored: true") >= 5
      and "unknown anchorKind" in _back682
      and "root.effectPainting && root.coreSurface" in _back682
      and "batch682" in _back682)

# batch683 guard
# --- (renumbered, batch683) spreadsheet cellRef overflow (backend683): plain-int
# col/row accumulation wrapped past INT_MAX, so =A4294967297
# silently read A1 instead of #REF, and isLetter/isDigit let
# non-ASCII lookalikes in as references. ASCII-only saturating
# qint64 accumulation now; renumber by landing order vs READY
# pile (D402-D423 claimed), never force.
_sheet683 = read("apps/glass-spreadsheet/src/backend.cpp")
check("D542 spreadsheet cellRef ASCII saturating, no wrap to real cell",
      "batch683" in _sheet683
      and "qint64 col = 0" in _sheet683
      and "qint64 row = 0" in _sheet683
      and "col <= INT_MAX" in _sheet683
      and "row <= INT_MAX" in _sheet683
      and "batch683" in read(
          "apps/glass-spreadsheet/tests/cellrefoverflow-test.cpp"))

# batch685 guard
# --- (renumbered, batch685) staged-copy removal lifecycle (packaging batch685):
# glass-installer/icon-theme/shell scriptlets copy staged defaults
# to unowned paths; without pre_remove those copies orphan on
# pacman -R forever (installer removal is the supported installed-
# system path: glass-remove-installer.service pacman -Rns, so the
# root launcher + live-user polkit YES rule survived). Only
# byte-identical copies may be removed. Renumber by landing order
# vs READY pile, never force.
_rm685 = {pkg: read(f"packaging/{pkg}/{pkg}.install")
          for pkg in ("glass-installer", "glass-icon-theme",
                      "glass-shell")}
check("D543 staged copies removed on package removal",
      all("pre_remove()" in v and "batch685" in v
          and "cmp -s" in v for v in _rm685.values())
      and "_remove_launch_defaults" in _rm685["glass-installer"]
      and "_remove_hicolor_aliases" in _rm685["glass-icon-theme"]
      and "_remove_session_defaults" in _rm685["glass-shell"]
      and "batch685" in read(
          "apps/glass-installer/tests/launch-test.sh"))

# batch686 guard
# --- (renumbered, batch686) shell speech argument guard (security batch686):
# notification summary (any session-bus app) and selected/typed
# text reached spd-say/espeak as a bare final argv, so
# dash-leading text was a tool option (espeak -f<file> reads it
# aloud, -w<path> writes/truncates a WAV, spd-say -S cancels).
# Both shell sites now route through guardedSpeechArgument
# (leading space, mirroring Translate guarded / Photos
# batch188). Renumber by landing order vs READY pile, never
# force.
_speech686 = read("shell/src/speecharg.h")
check("D544 shell speech text never a tool option",
      "guardedSpeechArgument" in _speech686
      and "batch686" in _speech686
      and "guardedSpeechArgument(text)" in read(
          "shell/src/notificationserver.cpp")
      and "guardedSpeechArgument(text)" in read(
          "shell/src/systemcontroller.cpp")
      and "args << text;" not in read(
          "shell/src/notificationserver.cpp")
      and "args<<text;" not in read(
          "shell/src/systemcontroller.cpp")
      and "batch686" in read("shell/tests/speecharg-test.cpp"))

# batch687 guard
# --- (renumbered, batch687) DeskSlider AT/keyboard/dwell (frontend687,
# testing684 F1-F10): View Options Icon size / Grid
# spacing sliders were mouse-only bare Item+MouseArea --
# no Accessible Slider, dwell ignored, hit-padding press
# slammed min/max, moved() persisted per pixel. Mirror
# SliderLike grammar, persist on released only, knob
# clamped inside track, IC/RT track branch, RTL mirror.
# Renumber by landing order vs READY pile (D402-D423
# claimed), never force.
_wall687 = read("shell/qml/Wallpaper.qml")
check("D545 DeskSlider slider grammar batch687",
      "Accessible.role: Accessible.Slider" in _wall687
      and "activeFocusOnTab: Theme.keyboardNavigation" in _wall687
      and "Theme.dwellControl" in _wall687
      and "grabOffset" in _wall687
      and "signal released(int v)" in _wall687
      and 'onReleased: v => win.saveDeskPref("icon-size", v)' in _wall687
      and "track.width - 16" in _wall687
      and "Batch687" in _wall687)

# batch688 guard (edit fragment applied to existing check above; orphan lines dropped: 4)
# --- (renumbered, batch688) Fonts fc-list refresh never blocks GUI thread
# (backend688, testing569 F13): refresh() waitForFinished()ed
# in 50 ms slices for the whole run (up to 10 s, from the
# constructor). Member QProcess + readyRead drain + QTimer
# deadline now; batch54/416 honesty + caps unchanged, busy
# exposed, mid-run refresh coalesces to one rerun. Renumber
# by landing order vs READY pile, never force.
_fonts688 = read("apps/glass-fonts/src/backend.cpp")
check("D546 Fonts refresh async, GUI never blocked",
      "batch688" in _fonts688
      and "readyReadStandardOutput" in _fonts688
      and "m_timer->start(timeoutMs)" in _fonts688
      and "m_pending = true" in _fonts688
      and "while (!(finished = p.waitForFinished(50)))" not in _fonts688
      and "batch688" in read(
          "apps/glass-fonts/tests/fclist-test.cpp"))

# batch691 guard
# --- (renumbered, batch691) dictation wtype argument guard (security
# batch691): the transcript reached wtype as the sole argv,
# so "-" read the shell's stdin instead of being typed and
# option-shaped transcripts (-k/-M/-s/...) were consumed as
# wtype options. wtypeArguments puts the documented "--"
# separator first; every transcript is plain text.
_dict691 = read("shell/src/dictationarg.h")
check("D547 dictation transcript never a wtype option",
      "wtypeArguments" in _dict691
      and "batch691" in _dict691
      and 'QStringLiteral("--")' in _dict691
      and "GlassDictation::wtypeArguments(text)" in read(
          "shell/src/systemcontroller.cpp")
      and 'run(QStringLiteral("wtype"),{text}' not in read(
          "shell/src/systemcontroller.cpp")
      and "batch691" in read(
          "shell/tests/dictationarg-test.cpp"))

# batch692 guard
# --- (renumbered, batch692) FileIcon loading/contrast/AT/suffix (frontend692,
# testing689 F1-F10): drawn fallback only on empty/Error (no
# scroll morph flash), bucketed sourceSize, band capped 40%
# small, white-on-band >=4.5:1 + solidGlass rim, decorative
# Accessible.ignored, echoable-suffix guard + fitted long
# extension, RTL mirror, square clamp, optical inset.
# Renumber by landing order vs READY pile, never force.
_fi692 = read("apps/glass-files/qml/FileIcon.qml")
check("D548 FileIcon batch692 findings fixed",
      "themePending" in _fi692 and "sourceBucket" in _fi692
      and "Accessible.ignored: true" in _fi692
      and "echoable" in _fi692 and "opticalInset" in _fi692
      and "batch692" in _fi692)

# batch693 guard
# --- (renumbered, batch693) Books reader encoding (backend693): readBook decoded
# every book as UTF-8, so BOM-marked UTF-16 books rendered
# NUL-separated garble and the 512 KB cut could split a
# multi-byte character into U+FFFD. BOM sniffed like Text,
# partial trailing character dropped. Renumber by landing
# order vs READY pile, never force.
_books693 = read("apps/glass-books/src/backend.cpp")
check("D549 Books reader decodes BOM-marked UTF-16, clean 512 KB cut",
      "batch693" in _books693
      and "QStringDecoder decoder(encoding)" in _books693
      and "Utf16LE" in _books693 and "Utf16BE" in _books693
      and "isHighSurrogate" in _books693
      and "batch693" in read(
          "apps/glass-books/tests/readbook-test.cpp"))

# batch696 guard
# --- (renumbered, batch696) alarmd timing/RTC-disable env hooks harness-gated
# (security batch696): GLASS_ALARMD_MISSED_WINDOW_MIN /
# _RING_SECONDS / GLASS_ALARMD_RTC=off / helper =off were
# honoured unconditionally by the long-lived daemon, so leaked
# session/user-manager env could resurrect ancient alarms,
# suppress missed ones, or disable wake-from-suspend. All
# apply only under GLASS_CLOCK_TEST_HARNESS=1 now. Renumber by
# landing order vs READY pile, never force.
_alarmd696 = read("apps/glass-clock/daemon/main.cpp")
check("D550 alarmd timing/RTC env hooks harness-gated",
      "bool alarmdHarness()" in _alarmd696
      and "if (!alarmdHarness()) return 15;" in _alarmd696
      and "if (!alarmdHarness()) return 300;" in _alarmd696
      and 'env == QStringLiteral("off") && alarmdHarness()'
          in _alarmd696
      and "const bool rtcOff = alarmdHarness()" in _alarmd696
      and "batch696" in read(
          "apps/glass-clock/daemon/tests/run-envgate-test.sh"))

# batch697 guard
# --- (renumbered, batch697) IconView batch697 (testing694 F1-F10): double-right
# never opens, plain click collapses multi-selection on
# release, background clear+marquee, grouped scrolledTop/
# stride from visible layout, AT description+tab focus,
# Shift/Home/Page/type-select, RTL arrows/layout, scrollbar
# + narrow cell clamp, PlainText names, IC selection.
# Renumber by landing order vs READY pile, never force.
_iv697 = read("apps/glass-files/qml/IconView.qml")
_cell697 = read("apps/glass-files/qml/FileGridCell.qml")
check("D551 IconView batch697 findings fixed",
      "mouse.button === Qt.LeftButton" in _cell697
      and "pendingCollapse" in _iv697
      and "marqueeRows" in _iv697 and "selectionChanged([])" in _iv697
      and "groupedGrid.scrolledTop" in _iv697
      and "groupedGrid.perRow" in _iv697
      and "Accessible.description" in _cell697
      and "activeFocusOnTab" in _cell697
      and "typeSelect" in read("apps/glass-files/qml/FilePane.qml")
      and "Shift+Down" in read("apps/glass-files/qml/Main.qml")
      and "RightToLeft" in _iv697
      and "GlassScrollBar" in _iv697
      and "textFormat: Text.PlainText" in _cell697
      and "batch697" in _iv697)

# batch698 guard
# --- (renumbered, batch698) About installed-apps count (backend698): summing
# *.desktop across user/local/system dirs double-counted
# shadowed entries (Vision's own NoDisplay shadows in
# /usr/local over upstream /usr/share) and counted
# NoDisplay/Hidden helpers as applications. One count per
# desktop id, highest-priority dir first, launchable
# Type=Application only. Renumber by landing order vs READY
# pile, never force.
_appcount698 = read("apps/glass-about/src/appcount.h")
check("D552 About app count dedupes shadows, skips NoDisplay/Hidden",
      "countInstalledApps" in _appcount698
      and "seen.insert(name)" in _appcount698
      and "NoDisplay" in _appcount698
      and "batch698" in _appcount698
      and "countInstalledApps({" in read(
          "apps/glass-about/src/backend.cpp"))

# batch701 guard
# --- (renumbered, batch701) MPRIS Now Playing text renders PlainText
# (security batch701): player title/artist/album/playerName
# keep literal '<'/'>' after cleanMetaText, and QML Text
# defaults to AutoText -- a title carrying
# <img src="http://127.0.0.1:..."> markup was parsed as rich
# text and fetched on Control Centre open, re-opening the
# loopback fetch batch441 blocked for artUrl. Both Now
# Playing Text items are PlainText; the backend comment
# states the consumer contract. Renumber by landing order
# vs READY pile, never force.
_cc701 = read("shell/qml/ControlCentre.qml")
check("D553 MPRIS Now Playing PlainText, no markup fetch",
      _cc701.count("textFormat: Text.PlainText") >= 2
      and "batch701" in _cc701
      and "batch701" in read("shell/src/mpris.cpp")
      and "batch701" in read("shell/tests/mpris-markup-test.cpp"))

# batch702 guard
# --- (renumbered, batch702) FilePane selection/drop/context grammar (frontend
# batch702, testing699 F1-F10): background press activates the
# pane before its context menu is built, selection remaps by
# path identity on same-location reload, columns selection is
# real selection, drop re-probes mid-drag, ColumnView forwards
# context signals. Renumber by landing order vs READY pile
# (D402-D432 claimed), never force.
_fp702 = read("apps/glass-files/qml/FilePane.qml")
_cv702 = read("apps/glass-files/qml/ColumnView.qml")
check("D554 FilePane press-activate/identity/columns/drop grammar",
      "onPressedChanged" in _fp702
      and "selectionPathsCache" in _fp702
      and "hasSelection" in _fp702
      and "function reprobe" in _fp702
      and "signal backgroundContext" in _cv702
      and "duplicatePaths" in read(
          "apps/glass-files/src/filesmodel.cpp"))

# batch703 guard
# --- (renumbered, batch703) Disks cloned-drive UUID identity (backend703):
# merge identity is device + UUID, never UUID alone -- two
# cloned volumes sharing a filesystem UUID on different
# devices merged into one row and the second vanished (its
# mount point a "subvolume" of the first, Unmount/Eject on
# the wrong drive); unmounted suppression is device-only too.
# Renumber by landing order vs READY pile, never force.
_merge703 = read("apps/glass-disks/src/volumemerge.h")
_disks703 = read("apps/glass-disks/src/backend.cpp")
check("D555 Disks merge identity is device+UUID not UUID alone",
      "batch703" in _merge703
      and '|uuid:' in _merge703
      and "mergeMountedVolumes" in _disks703
      and "listedUuids" not in _disks703
      and "batch703" in read(
          "apps/glass-disks/tests/volumemerge-test.cpp"))

# batch706 guard
# --- (renumbered, batch706) radio names render PlainText (security batch706):
# Wi-Fi SSID / Bluetooth device name is chosen by a nearby
# stranger (SSID <=32 octets fits <img src=http://127.0.0.1/x>)
# and listed on Control Centre / Settings open; QML Text
# defaults to AutoText, so the name was parsed as markup and
# the img fetched. DeviceRow label+subtitle, CC status lines
# (embed SSID), Settings wifi/bluetooth/known rows and
# GlassSheet/GlassDialog titles are PlainText. Renumber by
# landing order vs READY pile (incl batch701 D402), never force.
_cc706 = read("shell/qml/ControlCentre.qml")
_pane706 = read("apps/glass-settings/qml/Team1ConnectPane.qml")
check("D556 SSID/Bluetooth names PlainText, no markup fetch",
      _cc706.count("textFormat: Text.PlainText") >= 4
      and _pane706.count("textFormat: Text.PlainText") >= 4
      and "batch706" in _cc706
      and "batch706" in _pane706
      and "batch706" in read("apps/glass-ui/qml/GlassSheet.qml")
      and "batch706" in read("apps/glass-ui/qml/GlassDialog.qml")
      and "batch706" in read("shell/src/paneldata.h")
      and "batch706" in read("shell/tests/radio-markup-test.cpp"))

# batch707 guard
# --- (renumbered, batch707) GroupedGrid batch704 F1-F10 (frontend707 Dec 25):
# silent 800-cap header loss, full delegate rebuild per
# keystroke, header-blind ensureVisible, stride-arithmetic
# arrows across sections, AT-inert header, no drag
# autoscroll, 800-cell instantiation, markup header label,
# RM/RTL/wheel gaps, blank empty/narrow states. Notice +
# anchor swap, ListModel diff + coalesced refresh, geometry
# ensureVisible/verticalTarget, heading + select-group,
# edge autoscroll, per-view cap + windowed Loader, PlainText
# header, RM bounds + shift-wheel + mirroring, empty state +
# narrow shrink. Renumber by landing order vs READY pile
# (D402-D433 claimed), never force.
_gg707 = read("apps/glass-files/qml/GroupedGrid.qml")
check("D557 GroupedGrid cap notice diff geometry AT autoscroll",
      "cappedOut" in _gg707 and "headers are hidden" in _gg707
      and "sectionModel.set(" in _gg707 and "refreshTimer" in _gg707
      and "function verticalTarget" in _gg707
      and "Accessible.Heading" in _gg707
      and "autoscrollTimer" in _gg707 and "cellNearViewport" in _gg707
      and "textFormat: Text.PlainText" in _gg707
      and "StopAtBounds" in _gg707 and "LayoutMirroring" in _gg707
      and "This folder is empty" in _gg707
      and "effectiveItemWidth" in _gg707
      and "findCell" not in _gg707
      and "groupedCellCap: 320" in read(
          "apps/glass-files/qml/GalleryView.qml")
      and "groupedVerticalTarget" in read(
          "apps/glass-files/qml/FilePane.qml"))

# batch708 guard
# --- (renumbered, batch708) contacts save never persists a store the loader
# refuses whole (backend batch708): loadList caps contacts.json
# at 8 MiB (batch358) but saveContact accepted unbounded fields,
# so one >8 MiB Notes paste saved "successfully" and every
# contact vanished next launch. Candidate is size-checked
# before mutating memory/disk; short writes report failure.
_cont708 = read("apps/glass-contacts/src/backend.cpp")
check("D558 contacts oversize save refused before persist",
      "serializedSize(candidate) > kMaxContactsBytes" in _cont708
      and "batch708" in _cont708
      # batch1030 merged form: QSaveFile short-write cancel+commit
      and "f.write(bytes) != bytes.size()" in _cont708
      and "f.cancelWriting()" in _cont708
      and "batch708" in read(
          "apps/glass-contacts/tests/savebound-test.cpp"))

# batch710 guard (edit fragment applied to existing check above; orphan lines dropped: 1)
# --- (renumbered, batch710) VPN plugins ship to installed systems
# (packaging batch710): live profile carried
# networkmanager-openvpn/-l2tp/-strongswan, but
# install-targets and glass-settings depends had
# networkmanager alone, so Settings VPN add
# (OpenVPN/IKEv2/L2TP) dead-ended on installed systems.
# Renumber by landing order vs READY pile, never force.
check("D559 VPN plugins in install closure + settings depends",
      all(x in read("scripts/install-targets.txt")
          for x in ("networkmanager-openvpn", "networkmanager-l2tp",
                    "networkmanager-strongswan"))
      and all(("'%s'" % x) in read("packaging/glass-settings/PKGBUILD")
              for x in ("networkmanager-openvpn", "networkmanager-l2tp",
                        "networkmanager-strongswan"))
      and "batch710" in read("scripts/install-targets.txt"))

# batch711 guard
# --- (renumbered, batch711) Mirror device name/banner PlainText (security
# batch711): KDE Connect names are LAN-peer text listed
# before pairing; AutoText parsed markup and fetched an
# <img> on app open. Sidebar row, hero and status/error
# banner (cli stderr verbatim) must stay PlainText.
# Renumber by landing order vs READY pile, never force.
_mirror711 = read("apps/glass-mirror/qml/Main.qml")
check("D560 Mirror peer name/banner PlainText",
      _mirror711.count("textFormat: Text.PlainText") >= 3
      and "batch711" in _mirror711
      and "batch711" in read(
          "apps/glass-mirror/src/backend.cpp")
      and "batch711" in read(
          "apps/glass-mirror/tests/mirror-markup-test.cpp"))

# batch712 guard
# --- (renumbered, batch712) TagDots canonical/capped/AT (frontend batch712,
# Testing batch709 F1-F10): dots dedupe case-insensitively
# (Grey=Gray) in Finder order sharing grouping.cpp cleanTag
# semantics, cap at 8/host width with "+n" overflow, colour
# table on Theme.tagColor (no invisible GetInfo donor),
# decorative dots AT-ignored with tags in host descriptions.
# Renumber by landing order vs READY pile, never force.
_td712 = read("apps/glass-files/qml/TagDots.qml")
check("D561 TagDots canonical capped AT-safe",
      "batch712" in _td712
      and "function canonicalTags(" in _td712
      and "function visibleDotCount(" in _td712
      and "Accessible.ignored: true" in _td712
      and "function tagColor(" in read("apps/glass-ui/qml/Theme.qml")
      and "visible: false; tags: []" not in read(
          "apps/glass-files/qml/GetInfo.qml")
      and "batch712" in read(
          "apps/glass-files/tests/tagdots-test.py"))

# batch713 guard
# --- (renumbered, batch713) weather location-fix names/accuracy sanitised
# (backend713): IP-service and reverse-geocode city/region/
# country and the system Description were persisted verbatim
# as the place name/region (only trimmed), so a drifted or
# compromised reply could store a megabyte, newline- or
# bidi-laden "city"; a system accuracy of inf/1e15 labelled
# "±inf km" and reached qRound. cleanPlaceName (bounded,
# one line, no bidi) + saneAccuracyM (finite, <=100 km) now
# gate every fix field. Renumber by landing order vs READY
# pile (claims through D435), never force.
_loc713 = read("apps/glass-weather/src/location.cpp")
_be713 = read("apps/glass-weather/src/backend.cpp")
check("D562 weather location names/accuracy sanitised",
      "cleanPlaceName" in _loc713
      and "saneAccuracyM" in _loc713
      and "batch713" in _loc713
      and "weatherlocation::cleanPlaceName" in _be713
      and "weatherlocation::saneAccuracyM(accuracy)" in _be713
      and "batch713" in read(
          "apps/glass-weather/tests/location-test.cpp"))

# batch715 guard (edit fragment applied to existing check above; orphan lines dropped: 1)
# --- (renumbered, batch715) Bluetooth sharing/pairing ship to installed systems
# (packaging batch715): live profile carried bluez-obex +
# bluedevil, but install-targets and glass-settings depends
# had bluez/bluez-utils alone, so Settings Bluetooth sharing
# (obex user service) and the pairing wizard dead-ended on
# installed systems. Renumber by landing order, never force.
check("D563 Bluetooth obex/bluedevil in install closure + depends",
      all(x in read("scripts/install-targets.txt")
          for x in ("bluez-obex", "bluedevil"))
      and all(("'%s'" % x) in read("packaging/glass-settings/PKGBUILD")
              for x in ("bluez-obex", "bluedevil"))
      and "batch715" in read("scripts/install-targets.txt"))

# batch716 guard
# --- (renumbered, batch716) Wi-Fi PSK clipboard copy concealed (security
# batch716): copyKnownWifiPassword plain-setText()ed the saved
# PSK with no concealed marker, so shell clipboard history
# (default on) archived it into persistent Search history
# despite batch616's consumer-side marker honouring. Producer
# must attach the password-manager marker set. Renumber by
# landing order vs READY pile, never force.
_sb716 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D564 Wi-Fi PSK copy carries concealed markers",
      "batch716" in _sb716
      and "application/x-kde-passwordManagerHint" in _sb716
      and "org.nspasteboard.ConcealedType" in _sb716
      and "application/x-vision-concealed" in _sb716
      and "clip->setText(secret)" not in _sb716
      and "batch716" in read(
          "apps/glass-settings/tests/wifipw-clipboard-test.cpp"))

# batch717 guard
# --- (renumbered, batch717) About/System Information batch714 F1-F10 (frontend717):
# back/Esc + one zoom meaning, no dead Paste, copyable AT rows,
# scrollbars/keyboard, collected rows surfaced, PlainText sinks,
# both-face persistent status, honest refresh + revalidate,
# fixed card/clamped switch, one unknown grammar, RTL/tr/tokens.
# Renumber by landing order vs READY pile (D436 claimed), never force.
_about717 = read("apps/glass-about/qml/Main.qml")
_about717c = read("apps/glass-about/src/backend.cpp")
check("D565 About batch714 findings fixed",
      "batch717" in _about717
      and '"app:paste"' not in _about717
      and _about717.count("textFormat: Text.PlainText") >= 20
      and "copyText" in _about717c
      and "displayLabels" in _about717c
      and "netOverview" in _about717c
      and "resizable: win.details" in _about717
      and "batch717" in read("apps/glass-about/tests/about-main-test.py"))

# batch718 guard
# --- (renumbered, batch718) Browser long search truncated to URL cap (backend718):
# openInput percent-encoded text.left(8192) then cleanIntakeUrl
# rejected the expanded result, so any search encoding past
# 8192 chars (spaces/Hindi/emoji) failed outright instead of
# searching a truncated query. searchUrl encodes code point by
# code point within the budget, never splitting a surrogate.
_br718 = read("apps/glass-browser/src/backend.cpp")
check("D566 browser long search fits URL cap",
      "QString searchUrl(const QString& text)" in _br718
      and "return searchUrl(text);" in _br718  # merged form
      and "batch718" in _br718
      and "toPercentEncoding(text.left(kMaxUrlChars))" not in _br718
      and "batch718" in read(
          "apps/glass-browser/tests/longsearch-test.cpp"))

# batch720 guard (edit fragment applied to existing check above; orphan lines dropped: 1)
# --- (renumbered, batch720) Screen Sharing/Remote Management ship to installed
# systems (packaging batch720): live profile carried cockpit +
# wayvnc, but install-targets and glass-settings depends had
# neither, so Settings Screen Sharing (wayvnc user unit) and
# Remote Management (cockpit.socket) dead-ended on installed
# systems. Renumber by landing order, never force.
check("D567 cockpit/wayvnc in install closure + depends",
      all(x in read("scripts/install-targets.txt")
          for x in ("cockpit", "wayvnc"))
      and all(("'%s'" % x) in read("packaging/glass-settings/PKGBUILD")
              for x in ("cockpit", "wayvnc"))
      and "batch720" in read("scripts/install-targets.txt"))

# batch721 guard
# --- (renumbered, batch721) Notes sync-folder symlinks never followed
# (security batch721): sync folder is untrusted; planted symlink
# note file was overwritten through QSaveFile, linked attachment
# dir pruned/deleted target contents, linked attachment file
# imported target contents for later push. Renumber by landing
# order vs READY pile (claims through D438 (D437 frontend717/packaging720, D438 security718)), never force.
_notes721 = read("apps/glass-notes/src/backend.cpp")
check("D568 notes sync symlinks never followed",
      "bool isSymlinkPath(const QString& path)" in _notes721
      and "bool isRealDirPath(const QString& path)" in _notes721
      and "isSymlinkPath(srcDir) || isSymlinkPath(dstDir)" in _notes721
      and "if (!isRealDirPath(dir)) return;" in _notes721
      and "removeTreeNoFollow(remoteAttDir(id))" in _notes721
      and "QDir(remoteAttDir(id)).removeRecursively()" not in _notes721
      and "batch721" in _notes721
      and "batch721" in read(
          "apps/glass-notes/tests/syncsymlink-test.cpp"))

# batch722 guard
# --- (renumbered, batch722) Dock batch719 F1-F10 (frontend722): fit-to-screen
# shrink, auto-hide holds stack/preview, preview wraps all
# windows, keyboard ring, press/Ctrl menu + stack hold, no
# panel auto-close timers, bounded tooltip/context width,
# state-true AT, no menu header/glyphs, exact hover identity
# + Alt key tracking. Renumber by landing order vs READY
# pile (claims through D439), never force.
_dock722 = read("shell/qml/Dock.qml")
check("D569 Dock batch719 F1-F10",
      "fitScale" in _dock722
      and "!win.stackOpen && !win.previewShown" in _dock722
      and "slice(0, 6)" not in _dock722
      and "kbIndex" in _dock722 and "hoverKey" in _dock722
      and "interval: 8000" not in _dock722
      and "Batch722" in read(
          "shell/tests/dock-batch719-test.py"))

# batch723 guard
# --- (renumbered, batch723) Podcasts summary HTML entities decoded once
# (backend batch723): stripHtml stripped tags but left
# double-encoded/CDATA HTML entities verbatim ("Tom &amp;
# Jerry&nbsp; it&#8217;s"), and the 280 cap could split a
# surrogate pair. Decode after stripping, single-pass,
# unknown/invalid verbatim. Renumber by landing order vs
# READY pile (claims through D439), never force.
_feed723 = read("apps/glass-podcasts/src/feedparse.h")
check("D570 podcasts summary entities decoded once",
      "decodeHtmlEntities" in _feed723
      and "batch723" in _feed723
      and "isHighSurrogate" in _feed723
      and "batch723" in read(
          "apps/glass-podcasts/tests/summaryentity-test.cpp"))

# batch725 guard (edit fragment applied to existing check above; orphan lines dropped: 1)
# --- (renumbered, batch725) Media Sharing ships to installed systems
# (packaging batch725): live profile carried rygel, but
# install-targets and glass-settings depends had it not, so
# Settings Media Sharing (rygel user unit) dead-ended on
# installed systems while File Sharing (samba) shipped.
# Renumber by landing order, never force.
check("D571 rygel in install closure + depends",
      "rygel" in read("scripts/install-targets.txt")
      and "'rygel'" in read("packaging/glass-settings/PKGBUILD")
      and "depends = rygel" in read(
          "packaging/glass-settings/.SRCINFO")
      and "batch725" in read("scripts/install-targets.txt"))

# batch726 guard
# --- (renumbered, batch726) resident socket peer authentication
# (security batch726): common/glassresident.h socket was
# unauthenticated both ways -- any local process could
# show the resident window / navigate Files, and a squatter
# on the socket path swallowed the real launch + its argv.
# SO_PEERCRED + /proc exe same-app check on connect and
# accept now. Renumber by landing order vs READY pile
# (D440 claimed by parallel 722/723/725, D439 security721),
# never force.
_res726 = read("common/glassresident.h")
check("D572 resident socket peer is same app",
      "peerIsSameApp" in _res726
      and "SO_PEERCRED" in _res726
      and _res726.count("peerIsSameApp(") >= 3
      and "batch726" in _res726
      and "batch726" in read(
          "common/tests/resident-peer-test.cpp"))

# batch727 guard
# --- (renumbered, batch727) spring-progress surface/elapsed (frontend727):
# only the arming surface lights the countdown bar, fill
# starts from loader elapsed (create-while-active never full
# early), delay clamped, completion flash vs instant cancel.
_sp727 = read("apps/glass-files/qml/SpringProgress.qml")
_sl727 = read("apps/glass-files/qml/SpringLoader.qml")
check("D573 spring bar arming-surface + elapsed fraction",
      "isPendingSurface(surface)" in _sp727
      and "elapsedFraction()" in _sp727
      and "pendingSurface" in _sl727
      and "effectiveDelayMs" in _sl727
      and "isCompletedSurface" in _sl727
      and "batch727" in _sp727 + _sl727
      and "test_createWhileActiveNotFull" in read(
          "apps/glass-files/tests/tst_springprogress.qml"))

# batch728 guard
# --- (renumbered, batch728) Translate dateWord calendar validity (backend728):
# dateForm checked only day<=31/month<=12, so 31 Feb, 29 Feb in
# non-leap years, 31 Apr and year 0000 were spoken as real
# dates, and DMY separators could mix ("19/12-2026"). QDate
# validity + separator backreference refuse those. Renumber by
# landing order vs READY pile, never force.
_tr728 = read("apps/glass-translate/src/backend.cpp")
check("D574 Translate dateWord refuses nonexistent dates",
      "QDate(year.toInt(), month, day).isValid()" in _tr728
      and r"([/-])([0-9]{1,2})\\2" in _tr728
      and "batch728" in _tr728
      and "batch728" in read(
          "apps/glass-translate/tests/datevalid-test.cpp"))

# batch730 guard (edit fragment applied to existing check above; orphan lines dropped: 1)
# --- (renumbered, batch730) Wi-Fi Hotspot ships to installed systems
# (packaging batch730): live profile carried dnsmasq for NM
# hotspot sharing, but install-targets and glass-settings
# depends had it not, so Settings Hotspot (nmcli/NM shared
# mode, which spawns dnsmasq) dead-ended on installed
# systems while avahi/networkmanager shipped.
# Renumber by landing order, never force.
check("D575 dnsmasq in install closure + depends",
      "dnsmasq" in read("scripts/install-targets.txt")
      and "'dnsmasq'" in read("packaging/glass-settings/PKGBUILD")
      and "depends = dnsmasq" in read(
          "packaging/glass-settings/.SRCINFO")
      and "batch730" in read("scripts/install-targets.txt"))

# batch731 guard
# --- (renumbered, batch731) notification icon path decode (security batch731):
# app_icon is sender-controlled (any session-bus Notify caller)
# and NotificationCard feeds resolveIconName(item.icon) into an
# Image source; resolveWithIndex returned any existing absolute
# path verbatim (FIFO/device/oversize/non-image decode) and a
# '/'-carrying name could walk out of /usr/share/pixmaps.
# Only a regular image file <=16MiB resolves now; names carry
# no separator. Renumber by landing order vs READY pile
# (claims through D441), never force.
_icon731 = read("shell/src/appsmodel.cpp")
check("D576 icon resolution only usable image files",
      "isUsableIconFile" in _icon731
      and "info.isFile()" in _icon731
      and "16*1024*1024" in _icon731
      and "icon.contains(QLatin1Char('/'))" in _icon731
      and "QFile::exists(icon) ? icon" not in _icon731
      and "batch731" in read(
          "shell/tests/iconresolve-test.cpp"))

# batch733 guard
# --- (renumbered, batch733) Mirroring kdeconnect-cli negated status (backend733):
# "(paired but not reachable)" / "(not paired)" contain the
# positive substring; a negated phrase must win, and presence
# in --list-available is the reachability fact for "(not
# paired)". Renumber by landing order vs READY pile, never force.
_mir733 = read("apps/glass-mirror/src/backend.cpp")
check("D577 mirror parseCli negated status phrases",
      'QLatin1String("not paired")' in _mir733
      and 'QLatin1String("not reachable")' in _mir733
      and "listImpliesReachable" in _mir733
      and "batch733" in _mir733
      and "batch733" in read(
          "apps/glass-mirror/tests/mirror-parsecli-test.cpp"))

# batch735 guard (edit fragment applied to existing check above; orphan lines dropped: 1)
# --- (renumbered, batch735) Audio compatibility ships to installed systems
# (packaging batch735): live profile Audio block carried
# pipewire-alsa/pipewire-jack/sof-firmware, but install-targets
# and glass-settings depends had them not, so ALSA/JACK clients
# and Intel SOF-DSP laptops lost audio on installed systems
# while pipewire/pulse/wireplumber shipped.
# Renumber by landing order, never force.
check("D578 pipewire-alsa/jack+sof in install closure + depends",
      all(x in read("scripts/install-targets.txt")
          and f"'{x}'" in read("packaging/glass-settings/PKGBUILD")
          and f"depends = {x}" in read(
              "packaging/glass-settings/.SRCINFO")
          for x in ("pipewire-alsa", "pipewire-jack", "sof-firmware"))
      and "batch735" in read("scripts/install-targets.txt"))

# batch736 guard
# --- (renumbered, batch736) phone-presence paired-only (security batch736):
# --list-available lists unpaired LAN strangers too; only the
# exact trailing "(paired and reachable)" status may hold the
# idle inhibitor / suppress auto-lock. Renumber by landing
# order vs READY pile (D402-D443 claimed), never force.
_sys736 = read("shell/src/systemcontroller.cpp")
check("D579 phone presence requires paired reachable",
      "(paired and reachable)" in _sys736
      and "batch736" in _sys736
      and "batch736 unpaired" in read(
          "shell/tests/consumer-test.cpp"))

# batch737 guard (edit fragment applied to existing check above; orphan lines dropped: 6)
# --- (renumbered, batch737) ShellState invariants (frontend737, Testing734
# F1-F10): validated panel/owner/CC ids, lock/closeOverlays
# cancel dock drag + pending handoffs, outside guard
# invalidated on real open/non-outside close, swipe clamps
# skipping disabled widgets RTL-aware, readonly state behind
# entry points, closeTopmost Esc contract. Renumber by
# landing order vs READY pile, never force.
_shell737 = read("shell/qml/ShellState.qml")
check("D580 ShellState validated readonly topmost",
      "function isKnownPanel" in _shell737
      and "readonly property string openPanel" in _shell737
      and "function closeTopmost" in _shell737
      and "endDockDrag(false, -9999, -9999)" in _shell737
      and "% order.length" not in _shell737
      and "batch737" in read(
          "shell/tests/shellstate-batch737-test.py"))

# batch738 guard
# --- (renumbered, batch738) Photos People name identity (backend738): the same
# visible name composed (U+00E9) vs decomposed (e + U+0301)
# compared unequal, so one person could be added twice with
# tags split across both records and a stored file holding
# both spellings never merged. normalizedName composes to
# NFC; duplicate detection compares a composed case-folded
# key. Renumber by landing order vs READY pile (D402-D444
# claimed), never force.
_people738 = read("apps/glass-photos/src/people.cpp")
check("D581 Photos People NFC name identity",
      "NormalizationForm_C" in _people738
      and "toCaseFolded()" in _people738
      and "nameKey(people[i].name) == want" in _people738
      and "Batch738" in _people738
      and "Batch738" in read(
          "apps/glass-photos/tests/people-test.cpp"))

# batch740 guard (edit fragment applied to existing check above; orphan lines dropped: 1)
# --- (renumbered, batch740) VM guest agents ship to installed systems
# (packaging batch740): live carried qemu-guest-agent +
# spice-vdagent beside open-vm-tools and customize enabled
# qemu-guest-agent, but install-targets/glass-shell depends/
# installer enable/preset had them not, so installed QEMU/SPICE
# VMs lost resize/clipboard/host integration. Renumber by
# landing order, never force.
check("D582 qemu-guest-agent+spice-vdagent installed parity",
      all(x in read("scripts/install-targets.txt")
          and f"'{x}'" in read("packaging/glass-shell/PKGBUILD")
          and f"depends = {x}" in read(
              "packaging/glass-shell/.SRCINFO")
          for x in ("qemu-guest-agent", "spice-vdagent"))
      and '"qemu-guest-agent"' in read(
          "apps/glass-installer/src/backend.cpp")
      and "enable qemu-guest-agent.service" in read(
          "shell/data/systemd/90-vision.preset")
      and "batch740" in read("scripts/install-targets.txt"))

# batch741 guard
# --- (renumbered, batch741) Settings ini write safety (security batch741):
# iniSet/iniRemove in both Settings backends treated
# "exists but unreadable" like "absent" (empty line list +
# QSaveFile rename = one-key clobber of kdeglobals/kwinrc/
# kcminputrc, read-only mode defeated) and a FIFO at the
# config path blocked QFile::open on the GUI thread forever.
# iniReadForWrite refuses non-regular/unreadable/oversize
# configs, follows symlinks to the canonical target.
# Renumber by landing order vs READY pile (D402-D445
# claimed), never force.
_ini741a = read("apps/glass-settings/src/settingsbackend.cpp")
_ini741b = read("apps/glass-settings/src/personalinputbackend.cpp")
check("D583 Settings ini writes refuse unreadable/non-regular configs",
      "iniReadForWrite" in _ini741a and "iniReadForWrite" in _ini741b
      and "batch741" in _ini741a and "batch741" in _ini741b
      and "S_ISREG" in _ini741a and "S_ISREG" in _ini741b
      and "O_NONBLOCK" in _ini741a and "O_NONBLOCK" in _ini741b
      and "batch741" in read(
          "apps/glass-settings/tests/ini-write-safety-test.cpp"))

# batch742 guard
# --- (renumbered, batch742) SheetField editing grammar (frontend742, Testing
# batch739 F1-F10): window Ctrl shortcuts gated on no-sheet +
# focus-not-EditableText, Return through confirm() so a
# disabled primary cannot be bypassed, dotted-folder/dotfile
# base-name selection, AT label not placeholder, shared
# GlassTextField paint, Open With filter focus + arrow
# forwarding, disabled/hover/Edit-menu/wheel grammar, stale
# text cleared + invalid reason, RTL mirroring. Renumber by
# landing order vs READY pile, never force.
_sf742 = read("apps/glass-files/qml/Main.qml")
check("D584 SheetField batch739 F1-F10",
      "readonly property bool fileKeysLive:" in _sf742
      and "function confirm()" in _sf742
      and ".confirmed()" not in _sf742
      and "function focusBaseName(isDir)" in _sf742
      and "Accessible.name: sf.label" in _sf742
      and "Theme.radiusField" in _sf742
      and "openWithFilter.focusField()" in _sf742
      and "sheetEditMenu" in _sf742
      and "batch742" in read(
          "apps/glass-files/tests/sheetfield-test.py"))

# batch743 guard
# --- (renumbered, batch743) World Clock city search spelling (backend743):
# tz ids are ASCII-ised (Sao_Paulo/Zurich/Ndjamena), so plain
# toLower() contains() never matched the spelling a person
# types (São Paulo/Zürich/N'Djamena/New-York) and the city did
# not exist in search. Query and candidates fold through
# WorldClock::searchKey. Renumber by landing order vs READY
# pile (D402-D446 claimed), never force.
_wc743 = read("apps/glass-clock/src/worldclock.cpp")
_be743 = read("apps/glass-clock/src/backend.cpp")
check("D585 World Clock search folds typed city spelling",
      "QString searchKey(const QString& text)" in _wc743
      and "NormalizationForm_KD" in _wc743
      and "WorldClock::searchKey(query)" in _be743
      and "WorldClock::searchKey(city)" in _be743
      and "batch743" in read(
          "apps/glass-clock/tests/worldclock-test.cpp"))

# batch745 guard (edit fragment applied to existing check above; orphan lines dropped: 1)
# --- (renumbered, batch745) cpupower governor persistence (packaging745):
# Settings setCpuGovernor writes governor= to
# /etc/default/cpupower, but cpupower was live-profile-only
# (glass-settings optdepends, absent from install-targets /
# gen729.1 closure, cpupower.service enabled nowhere), so the
# chosen governor silently reverted at every reboot on
# installed systems. cpupower is now an install target +
# glass-settings depends, enabled by installer, preset and
# live customize. Renumber by landing order vs READY pile,
# never force.
check("D586 cpupower governor persistence installed+enabled",
      "cpupower" in _targets
      and "'cpupower'" in read("packaging/glass-settings/PKGBUILD").split("optdepends")[0]
      and "cpupower:" not in read("packaging/glass-settings/PKGBUILD")
      and '"cpupower"' in read("apps/glass-installer/src/backend.cpp")
      and "enable cpupower.service" in read("shell/data/systemd/90-vision.preset")
      and "cpupower.service" in read("profile/airootfs/root/customize_airootfs.sh"))

# batch746 guard
# --- (renumbered, batch746) VPN kill switch forward chain (security batch746):
# the nftables table had only an output chain, so forwarded
# hotspot/NAT/container/VM traffic never traversed it and left
# outside the tunnel. Forward hook, policy drop, tunnel
# interfaces only in both directions. Renumber by landing
# order vs READY pile, never force.
_ks746 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D587 vpn kill switch drops non-tunnel forwarding",
      "batch746" in _ks746
      and "chain forward" in _ks746
      and "type filter hook forward" in _ks746
      and 'iifname { \\"tun*\\"' in _ks746
      and "batch746" in read(
          "apps/glass-settings/tests/trusted-tools-test.cpp"))

# batch747 guard
# --- (renumbered, batch747) PillButton batch744 findings (frontend batch747):
# topmost focus ring, enabled gate, dwell single-fire,
# Space arm/release, pressedVisual, AT checkable, primary/
# compact backdrop suppression. Renumber by landing order
# vs READY pile (D402-D447 claimed), never force.
_pb747 = read("shell/qml/PillButton.qml")
check("D588 PillButton focus/enabled/dwell/keyboard",
      "id: focusRingRect" in _pb747
      and "enabled: root.inputEnabled && root.enabled" in _pb747  # merged, stronger
      and "dwellSuppressClick" in _pb747
      and "spaceArmed" in _pb747
      and "pressedVisual" in _pb747
      and "batch747" in read("shell/tests/pillbutton-test.py"))

# batch748 guard
# --- (renumbered, batch748) numeric artist names (backend748): a bare leading
# number separated by a space from an "Artist - Title" filename
# remainder is part of the artist ("3 Doors Down", "30 Seconds
# to Mars"), never stripped as a track number; zero-padded /
# dot / dash track prefixes still strip. Renumber by landing
# order vs READY pile, never force.
_lib748 = read("apps/glass-music/src/libraryscan.cpp")
check("D589 library scan keeps numeric artist names",
      "numericArtist" in _lib748
      and "batch748" in _lib748.lower()
      and "3 Doors Down" in _lib748
      and "batch748" in read(
          "apps/glass-music/tests/libraryscan-test.cpp"))

# batch750 guard (edit fragment applied to existing check above; orphan lines dropped: 1)
# --- (renumbered, batch750) packaging batch750: GPU driver parity. Live profile
# carries vulkan-intel/vulkan-radeon (Vulkan ICDs) and
# intel-media-driver/libva-mesa-driver (VA-API drivers), but the
# installed closure shipped mesa+vulkan-icd-loader+libva alone:
# Vulkan loader with zero devices, libva with no driver (Firefox
# hardware decode off) on installed systems while live works.
# Renumber D448+pkgrel+target-count by landing order vs READY
# pile, hand-merge, never force.
_shell750 = read("packaging/glass-shell/PKGBUILD")
check("D590 GPU Vulkan/VA drivers installed parity (batch750)",
      # libva-mesa-driver merged into mesa upstream (provides);
      # target is mesa, name stays in PKGBUILD/profile only.
      all(d in _targets for d in ("vulkan-intel", "vulkan-radeon",
          "intel-media-driver", "mesa"))
      and "libva-mesa-driver" not in _targets
      and all(f"'{d}'" in _shell750.split("optdepends")[0]
              for d in ("vulkan-intel", "vulkan-radeon",
                        "intel-media-driver", "libva-mesa-driver"))
      and "batch750" in read("scripts/security-guards-test.py"))

# batch751 guard
# --- (renumbered, batch751) signed-auto-allow loopback (security batch751):
# watcher awk took only proto/port/pid from ss and opened
# permanent+runtime default-zone ports for loopback-only
# packaged listeners (CUPS/resolved/[::1]) the per-app pane
# already excludes as network-unreachable. Renumber by
# landing order vs READY pile, never force.
_sa751 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D591 signed-auto-allow skips loopback-only listeners",
      "batch751" in _sa751
      and "addr ~ /^127\\./" in _sa751
      and 'addr == "[::1]"' in _sa751
      and "batch751" in read(
          "apps/glass-settings/tests/trusted-tools-test.cpp"))

# batch752 guard
# --- (renumbered, batch752) CircleBtn live gate (frontend batch752, testing
# batch749 F1-F10): edit/unavailable/cascade circles inert
# on mouse+Keys+AT+dwell, topmost focus ring, dwell
# suppress, circular hit, off-disc token. Renumber by
# landing order vs READY pile (D402-D448 claimed), never force.
_cc752 = read("shell/qml/ControlCentre.qml")
check("D592 CircleBtn live gate + focus ring + dwell suppress",
      "readonly property bool live:" in _cc752
      and "id: circFocusRing" in _cc752
      and "dwellSuppressClick" in _cc752
      and "function insideCircle" in _cc752
      and "batch752" in read("shell/tests/circlebtn-test.py"))

# batch753 guard
# --- (renumbered, batch753) Calendar YEARLY ordinal BYDAY year scope
# (backend753 Dec 25): an ordinal BYDAY in a YEARLY rule with
# no BYMONTH counts within the year (RFC 5545 BYDAY=20MO =
# 20th Monday of the year); expanding the monthly ordinal in
# all 12 months made 20MO never recur and 2TU/-1FR fire
# monthly. With BYMONTH the ordinal stays month-scoped.
# Renumber by landing order vs READY pile, never force.
_cal753 = read("apps/glass-calendar/src/backend.cpp")
check("D593 Calendar yearly ordinal BYDAY counts within year",
      "yearCandidates" in _cal753
      and "ordinal BYDAY with no BYMONTH counts" in _cal753
      and "20th Monday of the year" in _cal753
      and "Batch753" in read(
          "apps/glass-calendar/tests/ics-test.cpp"))

# batch755 guard (edit fragment applied to existing check above; orphan lines dropped: 1)
# --- (renumbered, batch755) wireless regulatory db installed parity (packaging755):
# wireless-regdb was live-profile-only; installed closure had
# networkmanager+wpa_supplicant but no regdb, so cfg80211 could
# not apply country rules (world 00). Renumber by landing order
# vs READY pile, never force.
_targets755 = [ln.strip() for ln in read("scripts/install-targets.txt").splitlines()
               if ln.strip() and not ln.strip().startswith("#")]
check("D594 wireless-regdb in install-targets + glass-shell depends (batch755)",
      "wireless-regdb" in _targets755
      and "wireless-regdb" in read("profile/packages.x86_64")
      and "'wireless-regdb'" in read("packaging/glass-shell/PKGBUILD").split("optdepends")[0]
      and "depends = wireless-regdb" in read("packaging/glass-shell/.SRCINFO"))

# batch756 guard
# --- (renumbered, batch756) Music file/remote text PlainText (security
# batch756): track/playlist/station names, lyrics, ICY
# StreamTitle (radioTitle/metaTitle) and error/report text
# are file/remote-controlled and reached QML Text with the
# AutoText default -- a title carrying <img src=loopback>
# was parsed as markup and fetched on display. Every
# dynamic Text sink in glass-music Main.qml is PlainText
# now (52 sinks, pinned by music-markup-test.py).
# Renumber by landing order vs READY pile, never force.
_music756 = read("apps/glass-music/qml/Main.qml")
check("D595 Music dynamic text PlainText, never AutoText",
      _music756.count("textFormat: Text.PlainText") >= 52
      and "RichText" not in _music756
      and "batch756" in read("apps/glass-music/src/backend.cpp")
      and "batch756" in read(
          "apps/glass-music/tests/music-markup-test.py"))

# batch757 guard
# --- (renumbered, batch757) Capsule live gate (frontend batch757, Testing754
# F1-F10): Edit Controls / missing radio / unsettled cascade
# must inert every Capsule route (mouse, Keys, AT, dwell),
# arrow is a visible focusable button, detail Focus matches
# main, subtitles name SSID/device, double-click absorbed.
# Renumber by landing order vs READY pile (through D450
# claimed), never force.
_cap757 = read("shell/qml/ControlCentre.qml")
check("D596 Capsule live gate all routes",
      "readonly property bool live:" in _cap757
      and "function activate()" in _cap757
      and "function capsuleActionAllowed()" in _cap757
      and "available: System.wifiAvailable" in _cap757
      and "available: System.bluetoothAvailable" in _cap757
      and "batch757" in read("shell/tests/capsule-test.py"))

# batch758 guard
# --- (renumbered, batch758) Passwords intake refuses loader-refused entries
# (backend758): addEntry/setEntryTotp persisted oversize/
# spoof fields cleanVaultEntry drops whole on next launch,
# so the entry saved with no error then vanished. Intake
# caps mirror the loader caps. Renumber by landing order
# vs READY pile, never force.
_pw758 = read("apps/glass-passwords/src/backend.cpp")
check("D597 Passwords intake refuses loader-refused entries",
      "batch758" in _pw758
      and "intakeFieldOk(title.trimmed(), kMaxTitleChars" in _pw758
      and "intakeFieldOk(totpSecret.trimmed(), kMaxTotpChars" in _pw758
      and "batch758" in read(
          "apps/glass-passwords/tests/vaultintake-test.cpp"))

# batch760 guard (edit fragment applied to existing check above; orphan lines dropped: 1)
# --- (renumbered, batch760) xdg-user-dirs installed parity (packaging760):
# xdg-user-dirs was live-profile-only (live customize enables
# xdg-user-dirs-update.service); installed closure had
# glass-files/firefox/xdg-utils but no xdg-user-dirs, so fresh
# installed homes never got standard folders/user-dirs.dirs.
# Renumber by landing order vs READY pile, never force.
_targets760 = [ln.strip() for ln in read("scripts/install-targets.txt").splitlines()
               if ln.strip() and not ln.strip().startswith("#")]
check("D598 xdg-user-dirs in install-targets + glass-files depends (batch760)",
      "xdg-user-dirs" in _targets760
      and "xdg-user-dirs" in read("profile/packages.x86_64")
      and "'xdg-user-dirs'" in read("packaging/glass-files/PKGBUILD").split("optdepends")[0]
      and "depends = xdg-user-dirs" in read("packaging/glass-files/.SRCINFO"))

# batch761 guard
# --- (renumbered, batch761) archive/file text never AutoText markup (security
# batch761): entry names, archive file name, source/conflict
# paths, status and password-sheet text reach QML verbatim from
# an untrusted archive; every dynamic Archive Text sink and the
# shared GlassTitle title/subtitle must stay PlainText, else an
# <img src="http://127.0.0.1/..."> entry name is fetched on
# merely listing the archive. Renumber by landing order vs
# READY pile (claims through D451), never force.
_arc761 = read("apps/glass-archive/qml/Main.qml")
_title761 = read("apps/glass-ui/qml/GlassTitle.qml")
check("D599 archive text PlainText, never AutoText markup",
      _arc761.count("textFormat: Text.PlainText // batch761") >= 20
      and _title761.count("textFormat: Text.PlainText") >= 2
      and "batch761" in _title761
      and "batch761" in read("apps/glass-archive/src/backend.cpp")
      and "Text.RichText" not in _arc761
      and "batch761" in read(
          "apps/glass-archive/tests/archive-markup-test.py"))

# batch762 guard
# --- (renumbered, batch762) FileList batch762 (Testing 759): user text PlainText,
# double-click left-only, sort in place/recents inert, rejected
# folder drop unpainted. Renumber by landing order vs READY
# pile (through D452 claimed), never force.
_fl762 = read("apps/glass-files/qml/FileList.qml")
check("D600 FileList PlainText/guards/sort/drop batch762",
      _fl762.count("textFormat: Text.PlainText") >= 7
      and "mouse.button !== Qt.LeftButton" in _fl762
      and "pendingCollapse" in _fl762
      and "folderDrop.containsDrag && folderDrop.dropAccepted" in _fl762
      and "applySort" in read("apps/glass-files/src/filesmodel.cpp")
      and "batch762" in read("apps/glass-files/tests/filelist-test.py"))

# batch763 guard
# --- (renumbered, batch763) spreadsheet formula exponent literals (backend763):
# plain cells parse 1e3 and formatNum emits 5e+307, but the
# formula number scanner stopped at 'e', so =1e3 was #ERR.
# Exponent part consumed (incomplete 1e/1e+ rejected by
# toDouble); E3 stays a cell reference. Renumber by landing
# order vs READY pile, never force.
_sheet763 = read("apps/glass-spreadsheet/src/backend.cpp")
check("D601 spreadsheet formula exponent literals",
      "exponent literal =1e3" in _sheet763  # batch763 marker comment dropped in merge
      and "QLatin1Char('e')" in _sheet763
      and "batch763" in read(
          "apps/glass-spreadsheet/tests/formulaexponent-test.cpp"))

# batch766 guard
# --- (renumbered, batch766) Font Book / EmptyState / SidebarItem markup
# (security batch766): font family names are font-file-
# controlled (batch416 strips only control/bidi, <>" kept)
# and fc-list stderr reaches Fonts.error; AutoText sinks
# parsed markup and fetched <img> URLs. PlainText on all
# dynamic sinks. Renumber by landing order vs READY pile
# (SidebarItem label hunk identical to frontend577/587),
# never force.
_fonts766 = read("apps/glass-fonts/qml/Main.qml")
_empty766 = read("apps/glass-ui/qml/EmptyState.qml")
_side766 = read("apps/glass-ui/qml/SidebarItem.qml")
check("D602 fonts/EmptyState/SidebarItem PlainText sinks",
      _fonts766.count("textFormat: Text.PlainText") >= 3
      and _empty766.count("textFormat: Text.PlainText") >= 3
      and _side766.count("textFormat: Text.PlainText") >= 2
      and "RichText" not in _fonts766 + _empty766 + _side766
      and "batch766" in read("apps/glass-fonts/src/backend.cpp")
      and "batch766" in read(
          "apps/glass-fonts/tests/fonts-markup-test.py"))

# batch767 guard
# --- (renumbered, batch767) ColumnView batch764 F1-F10 (frontend767): markup
# filenames/tags literal, context menus wired, multi-drag
# pendingCollapse, selection truth, keyboard column focus,
# refresh/prune + sort in entriesFor, real scroll geometry,
# probe-before-count drops, tag-chip x-only removal, AT/RTL.
# Renumber by landing order vs READY pile (through D453
# claimed), never force.
_cv767 = read("apps/glass-files/qml/ColumnView.qml")
check("D603 ColumnView batch764 fixes",
      _cv767.count("textFormat: Text.PlainText") >= 6
      and "signal contextRequested" in _cv767
      and "pendingCollapse" in _cv767
      and "function refreshAndPrune" in _cv767
      and "dropAccepted" in _cv767
      and "LayoutMirroring.enabled" in _cv767
      and "m_sortKey" in read("apps/glass-files/src/filesmodel.cpp")
          .split("FilesModel::entriesFor")[1]
          .split("QString FilesModel::uniqueName")[0]
      and "onContextRequested" in read(
          "apps/glass-files/qml/FilePane.qml")
      and "batch764" in read(
          "apps/glass-files/tests/columnview-test.py"))

# batch768 guard
# --- (renumbered, batch768) calculator grouped numbers (backend768): format()
# displays "1,234,567.5" but the expression scanner stopped at
# the first comma, so "1,000 + 1" was an error -- the
# calculator could not read back its own result. Exactly the
# emitted grouping parses (first group 1-3, then threes);
# malformed "1,00" stays unreadable. Renumber by landing
# order vs READY pile, never force.
_calc768 = read("apps/glass-calculator/src/backend.cpp")
check("D604 calculator grouped number literals",
      "batch768" in _calc768
      and "groups.first().size() <= 3" in _calc768
      and "batch768" in read(
          "apps/glass-calculator/tests/groupednumber-test.cpp"))

# batch771 guard
# --- (renumbered, batch771) notification markup un-escape bypass (security
# batch771): stripMarkup un-escapes &lt;/&gt; after tag
# removal, so entity-spelled <img> reaches stored summary/
# body; app name/action labels verbatim. Sinks PlainText.
_notif771 = read("shell/qml/NotificationCard.qml")
_centre771 = read("shell/qml/NotificationCentre.qml")
_pill771 = read("shell/qml/PillButton.qml")
check("D605 notification text sinks PlainText (batch771)",
      _notif771.count("Text.PlainText") >= 2
      and "Text.PlainText" in _centre771
      and "Text.PlainText" in _pill771
      and "batch771" in read("shell/src/notificationserver.cpp")
      and "batch771" in read("shell/tests/notif-markup-test.py"))

# batch772 guard
# --- (renumbered, batch772) AclRow grammar (frontend batch772, Testing769
# F1-F10): ACL edit focus survival, named+confirmed Remove,
# scope/effective AT, capped grants, Space/roving/context
# menu, read-only on-fill, mask cap label. Renumber by
# landing order vs READY pile (D454 claimed), never force.
_acl772 = read("apps/glass-files/qml/GetInfo.qml")
check("D606 AclRow focus/AT/capped grammar",
      "_restoreAclFocus" in _acl772
      and "Remove %1, %2" in _acl772
      and "font.strikeout: aclChip.capped" in _acl772
      and "batch772" in _acl772
      and '"effectivePerms"' in read(
          "apps/glass-files/src/filesmodel.cpp")
      and "Mask (cap)" in read(
          "apps/glass-files/src/filesmodel.cpp")
      and "disabledSelection" in read(
          "apps/glass-ui/qml/Theme.qml"))

# batch773 guard
# --- (renumbered, batch773) a11y junk shared value must not shadow local choice
# (backend773): common/glassa11y.h readBool treated any present
# shared-store value as the answer, so an unrecognised one
# ("maybe", 2) masked the real Settings-local migration value
# and Photos/Music read the fallback instead of the user's
# stored choice. Only a recognised shared bool/string wins;
# junk falls through to local, then fallback. Renumber by
# landing order vs READY pile (claims through D454), never force.
_a11y773 = read("common/glassa11y.h")
check("D607 a11y junk shared value falls through to local",
      "recognisedBool" in _a11y773
      and "batch773" in _a11y773
      and "if (shared.isValid()) return boolFromValue" not in _a11y773
      and "junk shared value falls through" in read(
          "apps/glass-photos/tests/audiodescription-test.cpp"))

# batch776 guard
# --- (renumbered, batch776) camera device-name markup (security batch776):
# V4L2 cap.card/driver/bus_info and QtMultimedia description are
# device-chosen (32-byte card fits <img src=http://127.0.0.1/x>),
# status/error/viewing name are file-controlled; QML Text
# AutoText parsed markup and fetched img sources on merely
# opening Camera / its Devices panel. All dynamic sinks in
# glass-camera Main.qml + SidebarItem label/badge are now
# Text.PlainText. Renumber by landing order vs READY pile
# (D402-D454 claimed), never force.
_cam776 = read("apps/glass-camera/qml/Main.qml")
_side776 = read("apps/glass-ui/qml/SidebarItem.qml")
check("D608 camera device/file text sinks PlainText (batch776)",
      _cam776.count("textFormat: Text.PlainText") >= 24
      and _side776.count("textFormat: Text.PlainText") >= 2
      and "batch776" in read("apps/glass-camera/src/backend.cpp")
      and "batch776" in read(
          "apps/glass-camera/tests/camera-markup-test.py"))

# batch777 guard
# --- (renumbered, batch777) Camera format capability truth (frontend batch777,
# Testing batch774): stage chips coloured MJPG/YUYV green by
# label match -- false for Qt-only cameras (resolution labels),
# false for non-capture devices, silent on the format capture
# actually uses, and inert pills reading as a picker. Chips
# gone; Devices detail is the one labelled home (Formats:/
# Resolutions:, chosen marked in words, capped +N, empty
# stated, PlainText, AT name); backend dedupes fourcc and
# reports captureFormat only for capture-capable devices.
# Renumber by landing order vs READY pile (D402-D455 claimed),
# never force.
_cam777 = read("apps/glass-camera/qml/Main.qml")
_camb777 = read("apps/glass-camera/src/backend.cpp")
check("D609 Camera format capability truthful, no fake chips",
      "component FormatChip" not in _cam777
      and 'modelData === "MJPG"' not in _cam777
      and "used for capture" in _cam777
      and "No formats reported" in _cam777
      and '"captureFormat"' in _camb777
      and '"formatsAreResolutions"' in _camb777
      and "formats.contains(f)" in _camb777
      and "batch774" in read(
          "apps/glass-camera/tests/formatchip-test.py"))

# batch778 guard
# --- (renumbered, batch778) spreadsheet tiny value never displays as zero
# (backend778): formatNum's within-1e-9-of-integer test showed
# a real nonzero cell (1e-10) as "0" while dependents used the
# true value. Only exact integers display as integers.
_sheet778 = read("apps/glass-spreadsheet/src/backend.cpp")
check("D610 spreadsheet tiny value not displayed as zero",
      "v == std::round(v)" in _sheet778
      and "std::abs(v - std::round(v)) < 1e-9" not in _sheet778
      and "batch778" in _sheet778
      and "batch778" in read(
          "apps/glass-spreadsheet/tests/tinyvalue-test.cpp"))

# batch781 guard
# --- (renumbered, batch781) Podcasts feed text PlainText (security batch781):
# remote RSS/Atom feed/episode titles + dates are verbatim
# feed-controlled strings (entities decode to literal <img>),
# feed title persists as subscription SidebarItem label; QML
# AutoText would fetch an <img> URL on display. Renumber by
# landing order vs READY pile, never force.
_pod781 = read("apps/glass-podcasts/qml/Main.qml")
_side781 = read("apps/glass-ui/qml/SidebarItem.qml")
check("D611 Podcasts feed text PlainText, never AutoText markup",
      _pod781.count("textFormat: Text.PlainText") >= 5
      and _side781.count("textFormat: Text.PlainText") >= 2
      and "batch781" in read("apps/glass-podcasts/src/feedparse.h")
      and "batch781" in read(
          "apps/glass-podcasts/tests/podcasts-markup-test.py"))

# batch782 guard
# --- (renumbered, batch782) LangButton/LangPicker grammar (frontend782, Testing
# batch779 F1-F8): picker focus contained + returned to anchor,
# one picker at a time, open state, detected/offline pill truth,
# press/repeat/type-ahead, wheel/resize/scroll/pair-change
# dismiss instead of stale detach. Renumber by landing order
# vs READY pile (D402-D456 claimed), never force.
_lang782 = read("apps/glass-translate/qml/Main.qml")
_pop782 = read("apps/glass-ui/qml/GlassPopover.qml")
check("D612 LangButton picker focus/open/label grammar",
      "if (picker.shown) return" in _lang782
      and "closeOtherPicker" in _lang782
      and "open: fromPicker.shown" in _lang782
      and "Detect language \u00b7 %1" in _lang782
      and "anchorItem" in _pop782
      and "suppressFocusReturn" in _pop782
      and "clickAwayHandler" in _pop782
      and "langbutton-test.py" in read(
          "apps/glass-translate/tests/run-langbutton-test.sh"))

# batch783 guard
# --- (renumbered, batch783) Writer oversize save refused (backend batch783):
# readFile caps at 2 MiB but writeFile accepted any size, so a
# >2 MiB document saved "successfully" and then could not be
# reopened in Writer. One shared kMaxEditorBytes, checked on the
# UTF-8 byte count before QSaveFile touches the original.
# Renumber by landing order vs READY pile, never force.
_w783 = read("apps/glass-writer/src/backend.cpp")
check("D613 writer oversize save refused before write",
      "kMaxEditorBytes = 2 * 1024 * 1024" in _w783
      and "fi.size() > kMaxEditorBytes" in _w783
      and "bytes.size() > kMaxEditorBytes" in _w783
      and "could " in _w783 and "not reopen it" in _w783
      and "batch783" in _w783
      and "batch783" in read(
          "apps/glass-writer/tests/oversizesave-test.cpp"))

# batch786 guard
# --- (renumbered, batch786) Disks device text PlainText (security batch786):
# lsblk LABEL/MODEL + derived parentName are device-chosen
# verbatim strings (USB volume label / firmware model fits
# <img src=http://127.0.0.1/x>); status/error/SMART detail embed
# volume names/mount points/tool output, GlassDialog title
# embeds the volume name. QML AutoText would fetch an <img> URL
# on opening Disks. Renumber by landing order vs READY pile,
# never force.
_disks786 = read("apps/glass-disks/qml/Main.qml")
_dlg786 = read("apps/glass-ui/qml/GlassDialog.qml")
check("D614 Disks device text PlainText, never AutoText markup",
      _disks786.count("textFormat: Text.PlainText") >= 24
      and _dlg786.count("textFormat: Text.PlainText") >= 2
      and "batch786" in read("apps/glass-disks/src/backend.cpp")
      and "batch786" in read(
          "apps/glass-disks/tests/disks-markup-test.py"))

# batch787 guard
# --- (renumbered, batch787) Music HeaderCell sort grammar (frontend787, merging
# frontend286): per-view three-state sort, narrow column drop,
# collation/secondary keys, wheel/double/right, header arrows,
# ColumnHeader AT. Renumber by landing order vs READY pile.
_hc787 = read("apps/glass-music/qml/Main.qml")
check("D615 Music HeaderCell per-view sort + header grammar",
      "sortByView" in _hc787 and "batch787" in _hc787
      and "Accessible.ColumnHeader" in _hc787
      and "showAlbumCol" in _hc787
      and "compareTracks" in _hc787
      and "batch787" in read(
          "apps/glass-music/tests/headercell-test.py"))

# batch788 guard
# --- (renumbered, batch788) Text oversize save (backend batch788): loadFile
# caps at 16 MiB (kMaxTextFileBytes) but saveFile accepted
# any size and claimed success -- a >16 MiB paste overwrote
# the previous good file, then Open refused it with the
# 16 MB limit error. saveFile now judges the encoded bytes
# against the same cap before QSaveFile touches the file.
# Renumber by landing order vs READY pile, never force.
_text788 = read("apps/glass-text/src/backend.cpp")
check("D616 Text refuses oversize save it cannot reopen",
      "Batch788" in _text788
      and "bytes.size() > kMaxTextFileBytes" in _text788
      and "over the 16 MB limit Text can" in _text788
      and "batch788" in read(
          "apps/glass-text/tests/oversizesave-test.cpp"))

# batch791 guard
# --- (renumbered, batch791) Calendar remote text PlainText (security batch791):
# CalDAV/ICS SUMMARY/LOCATION/ORGANIZER CN, calendar names and
# sync error/status reached QML Text with no textFormat, so
# AutoText parsed <img> markup in a hostile invite title and
# fetched it on display. Renumber by landing order vs READY
# pile (D402-D457 claimed), never force.
_cal791 = read("apps/glass-calendar/qml/Main.qml")
check("D617 calendar remote-text PlainText sinks",
      _cal791.count("textFormat: Text.PlainText") >= 23
      and "batch791" in read("apps/glass-calendar/src/backend.cpp")
      and "batch791" in read(
          "apps/glass-calendar/tests/calendar-markup-test.py"))

# batch792 guard
# --- (renumbered, batch792) Translate Chip live/press grammar (frontend792,
# testing789 F1-F8): hidden/empty chips must not keep focus or
# fire, Space arms/releases, roving Flow groups, hover is not
# selection. Renumber by landing order vs READY pile (D458
# claimed by parallel batches), never force.
_chip792 = read("apps/glass-translate/qml/Main.qml")
check("D618 Translate Chip ancestor-live + press grammar",
      "_liveNow" in _chip792 and "_releaseIfDead" in _chip792
      and "_spaceHeld" in _chip792 and "_tabStop" in _chip792
      and "copyChip: true" in _chip792
      and "batch789" in _chip792
      and "batch792" in read(
          "apps/glass-translate/tests/chip-test.py"))

# batch793 guard
# --- (renumbered, batch793) Code oversize save refused (backend batch793):
# readFile caps at 2 MiB but writeFile accepted any size, so a
# >2 MiB file saved "successfully", overwrote the previous good
# file, and then could not be reopened in Code. One shared
# kMaxEditorBytes, checked on UTF-8 bytes before QSaveFile.
# Renumber by landing order vs READY pile, never force.
_c793 = read("apps/glass-code/src/backend.cpp")
check("D619 code oversize save refused before write",
      "kMaxEditorBytes = 2 * 1024 * 1024" in _c793
      and "fi.size() > kMaxEditorBytes" in _c793
      and "bytes.size() > kMaxEditorBytes" in _c793
      and "could " in _c793 and "not reopen it" in _c793
      and "batch793" in _c793
      and "batch793" in read(
          "apps/glass-code/tests/oversizesave-test.cpp"))

# batch796 guard
# --- (renumbered, batch796) Weather remote text PlainText (security batch796):
# place name/region (geocoding/reverse-geocode), NWS alert
# title/detail/source and notes/error reached QML Text with no
# textFormat, so AutoText parsed <img src=...> and fetched it.
# Every dynamic Text sink pins PlainText; renumber by landing
# order vs READY pile, never force.
_weather796 = read("apps/glass-weather/qml/Main.qml")
check("D620 Weather remote text PlainText, never AutoText",
      _weather796.count("textFormat: Text.PlainText") >= 66
      and "batch796" in read("apps/glass-weather/src/backend.cpp")
      and "batch796" in read(
          "apps/glass-weather/tests/weather-markup-test.py"))

# batch797 guard
# --- (renumbered, batch797) Notes MenuPop container grammar (frontend797,
# testing794 F1-F8): user text PlainText in menus, catcher
# dismisses on any button/wheel with toolbar exempt, AT/focus
# grammar, shortcuts gated, scroll affordance, clamped/RTL
# position, exit motion on menuGlass, no dead shadow.
# Renumber by landing order vs READY pile (D459 double-claimed
# by 792/793, parallel lanes may claim D460), never force.
_pop797 = read("apps/glass-notes/qml/Main.qml")
check("D621 Notes MenuPop container grammar",
      _pop797.count("textFormat: Text.PlainText") >= 3
      and "onPressed: win.closeMenu()" in _pop797
      and "Accessible.role: Accessible.PopupMenu" in _pop797
      and "_focusFirstRow" in _pop797
      and "GlassScrollBar { target: popFlick" in _pop797
      and "color: Theme.menuGlass" in _pop797
      and "menuShadowComp" not in _pop797
      and "batch797" in _pop797
      and "batch794" in _pop797
      and "batch797" in read(
          "apps/glass-notes/tests/menupop-test.py"))

# batch798 guard
# --- (renumbered, batch798) reminders repeat anchor day (backend batch798):
# step-wise addMonths/addYears clamped Jan 31 -> Feb 28 and the
# clamped day stuck, drifting a monthly 31st (yearly Feb 29)
# reminder to the 28th forever. advanceRepeat keeps the stored
# repeatAnchorDay, clamping short months for one cycle only;
# manual due/repeat edits clear the anchor. Renumber by landing
# order vs READY pile (through D459 claimed), never force.
_rem798 = read("apps/glass-reminders/src/backend.cpp")
check("D622 reminders monthly/yearly repeat keeps anchor day",
      "advanceRepeat" in _rem798
      and "repeatAnchorDay" in _rem798
      and "batch798" in _rem798
      and "next.addMonths(1)" not in _rem798
      and "batch798" in read(
          "apps/glass-reminders/tests/repeatanchor-test.cpp"))

# batch801 guard
# --- (renumbered, batch801) OTP copy concealed on clipboard (security batch801):
# NotificationServer::copyCode plain-text copy left the
# verification code unmarked, so clipboard managers archived
# it verbatim (Keep policy: shell Search history too) and the
# 30s delete-after-use clear never reached the archive.
# Concealed markers (batch616 consumer / batch716 producer
# set) now ride alongside the plain text. Renumber by landing
# order vs READY pile, never force.
_notif801 = read("shell/src/notificationserver.cpp")
check("D623 OTP copy concealed on clipboard",
      "batch801" in _notif801
      and "application/x-vision-concealed" in _notif801
      and "clip->setText(code)" not in _notif801
      and "batch801" in read("shell/tests/otp-clipboard-test.py"))

# batch802 guard
# --- (renumbered, batch802) MinusBadge edit gate (frontend batch802, Testing
# batch799 F1-F8): one live gate + removeControl route,
# focus handoff/announce, edit inset, hover/press, right/
# middle/wheel swallowed, pointer shield, Space arm/release.
# Renumber by landing order vs READY pile, never force.
_cc802 = read("shell/qml/ControlCentre.qml")
check("D624 MinusBadge gated removal",
      "function removeControl(" in _cc802
      and 'if (!win.editing || key === "") return' in _cc802
      and "focusNextBadge" in _cc802
      and "removalShield" in _cc802
      and "spaceArmed" in _cc802
      and "batch802" in read("shell/tests/minus-badge-test.py"))

# batch803 guard
# --- (renumbered, batch803) ELF identity vs host (backend803): compatroute's
# elfArchBlocker knew only x86_64/aarch64, so RISC-V/LoongArch/
# PPC64/s390/MIPS/ARM binaries, ET_REL object files, core dumps
# and truncated ELF magic scored native/AppImage-routable on
# x86_64. Whole header identity (class/encoding/e_type/e_machine
# vs host runnable set) now gates both lanes + compat-check.sh.
_compat803 = read("apps/glass-store/src/compatroute.h")
_script803 = read("scripts/compat-check.sh")
check("D625 ELF identity gates native/AppImage routing",
      "batch803" in _compat803
      and "243" in _compat803 and "258" in _compat803
      and "not-executable" in _compat803
      and "elf_block_reason" in _script803
      and "Batch803" in read(
          "apps/glass-store/tests/compatroute_test.cpp"))

# batch806 guard
# --- (renumbered, batch806) Translate clipboard-watch concealed copies
# (security batch806): clipboard watch ingested clip->text()
# regardless of concealed markers, so a password-manager /
# Wi-Fi PSK / OTP copy auto-loaded as the translation source,
# could be sent to the online service, and was persisted by
# the history timer. Concealed formats now never emit or
# seed the watch; explicit Paste is untouched.
# Renumber by landing order vs READY pile, never force.
_tr806 = read("apps/glass-translate/src/backend.cpp")
check("D626 translate clipboard watch ignores concealed copies",
      "clipboardConcealed" in _tr806
      and "passwordmanagerhint" in _tr806
      and "concealedtype" in _tr806
      and "transienttype" in _tr806
      and "application/x-vision-concealed" in _tr806
      and "clipboardWatchSeed" in _tr806
      and "batch806" in _tr806
      and "batch806" in read(
          "apps/glass-translate/tests/translate-test.cpp"))

# batch807 guard
# --- (renumbered, batch807) installer Check keyboard/AT + flat tokens (frontend
# batch807, Testing batch804 F1-F8): license-agree checkbox was
# mouse-only (install blocked for keyboard/AT), IC never loaded,
# white check on pale accent, glassAlpha capsule on flat surface.
# Renumber by landing order vs READY pile, never force.
_inst807 = read("apps/glass-installer/qml/Main.qml")
check("D627 installer Check focusable/AT/flat",
      "Accessible.role: Accessible.CheckBox" in _inst807
      and "Keys.onSpacePressed" in _inst807
      and "Theme.increaseContrast = Prefs.increaseContrast" in _inst807
      and "Theme.accentInk" in _inst807
      and "batch807" in _inst807
      and "batch807" in read("apps/glass-installer/tests/check-test.py"))

# batch808 guard
# --- (renumbered, batch808) Photos dedupe transitive identity (backend808):
# canonical-path and content-hash identity chain through an
# intermediate candidate (symlink with unreadable hash ->
# canonical target -> readable copy); union-find grouping,
# never winner-only comparison. Renumber by landing order.
_auto808 = read("apps/glass-photos/src/autolibrary.cpp")
check("D628 Photos dedupe transitive identity",
      "batch808" in _auto808
      and "byCanonical" in _auto808
      and "byContent" in _auto808
      and "batch808" in read(
          "apps/glass-photos/tests/autolibrary-test.cpp"))

# batch811 guard
# --- (renumbered, batch811) share-popover plain text (security batch811):
# GlassSharePopover title is a file/photo name or shared URL,
# row label is a .desktop Name verbatim; AutoText parsed
# <img src=...> in either and fetched it on sheet open.
# Renumber by landing order vs READY pile, never force.
_pop811 = read("apps/glass-ui/qml/GlassSharePopover.qml")
check("D629 share popover renders untrusted text plain",
      _pop811.count("textFormat: Text.PlainText") >= 6
      and "batch811" in _pop811
      and "batch811" in read("apps/glass-ui/src/glassshare.cpp")
      and "batch811" in read(
          "apps/glass-ui/tests/share-popover-markup-test.py"))

# batch812 guard
# --- (renumbered, batch812) Calendar Field grammar (frontend batch812, Testing
# batch809 F1-F8): numeric commit-on-blur (no typing self-
# rewrite), date/time segment stepping + field-level error,
# whole-field hover/cursor + right-click Edit menu, Return =
# sheet default, Esc revert/blur, AT labels/descriptions,
# maximumLength/clear/RTL, GlassTextField geometry, account
# fields disabled while syncing. Renumber by landing order
# vs READY pile, never force.
_cal812 = read("apps/glass-calendar/qml/Main.qml")
check("D630 Calendar Field batch812 grammar",
      "component Field:" in _cal812
      and "function stepSegment" in _cal812
      and "function validateEventFields" in _cal812
      and "openFieldEditMenu" in _cal812
      and "parseInt(text) || 1" not in _cal812
      and "batch812" in read(
          "apps/glass-calendar/tests/field-test.py"))

# batch813 guard
# --- (renumbered, batch813) Contacts phone search ignores formatting
# (backend813): a number stored "+91 98765 43210" must be
# findable by plain digits (and vice versa); digit-sequence
# match only for phone-shaped queries. Renumber by landing
# order vs READY pile, never force.
_contacts813 = read("apps/glass-contacts/src/backend.cpp")
check("D631 contacts phone search digit-sequence match",
      "phoneShapedQuery" in _contacts813
      and "phoneDigits" in _contacts813
      and "batch813" in _contacts813
      and "plain digits find space-formatted phone" in read(
          "apps/glass-contacts/tests/storedcontacts-test.cpp"))

# batch816 guard
# --- (renumbered, batch816) flatpakref remote/app parsed before routing
# (security batch816): a downloaded .flatpakref names both
# the app and the remote it installs from, and the Store
# route installs --noninteractive, adding that remote
# without showing sandbox permissions. The verdict must
# parse Name/Url, refuse missing/path-like/credentialed/
# plain-http refs, and name the real app + remote; the
# compat-check.sh mirror must agree. Renumber by landing
# order vs READY pile, never force.
_compat816 = read("apps/glass-store/src/compatroute.h")
check("D632 flatpakref Name/Url parsed, http remote refused",
      "flatpakRefValue" in _compat816
      and "validFlatpakRefName" in _compat816
      and "validFlatpakRefUrl" in _compat816
      and "batch816" in _compat816
      and "Sandbox permissions are shown before install"
          not in _compat816
      and "signed remote install" not in _compat816
      and "kFlatpakRefHeadBytes" in read(
          "apps/glass-store/src/backend.cpp")
      and "ref_name" in read("scripts/compat-check.sh")
      and "batch816" in read(
          "apps/glass-store/tests/flatpakref-test.py"))

# batch817 guard
# --- (renumbered, batch817) Mission Control batch814 F1-F8 (frontend817):
# drag strand/covered close, keyboard/AT, strip/grid scale,
# stale targets, wheel/double-click, snap target/restore,
# appearance/Clear/RT/IC/RM sync, caption/RTL. Renumber by
# landing order vs READY pile, never force.
_mc817 = read("effects/glass-mission-control/contents/ui/main.qml")
_mc817xml = read("effects/glass-mission-control/contents/config/main.xml")
_mc817cpp = read("shell/src/systemcontroller.cpp")
check("D633 Mission Control batch814 fixes",
      "restoreHome" in _mc817 and "pruneTargets" in _mc817
      and "clearGlass" in _mc817 and "captionFor" in _mc817
      and "DarkAppearance" in _mc817xml
      and "ReduceMotion" in _mc817xml
      and "DarkAppearance" in _mc817cpp
      and "batch817" in _mc817)

# batch818 guard
# --- (renumbered, batch818) Books library reading order (backend818): the
# title sort was toLower() codepoint order -- "Series 10"
# before "Series 2", accented titles after Z, equal titles
# in directory-walk order. Locale collation with numeric
# runs, en_US fallback for C/POSIX, title/path tie-break.
# Renumber by landing order vs READY pile, never force.
_books818 = read("apps/glass-books/src/backend.cpp")
check("D634 Books library collates titles in reading order",
      "QCollator collator(locale)" in _books818
      and "setNumericMode(true)" in _books818
      and "QLocale::C" in _books818
      and "batch818" in _books818
      and "batch818" in read(
          "apps/glass-books/tests/bookslibrary-test.cpp"))

# batch821 guard
# --- (renumbered, batch821) Podcasts feed fields cleaned (security batch821):
# server-controlled titles/dates were kept verbatim (bidi spoof;
# a >1 MiB channel title persisted to subscriptions.json made
# the batch381 bounded load drop every subscription on next
# launch) and episode link/audio kept userinfo at any length
# (https://trusted@evil/ host disguise + credentials to the
# handler, feed-sized xdg-open argv). cleanText caps/strips,
# openableUrl + openLink strip userinfo and cap 8192.
# Renumber by landing order vs READY pile, never force.
_fp821 = read("apps/glass-podcasts/src/feedparse.h")
_be821 = read("apps/glass-podcasts/src/backend.cpp")
check("D635 podcasts feed text capped, link userinfo stripped",
      "batch821" in _fp821
      and "cleanText(text, 512)" in _fp821
      and "resolved.setUserInfo(QString())" in _fp821
      and "u.setUserInfo(QString())" in _be821
      and "batch821" in read(
          "apps/glass-podcasts/tests/feedparse-test.cpp"))

# batch822 guard
# --- (renumbered, batch822) Installer SearchField keyboard/AT/search grammar
# (frontend batch822, Testing batch819 F1-F8): keyboard-only
# users could filter but never select; field/clear were AT-
# unnamed; Esc/clear, pointer, zone-display matching, diacritic
# folding, RTL/elide and focus-ring seams. Renumber by landing
# order vs READY pile (D467 claimed twice: batch818+821), never force.
_inst822 = read("apps/glass-installer/qml/Main.qml")
check("D636 installer searchfield F1-F8",
      "batch822-search-helpers-begin" in _inst822
      and "moveRequested(1)" in _inst822
      and 'accessibleName: qsTr("Search time zones")' in _inst822
      and 'Accessible.name: qsTr("Clear search")' in _inst822
      and "Keys.onEscapePressed" in _inst822
      and "selectByMouse: true" in _inst822
      and 'qsTr("No time zone matches' in _inst822
      and 'normalize("NFD")' in _inst822
      and "LayoutMirroring.enabled" in _inst822
      and "activeFocus ? 1 : 1" not in _inst822
      and "batch822" in read(
          "apps/glass-installer/tests/searchfield-test.py"))

# batch823 guard
# --- (renumbered, batch823) Writer encoding decode/refusal (backend823):
# readFile decoded every document as UTF-8 -- UTF-16 BOM docs
# opened as NUL garble, Latin-1 with U+FFFD, and Save overwrote
# the original with the garble. BOM sniff (UTF-16LE/BE only with
# a BOM, UTF-8 BOM stripped) + refuse undecodable/binary.
# Renumber D468 by landing order vs READY pile, never force.
_writer823 = read("apps/glass-writer/src/backend.cpp")
check("D637 Writer BOM decode, undecodable refused",
      "QStringDecoder decoder(encoding)" in _writer823
      and "Utf16LE" in _writer823 and "Utf16BE" in _writer823
      and "decoder.hasError()" in _writer823
      and "batch823" in _writer823
      and "fromUtf8(f.readAll())" not in _writer823
      and "batch823" in read(
          "apps/glass-writer/tests/encoding-test.cpp"))

# batch826 guard
# --- (renumbered, batch826) Monitor process text never AutoText markup
# (security batch826): row name is exe basename from argv0 /
# .desktop Name and inspector command is full /proc cmdline
# verbatim, so a process named/argued
# <img src="http://127.0.0.1:8080/x.png"> was parsed as rich
# text and fetched on merely opening Activity Monitor. Every
# Text sink in Main.qml pins textFormat: Text.PlainText.
# Renumber by landing order vs READY pile, never force.
_mon826 = read("apps/glass-monitor/qml/Main.qml")
check("D638 Monitor Text sinks pin PlainText (batch826)",
      _mon826.count("textFormat: Text.PlainText") >= 39
      and "batch826" in read("apps/glass-monitor/src/backend.cpp")
      and "batch826" in read(
          "apps/glass-monitor/tests/monitor-markup-test.py"))

# batch827 guard
# --- (renumbered, batch827) SDDM greeter login grammar (frontend827, Testing
# batch824 F1-F8): real secure field (no overlay MouseArea),
# keyboard/AT avatars, busy lock + verifying, exact Vision
# session first (no picker), Caps Lock + Reduce Motion,
# empty/long/many layout, AT/RTL/locale, URL-encoded mirror.
# Renumber by landing order vs READY pile, never force.
_g827 = read("shell/data/sddm/themes/vision/Main.qml")
check("D639 greeter batch824 F1-F8",
      "onClicked: password.forceActiveFocus()" not in _g827
      and "selectByMouse: true" in _g827
      and "Accessible.checked: userItem.selected" in _g827
      and "glass.desktop" in _g827
      and "sessionExactFound" in _g827
      and "Caps Lock is on" in _g827
      and "encodeURIComponent" in _g827
      and "batch827" in read("shell/tests/greeter-test.py"))

# batch828 guard
# --- (renumbered, batch828) Dictionary search diacritic folding (backend828):
# search compared toLower() only, so "cafe" never found the
# user's own "café" nor the system wordlist's café/résumé/
# naïve. Both loops and the query fold through
# dictionarySearchKey (case-fold + NFD mark strip + æ/œ/ß
# expansions); prefix semantics and the 60-row cap unchanged.
# Renumber by landing order vs READY pile, never force.
_dict828 = read("apps/glass-dictionary/src/backend.cpp")
check("D640 dictionary search folds diacritics",
      "dictionarySearchKey" in _dict828
      and "NormalizationForm_D" in _dict828
      and "batch828" in _dict828
      and "batch828" in read(
          "apps/glass-dictionary/tests/diacriticsearch-test.cpp"))

# batch831 guard
# --- (renumbered, batch831) Books text never AutoText markup (security batch831):
# .txt/.md book body is verbatim file content into readerText;
# title/path/error + SidebarItem/EmptyState/GlassSheet likewise.
# Renumber by landing order vs READY pile (D468 claimed), never force.
for _rel831 in ("apps/glass-books/qml/Main.qml",
                "apps/glass-ui/qml/SidebarItem.qml",
                "apps/glass-ui/qml/EmptyState.qml",
                "apps/glass-ui/qml/GlassSheet.qml"):
    _src831 = read(_rel831)
    # Merged form: textFormat on following line, not same-line.
    check("D641 " + _rel831 + " all Text PlainText (batch831)",
          _src831.count("textFormat: Text.PlainText")
          >= _src831.count("Text {"))
check("D642 batch831 contract in Books Main.qml",
      "batch831" in read("apps/glass-books/qml/Main.qml")
      and "batch831" in read(
          "apps/glass-books/tests/books-markup-test.py"))

# batch832 guard
# --- (renumbered, batch832) T1Row grouped-row grammar (frontend batch832, Testing
# batch829 F1-F10): AT-named toggles/sliders, no catch-all real
# setters, PlainText sinks, RTL mirroring in all 4 Team1 copies.
# Renumber by landing order vs READY pile (D402-D469 claimed).
_t1 = [read(f"apps/glass-settings/qml/Team1{n}Pane.qml")
       for n in ("Connect", "Input", "Personal", "System")]
check("D643 T1Row AT labels + no catch-all setters + RTL",
      all("label: rw.label" in t and "ctxSlug" in t
          and "LayoutMirroring.enabled: rw.rtl" in t
          and "else Backend.setInputMuted" not in t
          and "else Backend.setInputVolume" not in t
          and "textFormat: Text.PlainText" in t for t in _t1)
      and "batch832" in read(
          "apps/glass-settings/tests/t1row-test.py"))

# batch833 guard
# --- (renumbered, batch833) Archive Kind suffix echo bounded (backend833):
# kindOf() echoed the entry/source suffix verbatim/unbounded
# as "<SUFFIX> file" (200-char suffix -> 205-char Kind, space/
# bidi suffixes spoofed known kinds). Only an extension-like
# suffix (<=16, letters/digits/+/-/_) is echoed now, the
# Files kindFor rule; anything else is plain "File".
# Renumber by landing order vs READY pile, never force.
_arc833 = read("apps/glass-archive/src/backend.cpp")
check("D644 archive kind suffix echo bounded",
      "batch833" in _arc833
      and "ext.size() <= 16" in _arc833
      and "batch833" in read(
          "apps/glass-archive/tests/archivekind-test.cpp"))

# batch836 guard
# --- (renumbered, batch836) Terminal chrome PlainText (security batch836): tab
# title is OSC 0/2 payload verbatim and cwd is OSC 7, so every
# chrome Text sink in glass-terminal Main.qml must pin
# textFormat PlainText -- AutoText parsed a remote title's
# <img src=...> and fetched it. Renumber by landing order vs
# READY pile (max claimed D469), never force.
_term836 = read("apps/glass-terminal/qml/Main.qml")
check("D645 Terminal chrome text PlainText, never AutoText",
      _term836.count("textFormat: Text.PlainText") >= 17  # merged next-line form
      and "batch836" in _term836
      and "batch836" in read(
          "apps/glass-terminal/tests/terminal-markup-test.py"))

# batch837 guard
# --- (renumbered, batch837) VisionGlass decoration batch837 (frontend, Testing
# batch834 F1-F9): left-only discs/tile, verb enabled/checked
# sync, tile active-only, storedBool parity, Clear floor,
# outline both styles, centred clean caption, narrow priority,
# active-only glyphs. Renumber by landing order vs READY pile
# (D470 claimed), never force.
_dec837 = read("shell/decoration/visionglassdecoration.cpp")
check("D646 VisionGlass decoration batch834 fixes",
      _dec837.count("Qt::LeftButton") >= 4
      and "isCloseable()" in _dec837 and "setChecked(" in _dec837
      and "closeableChanged" in _dec837
      and "bool storedBool(" in _dec837
      and "0.30 + 0.62 * tint" in _dec837
      and _dec837.count("applyOutline(") >= 3
      and "captionClean" in _dec837 and "kTileMinWidth" in _dec837
      and "batch837" in read("shell/decoration/tests/decoration834-test.py") or "F1 left-only" in read("shell/decoration/tests/decoration834-test.py"))

# batch838 guard
# --- (renumbered, batch838) Recorder memo name dangling symlink (backend838):
# a dangling symlink at the predictable Memo <timestamp>.wav
# name counts as taken, so recording takes the next suffix
# instead of failing "could not create" (exists() follows
# links and read the planted link as free). Renumber by
# landing order vs READY pile, never force.
_rec838 = read("apps/glass-recorder/src/backend.cpp")
check("D647 Recorder memo name skips dangling symlink",
      "batch838" in _rec838
      and "QFileInfo(candidate).isSymLink()" in _rec838
      and "batch838" in read(
          "apps/glass-recorder/tests/memoname-test.cpp"))

# batch841 guard
# --- (renumbered, batch841) Screenshot chrome PlainText (security batch841):
# recent-capture names are on-disk filenames from the save
# folder listed on open, lastName/status embed file/folder
# names, so every Text sink in glass-screenshot Main.qml
# must pin textFormat PlainText -- AutoText parsed a planted
# filename's <img src=...> and fetched it. Renumber by
# landing order vs READY pile (max claimed D470), never force.
_shot841 = read("apps/glass-screenshot/qml/Main.qml")
check("D648 Screenshot chrome text PlainText, never AutoText",
      _shot841.count("textFormat: Text.PlainText") == 25  # merged next-line form
      and "batch841" in _shot841
      and "batch841" in read(
          "apps/glass-screenshot/tests/screenshot-markup-test.py"))

# batch842 guard
# --- (renumbered, batch842) Camera DarkSeg (frontend842, Testing839 F1-F8):
# always-dark segmented was keyboard/AT inoperable, unnamed
# Mode group, silent refusal while recording, dead zones,
# teleporting unequal cells, appearance-blind blanket fade,
# unelided labels, same-value refire. Renumber by landing
# order vs READY pile (D471 claimed), never force.
_dark842 = read("apps/glass-camera/qml/Main.qml")
check("D649 Camera DarkSeg keyboard/AT/recording grammar",
      # batch1107: DarkSeg clone replaced by GlassSegmented
      # appearanceDark (same keyboard/AT grammar in the
      # canonical control); recording gate stays on callers.
      "appearanceDark: true" in _dark842
      and "component DarkSeg" not in _dark842
      and _dark842.count(
          "enabled: win.canCapture && !Camera.recording") >= 2
      and "batch842" in read(
          "apps/glass-camera/tests/darkseg-test.py"))

# batch843 guard
# --- (renumbered, batch843) Help search matches every word (backend843): the
# whole query was one substring, so "memo recording" /
# "dock windows" found nothing though one topic contains both
# words. Each word substring-matches title or body, edge
# punctuation trimmed. Renumber by landing order vs READY
# pile, never force.
_help843 = read("apps/glass-help/src/backend.cpp")
check("D650 Help search matches every query word",
      "batch843" in _help843
      and "helpSearchKey(query).split" in _help843
      and "bool all = true" in _help843
      and "batch843" in read(
          "apps/glass-help/tests/search-test.cpp"))

# batch846 guard
# --- (renumbered, batch846) About report save dangling-link name (security
# batch846): saveSummary NewOnly refused a planted dangling
# symlink at "Vision OS System Report[ N].txt" but the
# QFileInfo::exists() taken-check followed the link, saw the
# name as free and failed the whole save instead of advancing
# to the next name. Renumber by landing order vs READY pile
# (max claimed D471 at batch841/838, 842-845 in flight),
# never force.
_about846 = read("apps/glass-about/src/backend.cpp")
check("D651 About saveSummary advances past dangling-link names",
      "QFileInfo(path).isSymLink()" in _about846
      and "batch846" in _about846
      and "batch846" in read(
          "apps/glass-about/tests/save-test.cpp")
      and "batch846" in read(
          "apps/glass-about/tests/save-link-test.py"))

# batch847 guard
# --- (renumbered, batch847) BackendError banner (frontend batch847, Testing
# batch844): plain-text selectable, raw tool classes suppressed,
# structured kind headline, focusable, capped, RTL/contrast.
# Renumber by landing order vs READY pile, never force.
_be847 = read("apps/glass-settings/qml/BackendError.qml")
check("D652 BackendError plain selectable capped focusable",
      "textFormat: TextEdit.PlainText" in _be847
      and "selectByMouse: true" in _be847
      and "org.freedesktop" in _be847
      and 'property string kind' in _be847
      and "activeFocusOnTab: root.visible" in _be847
      and "batch847" in _be847
      and "batch847" in read(
          "apps/glass-settings/tests/backend-error-test.py"))

# batch848 guard
# --- (renumbered, batch848) Weather after-midnight sunset (backend848): derived
# sun math treated sunset<=sunrise as inverted/absent, so a
# high-latitude summer day ending after local midnight
# (Reykjavik 02:55/00:04) lost daylight length, solar noon,
# sun-arc progress and countdown. sunsetEndMinutes adds 24 h
# only for an early-morning pair; inverted/equal stay absent.
# Renumber by landing order vs READY pile, never force.
_der848 = read("apps/glass-weather/src/derived.cpp")
check("D653 weather after-midnight sunset sun math",
      "sunsetEndMinutes" in _der848
      and "batch848" in _der848
      and "set + 24 * 60" in _der848
      and "batch848" in read(
          "apps/glass-weather/tests/derived-test.cpp"))

# batch851 guard
# --- (renumbered, batch851) Spotlight result markup (security batch851):
# SearchOverlay label/detail are verbatim file/app/calendar/
# contact/dictionary/mail/clipboard/history names rendered
# by AutoText Text sinks -- a downloaded file named
# <img src="http://127.0.0.1/x"> was parsed as rich text and
# fetched on merely searching. Every Text sink PlainText.
# Renumber by landing order vs READY pile, never force.
_search851 = read("shell/qml/SearchOverlay.qml")
check("D654 Spotlight text PlainText (batch851)",
      _search851.count("textFormat: Text.PlainText") == 21
      and "batch851" in _search851
      and "row.modelData.label" in _search851
      and "batch851" in read("shell/tests/search-markup-test.py"))

# batch852 guard
# --- (renumbered, batch852) window corner chrome (frontend batch852, Testing
# batch849 F1-F9): content corner clip mask hardware-gated
# (software RHI never blanks the window), AA arcs, typed
# per-corner radii + RTL divider, hairline token/IC weight,
# flat-gradient invariant, frame below modals, AT-ignored
# chrome, animated radii. Renumber by landing order vs READY
# pile, never force.
_win852 = read("apps/glass-ui/qml/GlassWindow.qml")
_pc852 = read("apps/glass-ui/qml/GlassWindowCornerRectPerCorner.qml")
_fb852 = read("apps/glass-ui/qml/GlassWindowCornerRect.qml")
check("D655 corner chrome clip/AA/typed radii/hairline/AT",
      "cornerclip.frag.qsb" in _win852
      and "GraphicsInfo.Software" in _win852
      and "antialiasing: true" in _pc852
      and "antialiasing: true" in _fb852
      and "Window.window" not in _pc852
      and "Window.window" not in _fb852
      and "Theme.hairlineWidth" in _win852
      and "Accessible.ignored: true" in _pc852
      and "Accessible.ignored: true" in _fb852
      and "batch852" in read("apps/glass-ui/tests/corner-chrome-test.py"))

# batch853 guard
# --- (renumbered, batch853) Reminders generic-repeat first occurrence (backend853):
# "weekly/monthly/yearly 9am" said after 9am rolled by the
# bare-time one-day rule, shifting the anchor weekday /
# day-of-month every later occurrence inherits. parseQuick now
# rolls one repeat period (Weekly +7d, Monthly +1mo, Yearly
# +1y; Daily/bare time +1d), like "every Saturday" already did.
# Renumber by landing order vs READY pile, never force.
_rem853 = read("apps/glass-reminders/src/backend.cpp")
check("D656 reminders repeat first occurrence rolls one period",
      "batch853" in _rem853
      and 'qp.repeat == QStringLiteral("Weekly")' in _rem853
      and "qp.date.addMonths(1)" in _rem853
      and "qp.date.addYears(1)" in _rem853
      and "batch853" in read(
          "apps/glass-reminders/tests/nl-test.cpp"))

# batch856 guard
# --- (renumbered, batch856) Dock text markup (security batch856):
# Dock hover/context/preview/stack labels are verbatim app
# .desktop names, window captions (web-page titles) and
# Downloads file names rendered by AutoText Text sinks -- a
# downloaded file named <img src="http://127.0.0.1/x"> in
# Downloads was parsed as rich text and fetched on opening
# the Dock stack. Every Text sink PlainText.
# Renumber by landing order vs READY pile, never force.
_dock856 = read("shell/qml/Dock.qml")
check("D657 Dock text PlainText (batch856)",
      _dock856.count("textFormat: Text.PlainText") >= 15  # later batches added Text
      and "batch856" in _dock856
      and "stackItem.modelData.name" in _dock856
      and "card.modelData.caption" in _dock856
      and "batch856" in read("shell/tests/dock-markup-test.py"))

# batch857 guard
# --- (renumbered, batch857) PaneIcon chip identity/states (frontend batch857,
# Testing batch854 F1-F10): pane identity is the stable
# untranslated id (backend panes()/paneGroups()), labels localise
# in Main displayName(); unknown id warns; selected ring,
# inactive/disabled mute, white glyph on darkened grounds,
# RT flatten + IC border, AT-ignored, one clamped size input.
# Renumber by landing order vs READY pile, never force.
_pane857 = read("apps/glass-settings/qml/PaneIcon.qml")
_main857 = read("apps/glass-settings/qml/Main.qml")
_back857 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D658 PaneIcon stable pane id + chip states",
      'QStringLiteral("Wi-Fi")' in _back857
      and 'return {tr("Wi-Fi")' not in _back857
      and 'qsTr("Advanced")' in _main857
      and "console.warn" in _pane857
      and "property bool selected" in _pane857
      and "property bool windowActive" in _pane857
      and 'glyphInk: "white"' in _pane857
      and _pane857.count("Accessible.ignored: true") >= 2
      and "Theme.sidebarChipRadius" in _pane857
      and 'pane: "Software Update"' in _main857
      and "batch857" in read(
          "apps/glass-settings/tests/paneicon-test.py"))

# batch858 guard
# --- (renumbered, batch858) saved-search kinds mirror Kind column (backend858):
# kindCategory's extension sets lagged filekind.cpp, so an
# Archives saved search missed backup.tgz, Audio missed .m4b,
# Images missed .heif, Code missed main.tsx -- files the same
# window labels Archive/Audio/Image/Code. Coarse categories
# unchanged; extensions aligned, extensionless Makefile/
# LICENSE included. Renumber by landing order vs READY pile,
# never force.
_ss858 = read("apps/glass-files/src/savedsearch.cpp")
check("D659 saved-search kinds mirror Kind column",
      "batch858" in _ss858
      and 'QStringLiteral("tgz")' in _ss858
      and 'QStringLiteral("m4b")' in _ss858
      and 'QStringLiteral("heif")' in _ss858
      and 'QStringLiteral("tsx")' in _ss858
      and 'QStringLiteral("Makefile")' in _ss858
      and "batch858" in read(
          "apps/glass-files/tests/savedsearch-test.cpp"))

# batch861 guard
# --- (renumbered, batch861) Desktop text markup (security batch861):
# Desktop icon label is the on-disk file name verbatim
# (FolderListModel deskItem.fileName), shown by default at
# login, rendered by AutoText Text sinks in Wallpaper.qml --
# a file named <img src="http://127.0.0.1/x"> on the Desktop
# was parsed as rich text and fetched with no click. Every
# Text sink PlainText. Renumber by landing order vs READY
# pile, never force.
_wall861 = read("shell/qml/Wallpaper.qml")
check("D660 Desktop text PlainText (batch861)",
      _wall861.count("textFormat: Text.PlainText") == 25
      and "batch861" in _wall861
      and "text: deskItem.fileName" in _wall861
      and "batch861" in read("shell/tests/desktop-markup-test.py"))

# batch862 guard
# --- (renumbered, batch862) AccessibilityPanel scan/recording/click-away
# (frontend batch862, Testing batch859 F1-F10): switch scan
# tracks target identity + pauses on manual focus + resets
# on open; Voice-off stops an in-flight recording and the
# Stop row stays while recording; empty-glass tap closes.
# Renumber by landing order vs READY pile, never force.
_a11y862 = read("shell/qml/AccessibilityPanel.qml")
check("D661 AccessibilityPanel scan identity/stop-recording",
      "targets.indexOf(win.scanTarget)" in _a11y862
      and "stopRecordingIfNeeded" in _a11y862
      and "TapHandler" in _a11y862
      and "batch862" in read(
          "shell/tests/accessibility-panel-test.py"))

# batch863 guard
# --- (renumbered, batch863) Contacts search diacritic folding (backend863):
# search compared contains(CaseInsensitive) only, so "zoe"
# never found Zoë and a composed query missed a decomposed
# stored name. Both sides fold (case-fold + NFD + Latin-only
# mark drop + æ/œ/ß/ø/đ/ł/þ/ð/ı expansion); a marks-only
# query matches nothing. Renumber by landing order vs READY
# pile (D482 claimed by backend858), never force.
_contacts863 = read("apps/glass-contacts/src/backend.cpp")
check("D662 contacts search folds diacritics",
      "QString contactSearchKey(const QString& in)" in _contacts863
      and "NormalizationForm_D" in _contacts863
      and "contactSearchKey(m.value(k).toString()).contains(q)"
          in _contacts863
      and "batch863" in _contacts863
      and "batch863" in read(
          "apps/glass-contacts/tests/diacriticsearch-test.cpp"))

# batch866 guard
# --- (renumbered, batch866) Menu-bar text markup (security batch866):
# menu titles / dropdown+submenu labels / shortcut+detail are
# the focused app's dbusmenu text verbatim (cleanLabel strips
# only "_"), tray tooltip carries the item's self-claimed
# Title -- AutoText Text sinks in MenuBar.qml/GlassTooltip.qml
# parsed a label like <img src="http://127.0.0.1/x"> as rich
# text and fetched it with no click. Every sink PlainText.
# Renumber by landing order vs READY pile, never force.
_menubar866 = read("shell/qml/MenuBar.qml")
check("D663 Menu-bar text PlainText (batch866)",
      _menubar866.count("textFormat: Text.PlainText") == 15
      and "batch866" in _menubar866
      and "text: title.modelData.label" in _menubar866
      and "text: menuItem.modelData.label" in _menubar866
      and read("apps/glass-ui/qml/GlassTooltip.qml").count(
          "textFormat: Text.PlainText") >= 1  # merged duplicates, see report
      and "batch866" in read(
          "shell/tests/menubar-markup-test.py"))

# batch867 guard
# --- (renumbered, batch867) NcWidgetCard batch867 (Testing batch864 F1-F10):
# interactive cards keyboard/AT-focusable, all buttons+wheel
# consumed, single-fire, RT+IC solid gate, one veil, dead
# shadow/prop removed. Renumber by landing order, never force.
_nc867 = read("shell/qml/NotificationCentre.qml")
check("D664 NcWidgetCard focus/consume/single-fire batch867",
      "activeFocusOnTab: card.interactive" in _nc867
      and "Accessible.focusable: card.interactive" in _nc867
      and "acceptedButtons: Qt.AllButtons" in _nc867
      and "function fire()" in _nc867
      and "batch867" in read("shell/tests/nc-widget-card-test.py"))

# batch868 guard
# --- (renumbered, batch868) Podcasts content-notes summary fallback
# (backend868): notes only in <content:encoded>, Atom
# <content>, or <itunes:subtitle> never reached the summary
# row, and an empty <description> blocked every fallback.
# Non-empty description/summary wins in any order; content,
# then subtitle, fill in; all-empty carries no summary key.
# Renumber by landing order vs READY pile, never force.
_feed868 = read("apps/glass-podcasts/src/feedparse.h")
check("D665 Podcasts content/subtitle summary fallback",
      "contentSummary" in _feed868
      and "subtitleSummary" in _feed868
      and "modules/content/" in _feed868
      and "batch868" in _feed868
      and "batch868" in read(
          "apps/glass-podcasts/tests/feedparse-test.cpp"))

# batch871 guard
# --- (renumbered, batch871) Launcher text markup (security batch871):
# app name/category are .desktop Name=/Categories= verbatim
# (appsmodel.cpp scan); grid label, chips/token, empty-state
# and status ("Couldn't open " + name) are AutoText Text
# sinks in Launcher.qml -- a planted Name like
# <img src="http://127.0.0.1/x"> was parsed as rich text and
# fetched on merely opening the Launcher. Every sink
# PlainText. Renumber by landing order vs READY pile.
_launcher871 = read("shell/qml/Launcher.qml")
check("D666 Launcher text PlainText (batch871)",
      _launcher871.count("textFormat: Text.PlainText") == 9
      and "batch871" in _launcher871
      and "text: cell.modelData.name" in _launcher871
      and "batch871" in read(
          "shell/tests/launcher-markup-test.py"))

# batch872 guard
# --- (renumbered, batch872) Launcher whole-surface (frontend batch872):
# Testing batch869 F1,F2,F4-F10 (F3 AutoText is Security
# batch871 READY -- no new Text sink, its checked sink
# strings verbatim, hand-merge Launcher.qml either order).
# Tab reaches chips/token/sort, sort menu Esc/arrows grammar,
# AT focusable/live/checked, hover-motion selection, single-
# fire launch, clip/screen cap, token-AND folded search,
# encoded icon URLs, qsTr/RTL, RM gates, dead shadow gone.
# Renumber by landing order vs READY pile, never force.
_launcher872 = read("shell/qml/Launcher.qml")
check("D667 Launcher batch869 fixes (batch872)",
      "batch872" in _launcher872
      and "tabToControls: true" in _launcher872
      and "function openSortMenu()" in _launcher872
      and "Accessible.AlertMessage" in _launcher872
      and "property bool launchFired" in _launcher872
      and "function foldText(s)" in _launcher872
      and "pieceShadow" not in _launcher872
      and _launcher872.count("Text {") == 9
      and "batch872" in read(
          "shell/tests/launcher-batch872-test.py"))

# batch873 guard
# --- (renumbered, batch873) Messages search diacritic folding (backend873):
# search compared contains(CaseInsensitive) only, so "zoe"
# missed Zoë, "cafe" missed café in a message body, and a
# composed query missed decomposed stored text. Both sides
# now fold Latin diacritics (NFD, Latin-base marks dropped,
# æ/œ/ß expanded); non-Latin marks are kept. Renumber by
# landing order vs READY pile, never force.
_msg873 = read("apps/glass-messages/src/backend.cpp")
check("D668 Messages search folds Latin diacritics",
      "messageSearchKey" in _msg873
      and "NormalizationForm_D" in _msg873
      and "batch873" in _msg873
      and "batch873" in read(
          "apps/glass-messages/tests/diacriticsearch-test.cpp"))

# batch876 guard
# --- (renumbered, batch876) Photos text markup (security batch876):
# photo name is the on-disk file name verbatim (backend.cpp
# info.fileName()), album names are Pictures folder names,
# status/duplicates embed file names/paths, info rows carry
# EXIF values; all 68 Text sinks in glass-photos Main.qml
# were AutoText -- a downloaded photo named
# <img src="http://127.0.0.1/x">.png was parsed as rich text
# and fetched on merely opening Photos. Every sink
# PlainText. Renumber by landing order vs READY pile.
_photos876 = read("apps/glass-photos/qml/Main.qml")
check("D669 Photos text PlainText (batch876)",
      _photos876.count("textFormat: Text.PlainText") == 68
      and "batch876" in _photos876
      and "text: tile.modelData.item.name" in _photos876
      and "batch876" in read(
          "apps/glass-photos/tests/photos-markup-test.py"))

# batch877 guard
# --- (renumbered, batch877) glass-tile-manager batch874 findings (frontend877):
# Hold Option gates drag tiling via script config, Esc-cancel
# never commits, fullscreen/modal never tiled, Restore/Pair
# clamped + same Space/output, preview expiry. Renumber by
# landing order vs READY pile (D486 claimed), never force.
_tile877 = read("shell/data/kwin/glass-tile-manager/contents/code/main.js")
check("D670 tile manager hold-option/esc/fullscreen/clamp gates",
      "batch877" in _tile877
      and "dragTileAllowed" in _tile877
      and "cancelled" in _tile877
      and "!w.fullScreen" in _tile877
      and "clampRect" in _tile877
      and "pairPartner" in _tile877
      and "Ctrl+Alt+Down" in _tile877
      and "w.fullScreen = false" not in _tile877
      and "batch877" in read("shell/src/focusedapp.cpp")
      and "Script-glass-tile-manager" in read(
          "shell/src/systemcontroller.cpp")
      and "batch877" in read(
          "shell/tests/tile-manager-batch877-test.js"))

# batch878 guard
# --- (renumbered, batch878) bare loopback address opens over http (backend878):
# localhost:5173 / 127.0.0.1:8000 were normalised to https://
# (plain-http dev server cannot answer) and [::1]:8080 fell
# through to web search; only a real loopback host (localhost,
# *.localhost, ::1, IPv4 literal in 127.0.0.0/8) downgrades --
# 127.evil.example / localhost.evil.example stay https.
# Renumber by landing order vs READY pile, never force.
_browser878 = read("apps/glass-browser/src/backend.cpp")
check("D671 bare loopback host opens http, lookalikes stay https",
      "bool isLoopbackHost(const QString& hostIn)" in _browser878
      and "QString bareHostUrl(const QString& text)" in _browser878
      and "batch878" in _browser878
      and "127.evil.example" in _browser878
      and "batch878" in read(
          "apps/glass-browser/tests/loopback-test.cpp"))

# batch881 guard
# --- (renumbered, batch881) Store catalog text PlainText (security batch881):
# AppStream name/description/developer/longDescription/caption are
# third-party catalog strings; AutoText would fetch <img src> URLs
# on merely opening Discover. Every Text sink PlainText
# (87 at batch881; Dec 26 store rework shrank the surface,
# so pin equality with the live Text count, as D675 does --
# a fixed count would pass with an AutoText sink added).
# Renumber by landing order vs READY pile, never force.
_store881 = read("apps/glass-store/qml/Main.qml")
check("D672 store catalog text PlainText no AutoText fetch",
      _store881.count("textFormat: Text.PlainText")
      == len(__import__("re").findall(r"(?<![\w.])Text\s*\{", _store881))
      and _store881.count("textFormat: Text.PlainText") > 0
      and "batch881" in _store881
      and "RichText" not in _store881
      and "batch881" in read(
          "apps/glass-store/tests/store-markup-test.py"))

# batch882 guard
# --- (renumbered, batch882) MenuBar whole surface (frontend batch882, Testing
# batch879 F1-F10): press-drag-release, scroll-into-view,
# capped/index-keyed submenu, narrow caps, disabled inert,
# Space/Tab/Page/digit type-ahead, locked/hidden AT gate,
# RTL mirroring, RT/IC solid bar. Markup stays batch866.
# Renumber by landing order vs READY pile, never force.
_mb882 = read("shell/qml/MenuBar.qml")
check("D673 MenuBar batch879 surface fixed",
      "batch882" in _mb882
      and "function pressTitle" in _mb882
      and "function ensureHighlightVisible" in _mb882
      and "submenuForIndex" in _mb882
      and "maxTrayItems" in _mb882
      and "LayoutMirroring.enabled: win.rtl" in _mb882
      and "enabled: win.barShown && !ShellState.locked" in _mb882
      and "batch882" in read(
          "shell/tests/menubar-batch882-test.py"))

# batch883 guard
# --- (renumbered, batch883) Calendar search folds diacritics (backend883):
# search() compared contains(CaseInsensitive) only, so
# "cafe" never found "Café with Zoë" and "sao paulo" missed
# the São Paulo location. eventSearchKey folds both sides
# (case-fold + NFD + Latin combining-mark drop + æ/œ/ß/ø
# expansions); substring fields unchanged. Renumber by
# landing order vs READY pile, never force.
_cal883 = read("apps/glass-calendar/src/backend.cpp")
check("D674 Calendar search folds diacritics",
      "eventSearchKey" in _cal883
      and "batch883" in _cal883
      and "NormalizationForm_D" in _cal883
      and "batch883" in read(
          "apps/glass-calendar/tests/searchfold-test.cpp"))

# batch886 guard
# --- (renumbered, batch886) LockScreen text PlainText (security batch886):
# notification app/summary render pre-auth on the lock screen;
# stripMarkup un-escapes &lt;img&gt; into a literal tag (batch771
# fixed Card/Centre/PillButton, missed LockScreen) and appName
# is verbatim, so AutoText fetched attacker URLs while locked.
# Every Text in LockScreen.qml is PlainText. Renumber by landing
# order vs READY pile, never force.
_lock886 = read("shell/qml/LockScreen.qml")
check("D675 lockscreen text PlainText no AutoText fetch",
      _lock886.count("textFormat: Text.PlainText")
      == len(__import__("re").findall(r"\bText\s*\{", _lock886))
      and "batch886" in _lock886
      and "text: notifItem.modelData.summary" in _lock886
      and "RichText" not in _lock886)

# batch887 guard
# --- (renumbered, batch887) LockScreen whole surface (frontend887): shared
# multi-output login state, Light clock ink, power blocked
# mid-auth, attempts reset+throttle, layered Esc, notif
# dedupe/AT privacy, fade-ghost gated. Renumber by landing
# order vs READY pile (886 claims D488), never force.
_lock887 = read("shell/qml/LockScreen.qml")
check("D676 LockScreen batch887 whole-surface fixes",
      "batch887" in _lock887
      and "lockAttempts" in read("shell/qml/ShellState.qml")
      and "authBusy" in _lock887
      and "retryAt" in _lock887)

# batch889 guard
# --- (renumbered, batch889) Music search matches word by word across fields
# (backend batch889): search() compared the whole query as one
# substring of a single field, so "beatles abbey" (artist +
# album) found nothing. Each token must match some searchable
# field (AND across words); renumber by landing order vs READY
# pile, never force.
_music889 = read("apps/glass-music/src/backend.cpp")
check("D677 music search token AND across fields",
      "Batch889" in _music889
      and "query.simplified().split(" in _music889
      and "for (const QString& token : tokens)" in _music889
      and "Batch889" in read(
          "apps/glass-music/tests/searchtokens-test.cpp"))

# batch891 guard
# --- (renumbered, batch891) Notes text PlainText (security batch891):
# folder sync is untrusted input, yet synced title/folder and
# plainTextOf(body) preview (entity-un-escaped <img>) rendered
# AutoText/RichText in the card list, fetching attacker URLs on
# merely opening Notes. frontend797 covered only 3 menu sinks.
# Every Text in glass-notes Main.qml is PlainText (editor
# TextEdit.RichText stays). Renumber by landing order vs READY
# pile, never force.
_notes891 = read("apps/glass-notes/qml/Main.qml")
check("D678 notes text PlainText no AutoText fetch",
      _notes891.count("textFormat: Text.PlainText")
      >= len(__import__("re").findall(r"\bText\s*\{", _notes891))  # later Text added
      and "batch891" in _notes891
      and "card.modelData.title" in _notes891
      and "Text.RichText" not in _notes891
      and "textFormat: TextEdit.RichText" in _notes891)

# batch892 guard
# --- (renumbered, batch892) ControlCentre whole-surface batch892 (frontend, Testing
# batch888 F1-F10): focus lifecycle, spatial/type-ahead nav, header
# buttons, PlainText external names, picker/device/status/RTL fixes.
# Renumber by landing order vs READY pile (D492 claimed), never force.
_cc892 = read("shell/qml/ControlCentre.qml")
check("D679 ControlCentre batch892 F1-F10",
      "batch892" in _cc892 and "focusForView" in _cc892
      and "moveFocusSpatial" in _cc892 and "Display details" in _cc892
      and _cc892.count("textFormat: Text.PlainText") >= 28
      and "No controls match" in _cc892 and "duplicateSuffix" in _cc892
      and "onClicked: nowPlaying.activate()" in _cc892
      and "Accessible.AlertMessage" in _cc892 and "mainFlick" in _cc892
      and "LayoutMirroring.enabled: win.rtl" in _cc892)

# batch894 guard
# --- (renumbered, batch894) Books search folds diacritics (backend894):
# "cafe" never found "Café with Zoë", "sao paulo" missed
# "São Paulo Guide", composed query missed decomposed
# filename. Both sides case-fold + NFD, Latin combining
# marks dropped, non-decomposing Latin letters expanded;
# marks-only query returns nothing, empty still returns all.
# Renumber by landing order vs READY pile, never force.
_books894 = read("apps/glass-books/src/backend.cpp")
check("D680 Books search folds diacritics",
      "bookSearchKey" in _books894
      and "NormalizationForm_D" in _books894
      and "batch894" in _books894
      and "batch894" in read(
          "apps/glass-books/tests/searchfold-test.cpp"))

# batch895 guard
# --- (renumbered, batch895) WidgetsPanel markup (security batch895): weather
# place name/condition are remote geocoding/feed strings persisted
# in places.json, returned verbatim by System.weatherWidget();
# all 16 WidgetsPanel Text sinks must stay PlainText so AutoText
# never fetches an <img> URL on panel open. Renumber by landing
# order vs READY pile, never force.
_wp895 = read("shell/qml/WidgetsPanel.qml")
check("D681 WidgetsPanel text PlainText no AutoText fetch",
      _wp895.count("textFormat: Text.PlainText") == 16
      and "batch895" in _wp895
      and "Text.RichText" not in _wp895
      and "batch895" in read("shell/tests/widgets-markup-test.py"))

# batch897 guard
# --- (renumbered, batch897) SearchOverlay batch897 (Testing893 F2-F10; F1 PlainText
# is Security851 READY, not duplicated): RT keeps solid veil,
# geometry clamped/status budgeted, category row scrolls, grid
# Page/Tab/Home/End, selection preserved, degree trig, word-prefix
# keys, history success-only/string-filtered, RTL + left-button.
_so897 = read("shell/qml/SearchOverlay.qml")
check("D682 SearchOverlay batch897 whole-surface fixes",
      "batch897" in _so897
      and _so897.count("visible: !Theme.reduceTransparency") <= 2
      and "Math.min(512, Screen.width" in _so897
      and "catFlick" in _so897 and "prevKey" in _so897
      and "function keyMatch" in _so897
      and "function recordOnSuccess" in _so897
      and "LayoutMirroring.enabled" in _so897
      and _so897.count("acceptedButtons: Qt.LeftButton") >= 7
      and "batch897" in read("shell/tests/searchoverlay-batch897-test.py"))

# batch899 guard
# --- (renumbered, batch899) spreadsheet mixed range/scalar aggregate arguments
# (backend899): SUM/AVERAGE/MIN/MAX/COUNT accepted either one
# range or a comma list of expressions, never a mix, so
# SUM(A1:B2,C1) / SUM(A1:A2,B1:B2) showed #ERR. Each argument
# may now be a range or an expression. Renumber by landing
# order vs READY pile, never force.
_sheet899 = read("apps/glass-spreadsheet/src/backend.cpp")
check("D683 spreadsheet mixed range arguments",
      "batch899" in _sheet899
      and "bool moreArgs = true;" in _sheet899
      and "mixed freely" in _sheet899
      and "batch899" in read(
          "apps/glass-spreadsheet/tests/mixedrange-test.cpp"))

# batch900 guard
# --- (renumbered, batch900) StageStrip markup (security batch900): recent-app
# name is the .desktop Name= verbatim via Apps.dock/stageRecents;
# all 8 StageStrip Text sinks must stay PlainText so AutoText
# never fetches an <img> URL when the strip shows. Renumber by
# landing order vs READY pile, never force.
_ss900 = read("shell/qml/StageStrip.qml")
check("D684 StageStrip text PlainText no AutoText fetch",
      _ss900.count("textFormat: Text.PlainText") >= 8  # merged duplicates, see report
      and "batch900" in _ss900
      and "Text.RichText" not in _ss900
      and "batch900" in read("shell/tests/stage-markup-test.py"))

# batch902 guard
# --- (renumbered, batch902) Wallpaper whole desktop surface (frontend902,
# Testing898 F1/F3-F10): keyboard/AT icons + item menu,
# View Options Esc/lock/clamp/real popups, cell budget/
# overflow, suffix icons, gesture decay, art-error status,
# stack piles, human units, Get Info/status, RTL mirror.
# F2 PlainText stays security861 READY, DeskSlider
# frontend687, tile RM frontend877 -- not duplicated.
# Renumber by landing order vs READY pile, never force.
_wp902 = read("shell/qml/Wallpaper.qml")
check("D685 wallpaper desktop keyboard/stacks/RTL batch902",
      "batch902" in _wp902
      and "deskMoveSelection" in _wp902
      and "deskPopupOptions" in _wp902
      and "deskOverflowCount" in _wp902
      and "deskHumanSize" in _wp902
      and "LayoutMirroring.enabled: win.deskRtl" in _wp902
      and "batch902" in read(
          "shell/tests/wallpaper-batch902-test.py"))

# batch904 guard
# --- (renumbered, batch904) calculator memory never becomes inf/NaN (backend904):
# MS/M+/M- accepted any double, so an RPN Infinity stored
# verbatim, or 1e308 added to a stored 1e308, persisted inf/NaN
# memory and MR inserted "(Infinity)". Non-finite next values
# are refused, previous memory kept. Renumber by landing order
# vs READY pile, never force.
_calc904 = read("apps/glass-calculator/src/backend.cpp")
check("D686 calculator memory finite guard",
      "batch904" in _calc904
      and "bool CalcBackend::applyMemory(double next)" in _calc904
      and "memory result is out of range" in _calc904
      and "batch904" in read(
          "apps/glass-calculator/tests/memory-test.cpp"))

# batch905 guard
# --- (renumbered, batch905) GlassContextMenu markup (security batch905): row
# label is caller data -- Files Open With submenu label is the
# .desktop Name= verbatim via openwith.cpp/openWithApps; all 6
# GlassContextMenu Text sinks must stay PlainText so AutoText
# never fetches an <img> URL when a menu opens. Renumber by
# landing order vs READY pile, never force.
_gcm905 = read("apps/glass-ui/qml/GlassContextMenu.qml")
check("D687 GlassContextMenu text PlainText no AutoText fetch",
      _gcm905.count("textFormat: Text.PlainText") == 6
      and "batch905" in _gcm905
      and "Text.RichText" not in _gcm905
      and "batch905" in read(
          "apps/glass-ui/tests/contextmenu-markup-test.py"))

# batch907 guard
# --- (renumbered, batch907) Activity Monitor whole surface (frontend batch907,
# Testing batch903 F1-F10): group selection is its own identity
# (actions never target the main helper), selection validates
# against filter/exit/pid-reuse, sheets bind snapshots, row menu
# + type-ahead + disclosure keys, modal-gated shortcuts, honest
# export scope. Renumber by landing order vs READY pile.
_mon907 = read("apps/glass-monitor/qml/Main.qml")
_mon907cpp = read("apps/glass-monitor/src/backend.cpp")
check("D688 monitor group/selection identity",
      "selectedIsGroup" in _mon907 and "canAct" in _mon907
      and "function validateSelection()" in _mon907
      and "inspectorPid" in _mon907 and "rowMenu" in _mon907
      and "Export All Processes" in _mon907
      and "identityMismatch" in _mon907cpp
      and "batch907" in read(
          "apps/glass-monitor/tests/monitor-batch907-test.py"))

# batch909 guard
# --- (renumbered, batch909) spreadsheet absolute/mixed cell references
# (backend batch909): $A$1/$A1/A$1 -- the standard spelling
# other spreadsheets write -- were all #ERR because cellRef
# accepted only bare letters+digits. Anchors are accepted and
# ignored (no fill/copy to anchor against); malformed anchors
# still fail. Renumber by landing order vs READY pile,
# never force.
_sheet909 = read("apps/glass-spreadsheet/src/backend.cpp")
check("D689 spreadsheet absolute cell references",
      "batch909" in _sheet909
      and _sheet909.count("QLatin1Char('$')") >= 2
      and "batch909" in read(
          "apps/glass-spreadsheet/tests/absref-test.cpp"))

# batch910 guard
# --- (renumbered, batch910) Weather Location Services master OFF (security
# batch910): Settings enforces the Privacy > Location Services
# master switch only against the flatpak permission ledger;
# native Weather never read it, so a Current Location tap still
# took a GeoClue2 fix and disclosed the connection to the
# ipwho.is/ipapi.co approximate lookup while the switch was off.
# useCurrentLocation now gates on the exact shared-store key
# before any D-Bus/network work. Renumber by landing order vs
# READY pile, never force.
_weather910 = read("apps/glass-weather/src/backend.cpp")
check("D690 Weather honours Location Services master OFF",
      "customize/privacy-cap-allow-apps-to-request-app-location-services"
      in _weather910
      and "locationServicesMasterOn" in _weather910
      and "locationMasterOffNote" in _weather910
      and "batch910" in _weather910
      and "batch910" in read(
          "apps/glass-weather/tests/location-master-test.py"))

# batch912 guard
# --- (renumbered, batch912) Camera whole surface (frontend batch912, Testing
# batch908 F2-F10; F1 PlainText is Security776 READY, not
# duplicated): focus restore, guarded bare shortcuts, no
# click-to-close + recent context menu, AlertMessage AT,
# wrapping viewer rows, GlassCapsule material, clamped
# prev/next, labels/tooltips, RTL mirroring. Renumber by
# landing order vs READY pile, never force.
_cam912 = read("apps/glass-camera/qml/Main.qml")
check("D691 camera batch912 whole surface",
      "function closePanel()" in _cam912
      and "function closeViewer()" in _cam912
      and "recentMenu" in _cam912
      and "Accessible.role: Accessible.Alert\n" not in _cam912
      and _cam912.count("GlassCapsule {") >= 2
      and "LayoutMirroring.enabled" in _cam912
      and "batch912" in read(
          "apps/glass-camera/tests/camera-batch912-test.py"))

# batch914 guard
# --- (renumbered, batch914) reminders every-other-weekday quick add
# (backend batch914): "every other Friday" is a fortnightly
# repeat that cannot be represented, so it must stay in the
# title verbatim like "every other week" -- the bare-weekday
# peel ate the weekday, mangling the title and inventing a
# one-off due date. Renumber by landing order vs READY pile,
# never force.
_rem914 = read("apps/glass-reminders/src/backend.cpp")
check("D692 reminders every-other-weekday not peeled",
      "batch914" in _rem914
      and "every\\\\s+other\\\\s+(?:" in _rem914
      and "batch914" in read(
          "apps/glass-reminders/tests/everyother-test.cpp"))

# batch915 guard
# --- (renumbered, batch915) Voice Memos Microphone master OFF (security
# batch915): Settings enforces the Privacy > Microphone master
# switch only against the flatpak permission ledger; native
# Voice Memos never read it, so a Record tap still spawned
# pw-record/arecord and captured the microphone directly,
# bypassing the portal. startRecording now gates on the exact
# shared-store key before tool lookup/folder/spawn. Renumber by
# landing order vs READY pile, never force.
_rec915 = read("apps/glass-recorder/src/backend.cpp")
check("D693 Voice Memos honours Microphone master OFF",
      "customize/privacy-cap-allow-apps-to-request-app-microphone"
      in _rec915
      and "microphoneMasterOn" in _rec915
      and "Microphone is off in Settings" in _rec915
      and "batch915" in _rec915
      and "batch915" in read(
          "apps/glass-recorder/tests/microphone-master-test.py"))

# batch917 guard
# --- (renumbered, batch917) NotificationCard batch917 (Testing913 remainder):
# reserved action row, banner keyboard, no dead Button,
# entered gate, single veil, icon fileUrl. Renumber by
# landing order vs READY pile (652/672/747/771 hand-merge).
_nc917 = read("shell/qml/NotificationCard.qml")
check("D694 NotificationCard input/veil/icon",
      "root.entered > 0.9" in _nc917
      and "Accessible.StaticText" in _nc917
      and "Theme.fileUrl(root.iconPath)" in _nc917
      and "batch917" in read(
          "shell/tests/notificationcard-batch917-test.py"))

# batch919 guard
# --- (renumbered, batch919) Font Book search is tokenised (backend batch919):
# whole-query substring made multi-word families unfindable
# unless typed verbatim in order ("display playfair" missed
# Playfair Display, double space missed everything). Every
# whitespace token must match, order-free. Renumber by landing
# order vs READY pile (claims through D497), never force.
_fonts919 = read("apps/glass-fonts/src/backend.cpp")
check("D695 font search matches every token order-free",
      "batch919" in _fonts919
      and "SkipEmptyParts" in _fonts919
      and "fontSearchKey" in _fonts919
      and "batch919" in read(
          "apps/glass-fonts/tests/fontsearch-test.cpp"))

# batch920 guard
# --- (renumbered, batch920) Camera honours Camera master OFF (security
# batch920): Settings enforces OFF only against the flatpak
# ledger; native glass-camera never read the switch, so live
# preview/capture/record bypassed the portal. Renumber by
# landing order vs READY pile (max claimed D497), never force.
_cam920 = read("apps/glass-camera/src/backend.cpp")
check("D696 Camera honours Camera master OFF",
      "customize/privacy-cap-allow-apps-to-request-app-camera"
      in _cam920
      and "cameraMasterOn" in _cam920
      and "Camera is off in Settings" in _cam920
      and "batch920" in _cam920
      and "batch920" in read(
          "apps/glass-camera/tests/camera-master-test.py"))

# batch922 guard
# --- (renumbered, batch922) Clock batch918 findings (frontend922 Dec 26):
# alarm rows keyboard/AT/right-click editable, editor modal
# scrim + Tab trap + focus restore, timer zero/overflow/
# replace-confirm, banner alert/Esc/own-sound, PlainText on
# every Text, Add-City hint/arrows/local-dup, RTL/first-day/
# locale time, menuGlass popovers, map label clamp, AT
# elapsed/remaining + Resume name + 2px rings. Renumber by
# landing order vs READY pile, never force.
_clock922 = read("apps/glass-clock/qml/Main.qml")
check("D697 Clock batch918 F1-F10 frontend fixes",
      "id: editorScrim" in _clock922
      and "function trapTab" in _clock922
      and "confirmNewTimer" in _clock922
      and "timerZeroHint" in _clock922
      and _clock922.count("textFormat: Text.PlainText") >= 46
      and "Theme.panelColor" not in _clock922
      and "batch922" in read(
          "apps/glass-clock/tests/clock-batch922-test.py"))

# batch924 guard
# --- (renumbered, batch924) Podcasts summary block tags are word boundaries
# (backend batch924): stripHtml removed every tag with no
# separator, so "<p>First para.</p><p>Second</p>" read
# "First para.Second" and "line<br>next" read "linenext".
# Block-level tags become a space; inline tags stay glued.
# Renumber by landing order vs READY pile (claims through
# D498), never force.
_feed924 = read("apps/glass-podcasts/src/feedparse.h")
check("D698 podcasts summary block tags separate words",
      "batch924" in _feed924
      and "blockquote" in _feed924
      and "batch924" in read(
          "apps/glass-podcasts/tests/summaryblock-test.cpp"))

# batch925 guard
# --- (renumbered, batch925) Screenshot honours Screen & System Audio Recording
# master OFF (security batch925): Settings enforces OFF only
# against the flatpak ledger (screencast table); native
# glass-screenshot never read the switch, so Capture spawned
# spectacle and read screen pixels bypassing the portal.
# Renumber by landing order vs READY pile (max claimed D498),
# never force.
_shot925 = read("apps/glass-screenshot/src/backend.cpp")
check("D699 Screenshot honours screen-recording master OFF",
      "customize/privacy-cap-allow-apps-to-request-app-"
      "screen-system-audio-recording" in _shot925
      and "screenMasterOn" in _shot925
      and "Screen recording is off in Settings" in _shot925
      and "batch925" in _shot925
      and "batch925" in read(
          "apps/glass-screenshot/tests/screen-master-test.py"))

# batch927 guard
# --- (renumbered, batch927) Calculator batch923 whole-surface (frontend927):
# typing forwarding, notes caret, per-mode minimums, display AT,
# PlainText, mode gate, programmer errors, strict convert, RTL/IC,
# tape roving. Renumber by landing order vs READY pile, never force.
_calc927 = read("apps/glass-calculator/qml/Main.qml")
check("D700 Calculator batch923 F1-F10",
      "function calcKey(event, fromCatcher)" in _calc927
      and "onCursorRectangleChanged" in _calc927
      and "minimumWidth: win.baseSize().w + win.tapeW" in _calc927
      and _calc927.count("textFormat: Text.PlainText") >= 29
      and "function parseStrictNumber" in _calc927
      and "shift count out of range" in _calc927
      and "Batch927" in read(
          "apps/glass-calculator/tests/calculator-batch927-test.py"))

# batch929 guard
# --- (renumbered, batch929) Notes search folds + tokenises (backend batch929):
# matchesQuery matched the whole query as one substring of one
# field, so "cafe" missed "Café" and title+body words found
# nothing. noteSearchKey fold + every-token match now; smart
# folders share matchesQuery. Renumber by landing order vs
# READY pile (D499 claimed), never force.
_notes929 = read("apps/glass-notes/src/backend.cpp")
check("D701 Notes search folds diacritics and tokenises",
      "noteSearchKey" in _notes929
      and "batch929" in _notes929
      and "for (const QString& token : tokens)" in _notes929
      and "batch929" in read(
          "apps/glass-notes/tests/searchtokens-test.cpp"))

# batch930 guard
# --- (renumbered, batch930) Photos honours Photos master OFF (security
# batch930): Photos has no portal table, so Settings enforces
# OFF against nothing; native glass-photos never read the
# switch, so opening it recursively scanned Pictures/Desktop/
# Downloads and import copied into ~/Pictures. Renumber by
# landing order vs READY pile (max claimed D499), never force.
_photos930 = read("apps/glass-photos/src/backend.cpp")
check("D702 Photos honours Photos master OFF",
      "customize/privacy-cap-allow-apps-to-request-app-photos"
      in _photos930
      and "photosMasterOn" in _photos930
      and "Photos is off in Settings" in _photos930
      and "batch930" in _photos930
      and "batch930" in read(
          "apps/glass-photos/tests/photos-master-test.py"))

# batch932 guard
# --- (renumbered, batch932) Weather batch928 whole-surface fixes (frontend932):
# roving detail grid + ensure-visible, card-chrome focus,
# modal tile popover, search highlight/gated raw-add, AT
# hero/error/alert/copy, context menus + drag reorder + map
# wheel/pan, menu checked/enabled + Edit Note shown, RTL +
# locale time, glass-token panels, conditional copy pill.
# Renumber by landing order vs READY pile (D500 claimed),
# never force.
_w932 = read("apps/glass-weather/qml/Main.qml")
check("D703 Weather batch928 F1-F10 fixes present",
      all(s in _w932 for s in [
          "detailFocusPos", "chromeFocus", "popInvoker",
          "searchHighlight", "heroSummary", "placeMenu",
          "checked: !Weather.fahrenheit", "LayoutMirroring.enabled",
          "Theme.sidebarGlass", "panelGlass"])
      and "Qt.rgba(0.04, 0.20, 0.30, 0.94)" not in _w932)

# batch934 guard
# --- (renumbered, batch934) Disks size rounding promotion (backend934):
# formatBytes chose the unit before rounding, so sizes just
# under a boundary printed "1000.0 KB/MB/GB" instead of
# promoting to "1.0 MB/GB/TB". Renumber by landing order vs
# READY pile, never force.
_disks934 = read("apps/glass-disks/src/backend.cpp")
check("D704 Disks size promotes at rounding boundary",
      "batch934" in _disks934
      and "std::round(v * 10.0) >= 10000.0" in _disks934
      and '"EB"' in _disks934
      and "batch934" in read(
          "apps/glass-disks/tests/sizeround-test.cpp"))

# batch935 guard
# --- (renumbered, batch935) Contacts honours Contacts master OFF (security
# batch935): Contacts has no portal table, so Settings enforces
# OFF against nothing; native glass-contacts never read the
# switch, so opening it loaded contacts.json and search/save/
# remove exposed and rewrote the address book. Renumber by
# landing order vs READY pile (max claimed D500), never force.
_contacts935 = read("apps/glass-contacts/src/backend.cpp")
check("D705 Contacts honours Contacts master OFF",
      "customize/privacy-cap-allow-apps-to-request-app-contacts"
      in _contacts935
      and "contactsMasterOn" in _contacts935
      and "Contacts is off in Settings" in _contacts935
      and "batch935" in _contacts935
      and "batch935" in read(
          "apps/glass-contacts/tests/contacts-master-test.py"))

# batch937 guard
# --- (renumbered, batch937) Reminders whole-surface fixes (frontend batch937,
# Testing batch933 F1-F10): smart-list header always shown,
# row keyboard/roving, due field stays, dirty discard,
# destructive confirms, Flagged card + sort, menu focus,
# AT summary, dark title lighten, RTL/search/notes.
# Renumber by landing order vs READY pile, never force.
_rem937 = read("apps/glass-reminders/qml/Main.qml")
check("D706 reminders batch933 surface fixes",
      "visible: Reminders.smartLists.length > 0" not in _rem937
      and "focusInSelectedRow" in _rem937
      and "inspectorDirty" in _rem937
      and "deleteListDialog" in _rem937
      and 'id: "flagged"' in _rem937
      and "sortSegmented" in _rem937
      and "Qt.lighter(c" in _rem937
      and "LayoutMirroring.enabled" in _rem937
      and "batch937" in read(
          "apps/glass-reminders/tests/run-reminders-batch937-test.sh"))

# batch939 guard
# --- (renumbered, batch939) Files name search folds diacritics/tokens
# (backend939): filter + saved search compared
# contains(CaseInsensitive) only -- "cafe" missed
# "Café budget.pdf", "2026 report" missed
# "Report 2026.pdf". One folded-token helper in
# savedsearch, used by matches() and every FilesModel
# filter site. Renumber by landing order vs READY pile
# (D501 max claimed), never force.
_ss939 = read("apps/glass-files/src/savedsearch.cpp")
_fm939 = read("apps/glass-files/src/filesmodel.cpp")
check("D707 Files search folds diacritics and tokens",
      "fileSearchKey" in _ss939
      and "bool nameMatchesQuery" in _ss939
      and "nameMatchesQuery(fi.fileName(), c.query)" in _ss939
      and _fm939.count("SavedSearch::nameMatchesQuery") == 8
      and "contains(m_filter" not in _fm939
      and "batch939" in read(
          "apps/glass-files/tests/searchfold939-test.cpp"))

# batch940 guard
# --- (renumbered, batch940) Calendar honours Calendars master OFF (security
# batch940): Calendars has no portal table, so Settings enforces
# OFF against nothing; native glass-calendar never read the
# switch, so opening it loaded events.json/caldav.json and
# search/add/sync/export exposed and rewrote events, and
# glass-calendard still fired alert notifications. Renumber by
# landing order vs READY pile (max claimed D501), never force.
_cal940 = read("apps/glass-calendar/src/backend.cpp")
check("D708 Calendar honours Calendars master OFF",
      "customize/privacy-cap-allow-apps-to-request-app-calendars"
      in _cal940
      and "calendarsMasterOn" in _cal940
      and "Calendars is off in Settings" in _cal940
      and "batch940" in _cal940
      and "batch940" in read(
          "apps/glass-calendar/tests/calendars-master-test.py"))

# batch942 guard
# --- (renumbered, batch942) Notes batch938 F1-F10 (frontend942): flush-before-switch,
# editor TagChips, card context/drag/arrows, menu focus/Esc peel,
# shut guards, cached list, AT, RTL/locale, derived colours.
# Renumber by landing order vs READY pile, never force.
_notes942 = read("apps/glass-notes/qml/Main.qml")
check("D709 Notes batch938 F1-F10",
      "win.flushSave() // batch942 F1" in _notes942
      and "TagChips { visible: false" not in _notes942
      and "function escapeLayer()" in _notes942
      and "batch942" in read(
          "apps/glass-notes/tests/notes-batch942-test.py"))

# batch944 guard
# --- (renumbered, batch944) Monitor size text promotes at rounding boundary
# (backend batch944): human()/humanBytes() chose the unit
# before rounding, so just under 1 GiB printed "1024 MB" /
# "1024.0 MB" and just under 1 MiB "1024 KB" instead of
# 1.00 GB / 1.0 MB. Renumber by landing order vs READY pile
# (max claimed D502), never force.
_size944 = read("apps/glass-monitor/src/sizefmt.h")
check("D710 Monitor size rounding promotes unit",
      "monitorSize944" in _size944
      # batch1178 generalised the per-unit round checks into
      # one loop rule; same promotion contract, TB/PB included.
      and "std::round(v * scale) >= 1024.0 * scale" in _size944
      and "batch944" in read(
          "apps/glass-monitor/tests/sizeround-test.cpp"))

# batch945 guard
# --- (renumbered, batch945) Reminders privacy master (security batch945): no
# portal table enforces Settings > Privacy > Reminders, so the
# native app + glass-remindd read the shared-store master key
# themselves; gated lazy load, daemon alerts cleared while off.
# Renumber by landing order vs READY pile, never force.
_rem945 = read("apps/glass-reminders/src/backend.cpp")
_remd945 = read("apps/glass-reminders/daemon/main.cpp")
check("D711 Reminders privacy master honoured",
      "privacy-cap-allow-apps-to-request-app-reminders" in _rem945
      and "privacy-cap-allow-apps-to-request-app-reminders" in _remd945
      and "remindersMasterOn" in _rem945
      and "ensureLoaded" in _rem945
      and "Reminders is off in Settings" in _rem945
      and "batch945" in read(
          "apps/glass-reminders/tests/reminders-master-test.py"))

# batch947 guard
# D503 Calendar batch947: dirty guard, clamped month, exact
# duplicate, uncapped lanes, select/right/Delete, search cache,
# picker focus, contrast, AT, RTL/locale. Renumber by landing.
_cal947 = read("apps/glass-calendar/qml/Main.qml")
check("D712 calendar batch947 whole-surface fixes",
      "editorDirty" in _cal947 and "moveSelectedToMonth" in _cal947
      and "duplicateInspector" in _cal947 and "maxConcurrent" in _cal947
      and "openEventMenu" in _cal947 and "searchResults" in _cal947
      and "pickerAnchor" in _cal947 and "pillTextColor" in _cal947
      and "Accessible.selected" in _cal947
      and "LayoutMirroring.enabled" in _cal947
      and "batch947" in read(
          "apps/glass-calendar/tests/calendar-batch947-test.py"))

# batch949 guard
# --- (renumbered, batch949) menu-bar snapshot re-anchors after clock moves back
# (backend batch949): glass-alarmd feeds MenuBarState::snapshot
# the raw stored stopwatch/timer maps while Clock is closed. A
# future stopwatch anchor published as-is ticked from the stored
# elapsed then jumped back to 0:00 at the anchor; a timer end
# past its total stayed clamped and finished a shift late.
# Snapshot re-anchors both, as the app-side sanitizers do.
# Renumber by landing order vs READY pile, never force.
_mb949 = read("apps/glass-clock/src/menubarstate.cpp")
check("D713 menu-bar snapshot re-anchors future/missing anchors",
      "batch949" in _mb949
      and "anchor = nowMs - elapsed;" in _mb949
      and "endAt = nowMs + remaining;" in _mb949
      and "batch949" in read(
          "apps/glass-clock/tests/menubar-state-test.cpp"))

# batch950 guard
# --- (renumbered, batch950) Music honours Media & Music master OFF (security
# batch950): Media & Music has no portal table, so Settings
# enforces OFF against nothing; native glass-music never read
# the switch, so opening it scanned ~/Music, loaded
# favourites/playlists, and local playback/tag/playlist
# writes still ran. Renumber by landing order vs READY pile
# (max claimed D503), never force.
_music950 = read("apps/glass-music/src/backend.cpp")
check("D714 Music honours Media & Music master OFF",
      "customize/privacy-cap-allow-apps-to-request-app-media-music"
      in _music950
      and "mediaMusicMasterOn" in _music950
      and "Media & Music is off in Settings" in _music950
      and "batch950" in _music950
      and "batch950" in read(
          "apps/glass-music/tests/media-music-master-test.py"))

# batch952 guard
# --- (renumbered, batch952) Photos batch948 findings (frontend952 Dec 26):
# cancelled merge cannot hijack trash, Edit preview+dirty
# guard, slideshow modal pause/stop-at-end, row arrows +
# roving Tab, guarded shortcuts, widened search, viewer/
# filmstrip/album menus, album rename/delete backend, map
# focus/wheel, accentInk/theme chrome, RTL/locale. Renumber
# by landing order vs READY pile, never force.
_ph952 = read("apps/glass-photos/qml/Main.qml")
check("D715 Photos batch948 F1-F10",
      "onCancelled: win.clearMerge()" in _ph952
      and "discardAdjDialog" in _ph952
      and "win.slideshow && !win.modalOpen" in _ph952
      and "moveSelectionRow" in _ph952
      and '"Ctrl+F"' in _ph952
      and "albumMenu" in _ph952
      and "mapWheelAccum" in _ph952
      and "Theme.accentInk" in _ph952
      and "#17384a" not in _ph952
      and "LayoutMirroring.enabled" in _ph952
      and "renameAlbum" in read("apps/glass-photos/src/backend.cpp")
      and "batch952" in read(
          "apps/glass-photos/tests/photos-batch952-test.py"))

# batch954 guard
# --- (renumbered, batch954) Mail drafts newest-first (backend954): editing a
# draft updated its timestamp in place, leaving the
# just-edited draft under older ones, and a stored list in
# any other order loaded as-is. Load sorts by updated
# descending (undated last); saveDraft moves the edited
# draft to the top. Renumber by landing order vs READY
# pile, never force.
_mail954 = read("apps/glass-mail/src/backend.cpp")
check("D716 Mail drafts stay newest-first",
      "sortDraftsNewestFirst(m_drafts)" in _mail954
      and "batch954" in _mail954
      and "batch954" in read(
          "apps/glass-mail/tests/draftorder-test.cpp"))

# batch955 guard
# --- (renumbered, batch955) Store honours App Management master OFF (security
# batch955): App Management has no portal table, so Settings
# enforces OFF against nothing; native glass-store never read
# the switch, so install/remove/update, local-file routing,
# source add/remove, permission edits, queued retries and
# the weekly offload-unused timer all still ran. Browse/
# search/launch/check and System Update stay available.
# Renumber by landing order vs READY pile, never force.
_store955 = read("apps/glass-store/src/backend.cpp")
check("D717 Store honours App Management master OFF",
      "privacy-cap-allow-apps-to-request-app-app-management"
      in _store955
      and "refuseIfMasterOff()" in _store955
      and "batch955" in _store955
      and "batch955" in read(
          "apps/glass-store/tests/app-management-master-test.py"))

# batch957 guard
# --- (renumbered, batch957) Music whole surface (frontend batch957, Testing
# batch953 F1-F10): sidebar Genres/Composers/Favourites +
# New Playlist +, arrows bare-focus gated, Menu/Delete/drag/
# middle track actions, query cleared leaving Search, Now
# Playing seek/volume/focus, volume in now bar/mini, track+
# queue ListView roving, mini screen clamp, RTL mirroring,
# Theme glass (no #242424 slab / shadow / intrinsic dark).
# Renumber by landing order vs READY pile (D506 claimed),
# never force.
_mu957 = read("apps/glass-music/qml/Main.qml")
check("D718 Music batch953 surface fixes",
      'win.setView("genres")' in _mu957
      and "newPlaylistSheet.open()" in _mu957
      and "Qt.Key_Menu" in _mu957
      and "function pruneSelection()" in _mu957
      and "id: npSeek" in _mu957
      and "id: trackList" in _mu957
      and "LayoutMirroring.enabled" in _mu957
      and "#242424" not in _mu957
      and "Theme.shadowSoft" not in _mu957
      and "batch957" in read(
          "apps/glass-music/tests/music-batch957-test.py"))

# batch959 guard
# --- (renumbered, batch959) Translate language search folds diacritics/tokens
# (backend959, testing339 P2): picker search was toLower-only
# and whole-query-only, so "espanol"/"francais" found nothing
# and "simplified chinese"/"cn" missed their languages.
# Renumber by landing order vs READY pile, never force.
_lang959 = read("apps/glass-translate/src/languages.cpp")
check("D719 Translate language search folds diacritics and tokens",
      "languageSearchKey" in _lang959
      and "NormalizationForm_D" in _lang959
      and "allTokens" in _lang959
      and "batch959" in _lang959
      and "batch959" in read(
          "apps/glass-translate/tests/langsearch-test.cpp"))

# batch960 guard
# --- (renumbered, batch960) Mirroring honours Local Network master OFF
# (security batch960): Local Network has no portal table, so
# Settings enforces OFF against nothing; native glass-mirror
# never read the switch, so LAN discovery, pair/ping/ring/
# send/plugin-enable/battery all still ran. Unpair, plugin
# off and USB scrcpy stay available. Renumber by landing
# order vs READY pile, never force.
_mirror960 = read("apps/glass-mirror/src/backend.cpp")
check("D720 Mirroring honours Local Network master OFF",
      "privacy-cap-allow-apps-to-request-app-local-network"
      in _mirror960
      and "refuseIfMasterOff()" in _mirror960
      and "batch960" in _mirror960
      and "batch960" in read(
          "apps/glass-mirror/tests/local-network-master-test.py"))

# batch962 guard
# --- (renumbered, batch962) frontend batch962: Files batch958 F1-F10 (Tab focus,
# Ctrl gates in text/sheets, guarded confirm, Columns verbs via
# paths, tab grammar, inspector overlay, empty/grouped honesty,
# QL stepping, RTL/accentText/Clear tokens). Renumber by landing
# order vs READY pile (D507 claimed), never force.
_f962 = read("apps/glass-files/qml/Main.qml")
check("D721 Files batch962 keyboard/columns/tabs/RTL",
      "batch962" in _f962
      and "fileKeysLive: !win.textEditing && !win.sheetOpen" in _f962
      and "textEditing: searchField.inputFocus" in _f962
      and _f962.count("enabled: win.fileKeysLive") >= 10
      and "function confirm()" in _f962
      and "if (primaryEnabled) sb._fire(true)" in _f962
      and "if (sb._fired || !sb._live()) return" in _f962
      and _f962.count("Btn.confirm()") >= 8
      and 'sequence: "Tab"' not in _f962
      and "LayoutMirroring.enabled" in _f962
      and "renamePath" in read("apps/glass-files/src/filesmodel.cpp")
      and "batch962" in read(
          "apps/glass-files/tests/files-batch962-test.py"))

# batch964 guard
# --- (renumbered, batch964) Archive/About/Screenshot size rounding (backend964):
# formatBytes in all three chose the unit before one-decimal
# rounding, so 999,999 B read "1000.0 KB" and ~1 TB read
# "1000.0 GB" (Screenshot's units topped out at GB) instead
# of promoting. Promote when rounding reaches 1000.0, EB
# tops each list. Renumber by landing order vs READY pile
# (D507 claimed by 959/960), never force.
_sz964 = [read("apps/glass-archive/src/backend.cpp"),
          read("apps/glass-about/src/backend.cpp"),
          read("apps/glass-screenshot/src/backend.cpp")]
check("D722 Archive/About/Screenshot sizes promote at rounding boundary",
      all("batch964" in t
          and "std::round(v * 10.0) >= 10000.0" in t
          and '"EB"}' in t for t in _sz964)
      and "batch964" in read(
          "apps/glass-archive/tests/sizeround964-test.cpp"))

# batch965 guard
# --- (renumbered, batch965) Clipboard privacy master gates shell history archive
# (security batch965): Clipboard has no portal table in
# kPrivacyCaps, so Settings enforces the master switch against
# nothing, and the shell's noteClipboard never read
# customize/privacy-cap-allow-apps-to-request-app-clipboard --
# with Privacy > Clipboard OFF every plain copy was still
# archived into persistent QSettings search/clipboardHistory
# and clipboardHistory() still handed it to Search. Gate both
# capture (clipboardHistoryEnabled) and readout on
# clipboardMasterOn() mirroring Settings privacyMasterOn()
# (shared store, legacy glass-settings fallback, default on).
# Renumber by landing order vs READY pile (max claimed D507),
# never force; hand-merge noteClipboard vs batch616 concealed
# purge (purge must read the raw archive, not the gated
# clipboardHistory()).
_sys965 = read("shell/src/systemcontroller.cpp")
check("D723 Clipboard master gates shell history archive",
      "batch965" in _sys965
      and "static bool clipboardMasterOn()" in _sys965
      and "privacy-cap-allow-apps-to-request-app-clipboard"
          in _sys965
      and "glass-settings-team1/" in _sys965
      and "return clipboardMasterOn()" in _sys965
      and "if(!clipboardMasterOn()) return {};" in _sys965
      and "batch965" in read(
          "shell/tests/clipboard-master-test.cpp"))

# batch967 guard
# --- (renumbered, batch967) Store whole surface (frontend batch967, Testing 963
# F1-F10): Compatibility/Permissions reachable, destructive verbs
# confirm-first (Cancel default), install gated on the permissions
# read, catalog Text PlainText, search/keyboard/menu/AT/cap/RTL.
# Renumber by landing order vs READY pile, never force.
_store967 = read("apps/glass-store/qml/Main.qml")
check("D724 Store surface F1-F10",
      '{ id: "compat", label: qsTr("Compatibility")' in _store967
      and _store967.count("Store.removeApp(") == 1
      and _store967.count("Store.removeRemote(") == 1
      and _store967.count("Store.reinstallApp(") == 1
      and '{ label: qsTr("Cancel"), role: "primary", id: "cancel" }'
          in _store967
      and "Store.permissions.ok === true" in _store967
      and "Text { textFormat: Text.PlainText;" in _store967
      and "function submitSearch()" in _store967
      and "function typeAhead(text)" in _store967
      and "GlassContextMenu { id: appMenu" in _store967
      and "win.displayResults.slice(" in _store967
      and "LayoutMirroring.childrenInherit: true" in _store967
      and "batch967" in read(
          "apps/glass-store/tests/store-batch967-test.py"))

# batch968 guard
# --- (renumbered, batch968) Contacts list reading order (backend968): the
# name sort was QString::compare(CaseInsensitive) codepoint
# order -- accented names after Z, "Studio 10" before
# "Studio 2", equal names in store order. Locale collation
# with numeric runs, en_US fallback for C/POSIX, org/email/
# id tie-break. Renumber by landing order vs READY pile
# (D508 claimed by frontend962/backend964/security965),
# never force.
_contacts968 = read("apps/glass-contacts/src/backend.cpp")
check("D725 Contacts collates names in reading order",
      "QCollator collator(locale)" in _contacts968
      and "setNumericMode(true)" in _contacts968
      and "QLocale::C" in _contacts968
      and "batch968" in _contacts968
      and "batch968" in read(
          "apps/glass-contacts/tests/contactsorder-test.cpp"))

# batch970 guard
# --- (renumbered, batch970) Bluetooth privacy master gates shell Bluetooth use
# (security batch970): Bluetooth's portal table only lets
# Settings deny recorded flatpak apps in the ledger; the shell
# never read customize/privacy-cap-allow-apps-to-request-app-
# bluetooth, so with Privacy > Bluetooth OFF Control Centre
# still ran bluetoothctl scan/devices/connect/power on.
# bluetoothMasterOn() mirrors Settings privacyMasterOn()
# (shared store, legacy glass-settings fallback, default on)
# and gates refreshBluetoothDevices/scanBluetooth/
# connectBluetooth/setBluetooth(true); disconnect and power
# off stay allowed. Renumber by landing order vs READY pile
# (claim D509), never force; hand-merge systemcontroller.cpp
# vs batch965 clipboard master if it lands first.
_sys970 = read("shell/src/systemcontroller.cpp")
check("D726 Bluetooth master gates shell Bluetooth use",
      "batch970" in _sys970
      and "static bool bluetoothMasterOn()" in _sys970
      and "privacy-cap-allow-apps-to-request-app-bluetooth"
          in _sys970
      and "glass-settings-team1/" in _sys970
      and _sys970.count("bluetoothMasterOn()") >= 5
      and "if(on && !bluetoothMasterOn()) return false;"
          in _sys970
      and "batch970" in read(
          "shell/tests/bluetooth-master-test.cpp"))

# batch972 guard
# --- (renumbered, batch972) Text warn-again arms / typed path (frontend972,
# Testing969 F1-F4): discard/replace arms expire on edit/save,
# typed Open/Save are dirty/other-tab/replace gated, stash
# never adopts an unconfirmed typed path (autosave safety).
# Renumber by landing order vs READY pile, never force.
_text972 = read("apps/glass-text/qml/Main.qml")
check("D727 Text arms expire + typed path gated",
      "function disarmClose()" in _text972
      and "pendingOpenPath" in _text972
      and "saveArmPath" in _text972
      and "docShortcutsEnabled" in _text972
      and "batch969" in _text972)

# batch973 guard
# --- (renumbered, batch973) Messages conversation recency order (backend973):
# the list was creation order -- new conversations landed at
# the bottom, sending never moved a conversation up, load kept
# stored order. Most-recent-activity first: "updated" stamp on
# create/send, move to top, load orders by activity with
# last-message fallback for pre-field stores. Renumber by
# landing order vs READY pile (max claimed D509), never force.
_msg973 = read("apps/glass-messages/src/backend.cpp")
check("D728 Messages conversations most-recent-activity first",
      "activityKey(" in _msg973
      and "nowStamp()" in _msg973
      and "m_convs.prepend(c)" in _msg973
      and "batch973" in _msg973
      and "batch973" in read(
          "apps/glass-messages/tests/msgorder-test.cpp"))

# batch975 guard
# --- (renumbered, batch975) Code Developer Tools master (security batch975):
# Developer Tools has no portal table, so Settings enforces the
# master switch against nothing; native Code runBuffer never
# read it and still executed the buffer via python3/node with
# the master OFF. developerToolsMasterOn() mirrors Settings
# privacyMasterOn() (shared, legacy, default on) and gates
# runBuffer before any temp write/process spawn; editing stays.
# Renumber by landing order vs READY pile, never force.
_code975 = read("apps/glass-code/src/backend.cpp")
check("D729 Code run gated by Developer Tools master",
      "developerToolsMasterOn" in _code975
      and "privacy-cap-allow-apps-to-request-app-developer-tools" in _code975
      and "Developer Tools is off" in _code975
      and "batch975" in _code975
      and "batch975" in read(
          "apps/glass-code/tests/developer-tools-master-test.cpp"))

# batch977 guard
# --- (renumbered, batch977) Translate batch974 F1-F10 (frontend977): stale online
# reply dropped for edited text, shortcuts guarded, antonym
# parenthesised, Esc resigns, swap disabled state. Renumber by
# landing order vs READY pile, never force.
_tr977 = read("apps/glass-translate/qml/Main.qml")
check("D730 translate batch977 stale-online/shortcut/esc guards",
      "onlineRequestText" in _tr977
      and "enabled: !win.textFieldFocused" in _tr977
      and "Keys.onEscapePressed: input.focus = false" in _tr977
      and "batch977" in read(
          "apps/glass-translate/tests/translate-batch977-test.py"))

# batch978 guard
# --- (renumbered, batch978) Photos People reading order (backend978): the
# per-photo list and equal-count card tie-break collate names
# in the user locale (numeric runs by value, en_US fallback
# for C/POSIX), never QString codepoint order that put every
# accented name after Zebra and "Studio 10" before "Studio 2".
# Renumber by landing order vs READY pile (max claimed D510),
# never force.
_people978 = read("apps/glass-photos/src/people.cpp")
check("D731 Photos People names in reading order",
      "peopleSort978" in _people978
      and "QCollator collator(locale)" in _people978
      and "setNumericMode(true)" in _people978
      and "QLocale::C" in _people978
      and "batch978" in _people978
      and "batch978" in read(
          "apps/glass-photos/tests/people-test.cpp"))

# batch980 guard
# --- (renumbered, batch980) Focus privacy master gates status sharing
# (security batch980): Focus has no portal table in
# kPrivacyCaps, so Settings enforces the master switch
# against nothing; the shell never read customize/privacy-
# cap-allow-apps-to-request-app-focus, so with Privacy >
# Focus OFF it still published the active mode to
# focus/statusMode for any app to read while per-mode Share
# Focus status was on. m_focusMasterOn mirrors Settings
# privacyMasterOn() (shared store, legacy glass-settings
# fallback, default on) and gates the statusMode publish;
# Focus holding itself stays. Renumber by landing order vs
# READY pile (claim D511), never force; hand-merge
# notificationserver.cpp/.h vs batch965 clipboard master
# if it lands first.
_notif980 = read("shell/src/notificationserver.cpp")
check("D732 Focus master gates statusMode sharing",
      "batch980" in _notif980
      and "m_focusMasterOn" in _notif980
      and "privacy-cap-allow-apps-to-request-" in _notif980
      and "app-focus" in _notif980
      and "glass-settings-team1/" in _notif980
      and "&& m_focusMasterOn" in _notif980
      and "m_focusMasterOn" in read(
          "shell/src/notificationserver.h")
      and "batch980" in read(
          "shell/tests/focus-master-test.cpp"))

# batch982 guard
# --- (renumbered, batch982) archive selection identity + extract guards
# (frontend batch982, Testing batch979 F1-F10): selection was
# name-keyed (duplicate entry names shared one pick), unsafe
# guard missing on selected/double-click/Return routes, and
# password-dialog close focused a nonexistent `path` id.
_arc982 = read("apps/glass-archive/qml/Main.qml")
check("D733 archive row-id selection, guarded extract, focus restore",
      "selectedIds" in _arc982 and "canExtractSelection" in _arc982
      and "selectedUnsafe" in _arc982
      and "path.forceActiveFocus" not in _arc982
      and "openBtn.forceActiveFocus" in _arc982
      and "batch982" in read(
          "apps/glass-archive/tests/archive-batch982-test.py"))

# batch983 guard
# --- (renumbered, batch983) Reminders "this weekend" includes Sunday
# (backend983): quick-add aimed only at Saturday, so saying
# "this weekend" on Sunday jumped six days to next Saturday,
# and the leading-phrase form was not peeled at all. Sat/Sun
# resolve to today, weekdays to the coming Saturday, both
# positions. Renumber by landing order vs READY pile (D512
# claimed by frontend982/security985), never force.
_rem983 = read("apps/glass-reminders/src/backend.cpp")
check("D734 Reminders this-weekend includes Sunday",
      "batch983" in _rem983
      and "today.dayOfWeek() >= 6" in _rem983
      and "this\\\\s+weekend" in _rem983
      and "batch983" in read(
          "apps/glass-reminders/tests/nl-test.cpp"))

# batch985 guard
# --- (renumbered, batch985) Files and Folders master gates file-chooser portal
# (security batch985): the documents/documents ledger table only
# lets Settings deny recorded flatpak apps; the native portal
# backend never read the master, so Open/Save requests still
# raised the picker and returned URIs with the master OFF.
# portalprivacy::filesAndFoldersMasterOn() mirrors Settings
# privacyMasterOn() (shared, legacy, default on) and gates
# enqueue, accept and queued promotion. Renumber by landing
# order vs READY pile (claim D512), never force; hand-merge
# portalmain.cpp vs batch676/681 portal patches.
_portal985 = read("apps/glass-files/src/portalmain.cpp")
_priv985 = read("apps/glass-files/src/portalprivacy.h")
check("D735 Files and Folders master gates portal requests",
      "batch985" in _portal985 and "batch985" in _priv985
      and "privacy-cap-allow-apps-to-request-app-files-and-folders"
          in _priv985
      and "glass-settings-team1/" in _priv985
      and _portal985.count("filesAndFoldersMasterOn()") >= 3
      and "batch985" in read(
          "apps/glass-files/tests/files-folders-master-test.cpp"))

# batch987 guard
# --- (renumbered, batch987) Disks batch984 F1-F10 (frontend987 Dec 26): SMART verdict
# keyed to exact volume (busy refusal touches no SMART state, cleared
# on vanish/UUID change), hidden sidebar eject not tab-live, shared
# row height, applicable-only context menu, Return/Menu/double-click
# + clamped arrows/Home/End/type-select, Reserved not Other Volumes,
# real device/model/group label, vanished selection reconciled
# visibly, accentInk + Theme usage colours, dead destructive dialog
# removed, guarded shortcuts, scrollbars + AT live status.
# Renumber by landing order vs READY pile, never force.
_disks987 = read("apps/glass-disks/qml/Main.qml")
_disks987b = read("apps/glass-disks/src/backend.cpp")
check("D736 Disks batch984 findings fixed",
      "m_smartUuid" in _disks987b
      and "reconcileSelection" in _disks987
      and "Other Volumes" not in _disks987
      and "confirmDestructive" not in _disks987
      and "activeFocusOnTab: visible && win.sidebarVisible && !Disks.busy" in _disks987
      and "batch987" in read("apps/glass-disks/tests/disks-batch987-test.py"))

# batch988 guard
# --- (renumbered, batch988) Font Book family reading order (backend988):
# refresh() sorted family names in codepoint order, so
# accented families sorted after Z and numbered families
# read 10 before 2. Locale collation, numeric mode, C-locale
# en_US fallback, deterministic tie-break. Renumber by
# landing order vs READY pile, never force.
_fonts988 = read("apps/glass-fonts/src/backend.cpp")
check("D737 Font Book families collate in reading order",
      "fontSort988" in _fonts988
      and "QCollator collator(locale)" in _fonts988
      and "setNumericMode(true)" in _fonts988
      and "names.sort(Qt::CaseInsensitive)" not in _fonts988
      and "batch988" in read(
          "apps/glass-fonts/tests/fontsorder-test.cpp"))

# batch990 guard
# --- (renumbered, batch990) Input Monitoring master gates shell key watcher
# (security batch990): Input Monitoring has no portal table
# in kPrivacyCaps, so Settings enforces the master switch
# against nothing; the shell never read customize/privacy-
# cap-allow-apps-to-request-app-input-monitoring, so with
# Privacy > Input Monitoring OFF its fn/Control/Option
# watcher still opened every readable /dev/input keyboard
# and drained global key events. inputprivacy::
# inputMonitoringMasterOn() mirrors Settings
# privacyMasterOn() (shared store, legacy glass-settings
# fallback, default on) and gates m_keyWatchActive in
# pollModifierKeys; turning OFF live closes the fds.
# Renumber by landing order vs READY pile (claim D514),
# never force; hand-merge systemcontroller.cpp vs
# batch965/970 shell masters if they land first.
_sys990 = read("shell/src/systemcontroller.cpp")
check("D738 Input Monitoring master gates key watcher",
      "batch990" in _sys990
      and "inputprivacy::inputMonitoringMasterOn()" in _sys990
      and "privacy-cap-allow-apps-to-request-app-input-monitoring"
          in read("shell/src/inputprivacy.h")
      and "glass-settings-team1/" in read("shell/src/inputprivacy.h")
      and "batch990" in read(
          "shell/tests/input-monitoring-master-test.cpp"))

# batch992 guard
# --- (renumbered, batch992) Mirror batch989 F1-F10 (frontend992 Dec 26): explicit
# selection (no silent retarget), busy-gated verbs, unpair
# confirm, context/double/drop, menu state gates, send-text
# kept on failure, selected-phone mirror with early-exit
# honesty, Share toggle + single plugin restart, scrollbars/
# ensure-visible/banner expiry/poll, hero elide. Renumber by
# landing order vs READY pile (D514 claimed x3), never force.
# Hand-merge vs 347 DeviceRow / 711 PlainText / 733 parseCli /
# 558 battery (already in tip): keep all, never drop.
_mirror992 = read("apps/glass-mirror/qml/Main.qml")
_mirror992cpp = read("apps/glass-mirror/src/backend.cpp")
check("D739 Mirror batch989 F1-F10",
      "batch992" in _mirror992
      and "return Mirror.devices.length" not in _mirror992
      and "GlassContextMenu" in _mirror992
      and "unpairAlert" in _mirror992
      and "onSendTextFinished" in _mirror992
      and "m_pluginBusy" in _mirror992cpp
      and "m_mirrorProc" in _mirror992cpp
      and "Q_UNUSED(id)" not in _mirror992cpp
      and "mirror-batch992-test.py" in read(
          "apps/glass-mirror/tests/run-mirror-batch992-test.sh"))

# batch993 guard
# --- (renumbered, batch993) Music library reading order (backend993): the scan
# sorted tracks by artist+title concatenated with no separator
# in codepoint order, so titles leaked into the artist
# comparison, accented artists sorted after Z and numbered
# names read 10 before 2. Field-by-field locale collation,
# numeric mode, C-locale en_US fallback, album/path tie-break.
# Renumber by landing order vs READY pile, never force.
_lib993 = read("apps/glass-music/src/libraryscan.cpp")
check("D740 Music library collates artist/title in reading order",
      "musicSort993" in _lib993
      and "QCollator collator(locale)" in _lib993
      and "setNumericMode(true)" in _lib993
      and "ka.compare(kb" not in _lib993
      and "batch993" in read(
          "apps/glass-music/tests/libraryscan-test.cpp"))

# batch995 guard
# --- (renumbered, batch995) Accessibility (control) master gates Voice Control
# (security batch995): Accessibility (control) has no portal
# table in kPrivacyCaps, so Settings enforces the master
# switch against nothing; the shell never read customize/
# privacy-cap-allow-apps-to-request-app-accessibility-
# control- (trailing hyphen kept by the slug), so with
# Privacy > Accessibility (control) OFF Voice Control still
# opened the mic and runVoiceCommand still locked/toggled/
# launched. controlprivacy::accessibilityControlMasterOn()
# mirrors Settings privacyMasterOn() (shared store, legacy
# glass-settings fallback, default on) and gates both
# startRecording(voice) and runVoiceCommand; dictation
# (typing) is not control and stays ungated by this master.
# Renumber by landing order vs READY pile (claim D515),
# never force; hand-merge systemcontroller.cpp vs
# batch965/970/990 shell masters if they land first.
_sys995 = read("shell/src/systemcontroller.cpp")
check("D741 Accessibility control master gates voice control",
      _sys995.count("batch995") >= 2
      and _sys995.count(
          "controlprivacy::accessibilityControlMasterOn()") == 2
      and "privacy-cap-allow-apps-to-request-app-"
          in read("shell/src/controlprivacy.h")
      and "accessibility-control-" in read("shell/src/controlprivacy.h")
      and "glass-settings-team1/" in read("shell/src/controlprivacy.h")
      and "batch995" in read(
          "shell/tests/accessibility-control-master-test.cpp"))

# batch997 guard
# --- (renumbered, batch997) Main whole-surface (frontend batch997, batch994
# F1-F10): panel watchdog stops after remap, outside-click
# debounced, sync try/finally, search verify-hide, emoji
# live-apply, lock proof per-output, welcome re-check,
# applyShared whitelists, QA env gate, dialog watchdog.
# Renumber by landing order vs READY pile, never force.
_main997 = read("shell/qml/Main.qml")
check("D742 Main batch997 F1-F10",
      "SurfaceHost.reconfigureFrame(wins[id])" in _main997
      and "outsideCloseTimer" in _main997
      and "searchVerifyTimer" in _main997
      and "systemDialogWatchTimer" in _main997
      and "lockedSinceMs" in _main997
      and "_scrollBarModes" in _main997
      and "isFinite(pointerValue)" in _main997
      and "applyPendingSearchText" in read(
          "shell/qml/SearchOverlay.qml")
      and "m_lockPresented.contains(screen->name())" in read(
          "shell/src/systemcontroller.cpp")
      and 'qgetenv("GLASS_QA")' in read("shell/src/shellprefs.h")
      and "batch997" in read("shell/tests/main-batch997-test.py"))

# batch998 guard
# --- (renumbered, batch998) Translate 24-hour clock reading (backend998):
# English quarter/half idioms belong to the 12-hour clock;
# 13:45 must read "thirteen forty-five", never "quarter to
# fourteen". Renumber by landing order vs READY pile (D516
# claimed by parallel lanes), never force.
_tr998 = read("apps/glass-translate/src/backend.cpp")
check("D743 Translate 24-hour clock keeps numeric reading",
      "batch998" in _tr998
      and "const bool idiomatic = hour <= 12;" in _tr998
      and "idiomatic && minute == 45" in _tr998
      and "batch998" in read(
          "apps/glass-translate/tests/translate-test.cpp"))

# batch1000 guard
# --- (renumbered, batch1000) Passkeys master gates AutoFill WebAuthn enable
# (security batch1000): Passkeys has no portal table in
# kPrivacyCaps, so Settings enforces the master switch
# against nothing; setAutofillPasskeys never read
# customize/privacy-cap-allow-apps-to-request-app-
# passkeys, so with Privacy > Passkeys OFF the AutoFill
# row still wrote security.webauth.webauthn=true into
# every Firefox profile. passkeyprivacy::passkeysMasterOn()
# mirrors Settings privacyMasterOn() (shared store, legacy
# glass-settings fallback, default on) and gates enabling;
# turning passkeys off stays allowed. Renumber by landing
# order vs READY pile (claim D516), never force; hand-merge
# personalinputbackend.cpp + guards tail/PKGBUILD/.SRCINFO.
_pib1000 = read("apps/glass-settings/src/personalinputbackend.cpp")
check("D744 Passkeys master gates autofill WebAuthn enable",
      _pib1000.count("batch1000") >= 1
      and _pib1000.count(
          "passkeyprivacy::passkeysMasterOn()") == 1
      and "privacy-cap-allow-apps-to-request-app-"
          in read("apps/glass-settings/src/passkeyprivacy.h")
      and "passkeys" in read(
          "apps/glass-settings/src/passkeyprivacy.h")
      and "glass-settings-team1/" in read(
          "apps/glass-settings/src/passkeyprivacy.h")
      and "batch1000" in read(
          "apps/glass-settings/tests/passkeys-master-test.cpp"))

# batch1002 guard (edit fragment applied to existing check above; orphan lines dropped: 1)
# --- (renumbered, batch1002) installer whole-surface batch1002 (Testing batch999):
# keyboard/AT/RTL, vanished-disk clear, nav debounce, sheet
# validation, context verbs, log follow-tail. Renumber by
# landing order vs READY pile, never force.
_inst1002 = read("apps/glass-installer/qml/Main.qml")
check("D745 installer keyboard vanished-disk sheet log guards",
      "diskVanished" in _inst1002 and "sheetApplyEnabled" in _inst1002
      and "followTail" in _inst1002 and "LayoutMirroring.enabled" in _inst1002
      and "availableTimeZoneIds" in read("apps/glass-installer/src/backend.cpp")
      and "batch1002" in read("apps/glass-installer/tests/installer-batch1002-test.py"))

# batch1003 guard
# --- (renumbered, batch1003) Podcasts enclosure type honoured (backend1003):
# feedparse ignored enclosure type, so a cover-image enclosure
# became the episode audio (RSS last-wins, Atom first-wins) and
# Open audio opened the cover. Typed audio > untyped > video,
# image/text never audio, first of a rank wins. Renumber by
# landing order vs READY pile, never force.
_feed1003 = read("apps/glass-podcasts/src/feedparse.h")
check("D746 Podcasts enclosure type ranks episode audio",
      "enclosureRank" in _feed1003
      and "offerAudio" in _feed1003
      and "audioRank = 0" in _feed1003
      and "batch1003" in _feed1003
      and "batch1003" in read(
          "apps/glass-podcasts/tests/feedparse-test.cpp"))

# batch1005 guard
# --- (renumbered, batch1005) Automation master gates login-item add/enable
# (security batch1005): Automation has no portal table in
# kPrivacyCaps, so Settings enforces the master switch
# against nothing; addLoginItem/setLoginItemEnabled never
# read customize/privacy-cap-allow-apps-to-request-app-
# automation, so with Privacy > Automation OFF an enabled
# ~/.config/autostart login item could still be written.
# automationprivacy::automationMasterOn() mirrors Settings
# privacyMasterOn() (shared store, legacy glass-settings
# fallback, default on) and gates add/enable; disabling or
# removing stays allowed. Renumber by landing order vs
# READY pile (claim D518), never force; hand-merge
# settingsbackend.cpp + guards tail/PKGBUILD/.SRCINFO.
_sb1005 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D747 Automation master gates login-item add/enable",
      _sb1005.count("batch1005") >= 2
      and _sb1005.count(
          "automationprivacy::automationMasterOn()") == 2
      and "privacy-cap-allow-apps-to-request-app-"
          in read("apps/glass-settings/src/automationprivacy.h")
      and "automation" in read(
          "apps/glass-settings/src/automationprivacy.h")
      and "glass-settings-team1/" in read(
          "apps/glass-settings/src/automationprivacy.h")
      and "batch1005" in read(
          "apps/glass-settings/tests/automation-master-test.cpp"))

# batch1007 guard
# --- (renumbered, batch1007) Settings root batch1007: nav clears search, search
# dedupe/sub landing, dblclick shield, help error banner.
_main1007 = read("apps/glass-settings/qml/Main.qml")
check("D748 settings root search/nav/help guards",
      "function clearSearch()" in _main1007
      and "clickShield" in _main1007
      and "helpErrorBanner" in _main1007
      and "hits.contains(label)" in read(
          "apps/glass-settings/src/settingsbackend.cpp"))

# batch1008 guard
# --- (renumbered, batch1008) Calendar RRULE UNTIL grammar (backend1008): a
# malformed UNTIL time was silently dropped, widening the
# series to the whole UNTIL date, and trailing junk was
# accepted. The whole value must match the date/datetime
# grammar or the rule is refused by name. Renumber by
# landing order vs READY pile, never force.
_cal1008 = read("apps/glass-calendar/src/backend.cpp")
check("D749 Calendar malformed UNTIL refused, never widened",
      "untilRe" in _cal1008
      and "batch1008" in _cal1008
      and "recurrence end time" in _cal1008
      and "if (!rule.untilTime.isValid()) rule.untilTime = QTime();"
          not in _cal1008
      and "batch1008" in read(
          "apps/glass-calendar/tests/rruleuntil-test.cpp"))

# batch1010 guard
# --- (renumbered, batch1010) Full Disk Access master (security batch1010):
# Privacy > Full Disk Access has no portal table, so its
# master was saved-choice only; Store setPermission still
# granted --filesystem=host/home while OFF. Granting is
# gated on the master, revoking stays allowed. Renumber
# by landing order vs READY pile, never force.
_fda1010 = read("apps/glass-store/src/fulldiskprivacy.h")
_store1010 = read("apps/glass-store/src/backend.cpp")
check("D750 Full Disk Access master gates host/home grants",
      "privacy-cap-allow-apps-to-request-app-" in _fda1010
      and "full-disk-access" in _fda1010
      and "isFullDiskGrant" in _fda1010
      and "fulldiskprivacy::isFullDiskGrant(key, on)" in _store1010
      and "fullDiskAccessMasterOn()" in _store1010
      and "batch1010" in read(
          "apps/glass-store/tests/full-disk-master-test.cpp"))

# batch1012 guard
# --- (renumbered, batch1012) Team1InputPane batch1012 (Testing1009 F1-F10):
# printers single empty state, deferred refresh, destructive
# confirm, focus restore, pane-scoped error/status, no duplicate
# rows, printer list grammar, PlainText sinks, unknown sub
# guard, no dead preview/global footer. Renumber by landing
# order vs READY pile, never force.
_t1 = read("apps/glass-settings/qml/Team1InputPane.qml")
check("D751 Team1InputPane batch1012 fixes",
      "batch1012" in _t1
      and "when the printing backend lands" not in _t1
      and "refreshRetry" in _t1 and "firstPaintFallback" in _t1
      and "confirmDialog" in _t1
      and "_restoreFocusLabel" in _t1
      and "_errorPane === root.pane" in _t1
      and "Pointer acceleration" not in _t1
      and _t1.count('"defaultApp", "browser"') == 1
      and "activeFocusOnTab: prn.index === 0" in _t1
      and _t1.count("textFormat: Text.PlainText") >= 4
      and "root.subpages[target] === undefined" in _t1
      and "Gesture previews need" not in _t1
      and "visible: root._hasPendingRows" in _t1)

# batch1013 guard
# --- (renumbered, batch1013) Text color-convert alpha grammar (backend1013):
# depth2 colorConvert alpha pattern was [0-9.]+, so "1.2.3"
# / ".." matched and toDouble() silently made the colour
# fully transparent; percent channels/alpha and #rgba were
# refused though the tokeniser admits '%'. Renumber by
# landing order vs READY pile, never force.
_d2 = read("apps/glass-text/src/depth2.h")
check("D752 Text malformed colour alpha refused, percent/#rgba parsed",
      "batch1013" in _d2
      and "[0-9.]+" not in _d2
      and "[0-9a-fA-F]{4}" in _d2
      and "batch1013" in read(
          "apps/glass-text/tests/colorconvert-test.cpp"))

# batch1015 guard
# --- (renumbered, batch1015) dictation/voice never runs while locked
# (security batch1015): the fn/Control evdev watcher bypasses
# the compositor lock grab; Main.qml gated fn emoji/a11y on
# !locked but startRecording/runVoiceCommand/noteModifierKey
# had no lock gate, so double-fn/Control at the lock screen
# opened the mic pre-auth, the transcript was wtype-typed or
# copied, and a recording started unlocked ran its voice
# command (open terminal/passwords, Wi-Fi/Bluetooth, spaces)
# after locking. Locked: no start, modifier keys inert,
# in-flight recording/transcription cancelled and dropped.
# Renumber by landing order vs READY pile, never force.
_sys1015 = read("shell/src/systemcontroller.cpp")
check("D753 dictation/voice inert while locked",
      "cancelDictationForLock" in _sys1015
      and "while the screen is locked" in _sys1015
      and "batch1015" in _sys1015
      and "locked: dictation does not open the mic" in read(
          "shell/tests/consumer-test.cpp"))

# batch1017 guard
# --- (renumbered, batch1017) Dock batch1014 F1-F10 (frontend1017): auto-hidden
# mask strip, PlainText names, Up-from-none, forceClicked
# clear, toggle coalesce, uiScale panels, preview AT/Esc,
# dwell panel gate, Open at Login, exec identity. Renumber
# by landing order vs READY pile, never force.
_dock1017 = read("shell/qml/Dock.qml")
check("D754 Dock batch1014 findings fixed",
      "batch1017 F1" in _dock1017
      and _dock1017.count("textFormat: Text.PlainText") >= 6
      and "dir < 0 ? 0 : -1" in _dock1017
      and "toggleCoalesced" in _dock1017
      and "width: 272 * win.uiScale" in _dock1017
      and "width: previewCol.implicitWidth + 16 * win.uiScale" in _dock1017
      and "Math.max(176, ctxMetrics.width + 56)" in _dock1017
      and "win.width - 8" in _dock1017
      and "Open at Login" in _dock1017
      and "launchingExec" in _dock1017
      and "setOpensAtLogin" in read("shell/src/appsmodel.cpp"))

# batch1018 guard
# --- (renumbered, batch1018) sort-numeric number grammar (backend1018): Text
# sort-numeric read ".5" as 5, "-.5" as +5, "1,000" as 1 and
# "1e3" as 1 (regex -?\d+(\.\d+)? in depth3.h sortNumeric),
# so those lines sorted by a number not on the line. Grammar
# now covers sign, thousands groups, leading/trailing-dot
# fractions and exponents; a non-group comma still separates.
# Renumber by landing order vs READY pile (D524 max claimed),
# never force.
_d3 = read("apps/glass-text/src/depth3.h")
check("D755 sort-numeric reads written number grammar",
      "batch1018" in _d3
      and r"\\d{1,3}(?:,\\d{3})+" in _d3
      and r"|\\.\\d+)(?:[eE][-+]?\\d+)?" in _d3
      and "batch1018" in read(
          "apps/glass-text/tests/sortnumeric1018-test.cpp"))

# batch1020 guard
# --- (renumbered, batch1020) Translate honours Microphone master OFF
# (security batch1020): Settings enforces the Microphone
# master only against the flatpak permission ledger; native
# Translate never read customize/privacy-cap-allow-apps-to-
# request-app-microphone, so dictation spawned pw-record and
# captured the mic while Microphone was off (batch915 gated
# Voice Memos only). dictationAvailable + startDictation now
# gate on the exact shared-store key before tool lookup/wav/
# spawn. Renumber by landing order vs READY pile, never force.
_tr1020 = read("apps/glass-translate/src/backend.cpp")
check("D756 Translate honours Microphone master OFF",
      "customize/privacy-cap-allow-apps-to-request-app-microphone"
      in _tr1020
      and "microphoneMasterOn" in _tr1020
      and "Microphone is off in Settings" in _tr1020
      and "batch1020" in _tr1020
      and "batch1020" in read(
          "apps/glass-translate/tests/microphone-master-test.py"))

# batch1022 guard
# --- (renumbered, batch1022) Team1PersonalPane batch1019 F1-F10 (frontend1022):
# Add Controls keyboard/AT, reset confirm+complete defaults,
# Displays gating/mirror/mode-id/scale, %-safe file paths,
# manual-date validation, Appearance radio groups, update
# licence/header store, storage units, Notifications roving
# list, RTL mirroring. Renumber by landing order vs READY
# pile (D525 claimed), never force.
_pane1022 = read("apps/glass-settings/qml/Team1PersonalPane.qml")
check("D757 personal pane batch1019 findings fixed",
      "batch1022 F1" in _pane1022
      and "resetControlsDialog.open()" in _pane1022
      and "ks.usable" in _pane1022
      and "function localPathFromUrl" in _pane1022
      and "function validManualDate" in _pane1022
      and "function stepRadio" in _pane1022
      and "usr/share/licenses" in _pane1022
      and "function parseStorage" in _pane1022
      and "notifFocusIndex" in _pane1022
      and "LayoutMirroring.enabled" in _pane1022
      and "batch1022" in read(
          "apps/glass-settings/tests/personal-pane-batch1022-test.py"))

# batch1023 guard
# --- (renumbered, batch1023) Files name grouping accented Latin base letter
# (backend1023): composed "Émile" grouped under "É" (after Z)
# while decomposed E+combining-acute grouped under "E" -- one
# visible name split by encoding. nameLabel folds a canonical
# decomposition with an ASCII base + combining marks only;
# letters with no ASCII base keep their own group. Renumber
# by landing order vs READY pile (D402-D525 claimed), never
# force.
_grp1023 = read("apps/glass-files/src/grouping.cpp")
check("D758 files name grouping accented base letter",
      "Backend batch1023" in _grp1023
      and "NormalizationForm_D" in _grp1023
      and "Mark_NonSpacing" in _grp1023
      and "batch1023 name composed E-acute" in read(
          "apps/glass-files/tests/grouping-test.cpp"))

# batch1025 guard
# --- (renumbered, batch1025) Messages store private + symlink-safe (security
# batch1025): conversations.json is private message text, but
# save() used a bare QSaveFile -- default-umask 0644 (other
# local accounts could read it where home is traversable;
# Passwords/Notes save 0600) and commit followed a planted
# symlink at the store path, writing over its target outside
# AppData (batch463 pattern). Renumber by landing order vs
# READY pile, never force.
_msg1025 = read("apps/glass-messages/src/backend.cpp")
check("D759 Messages store owner-only, symlink dropped",
      "batch1025" in _msg1025
      and "isSymLink())" in _msg1025
      and _msg1025.count(
          "QFileDevice::ReadOwner | QFileDevice::WriteOwner") >= 2
      and "batch1025" in read(
          "apps/glass-messages/tests/storeprivate-test.cpp"))

# batch1027 guard
# --- (renumbered, batch1027) connect pane identity/markup (frontend batch1027):
# wifi Details only on joined network, net-iface secondary page
# cannot act on primary service, dynamic strings PlainText,
# picker arrows open menu, trailing refresh, Energy/VPN sub
# gating, join sheet settles, accessibleName per row.
# Renumber by landing order vs READY pile, never force.
_conn1027 = read("apps/glass-settings/qml/Team1ConnectPane.qml")
check("D760 connect pane identity and PlainText",
      "visible: net.modelData.inUse" in _conn1027
      and "ifaceIsPrimary" in _conn1027
      and _conn1027.count("textFormat: Text.PlainText")
          >= _conn1027.count("Text {")
      and "Keys.onDownPressed: pk.openMenu()" in _conn1027
      and "refreshTrailing" in _conn1027
      and "joinPending" in _conn1027
      and _conn1027.count("accessibleName:") >= 9
      and "Batch1027" in read(
          "apps/glass-settings/tests/connect-pane-batch1027-test.py"))

# batch1028 guard
# --- (renumbered, batch1028) Weather summary impossible numbers (backend1028):
# summary.cpp hasNum was finite-only, so a restored snapshot
# temp/feels/humidity of 1e30 reached its own qRound formatting
# and the copied summary printed -2147483648 degC / % (units
# formatters already reject these, batch448). Every number the
# summary formats itself is now range-checked (hasNumIn/
# hasTemp/hasPct); impossible optional fields are omitted and
# an impossible temp yields no summary. Renumber by landing
# order vs READY pile, never force.
_summary1028 = read("apps/glass-weather/src/summary.cpp")
check("D761 Weather summary rejects impossible snapshot numbers",
      "hasNumIn" in _summary1028
      and "hasTemp" in _summary1028
      and "hasPct" in _summary1028
      and "batch1028" in _summary1028
      and "batch1028" in read(
          "apps/glass-weather/tests/summary-test.cpp"))

# batch1030 guard
# --- (renumbered, batch1030) Contacts store private + symlink-safe (security
# batch1030): contacts.json is private address-book data
# (emails, phone numbers, notes), but saveList used a bare
# QFile WriteOnly|Truncate -- default-umask 0644 (other local
# accounts could read it where home is traversable;
# Passwords/Notes/Messages save 0600) and Truncate followed a
# planted symlink at the store path, overwriting its target
# outside AppData. Renumber by landing order vs READY pile
# (batch1025 claims D402, batch935 also claims glass-contacts
# pkgrel 8, backend141 hand-merge on saveList), never force.
_con1030 = read("apps/glass-contacts/src/backend.cpp")
check("D762 Contacts store owner-only, symlink dropped",
      "batch1030" in _con1030
      and "GlassPrivateStore::prepareSave(path)" in _con1030
      and _con1030.count(
          "QFileDevice::ReadOwner") >= 2
      and "batch1030" in read(
          "apps/glass-contacts/tests/storeprivate-test.cpp"))

# batch1032 guard
# --- (renumbered, batch1032) Team1SystemPane batch1032 (Testing batch1029 F1-F10):
# Focus/comm editors re-seed per mode/bucket (no cross-list
# Save), credential sheets wait for backend + clear on cancel,
# custom Focus deletable, Picker honours enabled. Renumber by
# landing order vs READY pile, never force.
_sys1032 = read("apps/glass-settings/qml/Team1SystemPane.qml")
check("D763 system pane batch1032 reseeds and sheet guards",
      "function reseedFocusEditors()" in _sys1032
      and "function reseedCommEditor()" in _sys1032
      and "Backend.removeFocusMode(fm.modelData.id)" in _sys1032
      and "readonly property bool _usable: pk.enabled" in _sys1032
      and "batch1032" in read(
          "apps/glass-settings/tests/system-pane-batch1032-test.py"))

# batch1033 guard
# --- (renumbered, batch1033) Notes tag combining marks (backend1033):
# cleanTag/isTagChar judged per-QChar letter/digit only, so a
# Devanagari tag (vowel signs/virama are marks) was rejected
# whole and a body hashtag truncated at the first mark
# ("#\u0939\u093f\u0902\u0926\u0940" tagged one letter,
# decomposed cafe+acute tagged "cafe"); composed/decomposed
# spellings split identity. Marks/joiners join a preceding
# letter, result is NFC. Renumber by landing order vs READY
# pile (D402-D527 claimed), never force.
_notes1033 = read("apps/glass-notes/src/backend.cpp")
check("D764 Notes tags keep combining marks whole, NFC identity",
      "batch1033" in _notes1033
      and "isTagMark" in _notes1033
      and "NormalizationForm_C" in _notes1033
      and "batch1033" in read(
          "apps/glass-notes/tests/tag-test.cpp"))

# batch1035 guard
# --- (renumbered, batch1035) Calendar stores owner-only (security batch1035):
# events.json/caldav.json saved bare QSaveFile -> 0644 readable
# by other local accounts. Both save paths drop a planted
# symlink and set 0600 on temp + committed store. Renumber by
# landing order vs READY pile, never force.
_cal1035 = read("apps/glass-calendar/src/backend.cpp")
check("D765 Calendar events/caldav stores save 0600 symlink-safe",
      _cal1035.count("batch1035") >= 2
      and _cal1035.count("GlassPrivateStore::prepareSave(path)") >= 2
      and _cal1035.count("QFileDevice::ReadOwner") >= 4
      and "batch1035" in read(
          "apps/glass-calendar/tests/storeprivate-test.cpp"))

# batch1037 guard
# --- (renumbered, batch1037) Files Sidebar whole surface (frontend batch1037,
# Testing batch1034 F1-F10): pseudo volume never Tab/AT stop,
# one roving list + ensure-visible, volume selection guard,
# right/middle existing-action menus + double guard, free-space
# AT + eject busy/focus hand-off, case-fold tag dedupe + saved
# index verify, collapsible sections, one focusRing, RTL.
# Renumber by landing order vs READY pile (D402-D528 claimed),
# never force.
_side1037 = read("apps/glass-files/qml/Sidebar.qml")
check("D766 Files Sidebar roving/pseudo/selection/menu grammar",
      "activeFocusOnTab: !volItem.pseudo" in _side1037
      and "_rowKeys" in _side1037 and "_ensureVisible" in _side1037
      and "readonly property bool selected:" in _side1037
      and "pendingIndex" in _side1037 and "batch1037" in _side1037
      and "LayoutMirroring.enabled" in _side1037)

# batch1038 guard
# --- (renumbered, batch1038) Code encoding decode/refusal (backend1038):
# readFile decoded every file as UTF-8 -- UTF-16 BOM source
# opened as NUL garble, Latin-1 with U+FFFD, and Save overwrote
# the original with the garble. BOM sniff (UTF-16LE/BE only with
# a BOM, UTF-8 BOM stripped) + refuse undecodable/binary.
# Renumber D529 by landing order vs READY pile, never force.
_code1038 = read("apps/glass-code/src/backend.cpp")
check("D767 Code BOM decode, undecodable refused",
      "QStringDecoder decoder(encoding)" in _code1038
      and "Utf16LE" in _code1038 and "Utf16BE" in _code1038
      and "decoder.hasError()" in _code1038
      and "batch1038" in _code1038
      and "QString::fromUtf8(f.readAll())" not in _code1038
      and "batch1038" in read(
          "apps/glass-code/tests/encoding-test.cpp"))

# batch1040 guard
# --- (renumbered, batch1040) Mail stores private + symlink-safe (security
# batch1040): drafts.json/account.json are private (draft
# recipients/subjects/bodies; name/email/IMAP/SMTP hosts), but
# saveList used a bare QFile WriteOnly|Truncate -- default-umask
# 0644 (other local accounts could read them where home is
# traversable; Passwords/Notes/Messages/Contacts/Calendar save
# 0600) and Truncate followed a planted symlink at the store
# path, overwriting its target outside AppData. Renumber by
# landing order vs READY pile (max claimed D528; backend954 and
# frontend622 also claim glass-mail pkgrel 8; backend145
# save-failure hand-merge on saveList), never force.
_mail1040 = read("apps/glass-mail/src/backend.cpp")
check("D768 Mail stores owner-only, symlink dropped",
      "batch1040" in _mail1040
      and "isSymLink())" in _mail1040
      and _mail1040.count(
          "QFileDevice::ReadOwner") >= 2
      and "batch1040" in read(
          "apps/glass-mail/tests/storeprivate-test.cpp"))

# batch1042 guard
# --- (renumbered, batch1042) shell GlassScrollBar hover/mode contract (frontend
# batch1042, Testing batch1039 F1-F10): hit area stays alive
# while scrollable (opacity-only hide) so Automatic hover can
# reveal, When-scrolling gates hover, unshown bar never steals
# row clicks, percent clamped. Renumber by landing order vs
# READY pile, never force.
_bar1042 = read("shell/qml/GlassScrollBar.qml")
check("D769 GlassScrollBar hover-reveal + click contract",
      "visible: bar.scrollable" in _bar1042
      and "visible: opacity" not in _bar1042
      and "mouse.accepted = false" in _bar1042
      and "Math.max(0, Math.min(100" in _bar1042
      and "Batch1042" in _bar1042
      and "Batch1042" in read(
          "shell/tests/glassscrollbar-batch1042-test.py"))

# batch1043 guard
# --- (renumbered, batch1043) weather nickname cleaning (backend batch1043):
# trimmed().left(40) split surrogate pairs/combining graphemes
# at the cap and let control/bidi/invisible nicknames reach
# the sidebar (invisible-only hid the geocoded name).
# Renumber by landing order vs READY pile, never force.
_place1043 = read("apps/glass-weather/src/placeorder.cpp")
check("D770 weather nickname cleaned, grapheme-safe cap",
      "cleanNickname" in _place1043
      and "batch1043" in _place1043
      and "trimmed().left(40)" not in _place1043
      and "batch1043" in read(
          "apps/glass-weather/tests/placeorder-test.cpp"))

# batch1045 guard
# --- (renumbered, batch1045) Browser stores private + symlink-safe (security
# batch1045): history.json/bookmarks.json are private
# (visited/search addresses with timestamps; saved
# titles/addresses), but saveList used a bare QFile
# WriteOnly|Truncate -- default-umask 0644 (other local
# accounts could read them where home is traversable;
# Passwords/Notes/Messages/Contacts/Calendar/Mail save 0600)
# and Truncate followed a planted symlink at the store path,
# overwriting its target outside AppData. Renumber by landing
# order vs READY pile (max claimed D529; backend718/878 also
# claim glass-browser pkgrel 14), never force.
_browser1045 = read("apps/glass-browser/src/backend.cpp")
check("D771 Browser stores owner-only, symlink dropped",
      "batch1045" in _browser1045
      and "isSymLink())" in _browser1045
      and _browser1045.count(
          "QFileDevice::ReadOwner") >= 2
      and "batch1045" in read(
          "apps/glass-browser/tests/storeprivate-test.cpp"))

# batch1047 guard
# --- (renumbered, batch1047) Terminal ToolBtn whole surface (frontend batch1047,
# Testing batch1044 F1-F10): mouse click must not steal pane
# focus, Space/Return arm-on-press/fire-on-release with no
# auto-repeat, focus+tooltip relinquish on hide/disable,
# checked fill survives disabled, arrows/Esc grammar,
# capsule/panel alpha follows Clear/Tinted glassAlpha,
# disabled buttons keep hover via own `live` (Item.enabled
# kills subtree hover) with a reason tooltip, 450 ms tip
# dismissed on geometry change, RTL mirroring + PlainText
# wrapping tooltip, icon/glyph XOR + right/middle/wheel
# swallowed. Renumber by landing order vs READY pile
# (D530 multiply claimed), never force.
_term1047 = read("apps/glass-terminal/qml/Main.qml")
check("D772 Terminal ToolBtn focus/key/glass/RTL grammar",
      "batch1047" in _term1047
      and "_heldKey" in _term1047 and "isAutoRepeat" in _term1047
      and "_relinquishFocus" in _term1047
      and "property bool live: true" in _term1047
      and "disabledReason" in _term1047
      and "_glassGa" in _term1047
      and "LayoutMirroring.enabled: win.rtl" in _term1047
      and "textFormat: Text.PlainText" in _term1047
      and "interval: 450" in _term1047
      and "forceActiveFocus(); btn.clicked" not in _term1047
      and "batch1047" in read(
          "apps/glass-terminal/tests/toolbtn-batch1047-test.py"))

# batch1048 guard
# --- (renumbered, batch1048) Text url-query parse/build faithful fields
# (backend1048): a decoded newline/CR, '=' in a key, edge
# spaces, or a quoted-looking field broke the plain
# "key = value" line shape, so build invented/corrupted
# parameters. Such fields are JSON-quoted on parse and
# unquoted on build. Renumber by landing order vs READY
# pile, never force.
_depth4_1048 = read("apps/glass-text/src/depth4.h")
check("D773 Text url-query fields quoted when unlineable",
      "quoteQueryField" in _depth4_1048
      and "unquoteQueryField" in _depth4_1048
      and "batch1048" in _depth4_1048
      and "url query newline value round trip" in read(
          "apps/glass-text/tests/depth4-test.cpp"))

# batch1050 guard
# --- (renumbered, batch1050) shell Search privacy masters (security batch1050):
# batch935/940 gated the Contacts/Calendar apps, but shell
# Search/AutoFill read contacts.json/events.json directly, so
# Spotlight still exposed address-book/event rows with the
# Settings Privacy masters OFF. privacyMasterOn mirrors
# Settings (shared, legacy, default on); both sources gate.
# Renumber by landing order vs READY pile, never force.
_sys1050 = read("shell/src/systemcontroller.cpp")
check("D774 shell Search honours Contacts/Calendars masters",
      "privacyMasterOn" in _sys1050
      and 'privacyMasterOn("contacts")' in _sys1050
      and 'privacyMasterOn("calendars")' in _sys1050
      and "batch1050" in _sys1050
      and "batch1050" in read(
          "shell/tests/search-privacy-master-test.cpp"))


# --- D775 GlassSheet modal surface (frontend batch1057,
# Testing batch1054 F1-F10): backdrop/panel swallow all
# buttons+wheel, z by open time above earlier overlays,
# one cancel() path emitting before focus restore, Return
# = default button outside text fields, AT name/ignored,
# glass material follows Clear/Tinted + solidGlass.
# Renumber by landing order vs READY pile, never force.
_sheet1057 = read("apps/glass-ui/qml/GlassSheet.qml")
_theme1057 = read("apps/glass-ui/qml/Theme.qml")
check("D775 GlassSheet modal stack/cancel/material",
      _sheet1057.count("acceptedButtons: Qt.AllButtons") >= 2
      and "claimOverlayZ" in _theme1057
      and "root.z = Theme.claimOverlayZ()" in _sheet1057
      and "function cancel()" in _sheet1057
      and "Accessible.ignored: !root._shown" in _sheet1057
      and "sheetPanel" in _theme1057
      and "batch1057" in _sheet1057
      and "batch1057" in read(
          "apps/glass-ui/tests/sheet-batch1057-test.py"))

# --- D776 Terminal colon-form SGR (backend1058 Dec 26):
# csiDispatch split CSI params on ';' only, so a colon
# subparam token (38:5:196 / 38:2::r:g:b / 4:3, emitted by
# kitty/wezterm-style apps) failed toInt() whole and landed
# as 0 -- an SGR reset wiping earlier attributes in the same
# sequence, no colour applied. Colour/underline colon forms
# flatten to the semicolon forms applySgr already knows;
# malformed colour forms drop, never reset. Renumber by
# landing order vs READY pile, never force.
_vt1058 = read("apps/glass-terminal/src/vtgrid.cpp")
check("D776 Terminal colon-form SGR subparams",
      "batch1058" in _vt1058
      and "part.contains(':')" in _vt1058
      and "malformed colour form: drop, never reset" in _vt1058
      and "batch1058" in read(
          "apps/glass-terminal/tests/vtgrid-test.cpp"))


# --- D777 Reminders stores owner-only (security batch1060):
# reminders.json / reminder-lists.json /
# reminder-smartlists.json and the daemon remindd-state.json
# saved via QSaveFile with no permissions, landing
# default-umask 0644 readable by other local accounts.
# saveList + daemon saveState set ReadOwner|WriteOwner on the
# open temp and again after commit. Renumber by landing
# order vs READY pile, never force.
_rem1060 = read("apps/glass-reminders/src/backend.cpp")
_remd1060 = read("apps/glass-reminders/daemon/main.cpp")
check("D777 Reminders stores save owner-only 0600",
      "batch1060" in _rem1060
      and _rem1060.count("QFileDevice::ReadOwner") >= 2
      and "batch1060" in _remd1060
      and _remd1060.count("QFileDevice::ReadOwner") >= 2
      and "batch1060" in read(
          "apps/glass-reminders/tests/storeprivate-test.cpp"))

# --- D778 Calculator implicit radical (backend1063 Dec 26):
# Parser::term multiplied implicitly before "(", a number, a
# name and pi, but not before the radical sign primary()
# accepts -- "2√9" errored while "2(3)", "2pi" and bare "√9"
# evaluated. Renumber by landing order vs READY pile through
# D535, never force.
_calc1063 = read("apps/glass-calculator/src/backend.cpp")
check("D778 Calculator implicit multiplication before radical",
      "c == QChar(0x221A)" in _calc1063
      and "batch1063" in _calc1063
      and "batch1063" in read(
          "apps/glass-calculator/tests/unit-test.cpp"))

# --- D779 DNS writes both families (security batch1065):
# manual DNS / family web-content filter / Ignore automatic
# DNS wrote ipv4.dns + ipv4.ignore-auto-dns only, leaving
# router-advertised IPv6 resolvers in use on dual-stack
# networks while webContentFilter claimed Limit from the
# IPv4 list alone. Both-families plan in dnsplan.h, label
# needs ignore6 too. Renumber by landing order vs READY
# pile, never force.
_dns1065 = read("apps/glass-settings/src/dnsplan.h")
_set1065 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D779 DNS plan writes IPv4+IPv6, Limit needs both",
      "2606:4700:4700::1113" in _dns1065
      and "ignore6" in _dns1065
      and "batch1065" in _dns1065
      and "GlassDns::familyPlan" in _set1065
      and "GlassDns::manualPlan" in _set1065
      and "ipv6.ignore-auto-dns" in _set1065
      and "manualDns6" in _set1065
      and "batch1065" in read(
          "apps/glass-settings/tests/dnsplan-test.cpp"))

# --- D780 Text align-equals compound operators (backend1068):
# alignEquals treated any non-doubled '=' as an assignment, so
# ">=", "+=", ":=", "=>" lines were rebuilt with the operator
# split ("> =", "+ ="), corrupting code. Only a bare '=' (no
# operator neighbour before/after) aligns now.
# Renumber by landing order vs READY pile, never force.
_align1068 = read("apps/glass-text/src/depth2.h")
check("D780 align-equals leaves compound operators whole",
      "Batch1068" in _align1068
      and "compound" in _align1068
      and "align equals leaves compound operators whole"
          in read("apps/glass-text/tests/depth2-test.cpp"))


# --- D781 Samba guest scope (security batch1071): the guest
# shared-folders include wrote `guest ok = yes` in [global],
# Samba's default for every share, making authenticated-only
# shares guest-reachable. Per-share opt-in only, and the
# read-back refuses a leftover blanket global guest ok.
# Renumber by landing order vs READY pile, never force.
_samba1071 = read("apps/glass-settings/src/sambaguest.h")
_back1071 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D781 Samba guest access is per-share, not global",
      "map to guest = Bad User" in _samba1071
      and "usershare allow guests = yes" in _samba1071
      and "guest ok = yes" not in _samba1071
      and "GlassSambaGuest::guestConfContent()" in _back1071
      and "--parameter-name=guest ok" in _back1071
      and "batch1071" in _samba1071)


# --- D782 Reminders search folds diacritics + tokenises query
# (backend batch1073): filtered() matched the whole query as one
# substring of one field, so "cafe" missed "Café" and cross-field
# "budget report" found nothing. Renumber by landing order vs
# READY pile (D402-D538 claimed), never force.
_rem1073 = read("apps/glass-reminders/src/backend.cpp")
check("D782 reminders search tokens + diacritic fold",
      "reminderSearchKey" in _rem1073
      and "batch1073" in _rem1073
      and "qTokens" in _rem1073
      and ".toLower().contains(q)" not in _rem1073
      and "batch1073" in read(
          "apps/glass-reminders/tests/searchtokens-test.cpp"))

# --- D783 ufw block-all effective only while ufw active
# (security batch1075): SettingsBackend settled Block all
# incoming ON from DEFAULT_INPUT_POLICY alone while ufw was
# inactive -- nothing enforced the deny policy. Setter now
# enables ufw + verifies Status: active in one pkexec
# (mirrors PersonalInputBackend), readback requires active.
# Renumber by landing order vs READY pile, never force.
_blockall1075 = read("apps/glass-settings/src/blockall.h")
_settings1075 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D783 ufw block-all requires active ufw",
      "ufwBlockAllEffective" in _blockall1075
      and "--force enable" in _blockall1075
      and "Status: active" in _blockall1075
      and "vision-ufw-inactive" in _blockall1075
      and "batch1075" in _blockall1075
      and "GlassBlockAll::ufwBlockAllEffective" in _settings1075
      and "GlassBlockAll::ufwBlockAllScript(on)" in _settings1075
      and "batch1075" in read(
          "apps/glass-settings/tests/blockall-test.cpp"))

# --- D784 Camera trim progress malformed out_time (backend
# batch1078): ffmpeg out_time_us=N/A (and empty/junk/overflow
# values) read via toLongLong() without ok as 0% resetting the
# export bar; unusable out_time is -1, real zero stays 0.
# Renumber by landing order vs READY pile, never force.
_trim1078 = read("apps/glass-camera/src/trim.h")
check("D784 trim progress ignores malformed out_time",
      "batch1078" in _trim1078
      and "toLongLong(&ok)" in _trim1078
      and "if (!ok || us < 0) return -1.0;" in _trim1078
      and "out_time_us=N/A" in read(
          "apps/glass-camera/tests/trim-test.cpp"))


# --- D785 Remote Login covers boot enablement (batch1080):
# setSshActive used bare systemctl start/stop and the readback
# is-active alone, so enabled-but-stopped sshd read OFF yet
# returned after reboot. enable/disable --now + is-enabled
# readback now; renumber by landing order vs READY pile
# (D402-D539 claimed), never force.
_rl1080 = read("apps/glass-settings/src/remotelogin.h")
_sb1080 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D785 remote login enable/disable --now + boot readback",
      "batch1080" in _rl1080
      and "GlassRemoteLogin::pkexecArgs(on)" in _sb1080
      and "is-enabled" in _sb1080
      and "GlassRemoteLogin::settled(st, on)" in _sb1080
      and "batch1080" in read(
          "apps/glass-settings/tests/remotelogin-test.cpp"))

# --- D786 GlassTooltip help tag (frontend batch1082,
# Testing1079 F1-F10): foreign tray text must stay PlainText,
# pill is a clamped/flipped window overlay, press dismisses,
# keyboard focus shows, near-opaque frosted material, no
# per-instance delayMs. Renumber by landing order vs READY
# pile, never force.
_tip1082 = read("apps/glass-ui/qml/GlassTooltip.qml")
check("D786 GlassTooltip plain overlay clamped tag",
      "textFormat: Text.PlainText" in _tip1082
      and "pill.parent = overlay" in _tip1082
      and "property int delayMs" not in _tip1082
      and "Batch1082" in _tip1082
      and "batch1082" in read(
          "apps/glass-ui/tests/tooltip1082-test.py"))


# --- D787 Store home-permission alias spellings (backend
# batch1083): "~" is Flatpak's alias for the whole home
# directory and "~/"/"home/" name the same directory, each its
# own filesystems entry. effectiveState must read the home door
# open while any spelling stands, and turning home OFF must
# revoke every spelling, never only "home". Renumber by landing
# order vs READY pile (D540 max claimed), never force.
_perm1083 = read("apps/glass-store/src/permedit.h")
check("D787 Store home toggle honours ~ alias spellings",
      "batch1083" in _perm1083
      and "tildeState" in _perm1083
      and '"--nofilesystem=~"' in _perm1083
      and '"--nofilesystem=~/"' in _perm1083
      and '"--nofilesystem=home/"' in _perm1083
      and "batch1083" in read(
          "apps/glass-store/tests/permedit_test.cpp"))

# --- D788 Bluetooth sharing sign-in enablement (security
# batch1085): both obex surfaces (Bluetooth sharing +
# Receive From No One/Contacts/Everyone) were runtime-only
# start/stop with is-active-only readback, so OFF/No One
# resurrected at next sign-in when obex was enabled and ON
# vanished when it was not. enable/disable --now + both
# dimensions read/settled now. Renumber by landing order
# vs READY pile (D402-D540 claimed), never force.
_bt1085 = read("apps/glass-settings/src/bluetoothsharing.h")
_sb1085 = read("apps/glass-settings/src/settingsbackend.cpp")
_pi1085 = read("apps/glass-settings/src/personalinputbackend.cpp")
check("D788 Bluetooth sharing covers sign-in enablement",
      "batch1085" in _bt1085
      and "GlassBluetoothSharing::systemctlArgs(on)" in _sb1085
      and "GlassBluetoothSharing::systemctlArgs(!noOne)"
          in _pi1085
      and "GlassBluetoothSharing::parse(" in _sb1085
      and "GlassBluetoothSharing::settled(st, on)" in _sb1085
      and 'noOne ? QStringLiteral("stop")' not in _pi1085
      and "batch1085" in read(
          "apps/glass-settings/tests/"
          "bluetoothsharing-test.cpp"))

# --- D789 GlassSlider whole surface (frontend batch1087,
# Testing1084 F1-F10): explicit percentMode contract (suffix
# "%" alone never scales), step/detent snap in _setValue on
# every path, AT increase/decrease + named call sites, wheel
# pixelDelta accumulation with end pass-through, Up/Down +
# RTL keys + Esc-cancel drag, grab offset/page-toward-click/
# double-click reset, flipping PlainText bubble, finite/
# inverted-range validation, cleaned/thinned detents, hover +
# token focus ring + sliderBubbleGlass. Renumber by landing
# order vs READY pile, never force.
_slider1087 = read("apps/glass-ui/qml/GlassSlider.qml")
check("D789 GlassSlider percent/snap/AT/wheel/keys/bubble",
      "percentMode" in _slider1087
      and "_snapStep" in _slider1087
      and "Accessible.onIncreaseAction" in _slider1087
      and "_wheelAccum" in _slider1087
      and "LayoutMirroring.enabled" in _slider1087
      and "_grabOffset" in _slider1087
      and "textFormat: Text.PlainText" in _slider1087
      and "_cleanDetents" in _slider1087
      and "sliderBubbleGlass" in read("apps/glass-ui/qml/Theme.qml")
      and "batch1087" in read(
          "apps/glass-ui/tests/slider1087-test.py"))

# --- D790 Notes sidebar tag reading order (backend1088):
# tags() sorted display names with compare(CaseInsensitive),
# so accented tags sorted after "zebra" and studio10 before
# studio2. QCollator in the user locale (en_US fallback for
# C/POSIX), numeric mode, exact tie-break. Renumber by
# landing order vs READY pile, never force.
_notes1088 = read("apps/glass-notes/src/backend.cpp")
check("D790 Notes tags collate in reading order",
      "batch1088" in _notes1088
      and "QCollator collator(locale)" in _notes1088
      and "collator.setNumericMode(true)" in _notes1088
      and "tagorder1088" in read(
          "apps/glass-notes/tests/tagorder1088-test.cpp"))


# --- D791 Screen Sharing covers both servers (security
# batch1090): gnome-remote-desktop + wayvnc fallback
# glass-screen-sharing behind one toggle. A leftover
# fallback running/enabled after gnome appeared read OFF
# and OFF disabled only gnome, leaving the screen exposed.
# Both units always read (active or enabled = ON), OFF
# disables both, ON settles with exactly the chosen server.
# Renumber by landing order vs READY pile, never force.
_screen1090 = read("apps/glass-settings/src/screensharing.h")
_backend1090 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D791 screen sharing covers both servers",
      "batch1090" in _screen1090
      and "GlassScreenSharing::combine" in _backend1090
      and "GlassScreenSharing::settleOk" in _backend1090
      and "m_screenSharingFallbackOn" in _backend1090
      and "batch1090" in read(
          "apps/glass-settings/tests/screensharing-test.cpp"))

# --- D793 Spreadsheet percent postfix + plain percent cell
# (backend1093): =50% / =A1% / =(20+30)% / =SUM(A1:B1)% read
# #ERR and a plain "50%" cell was a label (#VALUE on reference,
# 0 in ranges). Percent is postfix /100 on any primary in
# factor() (200+10% = 200.1, sheet grammar) and one trailing %
# makes a plain cell numeric. Renumber by landing order vs
# READY pile, never force.
_sheet1093 = read("apps/glass-spreadsheet/src/backend.cpp")
check("D793 Spreadsheet percent postfix and plain percent cell",
      "batch1093" in _sheet1093
      and "double primary()" in _sheet1093
      and "eat(QLatin1Char('%'))" in _sheet1093
      and "percent1093" in read(
          "apps/glass-spreadsheet/tests/percent1093-test.cpp"))

# --- D794 Ask to buy / store-content None bind Store Flatpak
# lane (security batch1095): both restrictions were polkit
# rules only, but Store installs Flatpak with --user, which
# never reaches polkit, so both were bypassed in Store itself.
# Store now reads the same rule files/markers before every
# Flatpak install lane (direct/reinstall/routed file/queued
# retry; automatic retries never pop the approval prompt),
# and the ask rule also covers system Flatpak actions.
# Renumber by landing order vs READY pile, never force.
_gate1095 = read("apps/glass-store/src/installgate.h")
_store1095 = read("apps/glass-store/src/backend.cpp")
check("D794 ask-to-buy/store-none gate Store Flatpak installs",
      "batch1095" in _gate1095
      and "// vision-ask-to-buy: on=1" in _gate1095
      and "// vision-store-content: none" in _gate1095
      and _store1095.count("flatpakInstallGateAllows(") >= 5
      and "49-vision-ask-to-buy.rules" in _store1095
      and "47-vision-store.rules" in _store1095
      and "m_queueManualRetry" in _store1095
      and "org.freedesktop.Flatpak.app-install" in read(
          "apps/glass-settings/src/settingsbackend.cpp")
      and "batch1095" in read(
          "apps/glass-store/tests/installgate_test.cpp"))

# --- D792 GlassToggle whole surface (frontend batch1092,
# Testing1089 F1-F10): AT fallback name + generic Settings row
# titles forwarded, flick-velocity decay + no stale spring vel,
# GlassButton key grammar (Space on release, no auto-repeat,
# Enter, arrows/Home/End, Esc cancels), 1:1 drag from real
# travel, track/lens colour follows knob + lens on press,
# drag-off cancel + right/middle swallowed, readable disabled
# knob/muted-accent-on + focus dropped, RTL mirror, geometry
# from height, hover + IC tokens + token focus ring.
# Renumber by landing order vs READY pile, never force.
_tgl1092 = read("apps/glass-ui/qml/GlassToggle.qml")
_theme1092 = read("apps/glass-ui/qml/Theme.qml")
check("D792 GlassToggle AT/flick/keys/drag/disabled/RTL",
      'qsTr("Switch")' in _tgl1092
      and "Accessible.checkable: true" in _tgl1092
      and "- toggle._lastT > 80" in _tgl1092
      and "function _commit(value, vel)" in _tgl1092
      and "_spaceHeld" in _tgl1092
      and "isAutoRepeat" in _tgl1092
      and "Qt.Key_Escape" in _tgl1092
      and "/ toggle._travel" in _tgl1092
      and "active: toggle._pressed" in _tgl1092
      and "_outsideBounds" in _tgl1092
      and "Qt.RightButton" in _tgl1092
      and "Theme.toggleDisabledKnob" in _tgl1092
      and "toggle.focus = false" in _tgl1092
      and "LayoutMirroring.enabled" in _tgl1092
      and "hoverEnabled: true" in _tgl1092
      and "Theme.focusRingWidth" in _tgl1092
      and "toggleDisabledOn" in _theme1092
      and "batch1092" in read(
          "apps/glass-ui/tests/toggle1092-test.py"))

# --- D795 GlassButton click-through/double-fire (frontend1097):
# Item.enabled disabled the MouseArea too, so disabled buttons
# passed clicks/wheel to content behind; Space+Return double-
# fired. Shadowed enabled + one debounced _activate. Renumber
# by landing order vs READY pile, never force.
_btn1097 = read("apps/glass-ui/qml/GlassButton.qml")
check("D795 GlassButton swallows and single-fires",
      "property bool enabled: true" in _btn1097
      and "Qt.MiddleButton" in _btn1097
      and "onWheel: wheel => wheel.accepted = true" in _btn1097
      and "_lastActivateMs" in _btn1097
      and "textFormat: Text.PlainText" in _btn1097
      and "batch1097" in _btn1097)

# --- D796 World Clock sub-minute offsets (backend1098):
# historical offsets are not minute-aligned (Amsterdam
# +00:19:32, Monrovia -00:44:30) and the meeting planner
# accepts any date, but offsetLabel/spanLabel truncated the
# seconds ("+00:19", a 44m30s clock jump stated as "44m").
# Seconds show only when they exist. Renumber by landing
# order vs READY pile, never force.
_world1098 = read("apps/glass-clock/src/worldclock.cpp")
check("D796 world clock labels keep sub-minute offset seconds",
      "batch1098" in _world1098
      and "a % 60 != 0" in _world1098
      and "%1s" in _world1098
      and "batch1098" in read(
          "apps/glass-clock/tests/worldclock-test.cpp"))


# --- D797 automatic-login drop-in precedence (security
# batch1100): Settings read only its own
# 99-vision-autologin.conf + sddm.conf, so the shipped live
# glass.conf (User=glass, lexically after 99-*) was
# invisible -- row read Off while SDDM autologinned glass,
# Off settled clean, Current user wrote a file glass.conf
# overrode. Effective user across sddm.conf + all drop-ins
# in name order (empty User= clears), Settings drop-in is
# zz-vision-autologin.conf with legacy 99-* migrated away,
# and a winning file Settings does not own is named in the
# settle error, never edited. Renumber by landing order vs
# READY pile, never force.
_autologin1100 = read(
    "apps/glass-settings/src/settingsbackend.cpp")
check("D797 autologin effective drop-in precedence",
      "effectiveAutoLogin" in _autologin1100
      and "zz-vision-autologin.conf" in _autologin1100
      and "99-vision-autologin.conf" in _autologin1100
      and "batch1100" in _autologin1100
      and '"/etc/sddm.conf.d/"' not in _autologin1100
      and "batch1100" in read(
          "apps/glass-settings/tests/"
          "autologin-dropin-test.cpp"))

# --- D798 TrafficLights whole surface (frontend1102, Testing1099
# F1-F10): emit-or-auto contract honoured by disc/menu/Alt, menu
# rows gated on fullScreen/zoom/win state, Space release-commit,
# hidden sidebar copies add no Tab/AT stops, disabled green
# absorbs clicks, modified dot + AT state. Renumber by landing
# order vs READY pile, never force.
_tl1102 = read("apps/glass-ui/qml/TrafficLights.qml")
check("D798 TrafficLights contract/menu/keyboard/hidden-copy gates",
      "batch1102" in _tl1102
      and "if (!root.autoWindowActions)" in _tl1102
      and "Exit Full Screen" in _tl1102
      and "isAutoRepeat" in _tl1102
      and "activeFocusOnTab: dot._tabbable" in _tl1102
      and "documentModified" in _tl1102
      and "trafficOff" in read("apps/glass-ui/qml/Theme.qml")
      and read("apps/glass-reminders/qml/Main.qml").count(
          "TrafficLights {") == 2)

# --- D799 podcasts dc:date episode date (backend batch1103):
# feeds whose only episode date is Dublin Core dc:date (RSS 1.0
# standard, also RSS 2.0 generators) showed no date -- parser
# matched pubDate/published/updated only. dc:date/dcterms:date
# now fills in under pubDate/published and over updated, matched
# by namespace so a foreign/plain <date> is never read.
# Renumber by landing order vs READY pile (through D545
# claimed), never force.
_fp1103 = read("apps/glass-podcasts/src/feedparse.h")
check("D799 podcasts dc:date fills episode date by namespace",
      "http://purl.org/dc/elements/1.1/" in _fp1103
      and "http://purl.org/dc/terms/" in _fp1103
      and "dcDate" in _fp1103
      and "batch1103" in _fp1103
      and "batch1103" in read(
          "apps/glass-podcasts/tests/feedparse-test.cpp"))

# --- D800 Stealth/Lockdown ping both families (security
# batch1105): "Do not respond to ping probes" wrote/read only
# net.ipv4.icmp_echo_ignore_all, so stealth ON still answered
# ICMPv6 echo and settled clean; Lockdown shared the gap.
# Both sysctls written+persisted+read (missing v6 node =
# IPv6 disabled, v4 decides). Renumber by landing order vs
# READY pile, never force.
_stealth1105 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D800 stealth/lockdown ignore ping on IPv4 and IPv6",
      "net.ipv6.icmp.echo_ignore_all" in _stealth1105
      and "readStealthState(m_stealthKnown, m_stealth)"
          in _stealth1105
      and _stealth1105.count("stealthPersist(on)") == 2
      and "batch1105" in _stealth1105
      and "batch1105" in read(
          "apps/glass-settings/tests/stealth-ipv6-test.cpp"))


# --- D801 GlassSegmented whole surface (frontend1107, Testing1104
# F1-F10): emit-only commit (value binding survives), AT actions,
# drag cancel, empty/duplicate/coerce, compact+clip+tooltip, RTL/
# type-ahead, right/middle swallow, light glassAlpha, appearanceDark
# (Camera DarkSeg clone deleted), full sync on contrast flips.
# Renumber by landing order vs READY pile, never force.
_seg1107 = read("apps/glass-ui/qml/GlassSegmented.qml")
check("D801 GlassSegmented emit-only/AT/cancel/dark-appearance",
      "seg.value =" not in _seg1107
      and "Accessible.onPressAction" in _seg1107
      and "_cancelDrag" in _seg1107
      and "appearanceDark" in _seg1107
      and "DarkSeg" not in read("apps/glass-camera/qml/Main.qml")
      and "batch1107" in read(
          "apps/glass-ui/tests/segmented1107-test.py"))

# --- D802 stopwatch lap durations derive from totals
# (backend batch1108): sanitize() and the menu-bar snapshot
# validated lap positivity/order but showed a stored lap
# duration verbatim even when it contradicted its totals
# (lap 1000 at total 65000 after a 30000 lap). Totals are
# authoritative (lapStartMs derives from the newest total),
# so lap = total - next older total in both readers.
# Renumber by landing order vs READY pile (through D547
# claimed), never force.
_sw1108 = read("apps/glass-clock/src/stopwatchstate.cpp")
_mb1108 = read("apps/glass-clock/src/menubarstate.cpp")
check("D802 stopwatch lap durations derive from totals",
      "Batch1108" in _sw1108
      and "total - older" in _sw1108
      and "Batch1108" in _mb1108
      and "lapsTotalMs - secondTotalMs" in _mb1108
      and "batch1108" in read(
          "apps/glass-clock/tests/stopwatch-state-test.cpp")
      and "batch1108" in read(
          "apps/glass-clock/tests/menubar-state-test.cpp"))

# --- D803 airplane mode includes Bluetooth (security
# batch1110): nmcli radio all covers only Wi-Fi + mobile
# broadband, so Bluetooth stayed powered/discoverable while
# the toggle settled ON clean and the read never consulted
# it. ON now powers Bluetooth off (no controller / no
# bluez-utils = no radio to silence), the read counts a
# powered adapter as airplane-off and unreadable Bluetooth
# as unknown, OFF leaves Bluetooth off. Renumber by landing
# order vs READY pile, never force.
_sb1110 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D803 airplane mode silences Bluetooth too",
      "batch1110" in _sb1110
      and "btNoRadio" in _sb1110
      and 'QStringLiteral("power"), QStringLiteral("off")'
          in _sb1110
      and "m_airplane = m_airplaneKnown && nmOff && !btPowered"
          in _sb1110
      and "including Bluetooth" in read(
          "apps/glass-settings/qml/Team1ConnectPane.qml")
      and "batch1110" in read(
          "apps/glass-settings/tests/"
          "airplane-bluetooth-test.cpp"))


# --- D804 SidebarItem whole surface (frontend batch1112,
# Testing1109 F1-F10): PlainText names, AT/keyboard gated on
# usable, no key-repeat activation, section-crossing nav,
# roving tabindex + type-ahead, drag-scroll not stolen,
# right-click keeps focus, empty/unknown/narrow handled,
# style validated + chip/badge dim, RTL mirror + pill scale
# 1 at rest. Renumber by landing order vs READY pile (D547/
# D548 claimed), never force.
_side1112 = read("apps/glass-ui/qml/SidebarItem.qml")
check("D804 SidebarItem Testing1109 F1-F10",
      _side1112.count("textFormat: Text.PlainText") >= 2
      and "Accessible.focusable: root._usable" in _side1112
      and "event.isAutoRepeat" in _side1112
      and "_navRoot" in _side1112 and "_typeAhead" in _side1112
      and "activeFocusOnTab: root._isTabStop" in _side1112
      and "preventStealing: false" in _side1112
      and "_empty" in _side1112 and "_iconKnown" in _side1112
      and "_styleValid" in _side1112
      and "LayoutMirroring.enabled" in _side1112
      and "0.985" not in _side1112
      and "batch1112" in read(
          "apps/glass-ui/tests/sidebaritem1112-test.py"))

# --- D805 weather second-batch derived formulas (backend1113):
# humidex/VPD/frost-point/density-altitude/diurnal-range keep
# batch428's optional contract -- Magnus poles, sub-absolute-zero
# and overflow omit the metric, never inf / below-absolute-zero.
_der1113 = read("apps/glass-weather/src/derived.cpp")
check("D805 weather derived second batch finite/physical",
      "tempC <= -237.3" in _der1113
      and "dewPointC <= -243.5" in _der1113
      and _der1113.count("batch1113") >= 4
      and "batch1113" in read(
          "apps/glass-weather/tests/derived-test.cpp"))

# --- D806 remote management includes cockpit.service
# (security batch1115): read/settle consulted only
# cockpit.socket, so a socket-activated or directly
# started cockpit.service kept the inherited listen
# socket and kept serving the web console after OFF
# disabled the socket -- toggle settled OFF clean while
# remote administration stayed reachable. Read counts
# either unit active as on (unreadable = unknown), OFF
# stops the service too in the same pkexec. Renumber by
# landing order vs READY pile, never force.
_sb1115 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D806 remote management stops cockpit.service too",
      "batch1115" in _sb1115
      and 'QStringLiteral("cockpit.service")' in _sb1115
      and "m_remoteMgmt = sockActive || svcActive" in _sb1115
      and "stop cockpit.service" in _sb1115
      and "cockpit.socket + cockpit.service" in read(
          "apps/glass-settings/qml/Team1ConnectPane.qml")
      and "batch1115" in read(
          "apps/glass-settings/tests/"
          "remote-mgmt-cockpit-test.cpp"))

# --- D807 GlassSidebar whole surface (frontend batch1117,
# Testing1114 F1-F10): right/top panes register a wallpaper
# cut-out, scroll-edge frost only while scrolled + blocks
# veiled clicks, hidden pane evicts focus/disables subtree,
# AT landmark, frost gated solid/no milky Clear band, edge
# validated + RTL, chrome drag/zoom/right-swallow, divider
# continuous, empty/narrow guarded, inactive dims. Renumber
# by landing order vs READY pile (D549/D550 claimed), never
# force.
_sb1117 = read("apps/glass-ui/qml/GlassSidebar.qml")
check("D807 GlassSidebar Testing1114 F1-F10",
      "sidebarRightPaneWidth" in read("apps/glass-ui/qml/GlassWindow.qml")
      and "_registerPane" in _sb1117
      and "atYBeginning" in _sb1117 and "frostBlock" in _sb1117
      and "_evictFocus" in _sb1117
      and "Accessible.Grouping" in _sb1117
      and "root.color.a + 0.12" not in _sb1117
      and "_edgeValid" in _sb1117 and "LayoutMirroring" in _sb1117
      and "_hitInteractive" in _sb1117
      and "devicePixelRatio" in _sb1117
      and "_hasContent" in _sb1117
      and "_winActive" in _sb1117
      and "batch1117" in read(
          "apps/glass-ui/tests/glasssidebar1117-test.py"))

# --- D808 Ogg codec Kind from BOS headers (backend1118):
# sniff() reported every Ogg file as application/ogg with no
# Kind, so an extensionless Vorbis/Opus/Theora download listed
# as a generic "BIN File" even though the beginning-of-stream
# codec identification packet in the 512-byte head proves
# Audio/Video. Claim only when every BOS stream in the head is
# a known codec of one Kind; multiplexed/unknown/truncated
# keeps the mime-only answer. Renumber by landing order vs
# READY pile, never force.
_sniff1118 = read("apps/glass-files/src/contentsniff.cpp")
check("D808 Ogg Kind only from agreeing BOS codec headers",
      "sniffOgg" in _sniff1118
      and "OpusHead" in _sniff1118
      and "multiplexed audio+video" in _sniff1118
      and "Batch1118" in _sniff1118
      and "ogg multiplexed audio+video" in read(
          "apps/glass-files/tests/contentsniff-test.cpp"))

# --- D809 USB Deny/Lockdown persistence (security batch1120):
# authorized_default is runtime sysfs resetting to 1 at boot;
# Deny and Lockdown's USB half wrote only that, so both
# silently stopped holding new accessories unauthorised after
# a restart (stealth was persisted, USB was not). Deny/
# Lockdown-on install 99-vision-usb-accessories.rules
# reapplying 0 to root hubs, Allow/Lockdown-off remove it,
# settle verifies the rule. Renumber by landing order vs
# READY pile, never force.
_usb1120 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D809 USB Deny/Lockdown persists across restart",
      "99-vision-usb-accessories.rules" in _usb1120
      and 'ATTR{authorized_default}=' in _usb1120
      and 'KERNEL==' in _usb1120
      and "usbDenyRuleInstalled()" in _usb1120
      and "would not survive a restart" in _usb1120
      and "batch1120" in read(
          "apps/glass-settings/tests/"
          "usb-accessories-persist-test.cpp"))

# --- D810 CcGlass whole surface (frontend batch1122,
# Testing1119 F1-F10): hover veil steps inside CcGlass,
# IC flattens like RT, empty-slot dim spares backdrop,
# finish insets inside hairline/focus ring, geometry
# clamped, flips cross-fade, backdrop recheck 33ms,
# overlap double veil. Renumber by landing order vs
# READY pile, never force.
_cc1122 = read("shell/qml/ControlCentre.qml")
_bd1122 = read("shell/qml/GlassBackdrop.qml")
check("D810 CcGlass hover/solid/dim/overlap",
      "hovered: tileArea.containsMouse" in _cc1122
      and "ccg.backdrop && !win.ccSolid" in _cc1122
      and "dim: 0.55" in _cc1122
      and _cc1122.count("overGlass: true") >= 2
      and "? 1000 : 33" in _bd1122
      and "batch1122" in read(
          "shell/tests/ccglass1122-test.py"))

# --- D811 calculator percent before named constant
# (backend batch1123): "50%pi" read as 50 modulo pi while
# "50%\u03c0" and "50 percent pi" read as percent-times-pi.
# Only the reserved constant names are percent factors;
# modulo by a number/variable is untouched. Renumber by
# landing order vs READY pile, never force.
_calc1123 = read("apps/glass-calculator/src/backend.cpp")
check("D811 calculator percent before named constant",
      "namedConstant" in _calc1123
      and "Batch1123" in _calc1123
      and "50%pi" in read(
          "apps/glass-calculator/tests/unit-test.cpp"))

# --- D812 kill switch row reads live activity, not enablement
# (security batch1125): readKill consulted is-enabled alone --
# enabled-but-inactive (stopped / nft -f failed at boot) read
# ON while nothing dropped non-tunnel traffic, disabled-but-
# active read OFF while still enforcing. Renumber by landing
# order vs READY pile, never force.
_ks1125 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D812 kill switch reads active, not just enabled",
      "batch1125" in _ks1125
      and "m_vpnKillSwitch = active;" in _ks1125
      and "m_vpnKillSwitchKnown = known || known2;" in _ks1125
      and "batch1125" in read(
          "apps/glass-settings/tests/killswitch-read-test.cpp"))

# batch1127 (Testing1124 F1-F10): GlassDialog fully modal --
# single-fire activation, swallow layers, modal stack top-only
# keys, Esc = cancel pill never destructive, sanitised model,
# AT name+description, focus containment, clamped geometry,
# RT/IC solid material, RTL mirror, arrows/type-ahead/Cmd-..
# Renumber by landing order vs READY pile, never force.
_dlg1127 = read("apps/glass-ui/qml/GlassDialog.qml")
_theme1127 = read("apps/glass-ui/qml/Theme.qml")
check("D813 GlassDialog modal stack + single-fire + cancel semantics",
      "if (!root._shown || root._fired) return" in _dlg1127
      and _dlg1127.count("acceptedButtons: Qt.AllButtons") >= 2
      and "modalPush" in _theme1127 and "modalPop" in _theme1127
      and "root._shown && root._isTop" in _dlg1127
      and 'e.id === "cancel"' in _dlg1127
      and 'id !== "cancel"' in _dlg1127
      and "_sanitize" in _dlg1127
      and "Accessible.description" in _dlg1127
      and "_focusInside" in _dlg1127
      and "_effSide" in _dlg1127
      and "panelColor: solidGlass" in _theme1127
      and "backdrop: solidGlass" in _theme1127
      and "_typeAhead" in _dlg1127
      and '"Ctrl+."' in _dlg1127
      and "batch1127" in read(
          "apps/glass-ui/tests/dialog-batch1127-test.py"))

# batch1128 guard
# --- (renumbered, batch1128) Spreadsheet ^ power operator
# (backend1128): =2^3 / =A1^2 / =SUM(A1:B1)^2 all read #ERR;
# power() binds tighter than * / + -, unary tighter than ^,
# left-associative, non-finite power is #ERR. Renumber by
# landing order vs READY pile, never force.
_sheet1128 = read("apps/glass-spreadsheet/src/backend.cpp")
check("D814 Spreadsheet ^ power operator grammar",
      "batch1128" in _sheet1128
      and "double power()" in _sheet1128
      and "std::pow(v, e)" in _sheet1128
      and "power1128" in read(
          "apps/glass-spreadsheet/tests/power1128-test.cpp"))


# --- D815 tracker block covers IPv6, not just IPv4 (security
# batch1130): setTrackerBlock wrote only 0.0.0.0 hosts entries
# and readTrackerBlock trusted the marker alone, so on a
# dual-stack network listed tracker domains still resolved
# over IPv6 while Limit IP address tracking read ON. The
# block now carries :: entries too and the read verifies
# every curated domain in both families. Renumber by landing
# order vs READY pile (D775 claimed), never force.
_tb1130 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D815 tracker block dual-stack, read verifies both",
      "batch1130" in _tb1130
      and "trackerBlockDomains" in _tb1130
      and 'QStringLiteral(":: ") + d' in _tb1130
      and "batch1130" in read(
          "apps/glass-settings/tests/"
          "tracker-block-ipv6-test.cpp"))


# batch1132 guard
# --- D816 GlassDisclosure Testing1129 F1-F10 (frontend1132):
# input/AT gated on revealed progress, chevron on progress,
# clip only while animating, settled reveal, disabled split,
# derived/clamped/smoothed height, AT toggle, dead QA removed.
# Renumber by landing order vs READY pile, never force.
_disc1132 = read("apps/glass-ui/qml/GlassDisclosure.qml")
_about1132 = read("apps/glass-about/qml/Main.qml")
check("D816 GlassDisclosure revealed-gate/chevron/clip/AT contract",
      "batch1132" in _disc1132
      and "disc.progress >= 0.5" in _disc1132
      and "animationsPaused" not in _disc1132
      and "rotation: tr.expandProgress * 90" in _about1132
      and "Accessible.onToggleAction" in _about1132
      and "batch1132" in read(
          "apps/glass-ui/tests/disclosure-batch1132-test.py"))

# batch1133 guard
# --- Text title case curly apostrophe / combining marks
# (backend1133): transform.h titleCase and depth3.h smartTitle
# treated only ASCII ' as word-internal and judged letters per
# QChar, so "don\u2019t" came back "Don\u2019T" and a combining
# mark restarted the word. Renumber by landing order vs READY
# pile (D775/D776 claimed), never force.
check("D817 Text title case keeps curly apostrophe and marks in-word",
      "batch1133" in read("apps/glass-text/src/transform.h")
      and "batch1133" in read("apps/glass-text/src/depth3.h")
      and "0x2019" in read("apps/glass-text/src/transform.h")
      and "0x2019" in read("apps/glass-text/src/depth3.h")
      and "title1133" in read(
          "apps/glass-text/tests/title1133-test.cpp"))

# --- D818 locker per-key cascade (security batch1135): picking
# one whole kscreenlockerrc meant a partial user file (setting
# only Require password / only Screen saver) dropped shipped
# Autolock=false / LockOnResume=false and flipped the other
# row to 5 minutes / Immediately; shell resume read only the
# user file, so Never still demanded a password. Per-key
# user -> /etc/xdg -> default on all three reads.
# Renumber by landing order vs READY pile, never force.
check("D818 locker keys cascade per-key user/etc/default",
      "batch1135" in settings and "lockerGet" in settings
      and "batch1135" in system and "lockerValue" in system
      and system.count("/etc/xdg/kscreenlockerrc") >= 2
      and "batch1135" in read(
          "apps/glass-settings/tests/locker-cascade-test.cpp"))


# batch1137 guard
# --- GlassSurface whole surface (frontend batch1137, Testing1134
# F1-F10): identical full-window surfaces repainted opaque over
# the sidebar cut-out (Clear not clear) and duplicated the body
# paint; Settings square corner poked at the window corner,
# no RTL mirroring, radius cap diverged from frame, Shape AA
# renderer-dependent, no AT/input contract, bad overrides
# silent, fallback ignored window state. Renumber by landing
# order vs READY pile (D775/D777 claimed), never force.
_surf1137 = read("apps/glass-ui/qml/GlassSurface.qml")
check("D819 GlassSurface cut-out/RTL/AA/AT contract",
      "batch1137" in _surf1137
      and "sidebarPaneWidth" in _surf1137
      and "Accessible.ignored: true" in _surf1137
      and "ShapePath" not in _surf1137
      and "batch1137" in read(
          "apps/glass-ui/tests/surface-batch1137-test.py"))

# batch1138 guard
# --- Maps pin intake bounds (backend1138): load() caps pins
# at 10000 / 4 MiB whole-store, but addPin/updatePin had no
# intake bound, so the 10001st pin vanished on reload and an
# oversize name/note saved a store the loader refused whole.
# Renumber by landing order vs READY pile (D775-D778 claimed),
# never force.
check("D820 Maps pin intake never persists a store load refuses",
      "batch1138" in read("apps/glass-maps/src/backend.cpp")
      and "serializePins" in read("apps/glass-maps/src/backend.cpp")
      and "pinintake1138" in read(
          "apps/glass-maps/tests/pinintake1138-test.cpp"))

# Security batch1140: crash-report/journal Storage= readers
# grouped systemd drop-ins by directory, so a vendor 99-*.conf
# Storage=external overrode Settings' /etc 49-*.conf
# Storage=none in reality while the row settled OFF.
# effectiveSystemdStorage parses systemd's real precedence
# (main first-existing /etc>/run>/usr/lib, drop-ins sorted by
# filename across directories with same-name masking, section
# honoured); writers install 99-vision-*.conf and remove the
# stale 49- file. Renumber by landing order vs READY pile
# (D778 claimed by frontend batch1137), never force.
_cpp1140 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D821 systemd Storage precedence, crash OFF honest",
      "effectiveSystemdStorage" in _cpp1140
      and "batch1140" in _cpp1140
      and "99-vision-crash-reports.conf" in _cpp1140
      and "99-vision-journal-storage.conf" in _cpp1140
      and "batch1140" in read(
          "apps/glass-settings/tests/"
          "systemd-storage-precedence-test.cpp"))

# --- batch1142 GlassPanel whole surface (Testing1139 F1-F10):
# frost default (no ghosting), charcoal dark / milky light
# Tinted, clip, hairlineWidth+panelHairline, dead edgeOverlays
# gone, floating input absorber, radiusPanel clamp, AA,
# AT-transparent, inactive dim. Renumber by landing order vs
# READY pile (D775-D779 claimed), never force.
_panel1142 = read("apps/glass-ui/qml/GlassPanel.qml")
_theme1142 = read("apps/glass-ui/qml/Theme.qml")
check("D822 GlassPanel frost/charcoal/clip/absorb contract",
      "color: Theme.panelGlass" in _panel1142
      and "readonly property color panelGlass" in _theme1142
      and "Qt.rgba(0.13, 0.13, 0.14" in _theme1142
      and "clip: true" in _panel1142
      and "edgeOverlays" not in _panel1142
      and "enabled: root.z > 0" in _panel1142
      and "Theme.radiusPanel" in _panel1142
      and "antialiasing: true" in _panel1142
      and "batch1142" in read(
          "apps/glass-ui/tests/panel-batch1142-test.py"))

# batch1143 guard
# --- (renumbered, batch1143) Mail mailto repeated/case hfields
# (backend1143, mailto1143): RFC 6068 hfields may repeat and
# hnames are case-insensitive, but queryItemValue returned only
# the first exact-case match -- ?to=a&to=b silently dropped b,
# ?TO=/?Subject=/?Body= landed empty. Intake walks queryItems.
# Renumber by landing order vs READY pile, never force.
_mail1143 = read("apps/glass-mail/src/backend.cpp")
check("D823 Mail mailto keeps every ?to=, hnames case-insensitive",
      "mailto1143" in _mail1143
      and "queryItems(QUrl::FullyDecoded)" in _mail1143
      and "batch1143" in read(
          "apps/glass-mail/tests/mailto-test.cpp"))

# batch1145 guard
# --- (renumbered, batch1145) Stickies store owner-only
# (security batch1145): stickies.json is private note text,
# but saveList used a bare QFile WriteOnly|Truncate --
# default-umask 0644, symlink-followed onto its target
# outside AppData, previous store destroyed before the
# write, write result ignored; loadList readAll()ed any path
# unbounded (FIFO store blocked startup). QSaveFile checked
# write, symlink dropped, 0600 from birth; load regular-file
# only, bounded. Renumber by landing order vs READY pile
# (D775-D779 claimed; frontend1137 also claims glass-stickies
# pkgrel 6), never force.
_stickies1145 = read("apps/glass-stickies/src/backend.cpp")
check("D824 Stickies store owner-only, symlink dropped, bounded load",
      "batch1145" in _stickies1145
      and "GlassPrivateStore::prepareSave(path)" in _stickies1145
      and _stickies1145.count("QFileDevice::ReadOwner") >= 2
      and "kMaxStoreBytes" in _stickies1145
      and "batch1145" in read(
          "apps/glass-stickies/tests/storeprivate-test.cpp"))


# batch1147 guard
# --- Preview whole surface (frontend batch1147, Testing1144
# F1-F10): window-wide keys, live prefs, uncapped zoom,
# named states, AT/tooltips, context menu/selectable reader/
# scrollbars/image zoom, RTL/long names, Clear/Tinted panel,
# virtualised PlainText reader, watcher/lock/restore lifecycle.
# Renumber D825 + glass-files pkgrel by landing order vs READY
# pile, never force.
_prev1147 = read("apps/glass-files/qml/Preview.qml")
_prevcpp1147 = read("apps/glass-files/src/previewmain.cpp")
check("D825 Preview keys/zoom/reader/lifecycle grammar",
      "batch1147" in _prev1147 and "batch1147" in _prevcpp1147
      and "onGlassAlphaChanged" in _prev1147
      and "Math.min(win.width - 48" not in _prev1147
      and "Theme.panelColor" not in _prev1147
      and "selectByMouse" in _prev1147
      and "QFileSystemWatcher" in _prevcpp1147
      and "QLockFile" in _prevcpp1147
      and "batch1147" in read(
          "apps/glass-files/tests/preview-batch1147-test.py"))

# batch1148 guard
# --- (renumbered, batch1148) Calendar extraProps quoted params
# (backend1148, extra1148): componentToMap rebuilt unmanaged
# property lines with param values unquoted, so ALTREP="cid:.."
# / CN="Doe; Jo" split inside the value on re-export/sync and
# corrupted the property. Quote on rebuild, split/strip on
# re-parse, mirroring ICal::propertyLine/splitLine. Renumber by
# landing order vs READY pile, never force.
_cal1148 = read("apps/glass-calendar/src/backend.cpp")
check("D826 Calendar extraProps quoted params round-trip",
      "extra1148" in _cal1148
      and "batch1148" in read(
          "apps/glass-calendar/tests/ics-test.cpp"))


# batch1150 guard
# --- (renumbered, batch1150) Dock Open at Login autostart
# entry replaced, never written through (security batch1150):
# setOpensAtLogin bare QFile Truncate followed a planted
# autostart symlink (target outside autostart truncated,
# dangling target created) and a FIFO entry blocked the
# Dock menu on open. Settings batch626 shape in the shell
# twin: regular-file reads, mkstemp temp + rename over the
# entry name. Renumber by landing order vs READY pile
# (D780 claimed by batch1145), never force.
_apps1150 = read("shell/src/appsmodel.cpp")
check("D827 Dock Open at Login never writes through autostart link",
      "batch1150" in _apps1150
      and ".vision-autostart-XXXXXX" in _apps1150
      and "::rename(tmpl.constData()" in _apps1150
      and "destRegular" in _apps1150
      and "batch1150" in read(
          "shell/tests/autostartsymlink-test.cpp"))

# batch1152 guard
# --- GlassSectionLabel whole surface (frontend1152,
# testing1149 F1-F10): RTL single-flip, legible/IC disabled
# ink wired to Calendar sync, empty collapse, truncated-only
# tooltip, Heading/live AT, focusTarget label click, spacing
# contract, single-line clamp, override clamps, inactive
# quieting. Renumber D828 by landing order vs READY pile,
# never force.
_sec1152 = read("apps/glass-ui/qml/GlassSectionLabel.qml")
check("D828 section label RTL/tooltip/heading/focus grammar",
      "batch1152" in _sec1152
      and "Text.ElideLeft" not in _sec1152
      and "GlassTooltip" in _sec1152 and "root.truncated" in _sec1152
      and "Accessible.Heading" in _sec1152
      and "Accessible.announce" in _sec1152
      and "focusTarget" in _sec1152 and "Qt.NoButton" in _sec1152
      and "maximumLineCount: 1" in _sec1152
      and "batch1152" in read(
          "apps/glass-ui/tests/sectionlabel-batch1152-test.py"))

# batch1153 guard
# --- Reminders save bound (backend batch1153, remind1153):
# the loader refuses a store past 8 MiB whole (batch401), but
# saveList wrote unbounded, so one pasted 9 MiB notes value
# saved into a store the next launch moved aside as corrupt,
# taking every reminder with it. saveList refuses oversize
# serialized bytes before touching the file and addItem
# refuses the candidate before mutating. Renumber by landing
# order vs READY pile (D782/D783 claimed), never force.
_rem1153 = read("apps/glass-reminders/src/backend.cpp")
check("D829 Reminders never persists a store the loader refuses",
      "batch1153" in _rem1153
      and "storeFits" in _rem1153
      and "bytes.size() > kMaxRemindersStoreBytes" in _rem1153
      and "batch1153" in read(
          "apps/glass-reminders/tests/savebound-reminders-test.cpp"))

# batch1155 guard
# --- (renumbered, batch1155) Dictionary store owner-only
# (security batch1155): dictionary.json is the user's own
# words/definitions, but saveList used a bare QFile
# WriteOnly|Truncate -- default-umask 0644, symlink-followed
# onto its target outside AppData (dangling link created its
# target), FIFO store blocked addWord on open, previous store
# destroyed before the write. Loader was already regular-file
# bounded (batch363); save now drops the link, QSaveFile
# checked write+flush, 0600 from birth. Renumber by landing
# order vs READY pile (max claimed D782 frontend1152, D781 batch1150;
# backend828 also claims glass-dictionary pkgrel 7), never
# force.
_dict1155 = read("apps/glass-dictionary/src/backend.cpp")
check("D830 Dictionary store owner-only, symlink dropped",
      "batch1155" in _dict1155
      and "GlassPrivateStore::prepareSave(path)" in _dict1155
      and _dict1155.count("QFileDevice::ReadOwner") >= 2
      and "QSaveFile" in _dict1155
      and "batch1155" in read(
          "apps/glass-dictionary/tests/storeprivate-test.cpp"))


# batch1157 guard
# --- apps GlassScrollBar whole surface (frontend batch1157, Testing
# batch1154 F1-F10): shell batch1042 shapes ported to the apps twin --
# unshown bar never steals row clicks, scrolling gates hover,
# overscroll pins+shrinks, hold-repeat paging, cancelFlick, capped
# thumb, halo/pressed ink/always track, surfaceName AT, right/middle/
# Esc/double guards, state reset + mode validation. Renumber D831 by
# landing order vs READY pile, never force.
_bar1157 = read("apps/glass-ui/qml/GlassScrollBar.qml")
check("D831 apps GlassScrollBar click/mode/overscroll contract",
      "batch1157" in _bar1157
      and "mouse.accepted = false" in _bar1157
      and 'bar._mode !== "scrolling"' in _bar1157
      and "_overshoot" in _bar1157
      and "Math.max(0, Math.min(100" in _bar1157
      and "surfaceName" in _bar1157
      and "batch1157" in read(
          "apps/glass-ui/tests/scrollbar-batch1157-test.py"))


# batch1158 guard
# --- D832 Clock save bound (backend batch1158): loadList
# refuses a store past 4 MiB whole (batch396), but
# addAlarm/editAlarm had no intake bound and saveList wrote
# unbounded with an unchecked write, so one pasted 5 MiB
# alarm label poisoned alarms.json and every alarm vanished
# on relaunch. Candidate + saveList bound, named refusal.
# Renumber by landing order vs READY pile, never force.
_clock1158 = read("apps/glass-clock/src/backend.cpp")
check("D832 Clock never persists a store the loader refuses",
      "batch1158" in _clock1158
      and "storeFits(candidate)" in _clock1158
      and "bytes.size() > kMaxClockStoreBytes" in _clock1158
      and "f.cancelWriting()" in _clock1158
      and "batch1158" in read(
          "apps/glass-clock/tests/savebound-clock-test.cpp"))


# batch1160 guard
# --- Proxy duplicate section (security batch1160): iniGet was
# first-match and iniSet edited only the first matching section,
# but KConfig uses the LAST entry, so a second [Proxy Settings]
# section kept KIO on a manual proxy while Settings showed and
# settled Off. Both ini twins now read last-wins and converge
# duplicates on write. Renumber by landing order vs READY pile
# (D784 claimed backend1153; glass-settings pkgrel 150 also
# claimed batch1065), never force.
_sb1160 = read("apps/glass-settings/src/settingsbackend.cpp")
_pb1160 = read("apps/glass-settings/src/personalinputbackend.cpp")
check("D833 ini last-wins, duplicate sections converge",
      _sb1160.count("batch1160") >= 2
      and _pb1160.count("batch1160") >= 2
      and "found = line.mid(eq + 1).trimmed()" in _sb1160
      and "keyAts" in _sb1160 and "keyAts" in _pb1160
      and "batch1160" in read(
          "apps/glass-settings/tests/"
          "proxy-duplicate-section-test.cpp"))


# batch1162 guard
# --- GlassTextField Testing1159 F1-F10 (frontend batch1162):
# AT on focused input, whole-rect press, reachable clear,
# right/middle/wheel, Esc, readOnly/invalid, Tab-select, RTL,
# narrow clamps, alpha focused search + uniform search sites.
# Renumber D834/pkgrel by landing order vs READY pile, never force.
_gtf1162 = read("apps/glass-ui/qml/GlassTextField.qml")
check("D834 GlassTextField F1-F10 grammar",
      "batch1162" in _gtf1162 and "id: pressArea" in _gtf1162
      and "GlassContextMenu" in _gtf1162 and "onWheel" in _gtf1162
      and "Keys.onEscapePressed" in _gtf1162
      and "acceptableInput" in _gtf1162
      and "LayoutMirroring.enabled" in _gtf1162
      and "Accessible.onPressAction" in _gtf1162
      and "batch1162" in read(
          "apps/glass-ui/tests/textfield-batch1162-test.py"))


# batch1163 guard
# --- (renumbered, batch1163) Passwords intake guard placement
# (backend1163): the batch758 addEntry intake block landed
# misplaced inside copyText (undefined title/username/secret/
# notes/totpSecret, bare return in a bool) so glass-passwords
# did not compile at tip and addEntry/updateEntry persisted
# loader-refused entries that vanished whole on relaunch.
# Guard lives in addEntry + updateEntry; copyText is plain.
# Renumber by landing order vs READY pile, never force.
_pw1163 = read("apps/glass-passwords/src/backend.cpp")
_pw1163_copy = _pw1163.split("bool PasswordsBackend::copyText", 1)[1].split(
    "QString PasswordsBackend::addEntry", 1)[0]
check("D835 Passwords intake in add/update, copyText plain",
      "batch1163" in _pw1163
      and _pw1163.count("intakeFieldOk(title.trimmed()") == 2
      and "intakeFieldOk" not in _pw1163_copy
      and "entry not changed" in _pw1163
      and "batch1163" in read(
          "apps/glass-passwords/tests/vaultintake-test.cpp"))

# batch1165 guard
# --- Settings writeTextFile rename-over (security batch1165):
# the central unit/script/ini/Screen Time writer used a bare
# Truncate, following a planted symlink at the entry and
# blocking on a FIFO. QSaveFile rename replaces the entry
# itself; write size-checked; existing mode carried over.
# Renumber by landing order vs READY pile, never force.
_set1165 = read("apps/glass-settings/src/settingsbackend.cpp")
check("D836 Settings writeTextFile never writes through a link",
      "batch1165" in _set1165
      and "QSaveFile f(path);\n    const QByteArray bytes = content.toUtf8();"
          in _set1165
      and "f.write(bytes) != bytes.size()" in _set1165
      and "keepMode" in _set1165
      and "batch1165" in read(
          "apps/glass-settings/tests/write-text-atomic-test.cpp"))

# batch1167 guard
# --- GlassScrollEdge (Testing batch1164 F1-F10): inactive by
# default (no at-rest wash in unbound toolbar hosts), frost
# alpha follows Clear/Tinted glassAlpha, proportional strength
# in Fonts/Writer, mirrored stops, half-pane height clamp,
# bottom corner inset, no visible override, edge validated,
# implicit width, disabled hides. Renumber by landing order
# vs READY pile (D787 claimed by 1162/1163/1165), never force.
_edge1167 = read("apps/glass-ui/qml/GlassScrollEdge.qml")
check("D837 GlassScrollEdge inactive-default proportional frost",
      "batch1167" in _edge1167
      and "property bool active: false" in _edge1167
      and "property bool scrolled: false" in read(
          "apps/glass-ui/qml/GlassToolbar.qml")
      and "visible:" not in read("apps/glass-ui/qml/GlassToolbar.qml")
      and "glassAlpha" in read("apps/glass-ui/qml/Theme.qml").split(
          "property color scrollEdgeFrost")[1][:300]
      and "batch1167" in read(
          "apps/glass-ui/tests/scrolledge-batch1167-test.py"))

# batch1168 guard
# --- (batch1168) Dictionary search-key equivalence: curly/
# modifier apostrophes and dash variants fold to ASCII (a
# pasted don\u2019t is found by "don't" and vice versa), and
# combining marks drop after Latin letters only so a Hindi
# vowel sign is never folded away. Renumber D838 + glass-
# dictionary pkgrel 7 by landing order vs READY pile
# (D787 multiply claimed; security1155 also claims pkgrel 7),
# never force.
_dict1168 = read("apps/glass-dictionary/src/backend.cpp")
check("D838 Dictionary search folds punctuation variants, keeps non-Latin marks",
      "searchkey1168" in _dict1168
      and "0x2019" in _dict1168 and "0x2011" in _dict1168
      and "latinBase" in _dict1168
      and "searchkey1168" in read(
          "apps/glass-dictionary/tests/diacriticsearch-test.cpp"))

# batch1170 guard
# --- (security batch1170) Files app-install desktop-entry
# injection: appinstall wrote Name/Exec/Icon/
# X-GlassOS-InstalledFrom raw, so a newline in the source
# folder/file name (an extracted archive preserves such
# names) smuggled a duplicate Exec= line after the real
# one -- the duplicate wins the shell's QSettings parse,
# so the Launcher ran the injected command under the
# trusted app's name/icon. displayName strips controls;
# entry values + Exec quoting escape line breaks.
# Renumber by landing order vs READY pile (D788 claimed
# by backend1168/frontend1167), never force.
_appinstall1170 = read("apps/glass-files/src/appinstall.cpp")
check("D839 Files install entry cannot smuggle Exec",
      "batch1170" in _appinstall1170
      and "stripControls" in _appinstall1170
      and "desktopValue(c.appName)" in _appinstall1170
      and "desktopValue(c.sourcePath)" in _appinstall1170
      and ".arg(c.appName, execQuote(execPath), iconValue,"
          not in _appinstall1170
      and "batch1170" in read(
          "apps/glass-files/tests/install-safety-test.cpp"))

# batch1172 guard
# --- GlassNavButtons whole surface (frontend batch1172, testing
# batch1169): long-press history must not also navigate on
# release, swipe decays per gesture + pixelDelta + RTL sign +
# one wheel owner, focus falls back to window content, whole
# capsule owns side/middle buttons, history keyboard-openable
# with sanitised/deduped/capped rows resolved by id, capsule
# Clear truly clear (Theme.capsule). Renumber D840 + pkgrels
# by landing order vs READY pile, never force.
_nav1172 = read("apps/glass-ui/qml/GlassNavButtons.qml")
_grp1172 = read("apps/glass-ui/qml/GlassGroup.qml")
check("D840 GlassNavButtons press/swipe/history/focus grammar",
      "_suppressClick" in _nav1172 and "_swipeAt" in _nav1172
      and "pixelDelta" in _nav1172 and "contentItem" in _nav1172
      and "MiddleButton" in _nav1172 and "Key_Menu" in _nav1172
      and "_histSnapshot" in _nav1172 and "_cleanText" in _nav1172
      and "Theme.capsule" in _grp1172
      and "wheelSwallow" in _grp1172
      and "batch1172" in read(
          "apps/glass-ui/tests/navbuttons-batch1172-test.py"))

# batch1173 guard
# --- Music search folds diacritics/punctuation (backend1173):
# batch889 tokens still compared contains(CaseInsensitive)
# only, so "beyonce"/"cafe"/"bjork"/ASCII "don't" never found
# Beyoncé/Café/Björk/curly-apostrophe albums. musicSearchKey
# folds both sides (Latin marks only, Hindi signs kept).
# Renumber D841 + glass-music pkgrel by landing order vs
# READY pile, never force.
_music1173 = read("apps/glass-music/src/backend.cpp")
check("D841 Music search diacritic/punctuation fold",
      "musicSearchKey" in _music1173
      and "batch1173" in _music1173
      and "musicfold1173" in _music1173
      and "batch1173" in read(
          "apps/glass-music/tests/searchtokens-test.cpp"))

# batch1175 guard
# --- Weather store private + bounded load (security batch1175):
# places.json holds saved places and the precise current-
# location fix, but save() used a bare QSaveFile -- default-
# umask 0644, a loose store stayed loose, and commit wrote
# through a planted symlink at the store path; load() was a
# bare QFile readAll() in the constructor, so a planted FIFO
# hung Weather on open and an oversize store streamed whole
# into memory. Renumber by landing order vs READY pile
# (D775-D789 claimed there), never force.
_weather1175 = read("apps/glass-weather/src/backend.cpp")
check("D842 Weather store owner-only, load bounded regular-only",
      "batch1175" in _weather1175
      and "readBoundedPlacesStore" in _weather1175
      and "GlassPrivateStore::prepareSave(path)" in _weather1175
      and _weather1175.count(
          "QFileDevice::ReadOwner") >= 2
      and "batch1175" in read(
          "apps/glass-weather/tests/storeprivate-test.cpp"))

# batch1177 guard
# --- GlassIconButton whole surface (frontend batch1177,
# Testing batch1174 F1-F10): faded-out buttons inert to
# mouse/AT-press with reveal-on-focus Tab, right/back/forward
# fall through unless swallowSecondary, middle owned inertly,
# long-press opt-in suppresses its release click, selected is
# AT checkable/checked with pressed fill winning, held keys
# are a set, arrows/Home/End/type-ahead stay in the toolbar
# row/column, disabled help tag + AT reason, keyboardFocusable
# covers AT press, trimmed naming, pill/ring/min-size, capsule
# hover material. Renumber by landing order vs READY pile
# (D775-D792 claimed), never force.
_icon1177 = read("apps/glass-ui/qml/GlassIconButton.qml")
check("D843 GlassIconButton batch1177 whole-surface grammar",
      "batch1177" in _icon1177
      and "opaque *= it.opacity" in _icon1177
      and "property bool longPressEnabled: false" in _icon1177
      and "Accessible.checkable: root._everSelected" in _icon1177
      and "_candidateOk" in _icon1177
      and "if (root.keyboardFocusable) root._activate()" in _icon1177
      and "Theme.focusRingOffset" in _icon1177
      and "batch1177" in read(
          "apps/glass-ui/tests/iconbutton-batch1177-test.py")
      and "batch1177" in read(
          "apps/glass-ui/tests/tst_iconbutton-batch1177.qml"))

# batch1178 guard
# --- Monitor size text TB/PB (backend1178 sizetb1178): GB was
# the ceiling in sizefmt.h and its QML mirror, so a 2 TB disk
# and cumulative totals read "2048.00 GB"; the QML copy also
# lacked batch944 rounding promotion ("1024 MB" group rows).
# Renumber by landing order vs READY pile, never force.
_size1178 = read("apps/glass-monitor/src/sizefmt.h")
_qml1178 = read("apps/glass-monitor/qml/Main.qml")
check("D844 Monitor sizes promote TB/PB, QML mirrors sizefmt",
      "sizetb1178" in _size1178 and '"TB", "PB"' in _size1178
      and "sizetb1178" in _qml1178 and '"TB", "PB"' in _qml1178
      and "batch1178" in read(
          "apps/glass-monitor/tests/sizeround-test.cpp"))

# batch1180 guard
# --- (renumbered, batch1180) Photos stores owner-only (security
# batch1180): people/photo-locations/favourites/deleted-photos
# saved via bare QSaveFile (0644, symlink commit write-through)
# and favourites/people loads were bare readAll() in the
# constructor (FIFO hang; batch451 bounded only the other two
# loads). All four loads judge the opened fd (regular, bounded)
# and all four saves go through writePrivateStore (link dropped,
# checked write, 0600). Renumber by landing order vs READY pile
# (D791 claimed by backend1178, D845 claimed here; glass-photos pkgrel 41->42),
# never force.
_photos1180 = read("apps/glass-photos/src/backend.cpp")
check("D845 Photos stores owner-only, bounded regular-only load",
      "batch1180" in _photos1180
      and _photos1180.count("writePrivateStore(") >= 5
      and _photos1180.count("readBoundedStoreFile(") >= 5
      and "GlassPrivateStore::prepareSave(path)" in _photos1180
      and "O_NONBLOCK" in _photos1180
      and "QFileDevice::ReadOwner" in _photos1180
      and "batch1180" in read(
          "apps/glass-photos/tests/storeprivate-batch1180-test.cpp"))

# batch1182 guard
# --- GlassPopupButton Testing1179 (frontend1182): sheet popup
# grammar (not Settings row), checked row starts highlighted
# via openAt initialIndex, Up/auto-repeat/modifier guards,
# _usable gates empty/all-disabled, press-drag-release,
# guarded focus return, label sync, ComboBox AT, null-safe
# items, width cap/RTL/flip, focusRing/disabledGlyph tokens.
# Renumber by landing order vs READY pile, never force.
_pop1182 = read("apps/glass-ui/qml/GlassPopupButton.qml")
check("D846 GlassPopupButton sheet/pk-parity grammar",
      "batch1182" in _pop1182
      and "replaces the four" not in _pop1182
      and "function openAt(x, y, initialIndex)" in read(
          "apps/glass-ui/qml/GlassContextMenu.qml")
      and "Qt.Key_Up" in _pop1182 and "isAutoRepeat" in _pop1182
      and "_usable" in _pop1182 and "_dragRow" in _pop1182
      and "_returnFocus" in _pop1182
      and "Accessible.ComboBox" in _pop1182
      and "Theme.focusRing" in _pop1182
      and "Theme.disabledGlyph" in _pop1182
      and "batch1182" in read(
          "apps/glass-ui/tests/popupbutton-batch1182-test.py"))


# batch1183 guard
# --- Font Book search folds diacritics/punctuation
# (backend batch1183, fontfold1183): batch919 tokenised but
# compared raw, so "sohne"/"lodz"/"aether" and hyphen/
# underscore/plus spellings missed their families. Fold
# both sides (NFD, Latin marks dropped, non-Latin marks
# kept, punctuation = separator); mark/punctuation-only
# queries match nothing. Renumber D847 + glass-fonts
# pkgrel 13 by landing order vs READY pile (D775-D793 +
# D800 claimed, frontend1137 also claims glass-fonts
# pkgrel 13), never force.
_fonts1183 = read("apps/glass-fonts/src/backend.cpp")
check("D847 font search folds diacritics and punctuation",
      "batch1183" in _fonts1183
      and "fontfold1183" in _fonts1183
      and "fontSearchKey" in _fonts1183
      and "NormalizationForm_D" in _fonts1183
      and "batch1183" in read(
          "apps/glass-fonts/tests/fontsearch-test.cpp"))

# batch1185 guard
# --- (renumbered, batch1185) Notes stores owner-only (security
# batch1185): saveList bare QSaveFile landed notes.json (plaintext
# bodies) / folders / smartfolders / tagcolors 0644, loose stores
# stayed loose, short writes unchecked; loadSyncState bare QFile
# readAll() hung the constructor on a planted FIFO. saveList drops
# a planted symlink, checked write+flush, 0600 on temp + after
# commit; sync-state load is fd-judged regular-only bounded.
# Renumber by landing order vs READY pile, never force.
_notes1185 = read("apps/glass-notes/src/backend.cpp")
check("D848 Notes stores owner-only, sync-state bounded load",
      "batch1185" in _notes1185
      and "readBoundedSyncState" in _notes1185
      and "O_NONBLOCK" in _notes1185
      and _notes1185.count("QFileDevice::ReadOwner") >= 3
      and "batch1185" in read(
          "apps/glass-notes/tests/storeprivate-batch1185-test.cpp"))

# batch1187 guard: IconMap generated from manifest, inherited JS
# names unknown, central normalise/RTL/levels, legacy generator gone.
check("D849 IconMap single-source + GlassIcon lookup grammar",
      "hasOwnProperty" in read("apps/glass-ui/qml/GlassIcon.qml")
      and "_normName" in read("apps/glass-ui/qml/GlassIcon.qml")
      and "_rtlMirror" in read("apps/glass-ui/qml/GlassIcon.qml")
      and "GENERATED by assets/system-icons/generate_icon_map.py"
          in read("apps/glass-ui/qml/IconMap.js")
      and not (ROOT / "assets/system-icons/generate_system_icons.py").exists()
      and "batch1187" in read("apps/glass-ui/tests/iconmap-batch1187-test.py"))

# batch1188 guard
# --- Help search punctuation fold (backend1188): batch843
# tokenised on whitespace and compared raw, so "voice-memos" /
# "english-hindi" (en dash) / "qt6-qml" (Qt6/QML) found
# nothing. helpSearchKey folds both sides (case, NFD, Latin
# marks/expansions, punctuation = separator); every-word
# substring semantics unchanged, punctuation-only = no hits.
# Renumber by landing order vs READY pile (D796 frontend1187),
# never force.
_help1188 = read("apps/glass-help/src/backend.cpp")
check("D850 Help search folds punctuation to separators",
      "batch1188" in _help1188
      and "helpSearchKey" in _help1188
      and "NormalizationForm_D" in _help1188
      and "helpfold1188" in read(
          "apps/glass-help/tests/search-test.cpp"))

# batch1190 guard
# --- Music stores private (security batch1190): favourites.json
# (favourited track paths) + playlists.json (playlist names +
# track paths) saved via bare QSaveFile landed 0644, loose
# stores stayed loose, commit wrote through a planted symlink,
# and loadList's bare QFile readAll() hung the constructor on a
# planted FIFO / streamed an oversize store whole.
# readBoundedStore judges the opened fd (regular only, 32 MiB
# cap); saveList drops a planted symlink, checked write+flush,
# 0600 on the open temp and after commit. Renumber by landing
# order vs READY pile, never force.
_music1190 = read("apps/glass-music/src/backend.cpp")
check("D851 Music stores owner-only, bounded load",
      "readBoundedStore" in _music1190
      and "O_NONBLOCK" in _music1190
      and "batch1190" in _music1190
      and "batch1190" in read(
          "apps/glass-music/tests/storeprivate-batch1190-test.cpp"))


# batch1192 guard
# --- SettingsRow whole surface (frontend batch1192, Testing
# batch1189 F1-F10): AT stamps only the primary activatable
# control with tracked clear/restore (value Text unstamped,
# segmented/slider description bindings preserved), whole-row
# click cycles segmented and never focus-steals value rows,
# arrows walk the pane across section cards with modifiers
# unhijacked, press wash + release re-arm + double-fire guard,
# right/middle fall through, wheel only to a scrollable
# Flickable, PlainText/trim, stack on remaining width, RTL
# inset/order, disabled detail legible, derived last + unhook
# + focus relinquish on hide. Renumber D852 + glass-ui pkgrel
# by landing order vs READY pile (D800 claimed elsewhere,
# glass-ui 100 multiply claimed), never force.
_sr1192 = read("apps/glass-ui/qml/SettingsRow.qml")
check("D852 SettingsRow AT/primary/arrow/press/wheel grammar",
      "batch1192" in _sr1192
      and "_isActivatable" in _sr1192 and "_cycleSegmented" in _sr1192
      and "_stampedName" in _sr1192 and "_ownsDescription" in _sr1192
      and "_paneScope" in _sr1192 and "Qt.ControlModifier" in _sr1192
      and "acceptedButtons: Qt.LeftButton" in _sr1192
      and "_lastActivate" in _sr1192 and "_canScroll" in _sr1192
      and _sr1192.count("textFormat: Text.PlainText") >= 2
      and "_textWUnstacked" in _sr1192 and "_derivedLast" in _sr1192
      and "_relinquishFocus" in _sr1192 and "disconnect" in _sr1192
      and "batch1192" in read(
          "apps/glass-ui/tests/settingsrow-batch1192-test.py"))


# batch1193 guard
# --- Books search every-word + punctuation fold (backend1193):
# batch894 folded diacritics but matched the whole query as one
# substring, so "zoe cafe" / "sao-paulo" / "cafe,zoe" found
# nothing. bookSearchKey folds punctuation to separators and
# search requires every folded word in the folded title;
# punctuation/marks-only query = no hits, empty = all.
# Renumber by landing order vs READY pile (D800 taken), never force.
_books1193 = read("apps/glass-books/src/backend.cpp")
check("D853 Books search matches every folded word",
      "batch1193" in _books1193
      and "bookSearchKey(query).split" in _books1193
      and "isLetterOrNumber" in _books1193
      and "booksfold1193" in read(
          "apps/glass-books/tests/searchfold-test.cpp"))

# batch1195 guard
# --- Text snapshots private (security batch1195):
# recovery.json holds full unsaved document text, session.json
# open paths/cursors; bare QSaveFile landed 0644, loose stayed
# loose, commit wrote through a planted symlink. Load bounded
# batch461; save now writePrivateSnapshot (drop symlink,
# checked write+flush, 0600 temp+after commit). Renumber D854
# + glass-text pkgrel 45 by landing order vs READY pile
# (D800 taken), never force.
_text1195 = read("apps/glass-text/src/backend.cpp")
check("D854 Text recovery/session snapshots owner-only",
      "writePrivateSnapshot" in _text1195
      and "batch1195" in _text1195
      and "if (!GlassPrivateStore::prepareSave(path)) return false" in _text1195
      and "S_ISLNK(st.st_mode)" in read("common/glassprivatestore.h")
      and "S_ISFIFO(st.st_mode)" in read("common/glassprivatestore.h")
      and "return QFile::remove(path);" in read("common/glassprivatestore.h")
      and _text1195.count("writePrivateSnapshot(path, bytes)") == 2
      and "batch1195" in read(
          "apps/glass-text/tests/snapshotprivate-batch1195-test.cpp"))


# batch1197 guard
# --- GlassGroup whole surface (frontend batch1197, Testing
# batch1194 F1-F10): pill owns its rect (all-buttons swallow
# under the Row + disabled overlay), Theme.capsule fill both
# modes over GlassSlab (no white-on-white light bypass),
# empty group collapses, AT grouping + arrow walk, vertical
# wheel only, tallest-child height, hover/all-disabled wash,
# RTL mirrors once, dead color/radius/specular removed.
# Renumber D855 + glass-ui pkgrel by landing order vs READY
# pile, never force.
_grp1197 = read("apps/glass-ui/qml/GlassGroup.qml")
check("D855 GlassGroup swallow/glass/empty/AT/RTL grammar",
      "batch1197" in _grp1197
      and "acceptedButtons: Qt.AllButtons" in _grp1197
      and "GlassSlab" in _grp1197
      and "0.52 + Theme.glassAlpha" not in _grp1197
      and "_hasContent" in _grp1197
      and "Accessible.role: Accessible.Grouping" in _grp1197
      and "property bool enabled: true" in _grp1197
      and "property alias color" not in _grp1197
      and "Theme.specular" not in _grp1197
      and "batch1197" in read(
          "apps/glass-ui/tests/glassgroup-batch1197-test.py"))

# Backend batch1198: bare cell-reference aggregate arguments follow
# range semantics (empty/label ignored, COUNTA counts non-empty),
# not expression semantics (empty counted as 0, label #VALUE).
# Renumber by landing order vs READY pile (D856 claimed), never force.
_sheet1198 = read("apps/glass-spreadsheet/src/backend.cpp")
check("D856 Spreadsheet bare-ref aggregate args use range semantics",
      "batch1198" in _sheet1198
      and "bare cell" in _sheet1198
      and "batch1198" in read(
          "apps/glass-spreadsheet/tests/scalaragg-test.cpp"))

# batch1200 guard
# --- Podcasts store private (security batch1200):
# subscriptions.json holds tokenized private feed URLs;
# batch381 bounded the load but save() was bare QFile
# WriteOnly (0644, symlink written through, FIFO blocked).
# writePrivateSubscriptions: symlink dropped, QSaveFile
# atomic rename replaces FIFO, checked write+flush, 0600
# temp+after commit. Renumber D857 + glass-podcasts pkgrel
# 14 by landing order vs READY pile, never force.
_pod1200 = read("apps/glass-podcasts/src/backend.cpp")
check("D857 Podcasts subscriptions store owner-only",
      "writePrivateSubscriptions" in _pod1200
      and "batch1200" in _pod1200
      and "batch1200" in read(
          "apps/glass-podcasts/tests/storeprivate-batch1200-test.cpp"))

# Dec 27 gen731.1 landing guards
_main858 = read("shell/src/main.cpp")
# Gen743: exit exists only at black-stall stage 2
# (240 s frame age, proof+reconfigure+cycle unanswered;
# overlay/locked/fullscreen return before the branch),
# so never under overlays still holds.
check("D858 present-watch never exits under overlays",
      "engine.singletonInstance" not in _main858
      and "presentWatchShellState" in _main858
      and "present-watch restarting shell" not in _main858
      and "noneExposedStalls=" in _main858
      and "overlay=" in _main858
      and "blackStage == 2" in _main858
      and "present-watch exits only at black-stall stage 2"
          in read("shell/tests/overlay-present-watch-test.py"))
check("D859 toolbar tile-button reserve (Calculator garble)",
      "RESERVE CONTRACT" in read(
          "apps/glass-ui/qml/GlassWindow.qml")
      and "tile-reserve" in read(
          "apps/glass-ui/tests/"
          "toolbar-tile-reserve-guard-test.py"))

check("D860 sidebar vibrancy blur-behind shared layer",
      "enableBlurBehind" in read("apps/glass-ui/src/glassblur.cpp")
      and "GlassBlur.apply" in read("apps/glass-ui/qml/GlassWindow.qml")
      and "glassSheenTop" not in read("apps/glass-ui/qml/GlassSidebar.qml")
      and "Sidebar vibrancy" in read(
          "apps/glass-ui/tests/sidebar-vibrancy-test.py"))

check("D861 mouse/input compositor stand-down (gen736)",
      "magiclampEnabled" in read(
          "profile/airootfs/usr/local/bin/glass-session")
      and "vmRenderer" in read(
          "apps/glass-ui/src/glassblur.cpp")
      and "presentReconfigureDueBackoff" in read(
          "shell/src/paneldata.h")
      and "overlayName=" in read("shell/src/main.cpp")
      and "mouse-input-gen736" in read(
          "shell/tests/mouse-input-gen736-test.py")
      # Dec 30 mouse P0: VM software cursor (vmwgfx HW
      # cursor always fails, KDE 478301) + no triple
      # buffer queue + shakecursor stand-down.
      and "KWIN_FORCE_SW_CURSOR=1" in read(
          "profile/airootfs/usr/local/bin/glass-session")
      and "KWIN_DRM_DISABLE_TRIPLE_BUFFERING=1" in read(
          "profile/airootfs/usr/local/bin/glass-session")
      and "shakecursorEnabled" in read(
          "profile/airootfs/usr/local/bin/glass-session"))

# Gen737.1 greeter regression: QPainter compositing (the
# KWIN_COMPOSE Q value) set unconditionally at every
# greeter site + session no-3D path is refused by KWin
# 6.8.4 on DRM and segfaults -- greeter never paints,
# VMware included. Pin absence at every site, the env -u
# scrub at greeter sites, and the session inherited-Q
# scrub; effect stand-down/scheduler stay (D861 above).
_bad_compose = "KWIN_COMPOSE" + "=Q"
_greeter_sites = [
    "shell/data/sddm/conf.d/zz-vision-greeter.conf",
    "profile/airootfs/etc/sddm.conf.d/glass.conf",
    "apps/glass-installer/src/backend.cpp",
    "apps/glass-installer/src/safety.h",
    "shell/data/systemd/glass-greeter-watchdog",
]
check("D862 no QPainter compose, greeter+session (gen737)",
      all(_bad_compose not in read(f)
          and "-u KWIN_COMPOSE" in read(f)
          for f in _greeter_sites)
      and _bad_compose not in read(
          "profile/airootfs/usr/local/bin/glass-session")
      and "unset KWIN_COMPOSE" in read(
          "profile/airootfs/usr/local/bin/glass-session"))

print(f"\n{len(failures)} failure(s)" if failures else "\nall guards pass")
sys.exit(1 if failures else 0)
