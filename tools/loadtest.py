#!/usr/bin/env python3
"""Memory load test for a running node. Python 3 standard library only
(pyserial is optional: it watches the console for allocation failures).

  python tools/loadtest.py --host 192.168.0.13 --host 10.80.211.251 \
      --password SECRET --com COM28 [--soak 30] [--ptt] [--detect] [--serial-tcp]

Every --host must be reachable from this computer, or its "reachable" check fails.
Without --password only the public dashboard pages are used and settings-write churn is skipped.
Reboot the node first: heap_int_min is a low-water mark since boot, so a
fresh boot makes it describe this test only. Exits 1 if any check fails.
--ptt keys the radio ports for 10 s each; --detect probes the CAT port;
--serial-tcp needs the TCP pass-through on. All three are off by default.

--link NODE (repeat) connects those nodes for the whole test, so every phase runs with
live IAX links, and drops them at the end. Needs --password. The default mode is monitor
(receive only: this node sends them no audio), but each node still announces the
connection to its own users, so tell their owners first. --link-mode T makes it
transceive, which also sends this node's receive audio to them. Give one node its own mode
with NODE:M or NODE:T (for example --link 634930:T --link 4932:M).

--audio sends a 1 kHz tone (the node's /api/link_test) to every transceive link and checks
that audio comes back; it needs a link to a parrot node (a hub in parrot mode), and never
sends to a monitor-mode link. --parrot-digits DIGITS sends those DTMF digits to the first
transceive link when it comes up, to switch its parrot on (what they are depends on its rpt.conf).
"""
import argparse, atexit, base64, http.client, json, os, random, re, socket, statistics, sys, threading, time

BAD_LOG = re.compile(r"Failed to allocate|spi transmit failed|write frame failed|Guru Meditation|abort\(\)|Backtrace:|"
                     r"rst:0x|task_wdt|Task watchdog|out of memory|malloc failed|CORRUPT HEAP", re.I)
GET_PATHS = ["/api/status", "/api/config", "/api/logs", "/api/dash?k=health", "/api/dash?k=act", "/api/sched",
             "/api/schema", "/api/actions", "/"]
PUBLIC_PATHS = ["/api/status", "/api/session", "/api/dash?k=health", "/api/dash?k=act", "/"]   # no login needed with public_dash
HEAP_MIN_PASS, HEAP_MIN_WARN = 8192, 4096     # internal RAM low-water mark
DMA_LARGEST_MIN = 2048                        # one Ethernet frame is ~1.6 KB
LEAK_MAX = 3072                               # bytes lower than baseline after the soak
RECOVER_MAX = 2048                            # bytes below baseline 30 s after the load stops


class Node:
    def __init__(self, host, password):
        self.host, self.cookie = host, ""
        if password:
            _, _, hdr = self.req("POST", "/api/login", {"password": password})
            m = re.search(r"(\w+=[0-9a-f]+)", hdr.get("set-cookie", ""))
            if not m:
                sys.exit(f"{host}: login failed")
            self.cookie = m.group(1)

    def req(self, method, path, body=None, timeout=8):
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


def sampler(nodes, samples, stop, want):
    while not stop.is_set():
        for n in nodes:
            t = time.time()
            try:
                j = n.status()
                sy = j["sys"]
                lk = [l for l in j.get("links", []) if l.get("node") in want]
                samples.append(dict(t=t, host=n.host, ok=True, up=j["uptime"], rr=sy.get("reset_reason", ""),
                                    free=sy["heap_int"], low=sy["heap_int_min"], big=sy.get("heap_int_largest", 0),
                                    dma=sy.get("heap_dma_largest", 0), ovr=sy["audio_overruns"], psram=sy["heap_psram"],
                                    lup=sum(l.get("state") == "up" for l in lk if l.get("node") not in SOFT), lrx=any(l.get("rx") for l in lk)))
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
    samples, stop, bad_lines = [], threading.Event(), []
    threading.Thread(target=sampler, args=(nodes, samples, stop, set(a.link)), daemon=True).start()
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
                full.write(line + chr(10))
                full.flush()
                if BAD_LOG.search(line):
                    bad_lines.append(line)
        threading.Thread(target=watch, daemon=True).start()

    time.sleep(6)
    base = [s for s in samples if s["ok"] and s["host"] == main_node.host]
    if not base:
        sys.exit("no baseline: node unreachable or login needed")
    b = statistics.median(s["free"] for s in base)
    ovr0, up0, rr0 = base[-1]["ovr"], base[-1]["up"], base[-1]["rr"]
    log(f"baseline: internal free {b/1024:.1f} KB, largest block {base[-1]['big']/1024:.1f} KB, "
        f"uptime {up0}s, reset '{rr0}'")
    http_stats = Stats()
    flood_recover = []
    b_links = b                                    # the level to compare the soak against
    link_t0 = None

    def connect_links():
        nonlocal b_links, link_t0
        atexit.register(drop_links)                # Ctrl-C or a crash must not leave real nodes linked
        for n in a.link:
            main_node.req("POST", "/api/connect", {"node": n, "mode": modes[n]})
        link_t0 = time.time()
        if SOFT:
            threading.Thread(target=keep_soft_links, daemon=True).start()
        end = time.time() + 45
        while time.time() < end:
            time.sleep(2)
            if samples and samples[-1].get("lup") == need:
                break
        time.sleep(6)
        b_links = statistics.median(s["free"] for s in samples[-4:] if s["ok"])
        got = samples[-1].get("lup", 0)
        if a.parrot_digits and tx_links:
            log("sending", a.parrot_digits, "to", tx_links[0], ":", main_node.req("POST", "/api/link_dtmf", {"node": tx_links[0], "digits": a.parrot_digits})[0])
            time.sleep(3)
        log(f"links up: {got}/{len(a.link)}; internal free with links {b_links/1024:.1f} KB "
            f"({(b - b_links)/1024:.1f} KB used by the links)")

    audio_res = []                                  # (heard, seconds to first audio)

    def link_flags():
        for l in (main_node.status() or {}).get("links", []):
            if l.get("node") == tx_links[0]:
                return bool(l.get("rx")), bool(l.get("tx"))
        return False, False

    def tone_roundtrip(secs=2, wait=12):
        """Send a tone (or DTMF) and record whether we keyed the link and whether anything came back."""
        try:
            _tone_roundtrip(secs, wait)
        except OSError as e:                        # a stalled node must fail the check, not kill the test
            log("tone round trip failed:", e)
            audio_res.append((False, False))

    def _tone_roundtrip(secs, wait):
        keyed = echoed = False
        t0 = time.time()
        if a.audio_dtmf:
            main_node.req("POST", "/api/link_dtmf", {"node": tx_links[0], "digits": a.audio_dtmf})
        else:
            main_node.req("POST", "/api/link_test", {"seconds": secs})
        while time.time() - t0 < wait:
            rx, tx = link_flags()
            keyed |= tx
            echoed |= rx
            time.sleep(0.25)
        audio_res.append((keyed, echoed))

    def tone_every(period, until):
        def work():
            while time.time() < until:
                tone_roundtrip()
                time.sleep(max(period - 5, 1))
        t = threading.Thread(target=work)
        t.start()
        return [t]

    def keep_soft_links():
        while not stop.is_set():
            stop.wait(15)
            try:
                up = {l.get("node") for l in (main_node.status() or {}).get("links", []) if l.get("state") == "up"}
                for n in SOFT - up:
                    log("reconnecting", n)
                    main_node.req("POST", "/api/connect", {"node": n, "mode": modes[n]})
            except OSError:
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
        fn()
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
    if len(nodes) > 1:
        run("5. both networks at once", lambda: join(hammer(nodes[0], phase, 3, http_stats) + hammer(nodes[1], phase, 3, http_stats)))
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

    soak_from = time.time()
    run(f"soak {soak:g} min: 3 HTTP clients + 2 websockets", lambda: join(hammer(main_node, soak * 60, 3, http_stats) + ws_clients(main_node, soak * 60, 2)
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
    rebooted = any(s["up"] < p["up"] for p, s in zip(ok, ok[1:]) if p["host"] == s["host"]) or any(s["rr"] != rr0 for s in ok)
    check("no reboot", "FAIL" if rebooted else "PASS", f"uptime {up0}s -> {ok[-1]['up']}s")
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
        full = sum(s["lup"] == need for s in ls) / max(len(ls), 1)
        check("links stayed up", "PASS" if full >= .98 else "FAIL",
              f"all {need} up in {full:.1%} of samples; last {ls[-1]['lup'] if ls else '?'} up")
        heard = sum(s["lrx"] for s in ls)
        log(f"info: audio was arriving from a link in {heard} of {len(ls)} samples (~{heard * 2} s)" + ("" if heard else
            " (no traffic: key a phone on the hub during the run to exercise receive audio)"))
    if a.audio:
        sent = sum(k for k, _ in audio_res)
        echoes = sum(e for _, e in audio_res)
        check("tones transmitted", "PASS" if audio_res and sent / len(audio_res) >= .95 else "FAIL",
              f"{sent}/{len(audio_res)} keyed the link to {tx_links[0]}; {echoes} came back (an echo needs a parrot, so not required)")
    check("audio overruns", "PASS" if ok[-1]["ovr"] == ovr0 else "FAIL", f"{ovr0} -> {ok[-1]['ovr']}")
    tot = http_stats.ok + http_stats.fail
    p99 = sorted(http_stats.lat)[int(len(http_stats.lat) * .99) - 1] if http_stats.lat else 0
    rate = http_stats.ok / tot if tot else 0
    check("HTTP success", "PASS" if rate >= .995 and p99 < 5 else "FAIL",
          f"{http_stats.ok}/{tot} ok ({rate:.2%}), p99 {p99:.2f}s, errors {http_stats.errs or 'none'}")
    check("flood recovery", "PASS" if flood_recover and flood_recover[0] is not None and flood_recover[0] < 10 else "FAIL",
          f"status answered {flood_recover[0]:.1f}s after the sockets closed" if flood_recover and flood_recover[0] is not None else "never answered")
    for h in a.host:
        hs = [s for s in samples if s["host"] == h]
        up = sum(s["ok"] for s in hs) / max(len(hs), 1)
        check(f"reachable on {h}", "PASS" if up >= .99 else "FAIL", f"{up:.1%} of samples")
    if a.com:
        check("console clean", "FAIL" if bad_lines else "PASS", f"{len(bad_lines)} bad lines" + (": " + bad_lines[0][:90] if bad_lines else ""))
    print("\nRESULT:", "FAIL" if "FAIL" in res else "PASS with warnings" if "WARN" in res else "PASS")
    sys.exit(1 if "FAIL" in res else 0)


if __name__ == "__main__":
    main()
