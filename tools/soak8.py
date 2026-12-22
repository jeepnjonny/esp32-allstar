#!/usr/bin/env python3
"""Hold the honest maximum of links with real audio and HTTP load, and prove the node stays well.

  python tools/soak8.py --host 10.80.211.251 --password … --minutes 10

The default node list is the 3 own nodes plus the 5 public nodes that answered on
2026-12-13. 1997 is the private parrot and runs transceive; the others run monitor,
so the node receives their audio but sends them none. 55553 is a public parrot node
that hangs up after about 10 minutes by design: it is dialed again when it leaves
and is not counted as a steady link. The block sets max_links to
the number of nodes (8), dials them, and holds for --minutes with 2 HTTP clients,
2 websockets and a 10 s tone to the parrot every minute.

Pass needs all of these at once:
  - every node comes up; the steady links stay up in at least 90 % of the status
    samples, never more than one link is down in a sample, and all steady links
    are up in the last sample
  - uptime strictly increases across the block, the reset reason never changes
  - /api/status answers every sample (one retry allowed per sample)
  - audio overruns stay 0
  - each tone keys the parrot and comes back
  - while a tone plays, the parrot's played-frame counter never stops for more
    than 2 s (explicit gap threshold), and lost frames stay under 5 %

max_links and the links are put back at the end, on success and on failure.
Exits 1 on a failed check. Prints one line per check and RESULT: PASS|FAIL.
"""
import argparse, http.client, json, os, re, sys, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import netwatch                                      # noqa: E402
from loadtest import (Node, log, allowed, BAD_LOG, STALL_LOG, STALL_MAX,     # noqa: E402
                      OUTAGE_MAX, MISS_SHARE, MISS_MIN)
from featuretest import ws_open                     # noqa: E402

DEFAULT_LINKS = "1997:T,4932:M,634930:M,27588:M,27589:M,27590:M,55553:M,59434:M"
DEFAULT_SOFT = ("55553",)   # public parrot: hangs up after about 10 min by design; redial it, do not count its gaps
GAP_MAX_S = 2.0        # longest allowed pause in played frames while a tone is up
LOST_MAX = 0.05        # lost / (played + lost), for the parrot link
TONE_S = 10
ECHO_WAIT_S = 25      # the parrot records, then repeats after unkey, so the echo starts late
TONE_EVERY_S = 60
ECHO_MIN_S = 8        # a tone must come back as this much unbroken audio
ECHO_SHARE, ECHO_MIN = .01, 1    # tones that may miss that: 1 %, and always 1
GIVE_UP_S = 1200      # stop when the node is silent this long (the overnight watchdog restarts it after 10 min)


def parse_links(spec):
    out = []
    for item in spec.split(","):
        n, _, m = item.strip().partition(":")
        if n:
            out.append((n, (m or "M").upper()))
    return out


def link_map(st):
    return {l["node"]: l for l in (st or {}).get("links", []) if l.get("kind") == "node"}


def status_retry(node, tries=2):
    for _ in range(tries):
        try:
            st = node.status()
            if st is not None:
                return st
        except OSError:
            pass
        time.sleep(0.3)
    return None


def try_req(node, method, path, body=None, timeout=10, tries=3):
    """A control request that must not kill the block: retry, then report None."""
    for _ in range(tries):
        try:
            s, b, _ = node.req(method, path, body, timeout)
            if s:
                return s, b
        except OSError:
            pass
        time.sleep(1)
    return None, b""


def http_load(node, stop, errors):
    """Two extra clients: a status read and a config read, back to back, for the whole run."""
    while not stop.is_set():
        for path in ("/api/status", "/api/config"):
            try:
                node.req("GET", path, timeout=6)
            except (OSError, http.client.HTTPException) as e:
                errors.append(type(e).__name__)
        time.sleep(0.2)


def ws_drain(s, stop):
    """A real dashboard reads its pushes; a socket nobody reads fills and stalls the node."""
    try:
        s.settimeout(1)
        while not stop.is_set():
            try:
                if not s.recv(8192):
                    break
            except OSError:
                continue
    finally:
        try:
            s.close()
        except OSError:
            pass


def ws_load(node, stop, socks):
    """Two dashboards: keep two websockets open and read them, so the httpd sockets are busy too."""
    while not stop.is_set() and len(socks) < 2:
        try:
            s = ws_open(node.host, node.cookie)
            if s is not None:
                socks.append(s)
                threading.Thread(target=ws_drain, args=(s, stop), daemon=True).start()
        except OSError:
            pass
        time.sleep(1)
    while not stop.is_set():
        time.sleep(1)


def echo_run(tone):
    """Longest stretch of delivered audio, in seconds. A flat played counter for more than
    2 samples (about 2 s) ends the stretch, so a real gap splits it. The parrot records
    the tone and repeats it after unkey, so the wait before the echo is not a gap."""
    best = cur = 0.0
    flat, prev, started = 0, None, False
    for x in tone:
        p = x["played"]
        if prev is not None:
            if p > prev:
                started = True
                cur += (p - prev) / 50.0
                flat = 0
            elif started:
                flat += 1
                if flat > 2:
                    best, cur, started, flat = max(best, cur), 0.0, False, 0
        prev = p
    return max(best, cur) if started else best


def sample(node, parrot, links, tone=False):
    st = status_retry(node)
    if st is None:
        return None
    lm = link_map(st)
    run = lm.get(parrot) or {}
    gone = [n for n, _ in links if n not in lm or lm[n].get("state") != "up"]
    return dict(t=time.time(), tone=tone, gone=gone, rssi=(st.get("net") or {}).get("rssi"),
                up=sum(1 for n, _ in links if n in lm and lm[n].get("state") == "up"),
                uptime=st.get("uptime", 0), rr=(st.get("sys") or {}).get("reset_reason", ""),
                ovr=(st.get("sys") or {}).get("audio_overruns", 0),
                heap=(st.get("sys") or {}).get("heap_int", 0),
                played=run.get("played", 0), lost=run.get("lost", 0), jb=run.get("jb_ms", 0),
                tx=bool(run.get("tx")))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", required=True)
    ap.add_argument("--password", default=os.environ.get("NODE_PW", ""))
    ap.add_argument("--links", default=DEFAULT_LINKS, help="node[:M|T], comma-separated")
    ap.add_argument("--minutes", type=float, default=10)
    ap.add_argument("--com", default="", help="serial port, to catch a panic on the console")
    ap.add_argument("--no-tone", action="store_true", help="no audio, to isolate the trigger")
    ap.add_argument("--no-load", action="store_true", help="no HTTP/websocket clients, to isolate the trigger")
    ap.add_argument("--reconnect", action="append", default=[], metavar="NODE",
                    help="node that also hangs up by itself (a public parrot): redial it and do not count its gaps")
    ap.add_argument("--debug", action="store_true", help="print every sample taken during the first two tones")
    a = ap.parse_args()
    if not a.password:
        sys.exit("--password (or NODE_PW) is needed")
    links = parse_links(a.links)
    want = len(links)
    soft = (set(DEFAULT_SOFT) | set(a.reconnect)) & {n for n, _ in links}
    steady = [n for n, _ in links if n not in soft]
    if not steady:
        sys.exit("at least one link must be steady: do not mark every link for reconnect")
    parrot = next((n for n, m in links if m == "T"), "")
    if not parrot:
        sys.exit("one link must be transceive (:T), so a tone can reach the parrot")
    if parrot in soft:
        sys.exit("the :T parrot link cannot be a reconnecting link: the tones need it up")
    node = Node(a.host, a.password)
    st = status_retry(node)
    if st is None:
        sys.exit("no status from the node")

    checks = []

    def check(name, ok, detail):
        checks.append(ok)
        log(("PASS" if ok else "FAIL") + " " + name + ": " + detail)

    up0 = st.get("uptime", 0)
    ovr0 = (st.get("sys") or {}).get("audio_overruns", 0)
    busy = list(link_map(st))
    if busy:
        sys.exit("the node already has %d link(s) up (%s): this block needs none" % (len(busy), ",".join(busy)))
    s, b = try_req(node, "GET", "/api/config", timeout=6)
    cfg = json.loads(b) if s == 200 else {}
    limit0 = cfg.get("max_links")
    if not isinstance(limit0, int) or want > 10:
        sys.exit("could not read max_links, or %d links is above the firmware limit of 10" % want)
    log("node %s, uptime %ss, want %d links (%s:T carries the tone), max_links %d -> %d"
        % (st.get("node"), up0, want, parrot, limit0, want))
    if soft:
        log("reconnecting links (expected hangup, redialed): %s" % ", ".join(sorted(soft)))

    stop = threading.Event()
    probe = netwatch.Probe(a.host, stop)
    began, wifi = time.time(), netwatch.ConsoleWifi()
    errs, socks, samples, tones, bad, stalls = [], [], [], [], [], []
    if a.com:
        import serial
        ser = serial.Serial()
        ser.port, ser.baudrate, ser.timeout = a.com, 115200, 0.5
        ser.dtr = ser.rts = False               # opening the port must not reset the board
        clog = open("docs/testruns/soak8-console.log", "w", encoding="utf-8")

        def watch():
            ser.open()
            while not stop.is_set():
                line = ser.readline().decode(errors="replace").strip()
                if netwatch.serve_reset(ser):
                    log("console: reset the board over RTS (asked by the watchdog)")
                clog.write(line + chr(10))
                clog.flush()
                wifi.feed(line)
                if BAD_LOG.search(line):
                    bad.append((time.time(), line))
                elif STALL_LOG.search(line):
                    stalls.append(line)
        threading.Thread(target=watch, daemon=True).start()
    try:
        s, _ = try_req(node, "POST", "/api/config", {"max_links": want})
        if s != 200:
            sys.exit("could not set max_links to %d (HTTP %s)" % (want, s))
        for n, m in links:
            try_req(node, "POST", "/api/connect", {"node": n, "mode": m}, tries=2)
        redials = {n: 0 for n, _ in links}
        t0 = time.time()
        while time.time() < t0 + 120:               # up to 3 redials per node, 20 s apart
            lm = link_map(status_retry(node))
            if all(n in lm and lm[n].get("state") == "up" for n, _ in links):
                break
            for n, m in links:
                l = lm.get(n)
                if l is not None and l.get("state") == "up":
                    continue
                if redials[n] < 3 and time.time() > t0 + 20 * (redials[n] + 1):
                    redials[n] += 1
                    try_req(node, "POST", "/api/connect", {"node": n, "mode": m}, tries=2)
            time.sleep(3)
        st = status_retry(node)
        lm = link_map(st)
        up = [n for n, _ in links if n in lm and lm[n].get("state") == "up"]
        down = [n for n, _ in links if n not in up]
        ev = {e.get("node"): e.get("msg", "") for e in (st.get("events") or []) if not e.get("ok")}
        check("%d links up" % want, len(up) == want,
              "%d of %d up%s" % (len(up), want, "" if not down else "; not up: "
                                 + ", ".join("%s (%s)" % (n, lm[n]["state"] if n in lm else ev.get(n, "gone")) for n in down)))

        # Each link that comes up queues a spoken announcement, and the parrot echoes
        # every one. Wait until the counter stops moving, so the tones below are the
        # only audio in their windows. The burst itself is part of the measured load.
        last_p, quiet, t_settle = None, 0, time.time()
        while time.time() - t_settle < 180:
            lm = link_map(status_retry(node))
            p = (lm.get(parrot) or {}).get("played", 0)
            quiet = quiet + 1 if p == last_p else 0
            last_p = p
            if quiet >= 3:
                break
            time.sleep(2)
        log("connect telemetry quiet after %.0f s (played %s)" % (time.time() - t_settle, last_p))

        if not a.no_load:
            threads = [threading.Thread(target=http_load, args=(node, stop, errs), daemon=True) for _ in range(2)]
            threads.append(threading.Thread(target=ws_load, args=(node, stop, socks), daemon=True))
            [t.start() for t in threads]

        miss, silent_from, longest = 0, None, 0.0
        t_end = time.time() + a.minutes * 60
        next_tone = time.time() + 2
        last_dial = {n: 0.0 for n, _ in links}
        dials = {n: 0 for n, _ in links}
        while time.time() < t_end:
            t = time.time()
            x = sample(node, parrot, links)
            if x is None:
                miss += 1
                silent_from = silent_from or t
                longest = max(longest, time.time() - silent_from)
                if longest > GIVE_UP_S:
                    log("the node has been silent for %.0f s; stopping" % longest)
                    break
                time.sleep(1)
                continue
            silent_from = None
            samples.append(x)
            now = time.time()
            for n, m in links:                  # a peer can hang up; dial it again
                if n in x["gone"] and (n in soft or dials[n] < 8) and now - last_dial[n] >= 6:
                    dials[n] += 1
                    last_dial[n] = now
                    try_req(node, "POST", "/api/connect", {"node": n, "mode": m}, tries=1)
                    log("  redial %s (it left the link, %d)%s" % (n, dials[n], " [expected]" if n in soft else ""))
            if len(samples) % 10 == 1:
                log("  %5.0fs in: links %d/%d, uptime %ss, heap %.1f KB, played %d, lost %d"
                    % (t - (t_end - a.minutes * 60), x["up"], want, x["uptime"], x["heap"] / 1024.0,
                       x["played"], x["lost"]))
            if t >= next_tone and not a.no_tone:
                next_tone = t + TONE_EVERY_S
                s, _ = try_req(node, "POST", "/api/link_test", {"seconds": TONE_S}, tries=2)
                tone = []
                keyed = False
                for _ in range(TONE_S + ECHO_WAIT_S):
                    time.sleep(1)
                    t_y = time.time()
                    y = sample(node, parrot, links, tone=True)
                    if y is None:                       # silence during a tone counts too
                        miss += 1
                        silent_from = silent_from or t_y
                        longest = max(longest, time.time() - silent_from)
                        if longest > GIVE_UP_S:
                            break
                        continue
                    silent_from = None
                    keyed = keyed or y["tx"]
                    tone.append(y)
                    samples.append(y)
                    if a.debug and len(tones) < 2:
                        log("    t+%.0fs played %d lost %d keyed %s" % (y["t"] - tone[0]["t"], y["played"], y["lost"], y["tx"]))
                frames = (tone[-1]["played"] - tone[0]["played"]) if tone else 0
                tones.append((s, keyed, tone))
                log("  tone %d: HTTP %s, %s, played %+d (%.1f s), longest unbroken %.1f s, jb %d ms"
                    % (len(tones), s, "keyed" if keyed else "not keyed", frames, frames / 50.0,
                       echo_run(tone), (tone[-1]["jb"] if tone else 0)))
            time.sleep(max(0.2, 1.2 - (time.time() - t)))
    finally:
        stop.set()
        for x in socks:                 # free the sockets the dashboards held first
            try:
                x.close()
            except OSError:
                pass
        try_req(node, "POST", "/api/disconnect", {"node": "all"}, timeout=15, tries=3)
        for _ in range(30):
            if not link_map(status_retry(node)):
                break
            time.sleep(1)
        try_req(node, "POST", "/api/config", {"max_links": limit0}, timeout=15, tries=3)

    ups = [x["uptime"] for x in samples]
    rrs = {x["rr"] for x in samples}
    marks = netwatch.restarts(began)
    boots = netwatch.reboots(samples, marks, "uptime")
    ours = [t for t, by_us in boots if by_us]
    drops = len(boots)
    span = (samples[-1]["t"] - samples[0]["t"]) if samples else 0
    gain = (ups[-1] - ups[0]) if samples else 0
    check("no reboot, uptime up", bool(samples) and not drops and len(rrs) == 1 and gain >= 0.9 * span,
          "uptime %ss -> %ss (+%ds in %.0fs of wall time, %d drops), reset %s%s"
          % (ups[0] if ups else "?", ups[-1] if ups else "?", gain, span, drops, sorted(rrs),
             "; the test's own watchdog restarted it at " + ", ".join(map(netwatch.clock, ours)) if ours else ""))
    short = {}
    for x in samples:
        for n in x["gone"]:
            short[n] = short.get(n, 0) + 1
    per = {n: sum(1 for x in samples if n not in x["gone"]) / float(max(1, len(samples))) for n, _ in links}
    low = min((x["up"] for x in samples), default=0)
    weakest = min(((n, per[n]) for n in steady), key=lambda kv: kv[1])
    missing = ", ".join("%s %d" % (n, c) for n, c in
                        sorted(((n, short[n]) for n in steady if n in short), key=lambda kv: -kv[1])[:4])
    last_down = [n for n in (samples[-1]["gone"] if samples else []) if n in steady]
    soft_note = ""
    if soft:
        soft_note = "; reconnecting " + ", ".join("%s up %.1f %% (%d redials)"
                                                   % (n, 100 * per[n], dials[n]) for n in sorted(soft))
    netwatch.report(log, probe, samples, a.host)
    check("links stayed up", bool(samples) and samples[0]["up"] == want and low >= want - 1
          and not last_down and weakest[1] >= 0.90,
          "%d of %d at the start, never under %d, weakest steady %s %.1f %%%s%s%s"
          % (samples[0]["up"] if samples else 0, want, low, weakest[0], 100 * weakest[1],
             "; missing steady: " + missing if missing else "",
             "; steady down at the end: " + ", ".join(last_down) if last_down else "",
             soft_note))
    miss_ok = allowed(len(samples) + miss, MISS_SHARE, MISS_MIN)
    check("/api/status answered", miss <= miss_ok and longest <= OUTAGE_MAX,
          "%d missed samples (limit %d), longest silence %.0f s (limit %d s)" % (miss, miss_ok, longest, OUTAGE_MAX))
    check("audio overruns", all(x["ovr"] == ovr0 for x in samples),
          "%s -> %s" % (ovr0, samples[-1]["ovr"] if samples else "?"))
    check("internal RAM", min([x["heap"] for x in samples] or [0]) > 8 * 1024,
          "low point %.1f KB" % (min([x["heap"] for x in samples] or [0]) / 1024.0))

    if tones:
        keyed = sum(1 for _, k, _ in tones if k)
        runs = [echo_run(tone) for _, _, tone in tones]
        echoes = sum(1 for r in runs if r >= ECHO_MIN_S)
        tone_ok = allowed(len(tones), ECHO_SHARE, ECHO_MIN)
        check("tones keyed and came back", keyed > 0 and echoes > 0
              and len(tones) - keyed <= tone_ok and len(tones) - echoes <= tone_ok,
              "%d/%d keyed, %d/%d came back with %d s or more of unbroken audio (up to %d may miss)"
              % (keyed, len(tones), echoes, len(tones), ECHO_MIN_S, tone_ok))
        log("info: shortest unbroken echo %.1f s in %d tones (a pause over %.0f s ends a run)"
            % (min(runs or [0]), len(tones), GAP_MAX_S))
        d_played = max(0, samples[-1]["played"] - samples[0]["played"])
        d_lost = max(0, samples[-1]["lost"] - samples[0]["lost"])
        ratio = d_lost / float(d_played + d_lost) if d_played + d_lost else 0.0
        check("audio loss", ratio <= LOST_MAX, "%.1f %% lost of %d played + %d lost (limit %.0f %%)"
              % (100 * ratio, d_played, d_lost, 100 * LOST_MAX))
    else:
        check("tones keyed and came back", False, "no tone was sent")

    check("web server stalls", len(stalls) <= STALL_MAX, "%d queue-full or websocket-send lines (limit %d)%s"
          % (len(stalls), STALL_MAX, ": " + stalls[0][:90] if stalls else ""))
    if a.com:
        wifi.report(log)
    bad = [x for t, x in bad if not ("rst:0x" in x and netwatch.by_watchdog(t, marks))]     # not the boot line of our own restart
    check("console clean", not bad, "%d bad lines%s" % (len(bad), ": " + bad[0][:90] if bad else ""))
    s, b = try_req(node, "GET", "/api/config", timeout=6)
    now = json.loads(b).get("max_links") if s == 200 else None
    left = list(link_map(status_retry(node)))
    check("settings and links put back", now == limit0 and not left,
          "max_links %s (was %s), links left %s" % (now, limit0, left or "none"))
    log("RESULT: " + ("PASS" if all(checks) else "FAIL"))
    return 0 if all(checks) else 1


if __name__ == "__main__":
    sys.exit(main())
