#!/usr/bin/env python3
"""Run with xvfb-run -a dbus-run-session -- python scripts/desktop-click-smoke.py /b
Needs installed GlassUI, xdotool and Pillow. /b/<name>/glass-<name> are CMake builds.
Runs in a disposable test session. Never attach to an existing desktop.
"""
from pathlib import Path
import json
from PIL import Image, ImageChops, ImageGrab
import os
import subprocess as sp
import sys
import tempfile
import time

build = Path(sys.argv[1]).resolve()
out = Path(tempfile.mkdtemp(prefix="vision-clicks-"))
print(out, flush=True)
apps = """files settings terminal text calculator screenshot monitor store photos
archive calendar notes clock music camera reminders translate weather disks about mirror""".split()


def xdo(*args):
    return sp.check_output(["xdotool", *map(str, args)], text=True, timeout=12).strip()


def check(name):
    home = out / name
    home.mkdir(mode=0o700)
    env = dict(os.environ, HOME=str(home), XDG_RUNTIME_DIR=str(home),
               QT_QPA_PLATFORM="xcb", QT_QUICK_BACKEND="software")
    for key in ("XDG_CONFIG_HOME", "XDG_CACHE_HOME", "XDG_DATA_HOME"):
        env.pop(key, None)
    cmd = [build / name / ("glass-" + name)]
    if name == "screenshot":
        fixture = home / "sample.png"
        Image.new("RGB", (144, 96), "#4488cc").save(fixture)
        cmd.append(fixture)
    with (home / "log").open("w") as log:
        proc = sp.Popen(cmd, env=env, stdout=log, stderr=log)
        try:
            win = xdo("search", "--sync", "--onlyvisible", "--pid", proc.pid).splitlines()[0]
            xdo("windowfocus", win)
            time.sleep(3.5 if name in ("store", "files") else 1.2)
            def grab(tag):
                time.sleep(.7 if name in ("store", "files") else .4)
                assert proc.poll() is None, "app exited"
                geo = dict(v.split("=") for v in xdo("getwindowgeometry", "--shell", win).splitlines())
                x, y, w, h = (int(geo[k]) for k in ("X", "Y", "WIDTH", "HEIGHT"))
                shot = ImageGrab.grab(xdisplay=os.environ["DISPLAY"]).crop((x,y,x+w,y+h))
                shot.save(home / (tag + ".png"))
                return shot

            def click(x, y, button=1):
                xdo("mousemove", "--window", win, x, y)
                xdo("click", button)
                xdo("mousemove", "1600", "950")

            def delta(img, ref, box):
                diff = ImageChops.difference(img.crop(box), ref.crop(box)).convert("L")
                return sum(diff.histogram()[10:])

            before = grab("before")
            w, h = before.size
            if name == "installer":
                # Stop at the licence step. Never choose a disk or accept terms.
                assert (w, h) == (1280, 840), "unexpected installer geometry"
                xdo("type", "--delay", "45", "English")
                filtered = grab("languages")
                assert delta(filtered, before, (245, 216, 940, 675)) > 700, "language filter"
                click(944, 724)
                time.sleep(.6)
                licence = grab("licence")
                assert delta(licence, filtered, (240, 130, 1030, 680)) > 3000, "licence"
                click(285, 724)
                time.sleep(.6)
                back = grab("back")
                assert delta(back, licence, (240, 130, 1030, 680)) > 3000, "Back"
                return
            if name == "about":
                click(152, 340)
                xdo("windowmove", win, 64, 64)
                before = grab("details")
                w, h = before.size
                assert w >= 860, "More Info"
            click(w - 24, 21)
            menu = grab("menu")
            # Wait for actual menu text, never repeat the input. Package
            # discovery or Settings probes can delay a cold VM's first paint.
            box = (w-180, 55, w-10, 224)
            for _ in range(6):
                if delta(menu, before, box) > 650:
                    break
                menu = grab("menu")
            assert delta(menu, before, box) > 650, "menu open"
            xdo("key", "Escape")
            closed = grab("closed")
            for _ in range(6):
                if delta(menu, closed, box) > 650:
                    break
                closed = grab("closed")
            assert delta(menu, closed, box) > 650, "menu Escape"
            if name == "clock":
                previous = closed
                for x, tab in ((473, "stopwatch"), (570, "timers"), (292, "world")):
                    click(x, 20)
                    current = grab(tab)
                    assert delta(current, previous, (50,60,750,390)) > 2500, tab
                    previous = current
                click(382, 20)
                alarms = grab("alarms")
                assert delta(alarms, closed, (50,60,750,390)) > 3500, "Alarms"
                click(w-72, 20)
                assert delta(grab("editor"), alarms, (155,65,705,330)) > 2500, "New Alarm"
            if name == "notes":
                xdo("key", "ctrl+n")
                time.sleep(.5)
                for title in ("First test title", "Renamed test note"):
                    xdo("key", "ctrl+a")
                    xdo("type", "--delay", "30", title)
                    deadline = time.monotonic() + 5
                    while time.monotonic() < deadline:
                        files = list(home.rglob("notes.json"))
                        if files and any(n.get("title") == title
                                         for n in json.loads(files[0].read_text())):
                            break
                        time.sleep(.1)
                    else:
                        raise AssertionError("note title was not saved")
                    updated = grab("renamed" if title.startswith("Renamed") else "created")
                    if title.startswith("Renamed"):
                        assert delta(updated, created, (215,50,485,255)) > 100, "note list refresh"
                    else:
                        created = updated
            if name == "terminal":
                for _ in range(6):
                    click(300, 180, 3)
                    opened = grab("context")
                    assert delta(opened, closed, (300,180,480,315)) > 800, "right-click"
                    xdo("key", "Escape")
                    time.sleep(.13)
                grab("final")
            if name == "monitor":
                click(w-72, 30)
                click(w-149, 30)
                xdo("key", "z")
                field = grab("search")
                xdo("key", "Escape")
                after = grab("escape")
                box = (w-260, 8, w-55, 50)
                assert delta(field, closed, box) > 900 and delta(after, closed, box) < 400, "search/Esc"
            if name == "settings":
                click(94, 291)
                time.sleep(.7)
                assert delta(grab("network"), closed, (230,75,780,550)) > 2500, "Network"
            if name == "calculator":
                click(96,22)
                assert w < grab("history").width < 2*w, "history"
            if name == "files":
                xdo("key", "ctrl+shift+n")
                time.sleep(.5)
                xdo("type", "--delay", "35", "invalid/name")
                xdo("key", "Return")
                time.sleep(.4)
                xdo("key", "ctrl+a")
                xdo("type", "--delay", "35", "QA-folder")
                xdo("key", "Return")
                time.sleep(.8)
                assert (home / "QA-folder").is_dir(), "folder sheet edit and confirm"
                assert not (home / "invalid").exists(), "invalid folder accepted"
                xdo("key", "ctrl+f")
                time.sleep(.3)
                xdo("key", "ctrl+w")
                time.sleep(.3)
                assert xdo("getwindowname", win), "Ctrl+W closed Files while searching"
                xdo("key", "Escape")
                click(75,120)
                assert delta(grab("applications"), closed, (0,80,214,320)) > 600, "Applications"
            if name == "store":
                click(87, 184)
                category = grab("category")
                assert delta(category, closed, (0,90,205,315)) > 750, "category"
                click(94, 78)
                xdo("type", "--delay", "40", "ripgrep")
                typed = grab("typed")
                field = (38,66,176,91)
                assert delta(typed, category, field) > 100, "sidebar accepts typing"
                xdo("key", "Return")
                time.sleep(2)
                result = grab("results")
                assert delta(result, category, (235,12,680,240)) > 1000, "search submits"
                xdo("key", "Escape")
                cleared = grab("cleared")
                assert delta(cleared, typed, field) > 100, "Escape clears search"
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=3)
            except sp.TimeoutExpired:
                proc.kill()
                proc.wait()


failures = []
for name in sys.argv[2:] or apps:
    try:
        check(name)
        print("PASS", name, flush=True)
    except Exception as error:
        failures.append(name)
        print("FAIL", name, error, flush=True)
sys.exit(bool(failures))
