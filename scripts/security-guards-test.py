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
    if "locked = false" in qml.read_text():
        unlocks.append(qml.name)
# D106: Main.qml invisible-lock watchdog is the ONE other
# unlock -- only when no lock surface presented in 8s, logged.
# Pin its exact shape so no other Main unlock can hide here.
_main_m1 = read("shell/qml/Main.qml")
check("M1 only LockScreen (PAM success) unlocks",
      sorted(unlocks) == ["LockScreen.qml", "Main.qml"]
      and _main_m1.count("locked = false") == 1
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
      and "onContentHeightChanged: scrollToEnd()" in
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
      len(_targets) == 47 and "systemd-boot" not in _targets
      and "grub" in _targets and "efibootmgr" in _targets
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
      "waitForStarted(3000)" in fonts_be
      and "fc-list could not start" in fonts_be
      and "p.kill();" in fonts_be
      and "p.exitStatus() != QProcess::NormalExit" in fonts_be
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
      "CompositorCommand=/usr/bin/kwin_wayland "
          in read("profile/airootfs/etc/sddm.conf.d/glass.conf")
      and "\nCompositorCommand=kwin_wayland"
          not in read("profile/airootfs/etc/sddm.conf.d/glass.conf")
      and "CompositorCommand=/usr/bin/kwin_wayland "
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
# refused pre-erase, no quiet, console-mode keep, generic
# initramfs, MBR/partition-type verification before Done.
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
      and "console-mode keep" in _inst97
      and "console-mode max" not in _inst97
      and "rw quiet" not in _inst97 and "rw quiet" not in _safe97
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
check("D105 greeter watchdog v3 tty stand-down, no X11 stage",
      "OnUnitActiveSec=5s" in read(
          "shell/data/systemd/glass-greeter-watchdog.timer")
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
      and all("visible: open" in read(f)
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
      and "visible: root.bannerMode" not in _notif113)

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
      and "color: toggle.enabled ? \"white\" : Theme.disabledCapsule"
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
      and "activeFocusOnTab: root._live" in _ib357
      and "Accessible.focusable: root._live" in _ib357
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
      and 'if (systemDialogAction !== "") return false' in _ss372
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
      "readBoundedStoreFile(tombstonesFile())" in _photo451
      and "readBoundedStoreFile(userLocationsFile())" in _photo451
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
      and _pw463.count("unlinkSymlink(") == 3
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
      "bool homeState = false, hostState = false" in _perm548
      and "return homeState || hostState" in _perm548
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

print(f"\n{len(failures)} failure(s)" if failures else "\nall guards pass")
sys.exit(1 if failures else 0)
