#!/usr/bin/env python3
"""Run in Xvfb + private D-Bus. Pass the glass-store binary built with
-DCMAKE_CXX_FLAGS=-DVISION_CATALOG_LOCAL_TEST. No package operations."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from PIL import ImageGrab, ImageChops
import json
import os
import subprocess as sp
import sys
import tempfile
import threading
import time

requests = []
pages = "/x86_64/store-paged-v1/"
full = "/x86_64/store-v1.json"
apps = [dict(package=f"test-{i:03}", name=f"Example {i:03}",
             summary=f"Fixture number {i}", categories=["Graphics"]) for i in range(144)]


class Feed(BaseHTTPRequestHandler):
    def do_GET(self):
        requests.append(self.path)
        if self.path == full:
            body = dict(schema=1, apps=apps, packages=[["ripgrep", "Search", "extra", "1"]])
        elif self.path in [f"{pages}{i}.json" for i in range(3)]:
            i = int(Path(self.path).stem)
            body = dict(schema=1, page=i, revision="a"*64, total=len(apps),
                        apps=apps[i*48:(i+1)*48])
        else:
            self.send_error(404)
            return
        data = json.dumps(body).encode()
        self.send_response(200)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)


def xdo(*args):
    return sp.check_output(["xdotool", *map(str, args)], text=True, timeout=12).strip()


def capture():
    time.sleep(.5)
    geo = dict(line.split("=") for line in xdo("getwindowgeometry", "--shell", win).splitlines())
    x, y = int(geo["X"]), int(geo["Y"])
    return ImageGrab.grab(xdisplay=os.environ["DISPLAY"]).crop((x, y, x+1120, y+720))


def changed(a, b, rect):
    diff = ImageChops.difference(a.crop(rect), b.crop(rect)).convert("L")
    return sum(diff.histogram()[15:])


def wait_for(path):
    for _ in range(100):
        if path in requests:
            return
        assert proc.poll() is None, "Store exited"
        time.sleep(.1)
    raise AssertionError((path, requests))


with ThreadingHTTPServer(("127.0.0.1", 18747), Feed) as server, tempfile.TemporaryDirectory() as home:
    threading.Thread(target=server.serve_forever, daemon=True).start()
    env = dict(os.environ, HOME=home, XDG_RUNTIME_DIR=home, QT_QPA_PLATFORM="xcb",
               XDG_CONFIG_HOME=home+"/config", XDG_DATA_HOME=home+"/data",
               XDG_CACHE_HOME=home+"/cache", QT_QUICK_BACKEND="software")
    proc = sp.Popen([sys.argv[1]], env=env)
    try:
        win = xdo("search", "--sync", "--onlyvisible", "--pid", proc.pid).splitlines()[0]
        xdo("windowfocus", win)
        wait_for(pages + "0.json")
        time.sleep(2)
        assert requests == [pages + "0.json"], requests
        print("PASS idle Discover requested only page 0", flush=True)
        xdo("mousemove", "--window", win, 415, 320)
        for i in (1, 2):
            for _ in range(25):
                if f"{pages}{i}.json" in requests:
                    break
                xdo("click", "--repeat", 4, "--delay", 25, 5)
                time.sleep(.1)
            wait_for(f"{pages}{i}.json")
            time.sleep(.45)
            assert requests == [f"{pages}{j}.json" for j in range(i+1)], requests
            print("PASS scroll requested page", i, flush=True)
        # Land inside a tile regardless of wheel acceleration and avoid
        # the 16 px gaps. Move off the grid before comparing scroll state.
        xdo("mousemove", "--window", win, 104, 460)
        scrolled = capture()
        def colored(y):
            rgb = scrolled.getpixel((254, y))
            return max(rgb) - min(rgb) > 45
        tile_y = next(y for y in range(240, 500) if colored(y) and colored(y + 30))
        xdo("mousemove", "--window", win, 254, tile_y + 15, "click", 1)
        xdo("mousemove", "--window", win, 104, 460)
        detail = capture()
        area = (230, 18, 1020, 650)
        assert changed(scrolled, detail, area) > 4000, "opening detail"
        xdo("key", "ctrl+bracketleft")
        restored = capture()
        assert changed(scrolled, restored, area) < 3000, "Back did not restore the grid"
        print("PASS details and Back preserve scroll", flush=True)
        xdo("mousemove", "--window", win, 90, 372, "click", 1)
        compat = capture()
        assert changed(restored, compat, area) > 4000, "compatibility pane"
        xdo("mousemove", "--window", win, 90, 123, "click", 1)
        first = capture()
        assert changed(first, compat, area) > 4000, "return from compatibility"
        assert len(requests) == 3, requests
        xdo("mousemove", "--window", win, 88, 78, "click", 1)
        xdo("type", "--delay", 40, "ripgrep")
        xdo("key", "Return")
        wait_for(full)
        time.sleep(.5)
        assert len(requests) == 4 and proc.poll() is None, requests
        print("PASS full package feed deferred until submitted search")
    finally:
        proc.terminate()
        proc.wait(timeout=6)
        server.shutdown()
