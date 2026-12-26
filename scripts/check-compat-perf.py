#!/usr/bin/env python3
"""Compat perf guards (Dec 23 2026, lane C foreign-window perf).

Root fix under test: on VM/software-GL drivers glass-session
disables the backdrop effect trio (stock blur, glass, contrast)
in the user kwinrc BEFORE KWin starts. The glass effect stood
itself down on llvmpipe/vmwgfx, but stock blur/contrast never
did: their BackgroundEffectItem repaint expansion recaptured+
blurred behind the Aurorae titlebar mask on every foreign-
window drag frame and kept kwin_wayland at 101-108% CPU idle
in QEMU (gen665). Real GPUs keep /etc/xdg defaults untouched.

Behavioural: extract glass_vm_effects_off from glass-session
and run it against fake DRM dirs + temp HOMEs. Structural:
the settle-stop / write-on-change perf guards elsewhere stay.
"""
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
PASS = 0
FAIL = []


def check(name, cond):
    global PASS
    if cond:
        PASS += 1
    else:
        FAIL.append(name)
        print(f"FAIL: {name}")


def read(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8") as f:
        return f.read()


session = read("profile/airootfs/usr/local/bin/glass-session")
m = re.search(r"^glass_vm_effects_off\(\) \{.*?^\}", session, re.S | re.M)
check("session defines glass_vm_effects_off", m is not None)
fn = m.group(0) if m else ""
check("session calls glass_vm_effects_off", "\nglass_vm_effects_off\n" in session)
check("effects-off runs before KWin exec",
      session.index("glass_vm_effects_off\n")
      < session.index('exec_kwin "$SUPERVISOR_BIN"'))
for key in ("blurEnabled", "glassEnabled", "contrastEnabled"):
    check(f"disables {key}", key in fn)
for drv in ("vmwgfx", "bochs-drm", "virtio-pci", "simpledrm",
            "vboxvideo", "qxl", "cirrus"):
    check(f"VM driver {drv} covered", drv in fn)
check("opt-out GLASS_VM_EFFECTS=1", "GLASS_VM_EFFECTS" in fn)
# security batch581: opt-out is harness-only, scrubbed in
# production; Canvas force in shell is harness-only too.
check("vm-effects opt-out harness-gated (batch581)",
      "GLASS_SESSION_TEST_HARNESS" in fn.split("GLASS_VM_EFFECTS")[0][-200:]
      and "unset GLASS_VM_EFFECTS GLASS_CANVAS_BACKDROP" in session)
_main581 = read("shell/src/main.cpp")
_prefs581 = read("shell/src/shellprefs.h")
check("canvas backdrop force harness-gated (batch581)",
      "GLASS_SHELL_TEST_HARNESS" in _main581
      and "GLASS_SHELL_TEST_HARNESS" in _prefs581)
check("drm override gated on test harness",
      "GLASS_SESSION_TEST_HARNESS" in fn and "GLASS_DRM_DIR" in fn)
check("atomic tmp+mv kwinrc write", "mktemp" in fn and "mv -f" in fn)
check("idempotent cmp before mv", "cmp -s" in fn)


def run_fn(driver=None, kwinrc=None, extra_env=None, xdg=True):
    """Run the extracted function; return resulting kwinrc text or None."""
    with tempfile.TemporaryDirectory() as td:
        home = os.path.join(td, "home")
        cfg = os.path.join(home, ".config")
        os.makedirs(cfg)
        if kwinrc is not None:
            with open(os.path.join(cfg, "kwinrc"), "w") as f:
                f.write(kwinrc)
        drm = os.path.join(td, "drm")
        if driver is not None:
            dev = os.path.join(drm, "card0", "device")
            os.makedirs(dev)
            os.symlink(f"/sys/bus/pci/drivers/{driver}",
                       os.path.join(dev, "driver"))
        else:
            os.makedirs(drm)
        env = dict(os.environ, HOME=home,
                   GLASS_SESSION_TEST_HARNESS="1", GLASS_DRM_DIR=drm)
        if xdg:
            env["XDG_CONFIG_HOME"] = cfg
        else:
            env.pop("XDG_CONFIG_HOME", None)
        if extra_env:
            for k, v in extra_env.items():
                if v is None:
                    env.pop(k, None)
                else:
                    env[k] = v
        script = fn + "\nglass_vm_effects_off\n"
        r = subprocess.run(["bash", "-c", script], env=env,
                           capture_output=True, text=True, timeout=30)
        check(f"fn rc=0 driver={driver}", r.returncode == 0)
        path = os.path.join(cfg, "kwinrc")
        if not os.path.exists(path):
            return None
        with open(path) as f:
            return f.read()


TRIO_OFF = ("blurEnabled=false", "glassEnabled=false",
            "contrastEnabled=false")

# VM driver, existing kwinrc with other sections/keys: preserved.
out = run_fn("bochs-drm",
             "[Windows]\nBorderlessMaximizedWindows=false\n"
             "[Plugins]\nblurEnabled=true\nzoomEnabled=true\n"
             "[Effect-glass]\nTintScale=1.0\n")
for line in TRIO_OFF:
    check(f"bochs: {line}", line in out)
check("bochs: zoom preserved", "zoomEnabled=true" in out)
check("bochs: Windows preserved",
      "BorderlessMaximizedWindows=false" in out)
check("bochs: Effect-glass preserved", "TintScale=1.0" in out)
check("bochs: no blurEnabled=true left", "blurEnabled=true" not in out)
check("bochs: trio inside [Plugins]",
      out.index("[Plugins]") < out.index("glassEnabled=false")
      < out.index("[Effect-glass]"))

# Every VM driver triggers; real GPU / no card does not.
for drv in ("vmwgfx", "virtio-pci", "simpledrm", "vboxvideo",
            "qxl", "cirrus"):
    out = run_fn(drv, "[Plugins]\nblurEnabled=true\n")
    check(f"{drv}: blur off", "blurEnabled=false" in out)
out = run_fn("i915", "[Plugins]\nblurEnabled=true\n")
check("i915: untouched", out == "[Plugins]\nblurEnabled=true\n")
out = run_fn("amdgpu", "[Plugins]\nblurEnabled=true\n")
check("amdgpu: untouched", "blurEnabled=true" in out)
out = run_fn(None, "[Plugins]\nblurEnabled=true\n")
check("no card: untouched", "blurEnabled=true" in out)

# Opt-out wins even on VM driver (harness opt-in, run_fn
# sets GLASS_SESSION_TEST_HARNESS=1).
out = run_fn("vmwgfx", "[Plugins]\nblurEnabled=true\n",
             {"GLASS_VM_EFFECTS": "1"})
check("opt-out: untouched", "blurEnabled=true" in out)

# Leaked opt-out WITHOUT harness (security batch581):
# software-GL path must still disable the trio.
out = run_fn("i915", "[Plugins]\nblurEnabled=true\n",
             {"LIBGL_ALWAYS_SOFTWARE": "1",
              "GLASS_VM_EFFECTS": "1",
              "GLASS_SESSION_TEST_HARNESS": None,
              "GLASS_DRM_DIR": None})
check("leaked opt-out ignored without harness (batch581)",
      "blurEnabled=false" in out)

# Software GL forced by env behind a real-GPU driver name:
# same stand-down (window-move crash audit Dec 23).
out = run_fn("i915", "[Plugins]\nblurEnabled=true\n",
             {"LIBGL_ALWAYS_SOFTWARE": "1"})
check("i915+LIBGL_ALWAYS_SOFTWARE: blur off",
      "blurEnabled=false" in out)
out = run_fn("amdgpu", "[Plugins]\nblurEnabled=true\n",
             {"QT_QUICK_BACKEND": "software"})
check("amdgpu+QT_QUICK_BACKEND=software: blur off",
      "blurEnabled=false" in out)
out = run_fn("i915", "[Plugins]\nblurEnabled=true\n",
             {"LIBGL_ALWAYS_SOFTWARE": "1",
              "GLASS_VM_EFFECTS": "1"})
check("software env + opt-out: untouched",
      "blurEnabled=true" in out)

# No kwinrc at all on VM: created with trio off.
out = run_fn("bochs-drm", None)
check("create: [Plugins] present", "[Plugins]" in out)
for line in TRIO_OFF:
    check(f"create: {line}", line in out)

# kwinrc without [Plugins]: section appended, content kept.
out = run_fn("qxl", "[Windows]\nFoo=bar\n")
check("append: Foo kept", "Foo=bar" in out)
check("append: trio off", all(x in out for x in TRIO_OFF))

# [Plugins] is last section: keys land inside it.
out = run_fn("cirrus", "[Windows]\nFoo=bar\n[Plugins]\nzoomEnabled=true\n")
check("last-section: trio after [Plugins]",
      out.index("[Plugins]") < out.index("blurEnabled=false"))
check("last-section: zoom kept", "zoomEnabled=true" in out)

# Duplicate keys: every occurrence forced false.
out = run_fn("bochs-drm",
             "[Plugins]\nblurEnabled=true\nblurEnabled=true\n")
check("dup: no true left", "blurEnabled=true" not in out)
check("dup: false present", "blurEnabled=false" in out)

# XDG_CONFIG_HOME unset: falls back to ~/.config.
out = run_fn("vmwgfx", "[Plugins]\nblurEnabled=true\n", xdg=False)
check("no-xdg: blur off in ~/.config", "blurEnabled=false" in out)

# Idempotent: second run byte-identical.
once = run_fn("bochs-drm", "[Plugins]\nblurEnabled=true\n")
twice = run_fn("bochs-drm", once)
check("idempotent", once == twice)

# /etc/xdg defaults stay real-GPU-correct (blur floor + glass on);
# the VM override is user-config only.
kwinrc = read("profile/airootfs/etc/xdg/kwinrc")
check("xdg kwinrc glass on (real GPU)", "glassEnabled=true" in kwinrc)
check("xdg kwinrc blur on (real GPU)", "blurEnabled=true" in kwinrc)
check("xdg kwinrc documents VM override",
      "glass-session" in kwinrc and "VM" in kwinrc)

# Existing perf guards this lane relies on must not regress:
# effect VM stand-down + damage-gated expansion, backdrop
# settle-stop, rect write-on-change, rect timer unchanged-stop.
effect = read("effects/kwin-glass/src/glasseffect.cpp")
check("effect VM stand-down in isActive", "m_vmRenderer" in effect)
check("effect expansion damage-gated",
      "data.paint.intersects(expanded)" in effect)
check("effect heartbeat throttled 1s", "nowMs - lastMs >= 1000" in effect)
backdrop = read("shell/qml/GlassBackdrop.qml")
check("backdrop canvas off on software glass",
      "softwareGlass()" in backdrop)
check("backdrop plate timer settle-stops",
      "_plateSettleTicks >= 20" in backdrop)
prefs = read("shell/src/shellprefs.h")
check("rect publish write-on-change", "m_lastRectJson" in prefs)
for qml in ("Dock", "MenuBar", "BannerToasts", "StageStrip"):
    src = read(f"shell/qml/{qml}.qml")
    check(f"{qml} rect timer unchanged-stop",
          "_rectUnchanged >= 2" in src)

print(f"compat-perf: {PASS} passed, {len(FAIL)} failed")
sys.exit(1 if FAIL else 0)
