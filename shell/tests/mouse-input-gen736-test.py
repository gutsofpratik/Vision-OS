#!/usr/bin/env python3
"""mouse-input-gen736: Mouse/input+compositor P0 (gen736 gate FAIL, Dec 27).

Gate evidence: KWin main thread hanging every ~2 s,
cursor byte-identical/stale, shell PID changed in click
storm, black overlays/apps, ageMs hundreds, reconfigs=6
no paint. Roots pinned here:
- session VM stand-down covered only blur/glass/contrast;
  magiclamp/scale/fade + KWin-default animation effects
  still animated window textures on llvmpipe/vmwgfx.
- no-3D drivers (bochs/simpledrm/qxl/cirrus/vboxvideo)
  composited shm client buffers through llvmpipe GL on
  KWin's input/cursor main thread. (Gen737.1 tried
  QPainter compositing for this; KWin 6.8.4 refuses it
  on DRM and segfaults -- scrubbed everywhere now, GL
  compositing + effect stand-down is the mitigation.)
- greeter KWin (sddm user) never got the session
  stand-down: /etc/xdg GL effects on llvmpipe.
- sidebar blur-behind had no VM gate and no dedupe.
- backdrop scheduler 16 ms tick saturated the shell GUI
  thread when one composite >>16 ms; VM rim strips 2 px.
- present/panel reconfigure retries fed a hung KWin
  forever (backoff after 2 unanswered).
- greeter watchdog D-Bus stand-down proof burned
  6-10 CPU-s per 5 s tick while logged in (heartbeat
  fast path now).
Behavioural where cheap: session function + watchdog
script run against fake DRM/stubs; rest structural.
"""
import os
import pathlib
import re
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []
n = 0


def check(name, cond):
    global n
    n += 1
    if not cond:
        fails.append(name)
        print("FAIL", name)


def read(rel):
    return (ROOT / rel).read_text()


session = read("profile/airootfs/usr/local/bin/glass-session")
m = re.search(r"^glass_vm_effects_off\(\) \{.*?^\}", session,
              re.S | re.M)
check("session fn present", m is not None)
fn = m.group(0) if m else ""
KEYS = ("blurEnabled", "glassEnabled", "contrastEnabled",
        "magiclampEnabled", "scaleEnabled", "fadeEnabled",
        "fadingpopupsEnabled", "slidingpopupsEnabled",
        "translucencyEnabled", "wobblywindowsEnabled",
        "minimizeanimationEnabled", "sheetEnabled",
        "glideEnabled")
for k in KEYS:
    check(f"stand-down covers {k}", k in fn)
BAD_COMPOSE = "KWIN_COMPOSE" + "=Q"
check("no QPainter compose anywhere in session",
      BAD_COMPOSE not in session)
check("inherited Q compose scrubbed",
      '[[ "${KWIN_COMPOSE:-}" == "Q" ]]' in fn
      and "unset KWIN_COMPOSE" in fn)
check("marker restore on real GPU",
      ".glass-vm-effects-off" in fn)


def run_fn(driver, kwinrc, marker=False, extra=None):
    with tempfile.TemporaryDirectory() as td:
        home = pathlib.Path(td, "home")
        cfg = home / ".config"
        cfg.mkdir(parents=True)
        if kwinrc is not None:
            (cfg / "kwinrc").write_text(kwinrc)
        if marker:
            (cfg / ".glass-vm-effects-off").write_text("vm\n")
        drm = pathlib.Path(td, "drm")
        if driver:
            dev = drm / "card0" / "device"
            dev.mkdir(parents=True)
            os.symlink(f"/sys/bus/pci/drivers/{driver}",
                       dev / "driver")
        else:
            drm.mkdir()
        env = dict(os.environ, HOME=str(home),
                   XDG_CONFIG_HOME=str(cfg),
                   GLASS_SESSION_TEST_HARNESS="1",
                   GLASS_DRM_DIR=str(drm))
        env.pop("KWIN_COMPOSE", None)
        env.pop("LIBGL_ALWAYS_SOFTWARE", None)
        env.pop("QT_QUICK_BACKEND", None)
        env.pop("GLASS_VM_EFFECTS", None)
        env.pop("KWIN_FORCE_SW_CURSOR", None)
        env.pop("KWIN_DRM_DISABLE_TRIPLE_BUFFERING", None)
        if extra:
            env.update(extra)
        script = (fn + '\nglass_vm_effects_off\n'
                  'echo "COMPOSE=${KWIN_COMPOSE:-}"\n'
                  'echo "SWCURSOR=${KWIN_FORCE_SW_CURSOR:-}"\n'
                  'echo "NOTRIPLE="'
                  '"${KWIN_DRM_DISABLE_TRIPLE_BUFFERING:-}"\n')
        r = subprocess.run(["bash", "-c", script], env=env,
                           capture_output=True, text=True,
                           timeout=30)
        out = (cfg / "kwinrc").read_text() \
            if (cfg / "kwinrc").exists() else ""
        return r, out, (cfg / ".glass-vm-effects-off").exists()


r, out, marker = run_fn("bochs-drm",
                        "[Plugins]\nblurEnabled=true\n"
                        "magiclampEnabled=true\n"
                        "zoomEnabled=true\n")
check("bochs rc", r.returncode == 0)
for k in KEYS:
    check(f"bochs {k}=false", f"{k}=false" in out)
check("bochs zoom preserved", "zoomEnabled=true" in out)
check("bochs keeps GL compositing (gen737)",
      "COMPOSE=Q" not in r.stdout
      and "GL compositing kept" in r.stdout)
r, out, _ = run_fn("bochs-drm", "[Plugins]\nblurEnabled=true\n",
                   extra={"KWIN_COMPOSE": "Q"})
check("bochs inherited Q scrubbed", "COMPOSE=Q" not in r.stdout
      and "scrubbed" in r.stdout)
r, out, _ = run_fn("bochs-drm", "[Plugins]\nblurEnabled=true\n",
                   extra={"KWIN_COMPOSE": "O"})
check("user non-Q compose wins", "COMPOSE=O" in r.stdout)
check("bochs marker written", marker)

r, out, _ = run_fn("vmwgfx", "[Plugins]\nblurEnabled=true\n")
check("vmwgfx effects off", "magiclampEnabled=false" in out)
check("vmwgfx keeps GL compositing (SVGA3D)",
      "COMPOSE=\n" in r.stdout or r.stdout.endswith("COMPOSE=\n"))
# Dec 30 mouse P0: vmwgfx HW cursor always fails (KDE
# 478301), bochs has no cursor plane; force the software
# fallback directly, drop the triple-buffer queue, and
# stand shakecursor down. Real GPU untouched (below).
check("vmwgfx software cursor forced",
      "SWCURSOR=1" in r.stdout)
check("vmwgfx triple buffering off", "NOTRIPLE=1" in r.stdout)
check("vmwgfx shakecursor off",
      "shakecursorEnabled=false" in out)
r, out, _ = run_fn("bochs-drm", "[Plugins]\nblurEnabled=true\n")
check("bochs software cursor forced", "SWCURSOR=1" in r.stdout)
check("bochs triple buffering off", "NOTRIPLE=1" in r.stdout)
check("bochs shakecursor off", "shakecursorEnabled=false" in out)
r, out, _ = run_fn("vmwgfx", "[Plugins]\nblurEnabled=true\n",
                   extra={"KWIN_FORCE_SW_CURSOR": "0",
                          "KWIN_DRM_DISABLE_TRIPLE_BUFFERING": "0"})
check("user cursor/triple values win",
      "SWCURSOR=0" in r.stdout and "NOTRIPLE=0" in r.stdout)

r, out, _ = run_fn("i915", "[Plugins]\nblurEnabled=true\n")
check("i915 untouched", out == "[Plugins]\nblurEnabled=true\n")
check("i915 no QPainter", "COMPOSE=Q" not in r.stdout)
check("i915 cursor/triple untouched (working HW path)",
      "SWCURSOR=\n" in r.stdout and "NOTRIPLE=\n" in r.stdout)
r, out, _ = run_fn("i915", "[Plugins]\nblurEnabled=true\n",
                   extra={"KWIN_COMPOSE": "Q"})
check("i915 inherited Q scrubbed too",
      "COMPOSE=Q" not in r.stdout and "scrubbed" in r.stdout)

# Disk moved VM -> real GPU: our false lines removed,
# user true lines kept, marker cleared.
r, out, marker = run_fn(
    "i915",
    "[Plugins]\nblurEnabled=false\nglassEnabled=false\n"
    "magiclampEnabled=false\nzoomEnabled=true\n",
    marker=True)
check("restore drops vm falses",
      "blurEnabled=false" not in out
      and "magiclampEnabled=false" not in out)
check("restore keeps user keys", "zoomEnabled=true" in out)
check("restore clears marker", not marker)

# Greeter: every CompositorCommand site scrubs compose
# (gen737 segfault) + absolute kwin.
for rel in ("shell/data/sddm/conf.d/zz-vision-greeter.conf",
            "profile/airootfs/etc/sddm.conf.d/glass.conf",
            "apps/glass-installer/src/backend.cpp",
            "apps/glass-installer/src/safety.h",
            "shell/data/systemd/glass-greeter-watchdog"):
    check(f"greeter compose scrubbed {rel}",
          BAD_COMPOSE not in read(rel)
          and "-u KWIN_COMPOSE" in read(rel)
          and "/usr/bin/kwin_wayland" in read(rel))
check("greeter client software backend",
      "QT_QUICK_BACKEND=software" in read(
          "shell/data/sddm/conf.d/zz-vision-greeter.conf"))

# Sidebar blur-behind VM gate + dedupe.
blur = read("apps/glass-ui/src/glassblur.cpp")
check("blur VM gate", "vmRenderer()" in blur
      and "vmwgfx" in blur and "bochs-drm" in blur)
check("blur dedupe", "applied.value(win) == region" in blur)

# Scheduler / rim cost on VM.
check("scheduler VM tick 120ms",
      "softwareGlass ? 120 : 16" in read("shell/qml/Theme.qml"))
check("VM rim strips 4px",
      "root.vmCheap ? 4 : 2" in read(
          "shell/qml/GlassBackdrop.qml"))

# Reconfigure backoff + overlay naming.
check("present backoff fn",
      "presentReconfigureDueBackoff" in read(
          "shell/src/paneldata.h")
      and "kPresentReconfigureBackoffMs = 300000" in read(
          "shell/src/paneldata.h"))
main = read("shell/src/main.cpp")
check("main uses backoff + resets on swap",
      "presentReconfigureDueBackoff" in main
      and "unansweredReconfigs = 0" in main)
check("present overlayName", "overlayName=" in main)
check("panel reconfigure backoff",
      "_panelReconfigCount" in read("shell/qml/Main.qml")
      and "tries >= 2 ? 300000 : 20000" in read(
          "shell/qml/Main.qml"))

# Watchdog heartbeat fast path: fresh heartbeat + live
# pid exits before any systemctl/loginctl D-Bus call;
# stale heartbeat falls through to the full proof.
wd = read("shell/data/systemd/glass-greeter-watchdog")
check("watchdog heartbeat fast path",
      "glass-shell.heartbeat" in wd
      and "GLASS_WD_HEARTBEAT" in wd)
STUBS = {
    "systemctl": "#!/bin/sh\necho \"systemctl $*\" >> \"$CALLS\"\n"
                 "[ \"$1\" = is-active ]\n",
    "loginctl": "#!/bin/sh\necho \"loginctl $*\" >> \"$CALLS\"\n"
                "exit 0\n",
    "pgrep": "#!/bin/sh\nexit 1\n",
    "journalctl": "#!/bin/sh\nexit 0\n",
    "logger": "#!/bin/sh\nexit 0\n",
    "chvt": "#!/bin/sh\nexit 0\n",
    "sleep": "#!/bin/sh\nexit 0\n",
}


def run_wd(epoch):
    with tempfile.TemporaryDirectory() as td:
        d = pathlib.Path(td)
        bindir = d / "bin"
        bindir.mkdir()
        for name, body in STUBS.items():
            f = bindir / name
            f.write_text(body)
            f.chmod(0o755)
        state = d / "state"
        state.mkdir()
        calls = d / "calls"
        calls.write_text("")
        hb = d / "glass-shell.heartbeat"
        hb.write_text(f"{os.getpid()} {epoch} 1 3\n")
        env = dict(os.environ,
                   PATH=f"{bindir}:/usr/bin:/bin",
                   CALLS=str(calls),
                   GLASS_WD_STATE=str(state),
                   GLASS_WD_CONF=str(d / "zzzz.conf"),
                   GLASS_WD_TTY=str(d / "tty1"),
                   GLASS_WD_LOG=str(d / "wd.log"),
                   GLASS_WD_TEST_HARNESS="1",
                   GLASS_WD_NOW="1000",
                   GLASS_WD_SDDM_AGE_SEC="10",
                   GLASS_WD_HEARTBEAT=str(hb))
        r = subprocess.run(
            ["/bin/sh", str(ROOT /
             "shell/data/systemd/glass-greeter-watchdog")],
            env=env, capture_output=True, text=True,
            timeout=30)
        return r, calls.read_text()


r, calls = run_wd(995)
check("fresh heartbeat: no D-Bus stand-down proof",
      r.returncode == 0 and calls == "")
r, calls = run_wd(100)
check("stale heartbeat: full proof runs",
      "systemctl" in calls)

print(f"{n} checks, {len(fails)} failure(s)")
sys.exit(1 if fails else 0)
