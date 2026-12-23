"""Network evidence for a soak, and a serial reset that works while a test holds the port.

Why: on 2026-12-17 the node stopped answering for 10 minutes and both IAX links timed out
with no Wi-Fi disconnect logged. The logs could not say whether the Wi-Fi path or the node
was at fault. Probe pings the node and this computer's default gateway every few seconds, so
an outage can be read as "node silent, gateway fine" (the node, or its own Wi-Fi) or "both
silent" (the path), and the node's RSSI is kept next to it.

Two addresses settle it: a node with Ethernet and Wi-Fi up at once is probed on both. When
one address is silent and the other answers, the node is running and the fault is on that
address only. Ping then says which kind: silent too, the network path dropped; still
answering, only the web requests failed and the cause is not known.

The reset: only one process can hold a COM port on Windows, and the running test phase holds
it for the console log. overnight.py asks with request_reset(); the phase's console reader
calls serve_reset() between lines and pulses RTS, which resets the board. Every restart the
watchdog makes is written down with mark_restart(), so a phase does not report it as a crash.
"""
import os, re, subprocess, sys, tempfile, threading, time

RESET_FILE = os.path.join(tempfile.gettempdir(), "esp32-allstar-reset-request")
RESTART_FILE = os.path.join(tempfile.gettempdir(), "esp32-allstar-watchdog-restarts")
PING_EVERY_S = 5
OUTAGE_S = 20                       # a run of failed status samples this long is reported
RESTART_MATCH_S = 90                # a boot this soon after a watchdog restart was caused by it


def ping(host, wait_ms=1000):
    """Round trip in ms, or None when there was no answer."""
    cmd = ["ping", "-n", "1", "-w", str(wait_ms), host] if os.name == "nt" else ["ping", "-c", "1", "-W", "1", host]
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=wait_ms / 1000 + 3)
    except (OSError, subprocess.TimeoutExpired):
        return None
    m = re.search(r"time[=<]\s*([\d.]+)\s*ms", p.stdout)
    return float(m.group(1)) if p.returncode == 0 and m else None


def gateway():
    """This computer's default gateway (IPv4), or None."""
    try:
        if os.name == "nt":
            out = subprocess.run(["ipconfig"], capture_output=True, text=True, timeout=10).stdout
            m = re.search(r"Default Gateway[ .]*:\s*(\d+\.\d+\.\d+\.\d+)", out)
        else:
            out = subprocess.run(["ip", "route", "show", "default"], capture_output=True, text=True, timeout=10).stdout
            m = re.search(r"default via (\d+\.\d+\.\d+\.\d+)", out)
        return m.group(1) if m else None
    except (OSError, subprocess.TimeoutExpired):
        return None


class Probe:
    """Pings every node address and the gateway until stopped.

    rows: (time, [ms or None per address], gateway ms or None).
    """

    def __init__(self, hosts, stop):
        self.hosts = [hosts] if isinstance(hosts, str) else list(hosts)
        self.gw, self.rows, self.stop = gateway(), [], stop
        threading.Thread(target=self._run, daemon=True).start()

    def _run(self):
        while not self.stop.is_set():
            self.rows.append((time.time(), [ping(h) for h in self.hosts], ping(self.gw) if self.gw else None))
            self.stop.wait(PING_EVERY_S)


class ConsoleWifi:
    """Counts what the node's Wi-Fi driver says on the console: lost connections and failed joins."""
    DROP = re.compile(r"wifi:state: run -> init")
    JOIN_FAIL = re.compile(r"wifi:state: (?:auth|assoc) -> init")

    def __init__(self):
        self.drops, self.join_fails = [], []

    def feed(self, line):
        if self.DROP.search(line):
            self.drops.append(time.time())
        elif self.JOIN_FAIL.search(line):
            self.join_fails.append(time.time())

    def report(self, log):
        at = ", ".join(clock(t) for t in self.drops[:12]) + (", ..." if len(self.drops) > 12 else "")
        log("info: Wi-Fi on the console: %d drop(s)%s; %d failed join attempt(s)" % (
            len(self.drops), " at " + at if at else "", len(self.join_fails)))


def clock(t):
    return time.strftime("%H:%M:%S", time.localtime(t))


def _ok(vals):
    got = [v for v in vals if v is not None]
    return "%d/%d" % (len(got), len(vals)), (sorted(got)[len(got) // 2] if got else None)


def _of(samples, host):
    return [s for s in samples if s.get("host", host) == host]


def outages(samples, host, min_s=OUTAGE_S):
    """(start, end) of every run of failed status samples on one address that lasted min_s or more."""
    runs, start, hs = [], None, _of(samples, host)
    for s in hs:
        if not s.get("ok", True):
            start = s["t"] if start is None else start
        elif start is not None:
            runs.append((start, s["t"]))
            start = None
    if start is not None:
        runs.append((start, hs[-1]["t"]))
    return [(a, b) for a, b in runs if b - a >= min_s]


def answered(samples, host, t0, t1):
    """True when this address answered at least half of its status reads between t0 and t1."""
    got = [s.get("ok", True) for s in _of(samples, host) if t0 <= s["t"] <= t1]
    return bool(got) and sum(got) >= len(got) / 2


def path_outages(samples, host, others):
    """Outages of one address while another address of the same node answered: the path, not the node."""
    return [(a, b) for a, b in outages(samples, host) if any(answered(samples, o, a, b) for o in others)]


def why_one_address(probe, host, runs):
    """What the pings say about an address that failed while another one answered."""
    i = probe.hosts.index(host)
    got = [r[1][i] for r in list(probe.rows) if any(a <= r[0] <= b for a, b in runs)]
    if not got:
        return "another address kept answering, so this address only"
    if sum(v is not None for v in got) >= len(got) / 2:
        return "another address kept answering and ping to this one still answered: the link was up, cause not known"
    return "another address kept answering and ping to this one stopped: the network path"


def report(log, probe, samples, host, others=()):
    """Log what the probe and the RSSI saw, hour by hour, and each outage with the pings inside it."""
    rows = list(probe.rows)
    if not rows:
        return
    for i, h in enumerate(probe.hosts):
        n_ok, n_med = _ok([r[1][i] for r in rows])
        log("info: network: ping to %s %s answered (median %s ms)" % (h, n_ok, "-" if n_med is None else "%.0f" % n_med))
    if probe.gw:
        g_ok, g_med = _ok([r[2] for r in rows])
        log("info: network: ping to the gateway %s %s answered (median %s ms)" % (
            probe.gw, g_ok, "-" if g_med is None else "%.0f" % g_med))
    sig = [(s["t"], s["rssi"]) for s in samples if s.get("rssi") not in (None, 0)]
    if sig:
        v = sorted(r for _, r in sig)
        log("info: node RSSI %d to %d dBm, median %d (%d samples)" % (v[0], v[-1], v[len(v) // 2], len(v)))
    if rows[-1][0] - rows[0][0] > 3600:
        for t0 in range(int(rows[0][0]), int(rows[-1][0]) + 1, 3600):
            v = sorted(r for t, r in sig if t0 <= t < t0 + 3600)
            line = "info: hour from %s: RSSI %s" % (
                clock(t0)[:5], "%d to %d, median %d" % (v[0], v[-1], v[len(v) // 2]) if v else "not read")
            for i, h in enumerate(probe.hosts):
                line += "; ping %s %s" % (h, _ok([r[1][i] for r in rows if t0 <= r[0] < t0 + 3600])[0])
            log(line)
    names = [host] + [o for o in others if o != host]
    for h in names:
        for t0, t1 in outages(samples, h):
            inside = [r for r in rows if t0 <= r[0] <= t1]
            before = [r for t, r in sig if t < t0][-1:]
            pings = ", ".join("%s %s" % (p, _ok([r[1][i] for r in inside])[0]) for i, p in enumerate(probe.hosts))
            line = "info: outage of %s %s to %s (%.0f s): ping %s, gateway %s, RSSI before %s" % (
                h, clock(t0), clock(t1), t1 - t0, pings,
                _ok([r[2] for r in inside])[0] if probe.gw else "n/a", before[0] if before else "?")
            if len(names) > 1:
                alive = [o for o in names if o != h and answered(samples, o, t0, t1)]
                line += "; " + (why_one_address(probe, h, [(t0, t1)]) if alive
                                else "no other address answered: the node itself, or both networks")
            log(line)


def mark_restart():
    """The watchdog writes down each restart it causes, so the running phase can tell it from a crash."""
    with open(RESTART_FILE, "a", encoding="ascii") as f:
        f.write("%.0f\n" % time.time())


def restarts(since):
    """Times of the watchdog's own restarts after `since`."""
    try:
        with open(RESTART_FILE, encoding="ascii") as f:
            return [float(x) for x in f.read().split() if float(x) >= since]
    except (OSError, ValueError):
        return []


def by_watchdog(t, marks):
    return any(m - 5 <= t <= m + RESTART_MATCH_S for m in marks)


def reboots(samples, marks, key="up"):
    """(boot time, caused by the watchdog) for every time the uptime went back.

    samples must be answered samples of ONE address, in order.
    """
    out = []
    for a, b in zip(samples, samples[1:]):
        if b[key] < a[key]:
            boot = b["t"] - b[key]
            out.append((boot, by_watchdog(boot, marks)))
    return out


def request_reset():
    """Ask whichever process holds the console port to reset the board. True when it did."""
    open(RESET_FILE, "w").close()
    for _ in range(30):
        time.sleep(0.5)
        if not os.path.exists(RESET_FILE):
            return True
    try:
        os.remove(RESET_FILE)
    except OSError:
        pass
    return False


def _rts(ser, state):
    ser.rts = state
    ser.dtr = ser.dtr                    # Windows usbser.sys only sends a line-state change when DTR is written too (esptool does the same)


def pulse(ser):
    _rts(ser, True)                      # RTS drives EN through the USB-serial circuit: low resets the chip
    time.sleep(0.2)
    _rts(ser, False)


def serve_reset(ser):
    """Call between console reads: if a reset was requested, do it and say so."""
    if os.path.exists(RESET_FILE):
        try:
            os.remove(RESET_FILE)
        except OSError:
            return False
        pulse(ser)
        return True
    return False
