"""Network evidence for a soak, and a serial reset that works while a test holds the port.

Why: on 2026-12-17 the node stopped answering for 10 minutes and both IAX links timed out
with no Wi-Fi disconnect logged. The logs could not say whether the Wi-Fi path or the node
was at fault. Probe pings the node and this computer's default gateway every few seconds, so
an outage can be read as "node silent, gateway fine" (the node) or "both silent" (the path),
and the node's RSSI is kept next to it.

The reset: only one process can hold a COM port on Windows, and the running test phase holds
it for the console log. overnight.py asks with request_reset(); the phase's console reader
calls serve_reset() between lines and pulses RTS, which resets the board.
"""
import os, re, subprocess, sys, tempfile, threading, time

RESET_FILE = os.path.join(tempfile.gettempdir(), "esp32-allstar-reset-request")
PING_EVERY_S = 5
OUTAGE_S = 20                       # a run of failed status samples this long is reported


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
    """Pings the node and the gateway until stopped. rows: (time, node_ms or None, gateway_ms or None)."""

    def __init__(self, host, stop):
        self.host, self.gw, self.rows, self.stop = host, gateway(), [], stop
        threading.Thread(target=self._run, daemon=True).start()

    def _run(self):
        while not self.stop.is_set():
            self.rows.append((time.time(), ping(self.host), ping(self.gw) if self.gw else None))
            self.stop.wait(PING_EVERY_S)


def _ok(vals):
    got = [v for v in vals if v is not None]
    return "%d/%d" % (len(got), len(vals)), (sorted(got)[len(got) // 2] if got else None)


def report(log, probe, samples, host):
    """Log what the probe and the RSSI saw, and each outage window with the pings inside it."""
    rows = probe.rows
    if not rows:
        return
    n_ok, n_med = _ok([r[1] for r in rows])
    line = "info: network: ping to the node %s answered (median %s ms)" % (n_ok, "%.0f" % n_med if n_med else "-")
    if probe.gw:
        g_ok, g_med = _ok([r[2] for r in rows])
        line += "; to the gateway %s %s answered (median %s ms)" % (probe.gw, g_ok, "%.0f" % g_med if g_med else "-")
    log(line)
    rssi = sorted(s["rssi"] for s in samples if s.get("host", host) == host and s.get("rssi") not in (None, 0))
    if rssi:
        log("info: node RSSI %d to %d dBm, median %d (%d samples)" % (rssi[0], rssi[-1], rssi[len(rssi) // 2], len(rssi)))
    hs = [s for s in samples if s.get("host", host) == host]
    runs, start = [], None
    for s in hs:
        if not s.get("ok", True):
            start = s["t"] if start is None else start
        elif start is not None:
            runs.append((start, s["t"])); start = None
    if start is not None and hs:
        runs.append((start, hs[-1]["t"]))
    for t0, t1 in runs:
        if t1 - t0 < OUTAGE_S:
            continue
        inside = [r for r in rows if t0 <= r[0] <= t1]
        before = [s["rssi"] for s in hs if s["t"] < t0 and s.get("rssi")][-1:]
        if not inside:
            continue
        a, _ = _ok([r[1] for r in inside])
        b, _ = _ok([r[2] for r in inside]) if probe.gw else ("n/a", None)
        log("info: outage %s to %s (%.0f s): node ping %s, gateway ping %s, RSSI before %s" % (
            time.strftime("%H:%M:%S", time.localtime(t0)), time.strftime("%H:%M:%S", time.localtime(t1)),
            t1 - t0, a, b, before[0] if before else "?"))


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
