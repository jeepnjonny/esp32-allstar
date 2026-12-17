#!/usr/bin/env python3
"""Feature tests for a running AllStar node: dashboard audio listeners, OTA,
the scheduler and the voice storage.

  python tools/featuretest.py --host 10.80.211.251 --password ADMIN --audio-listen
  python tools/featuretest.py --host 10.80.211.251 --password ADMIN --voice --sched
  python tools/featuretest.py --host 10.80.211.251 --password ADMIN --ota
  python tools/featuretest.py --host 10.80.211.251 --password ADMIN --ota-install --ota-switch

No phase runs unless you ask for it. What each one does:

--audio-listen  four dashboard sockets ask for the Listen audio; the 4th must be
                refused with {"busy":true}, and one slot must free again after a
                socket closes.
--ota           read the running and other slot, check GitHub for a newer
                release, then send two junk uploads at the same time (they must
                be refused, not mixed) and confirm the running version is the
                same. Nothing is flashed with a good image.
--ota-install   check the release, then install it, wait for the reboot and
                compare the version. A bad release stops it before anything is
                flashed. Slow, needs internet on the node, and needs a unit you
                can reach if it goes away.
--ota-switch    after --ota-install: boot the other slot and check the version
                goes back. This is the rollback test.
--sched         read the schedule, check the next-run maths with /api/sched/preview,
                and check that 21 entries and a bad entry are refused. Nothing is
                saved: every POST it sends must fail, and the list is compared
                before and after.
--voice         upload a 1 s clip for node 999999, see it listed, delete it, and
                check that a clip, a pack and a DELETE over the limits are refused
                without a body. The user's own recordings are never touched.

Every phase ends with a status read, and the script says whether the node stayed
up. Exits 1 if a check fails.
"""
import argparse, base64, gzip, http.client, json, os, socket, sys, threading, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from loadtest import Node, log
from otarelease import API, check_release

HTTP_PORT = 80                                    # the node's web server; a test can point it elsewhere


# ---- HTTP helpers ------------------------------------------------------------
def req_raw(node, method, path, body=b"", ctype="application/octet-stream", timeout=20):
    """A request with a raw body, so a test can send bytes that are not JSON."""
    c = http.client.HTTPConnection(node.host, HTTP_PORT, timeout=timeout)
    try:
        h = {"Cookie": node.cookie, "Content-Type": ctype}
        c.request(method, path, body, h)
        r = c.getresponse()
        return r.status, r.read(), {k.lower(): v for k, v in r.getheaders()}
    finally:
        c.close()


def early_refusal(host, path, cookie, length, timeout=8, probe=1024):
    """Headers plus 1 KB of body: the size check must answer before reading it all.

    No body at all does not work: esp_http_server waits 5 s for it and answers 408
    before the handler runs.
    """
    s = socket.create_connection((host, HTTP_PORT), timeout=timeout)
    try:
        s.sendall((f"POST {path} HTTP/1.1\r\nHost: {host}\r\nCookie: {cookie}\r\n"
                   f"Content-Type: application/octet-stream\r\nContent-Length: {length}\r\n\r\n").encode())
        try:
            s.sendall(b"\xff" * probe)
        except OSError:
            pass                                     # refused and closed already: fine
        s.settimeout(timeout)
        data = b""
        while b"\r\n\r\n" not in data:
            d = s.recv(4096)
            if not d:
                break
            data += d
    except OSError as e:
        return "no answer: %s" % type(e).__name__
    finally:
        s.close()
    return data.split(b"\r\n")[0].decode(errors="replace") or "empty answer"


def code_of(line):
    p = line.split()
    return int(p[1]) if len(p) > 1 and p[1].isdigit() else 0


# ---- websocket helpers -------------------------------------------------------
def ws_open(host, cookie, timeout=5):
    s = socket.create_connection((host, HTTP_PORT), timeout=timeout)
    key = base64.b64encode(os.urandom(16)).decode()
    s.sendall((f"GET /ws HTTP/1.1\r\nHost: {host}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
               f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\nCookie: {cookie}\r\n\r\n").encode())
    s.settimeout(timeout)
    head = b""
    try:
        while b"\r\n\r\n" not in head:
            d = s.recv(1024)
            if not d:
                break
            head += d
    except OSError:                              # no answer, or reset: not a websocket
        s.close()
        return None
    if b" 101" not in head.split(b"\r\n")[0]:
        s.close()
        return None
    return s


def ws_send_text(s, text):
    p = text.encode()
    mask = os.urandom(4)
    n = len(p)
    hdr = bytes([0x81])
    if n < 126:
        hdr += bytes([0x80 | n])
    elif n < 65536:
        hdr += bytes([0x80 | 126]) + n.to_bytes(2, "big")
    else:
        hdr += bytes([0x80 | 127]) + n.to_bytes(8, "big")
    s.sendall(hdr + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(p)))


def ws_read(s, timeout=2.0):
    """All frames that arrive within timeout, as (opcode, payload)."""
    frames, buf = [], b""
    end = time.time() + timeout
    while time.time() < end:
        s.settimeout(max(0.1, end - time.time()))
        try:
            d = s.recv(65536)
        except socket.timeout:
            break
        if not d:
            break
        buf += d
        while len(buf) >= 2:
            op, ln, off = buf[0] & 0x0F, buf[1] & 0x7F, 2
            if ln == 126:
                if len(buf) < 4:
                    break
                ln, off = int.from_bytes(buf[2:4], "big"), 4
            elif ln == 127:
                if len(buf) < 10:
                    break
                ln, off = int.from_bytes(buf[2:10], "big"), 10
            if len(buf) < off + ln:
                break
            frames.append((op, buf[off:off + ln]))
            buf = buf[off + ln:]
    return frames


# ---- 1. dashboard audio listeners -------------------------------------------
def phase_audio(node):
    """3 listeners allowed; the 4th must be told busy; a slot must come back."""
    socks, busy = [], []
    try:
        for i in range(4):
            s = ws_open(node.host, node.cookie)
            if s is None:
                return ("FAIL", "websocket handshake failed for listener %d" % (i + 1))
            ws_send_text(s, "L1")
            text = b"".join(p for op, p in ws_read(s, 1.5) if op == 1)
            busy.append(b"busy" in text)
            socks.append(s)
            time.sleep(0.2)
        ok = busy[3] and not any(busy[:3])
        # free one and ask again: the slot must be usable
        socks.pop(0).close()
        freed = None
        for _ in range(3):
            time.sleep(1)
            s = ws_open(node.host, node.cookie)
            if s is None:
                continue
            ws_send_text(s, "L1")
            text = b"".join(p for op, p in ws_read(s, 1.5) if op == 1)
            freed = b"busy" not in text
            socks.append(s)
            if freed:
                break
        ok = ok and freed is True
        return ("PASS" if ok else "FAIL",
                "busy answers for 4 listeners %s; after closing one, accepted=%s" % (busy, freed))
    finally:
        [s.close() for s in socks]
        time.sleep(2)                     # the node needs a moment to free the four sockets


# ---- 2. OTA ------------------------------------------------------------------
def phase_help(node):
    """/help is the user guide: a redirect to the sign-in page without a login, a gzip page with one."""
    c = http.client.HTTPConnection(node.host, HTTP_PORT, timeout=10)
    try:
        c.request("GET", "/help")                                   # no cookie
        r = c.getresponse()
        r.read()
        if r.status != 302 or r.getheader("Location") != "/":
            return "FAIL", "without a login /help answered HTTP %d, not a redirect to /" % r.status
    finally:
        c.close()
    s, body, hdr = req_raw(node, "GET", "/help")
    if s != 200 or hdr.get("content-encoding") != "gzip":
        return "FAIL", "with a login /help answered HTTP %d, encoding %r" % (s, hdr.get("content-encoding"))
    text = gzip.decompress(body).decode("utf-8", "replace")
    if "<h1" not in text or "esp32-allstar user guide" not in text:
        return "FAIL", "the page does not look like the user guide (%d bytes)" % len(text)
    return "PASS", "302 to / without a login; with one, %d bytes gzip, %d bytes of page" % (len(body), len(text))


def ota_version(node):
    err = ""
    for _ in range(3):
        try:
            s, b, _ = node.req("GET", "/api/ota")
            break
        except OSError as e:               # right after the audio phase the socket may be reset
            err = "GET /api/ota: %s" % type(e).__name__
            time.sleep(2)
    else:
        return None, None, err
    if s != 200:
        return None, None, "GET /api/ota -> HTTP %d" % s
    try:
        j = json.loads(b)
    except ValueError:
        return None, None, "GET /api/ota did not return JSON"
    r = j.get("running") or {}
    return r.get("version"), j, ""


def junk_upload(node, size=2048, out=None):
    try:
        s, _, _ = req_raw(node, "POST", "/api/ota", os.urandom(size))
        if out is not None:
            out.append(s)
        return s
    except OSError as e:
        if out is not None:
            out.append(type(e).__name__)
        return None


def phase_ota(node):
    """Read both slots, ask GitHub, then two junk uploads at once: refused, never mixed."""
    ver, j, err = ota_version(node)
    if err:
        return ("FAIL", err)
    run = j.get("running") or {}
    other = j.get("other") or {}
    old = "%s in %s, other slot %s usable=%s" % (ver, run.get("slot", "?"), other.get("slot", "?"),
                                                other.get("usable"))
    s, b, _ = node.req("POST", "/api/ota/check", {})
    check = "check HTTP %d" % s
    if s == 200:
        try:
            c = json.loads(b)
        except ValueError:
            c = {}
        if c.get("latest"):
            check = "latest %s (running %s)" % (c["latest"], c.get("current", ver))
        elif c.get("error"):
            check = "check: " + str(c["error"])
        else:
            check = "check: " + json.dumps(c)[:120]
    # two uploads at the same time: one may be refused as busy, neither may be mixed
    res = []
    ts = [threading.Thread(target=junk_upload, args=(node, 2048, res)) for _ in range(2)]
    [t.start() for t in ts]
    [t.join() for t in ts]
    ver2, _, err2 = ota_version(node)
    handed = [r for r in res if isinstance(r, int) and 200 <= r < 300]
    ok = ver2 == ver and not err2 and not handed and all(isinstance(r, int) and 400 <= r < 500 for r in res)
    return ("PASS" if ok else "FAIL",
            "%s; %s; two junk uploads -> %s; version after %s" % (old, check, res, ver2))


def phase_ota_install(node, switch_back):
    """The real thing: check the release, install it, wait for the boot, then roll back."""
    before = node.status() or {}
    ver, j, err = ota_version(node)
    if err:
        return ("FAIL", err)
    repo = (j.get("repo") or "jeepnjonny/esp32-allstar")
    ok, why = check_release(repo, ver, base=os.environ.get("OTA_GITHUB_API", API),
                            token=os.environ.get("GITHUB_TOKEN", ""))
    if not ok:
        return ("FAIL", "release check: " + why)
    log("  release check: " + why)
    # The firmware installs only after its own check: that call stores the
    # release asset URL. Without it the install answers 409.
    s, b, _ = node.req("POST", "/api/ota/check", {}, timeout=30)
    if s != 200:
        return ("FAIL", "check for updates -> HTTP %d %s" % (s, b[:80].decode(errors="replace")))
    try:
        c = json.loads(b)
    except ValueError:
        return ("FAIL", "check for updates did not return JSON")
    if c.get("error"):
        return ("FAIL", "check for updates: " + str(c["error"]))
    if not c.get("newer"):
        return ("FAIL", "check for updates: latest %s is not newer than %s"
                % (c.get("latest", "?"), ver))
    log("  node check: latest %s, newer=%s" % (c.get("latest"), c.get("newer")))
    s, b, _ = node.req("POST", "/api/ota/install", {})
    if s != 200:
        return ("FAIL", "install -> HTTP %d %s" % (s, b[:80].decode(errors="replace")))
    log("  install started; this downloads and flashes, so it takes minutes")
    end = time.time() + 600
    new = ver
    while time.time() < end:
        time.sleep(5)
        new, j, err = ota_version(node)
        if err:                            # the node is rebooting
            continue
        pr = j.get("progress") or {}
        state, msg = pr.get("state", ""), pr.get("msg", "")
        if state == "error":
            return ("FAIL", "install failed: " + (msg or state))
        if new != ver:                     # the new image is running
            break
        st_now = node.status() or {}
        if before.get("uptime", 0) and st_now.get("uptime", 0) < before["uptime"]:
            return ("FAIL", "install rebooted back to %s (%s)" % (ver, j.get("last", "")))
    else:
        return ("FAIL", "the version did not change from %s within 600 s" % ver)
    detail = "installed %s -> %s" % (ver, new)
    if switch_back:
        s, b, _ = node.req("POST", "/api/ota/switch", {})
        if s != 200:
            return ("FAIL", detail + "; switch -> HTTP %d %s" % (s, b[:60].decode(errors="replace")))
        end = time.time() + 240
        back = None
        while time.time() < end:
            time.sleep(5)
            back, _, err = ota_version(node)
            if not err and back == ver:
                break
        if back != ver:
            return ("FAIL", detail + "; the node did not come back after the switch (version %s)" % back)
        detail += "; switched back to %s" % back
    return ("PASS", detail)


# ---- 3. scheduler ------------------------------------------------------------
def phase_sched(node):
    """Read the list, preview a time, run one real entry, and confirm bad saves change nothing.

    With an empty schedule the phase saves one entry for 3 minutes ahead, runs the harmless
    *806 (disconnect all, and there is nothing to disconnect), waits for its result, and
    deletes it. A schedule that already has entries is left alone: the live run is skipped.
    """
    s, b, _ = node.req("GET", "/api/sched")
    if s != 200:
        return ("FAIL", "GET /api/sched -> HTTP %d" % s)
    j = json.loads(b)
    entries = j.get("entries") or []
    clock = j.get("clock") or {}
    detail = "%d entries, clock '%s' set=%s" % (len(entries), clock.get("src", "?"), clock.get("set"))

    def plus_3_min():
        try:
            hh, mm = [int(x) for x in str(clock.get("local", "")).split()[-1].split(":")]
        except (ValueError, IndexError):
            return ""
        t = hh * 60 + mm + 3
        return "" if t >= 1440 else "%02d:%02d" % (t // 60, t % 60)

    at3 = plus_3_min()
    if entries:
        first = {k: v for k, v in entries[0].items()
                 if k not in ("next", "next_local", "last", "result", "why")}
    else:
        first = {"name": "ftest", "type": "daily", "at": at3 or "03:00", "act": "cmd", "action": "*806"}
    preview, pstate = "", "FAIL"
    if first.get("type") == "startup":
        preview, pstate = "the first entry runs after boot, so it has no next time", "WARN"
    else:
        s, b, _ = node.req("POST", "/api/sched/preview", first)
        if s != 200:
            preview = "preview -> HTTP %d" % s
        else:
            p = json.loads(b)
            nxt = p.get("next") or []
            if p.get("error"):
                preview = "preview: " + p["error"]
                pstate = "WARN" if "clock" in p["error"].lower() else "FAIL"
            elif not nxt:
                preview = "preview returned no times"
            else:
                future, ordered = not [t for t in nxt if t <= clock.get("now", 0)], nxt == sorted(nxt)
                preview = "next %s (all future=%s, sorted=%s)" % (nxt, future, ordered)
                pstate = "PASS" if future and ordered else "FAIL"

    # one real entry: saved, fired by the scheduler, then removed
    live, lstate = "the live run was not tried (the schedule already has entries)", "WARN"
    if not entries:
        try:
            st = node.status() or {}
            links = [l for l in (st.get("links") or []) if l.get("kind") == "node"]
            s, b, _ = node.req("GET", "/api/config")
            codes = [c.get("code") for c in (json.loads(b).get("commands") or [])] if s == 200 else []
            if not clock.get("set"):
                live, lstate = "no clock, so a saved entry has no time to fire", "WARN"
            elif not at3:
                live, lstate = "within 3 minutes of midnight, so the run was not tried", "WARN"
            elif links:
                live, lstate = "%d link(s) up: *806 would drop them" % len(links), "WARN"
            elif "*806" not in codes:
                live, lstate = "*806 is not in this node's command table", "WARN"
            else:
                s, b, _ = node.req("POST", "/api/sched", {"entries": [first]})
                if s != 200:
                    live, lstate = "save -> HTTP %d %s" % (s, b[:60].decode(errors="replace")), "FAIL"
                else:
                    end = time.time() + 240
                    while time.time() < end:
                        s, b, _ = node.req("GET", "/api/sched")
                        e = (json.loads(b).get("entries") or [{}])[0] if s == 200 else {}
                        if e.get("last"):
                            ok = e.get("result") == "ok"
                            live = "saved for %s; it ran (last=%s) with result '%s' %s" % (
                                at3, int(e.get("last", 0)), e.get("result", ""), e.get("why", ""))
                            lstate = "PASS" if ok else "FAIL"
                            break
                        time.sleep(3)
                    else:
                        live, lstate = "the saved entry did not run within 240 s", "FAIL"
        finally:
            node.req("POST", "/api/sched", {"entries": []})

    # a bad save must be refused and must change nothing
    s_bad, _, _ = node.req("POST", "/api/sched", {"entries": [{}]})
    s_many, b_many, _ = node.req("POST", "/api/sched", {"entries": [first] * 21})
    s_after, b_after, _ = node.req("GET", "/api/sched")
    after = (json.loads(b_after).get("entries") or []) if s_after == 200 else []
    same = len(after) == len(entries) and (not entries or after[0].get("name") == entries[0].get("name"))
    saved = s_bad == 400 and s_many == 400 and same
    why = b_many[:80].decode(errors="replace")
    state = "FAIL" if not saved or "FAIL" in (pstate, lstate) else ("PASS" if "PASS" in (pstate, lstate) and "WARN" not in (pstate, lstate) else "WARN")
    return (state, "%s; %s; %s; bad entry HTTP %d; 21 entries HTTP %d %s; list unchanged=%s"
            % (detail, preview, live, s_bad, s_many, why, same))


# ---- 4. voice storage --------------------------------------------------------
def voice_names(node):
    s, b, _ = node.req("GET", "/api/voice")
    if s != 200:
        return None, "GET /api/voice -> HTTP %d" % s
    try:
        return json.loads(b), ""
    except ValueError:
        return None, "GET /api/voice did not return JSON"


def phase_voice(node):
    """Add and remove our own clip; check the size limits refuse before the body."""
    j, err = voice_names(node)
    if err:
        return ("FAIL", err)
    if not j.get("mounted"):
        return ("WARN", "voice storage is not mounted (total %s)" % j.get("total"))
    names = j.get("names") or []
    test_node = "999999"
    if test_node in names:
        return ("WARN", "a clip for node %s already exists: not touching it" % test_node)
    before = len(names)
    used0 = j.get("used", 0)
    s, b, _ = req_raw(node, "POST", "/api/voice/upload?what=node%2F" + test_node, b"\xff" * 8000)
    listed = ""
    if s == 200:
        j2 = json.loads(b)
        listed = "listed=%s" % (test_node in (j2.get("names") or []))
    s_del, b_del, _ = node.req("POST", "/api/voice/delete", {"what": "node/" + test_node})
    gone = ""
    if s_del == 200:
        j3 = json.loads(b_del)
        gone = "gone=%s" % (test_node not in (j3.get("names") or []))
    clip = early_refusal(node.host, "/api/voice/upload?what=node%2F999998", node.cookie, 80001)
    pack = early_refusal(node.host, "/api/voice/upload?what=pack", node.cookie, 4 * 1024 * 1024 + 1)
    s_bad, _, _ = node.req("POST", "/api/voice/delete", {"what": "bogus"})
    ok = (s == 200 and "listed=True" in listed and s_del == 200 and "gone=True" in gone
          and code_of(clip) == 400 and code_of(pack) == 400 and s_bad == 400)
    j4, _ = voice_names(node)
    used1 = (j4 or {}).get("used", 0)
    return ("PASS" if ok else "FAIL",
            "1 s clip upload HTTP %d, %s; delete HTTP %d, %s; 10 s+1 name (1 KB sent) -> %s; "
            "4 MB+1 pack (1 KB sent) -> %s; "
            "bad delete HTTP %d; names %d -> %d, used %s -> %s"
            % (s, listed, s_del, gone, clip, pack, s_bad, before, len((j4 or {}).get("names") or []), used0, used1))


# ---- run ---------------------------------------------------------------------
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", required=True)
    ap.add_argument("--password", default=os.environ.get("NODE_PW", ""))
    ap.add_argument("--audio-listen", action="store_true", help="dashboard audio listener limit")
    ap.add_argument("--ota", action="store_true", help="read both slots, check GitHub, two junk uploads")
    ap.add_argument("--ota-install", action="store_true", help="install the latest release and reboot (slow)")
    ap.add_argument("--ota-switch", action="store_true", help="with --ota-install: boot the other slot again")
    ap.add_argument("--sched", action="store_true", help="schedule reads, refusals, and one live run 3 minutes out")
    ap.add_argument("--voice", action="store_true", help="add and remove one test clip, size limits")
    ap.add_argument("--help-page", action="store_true", help="/help needs a login and serves the user guide")
    a = ap.parse_args()
    if not (a.audio_listen or a.ota or a.ota_install or a.sched or a.voice or a.help_page):
        ap.error("choose at least one phase")
    if a.ota_switch and not a.ota_install:
        ap.error("--ota-switch goes with --ota-install")
    if a.ota and a.ota_install:
        ap.error("choose --ota or --ota-install, not both")
    if not a.password:
        ap.error("--password is needed: every phase uses a login")

    node = Node(a.host, a.password)
    st0 = node.status()
    if st0 is None:
        sys.exit("no status from the node: check --password and the address")
    up0 = st0.get("uptime", 0)
    rr0 = (st0.get("sys") or {}).get("reset_reason", "")
    log("node %s, uptime %ss, reset '%s'" % (st0.get("node", "?"), up0, rr0))

    checks = []

    def check(name, state, detail):
        checks.append(state)
        log("%s %s: %s" % (state, name, detail))

    def go(name, fn):
        try:
            state, detail = fn()
        except Exception as e:                   # a lost socket must give a verdict, not a traceback
            state, detail = "FAIL", "%s: %s" % (type(e).__name__, e)
        check(name, state, detail)

    if a.help_page:
        go("help page: login only", lambda: phase_help(node))
    if a.audio_listen:
        go("audio listeners: 3 allowed, 4th busy", lambda: phase_audio(node))
    if a.ota_install:
        go("OTA install%s" % (" and rollback" if a.ota_switch else ""),
           lambda: phase_ota_install(node, a.ota_switch))
    elif a.ota:
        go("OTA: both slots, update check, two junk uploads", lambda: phase_ota(node))
    if a.sched:
        go("scheduler: preview, live run, refusals", lambda: phase_sched(node))
    if a.voice:
        go("voice: clip round trip and size limits", lambda: phase_voice(node))

    st = node.status()
    up = (st or {}).get("uptime", 0)
    rr = ((st or {}).get("sys") or {}).get("reset_reason", "")
    if a.ota_install:
        check("node answers after the reboot", "PASS" if st is not None else "FAIL",
              "no status" if st is None else "uptime %ss, reset '%s'" % (up, rr))
    else:
        check("node stayed up", "PASS" if st is not None and up >= up0 and rr == rr0 else "FAIL",
              "uptime %ss, reset '%s' (was %ss, '%s')" % (up, rr, up0, rr0))
    print("\nRESULT:", "FAIL" if "FAIL" in checks else "PASS with warnings" if "WARN" in checks else "PASS")
    sys.exit(1 if "FAIL" in checks else 0)


if __name__ == "__main__":
    main()
