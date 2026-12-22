#!/usr/bin/env python3
"""CAT control test for a running node with a radio wired to its CAT jack.

  python tools/cattest.py --host 10.80.211.251 --password ADMIN
  python tools/cattest.py --host 10.80.211.251 --password ADMIN --freq 146.520

Needs a radio on the CAT jack (for a Xiegu G90 on the breadboard, see
docs/breadboard-full.md) and Settings > CAT port already set to it. If *Radio
to control* is Off, the script runs Detect radio first. Put the radio on a
dummy load or a quiet frequency: the test changes frequency and mode, sends
low power and simplex where the model supports them, never keys the
transmitter, and puts the frequency, mode, node settings and override file
back at the end. The radio profile is read from /api/cat/profiles. Without
--freq the test uses a calling frequency inside the profile bands; --freq
outside the profile bands stops with the band list.

What it checks:
- the radio answers: /api/status has cat.ok, a frequency and a mode;
- set frequency and set mode: POST /api/cat, then the poll reads the new
  values back from the radio;
- operations the model does not support (caps in /api/status): HTTP 409
  "not supported by this radio"; the ones it supports are sent and accepted;
- power readback: on CI-V radios, set watts at the low and high end and check
  that the polled status power_w follows;
- tuner switch: on tuner-capable radios, turn the tuner on and off and check
  the readback; the original state is put back. The Tune action is sent only
  with --tune, because it makes the radio transmit a carrier;
- the profile matches /api/cat/profiles: label and capability flags;
- out-of-band frequency: a frequency outside the profile bands gets 409
  "frequency is outside this radio's bands" and the radio does not change;
- override file: a bad file gets 400 with a line number and the old profile
  stays active; a good file that narrows one band excludes a frequency that
  was inside the old band; the original override is put back;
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
  queries; --soak-burst-every adds a 10-command burst and a TCP garbage pass
  every N minutes; checks no reboot, the radio still answers and internal RAM
  stays above 8 KB;
- Detect radio finds the radio, and the saved settings are put back;
- the node stayed up (uptime did not go back, reset reason did not change).

Memory recall is not sent (there is no readback to prove it or restore it):
check that one by hand on the Radio control tile. On a breadboard wired
straight to a G90 the jack has no MOSFET inverters, so Detect radio cannot
work ("the 3.5 mm tip is held low"): use --no-detect there. A true no-radio
test (radio off or CAT cord unplugged) and a radio power cycle need a person
at the bench; the plan lists those manual steps. Prints one RESULT line and
exits 1 on FAIL. A WARN does not fail the run.
"""
import argparse, json, os, socket, sys, threading, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from loadtest import Node, log, raw_http

SNAP_KEYS = ("cat_profile", "cat_civ_addr", "cat_poll_ms", "ser_enable", "ser_tcp_port",
             "ser_baud", "ser_line", "ser_format")
CAT_CFG_KEYS = ("cat_profile", "cat_civ_addr", "cat_poll_ms", "ser_baud", "ser_line", "ser_format")
BAUDS = (1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200)
LINES = ("3.5 mm", "3.5 mm CI-V", "3.5 mm inverted")
CAP_SSB, CAP_SHIFT, CAP_TONE, CAP_POWER, CAP_MEM, CAP_DIG, CAP_FM, CAP_TUNER = 1, 2, 4, 8, 16, 32, 64, 128
CAP_BITS = {"ssb": CAP_SSB, "shift": CAP_SHIFT, "tone": CAP_TONE,
            "power": CAP_POWER, "mem": CAP_MEM, "dig": CAP_DIG, "fm": CAP_FM,
            "tuner": CAP_TUNER}
CALLING_HZ = (14074000, 146520000)
XIE_ANY_ADDR = ("g90", "x6100", "x108g")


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


def get_profiles(node):
    """GET /api/cat/profiles, or None when the node did not answer it."""
    s, b, _ = node.req("GET", "/api/cat/profiles")
    if s != 200:
        return None
    try:
        return json.loads(b)
    except ValueError:
        return None


def find_profile(data, profile_id):
    for profile in (data or {}).get("profiles") or []:
        if profile.get("id") == profile_id:
            return profile
    return None


def caps_mask(caps):
    return sum(CAP_BITS.get(cap, 0) for cap in (caps or []))


def profile_freq_ok(profile, hz):
    if profile.get("any_band"):
        return True
    return any(int(b.get("low_hz", 0)) <= hz <= int(b.get("high_hz", 0))
               for b in profile.get("bands") or [])


def mhz_text(hz):
    hz = int(hz)
    return ("%d.%06d" % (hz // 1000000, hz % 1000000)).rstrip("0").rstrip(".") or "0"


def bands_text(profile):
    if profile.get("any_band"):
        return "any band"
    parts = ["%s-%s MHz" % (mhz_text(b.get("low_hz", 0)), mhz_text(b.get("high_hz", 0)))
             for b in profile.get("bands") or []]
    return ", ".join(parts) or "no bands"


def default_freq(profile):
    """A calling frequency inside the profile bands (MHz)."""
    if profile.get("any_band"):
        return 14.074
    for hz in CALLING_HZ:
        if profile_freq_ok(profile, hz):
            return hz / 1e6
    bands = profile.get("bands") or []
    if bands:
        lo, hi = int(bands[0].get("low_hz", 0)), int(bands[0].get("high_hz", 0))
        return ((lo + hi) / 2.0) / 1e6
    return 14.074


def outside_freq(profile):
    """A legal global frequency that is outside the profile bands, or None."""
    if profile.get("any_band"):
        return None
    for hz in (146520000, 14074000, 28500000, 50200000, 440000000,
               1245000000, 100000, 1999000000):
        if not profile_freq_ok(profile, hz):
            return hz
    return None


def override_block(profile, bands):
    """A valid override block that replaces one profile with the given bands."""
    lines = ["profile %s" % profile["id"],
             "  name = %s" % profile.get("label", profile["id"]),
             "  proto = %s" % profile.get("proto", "kenwood")]
    if profile.get("proto") == "civ" and int(profile.get("civ") or 0) > 0:
        lines.append("  civ = 0x%02X" % int(profile["civ"]))
    caps = [cap for cap in profile.get("caps") or [] if cap in CAP_BITS]
    if caps:
        lines.append("  caps = " + ", ".join(caps))
    lines.append("  max_w = %d" % int(profile.get("max_w") or 0))
    power = profile.get("power") or {}
    watts = power.get("watts") or []
    if power.get("kind") == "range" and len(watts) == 2:
        lines.append("  power = %d-%d" % (watts[0], watts[1]))
    elif power.get("kind") == "steps" and watts:
        lines.append("  power = " + ", ".join(str(w) for w in watts))
    for lo, hi in bands:
        lines.append("  band = %s-%s" % (mhz_text(lo), mhz_text(hi)))
    return "\n".join(lines) + "\n"


def narrow_override(profile, target_hz):
    """Build a good override with one band narrowed around target_hz.

    Returns (text, probe_hz, narrowed_bands): probe_hz was inside the old band
    and is outside the narrowed one.
    """
    if profile.get("any_band") or not profile.get("bands"):
        lo = max(100000, target_hz - 50000)
        hi = min(2000000000, target_hz + 50000)
        if lo >= target_hz:
            lo = max(100000, target_hz - 1000)
        if hi <= target_hz:
            hi = min(2000000000, target_hz + 1000)
        probe = None
        for cand in (target_hz + 200000, target_hz - 200000,
                     target_hz + 1000000, target_hz - 1000000):
            if 100000 <= cand <= 2000000000 and not lo <= cand <= hi:
                probe = cand
                break
        if probe is None:
            raise ValueError("no frequency outside the narrowed band")
        bands = [(lo, hi)]
        return override_block(profile, bands), probe, bands
    bands = [(int(b["low_hz"]), int(b["high_hz"])) for b in profile.get("bands") or []]
    for i, (lo, hi) in enumerate(bands):
        if not lo <= target_hz <= hi or hi - lo < 4:
            continue
        if hi - target_hz >= 2:
            new_hi = target_hz + (hi - target_hz) // 2
            probe, narrowed = hi, (lo, new_hi)
        elif target_hz - lo >= 2:
            new_lo = target_hz - (target_hz - lo) // 2
            probe, narrowed = lo, (new_lo, hi)
        else:
            continue
        updated = list(bands)
        updated[i] = narrowed
        return override_block(profile, updated), probe, updated
    raise ValueError("no profile band can be narrowed around the test frequency")


def civ_addr_of(cfg, profile):
    s = str(cfg.get("cat_civ_addr") or "").strip()
    if s:
        try:
            v = int(s[:-1] if s[-1] in "hH" else s, 16)
            if 0 < v < 0xE0:
                return v
        except ValueError:
            pass
    return int(profile.get("civ") or 0) if profile.get("proto") == "civ" else 0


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


def garbage_frames(profile, addr):
    """Bytes that cannot key the transmitter or change a memory, for churn tests."""
    proto = str(profile.get("proto") or "")
    if proto == "civ":
        pre = bytes([0xfe, 0xfe, addr]) if addr else b"\xfe\xfe"
        # no FE FE <addr> E0 <cmd> ... FD frame is completed: no FD follows the command
        return [b"\x00\x55\xaa\xff" * 64, b"\xfe" * 64, pre + b"\xe0" + b"\x00" * 32, b"\xfd\x00\x55"]
    if proto == "yaesu5":
        # 5-byte Yaesu: last byte 0x55 is not a command; short frames are ignored
        return [bytes([0x55]) * 65, b"\x00\x00", bytes([0x00]) * 7]
    if proto == "kenwood_fm":
        return [b"\x00\x55\xaa\xff" * 64, b"\xfe" * 64 + b"\r", b"ZZ\r"]
    return [b"\x00\x55\xaa\xff" * 64, b"\xfe" * 64 + b";", b"ZZ;"]


def tcp_query(sock, profile, addr):
    """Send one poll query over the pass-through and look for the radio's reply."""
    proto = str(profile.get("proto") or "")
    if proto == "civ":
        if not addr:
            return False, "CI-V address is not set: no query frame"
        tx = bytes([0xFE, 0xFE, addr, 0xE0, 0x03, 0xFD])
        want = bytes([0xFE, 0xFE, 0xE0, addr, 0x03])
        need = 0
    elif proto in ("kenwood", "yaesu"):
        tx, want, need = b"FA;", b"FA", 0
    elif proto == "kenwood_fm":
        tx, want, need = b"FO 0\r", b"FO ", 0
    elif proto == "yaesu5":
        tx, want, need = bytes([0, 0, 0, 0, 0x03]), None, 5
    else:
        return False, "no query frame for this profile"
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
    ap.add_argument("--freq", type=float, default=None,
                    help="test frequency in MHz inside the profile bands (default: a calling frequency for the profile)")
    ap.add_argument("--no-detect", action="store_true", help="skip the Detect radio check")
    ap.add_argument("--tune", action="store_true",
                    help="send the tuner Tune action (the radio transmits a carrier; dummy load only)")
    ap.add_argument("--soak-minutes", type=float, default=1.0,
                    help="minutes of CAT soak at the end (default 1; 0 skips it)")
    ap.add_argument("--soak-burst-every", type=float, default=0.0,
                    help="minutes between a command burst and TCP churn in the soak (0 = off)")
    a = ap.parse_args()
    if not a.password:
        ap.error("--password is needed: the test uses a login")
    if a.freq is not None and not 0.1 <= a.freq <= 2000:
        ap.error("--freq must be 0.1 to 2000 MHz")
    if a.soak_minutes < 0:
        ap.error("--soak-minutes must be 0 or more")
    if a.soak_burst_every < 0:
        ap.error("--soak-burst-every must be 0 or more")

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
            "on": bool(cat0), "radio": cat0.get("radio", ""),
            "profile": str(snap.get("cat_profile") or "")}
    target = 0
    state = {"sock": None, "ser_changed": False, "detect_done": False, "radio_tested": False,
             "tuner_cap": False}  # JSON tuner: 0 off, 1 on, 2 tuning (absent = not read)
    restore = {"tried": False, "ok": False, "why": ""}
    override_snap = {"attempted": False, "text": "", "changed": False, "ok": False, "why": "not tested"}
    work_snap = dict(snap)                 # working settings after any auto-Detect
    radio_home = {"freq": orig["freq"], "mode": orig["mode"]}
    tuner_home = {"known": False, "on": False}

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

    def restore_override():
        """Put the override file back as it was before the override test."""
        if not override_snap["changed"]:
            return True, "no change"
        if override_snap["text"]:
            s, b, _ = node.req("POST", "/api/cat/profiles/file", {"text": override_snap["text"]})
            if s == 200:
                override_snap["changed"] = False
                return True, "override text put back"
            return False, "override restore HTTP %d %s" % (s, err_text(b))
        s, b, _ = node.req("POST", "/api/cat/profiles/clear", {})
        if s == 200:
            override_snap["changed"] = False
            return True, "override cleared again"
        return False, "override clear HTTP %d %s" % (s, err_text(b))

    def restore_radio():
        """Put the radio's frequency and mode back. Numeric values only."""
        if not state["radio_tested"]:
            return
        restore["tried"] = True
        if not (radio_home["freq"] and radio_home["mode"] and str(work_snap.get("cat_profile") or "")):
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
        tuner_ok = True
        if state.get("tuner_cap") and tuner_home["known"]:
            want_t = 1 if tuner_home["on"] else 0
            if cur.get("tuner") in (0, 1) and cur.get("tuner") != want_t:
                s, b, _ = node.req("POST", "/api/cat", {"tuner": tuner_home["on"]})
                notes.append("tuner HTTP %d" % s)
                time.sleep(settle)
                cur = cat_of(node)[1]
            tuner_ok = (cur.get("tuner") == 2 if cur.get("tuner") == 2 else cur.get("tuner") == want_t)
        restore["ok"] = (cur.get("freq") == radio_home["freq"] and cur.get("mode") == radio_home["mode"]
                         and tuner_ok)
        restore["why"] = "now %s %s%s (%s)" % (fmt_hz(cur.get("freq", 0)), cur.get("mode") or "-",
                                              "" if tuner_ok else " tuner not put back",
                                              ", ".join(notes) or "no change needed")

    try:
        profile_id = str(cfg.get("cat_profile") or "")
        if not profile_id:
            if a.no_detect:
                check("radio configured", "FAIL", "Radio to control is Off: set Settings > CAT port, or run without --no-detect")
            else:
                log("Radio to control is Off: running Detect radio first")
                found, msg = detect_radio(node)
                state["detect_done"] = True
                check("Detect radio", "PASS" if found else "FAIL", msg)
                cfg = get_cfg(node) or cfg
                profile_id = str(cfg.get("cat_profile") or "")
        profile = None
        work_done = True
        if profile_id:
            profiles_data = get_profiles(node)
            if not profiles_data:
                check("radio profile", "FAIL", "GET /api/cat/profiles did not answer")
            else:
                profile = find_profile(profiles_data, profile_id)
                if not profile:
                    check("radio profile", "FAIL", "cat_profile '%s' is not in /api/cat/profiles" % profile_id)
                else:
                    work_done = False
        elif state["detect_done"]:
            check("radio answers", "FAIL", "Detect radio saved no radio profile")

        if not work_done:
            live_cfg = get_cfg(node) or cfg
            cfg = live_cfg
            work_snap = {k: live_cfg.get(k) for k in SNAP_KEYS}
            if a.freq is None:
                target = int(round(default_freq(profile) * 1e6))
                log("info: test frequency %s from profile %s (--freq not given)" % (fmt_hz(target), profile["id"]))
            else:
                target = int(round(a.freq * 1e6))
                if not profile_freq_ok(profile, target):
                    check("test frequency", "FAIL",
                          "%s is outside profile %s bands: %s"
                          % (fmt_hz(target), profile["id"], bands_text(profile)))
                    work_done = True

        if not work_done:
            baud_i = int(cfg.get("ser_baud") or 0)
            line_i = int(cfg.get("ser_line") or 0)
            baud = BAUDS[baud_i] if 0 <= baud_i < len(BAUDS) else 0
            line = LINES[line_i] if 0 <= line_i < len(LINES) else "?"
            check("settings", "PASS", "profile %s (%s), %d baud, %s, CI-V address '%s', poll %s ms"
                  % (profile["id"], profile.get("label", ""), baud, line,
                     cfg.get("cat_civ_addr") or "", cfg.get("cat_poll_ms")))

            cat = wait_cat(node, lambda c: c.get("ok"), 10)
            if not cat.get("ok"):
                check("radio answers", "FAIL",
                      cat.get("err") or ("no cat object in /api/status: radio control is off" if not cat else "no reply from the radio"))
            else:
                caps = int(cat.get("caps") or 0)
                orig["freq"], orig["mode"] = cat.get("freq", 0), cat.get("mode", "")
                orig["radio"] = cat.get("radio", orig["radio"])
                radio_home["freq"], radio_home["mode"] = orig["freq"], orig["mode"]
                if caps & CAP_TUNER and cat.get("tuner") in (0, 1):
                    tuner_home["known"] = True
                    tuner_home["on"] = (cat.get("tuner") == 1)
                settle = min(max(int(cfg.get("cat_poll_ms") or 1000) / 1000.0, 0.8), 3.0) + 0.5
                check("radio answers", "PASS", "%s, %s %s (caps 0x%02x)"
                      % (cat.get("radio"), fmt_hz(orig["freq"]), orig["mode"] or "-", caps))
                profile_caps = caps_mask(profile.get("caps"))
                label_ok = str(cat.get("radio") or "") == str(profile.get("label") or "")
                caps_ok = caps == profile_caps
                check("profile matches", "PASS" if label_ok and caps_ok else "FAIL",
                      "id %s, status label '%s', profile label '%s', caps 0x%02x (profile 0x%02x)"
                      % (profile["id"], cat.get("radio") or "", profile.get("label") or "", caps, profile_caps))
                state["radio_tested"] = True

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
                if not caps & CAP_FM and not caps & CAP_SSB:
                    modes = ("AM",)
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
                    unsupported += [("power", {"power": "low"}), ("power_w", {"power_w": 5})]
                if not caps & CAP_FM:
                    unsupported.append(("mode FM", {"mode": "FM"}))
                if not caps & CAP_TUNER:
                    unsupported += [("tuner", {"tuner": True}), ("tune", {"tune": True})]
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
                    pw = profile.get("power") or {}
                    pwatts = pw.get("watts") or []
                    if pw.get("kind") in ("range", "steps") and pwatts:
                        sup.append(("power %d W" % pwatts[0], {"power_w": pwatts[0]}))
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
                # 4a. power readback (CI-V 14 0A) and the tuner switch
                if caps & CAP_POWER and str(profile.get("proto") or "") == "civ":
                    pw = profile.get("power") or {}
                    pk = pw.get("kind")
                    pwatts = [int(w) for w in (pw.get("watts") or []) if int(w) > 0]
                    maxw = int(profile.get("max_w") or 0)
                    if pk == "range" and len(pwatts) == 2:
                        probes = [pwatts[0], pwatts[1]]
                    elif pk == "steps" and pwatts:
                        probes = [pwatts[0], pwatts[-1]]
                    elif maxw > 0:
                        probes = [min(maxw, 5), maxw]
                    else:
                        probes = []
                    if probes:
                        pbad = []
                        for w in probes:
                            s, b, _ = node.req("POST", "/api/cat", {"power_w": w}, timeout=10)
                            if s != 200:
                                pbad.append("set %d W -> HTTP %d %s" % (w, s, err_text(b)))
                                continue
                            time.sleep(settle + 0.3)
                            _, c = cat_of(node)
                            got = int(c.get("power_w") or 0)
                            tol = 2 if pk == "range" and maxw >= 10 else 1
                            if not got or abs(got - w) > tol:
                                pbad.append("set %d W, status reads %s W" % (w, got or "none"))
                        check("power readback", "PASS" if not pbad else "FAIL",
                              "set %s W, status power_w matched=%s"
                              % ("/".join(str(w) for w in probes), not pbad)
                              + ("" if not pbad else "; " + "; ".join(pbad)))
                if caps & CAP_TUNER:
                    state["tuner_cap"] = True
                    tbad = []
                    base_t = cat_of(node)[1].get("tuner")
                    if base_t not in (0, 1):
                        tbad.append("status tuner %s, expected 0 (off) or 1 (on)"
                                    % (base_t if base_t is not None else "missing"))
                    else:
                        for want in (base_t != 1, base_t == 1):
                            s, b, _ = node.req("POST", "/api/cat", {"tuner": want}, timeout=10)
                            if s != 200:
                                tbad.append("tuner %s -> HTTP %d %s"
                                            % ("on" if want else "off", s, err_text(b)))
                                continue
                            want_n = 1 if want else 0
                            c = wait_cat(node, lambda c, wn=want_n: c.get("tuner") == wn,
                                         max(3.0, settle + 2.0))
                            if c.get("tuner") != want_n:
                                tbad.append("asked tuner %s, status %s"
                                            % ("on" if want else "off", c.get("tuner")))
                    check("tuner switch", "PASS" if not tbad else "FAIL",
                          "on and off read back from the radio" if not tbad else "; ".join(tbad))
                    if a.tune:
                        ubad = []
                        s, b, _ = node.req("POST", "/api/cat", {"tune": True}, timeout=15)
                        if s != 200:
                            ubad.append("tune -> HTTP %d %s" % (s, err_text(b)))
                        else:
                            c = wait_cat(node, lambda c: c.get("tuner") in (1, 2), 8)
                            if c.get("tuner") not in (1, 2):
                                ubad.append("status tuner %s after tune, expected 1 (on) or 2 (tuning)"
                                            % c.get("tuner"))
                            wait_cat(node, lambda c: c.get("tuner") != 2, 30)
                        check("tune cycle", "PASS" if not ubad else "FAIL",
                              "tune accepted and the radio left tuning" if not ubad else "; ".join(ubad))
                        if tuner_home["known"]:
                            node.req("POST", "/api/cat", {"tuner": tuner_home["on"]}, timeout=10)
                            wait_cat(node, lambda c: c.get("tuner") == (1 if tuner_home["on"] else 0), 8)
                    else:
                        log("info: Tune was not sent (--tune not given: it makes the radio transmit a carrier)")
                if caps & CAP_MEM:
                    log("info: memory recall was not sent (no readback to verify or restore it: check by hand)")

                # 4b. a frequency outside the profile bands must be refused
                oob_hz = outside_freq(profile)
                if oob_hz is None:
                    check("out-of-band frequency refused", "WARN",
                          "profile %s has no band limit" % profile["id"])
                else:
                    before_oob = cat_of(node)[1]
                    s, b, _ = node.req("POST", "/api/cat", {"freq": oob_hz})
                    e = err_text(b)
                    time.sleep(settle)
                    after_oob = cat_of(node)[1]
                    refused = s == 409 and "outside this radio's bands" in e
                    unchanged = (after_oob.get("freq") == before_oob.get("freq")
                                 and after_oob.get("mode") == before_oob.get("mode"))
                    check("out-of-band frequency refused", "PASS" if refused and unchanged else "FAIL",
                          "%s -> HTTP %d %s; radio still %s %s=%s"
                          % (fmt_hz(oob_hz), s, e or "-", fmt_hz(after_oob.get("freq", 0)),
                             after_oob.get("mode") or "-", unchanged))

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
                       ({"power_w": 0}, "power_w must be"),
                       ({"power_w": 2.5}, "power_w must be"),
                       ({"power_w": 70000}, "power_w must be"),
                       ({"tuner": "on"}, "nothing to set"),
                       ({"tuner": 1}, "nothing to set"),
                       ({"tuner": None}, "nothing to set"),
                       ({"tune": False}, "nothing to set"),
                       ({"tune": "yes"}, "nothing to set"),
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
                bad_cfg = [({"cat_profile": "x" * 16}, "cat_profile is longer than 15 characters"),
                           ({"cat_profile": 5}, "cat_profile must be a string"),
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
                      "%d bad settings -> 400=%s; poll 250 and 10000 ms accepted=%s; poll restored=%s"
                      % (len(bad_cfg), not cfg_res, not poll_bad, poll_same)
                      + ("" if not cfg_res else "; " + "; ".join(cfg_res))
                      + ("" if not poll_bad else "; " + "; ".join(poll_bad)))

                # 5b. override file: a bad file is rejected, a good narrowed file is active
                cur_profiles = get_profiles(node)
                cur_profile = find_profile(cur_profiles, profile["id"]) if cur_profiles else None
                ov_before = (cur_profiles or {}).get("override") or {}
                ov_state, ov_count_before = ov_before.get("state"), ov_before.get("count")
                if not cur_profiles or not cur_profile:
                    check("override test", "FAIL", "could not read profiles before the override test")
                elif ov_state in ("error", "not_ready"):
                    check("override test", "WARN",
                          "override state is %s; skipped so the existing file is not changed" % ov_state)
                else:
                    s_o, b_o, _ = node.req("GET", "/api/cat/profiles/file")
                    if s_o != 200:
                        check("override test", "WARN", "GET /api/cat/profiles/file -> HTTP %d; skipped" % s_o)
                    else:
                        override_snap["attempted"] = True
                        override_snap["text"] = b_o.decode("utf-8", "replace")
                        override_snap["changed"] = True
                        bad_text = "profile %s\n  name = Bad test\n  proto = nope\n  band = any\n" % profile["id"]
                        s_bad, b_bad, _ = node.req("POST", "/api/cat/profiles/file", {"text": bad_text})
                        try:
                            bad_j = json.loads(b_bad)
                        except ValueError:
                            bad_j = {}
                        bad_errors = bad_j.get("errors") if isinstance(bad_j, dict) else None
                        line_hit = next((err.get("line") for err in (bad_errors or [])
                                         if isinstance(err, dict) and isinstance(err.get("line"), int)
                                         and err.get("line") > 0), None)
                        after_bad = get_profiles(node)
                        ov_after = (after_bad or {}).get("override") or {}
                        old_active = (find_profile(after_bad, profile["id"]) == cur_profile
                                      and ov_after.get("state") == ov_state
                                      and ov_after.get("count") == ov_count_before)
                        check("bad override rejected",
                              "PASS" if s_bad == 400 and line_hit is not None and old_active else "FAIL",
                              "HTTP %d, line %s; old profile active=%s"
                              % (s_bad, line_hit if line_hit is not None else "none", old_active)
                              + ("" if s_bad == 400 else " (%s)" % err_text(b_bad)))
                        try:
                            narrow_text, probe_hz, narrow_bands = narrow_override(cur_profile, target)
                        except ValueError as err:
                            check("good override narrows band", "FAIL", str(err))
                        else:
                            s_good, b_good, _ = node.req("POST", "/api/cat/profiles/file", {"text": narrow_text})
                            try:
                                good_j = json.loads(b_good)
                            except ValueError:
                                good_j = {}
                            if not (s_good == 200 and isinstance(good_j, dict) and good_j.get("ok")):
                                check("good override narrows band", "FAIL",
                                      "POST /api/cat/profiles/file -> HTTP %d %s" % (s_good, err_text(b_good)))
                            else:
                                profs2 = get_profiles(node)
                                prof2 = find_profile(profs2, profile["id"])
                                expected_bands = [{"low_hz": lo, "high_hz": hi} for lo, hi in narrow_bands]
                                narrow_ok = bool(prof2) and prof2.get("bands") == expected_bands
                                s_t, b_t, _ = node.req("POST", "/api/cat", {"freq": target})
                                time.sleep(settle)
                                cat_t = cat_of(node)[1]
                                target_ok = s_t == 200 and cat_t.get("freq") == target
                                s_p, b_p, _ = node.req("POST", "/api/cat", {"freq": probe_hz})
                                e_p = err_text(b_p)
                                time.sleep(settle)
                                cat_p = cat_of(node)[1]
                                probe_ok = s_p == 409 and "outside this radio's bands" in e_p
                                unchanged = cat_p.get("freq") == target
                                check("good override narrows band",
                                      "PASS" if narrow_ok and target_ok and probe_ok and unchanged else "FAIL",
                                      "profile %s bands=%s; %s accepted=%s; %s -> HTTP %d %s; radio still %s=%s"
                                      % (profile["id"], "new" if narrow_ok else "not updated",
                                         fmt_hz(target), target_ok, fmt_hz(probe_hz), s_p, e_p or "-",
                                         fmt_hz(cat_p.get("freq", 0)), unchanged))
                    # Put the original override back at once so later tests use the real bands.
                    if override_snap["changed"]:
                        ok_o, why_o = restore_override()
                        override_snap["ok"], override_snap["why"] = ok_o, why_o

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
                        addr = civ_addr_of(cfg, profile)
                        q_ok, q_detail = tcp_query(sock, profile, addr)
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
                addr = civ_addr_of(cur_cfg, profile)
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
                    g_bodies = garbage_frames(profile, addr)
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
                            q_ok, q_detail = tcp_query(sock, profile, addr)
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
                s, e = cfg_post({"cat_profile": ""})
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
                    s_b, e_b = cfg_post({"cat_profile": work_snap.get("cat_profile")})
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
                if str(profile.get("proto") or "") == "civ":
                    cur_addr = civ_addr_of(work_snap, profile)
                    other_addr = 0x42 if cur_addr != 0x42 else 0x43
                    s, e = cfg_post({"cat_civ_addr": "%02X" % other_addr})
                    if profile["id"] in XIE_ANY_ADDR:     # a Xiegu answers a request sent to any address (checked on one): nothing to see
                        log("info: wrong CI-V address skipped: a Xiegu answers any address")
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
                    if int(profile.get("civ") or 0) > 0:    # unreadable text means the profile's default address, not an error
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
                      % (", wrong and invalid CI-V address" if str(profile.get("proto") or "") == "civ" else "")
                      + ("" if not fault_fail else "; " + "; ".join(fault_fail)))

                # 11. soak: status reads, commands and TCP poll queries, no reboot
                if a.soak_minutes > 0:
                    minutes = a.soak_minutes
                    soak_t0 = time.time()
                    soak_end = soak_t0 + minutes * 60
                    cur_cfg = get_cfg(node) or cfg
                    port = int(cur_cfg.get("ser_tcp_port") or 4001)
                    addr = civ_addr_of(cur_cfg, profile)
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
                    n_status = n_cmd = n_q = n_burst = 0
                    cmd_max = 0.0
                    next_cmd, next_tcp = time.time(), time.time() + min(20.0, max(1.0, minutes * 30))
                    burst_every = a.soak_burst_every * 60.0
                    next_burst = (time.time() + burst_every) if burst_every > 0 else float("inf")
                    next_log = soak_t0 + 1800.0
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
                                    q_ok, q_detail = tcp_query(sock, profile, addr)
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
                        if time.time() >= next_burst:
                            bfail = []
                            for j in range(10):
                                body = {"freq": target} if j % 2 == 0 else {"mode": want_mode}
                                try:
                                    s, b, _ = node.req("POST", "/api/cat", body, timeout=10)
                                except OSError as e:
                                    bfail.append("%s: %s" % (body, type(e).__name__))
                                    continue
                                if s != 200:
                                    bfail.append("%s -> HTTP %d %s" % (body, s, err_text(b)))
                            sock = tcp_open(node.host, port, tries=4)
                            if sock is None:
                                bfail.append("TCP connect failed")
                            else:
                                try:
                                    sock.sendall(garbage_frames(profile, addr)[0])
                                    time.sleep(0.05)
                                except OSError as e:
                                    bfail.append("TCP garbage: %s" % type(e).__name__)
                                finally:
                                    sock.close()
                                wait_cat(node, lambda c: not c.get("paused"), 5)
                                time.sleep(min(settle, 2.0))
                            n_burst += 1
                            if bfail:
                                sfail("burst %d: %s" % (n_burst, "; ".join(bfail[:3])))
                            next_burst = time.time() + burst_every
                        if time.time() >= next_log:
                            log("soak progress: %.0f min in, %d status reads, %d commands, %d TCP queries, %d bursts"
                                % ((time.time() - soak_t0) / 60.0, n_status, n_cmd, n_q, n_burst))
                            next_log += 1800.0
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
                          "%d status reads, %d commands, %d TCP queries, %d bursts; slowest command %.2f s; "
                          "uptime +%ss in %.0fs; heap low %.1f KB, end %.1f KB; radio answers=%s"
                          % (n_status, n_cmd, n_q, n_burst, cmd_max, up_end - up_s0, elapsed,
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
            if override_snap["attempted"] and override_snap["changed"]:
                ok_o, why_o = restore_override()    # original bands before the radio state goes back
                override_snap["ok"], override_snap["why"] = ok_o, why_o
        except Exception as e:
            override_snap["ok"], override_snap["why"] = False, "%s: %s" % (type(e).__name__, e)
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

    if override_snap["attempted"]:
        check("override restored", "PASS" if override_snap["ok"] else "FAIL", override_snap["why"])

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
