#!/usr/bin/env python3
"""Fixture test for tools/otarelease.py: one case for each way a release can fail.

  python3 tools/test_otarelease.py

A local HTTP server plays the GitHub API. No network and no node are needed.
Exits 0 when every case gives the right verdict and the right reason.
"""
import json, os, struct, sys, threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import otarelease as orl  # noqa: E402

STATE = {"latest": None, "releases": [], "assets": {}}


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def do_GET(self):
        path = self.path.split("?")[0]
        if path == "/repos/o/r/releases/latest":
            self.send_json(200 if STATE["latest"] else 404, STATE["latest"])
        elif path == "/repos/o/r/releases":
            rels = STATE["releases"]
            if not self.headers.get("Authorization"):
                rels = [r for r in rels if not r.get("draft")]
            self.send_json(200, rels)
        elif path.startswith("/asset/"):
            data = STATE["assets"].get(path.rsplit("/", 1)[-1])
            if data is None:
                self.send_json(404, {"error": "no asset"})
            else:
                self.send_response(200)
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)
        else:
            self.send_json(404, {"error": "no route"})

    def send_json(self, code, obj):
        body = json.dumps(obj).encode() if obj is not None else b"{}"
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def image(version, project=orl.PROJECT_NAME):
    """The first 512 bytes of an app image, with a real app descriptor."""
    b = bytearray(orl.HEAD_BYTES)
    b[0] = orl.IMG_MAGIC
    struct.pack_into("<I", b, orl.DESC_OFF, orl.DESC_MAGIC)
    v = version.encode()
    b[orl.VERSION_OFF:orl.VERSION_OFF + len(v)] = v
    p = project.encode()
    b[orl.PROJECT_OFF:orl.PROJECT_OFF + len(p)] = p
    return bytes(b)


def main():
    srv = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    base = "http://127.0.0.1:%d" % srv.server_address[1]
    threading.Thread(target=srv.serve_forever, daemon=True).start()

    def asset(name):
        return {"name": name, "browser_download_url": base + "/asset/" + name}

    def rel(tag, assets=None, **kw):
        r = {"tag_name": tag, "draft": False, "prerelease": False, "assets": assets or []}
        r.update(kw)
        return r

    bad = orl.ASSET_NAME
    full = "esp32-allstar-full.bin"
    cases = [
        # name, latest, releases, assets, token, must pass?, reason it must give
        ("no release", None, [], {}, "", False, "no release is published"),
        ("prerelease only", None, [rel("v0.2.1", prerelease=True)], {}, "", False, "prerelease"),
        ("draft only", None, [rel("v0.2.1", draft=True)], {}, "t", False, "draft"),
        ("tag not above", rel("v0.2.0", [asset(bad)]), [], {bad: image("0.2.0")}, "", False,
         "not above the running 0.2.0"),
        ("wrong asset name", rel("v0.2.1", [asset(full)]), [], {full: image("0.2.1")}, "", False,
         "no asset named esp32-allstar.bin"),
        ("extra asset", rel("v0.2.1", [asset(bad), asset(full)]), [],
         {bad: image("0.2.1"), full: b"x"}, "", False, "must have only esp32-allstar.bin"),
        ("stale image version", rel("v0.2.1", [asset(bad)]), [], {bad: image("0.2.0")}, "", False,
         "the asset says version 0.2.0"),
        ("conforming", rel("v0.2.1", [asset(bad)]), [], {bad: image("0.2.1")}, "", True,
         "release v0.2.1 is normal, has one asset esp32-allstar.bin with version 0.2.1"),
    ]

    failures = 0
    for name, latest, releases, assets, token, want_ok, reason in cases:
        STATE.update({"latest": latest, "releases": releases, "assets": assets})
        ok, detail = orl.check_release("o/r", "0.2.0", base=base, token=token)
        good = ok == want_ok and reason in detail
        print(("PASS" if good else "FAIL") + " " + name + ": " + detail)
        failures += 0 if good else 1

    # The comparator must match main/ota_ver.c and tests/host/test_main.c.
    for a, b, want in [("0.2.0", "0.1.0", 1), ("v0.2.0", "0.2.0", 0), ("0.10.0", "0.9.9", 1),
                       ("1.0", "1.0.0", 0), ("0.2.0-rc1", "0.2.0", -1)]:
        got = orl.ver_cmp(a, b)
        good = (got > 0) - (got < 0) == want
        print(("PASS" if good else "FAIL") + " ver_cmp %s vs %s" % (a, b))
        failures += 0 if good else 1

    # The parser must read the real build the node was flashed from.
    real = os.path.join(HERE, "..", "build", "esp32-allstar.bin")
    if os.path.exists(real):
        with open(real, "rb") as f:
            v, p = orl.app_desc(f.read(orl.HEAD_BYTES))
        good = v[:1].isdigit() and "." in v and p == orl.PROJECT_NAME
        print(("PASS" if good else "FAIL") + " real build: version %s, project %s" % (v, p))
        failures += 0 if good else 1

    srv.shutdown()
    print("\n%d failure(s)" % failures)
    print("RESULT:", "FAIL" if failures else "PASS")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
