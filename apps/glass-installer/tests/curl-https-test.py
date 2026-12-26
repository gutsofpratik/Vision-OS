#!/usr/bin/env python3
"""Security batch631: root curl fetches must stay https-only.

The installer (root, live session) fetches the UNSIGNED dependency
manifest with curl -L; the package sha256 values come from that same
manifest, so TLS transport is the only authenticity the install and
the installer self-update have. Bare `curl -fsSL` follows redirects
https -> http/ftp/... (downgrade) and reads ~/.curlrc first, where a
planted config can add `insecure`, a proxy, or an output path. The
Settings automatic-time-zone script likewise runs curl as root from
a system timer. Every shipped curl invocation must therefore start
with -q (ignore curlrc; only honoured as the first argument) and pin
--proto/--proto-redir to https only.
"""
import http.server
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import threading

R = pathlib.Path(__file__).resolve().parents[3]
fails = []


def chk(name, cond):
    print(("PASS " if cond else "FAIL ") + name)
    if not cond:
        fails.append(name)


inst = (R / "apps/glass-installer/src/backend.cpp").read_text()
pers = (R / "apps/glass-settings/src/personalinputbackend.cpp").read_text()

# Every installer curl argv/args list: -q first, https-only protos.
sites = re.findall(r'\{(?:"curl",\s*)?"(-q|-fsSL)"[^}]*\}', inst)
chk("installer has 6 curl sites", len(sites) == 6)
chk("installer curl -q is first arg at every site",
    sites.count("-q") == 6)
chk("installer curl pins --proto =https at every site",
    inst.count('"--proto", "=https"') == 6)
chk("installer curl pins --proto-redir =https at every site",
    inst.count('"--proto-redir", "=https"') == 6)
chk("batch631 marker in installer",
    "batch631" in inst)

# Root autotz script curl (Settings): same pinning, no -L downgrade.
chk("autotz curl -q first + https-only protos",
    '"%1" -q -fsS --proto \'=https\'' in pers.replace('\\"', '"')
    and '"--proto-redir \'=https\' --max-time 10 "' in pers)
chk("batch631 marker in settings", "batch631" in pers)

# Behavioural: the pinned flags refuse a plain-http URL outright,
# while bare -fsSL happily fetches it (the downgrade target shape).
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        body = b"vision-test"
        self.send_response(200)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *a):
        pass


srv = http.server.HTTPServer(("127.0.0.1", 0), H)
port = srv.server_address[1]
threading.Thread(target=srv.serve_forever, daemon=True).start()
url = f"http://127.0.0.1:{port}/manifest.json"
try:
    bare = subprocess.run(["curl", "-fsSL", "--max-time", "5", url],
                          capture_output=True, text=True)
    chk("bare curl -fsSL fetches http (red shape)",
        bare.returncode == 0 and bare.stdout == "vision-test")
    pinned = subprocess.run(
        ["curl", "-q", "-fsSL", "--proto", "=https",
         "--proto-redir", "=https", "--max-time", "5", url],
        capture_output=True, text=True)
    chk("pinned curl refuses http URL",
        pinned.returncode != 0 and "vision-test" not in pinned.stdout)
    # Behavioural: -q ignores a planted curlrc that would redirect
    # output to a file; without -q the config is honoured.
    with tempfile.TemporaryDirectory() as td:
        stolen = os.path.join(td, "stolen")
        pathlib.Path(td, ".curlrc").write_text(f"output = {stolen}\n")
        env = dict(os.environ, HOME=td, CURL_HOME=td)
        subprocess.run(["curl", "-fsSL", "--max-time", "5", url],
                       capture_output=True, text=True, env=env)
        chk("planted curlrc honoured without -q (red shape)",
            os.path.exists(stolen))
        os.unlink(stolen)
        got = subprocess.run(["curl", "-q", "-fsSL", "--max-time", "5",
                              url], capture_output=True, text=True,
                             env=env)
        chk("-q ignores planted curlrc",
            got.stdout == "vision-test" and not os.path.exists(stolen))
finally:
    srv.shutdown()

print(f"\n{len(fails)} failure(s)" if fails else "\nall pass")
sys.exit(1 if fails else 0)
