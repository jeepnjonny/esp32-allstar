#!/usr/bin/env python3
"""CAT control test for a running node with a radio wired to its CAT jack.

  python tools/cattest.py --host 10.80.211.251 --password ADMIN
  python tools/cattest.py --host 10.80.211.251 --password ADMIN --freq 146.520

Needs a radio on the CAT jack (for a Xiegu G90 on the breadboard, see
docs/breadboard-full.md) and Settings > CAT port already set to it. If *Radio
to control* is Off, the script runs Detect radio first. Put the radio on a
dummy load or a quiet frequency: the test changes frequency and mode, sends
low power and simplex where the model supports them, never keys the
transmitter, and puts the frequency, mode and node settings back at the end.
The radio's own band limits apply: pick --freq inside a band the radio tunes.

What it checks:
- the radio answers: /api/status has cat.ok, a frequency and a mode;
- set frequency and set mode: POST /api/cat, then the poll reads the new
  values back from the radio;
- operations the model does not support (caps in /api/status): HTTP 409
  "not supported by this radio"; the ones it supports are sent and accepted;
- boundary values: bad API values just outside the limits, malformed, deeply
  nested and oversized bodies, and out-of-range settings; valid poll limits
  are accepted and put back;
- TCP pass-through: with a client on the serial TCP port, status shows
  cat.paused and the client address, commands and Detect radio get 409, a
  poll query sent over TCP gets the radio's reply, and polling resumes after
  the client closes;
- command bursts: 30 commands in a row all get 200 and the radio is still on
  the test frequency and mode;
- concurrent requests: 4 workers send commands while another reads status;
- TCP churn and garbage: 20 quick connects, a new client replacing the old
  one, and protocol-safe garbage bytes; the listener and polling recover;
- faults: radio control Off, a wrong baud rate, a wrong CI-V address and an
  invalid CI-V address text. Each restores and the radio answers again;
- soak: --soak-minutes (default 1) of status reads, commands and TCP poll
  queries; checks no reboot, the radio still answers and internal RAM stays
  above 8 KB;
- Detect radio finds the radio, and the saved settings are put back;
- the node stayed up (uptime did not go back, reset reason did not change).

Memory recall is not sent (there is no readback to prove it or restore it):
check that one by hand on the Radio control tile. A true no-radio test (radio
off or CAT cord unplugged) and a radio power cycle need a person at the bench;
the plan lists those manual steps. Prints one RESULT line and exits 1 on FAIL.
A WARN does not fail the run.
"""
import argparse, json, os, socket, sys, threading, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from loadtest import Node, log, raw_http

SNAP_KEYS = ("cat_model", "cat_civ_addr", "cat_poll_ms", "ser_enable", "ser_tcp_port",
             "ser_baud", "ser_line", "ser_format")
CAT_CFG_KEYS = ("cat_model", "cat_civ_addr", "cat_poll_ms", "ser_baud", "ser_line", "ser_format")
BAUDS = (1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200)
LINES = ("DB9/ring", "3.5 mm tip CI-V", "ring inverted")
CAP_SSB, CAP_SHIFT, CAP_TONE, CAP_POWER, CAP_MEM = 1, 2, 4, 8, 16
CIV_MODELS = (5, 6, 7, 8, 9, 10, 11)
CIV_DEFAULT = {5: 0x94, 6: 0xA4, 7: 0x88, 8: 0xA2, 9: 0x58, 11: 0x88}


def get_cfg(node):
    s, b, _ = node.req("GET", "/api/config")
    if s != 200:
        return None
    try:
        return json.loads(b)
    except ValueError:
        return None


def cat_of(node):
    """The node's cat object from /api/status ({} when radio control is off)."""
    st = node.status() or {}
    return st, st.get("cat") or {}


def wait_cat(node, pred, timeout):
    end, cat = time.time() + timeout, {}
    while time.time() < end:
        _, cat = cat_of(node)
        if pred(cat):
            return cat
        time.sleep(0.25)
    return cat


def err_text(body):
    try:
        return str(json.loads(body).get("error") or "")
    except (ValueError, TypeError, AttributeError):
        return body[:80].decode(errors="replace") if isinstance(body, bytes) else str(body)[:80]


def fmt_hz(hz):
    return "%.6f MHz" % (int(hz) / 1e6) if hz else "none"


def civ_addr_of(cfg, model):
    s = str(cfg.get("cat_civ_addr") or "").strip()
    if s:
        try:
            v = int(s[:-1] if s[-1] in "hH" else s, 16)
            if 0 < v < 0xE0:
                return v
        except ValueError:
            pass
    return CIV_DEFAULT.get(model, 0)


def detect_radio(node, timeout=40):
    """POST /api/cat/detect, wait for the result: (found, message). Detect saves settings."""
    try:
        s, b, _ = node.req("POST", "/api/cat/detect", {})
    except OSError as e:
        return False, "POST /api/cat/detect: %s" % type(e).__name__
    if s != 200:
        return False, "POST /api/cat/detect -> HTTP %d %s" % (s, err_text(b))
    end = time.time() + timeout
    while time.time() < end:
        time.sleep(0.5)
        try:
            s, b, _ = node.req("GET", "/api/cat/detect")
            j = json.loads(b) if s == 200 else {}
        except (OSError, ValueError):
            continue
        if s == 200 and not j.get("running"):
            return bool(j.get("found")), str(j.get("msg") or "")
    return False, "Detect radio did not finish within %d s" % timeout


def tcp_open(host, port, tries=12):
    for _ in range(tries):
        try:
            return socket.create_connection((host, port), timeout=3)
        except OSError:
            time.sleep(0.4)
    return None


def drain(sock):
    sock.settimeout(0.15)
    while True:
        try:
            d = sock.recv(256)
        except OSError:
            break
        if not d:
            break


def garbage_frames(model, addr):
    """Bytes that cannot key the transmitter or change a memory, for churn tests."""
    if model in CIV_MODELS:
        pre = bytes([0xfe, 0xfe, addr]) if addr else b"\xfe\xfe"
        # no FE FE <addr> E0 <cmd> ... FD frame is completed: no FD follows the command
        return [b"\x00\x55\xaa\xff" * 64, b"\xfe" * 64, pre + b"\xe0" + b"\x00" * 32, b"\xfd\x00\x55"]
    if model == 4:
        # 5-byte Yaesu: last byte 0x55 is not a command; short frames are ignored
        return [bytes([0x55]) * 65, b"\x00\x00", bytes([0x00]) * 7]
    if model == 2:
        return [b"\x00\x55\xaa\xff" * 64, b"\xfe" * 64 + b"\r", b"ZZ\r"]
    return [b"\x00\x55\xaa\xff" * 64, b"\xfe" * 64 + b";", b"ZZ;"]


def tcp_query(sock, model, addr):
    """Send one poll query over the pass-through and look for the radio's reply."""
    if model in CIV_MODELS:
        if not addr:
            return False, "CI-V address is not set: no query frame"
        tx = bytes([0xFE, 0xFE, addr, 0xE0, 0x03, 0xFD])
        want = bytes([0xFE, 0xFE, 0xE0, addr, 0x03])
        need = 0
    elif model in (1, 3):
        tx, want, need = b"FA;", b"FA", 0
    elif model == 2:
        tx, want, need = b"FO 0\r", b"FO ", 0
    elif model == 4:
        tx, want, need = bytes([0, 0, 0, 0, 0x03]), None, 5
    else:
        return False, "no query frame for this model"
    drain(sock)
    sock.sendall(tx)
    data = b""
    end = time.time() + 1.5
    while time.time() < end:
        sock.settimeout(max(0.05, end - time.time()))
        try:
            d = sock.recv(256)
        except OSError:
            break
        if not d:
            break
        data += d
        if want and want in data:
            break
        if not want and len(data) >= need:
            break
    ok = (want in data) if want else (len(data) >= need)
    detail = "sent %s, got %d bytes" % (tx.hex(), len(data))
    if not ok and data:
        detail += " (%s)" % data[:24].hex()
    return ok, detail


def main():
    ap = argparse.ArgumentParser(description="CAT radio control and pass-through test")
    ap.add_argument("--host", required=True)
    ap.add_argument("--password", default=os.environ.get("NODE_PW", ""))
    ap.add_argument("--freq", type=float, default=14.074,
                    help="test frequency in MHz, inside a band the radio tunes (default 14.074)")
    ap.add_argument("--no-detect", action="store_true", help="skip the Detect radio check")
    ap.add_argument("--soak-minutes", type=float, default=1.0,
                    help="minutes of CAT soak at the end (default 1; 0 skips it)")
    a = ap.parse_args()
    if not a.password:
        ap.error("--password is needed: the test uses a login")
    if not 0.1 <= a.freq <= 2000:
        ap.error("--freq must be 0.1 to 2000 MHz")
    if a.soak_minutes < 0:
        ap.error("--soak-minutes must be 0 or more")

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

    cfg = get_cfg(node)
    if not cfg:
        sys.exit("could not read /api/config")
    snap = {k: cfg.get(k) for k in SNAP_KEYS}
    cat0 = st0.get("cat") or {}
    orig = {"freq": cat0.get("freq", 0), "mode": cat0.get("mode", ""),
            "on": bool(cat0), "radio": cat0.get("radio", ""), "model": int(snap.get("cat_model") or 0)}
    target = int(round(a.freq * 1e6))
    state = {"sock": None, "ser_changed": False, "detect_done": False}
    restore = {"tried": False, "ok": False, "why": ""}
    work_snap = dict(snap)                 # working settings after any auto-Detect
    radio_home = {"freq": orig["freq"], "mode": orig["mode"]}

    def cfg_post(diff):
        s, b, _ = node.req("POST", "/api/config", diff)
        return s, err_text(b)

    def restore_to(target_snap):
        """Put the CAT settings and pass-through back to a snapshot."""
        cur = get_cfg(node) or {}
        diff = {k: target_snap[k] for k in CAT_CFG_KEYS if k in target_snap and cur.get(k) != target_snap.get(k)}
        if target_snap.get("ser_enable") is not None and cur.get("ser_enable") != target_snap.get("ser_enable"):
            diff["ser_enable"] = target_snap.get("ser_enable")
        if not diff:
            return True, "no change"
        s, b, _ = node.req("POST", "/api/config", diff)
        if s != 200:
            return False, "POST /api/config %s -> HTTP %d %s" % (sorted(diff), s, err_text(b))
        state["ser_changed"] = False
        time.sleep(1.0)
        return True, "put back %s" % ", ".join(sorted(diff))

    def restore_work_settings():
        return restore_to(work_snap)

    def restore_settings():
        """Put the CAT settings and pass-through back as they were found at start."""
        return restore_to(snap)

    def restore_radio():
        """Put the radio's frequency and mode back. Numeric values only."""
        restore["tried"] = True
        if not (radio_home["freq"] and radio_home["mode"] and int(work_snap.get("cat_model") or 0)):
            restore["ok"], restore["why"] = True, "radio state was not known"
            return
        cur = wait_cat(node, lambda c: c.get("ok"), 8)
        if not cur.get("ok"):
            restore["ok"], restore["why"] = False, "radio does not answer after restoring settings: %s" % (cur.get("err") or "no reply")
            return
        settle = min(max(int(work_snap.get("cat_poll_ms") or 1000) / 1000.0, 0.8), 3.0) + 0.5
        notes = []
        if cur.get("freq") != radio_home["freq"]:
            s, b, _ = node.req("POST", "/api/cat", {"freq": radio_home["freq"]})
            notes.append("freq HTTP %d" % s)
            time.sleep(settle)
        cur = cat_of(node)[1]
        if cur.get("mode") and cur.get("mode") != radio_home["mode"]:
            s, b, _ = node.req("POST", "/api/cat", {"mode": radio_home["mode"]})
            notes.append("mode HTTP %d" % s)
            time.sleep(settle)
        cur = cat_of(node)[1]
        restore["ok"] = cur.get("freq") == radio_home["freq"] and cur.get("mode") == radio_home["mode"]
        restore["why"] = "now %s %s (%s)" % (fmt_hz(cur.get("freq", 0)), cur.get("mode") or "-", ", ".join(notes) or "no change needed")

    try:
        model = int(cfg.get("cat_model") or 0)
        if model == 0:
            if a.no_detect:
                check("radio configured", "FAIL", "Radio to control is Off: set Settings > CAT port, or run without --no-detect")
            else:
                log("Radio to control is Off: running Detect radio first")
                found, msg = detect_radio(node)
                state["detect_done"] = True
                check("Detect radio", "PASS" if found else "FAIL", msg)
                cfg = get_cfg(node) or cfg
                model = int(cfg.get("cat_model") or 0)
        if model == 0:
            if state["detect_done"]:
                check("radio answers", "FAIL", "Detect radio saved no radio model")
            work_done = True
        else:
            work_done = False

        if not work_done:
            live_cfg = get_cfg(node) or cfg
            cfg = live_cfg
            work_snap = {k: live_cfg.get(k) for k in SNAP_KEYS}
            baud_i = int(cfg.get("ser_baud") or 0)
            line_i = int(cfg.get("ser_line") or 0)
            baud = BAUDS[baud_i] if 0 <= baud_i < len(BAUDS) else 0
            line = LINES[line_i] if 0 <= line_i < len(LINES) else "?"
            check("settings", "PASS", "model %d, %d baud, %s, CI-V address '%s', poll %s ms"
                  % (model, baud, line, cfg.get("cat_civ_addr") or "", cfg.get("cat_poll_ms")))

            cat = wait_cat(node, lambda c: c.get("ok"), 10)
            if not cat.get("ok"):
                check("radio answers", "FAIL",
                      cat.get("err") or ("no cat object in /api/status: radio control is off" if not cat else "no reply from the radio"))
            else:
                caps = int(cat.get("caps") or 0)
                orig["freq"], orig["mode"] = cat.get("freq", 0), cat.get("mode", "")
                orig["radio"] = cat.get("radio", orig["radio"])
                radio_home["freq"], radio_home["mode"] = orig["freq"], orig["mode"]
                settle = min(max(int(cfg.get("cat_poll_ms") or 1000) / 1000.0, 0.8), 3.0) + 0.5
                check("radio answers", "PASS", "%s, %s %s (caps 0x%02x)"
                      % (cat.get("radio"), fmt_hz(orig["freq"]), orig["mode"] or "-", caps))

                # 1. set frequency, then let a poll read it back from the radio
                s, b, _ = node.req("POST", "/api/cat", {"freq": target})
                if s != 200:
                    check("set frequency", "FAIL", "POST /api/cat freq %d -> HTTP %d %s" % (target, s, err_text(b)))
                else:
                    time.sleep(settle)
                    _, c = cat_of(node)
                    ok = c.get("freq") == target
                    check("set frequency", "PASS" if ok else "FAIL",
                          "%s -> %s%s" % (fmt_hz(orig["freq"]), fmt_hz(c.get("freq", 0)),
                                          "" if ok else " (asked for %s; %s)" % (fmt_hz(target), c.get("err") or "radio kept its frequency")))

                # 2. set mode
                modes = ("USB", "LSB", "CW") if caps & CAP_SSB else ("FM", "AM")
                want_mode = next((m for m in modes if m != orig["mode"]), modes[0])
                s, b, _ = node.req("POST", "/api/cat", {"mode": want_mode})
                if s != 200:
                    check("set mode", "FAIL", "POST /api/cat mode %s -> HTTP %d %s" % (want_mode, s, err_text(b)))
                else:
                    time.sleep(settle)
                    _, c = cat_of(node)
                    ok = c.get("mode") == want_mode
                    check("set mode", "PASS" if ok else "FAIL",
                          "%s -> %s%s" % (orig["mode"] or "-", c.get("mode") or "-",
                                          "" if ok else " (asked for %s)" % want_mode))

                # 3. operations the model does not support must be refused (409)
                unsupported = []
                if not caps & CAP_SHIFT:
                    unsupported.append(("shift", {"shift": "+"}))
                if not caps & CAP_TONE:
                    unsupported += [("tone", {"tone": 100.0}), ("tone_mode", {"tone_mode": "enc"})]
                if not caps & CAP_POWER:
                    unsupported.append(("power", {"power": "low"}))
                bad_ops = []
                for name, body_json in unsupported:
                    s, b, _ = node.req("POST", "/api/cat", body_json)
                    e = err_text(b)
                    if not (s == 409 and "not supported" in e):
                        bad_ops.append("%s: HTTP %d %s" % (name, s, e))
                check("unsupported operations refused", "PASS" if not bad_ops else "FAIL",
                      "refused: %s" % (", ".join(n for n, _ in unsupported) or "none for this model")
                      + ("" if not bad_ops else "; wrong answer: " + "; ".join(bad_ops)))

                # 4. supported operations that are safe on the bench
                old_tone, old_tm = cat.get("tone", 0), cat.get("tone_mode", 0)
                sup = []
                if caps & CAP_POWER:
                    sup.append(("power low", {"power": "low"}))
                if caps & CAP_SHIFT:
                    sup.append(("shift simplex", {"shift": "s"}))
                if caps & CAP_TONE:
                    sup += [("tone 100.0", {"tone": 100.0}), ("tone_mode enc", {"tone_mode": "enc"})]
                bad_sup = []
                for name, body_json in sup:
                    s, b, _ = node.req("POST", "/api/cat", body_json)
                    if s != 200:
                        bad_sup.append("%s: HTTP %d %s" % (name, s, err_text(b)))
                if caps & CAP_TONE:
                    _, c = cat_of(node)
                    if c.get("tone") != 100.0:
                        bad_sup.append("status tone %.1f, expected 100.0" % float(c.get("tone") or 0))
                    # the lowest and highest standard tones are accepted too
                    for tv in (67.0, 254.1):
                        s, b, _ = node.req("POST", "/api/cat", {"tone": tv})
                        if s != 200:
                            bad_sup.append("tone %.1f: HTTP %d %s" % (tv, s, err_text(b)))
                        else:
                            _, c = cat_of(node)
                            if abs(float(c.get("tone") or 0) - tv) > 0.05:
                                bad_sup.append("status tone %.1f, expected %.1f" % (float(c.get("tone") or 0), tv))
                    # put the tone mode back (and the tone, if one was set before)
                    node.req("POST", "/api/cat", {"tone_mode": ("off", "enc", "tsql")[old_tm if old_tm < 3 else 0]})
                    if old_tone:
                        node.req("POST", "/api/cat", {"tone": old_tone})
                check("supported operations accepted", "PASS" if not bad_sup else "FAIL",
                      (", ".join(n for n, _ in sup) or "none for this model")
                      + (" (tone limits 67.0 and 254.1 Hz)" if caps & CAP_TONE else "")
                      + ("" if not bad_sup else "; failed: " + "; ".join(bad_sup)))
                if caps & CAP_MEM:
                    log("info: memory recall was not sent (no readback to verify or restore it: check by hand)")

                # 5. boundary values and bad bodies: 400, and the radio reading does not change
                before = cat_of(node)[1]
                bad = [({"freq": 50}, "frequency out of range"),
                       ({"freq": 0}, "frequency out of range"),
                       ({"freq": -1}, "frequency out of range"),
                       ({"freq": 99999}, "frequency out of range"),
                       ({"freq": 2000000001}, "frequency out of range"),
                       ({"freq": 3000000000}, "frequency out of range"),
                       ({"freq": "14.074"}, "nothing to set"),
                       ({"freq": None}, "nothing to set"),
                       ({"mode": "XX"}, "mode must be"),
                       ({"mode": ""}, "mode must be"),
                       ({"mode": "usb"}, "mode must be"),
                       ({"mode": 1}, "mode must be"),
                       ({"shift": "?"}, "shift must be"),
                       ({"shift": ""}, "shift must be"),
                       ({"shift": "S"}, "shift must be"),
                       ({"tone": 123.4}, "not a standard CTCSS tone"),
                       ({"tone": 66.9}, "not a standard CTCSS tone"),
                       ({"tone": 254.2}, "not a standard CTCSS tone"),
                       ({"tone": 0}, "not a standard CTCSS tone"),
                       ({"tone": "100.0"}, "nothing to set"),
                       ({"tone_mode": "x"}, "tone_mode must be"),
                       ({"tone_mode": ""}, "tone_mode must be"),
                       ({"tone_mode": "ENC"}, "tone_mode must be"),
                       ({"power": "max"}, "power must be"),
                       ({"power": "LOW"}, "power must be"),
                       ({"power": "1"}, "power must be"),
                       ({"mem": 10000}, "memory channel out of range"),
                       ({"mem": 10001}, "memory channel out of range"),
                       ({"mem": 999999}, "memory channel out of range"),
                       ({"mem": -1}, "memory channel out of range"),
                       ({"mem": "1"}, "nothing to set"),
                       ({}, "nothing to set"),
                       ({"bogus": 1}, "nothing to set")]
                bad_res = []
                for body_json, want in bad:
                    s, b, _ = node.req("POST", "/api/cat", body_json)
                    if not (s == 400 and want in err_text(b)):
                        bad_res.append("%s -> HTTP %d %s" % (json.dumps(body_json), s, err_text(b)))
                raw_bad = [("empty", b""), ("not JSON", b"not json"), ("array", b"[1,2]"),
                           ("null", b"null"), ("wrong type", b'{"freq":{"hz":1}}'),
                           ("deep nesting", b"[" * 100 + b"]" * 100),
                           ("over 16 KB", b'{"freq":' + b"9" * 17000 + b"}")]
                raw_res = []
                for name, body_bytes in raw_bad:
                    try:
                        s, body = raw_http(node.host, "POST", "/api/cat", body_bytes, cookie=node.cookie)
                    except OSError as e:
                        raw_res.append("%s: %s" % (name, type(e).__name__))
                        continue
                    if s != 400:
                        raw_res.append("%s -> HTTP %d %s" % (name, s, err_text(body)))
                after = cat_of(node)[1]
                same = after.get("freq") == before.get("freq") and after.get("mode") == before.get("mode")
                check("boundary and bad bodies refused", "PASS" if not bad_res and not raw_res and same else "FAIL",
                      "%d bad values -> 400=%s; %d malformed/oversized -> 400=%s; radio reading unchanged=%s"
                      % (len(bad), not bad_res, len(raw_bad), not raw_res, same)
                      + ("" if not bad_res else "; " + "; ".join(bad_res))
                      + ("" if not raw_res else "; " + "; ".join(raw_res)))

                # settings boundary values: out of range must give 400; poll limits must work and go back
                bad_cfg = [({"cat_model": 12}, "cat_model must be between"),
                           ({"cat_model": -1}, "cat_model must be between"),
                           ({"cat_poll_ms": 249}, "cat_poll_ms must be between"),
                           ({"cat_poll_ms": 10001}, "cat_poll_ms must be between"),
                           ({"ser_baud": 8}, "ser_baud must be between"),
                           ({"ser_line": 3}, "ser_line must be between"),
                           ({"ser_format": 3}, "ser_format must be between")]
                cfg_res = []
                for diff, want in bad_cfg:
                    s, e = cfg_post(diff)
                    if not (s == 400 and want in e):
                        cfg_res.append("%s -> HTTP %d %s" % (json.dumps(diff), s, e))
                poll_bad = []
                for v in (250, 10000):
                    s, e = cfg_post({"cat_poll_ms": v})
                    if s != 200:
                        poll_bad.append("%d ms -> HTTP %d %s" % (v, s, e))
                s, e = cfg_post({"cat_poll_ms": snap.get("cat_poll_ms")})
                if s != 200:
                    poll_bad.append("restore %s ms -> HTTP %d %s" % (snap.get("cat_poll_ms"), s, e))
                time.sleep(1.5)
                c = wait_cat(node, lambda c: c.get("ok") and not c.get("paused"), 15)
                if not c.get("ok"):
                    poll_bad.append("radio does not answer after the poll setting went back: %s" % (c.get("err") or "no reply"))
                cur_cfg = get_cfg(node) or {}
                poll_same = cur_cfg.get("cat_poll_ms") == snap.get("cat_poll_ms")
                check("settings boundary values", "PASS" if not cfg_res and not poll_bad and poll_same else "FAIL",
                      "%d out-of-range settings -> 400=%s; poll 250 and 10000 ms accepted=%s; poll restored=%s"
                      % (len(bad_cfg), not cfg_res, not poll_bad, poll_same)
                      + ("" if not cfg_res else "; " + "; ".join(cfg_res))
                      + ("" if not poll_bad else "; " + "; ".join(poll_bad)))

                # 6. TCP pass-through
                port = int(cfg.get("ser_tcp_port") or 4001)
                pt_on = True
                if cfg.get("ser_enable") != 1:
                    s, b, _ = node.req("POST", "/api/config", {"ser_enable": 1})
                    if s == 200:
                        state["ser_changed"] = True
                        time.sleep(1.0)
                    else:
                        pt_on = False
                        check("TCP pass-through", "FAIL",
                              "could not turn on the pass-through: HTTP %d %s" % (s, err_text(b)))
                if pt_on:
                    sock = tcp_open(node.host, port)
                    if sock is None:
                        check("TCP pass-through", "FAIL", "no TCP listener on port %d" % port)
                    else:
                        state["sock"] = sock
                        c = wait_cat(node, lambda c: c.get("paused"), 3)
                        st = node.status() or {}
                        cl = st.get("sys", {}).get("serial_client", "")
                        paused_ok = bool(c.get("paused")) and cl != ""
                        s1, b1, _ = node.req("POST", "/api/cat", {"freq": target})
                        r1 = s1 == 409 and "TCP client" in err_text(b1)
                        s2, b2, _ = node.req("POST", "/api/cat/detect", {})
                        r2 = s2 == 409 and "TCP client" in err_text(b2)
                        addr = civ_addr_of(cfg, model)
                        q_ok, q_detail = tcp_query(sock, model, addr)
                        sock.close()
                        state["sock"] = None
                        wait_cat(node, lambda c: not c.get("paused"), 5)
                        time.sleep(settle)
                        _, c2 = cat_of(node)
                        st2 = node.status() or {}
                        resumed = bool(c2.get("ok")) and not c2.get("paused") and st2.get("sys", {}).get("serial_client", "") == ""
                        ok = paused_ok and r1 and r2 and q_ok and resumed
                        detail = ("paused=%s client '%s'; command 409=%s, detect 409=%s; query: %s; polling resumed=%s"
                                  % (bool(c.get("paused")), cl, r1, r2, q_detail, resumed))
                        check("TCP pass-through", "PASS" if ok else "FAIL", detail)
                if state["ser_changed"]:
                    ok_s, why_s = restore_work_settings()
                    if not ok_s:
                        check("pass-through turned off again", "FAIL", why_s)

                # 7. command burst: 30 commands in a row, then the radio still matches
                burst_n = 30
                burst_ok, burst_fail, burst_max = 0, [], 0.0
                for i in range(burst_n):
                    body = {"freq": target} if i % 2 == 0 else {"mode": want_mode}
                    t0 = time.time()
                    try:
                        s, b, _ = node.req("POST", "/api/cat", body, timeout=10)
                    except OSError as e:
                        burst_fail.append("%s: %s" % (body, type(e).__name__))
                        continue
                    burst_max = max(burst_max, time.time() - t0)
                    if s == 200:
                        burst_ok += 1
                    else:
                        burst_fail.append("%s -> HTTP %d %s" % (body, s, err_text(b)))
                time.sleep(settle)
                _, c = cat_of(node)
                burst_state = bool(c.get("ok")) and c.get("freq") == target and c.get("mode") == want_mode
                check("command burst", "PASS" if burst_ok == burst_n and burst_state else "FAIL",
                      "%d/%d commands HTTP 200, slowest %.2f s; radio still %s %s=%s"
                      % (burst_ok, burst_n, burst_max, fmt_hz(c.get("freq", 0)), c.get("mode") or "-", burst_state)
                      + ("" if not burst_fail else "; " + "; ".join(burst_fail[:3])))

                # 8. concurrent requests: 4 command workers and one status reader
                workers, per = 4, 8
                conc = {"cmd_ok": 0, "cmd_fail": [], "st_ok": 0, "st_fail": [], "lock": threading.Lock()}
                gate = threading.Barrier(workers + 1)
                done = threading.Event()

                def cmd_worker(wi):
                    ok_n, fail = 0, []
                    try:
                        gate.wait()
                        for j in range(per):
                            body = {"freq": target} if (wi + j) % 2 == 0 else {"mode": want_mode}
                            try:
                                s, b, _ = node.req("POST", "/api/cat", body, timeout=10)
                                if s == 200:
                                    ok_n += 1
                                else:
                                    fail.append("%s -> HTTP %d %s" % (body, s, err_text(b)))
                            except OSError as e:
                                fail.append("%s: %s" % (body, type(e).__name__))
                    except Exception as e:
                        fail.append("%s: %s" % (type(e).__name__, e))
                    with conc["lock"]:
                        conc["cmd_ok"] += ok_n
                        conc["cmd_fail"] += fail

                def status_worker():
                    ok_n, fail = 0, []
                    try:
                        gate.wait()
                        while not done.is_set():
                            try:
                                st = node.status()
                                if st is None:
                                    fail.append("no status")
                                else:
                                    ok_n += 1
                            except OSError as e:
                                fail.append(type(e).__name__)
                            time.sleep(0.05)
                    except Exception as e:
                        fail.append("%s: %s" % (type(e).__name__, e))
                    with conc["lock"]:
                        conc["st_ok"] += ok_n
                        conc["st_fail"] += fail

                cmd_ts = [threading.Thread(target=cmd_worker, args=(i,)) for i in range(workers)]
                st_t = threading.Thread(target=status_worker)
                for t in cmd_ts + [st_t]:
                    t.start()
                for t in cmd_ts:
                    t.join()
                done.set()
                st_t.join()
                time.sleep(settle)
                _, c = cat_of(node)
                conc_state = bool(c.get("ok")) and c.get("freq") == target and c.get("mode") == want_mode
                conc_fail = conc["cmd_fail"] + conc["st_fail"]
                check("concurrent requests", "PASS" if conc["cmd_ok"] == workers * per and conc["st_ok"] > 0
                      and not conc_fail and conc_state else "FAIL",
                      "%d/%d commands HTTP 200, %d status reads, radio still %s %s=%s"
                      % (conc["cmd_ok"], workers * per, conc["st_ok"], fmt_hz(c.get("freq", 0)),
                         c.get("mode") or "-", conc_state)
                      + ("" if not conc_fail else "; " + "; ".join(conc_fail[:3])))

                # 9. TCP client churn, client replacement and garbage bytes
                cur_cfg = get_cfg(node) or cfg
                port = int(cur_cfg.get("ser_tcp_port") or 4001)
                addr = civ_addr_of(cur_cfg, model)
                churn_fail = []
                ch_ok = 0
                pt_ok = True
                if cur_cfg.get("ser_enable") != 1:
                    s, e = cfg_post({"ser_enable": 1})
                    if s == 200:
                        state["ser_changed"] = True
                        time.sleep(1.0)
                    else:
                        pt_ok = False
                        churn_fail.append("enable pass-through HTTP %d %s" % (s, e))
                replace_ok = False
                if pt_ok:
                    for i in range(20):
                        sock = tcp_open(node.host, port, tries=4)
                        if sock is None:
                            churn_fail.append("connect %d failed" % (i + 1))
                            continue
                        try:
                            if i % 2 == 0:
                                sock.sendall(b"\x00\x55\xaa\xff")
                            time.sleep(0.02)
                        except OSError as e:
                            churn_fail.append("connect %d send: %s" % (i + 1, type(e).__name__))
                        finally:
                            sock.close()
                        ch_ok += 1
                    pair = []
                    try:
                        s1 = tcp_open(node.host, port, tries=4)
                        if s1:
                            pair.append(s1)
                        time.sleep(0.25)
                        s2 = tcp_open(node.host, port, tries=4)
                        if s2:
                            pair.append(s2)
                        if len(pair) == 2:
                            time.sleep(0.4)
                            try:
                                s1.settimeout(1.5)
                                d = s1.recv(16)
                                replace_ok = (d == b"")
                            except socket.timeout:
                                replace_ok = False
                            except OSError:
                                replace_ok = True       # reset by the node also means closed
                        else:
                            churn_fail.append("client replacement: connect failed")
                    finally:
                        for x in pair:
                            try:
                                x.close()
                            except OSError:
                                pass
                    wait_cat(node, lambda c: not c.get("paused"), 5)
                    g_bodies = garbage_frames(model, addr)
                    g_ok = 0
                    for payload in g_bodies:
                        sock = tcp_open(node.host, port, tries=4)
                        if sock is None:
                            churn_fail.append("garbage: connect failed")
                            continue
                        try:
                            sock.sendall(payload)
                            time.sleep(0.15)
                            try:
                                sock.settimeout(0.05)
                                sock.recv(256)
                            except OSError:
                                pass
                            g_ok += 1
                        except OSError as e:
                            churn_fail.append("garbage send: %s" % type(e).__name__)
                        finally:
                            sock.close()
                        wait_cat(node, lambda c: not c.get("paused"), 3)
                    sock = tcp_open(node.host, port, tries=4)
                    if sock is not None:
                        try:
                            q_ok, q_detail = tcp_query(sock, model, addr)
                        finally:
                            sock.close()
                    else:
                        q_ok, q_detail = False, "no connect after garbage"
                    wait_cat(node, lambda c: not c.get("paused"), 5)
                    time.sleep(settle)
                    c = wait_cat(node, lambda c: c.get("ok") and not c.get("paused"), 10)
                    st = node.status() or {}
                    resumed = (bool(c.get("ok")) and not c.get("paused")
                               and st.get("sys", {}).get("serial_client", "") == ""
                               and c.get("freq") == target and c.get("mode") == want_mode)
                    churn_ok = (ch_ok == 20 and not churn_fail and replace_ok and g_ok == len(g_bodies)
                                and q_ok and resumed)
                    churn_detail = ("%d/20 quick connects; replacement closed old client=%s; garbage %d/%d; "
                                    "query after=%s; polling resumed=%s"
                                    % (ch_ok, replace_ok, g_ok, len(g_bodies), q_ok, resumed))
                    if churn_fail:
                        churn_detail += "; " + "; ".join(churn_fail[:3])
                    if not q_ok:
                        churn_detail += "; query: " + q_detail
                    check("TCP churn and garbage", "PASS" if churn_ok else "FAIL", churn_detail)
                if state["ser_changed"]:
                    ok_s, why_s = restore_work_settings()
                    if not ok_s:
                        check("pass-through turned off after churn", "FAIL", why_s)
                    wait_cat(node, lambda c: c.get("ok") and not c.get("paused"), 15)

                # 10. no-radio and wrong-settings faults: the node must report the fault and recover
                cur_cfg = get_cfg(node) or cfg
                work_snap.update({k: cur_cfg.get(k) for k in SNAP_KEYS})
                fault_fail = []
                poll_s = max(0.25, int(work_snap.get("cat_poll_ms") or 1000) / 1000.0)
                unanswered_s = min(max(25.0, 3 * (poll_s + 1.5) + 5), 90)

                # 10a. radio control Off
                s, e = cfg_post({"cat_model": 0})
                if s != 200:
                    fault_fail.append("Off: config HTTP %d %s" % (s, e))
                else:
                    end = time.time() + 4
                    off_ok = False
                    while time.time() < end:
                        st_off, c_off = cat_of(node)
                        if not c_off or not c_off.get("on"):
                            off_ok = True
                            break
                        time.sleep(0.2)
                    s_cmd, b_cmd, _ = node.req("POST", "/api/cat", {"freq": target})
                    off_cmd = s_cmd == 409 and "radio control is off" in err_text(b_cmd)
                    s_b, e_b = cfg_post({"cat_model": work_snap.get("cat_model")})
                    c = wait_cat(node, lambda c: c.get("ok") and not c.get("paused"), 20)
                    back_ok = s_b == 200 and bool(c.get("ok"))
                    if not (off_ok and off_cmd and back_ok):
                        fault_fail.append("Off: status no cat=%s, command 409=%s, restore=%s"
                                          % (off_ok, off_cmd, back_ok))

                # 10b. wrong baud rate
                cur_baud = int(work_snap.get("ser_baud") or 0)
                other_baud = (cur_baud + 1) % len(BAUDS)
                s, e = cfg_post({"ser_baud": other_baud})
                if s != 200:
                    fault_fail.append("baud: config HTTP %d %s" % (s, e))
                else:
                    c = wait_cat(node, lambda c: not c.get("ok") and "no reply" in str(c.get("err") or ""), unanswered_s)
                    wrong_ok = not c.get("ok") and "no reply" in str(c.get("err") or "")
                    s_b, e_b = cfg_post({"ser_baud": work_snap.get("ser_baud")})
                    c2 = wait_cat(node, lambda c: c.get("ok") and not c.get("paused"), 20)
                    back_ok = (s_b == 200 and bool(c2.get("ok"))
                               and c2.get("freq") == target and c2.get("mode") == want_mode)
                    if not (wrong_ok and back_ok):
                        fault_fail.append("baud: wrong setting shows no reply=%s (%s), restore=%s"
                                          % (wrong_ok, c.get("err") or "no error", back_ok))

                # 10c. CI-V address faults
                if model in CIV_MODELS:
                    cur_addr = civ_addr_of(work_snap, model)
                    other_addr = 0x42 if cur_addr != 0x42 else 0x43
                    s, e = cfg_post({"cat_civ_addr": "%02X" % other_addr})
                    if model == 11:     # a G90 answers a request sent to any address (checked on one): nothing to see
                        log("info: wrong CI-V address skipped: the G90 answers any address")
                        s, e = cfg_post({"cat_civ_addr": work_snap.get("cat_civ_addr")})
                    elif s != 200:
                        fault_fail.append("address: config HTTP %d %s" % (s, e))
                    else:
                        c = wait_cat(node, lambda c: not c.get("ok") and "no reply" in str(c.get("err") or ""), unanswered_s)
                        wrong_ok = not c.get("ok") and "no reply" in str(c.get("err") or "")
                        s_b, e_b = cfg_post({"cat_civ_addr": work_snap.get("cat_civ_addr")})
                        c2 = wait_cat(node, lambda c: c.get("ok") and not c.get("paused"), 20)
                        back_ok = (s_b == 200 and bool(c2.get("ok"))
                                   and c2.get("freq") == target and c2.get("mode") == want_mode)
                        if not (wrong_ok and back_ok):
                            fault_fail.append("wrong address: no reply=%s (%s), restore=%s"
                                              % (wrong_ok, c.get("err") or "no error", back_ok))
                    s, e = cfg_post({"cat_civ_addr": "GG"})
                    if model in CIV_DEFAULT:    # unreadable text means the model's default address, not an error
                        s, e = cfg_post({"cat_civ_addr": work_snap.get("cat_civ_addr")})
                    elif s != 200:
                        fault_fail.append("invalid address: config HTTP %d %s" % (s, e))
                    else:
                        c = wait_cat(node, lambda c: not c.get("ok") and "CI-V address" in str(c.get("err") or ""), 8)
                        invalid_ok = not c.get("ok") and "CI-V address" in str(c.get("err") or "")
                        s_cmd, b_cmd, _ = node.req("POST", "/api/cat", {"freq": target})
                        invalid_cmd = s_cmd == 409 and "CI-V address" in err_text(b_cmd)
                        s_b, e_b = cfg_post({"cat_civ_addr": work_snap.get("cat_civ_addr")})
                        c2 = wait_cat(node, lambda c: c.get("ok") and not c.get("paused"), 20)
                        back_ok = (s_b == 200 and bool(c2.get("ok"))
                                   and c2.get("freq") == target and c2.get("mode") == want_mode)
                        if not (invalid_ok and invalid_cmd and back_ok):
                            fault_fail.append("invalid address: status error=%s, command 409=%s, restore=%s"
                                              % (invalid_ok, invalid_cmd, back_ok))
                check("no-radio and wrong-settings faults", "PASS" if not fault_fail else "FAIL",
                      "radio Off, wrong baud%s all reported and recovered"
                      % (", wrong and invalid CI-V address" if model in CIV_MODELS else "")
                      + ("" if not fault_fail else "; " + "; ".join(fault_fail)))

                # 11. soak: status reads, commands and TCP poll queries, no reboot
                if a.soak_minutes > 0:
                    minutes = a.soak_minutes
                    soak_t0 = time.time()
                    soak_end = soak_t0 + minutes * 60
                    cur_cfg = get_cfg(node) or cfg
                    port = int(cur_cfg.get("ser_tcp_port") or 4001)
                    addr = civ_addr_of(cur_cfg, model)
                    soak_fail, heaps = [], []

                    def sfail(msg):
                        if len(soak_fail) < 20:
                            soak_fail.append(msg)

                    st_s = node.status() or {}
                    sy_s = st_s.get("sys") or {}
                    up_s0 = st_s.get("uptime", 0)
                    rr_s0 = sy_s.get("reset_reason", rr0)
                    if isinstance(sy_s.get("heap_int"), (int, float)):
                        heaps.append(int(sy_s["heap_int"]))
                    n_status = n_cmd = n_q = 0
                    cmd_max = 0.0
                    next_cmd, next_tcp = time.time(), time.time() + min(20.0, max(1.0, minutes * 30))
                    while time.time() < soak_end:
                        now = time.time()
                        try:
                            st = node.status()
                        except OSError as e:
                            st = None
                            sfail("status %s: %s" % (type(e).__name__, e))
                        if st is None:
                            sfail("status did not answer")
                        else:
                            n_status += 1
                            sy = st.get("sys") or {}
                            if isinstance(sy.get("heap_int"), (int, float)):
                                heaps.append(int(sy["heap_int"]))
                            if st.get("uptime", 0) < up_s0:
                                sfail("uptime went back")
                            if sy.get("reset_reason", rr_s0) != rr_s0:
                                sfail("reset reason changed")
                            cc = st.get("cat") or {}
                            if not cc.get("ok") or cc.get("paused"):
                                sfail("cat not ok or paused: %s" % (cc.get("err") or "busy"))
                            elif cc.get("freq") != target:
                                sfail("freq %s, wanted %s" % (fmt_hz(cc.get("freq", 0)), fmt_hz(target)))
                        if now >= next_cmd:
                            t0 = time.time()
                            try:
                                s, b, _ = node.req("POST", "/api/cat", {"freq": target}, timeout=10)
                            except OSError as e:
                                s, b = 0, str(e).encode()
                            cmd_max = max(cmd_max, time.time() - t0)
                            if s == 200:
                                n_cmd += 1
                            else:
                                sfail("command HTTP %s %s" % (s, err_text(b)))
                            next_cmd = time.time() + 3.0
                        if time.time() >= next_tcp:
                            cur_ser = (get_cfg(node) or {}).get("ser_enable")
                            if cur_ser != 1:
                                s, e = cfg_post({"ser_enable": 1})
                                if s == 200:
                                    state["ser_changed"] = True
                                    time.sleep(1.0)
                                else:
                                    sfail("enable pass-through HTTP %d %s" % (s, e))
                            sock = tcp_open(node.host, port, tries=4)
                            if sock is None:
                                sfail("TCP connect failed")
                            else:
                                try:
                                    q_ok, q_detail = tcp_query(sock, model, addr)
                                finally:
                                    sock.close()
                                if q_ok:
                                    n_q += 1
                                else:
                                    sfail("TCP query failed: %s" % q_detail)
                                wait_cat(node, lambda c: not c.get("paused"), 5)
                                time.sleep(min(settle, 2.0))
                                c = cat_of(node)[1]
                                if not c.get("ok") or c.get("paused"):
                                    sfail("polling did not resume after TCP query")
                            next_tcp = time.time() + 20.0
                        time.sleep(max(0.0, min(1.0, soak_end - time.time())))
                    end_st = node.status() or {}
                    end_sy = end_st.get("sys") or {}
                    c = wait_cat(node, lambda c: c.get("ok") and not c.get("paused"), 10)
                    heap_min = min(heaps) if heaps else 0
                    heap_end = int(end_sy.get("heap_int") or 0)
                    elapsed = time.time() - soak_t0
                    up_end = end_st.get("uptime", 0)
                    uptime_grew = up_end >= up_s0 + elapsed * 0.8
                    if not uptime_grew:
                        sfail("uptime grew %ss in %.0fs" % (up_end - up_s0, elapsed))
                    soak_ok = (not soak_fail and n_status > 0 and n_cmd > 0 and bool(c.get("ok"))
                               and up_end >= up_s0 and end_sy.get("reset_reason", rr_s0) == rr_s0
                               and heap_min >= 8 * 1024)
                    check("CAT soak (%g min)" % minutes, "PASS" if soak_ok else "FAIL",
                          "%d status reads, %d commands, %d TCP queries; slowest command %.2f s; "
                          "uptime +%ss in %.0fs; heap low %.1f KB, end %.1f KB; radio answers=%s"
                          % (n_status, n_cmd, n_q, cmd_max, up_end - up_s0, elapsed,
                             heap_min / 1024.0, heap_end / 1024.0, bool(c.get("ok")))
                          + ("" if not soak_fail else "; " + "; ".join(soak_fail[:4])))
                    if state["ser_changed"]:
                        ok_s, why_s = restore_work_settings()
                        if not ok_s:
                            check("pass-through turned off after soak", "FAIL", why_s)
                        wait_cat(node, lambda c: c.get("ok") and not c.get("paused"), 15)
                else:
                    log("info: CAT soak skipped (--soak-minutes 0)")

                # 12. Detect radio
                if not a.no_detect:
                    found, msg = detect_radio(node)
                    state["detect_done"] = True
                    check("Detect radio", "PASS" if found else "FAIL", msg)
                    time.sleep(0.5)
                    c = wait_cat(node, lambda c: c.get("ok"), 10)
                    check("radio answers after Detect", "PASS" if c.get("ok") else "FAIL",
                          "%s (%s)" % (c.get("radio") or "none", c.get("err") or "ok"))
                    if found and "Xiegu" not in str(c.get("radio") or "") and orig["radio"] and "Xiegu" in orig["radio"]:
                        log("info: a Xiegu answers CI-V as the Icom it imitates; Detect saves that Icom. "
                            "The script puts your Xiegu setting back.")
                else:
                    log("info: Detect radio skipped (--no-detect)")
    except Exception as e:                    # a lost socket must give a verdict, not a traceback
        check("CAT checks", "FAIL", "%s: %s" % (type(e).__name__, e))
    finally:
        if state["sock"] is not None:
            try:
                state["sock"].close()
            except OSError:
                pass
            state["sock"] = None
        try:
            restore_work_settings()             # radio control on, so the radio can be put back
        except Exception:
            pass
        try:
            restore_radio()
        except Exception as e:
            restore["ok"], restore["why"] = False, "%s: %s" % (type(e).__name__, e)
        try:
            ok_s, why_s = restore_settings()    # then the settings exactly as found at start
        except Exception as e:
            ok_s, why_s = False, "%s: %s" % (type(e).__name__, e)

    # after the cleanup: settings, radio state and node health
    cur_cfg = get_cfg(node) or {}
    diff = [k for k in CAT_CFG_KEYS if k in snap and cur_cfg.get(k) != snap.get(k)]
    if snap.get("ser_enable") is not None and cur_cfg.get("ser_enable") != snap.get("ser_enable"):
        diff.append("ser_enable")
    check("settings restored", "PASS" if not diff else "FAIL",
          "same as before" if not diff else "still different: " + ", ".join(diff))

    if restore["tried"]:
        check("radio state restored", "PASS" if restore["ok"] else "FAIL",
              "%s, mode %s (%s)" % (fmt_hz(radio_home["freq"]), radio_home["mode"] or "-", restore["why"]))

    st = node.status()
    up = (st or {}).get("uptime", 0)
    rr = ((st or {}).get("sys") or {}).get("reset_reason", "")
    check("node stayed up", "PASS" if st is not None and up >= up0 and rr == rr0 else "FAIL",
          "uptime %ss, reset '%s' (was %ss, '%s')" % (up, rr, up0, rr0))

    print("\nRESULT:", "FAIL" if "FAIL" in checks else "PASS with warnings" if "WARN" in checks else "PASS")
    sys.exit(1 if "FAIL" in checks else 0)


if __name__ == "__main__":
    main()
