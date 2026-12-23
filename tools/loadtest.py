#!/usr/bin/env python3
"""Memory load test for a running node. Python 3 standard library only
(pyserial is optional: it watches the console for allocation failures).

  python tools/loadtest.py --host 192.168.0.13 --host 10.80.211.251 \
      --password SECRET --com COM28 [--soak 30] [--ptt] [--detect] [--serial-tcp]

Every --host must be reachable from this computer, or its "reachable" check fails.
Give the Ethernet address first when Ethernet and Wi-Fi are both up: the test controls the
node through the first address and watches every address at the same time. When one address
drops out while another still answers, the node is running and the fault is on that address only,
so the outage is a WARN and not a FAIL. Ping says whether the network link itself dropped.
Without --password only the public dashboard pages are used and settings-write churn is skipped.
Reboot the node first: heap_int_min is a low-water mark since boot, so a
fresh boot makes it describe this test only. Exits 1 if any check fails.
--ptt keys the radio ports for 10 s each; --detect probes the CAT port;
--serial-tcp needs the TCP pass-through on. All three are off by default.

--link NODE (repeat) connects those nodes for the whole test, so every phase runs with
live IAX links, and drops them at the end. A link that leaves the table during the
run is dialed again; its gap still counts against "links stayed up". A --reconnect
node hangs up by itself (a parrot); it is dialed again too, and its gaps are not
counted. Needs --password. The default mode is monitor
(receive only: this node sends them no audio), but each node still announces the
connection to its own users, so tell their owners first. --link-mode T makes it
transceive, which also sends this node's receive audio to them. Give one node its own mode
with NODE:M or NODE:T (for example --link 634930:T --link 4932:M).

--audio sends a 1 kHz tone (the node's /api/link_test) to every transceive link and checks
that audio comes back; it needs a link to a parrot node (a hub in parrot mode), and never
sends to a monitor-mode link. --parrot-digits DIGITS sends those DTMF digits to the first
transceive link when it comes up, to switch its parrot on (what they are depends on its rpt.conf).

--abuse adds one misuse phase, off by default: bad and oversized JSON, logins that are never
allowed, 5 more sessions, 3 slow readers, 20 websocket handshakes, a link refused by the link
limit while a name that resolves is proven to work, and 3 wrong passwords. --abuse-danger also
tries /api/reboot, /api/factory_reset, /api/ota/install and /api/ota/switch without a login,
and uploads a junk OTA image. Only add that flag when you
can reach the unit if it goes away: a pass there is not certain.
"""
import argparse, atexit, base64, http.client, json, os, random, re, select, socket, statistics, sys, threading, time
import netwatch

BAD_LOG = re.compile(r"Failed to allocate|spi transmit failed|write frame failed|Guru Meditation|abort\(\)|Backtrace:|"
                     r"rst:0x|task_wdt|Task watchdog|out of memory|malloc failed|CORRUPT HEAP", re.I)
STALL_LOG = re.compile(r"ctrl socket queue full|Failed to send WS header")   # D1: the web server is wedged behind a websocket push
STALL_MAX = 50              # lines allowed in one run; the abuse phase floods sockets on purpose, so it only warns
OUTAGE_MAX = 60             # seconds the node may go without answering /api/status
MISS_SHARE, MISS_MIN = .01, 2    # status samples that may fail: 1 %, and always 2, so a 90-sample run can pass
TONE_SHARE, TONE_MIN = .05, 1    # tones that may not key the link: 5 %, and always 1
GET_PATHS = ["/api/status", "/api/config", "/api/logs", "/api/dash?k=health", "/api/dash?k=act", "/api/sched",
             "/api/schema", "/api/actions", "/"]
PUBLIC_PATHS = ["/api/status", "/api/session", "/api/dash?k=health", "/api/dash?k=act", "/"]   # no login needed with public_dash
HEAP_MIN_PASS, HEAP_MIN_WARN = 8192, 4096     # internal RAM low-water mark
DMA_LARGEST_MIN = 2048                        # one Ethernet frame is ~1.6 KB
LEAK_MAX = 3072                               # bytes lower than baseline after the soak
RECOVER_MAX = 2048                            # bytes below baseline 30 s after the load stops


RELOGINS = []                                       # sessions the node dropped mid-run
REDIALS = []                                        # (node, time) links dialed again after they left the table


class Node:
    def __init__(self, host, password):
        self.host, self.password, self.cookie = host, password, ""
        if password:
            self.login()

    def login(self):
        s, _, hdr = self._send("POST", "/api/login", {"password": self.password})
        m = re.search(r"(\w+=[0-9a-f]+)", hdr.get("set-cookie", ""))
        if not m:
            sys.exit(f"{self.host}: login failed (HTTP {s})")
        self.cookie = m.group(1)

    def _send(self, method, path, body=None, timeout=8):
        c = http.client.HTTPConnection(self.host, 80, timeout=timeout)    # new socket each time: churns lwIP too
        try:
            h = {"Cookie": self.cookie} if self.cookie else {}
            data = json.dumps(body) if body is not None else None
            if data:
                h["Content-Type"] = "application/json"
            c.request(method, path, data, h)
            r = c.getresponse()
            return r.status, r.read(), {k.lower(): v for k, v in r.getheaders()}
        finally:
            c.close()

    def req(self, method, path, body=None, timeout=8):
        s, b, hdr = self._send(method, path, body, timeout)
        # The node keeps only 4 sessions, so another login (a browser, another
        # script) replaces the oldest and can be this one. Log in again instead
        # of counting 401s for hours.
        if s == 401 and self.password:
            RELOGINS.append(time.time())
            try:
                self.login()
            except OSError:
                pass
            else:
                s, b, hdr = self._send(method, path, body, timeout)
        return s, b, hdr

    def status(self):
        s, b, _ = self.req("GET", "/api/status")
        return json.loads(b) if s == 200 else None


class Stats:
    def __init__(self):
        self.lock, self.ok, self.fail, self.lat, self.errs = threading.Lock(), 0, 0, [], {}

    def add(self, ok, dt, err=""):
        with self.lock:
            self.ok += ok
            self.fail += not ok
            self.lat.append(dt)
            if err:
                self.errs[err] = self.errs.get(err, 0) + 1


SOFT = set()                                        # links that hang up by themselves (a parrot): reconnected, not counted as down
SOFT_TRIES = 5                                      # redials before an unattended run gives up on a node


def allowed(count, share, least):
    """Misses a check accepts: a share of the count, and never fewer than `least`."""
    return max(least, int(count * share))


def sampler(nodes, samples, stop, want, pause=None):
    """One status read every 2 s. Run one thread per address, or a silent address delays the others."""
    while not stop.is_set():
        if pause is not None and pause.is_set():      # the abuse phase stalls the node on purpose
            stop.wait(1)
            continue
        for n in nodes:
            t = time.time()
            try:
                j = n.status()
                sy = j["sys"]
                lk = [l for l in j.get("links", []) if l.get("node") in want]
                net = j.get("net") or {}
                rssi = net.get("rssi") if net.get("wifi_up", True) else None      # the node keeps the last value after a drop
                samples.append(dict(t=t, host=n.host, ok=True, rssi=rssi, up=j["uptime"], rr=sy.get("reset_reason", ""),
                                    free=sy["heap_int"], low=sy["heap_int_min"], big=sy.get("heap_int_largest", 0),
                                    dma=sy.get("heap_dma_largest", 0), ovr=sy["audio_overruns"], psram=sy["heap_psram"],
                                    lup=sum(l.get("state") == "up" for l in lk if l.get("node") not in SOFT),
                                    aup=sum(l.get("state") == "up" for l in lk), lrx=any(l.get("rx") for l in lk)))
            except Exception as e:
                samples.append(dict(t=t, host=n.host, ok=False, err=type(e).__name__))
        stop.wait(2)


def hammer(node, secs, workers, stats):
    end = time.time() + secs

    def work():
        while time.time() < end:
            t = time.time()
            try:
                s, _, _ = node.req("GET", random.choice(GET_PATHS if node.cookie else PUBLIC_PATHS))
                stats.add(s == 200, time.time() - t, "" if s == 200 else f"http {s}")
            except Exception as e:
                stats.add(False, time.time() - t, type(e).__name__)
    ts = [threading.Thread(target=work) for _ in range(workers)]
    [t.start() for t in ts]
    return ts


def ws_clients(node, secs, n):
    def work():
        try:
            s = socket.create_connection((node.host, 80), timeout=8)
            key = base64.b64encode(os.urandom(16)).decode()
            s.sendall((f"GET /ws HTTP/1.1\r\nHost: {node.host}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                       f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n"
                       f"Cookie: {node.cookie}\r\n\r\n").encode())
            end = time.time() + secs
            while time.time() < end:
                try:
                    if not s.recv(65536):
                        break
                except socket.timeout:
                    pass
            s.close()
        except OSError:
            pass
    ts = [threading.Thread(target=work) for _ in range(n)]
    [t.start() for t in ts]
    return ts


def socket_flood(node, count, hold):
    """More idle connections than httpd or lwIP allow: it must purge or refuse them, not wedge."""
    socks = []
    for _ in range(count):
        try:
            socks.append(socket.create_connection((node.host, 80), timeout=3))
        except OSError:
            pass
    time.sleep(hold)
    [s.close() for s in socks]
    t0 = time.time()
    while time.time() - t0 < 10:
        try:
            if node.status():
                return time.time() - t0
        except Exception:
            pass
        time.sleep(0.3)
    return None


def raw_http(host, method, path, body=b"", timeout=6, cookie=""):
    """One request on a fresh socket, with the body as raw bytes: for bad and oversized input."""
    c = http.client.HTTPConnection(host, 80, timeout=timeout)
    try:
        h = {"Content-Type": "application/json"}
        if cookie:
            h["Cookie"] = cookie
        c.request(method, path, body, h)
        r = c.getresponse()
        return r.status, r.read(400)
    finally:
        c.close()


SOCK_CAP = 7                                        # web.c max_open_sockets; the node cannot hold more
ABUSE_GET_AUTH = ["/api/config", "/api/ota", "/api/logs", "/api/sched", "/api/voice"]
ABUSE_POST_AUTH = [("/api/config", b"{}"), ("/api/sched", b"{}"), ("/api/voice/delete", b"{}")]
ABUSE_POST_DANGER = [("/api/reboot", b"{}"), ("/api/factory_reset", b"{}"),
                     ("/api/ota/install", b"{}"), ("/api/ota/switch", b"{}")]


def abuse_badjson(node):
    """Bad, wrong-typed and oversized bodies must get a 4xx, and the node must keep answering."""
    cases = [
        ("not json", "/api/config", b"hello"),
        ("null", "/api/config", b"null"),
        ("array", "/api/config", b"[1,2,3]"),
        ("wrong types", "/api/config", b'{"links":[{"node":[]}],"port":"x"}'),
        ("duplicate keys", "/api/sched", b'{"name":"a","name":"b"}'),
        ("deep nesting", "/api/sched", b"[" * 200 + b"]" * 200),
        ("6 KB string", "/api/sched", b'{"name":"' + b"9" * 6000 + b'"}'),
        ("16 KB junk", "/api/sched", b"{" + b"a" * 16384 + b"}"),
        ("over the 16 KB cap", "/api/sched", b"{" + b"a" * 20000 + b"}"),
        ("empty body", "/api/sched", b""),
    ]
    bad, codes = [], []
    for name, path, body in cases:
        try:
            s, _ = raw_http(node.host, "POST", path, body, cookie=node.cookie)
        except OSError as e:
            bad.append(f"{name}: {type(e).__name__}")
            continue
        codes.append(s)
        if s >= 500:
            bad.append(f"{name}: HTTP {s}")
    try:
        s, _, _ = node.req("GET", "/api/status")
    except OSError as e:
        s = type(e).__name__
    ok = s == 200
    return ("PASS" if ok and not bad else "FAIL",
            f"{len(cases)} bad bodies -> HTTP {sorted(set(codes))}; "
            + ("node answers after" if ok else "node stopped answering (" + str(s) + ")")
            + ("" if not bad else f"; faults {bad}"))


def abuse_noauth(host, danger):
    """Calls that need a login must be refused. Without --abuse-danger, nothing is reset or flashed."""
    probes = [("GET", p, b"") for p in ABUSE_GET_AUTH] + [("POST", p, b) for p, b in ABUSE_POST_AUTH]
    if danger:
        probes += [("POST", p, b) for p, b in ABUSE_POST_DANGER]
    bad, seen = [], []
    for m, p, b in probes:
        try:
            s, _ = raw_http(host, m, p, b)
        except OSError as e:
            bad.append(f"{m} {p}: {type(e).__name__}")
            continue
        seen.append(s)
        if s not in (401, 403):
            bad.append(f"{m} {p} -> HTTP {s}")
    detail = f"{len(probes)} calls without a login -> HTTP {sorted(set(seen))}"
    if not danger:
        detail += "; reboot, factory_reset and the OTA actions were not tried (--abuse-danger)"
    return ("PASS" if not bad else "FAIL", detail + ("" if not bad else f"; acted or answered: {bad}"))


def abuse_logins(host):
    """3 wrong passwords are below the node's limit of 5 per address, so the test must not lock us out."""
    codes = []
    for _ in range(3):
        try:
            codes.append(raw_http(host, "POST", "/api/login", b'{"password":"wrong-on-purpose"}')[0])
        except OSError as e:
            codes.append(type(e).__name__)
    refused = not any(c == 200 for c in codes)
    return ("PASS" if refused else "FAIL", f"3 wrong passwords -> HTTP {codes}")


def abuse_sessions(node):
    """The node keeps 4 sessions. More logins must push one out, and the node must stay up."""
    t = time.time()
    for _ in range(5):
        node._send("POST", "/api/login", {"password": node.password})
    s, _, _ = node.req("GET", "/api/status")       # logs in again if ours was the one pushed out
    dt = time.time() - t
    return ("PASS" if s == 200 else "FAIL", f"5 more logins, then status HTTP {s} after {dt:.1f}s")


def count_closed(socks, wait):
    """How many of these sockets the node closed (end of stream or reset) within wait seconds."""
    live = {s.fileno() for s in socks}
    end = time.time() + wait
    while live and time.time() < end:
        r, _, _ = select.select([s for s in socks if s.fileno() in live], [], [], 0.2)
        for s in r:
            try:
                if not s.recv(4096):
                    live.discard(s.fileno())
            except socket.timeout:
                pass
            except OSError:
                live.discard(s.fileno())
    return len(socks) - len(live)


def abuse_slow(node, n=8, hold=10):
    """More stopped readers than sockets (7): the node must close one, and answer while they are held."""
    socks = []
    for _ in range(n):
        try:
            s = socket.create_connection((node.host, 80), timeout=5)
        except OSError:
            continue
        s.settimeout(1)
        try:
            s.sendall((f"GET /api/dash?k=health HTTP/1.1\r\nHost: {node.host}\r\nCookie: {node.cookie}\r\n"
                       "Connection: keep-alive\r\n\r\n").encode())
            s.recv(16)                           # read a little, then stop reading
        except OSError:
            pass                                 # queued or refused: the socket is still open
        socks.append(s)
    time.sleep(hold)
    closed = count_closed(socks, 1.5)            # over the cap, the node drops the oldest socket
    t = time.time()
    try:
        s, _, _ = node.req("GET", "/api/status", timeout=8)   # asked while the readers still hold their sockets
    except OSError as e:
        s = type(e).__name__
    dt = time.time() - t
    [x.close() for x in socks]
    ok = s == 200 and closed > 0
    return ("PASS" if ok else "FAIL",
            f"{len(socks)} readers stopped reading, node closed {closed}; status {s} in {dt:.1f}s")


def abuse_ws(node, count=20, hold=2):
    """20 handshakes with 7 sockets: the node must refuse or drop some, and not hold all 20."""
    accepted = refused = 0
    socks = []
    for _ in range(count):
        try:
            s = socket.create_connection((node.host, 80), timeout=5)
            s.settimeout(1)
            key = base64.b64encode(os.urandom(16)).decode()
            s.sendall((f"GET /ws HTTP/1.1\r\nHost: {node.host}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                       f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\nCookie: {node.cookie}\r\n\r\n").encode())
            line = s.recv(64).split(b"\r\n")[0].decode(errors="replace")
        except OSError:
            refused += 1
            continue
        if " 101" in line:
            accepted += 1
            socks.append(s)
        else:
            refused += 1
            s.close()
    time.sleep(hold)
    closed = count_closed(socks, 1.0)
    open_n = accepted - closed
    try:
        s, _, _ = node.req("GET", "/api/status", timeout=8)
    except OSError as e:
        s = type(e).__name__
    [x.close() for x in socks]                  # the next step needs the sockets back
    time.sleep(1)
    ok = s == 200 and refused + closed > 0 and open_n <= SOCK_CAP
    return ("PASS" if ok else "FAIL",
            f"{count} handshakes: {accepted} accepted, {refused} refused, {closed} closed by the node, "
            f"{open_n} still open (cap {SOCK_CAP}); status after HTTP {s}")


def abuse_links(node):
    """With the table full, a name that resolves must be refused by the link code, not by the lookup.

    The links already up fill the table, or one the step makes itself. Then one more slot lets
    the same name link, which proves that it resolves.
    """
    bad, notes = [], []

    def link_state(nid):
        st = node.status() or {}
        for l in st.get("links", []):
            if l.get("node") == nid and l.get("kind") == "node":
                return l.get("state")
        return None

    def last_event(nid, after):
        st = node.status() or {}
        ev = [e for e in st.get("events", []) if e.get("node") == nid and e.get("id", 0) > after]
        return ev[-1] if ev else None

    def top_event_id():
        return max([e.get("id", 0) for e in (node.status() or {}).get("events", [])] or [0])

    def wait(pred, secs=25):
        end = time.time() + secs
        while time.time() < end:
            try:
                if pred():
                    return True
            except OSError:
                pass
            time.sleep(0.5)
        return False

    def drop(nid):
        try:
            node.req("POST", "/api/disconnect", {"node": nid})
        except OSError:
            pass
        return wait(lambda: link_state(nid) is None, 10)

    s, body, _ = node.req("GET", "/api/config")
    cfg = json.loads(body) if s == 200 else {}
    limit = cfg.get("max_links") or 0
    peers = [p.get("node") for p in (cfg.get("peers") or []) if p.get("node")]
    # the links already up fill the table; with none up, one of our own does it
    held = [l.get("node") for l in (node.status() or {}).get("links", []) if l.get("kind") == "node"]
    free = [p for p in peers if p not in held]
    hold = "" if held else ("4932" if "4932" in free else (free[0] if free else ""))
    refused = "1997" if "1997" in free and "1997" != hold else next((p for p in free if p != hold), "")
    if not refused or (not held and not hold) or limit < 1:
        return "FAIL", "needs max_links and a static peer that is not linked yet"
    try:
        room = len(held)
        if room == 0:
            node.req("POST", "/api/connect", {"node": hold, "mode": "M"})
            if not wait(lambda: link_state(hold) == "up"):
                return "FAIL", f"{hold} did not come up to fill the one slot: {last_event(hold, 0)}"
            room = 1
        s1, _, _ = node.req("POST", "/api/config", {"max_links": room})
        if s1 != 200:
            return "FAIL", f"could not set max_links to {room} (HTTP {s1})"
        first = top_event_id()
        node.req("POST", "/api/connect", {"node": refused, "mode": "M"})
        wait(lambda: (last_event(refused, first) or {}).get("ok") is False)
        ev = last_event(refused, first) or {}
        reason = ev.get("msg", "")
        if reason != f"no free link (limit is {room})":
            bad.append(f"{refused}: answer was '{reason or 'no event'}', not the link limit")
        else:
            notes.append(f"{refused} refused by the link code: {reason}")
        # one more slot, so the same name can link: that proves it resolves
        node.req("POST", "/api/config", {"max_links": room + 1})
        node.req("POST", "/api/connect", {"node": refused, "mode": "M"})
        if not wait(lambda: link_state(refused) == "up"):
            bad.append(f"{refused} did not link with a free slot, so its name is not proven to resolve")
        else:
            notes.append(f"{refused} resolves: it came up with a free slot")
            drop(refused)
    finally:
        node.req("POST", "/api/config", {"max_links": limit})
        if hold:
            node.req("POST", "/api/disconnect", {"node": hold})
        node.req("POST", "/api/disconnect", {"node": refused})
    try:
        s, body, _ = node.req("GET", "/api/config")
        now = json.loads(body).get("max_links") if s == 200 else None
    except (OSError, ValueError):
        now = None
    if now != limit:
        bad.append(f"max_links not restored (now {now}, wanted {limit})")
    try:
        s, _, _ = node.req("GET", "/api/status")
    except OSError as e:
        s = type(e).__name__
    ok = not bad and s == 200
    return ("PASS" if ok else "FAIL",
            ("; ".join(notes) if ok else f"{bad}") + f"; status after HTTP {s}")


def abuse_ota_bad(node):
    """A junk image must be refused and the running firmware must stay (danger flag only)."""
    try:
        s, b = raw_http(node.host, "POST", "/api/ota", os.urandom(2048), timeout=15, cookie=node.cookie)
    except OSError as e:
        return "FAIL", f"junk image: {type(e).__name__}"
    try:
        s2, _, _ = node.req("GET", "/api/status")
    except OSError as e:
        s2 = type(e).__name__
    return ("PASS" if 400 <= s < 500 and s2 == 200 else "FAIL",
            f"2 KB junk image -> HTTP {s} {b[:40].decode(errors='replace')}; status after HTTP {s2}")


def abuse_phase(node, danger, out):
    """The misuse phase: one test at a time, and a fault in one must not stop the others."""
    def go(name, fn):
        try:
            state, detail = fn()
        except Exception as e:
            state, detail = "FAIL", f"{type(e).__name__}: {e}"
        out.append((name, state, detail))
        log(f"{state:4} {name}: {detail}")

    go("9a. abuse: bad and oversized JSON", lambda: abuse_badjson(node))
    go("9b. abuse: privileged calls without a login", lambda: abuse_noauth(node.host, danger))
    go("9c. abuse: 3 wrong passwords", lambda: abuse_logins(node.host))
    if not node.cookie:
        log("9d+ abuse: the session, slow-reader, websocket, bad-link and OTA tests need --password")
        return
    go("9d. abuse: 5 more logins (node keeps 4)", lambda: abuse_sessions(node))
    go("9e. abuse: 3 clients that stop reading", lambda: abuse_slow(node))
    go("9f. abuse: 20 websocket handshakes", lambda: abuse_ws(node))
    go("9g. abuse: link refusal after a name resolves", lambda: abuse_links(node))
    if danger:
        go("9h. abuse: junk OTA image", lambda: abuse_ota_bad(node))
    else:
        log("9h. abuse: junk OTA image skipped (--abuse-danger)")


def log(*a):
    print(time.strftime("%H:%M:%S"), *a, flush=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", action="append", required=True, help="repeat for Ethernet and Wi-Fi addresses")
    ap.add_argument("--password", default=os.environ.get("NODE_PW", ""))
    ap.add_argument("--com", help="serial port, to watch the console for allocation failures")
    ap.add_argument("--soak", type=float, default=30, help="minutes of steady load at the end")
    ap.add_argument("--quick", action="store_true", help="short run (~2 min) to check the script itself")
    ap.add_argument("--link", action="append", default=[], help="node number to link to; repeat for several")
    ap.add_argument("--reconnect", action="append", default=[], help="a --link node that hangs up by itself (a parrot); reconnect it and do not count its gaps")
    ap.add_argument("--link-mode", choices=["M", "T"], default="M", help="M monitor (default), T transceive")
    ap.add_argument("--audio", action="store_true", help="tone round trips through a parrot link, and during the soak")
    ap.add_argument("--audio-dtmf", help="with --audio: send these DTMF digits to the hub (e.g. '*722', the time) and wait for its reply, instead of a tone")
    ap.add_argument("--parrot-digits", help="DTMF to send the first transceive link at link-up, e.g. 921")
    ap.add_argument("--ptt", action="store_true")
    ap.add_argument("--detect", action="store_true")
    ap.add_argument("--serial-tcp", action="store_true")
    ap.add_argument("--abuse", action="store_true",
                    help="add one misuse phase: bad JSON, calls without a login, extra logins, slow readers, "
                         "websocket flood, bad links, wrong passwords")
    ap.add_argument("--abuse-danger", action="store_true",
                    help="with --abuse: also try reboot, factory_reset and the OTA actions without a login, "
                         "and upload a junk image; the unit may go away")
    a = ap.parse_args()
    phase = 8 if a.quick else 45
    soak = 0.5 if a.quick else a.soak

    modes = {}
    for item in a.link:
        n_, _, m_ = item.partition(":")
        modes[n_] = m_.upper() if m_ else a.link_mode
    a.link = list(modes)
    SOFT.update(a.reconnect)
    need = len(a.link) - len(SOFT & set(a.link))      # links that must stay up
    tx_links = [n_ for n_, m_ in modes.items() if m_ == "T"]
    if a.audio and not tx_links:
        sys.exit("--audio needs a transceive link, e.g. --link 634930:T")
    if a.link and not a.password:
        sys.exit("--link needs --password (connecting is a logged-in action)")
    nodes = [Node(h, a.password) for h in a.host]
    main_node = nodes[0]
    samples, stop, bad_lines, stall_lines = [], threading.Event(), [], []
    pause = threading.Event()
    for n in nodes:
        threading.Thread(target=sampler, args=([n], samples, stop, set(a.link), pause), daemon=True).start()
    began, wifi = time.time(), netwatch.ConsoleWifi()
    if a.com:
        import serial
        ser = serial.Serial()
        ser.port, ser.baudrate, ser.timeout = a.com, 115200, 0.5
        ser.dtr = ser.rts = False                  # opening the port must not reset the board

        def watch():
            ser.open()
            full = open("loadtest-console.log", "w", encoding="utf-8")      # everything the board printed, for a crash
            while not stop.is_set():
                line = ser.readline().decode(errors="replace").strip()
                if netwatch.serve_reset(ser):
                    log("console: reset the board over RTS (asked by the watchdog)")
                full.write(line + chr(10))
                full.flush()
                wifi.feed(line)
                if BAD_LOG.search(line):
                    bad_lines.append((time.time(), line))
                elif STALL_LOG.search(line):
                    stall_lines.append(line)
        threading.Thread(target=watch, daemon=True).start()

    probe = netwatch.Probe(a.host, stop)
    time.sleep(6)
    base = [s for s in samples if s["ok"] and s["host"] == main_node.host]
    if not base:
        sys.exit("no baseline: node unreachable or login needed")
    b = statistics.median(s["free"] for s in base)
    ovr0, up0, rr0 = base[-1]["ovr"], base[-1]["up"], base[-1]["rr"]
    log(f"baseline: internal free {b/1024:.1f} KB, largest block {base[-1]['big']/1024:.1f} KB, "
        f"uptime {up0}s, reset '{rr0}'")
    http_stats = Stats()
    host_stats = {n.host: Stats() for n in nodes[1:]}      # requests over the other addresses, judged on their own
    host_stats[main_node.host] = http_stats
    flood_recover = []
    abuse_out = []                                  # (name, PASS/FAIL, detail) from --abuse
    b_links = b                                    # the level to compare the soak against
    link_t0 = None

    def main_ok():
        return [s for s in samples if s["ok"] and s["host"] == main_node.host]

    def connect_links():
        nonlocal b_links, link_t0
        atexit.register(drop_links)                # Ctrl-C or a crash must not leave real nodes linked
        for n in a.link:
            main_node.req("POST", "/api/connect", {"node": n, "mode": modes[n]})
        link_t0 = time.time()
        if a.link:
            threading.Thread(target=keep_links, daemon=True).start()
        end = time.time() + 45
        while time.time() < end:
            time.sleep(2)
            if main_ok() and main_ok()[-1]["lup"] == need:
                break
        time.sleep(6)
        last = main_ok()[-4:]
        b_links = statistics.median(s["free"] for s in last)
        got = last[-1]["lup"]
        if a.parrot_digits and tx_links:
            log("sending", a.parrot_digits, "to", tx_links[0], ":", main_node.req("POST", "/api/link_dtmf", {"node": tx_links[0], "digits": a.parrot_digits})[0])
            time.sleep(3)
        log(f"links up: {got}/{len(a.link)}; internal free with links {b_links/1024:.1f} KB "
            f"({(b - b_links)/1024:.1f} KB used by the links)")

    audio_res = []                                  # (link keyed, audio came back, time)

    def link_flags():
        try:
            status = main_node.status() or {}
        except (OSError, ValueError, http.client.HTTPException):    # one lost read is not a lost tone: poll again
            status = {}
        for l in status.get("links", []):
            if l.get("node") == tx_links[0]:
                return bool(l.get("rx")), bool(l.get("tx"))
        return False, False

    def tone_roundtrip(secs=2, wait=12):
        """Send a tone (or DTMF) and record whether we keyed the link and whether anything came back."""
        try:
            _tone_roundtrip(secs, wait)
        except (OSError, http.client.HTTPException) as e:    # a stalled node must fail the check, not kill the test
            log("tone round trip failed:", e)
            audio_res.append((False, False, time.time()))

    def _tone_roundtrip(secs, wait):
        keyed = echoed = False
        t0 = time.time()
        if a.audio_dtmf:                             # digits are not sent twice: the hub would act on both
            main_node.req("POST", "/api/link_dtmf", {"node": tx_links[0], "digits": a.audio_dtmf})
        else:
            try:
                main_node.req("POST", "/api/link_test", {"seconds": secs})
            except (OSError, http.client.HTTPException):    # a second tone request only restarts the tone
                time.sleep(1)
                main_node.req("POST", "/api/link_test", {"seconds": secs})
            t0 = time.time()
        while time.time() - t0 < wait:
            rx, tx = link_flags()
            keyed |= tx
            echoed |= rx
            time.sleep(0.25)
        audio_res.append((keyed, echoed, t0))

    def tone_every(period, until):
        def work():
            while time.time() < until:
                tone_roundtrip()
                time.sleep(max(period - 5, 1))
        t = threading.Thread(target=work)
        t.start()
        return [t]

    def keep_links():
        # Any link that leaves the table is dialed again. A --reconnect link's gap is
        # not counted as down; a normal link's gap still counts in "links stayed up".
        # An unattended run must not redial a dead node all night: each connect makes the
        # far node announce it. Give up on a node after SOFT_TRIES in a row.
        wanted = set(a.link)
        tries, gave_up = {}, set()
        while not stop.is_set():
            stop.wait(15)
            try:
                st = {l.get("node"): l.get("state") for l in (main_node.status() or {}).get("links", [])}
                up = {n for n, s in st.items() if s == "up"}
                busy = {n for n, s in st.items() if s in ("lookup", "calling", "auth", "closing")}
                for n in up & wanted:
                    tries[n] = 0
                for n in wanted - up - busy:
                    if n in gave_up:
                        continue
                    s, _, _ = main_node.req("POST", "/api/connect", {"node": n, "mode": modes[n]})
                    if s != 200:            # the node refused the request: not the far node's fault
                        log(f"redial of {n} answered HTTP {s}; not counted")
                        continue
                    REDIALS.append((n, time.time()))
                    log("reconnecting", n)
                    tries[n] = tries.get(n, 0) + 1
                    if tries[n] > SOFT_TRIES:
                        gave_up.add(n)
                        log(f"giving up on {n} after {SOFT_TRIES} redials; not dialing it again this run")
            except Exception:
                pass

    def drop_links():
        for n in a.link:
            try:
                main_node.req("POST", "/api/disconnect", {"node": n})
            except Exception:
                pass

    def run(name, fn):
        log("phase:", name)
        before = dict(http_stats.errs)
        try:
            fn()
        except Exception as e:      # one dropped request must not end a multi-hour soak
            k = type(e).__name__; http_stats.errs[k] = http_stats.errs.get(k, 0) + 1
            log(f"  phase {name} stopped early: {type(e).__name__}: {e}")
        new = {k: v - before.get(k, 0) for k, v in http_stats.errs.items() if v > before.get(k, 0)}
        if new:
            log("  HTTP errors in this phase:", new)

    def join(ts):
        [t.join() for t in ts]

    if a.link:
        run(f"0. connect {len(a.link)} node(s) in mode {a.link_mode}", connect_links)
    run("1. HTTP, 3 clients", lambda: join(hammer(main_node, phase, 3, http_stats)))
    # The web server holds 7 connections and closes the oldest when an 8th arrives (a reset for whoever was
    # mid-request). Each request here is a new socket and a closed one lingers briefly, plus the status
    # sampler: so keep clients + websockets to 5, or the test measures that limit and not a fault.
    run("2. HTTP, 2 clients + 3 websockets", lambda: join(hammer(main_node, phase, 2, http_stats) + ws_clients(main_node, phase, 3)))
    run("3. idle-connection flood (30 sockets)", lambda: flood_recover.append(socket_flood(main_node, 30, 6)))
    if main_node.cookie:
      run("4. settings write churn", lambda: [main_node.req("POST", "/api/config", json.loads(main_node.req("GET", "/api/config")[1])) or time.sleep(1)
                                           for _ in range(5 if a.quick else 20)])
    else:
        log("phase 4 (settings write churn) skipped: needs --password; HTTP phases use the public pages only")
    if len(nodes) > 1:                                   # 2 + 2 clients: each address also has its own status sampler
        run("5. both networks at once", lambda: join(hammer(nodes[0], phase, 2, http_stats)
                                                     + hammer(nodes[1], phase, 2, host_stats[nodes[1].host])))
    if a.audio:
        def audio_phase():
            for _ in range(3 if a.quick else 8):
                tone_roundtrip()
        run("5b. tone round trips to the parrot, idle", audio_phase)
        run("5c. tone round trips while 2 HTTP clients + 3 websockets run", lambda: join(
            hammer(main_node, 20 if a.quick else 90, 2, http_stats) + ws_clients(main_node, 20 if a.quick else 90, 3)
            + tone_every(20, time.time() + (20 if a.quick else 90))))
    if a.ptt:
        def ptt():
            for p in (1, 2):
                main_node.req("POST", "/api/ptt_test", {"port": p})
                join(hammer(main_node, 10, 3, http_stats))
        run("6. PTT test on each port under HTTP load", ptt)
    if a.detect:
        def detect():
            for _ in range(3):
                main_node.req("POST", "/api/cat/detect", {})
                while json.loads(main_node.req("GET", "/api/cat/detect")[1])["running"]:
                    time.sleep(1)
        run("7. Detect radio x3", detect)
    if a.serial_tcp:
        def tcp():
            for _ in range(10):
                try:
                    s = socket.create_connection((main_node.host, 4001), timeout=3)
                    s.sendall(b"\x00" * 64)
                    time.sleep(0.3)
                    s.close()
                except OSError:
                    pass
        run("8. serial TCP connect/close x10", tcp)
    if a.abuse:
        def abuse_run():
            pause.set()                                  # a stalled node must not fail the reachable check
            try:
                abuse_phase(main_node, a.abuse_danger, abuse_out)
            finally:
                pause.clear()
                time.sleep(5)                            # let the node free the sockets the phase left
        run("9. abuse traffic (one phase, opt-in)", abuse_run)

    soak_from = time.time()

    def soak_load():
        if len(nodes) == 1:
            return hammer(main_node, soak * 60, 3, http_stats)
        # one client on each network, so both paths carry the same load; the extra sampler takes the third socket
        return hammer(main_node, soak * 60, 1, http_stats) + hammer(nodes[1], soak * 60, 1, host_stats[nodes[1].host])
    clients = "3 HTTP clients" if len(nodes) == 1 else "1 HTTP client on each network"
    run(f"soak {soak:g} min: {clients} + 2 websockets", lambda: join(soak_load() + ws_clients(main_node, soak * 60, 2)
                                                                               + (tone_every(60, time.time() + soak * 60) if a.audio else [])))
    soak_to = time.time()
    if a.link:
        drop_links()
    log("cooldown 30 s")
    time.sleep(30)
    stop.set()
    time.sleep(0.5)

    # ---- verdicts ----
    ok = [s for s in samples if s["ok"]]
    res = []

    def check(name, state, detail):
        res.append(state)
        log(f"{state:4} {name}: {detail}")

    if not ok:
        sys.exit("no samples")

    # An address that dropped out while another one answered is a network fault. Its outages, with time
    # for a lost link to be dialed again, also explain the links and tones that failed inside them.
    reach, windows = {}, []
    for h in a.host:
        hs = [s for s in samples if s["host"] == h]
        lost, gap, run0 = sum(not s["ok"] for s in hs), 0.0, None
        for s in hs:
            if s["ok"]:
                run0 = None
            else:
                run0 = s["t"] if run0 is None else run0
                gap = max(gap, s["t"] - run0 + 2)
        reach[h] = dict(total=len(hs), lost=lost, gap=gap, lost_ok=bool(hs) and lost <= allowed(len(hs), MISS_SHARE, MISS_MIN),
                        gap_ok=gap <= OUTAGE_MAX)
    for h in a.host:
        r, others = reach[h], [o for o in a.host if o != h]
        paths = netwatch.path_outages(samples, h, others)
        # the path is to blame only if another address stayed good and no long outage hit all of them
        r["path"] = (not (r["lost_ok"] and r["gap_ok"]) and any(reach[o]["lost_ok"] and reach[o]["gap_ok"] for o in others)
                     and len(paths) == len(netwatch.outages(samples, h)))
        windows += [(t0 - 5, t1 + 60) for t0, t1 in paths]

    def in_window(t):
        return any(t0 <= t <= t1 for t0, t1 in windows)

    def blame(h, good):
        return "PASS" if good else "WARN" if reach[h]["path"] else "FAIL"

    marks = netwatch.restarts(began)
    boots = netwatch.reboots(main_ok(), marks)
    # the restart can fall between two samples with a higher uptime after it; the reset reason still shows it
    unexplained = [t for t, ours in boots if not ours] or (not boots and any(s["rr"] != rr0 for s in ok))
    check("no reboot", "FAIL" if unexplained else "WARN" if boots else "PASS",
          f"uptime {up0}s -> {main_ok()[-1]['up']}s"
          + (f"; booted at {', '.join(netwatch.clock(t) for t, _ in boots)}" if boots else "")
          + ("; the test's own watchdog restarted it, not a crash" if boots and not unexplained else ""))
    low = min(s["low"] for s in ok)
    check("internal RAM low-water mark", "PASS" if low >= HEAP_MIN_PASS else "WARN" if low >= HEAP_MIN_WARN else "FAIL",
          f"{low/1024:.1f} KB (pass >= {HEAP_MIN_PASS//1024}, fail < {HEAP_MIN_WARN//1024})")
    big = [s["dma"] for s in ok if s["dma"]]
    if big:
        check("largest DMA block", "PASS" if min(big) >= DMA_LARGEST_MIN else "FAIL",
              f"never below {min(big)} B (needs >= {DMA_LARGEST_MIN})")
    soak_s = [s["free"] for s in ok if s["host"] == main_node.host and soak_from + soak * 30 <= s["t"] <= soak_to]
    after = [s["free"] for s in ok if s["host"] == main_node.host and s["t"] > soak_to + 15]
    if len(soak_s) > 4:
        n = len(soak_s)
        slope = (statistics.mean(soak_s[n // 2:]) - statistics.mean(soak_s[:n // 2])) / max(soak * 30, 1) * 60
        drop = b_links - statistics.median(soak_s[n // 2:])
        check("leak during soak", "PASS" if drop <= LEAK_MAX and (slope > -200 or soak < 5) else "FAIL",   # a trend needs minutes of samples
              f"{drop/1024:+.1f} KB vs level after connecting, trend {slope:+.0f} B/min over the 2nd half")
    if after:
        d = b - statistics.median(after)
        check("recovery after load", "PASS" if d <= RECOVER_MAX else "FAIL", f"{d/1024:+.1f} KB vs baseline 15-30 s after")
    if a.link:
        ls = [s for s in ok if s["host"] == main_node.host and link_t0 and link_t0 + 45 < s["t"] <= soak_to]
        if need:
            full = sum(s["lup"] == need for s in ls) / max(len(ls), 1)
            want = f"all {need} up"
        else:
            # every link is a --reconnect link, so none is required to stay up; one must still be up
            full = sum(s.get("aup", 0) >= 1 for s in ls) / max(len(ls), 1)
            want = f"at least 1 of {len(a.link)} up (all are --reconnect links)"
        last_ok = bool(ls) and (ls[-1].get("lup") == need if need else ls[-1].get("aup", 0) >= 1)
        out_ = [s for s in ls if not in_window(s["t"])]
        full_out = sum((s["lup"] == need) if need else s.get("aup", 0) >= 1 for s in out_) / max(len(out_), 1)
        excused = bool(windows) and last_ok and len(out_) >= len(ls) / 2 and full_out >= .98
        dialed = ", ".join(f"{n} x{sum(1 for x, _ in REDIALS if x == n)}" for n in a.link if any(x == n for x, _ in REDIALS))
        check("links stayed up", "PASS" if ls and full >= .98 and last_ok else "WARN" if excused else "FAIL",
              f"{want} in {full:.1%} of {len(ls)} samples; last {ls[-1].get('aup', 0) if ls else '?'} up"
              + (f"; {full_out:.1%} outside the network outages" if windows else "")
              + (f"; redials: {dialed}" if dialed else ""))
        heard = sum(s["lrx"] for s in ls)
        log(f"info: audio was arriving from a link in {heard} of {len(ls)} samples (~{heard * 2} s)" + ("" if heard else
            " (no traffic: key a phone on the hub during the run to exercise receive audio)"))
    if a.audio:
        sent = sum(r[0] for r in audio_res)
        echoes = sum(r[1] for r in audio_res)
        clear = [r for r in audio_res if not in_window(r[2])]
        clear_miss = sum(not r[0] for r in clear)

        def tones_ok(count, miss):
            return count > miss and miss <= allowed(count, TONE_SHARE, TONE_MIN)
        linked = max([s.get("aup", 0) for s in ok if s["host"] == main_node.host] or [0]) if a.link else 1
        if a.link and not linked:
            # no link was up, so keying cannot work: the count would say nothing about the node
            check("tones transmitted", "WARN",
                  f"{sent}/{len(audio_res)} keyed, but no link was up in any sample: the keying was not measured")
        else:
            excused = bool(windows) and len(clear) >= len(audio_res) / 2 and tones_ok(len(clear), clear_miss)
            check("tones transmitted", "PASS" if tones_ok(len(audio_res), len(audio_res) - sent) else "WARN" if excused else "FAIL",
                  f"{sent}/{len(audio_res)} keyed the link to {tx_links[0]}; {echoes} came back (an echo needs a parrot, so not required)"
                  + (f"; {len(clear) - clear_miss}/{len(clear)} keyed outside the network outages" if windows else ""))
    check("audio overruns", "PASS" if ok[-1]["ovr"] == ovr0 else "FAIL", f"{ovr0} -> {ok[-1]['ovr']}")
    web = {}
    for h, hst in host_stats.items():
        tot = hst.ok + hst.fail
        if tot or h == main_node.host:                 # a third address gets status reads only
            p99 = sorted(hst.lat)[int(len(hst.lat) * .99) - 1] if hst.lat else 0
            rate = hst.ok / tot if tot else 0
            web[h] = (rate >= .995 and p99 < 5, f"{hst.ok}/{tot} ok ({rate:.2%}), p99 {p99:.2f}s, errors {hst.errs or 'none'}")
    for h in a.host:
        if h in web:
            good, text = web[h]
            # a web server fault shows on every address; one bad address next to a good one is its network
            other = any(web[o][0] and reach[o]["lost_ok"] and reach[o]["gap_ok"] for o in web if o != h)
            check("HTTP success" + (f" on {h}" if len(a.host) > 1 else ""), "PASS" if good else "WARN" if other else "FAIL",
                  text + ("; the other address was fine, so this address only" if other and not good else ""))
    if RELOGINS:
        log(f"info: the node dropped this login session {len(RELOGINS)} time(s); logged in again each time")
    check("flood recovery", "PASS" if flood_recover and flood_recover[0] is not None and flood_recover[0] < 10 else "FAIL",
          f"status answered {flood_recover[0]:.1f}s after the sockets closed" if flood_recover and flood_recover[0] is not None else "never answered")
    for h in a.host:
        r = reach[h]
        why = "; " + netwatch.why_one_address(probe, h, netwatch.outages(samples, h)) if r["path"] else ""
        check(f"reachable on {h}", blame(h, r["lost_ok"]),
              f"{1 - r['lost'] / max(r['total'], 1):.1%} of samples, {r['lost']} missed "
              f"(limit {allowed(r['total'], MISS_SHARE, MISS_MIN)})" + ("" if r["lost_ok"] else why))
        check(f"longest outage on {h}", blame(h, r["gap_ok"]),
              f"{r['gap']:.0f} s without a status answer (limit {OUTAGE_MAX} s)" + ("" if r["gap_ok"] else why))
    netwatch.report(log, probe, samples, main_node.host, a.host[1:])
    for name, state, detail in abuse_out:
        check(name, state, detail)
    if a.com:
        wifi.report(log)
        ours = [x for t, x in bad_lines if "rst:0x" in x and netwatch.by_watchdog(t, marks)]     # the boot line of our own restart
        bad = [x for t, x in bad_lines if not ("rst:0x" in x and netwatch.by_watchdog(t, marks))]
        check("console clean", "FAIL" if bad else "PASS", f"{len(bad)} bad lines" + (": " + bad[0][:90] if bad else "")
              + (f"; {len(ours)} boot line(s) from the test's own watchdog not counted" if ours else ""))
        check("web server stalls", ("WARN" if a.abuse else "FAIL") if len(stall_lines) > STALL_MAX else "PASS",
              f"{len(stall_lines)} queue-full or websocket-send lines (limit {STALL_MAX})"
              + (": " + stall_lines[0][:90] if stall_lines else ""))
    print("\nRESULT:", "FAIL" if "FAIL" in res else "PASS with warnings" if "WARN" in res else "PASS")
    sys.exit(1 if "FAIL" in res else 0)


if __name__ == "__main__":
    main()
