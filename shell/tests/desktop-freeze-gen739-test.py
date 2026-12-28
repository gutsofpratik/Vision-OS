#!/usr/bin/env python3
"""Desktop-freeze root gen739 gate FAIL harness.

Gate: CC/Spotlight paint lagged (Canvas-off worked), but
desktop cursor frozen centre, storm blacks by click 10,
ageMs 173s exposed=0, 10 apps black no sidebar, login
bounce. Remaining CPU/GUI competitors profiled + fixed:
watchdog D-Bus burn, GlassSlab ShaderEffect+live SES on
software, wallpaper gradient+smooth full-screen repaint,
glass-rect publishes to a disabled effect, synchronized
60 s probe storm. Timing: watchdog file-proof tick spawns
no systemctl/loginctl; stubbed D-Bus tick spawns both.
"""
import os, pathlib, subprocess, tempfile, time

ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []; n = 0
def check(name, cond):
    global n; n += 1
    if not cond: fails.append(name); print("FAIL", name)

wd = (ROOT / "shell/data/systemd/glass-greeter-watchdog").read_text()
check("watchdog reads logind session files",
      "/run/systemd/sessions" in wd and 'TYPE)' in wd)
check("watchdog hot path proc-scan sddm daemon (gen740 zero-spawn)",
      "wd_scan_procs" in wd)
check("watchdog D-Bus only fallback",
      'if [ -d "$wd_sessions_dir" ]' in wd)

slab = (ROOT / "apps/glass-ui/qml/GlassSlab.qml").read_text()
check("slab shader gated off software",
      "GraphicsInfo.Software" in slab and "_hwGraphics" in slab
      and "gs._hwGraphics" in slab)
check("slab veil fallback kept", "visible: !gs.glass" in slab)

wall = (ROOT / "shell/qml/Wallpaper.qml").read_text()
check("wallpaper gradient hidden under opaque art",
      'art.status !== Image.Ready' in wall)
check("wallpaper smooth off on VM",
      "smooth: !Theme.softwareGlass" in wall)

prefs = (ROOT / "shell/src/shellprefs.h").read_text()
check("rect publish skipped on VM",
      "if (softwareGlass()) return;" in prefs)

sysc = (ROOT / "shell/src/systemcontroller.cpp").read_text()
for off in ("singleShot(0,", "singleShot(7000,", "singleShot(14000,",
            "singleShot(21000,", "singleShot(28000,",
            "singleShot(35000,"):
    check(f"probe stagger {off}", off in sysc)
check("no synchronized 60s starts",
      sysc.count(".start(60000); // panel rebuild") == 0)

# Timing/spawn proof: file-proof tick vs D-Bus fallback tick.
STUBS = {
 "systemctl": "#!/bin/sh\necho \"systemctl $*\" >> \"$CALLS\"\n"
              "case \"$1\" in is-active) exit 0;; show) echo 0;; esac\n",
 "pgrep": "#!/bin/sh\necho \"pgrep $*\" >> \"$CALLS\"\nexit 0\n",
 "loginctl": "#!/bin/sh\necho \"loginctl $*\" >> \"$CALLS\"\n"
             "case \"$1\" in list-sessions) echo '3 1000 moo seat0';;"
             " show-session) printf 'Type=wayland\\nSeat=seat0\\n"
             "State=active\\nRemote=no\\nClass=user\\n';; esac\n",
 "journalctl": "#!/bin/sh\nexit 0\n",
 "logger": "#!/bin/sh\nexit 0\n",
 "chvt": "#!/bin/sh\nexit 0\n",
 "sleep": "#!/bin/sh\nexit 0\n",
}
def run_wd(sessions_dir):
    d = tempfile.mkdtemp()
    bindir = pathlib.Path(d, "bin"); bindir.mkdir()
    for name, body in STUBS.items():
        f = bindir / name; f.write_text(body); f.chmod(0o755)
    state = pathlib.Path(d, "state"); state.mkdir()
    calls = pathlib.Path(d, "calls"); calls.write_text("")
    env = dict(os.environ)
    env.update({"PATH": f"{bindir}:/usr/bin:/bin",
                "CALLS": str(calls),
                "GLASS_WD_STATE": str(state),
                "GLASS_WD_CONF": str(pathlib.Path(d, "c.conf")),
                "GLASS_WD_TTY": str(pathlib.Path(d, "tty")),
                "GLASS_WD_LOG": str(pathlib.Path(d, "wd.log")),
                "GLASS_WD_TEST_HARNESS": "1",
                "GLASS_WD_NOW": "1000",
                "GLASS_WD_SDDM_AGE_SEC": "60"})
    if sessions_dir is not None:
        env["GLASS_WD_SESSIONS_DIR"] = str(sessions_dir)
    t0 = time.time()
    for _ in range(20):
        subprocess.run(["/bin/sh", str(ROOT /
            "shell/data/systemd/glass-greeter-watchdog")],
            env=env, capture_output=True)
    return calls.read_text(), (time.time() - t0) * 1000 / 20

with tempfile.TemporaryDirectory() as td:
    sess = pathlib.Path(td, "sessions"); sess.mkdir()
    (sess / "3").write_text(
        "UID=1000\nUSER=moo\nSEAT=seat0\nREMOTE=0\n"
        "TYPE=wayland\nCLASS=user\nSTATE=active\n")
    # sessions dir must sit under a temp root for the harness
    calls, ms_file = run_wd(sess)
    check("file-proof: user session stands down, no D-Bus spawns",
          "loginctl" not in calls and "systemctl" not in calls)
    calls2, ms_dbus = run_wd(None)
    check("fallback: D-Bus spawns present (contrast)",
          "loginctl" in calls2 and "systemctl" in calls2)
    print(f"watchdog tick host ms: file={ms_file:.1f} "
          f"dbus-stub={ms_dbus:.1f} (guest TCG: 1.2-3.9 CPU-s)")

print(f"{n} checks, {len(fails)} failure(s)")
raise SystemExit(1 if fails else 0)
