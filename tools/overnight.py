#!/usr/bin/env python3
"""Unattended overnight test run: all the blocks, long soaks, and one report by the morning.

  NODE_PW=... python tools/overnight.py --host 10.80.211.251 --com COM28 --until 08:00
  python tools/overnight.py --simulate          # no node, no COM port: rehearse every path

Plan, in order:
  1. suite.py --links         release gate, health gate, features, misuse, 8-link soak,
                              audio through the parrot, 10 min of link quality (~35 min)
  2. soak8.py --minutes N     8 links, 2 HTTP clients, 2 websockets, a tone every minute
  3. loadtest.py --soak N     2 own links, audio, PTT, leak and recovery checks
  4. suite.py --links         the same full pass again, on the node the night left

With --cat (needs a radio on the CAT jack), the plan has five phases: the suite gets
--cat, phase 4 is a long cattest.py soak (with --cat-no-detect, --cat-tune and
--cat-burst-minutes), and the final suite also gets --cat.
--until takes a clock time (08:00) or --until-date gives the date (YYYY-MM-DD).

Two networks: give --host twice, the Ethernet address first and the Wi-Fi address second.
  python tools/overnight.py --host 192.168.0.13 --host 10.80.211.251 --com COM28 --check
The run is then phase 3 alone, for the whole night: the other phases dial nodes that are
not reachable over both networks. Both addresses are watched side by side, so an outage
says which side failed. --check reads the node, says what is missing and starts nothing.

The two long phases share the time that is left before --until, minus 55 min for
the last suite and this report. A phase that hangs is stopped at its deadline and
the next one still runs. A watchdog reboots the node after 5 status polls 2 min
apart fail on every address, and the phase logs name that restart as the watchdog's. max_links and any links left behind are put back between phases.

Files, all in docs/testruns/:
  <date>-overnight.log              what the runner did, with times
  <date>-overnight-report.md        the short morning report, rewritten after every phase
  <date>-overnight-<n>-<name>.log   the full output of one phase
  <date>-overnight-<n>-console.log  the node's console for that phase, when a cable is in
  <date>-overnight-config-before.json

Exit code 0 only when every planned phase ran and passed and the version did not change.

--simulate runs the same four-phase pipeline with fake results and a fake node,
under docs/testruns/sim/, and proves these paths without touching the real node:
a passing phase, a failing phase, a crashed phase, a hung phase, the watchdog
reboot, link and max_links cleanup, the report after every phase, the final
verdict and the exit status, and the linktest RESULT-line rule in suite.py.
"""
import argparse, datetime, http.client, json, os, re, shutil, subprocess, sys, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import netwatch                                             # noqa: E402
ROOT = os.path.dirname(HERE)
OUT = os.path.join(ROOT, "docs", "testruns")
DAY = time.strftime("%Y-%m-%d")
LOG_PATH = os.path.join(OUT, DAY + "-overnight.log")
REPORT_PATH = os.path.join(OUT, DAY + "-overnight-report.md")
PLAN_4 = [
    ("suite", "full suite, links and quality"),
    ("soak8", "8-link audio soak"),
    ("load", "2-link audio, PTT and leak soak"),
    ("suite", "full suite again"),
]
PLAN_CAT = [
    ("suite", "full suite, links, quality and CAT"),
    ("soak8", "8-link audio soak"),
    ("load", "2-link audio, PTT and leak soak"),
    ("cat", "CAT control, tuner and pass-through soak"),
    ("suite", "full suite with CAT again"),
]
PLAN = PLAN_4
RUN = [1, 2, 3, 4]                  # the phases of this night; phase 3 alone with two addresses
LOAD_LINKS = ["1997:T", "634930:M"]  # phase 3: the private parrot and hub, on the node's Wi-Fi subnet
LOCK, LOG_FILE = threading.Lock(), None


def log(msg):
    line = "%s %s" % (time.strftime("%Y-%m-%d %H:%M:%S"), msg)
    print(line, flush=True)
    with LOCK:
        if LOG_FILE:
            LOG_FILE.write(line + "\n")
            LOG_FILE.flush()


def minutes_until(when):
    return (when - datetime.datetime.now()).total_seconds() / 60.0


def parse_until(text):
    """A clock time (08:00, the next one from now) or a date and time (2026-12-21 08:00)."""
    if " " in text or "T" in text:
        return datetime.datetime.strptime(text.replace("T", " "), "%Y-%m-%d %H:%M")
    hh, mm = (int(x) for x in text.split(":"))
    now = datetime.datetime.now()
    end = now.replace(hour=hh, minute=mm, second=0, microsecond=0)
    return end + datetime.timedelta(days=1) if end <= now else end


class Node:
    """The few calls this runner needs, with a timeout and no exit on error."""

    def __init__(self, host, password):
        self.host, self.password, self.cookie = host, password, ""

    def req(self, method, path, body=None, timeout=10):
        c = http.client.HTTPConnection(self.host, 80, timeout=timeout)
        try:
            h = {"Cookie": self.cookie} if self.cookie else {}
            data = json.dumps(body) if body is not None else None
            if data:
                h["Content-Type"] = "application/json"
            c.request(method, path, data, h)
            r = c.getresponse()
            b = r.read()
            m = re.search(r"(\w+=[0-9a-f]+)", r.getheader("set-cookie") or "")
            if m:
                self.cookie = m.group(1)
            return r.status, b
        finally:
            c.close()

    def login(self):
        try:
            s, _ = self.req("POST", "/api/login", {"password": self.password})
            return s == 200 and bool(self.cookie)
        except (OSError, http.client.HTTPException):
            return False

    def status(self):
        try:
            s, b = self.req("GET", "/api/status", timeout=6)
            if s in (401, 403) and self.login():        # the node keeps 4 sessions; a refused one is not a silent node
                s, b = self.req("GET", "/api/status", timeout=6)
            return json.loads(b) if s == 200 else None
        except (OSError, ValueError, http.client.HTTPException):
            return None

    def config(self):
        try:
            s, b = self.req("GET", "/api/config")
            return json.loads(b) if s == 200 else {}
        except (OSError, ValueError, http.client.HTTPException):
            return {}


def safe_req(node, method, path, body=None, timeout=10):
    try:
        return node.req(method, path, body, timeout)
    except (OSError, http.client.HTTPException):
        return 0, b""


def hard_reset(com):
    """Reset the board over the serial port (RTS pulses EN), for a node the web API cannot reboot.

    The running phase holds the port for its console log, so ask it first (netwatch.request_reset);
    open the port here only when no phase answered.
    """
    if netwatch.request_reset():
        return True
    try:
        import serial
        ser = serial.Serial()
        ser.port, ser.baudrate, ser.timeout = com, 115200, 0.5
        ser.dtr, ser.rts = False, False
        ser.open()
        netwatch.pulse(ser)
        ser.close()
        return True
    except Exception as e:                                  # noqa: BLE001  (any serial fault: report, keep watching)
        log("WATCHDOG: serial reset on %s failed: %r" % (com, e))
        return False


def watch(nodes, stop, events, every=120, reboot_wait=180, com=""):
    """A hung phase must not leave the node away: reboot after 10 minutes of silence.

    nodes holds the same node once per address. While one address answers, the node runs
    and a silent address is a network fault that a reboot would only hide.
    """
    fails, quiet = 0, set()
    while not stop.wait(every):
        silent = {n.host for n in nodes if n.status() is None}
        if len(silent) < len(nodes):
            if fails:
                log("WATCHDOG: the node answers again")
            fails = 0
            for h in sorted(silent - quiet):
                log("WATCHDOG: %s is silent but another address answers, so the node is running: no restart" % h)
            for h in sorted(quiet - silent):
                log("WATCHDOG: %s answers again" % h)
            quiet = silent
            continue
        fails += 1
        log("WATCHDOG: no answer from %s (%d of 5 before a reboot)" % (" or ".join(n.host for n in nodes), fails))
        if fails >= 5:
            events.append("watchdog: rebooted the node at %s after 10 min with no answer; "
                          "this restart is the test's own, not a crash" % time.strftime("%H:%M:%S"))
            log("WATCHDOG: rebooting the node")
            netwatch.mark_restart()
            for n in nodes:
                n.login()
                safe_req(n, "POST", "/api/reboot", {})
            stop.wait(30)
            if com and all(n.status() is None for n in nodes):      # the web server is hung: the API call cannot have worked
                log("WATCHDOG: still no answer after /api/reboot; resetting over %s" % com)
                netwatch.mark_restart()
                if hard_reset(com):
                    events[-1] += " (serial reset on %s)" % com
            fails = 0
            stop.wait(reboot_wait)


def kill_tree(p):
    try:
        if os.name == "nt":
            subprocess.run(["taskkill", "/F", "/T", "/PID", str(p.pid)], capture_output=True, text=True)
        else:
            p.terminate()
    except OSError as e:
        log("could not stop the phase tree: %r" % e)
        try:
            p.kill()
        except OSError:
            pass


def key_lines(text):
    out = []
    for line in text.splitlines():
        s = line.strip()
        if not s:
            continue
        if s.startswith("RESULT:"):
            out.append(s)
            continue
        parts = s.split()
        if len(parts) > 1 and re.match(r"^\d\d:\d\d:\d\d$", parts[0]) and parts[1] in ("PASS", "FAIL", "WARN"):
            out.append(s)
        elif parts[0] in ("PASS", "FAIL", "WARN", "summary:"):
            out.append(s)
    return out


def save_console(idx, t0):
    for src, name in ((os.path.join(ROOT, "loadtest-console.log"), "loadtest-console"),
                      (os.path.join(OUT, "soak8-console.log"), "soak8-console")):
        if os.path.exists(src) and os.path.getmtime(src) >= t0:
            dst = os.path.join(OUT, "%s-overnight-%d-%s.log" % (DAY, idx, name))
            try:
                shutil.copyfile(src, dst)
            except OSError:
                pass


def phase_log(idx, key):
    return os.path.join(OUT, "%s-overnight-%d-%s.log" % (DAY, idx, key))


def run_phase(idx, key, title, cmd, deadline, node, min_minutes=5):
    """One block as one subprocess. Returns a dict for the report.

    A crash, a non-zero exit, or a phase that is still running at its deadline
    becomes FAIL or INCOMPLETE in the dict; it does not raise, so the caller can
    go on to the next phase.
    """
    plog = phase_log(idx, key)
    if deadline < datetime.datetime.now() + datetime.timedelta(minutes=min_minutes):
        deadline = datetime.datetime.now() + datetime.timedelta(minutes=min_minutes)
    log("phase %d %s starts (deadline %s)" % (idx, title, deadline.strftime("%H:%M")))
    log("  " + " ".join(cmd))
    t0, rc = time.time(), None
    try:
        with open(plog, "w", encoding="utf-8") as f:
            p = subprocess.Popen(cmd, cwd=ROOT, stdout=f, stderr=subprocess.STDOUT, env=os.environ.copy())
            while True:
                rc = p.poll()
                if rc is not None:
                    break
                if datetime.datetime.now() > deadline:
                    log("phase %d hit its deadline; stopping it" % idx)
                    kill_tree(p)
                    try:
                        p.wait(timeout=30)
                    except subprocess.TimeoutExpired:
                        p.kill()
                    rc = None
                    break
                time.sleep(2)
    except OSError as e:
        log("phase %d could not start: %s" % (idx, e))
        rc = -1
    text = ""
    try:
        with open(plog, encoding="utf-8", errors="replace") as f:
            text = f.read()
    except OSError:
        pass
    lines = key_lines(text)
    if rc is None:
        state = "INCOMPLETE"
        lines.append("INCOMPLETE: the phase was stopped at its deadline %s" % deadline.strftime("%H:%M"))
    elif rc != 0 or "RESULT: FAIL" in text or "summary: FAIL" in text:
        state = "FAIL"
        lines.append("FAIL: the phase exited %s" % rc)
    else:
        state = "PASS"
    log("phase %d %s ended: %s (exit %s)" % (idx, title, state, "killed" if rc is None else rc))
    save_console(idx, t0)
    st = node.status()
    info = "no answer" if st is None else "version %s, uptime %ss, reset %r, links %d" % (
        st.get("version"), st.get("uptime", 0), (st.get("sys") or {}).get("reset_reason", ""),
        len([l for l in st.get("links", []) if l.get("kind") == "node"]))
    log("  after the phase: " + info)
    return dict(idx=idx, key=key, title=title, cmd=cmd, t0=t0, t1=time.time(),
                rc=rc, state=state, log=plog, lines=lines, after=info,
                version=(st or {}).get("version"))


def crashed_phase(idx, key, title, cmd, err):
    """A phase the runner itself could not start still gets a row and a verdict."""
    return dict(idx=idx, key=key, title=title, cmd=cmd, t0=time.time(), t1=time.time(),
                rc=-1, state="FAIL", log=phase_log(idx, key),
                lines=["FAIL: the runner could not run this phase: %r" % err],
                after="no answer", version=None)


def guarded_phase(idx, key, title, cmd, deadline, node, min_minutes=5):
    try:
        return run_phase(idx, key, title, cmd, deadline, node, min_minutes)
    except Exception as e:                                  # noqa: BLE001  (a broken phase must not stop the night)
        log("phase %d could not run: %r; the next phase still runs" % (idx, e))
        return crashed_phase(idx, key, title, cmd, e)


def wait_answer(node, minutes):
    until = time.time() + minutes * 60
    while time.time() < until:
        st = node.status()
        if st is not None:
            return st
        time.sleep(5)
    return None


def ensure_idle(node, limit, wait_min=10):
    """Drop links a stopped phase left behind and put max_links back."""
    st = wait_answer(node, wait_min)
    if st is None:
        log("the node did not answer for %d min; the next phase starts anyway" % wait_min)
        return None
    links = [l for l in st.get("links", []) if l.get("kind") == "node"]
    if links:
        log("cleanup: dropping %d link(s) left by the phase" % len(links))
        s, _ = safe_req(node, "POST", "/api/disconnect", {"node": "all"}, timeout=15)
        if s in (401, 403):
            node.login()
            safe_req(node, "POST", "/api/disconnect", {"node": "all"}, timeout=15)
        for _ in range(60):
            time.sleep(1)
            st = node.status()
            if st is not None and not [l for l in st.get("links", []) if l.get("kind") == "node"]:
                break
    if limit is not None:
        now = node.config().get("max_links")
        if now != limit:
            log("cleanup: max_links %s -> %s" % (now, limit))
            s, _ = safe_req(node, "POST", "/api/config", {"max_links": limit}, timeout=15)
            if s in (401, 403):
                node.login()
                safe_req(node, "POST", "/api/config", {"max_links": limit}, timeout=15)
    return st


def guarded_idle(node, limit, wait_min=10):
    """A failed cleanup is logged and named in the next report; the night goes on."""
    try:
        return ensure_idle(node, limit, wait_min)
    except Exception as e:                                  # noqa: BLE001  (cleanup must not stop the night)
        log("cleanup failed: %r; the next phase still runs" % e)
        return None


def write_report(started, end_at, base, expect, phases, watchdog, running, note=""):
    by_idx = {p["idx"]: p for p in phases}
    states = [p["state"] for p in phases]
    final_st = write_report.final_status
    last = ((final_st or {}).get("version") or (phases[-1].get("version") if phases else None)
            or (base or {}).get("version"))
    changed = bool(base and last and base.get("version") != last)
    if running is not None:
        verdict = "RUNNING"
    elif changed or "FAIL" in states:
        verdict = "FAIL"
    elif len(phases) < len(RUN) or "INCOMPLETE" in states:
        verdict = "INCOMPLETE"
    elif all(s == "PASS" for s in states):
        verdict = "PASS"
    else:
        verdict = "FAIL"
    out = []
    add = out.append
    add("# Overnight test run, %s to %s" % (started.strftime("%Y-%m-%d %H:%M"), end_at.strftime("%Y-%m-%d %H:%M")))
    add("")
    add("**Verdict: %s**" % verdict)
    add("")
    add("Exit status: %s" % ("still running" if verdict == "RUNNING" else "0" if verdict == "PASS" else "1"))
    add("")
    add("Firmware on the node: `%s` now (planned `%s`). Node %s, console %s." % (
        last or "?", expect, write_report.host, write_report.com))
    if base:
        add("Reset reason at the start: `%s`; uptime %s s." % (
            (base.get("sys") or {}).get("reset_reason", "?"), base.get("uptime", "?")))
    add("Report written %s. Full log: `%s`." % (
        time.strftime("%H:%M:%S"), os.path.relpath(LOG_PATH, ROOT)))
    add("")
    add("| # | Phase | Window | Result | Log |")
    add("|---|---|---|---|---|")
    for i, (key, title) in enumerate(PLAN, 1):
        p = by_idx.get(i)
        if p:
            win = "%s - %s" % (time.strftime("%H:%M", time.localtime(p["t0"])),
                               time.strftime("%H:%M", time.localtime(p["t1"])))
            add("| %d | %s | %s | %s | `%s` |" % (i, title, win, p["state"], os.path.relpath(p["log"], ROOT)))
        elif running is not None and running["idx"] == i:
            began = time.strftime("%H:%M", time.localtime(running["t0"])) if running.get("t0") else time.strftime("%H:%M")
            add("| %d | %s | from %s | RUNNING | `%s` |" % (
                i, title, began, os.path.relpath(running["log"], ROOT)))
        else:
            add("| %d | %s | - | %s | - |" % (i, title, "not run" if i in RUN else "not planned"))
    add("")
    add("## What failed or needs a look")
    add("")
    found = []
    if changed:
        found.append("the node changed from version `%s` to `%s` during the night" % (base.get("version"), last))
    for p in phases:
        for line in p["lines"]:
            if ("FAIL" in line or "WARN" in line or "INCOMPLETE" in line
                    or "with warnings" in line):
                found.append("%d %s: `%s`" % (p["idx"], p["title"], line))
    found += watchdog
    if note:
        found.append(note)
    if not found:
        add("- Nothing: every phase exited 0 with no FAIL and no WARN line.")
    else:
        for line in found[:60]:
            add("- " + line)
    add("")
    add("## State at the end")
    add("")
    if final_st is None:
        add("- The node did not answer the last status read." if phases else "- Not read yet (the first phase is running).")
    else:
        add("- version `%s`, uptime %s s, reset `%s`" % (
            final_st.get("version"), final_st.get("uptime"), (final_st.get("sys") or {}).get("reset_reason")))
        add("- links %s; max_links %s; internal RAM %.1f KB; audio overruns %s" % (
            [l.get("node") for l in final_st.get("links", []) if l.get("kind") == "node"],
            write_report.final_limit if write_report.final_limit is not None else "?",
            (final_st.get("sys") or {}).get("heap_int", 0) / 1024.0,
            (final_st.get("sys") or {}).get("audio_overruns", "?")))
    add("")
    add("## Read this first in the morning")
    add("")
    add("1. A PASS means every planned phase exited 0; the phase logs hold the numbers behind it.")
    add("2. Any line in the section above names the check; open the log in the table for the full output.")
    add("3. If the version changed, or the node reset in the night, read the console log next to that phase.")
    add("4. Record the verdict in `docs/testruns/README.md` when you accept it.")
    tmp = REPORT_PATH + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        f.write("\n".join(out) + "\n")
    os.replace(tmp, REPORT_PATH)                 # a reader never sees a half-written report


def emit_report(*args, **kw):
    """Write the report; if that fails, still leave a short verdict on disk."""
    try:
        write_report(*args, **kw)
    except Exception as e:                                  # noqa: BLE001  (a report must exist)
        log("the report could not be written: %r" % e)
        try:
            with open(REPORT_PATH, "w", encoding="utf-8") as f:
                f.write("# Overnight test run\n\n**Verdict: INCOMPLETE**\n\n"
                        "The report failed at %s: %r\n" % (time.strftime("%F %T"), e))
        except OSError:
            pass


def keep_awake(interval=60):
    """Keep the PC from sleeping on its idle timer for the whole run.

    Windows keeps the request per thread, so it is set again every minute from a
    thread that lives as long as the runner. A power button press or a lid close
    still sleeps the PC: no program can block that. Returns True when Windows
    accepted the request.
    """
    if os.name != "nt":
        return True
    try:
        import ctypes
        k32 = ctypes.windll.kernel32
        k32.SetThreadExecutionState.argtypes = [ctypes.c_uint]
        k32.SetThreadExecutionState.restype = ctypes.c_uint
    except (OSError, AttributeError) as e:
        log("keep awake: not available: %r" % e)
        return False
    ES_CONTINUOUS, ES_SYSTEM_REQUIRED = 0x80000000, 0x00000001
    if not k32.SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED):
        log("keep awake: Windows refused the request")
        return False

    def hold():
        while True:
            time.sleep(interval)
            if not k32.SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED):
                log("keep awake: Windows refused the request")
                return

    threading.Thread(target=hold, daemon=True, name="keep-awake").start()
    return True


# ------------------------------------------------------------------ simulation

class FakeNode:
    """Answers like a node, so the whole pipeline can run with no hardware."""

    def __init__(self, version="0.3.0"):
        self.host, self.version = "sim", version
        self.links, self.limit, self.reboots = ["1997", "4932"], 6, 0

    def login(self):
        return True

    def status(self):
        return {"version": self.version, "uptime": 5000,
                "sys": {"reset_reason": "USB", "heap_int": 40000, "audio_overruns": 0},
                "links": [{"node": n, "kind": "node", "state": "up"} for n in self.links]}

    def config(self):
        return {"max_links": self.limit}

    def req(self, method, path, body=None, timeout=10):
        if path == "/api/disconnect":
            self.links = []
        elif path == "/api/config":
            if isinstance(body, dict) and "max_links" in body:
                self.limit = int(body["max_links"])
            return 200, json.dumps({"max_links": self.limit}).encode()
        elif path == "/api/reboot":
            self.reboots += 1
            self.links = []
        return 200, b"{}"


class SilentNode(FakeNode):
    def __init__(self, silent):
        FakeNode.__init__(self)
        self.silent = silent

    def status(self):
        if self.silent > 0:
            self.silent -= 1
            return None
        return FakeNode.status(self)


def sim_cmd(code):
    return [sys.executable, "-c", code]


def sim_paths(name):
    global OUT, DAY, LOG_PATH, REPORT_PATH, LOG_FILE
    OUT = os.path.join(ROOT, "docs", "testruns", "sim")
    os.makedirs(OUT, exist_ok=True)
    DAY = time.strftime("%F") + "-sim-" + name
    LOG_PATH = os.path.join(OUT, DAY + "-overnight.log")
    REPORT_PATH = os.path.join(OUT, DAY + "-overnight-report.md")
    if LOG_FILE:
        LOG_FILE.close()
    LOG_FILE = open(LOG_PATH, "w", encoding="utf-8")


def sim_scenario(name, codes, expect="0.3.0", change_version=False):
    """Run the four phases with fake commands. Returns the report text."""
    sim_paths(name)
    node = FakeNode(expect)
    started = datetime.datetime.now()
    end_at = started + datetime.timedelta(hours=2)
    base = node.status()
    limit = node.config()["max_links"]
    write_report.host, write_report.com = "sim", "none"
    write_report.final_status, write_report.final_limit = None, limit
    phases = []
    log("SIM %s: four phases, fake node, limit %s" % (name, limit))
    for idx, (key, title) in enumerate(PLAN, 1):
        if idx == 1:
            node.links, node.limit = ["1997"], 8           # a phase that left a link and a changed setting
        running = dict(idx=idx, log=phase_log(idx, key))
        emit_report(started, end_at, base, expect, phases, [], running)
        deadline = started + datetime.timedelta(seconds=(3 if "sleep" in codes[idx - 1] else 20))
        phases.append(guarded_phase(idx, key, title, sim_cmd(codes[idx - 1]), deadline, node, min_minutes=0))
        guarded_idle(node, limit)
        if idx == 1:
            assert node.links == [] and node.limit == limit, "cleanup after phase 1 failed: %r %r" % (node.links, node.limit)
            log("SIM %s: links and max_links put back after phase 1" % name)
    if change_version:
        node.version = "0.2.0"
    write_report.final_status = node.status()
    write_report.final_limit = node.config().get("max_links")
    emit_report(started, end_at, base, expect, phases, [], None)
    with open(REPORT_PATH, encoding="utf-8") as f:
        return f.read()


def simulate(expect):
    global LOG_FILE
    ok = True
    try:
        # 1. suite.block_state: a block passes only with RESULT: PASS and exit 0.
        sim_paths("checks")
        from suite import block_state                        # noqa: E402
        code = ("import sys\n"
                "sys.path.insert(0, 'tools')\n"
                "import linktest\n"
                "sys.exit(linktest.report([('node did not reset', True, 'uptime 1 -> 2'),\n"
                "                          ('memory back after links dropped', True, '40 -> 40 KB')]))\n")
        r = subprocess.run([sys.executable, "-c", code], cwd=ROOT, capture_output=True, text=True, timeout=60)
        good = r.stdout + r.stderr
        print(good)
        assert "RESULT: PASS" in good, "linktest.report did not print RESULT: PASS"
        assert r.returncode == 0, "linktest.report exited %d" % r.returncode
        assert block_state(r.returncode, good) == "PASS", "a real linktest pass was not PASS"
        old_style = "18:11:37 PASS node did not reset - uptime 3905 -> 4506\n"
        assert block_state(0, old_style) == "FAIL", "a block with no RESULT line was not FAIL"
        assert block_state(1, good) == "FAIL", "a block that exited 1 was not FAIL"
        log("SIM: block_state(0, linktest with RESULT: PASS) = %s" % block_state(0, good))
        log("SIM: block_state(0, old output, no RESULT line) = %s" % block_state(0, old_style))
        log("SIM: block_state(1, linktest with RESULT: PASS) = %s" % block_state(1, good))
        guard = guarded_phase(9, "guard", "runner crash guard", None, datetime.datetime.now(), FakeNode(), min_minutes=0)
        assert guard["state"] == "FAIL" and "could not run" in guard["lines"][0], \
            "a phase the runner cannot start was not recorded: %r" % guard
        log("SIM: a phase the runner cannot start is recorded as FAIL")

        # 2. watchdog: five silent polls, then a reboot and a new answer.
        node = SilentNode(5)
        stop, events = threading.Event(), []
        t = threading.Thread(target=watch, args=([node], stop, events, 0.01, 0.01), daemon=True)
        t.start()
        for _ in range(300):
            if events:
                break
            time.sleep(0.01)
        stop.set()
        t.join(2)
        assert events, "the watchdog did not report a reboot"
        assert node.reboots == 1, "the watchdog made %d reboot calls" % node.reboots
        log("SIM: watchdog rebooted once after 5 silent polls")

        # 2b. two addresses: one silent and one answering is a network fault, so no reboot.
        lost, good_node = SilentNode(10 ** 6), FakeNode()
        stop, events = threading.Event(), []
        t = threading.Thread(target=watch, args=([lost, good_node], stop, events, 0.01, 0.01), daemon=True)
        t.start()
        time.sleep(0.5)
        stop.set()
        t.join(2)
        assert 10 ** 6 - lost.silent > 5, "the watchdog did not poll the silent address"
        assert not events and not lost.reboots and not good_node.reboots, "rebooted a node that still answers"
        log("SIM: one silent address of two does not reboot the node")

        # 3. happy path: four phases, cleanup, final PASS report, exit status 0.
        good_report = sim_scenario("happy", [
            "import sys\n"
            "print('summary: PASS release gate')\n"
            "print('summary: PASS health gate')\n"
            "print('RESULT: PASS')\n",
            "print('RESULT: PASS')\n",
            "print('RESULT: PASS')\n",
            "print('RESULT: PASS')\n",
        ], expect)
        assert "**Verdict: PASS**" in good_report, "happy path was not PASS:\n" + good_report
        assert "Exit status: 0" in good_report, "happy path exit status was not 0"
        for i in range(1, 5):
            assert ("| %d |" % i) in good_report and good_report.count("| PASS |") >= 4, "a phase is missing from the happy report"
        log("SIM: happy path 4/4 PASS, verdict PASS, exit 0")

        # 4. failure path: a failed phase, a hung phase, a crashed phase, then a pass.
        fail_report = sim_scenario("fail", [
            "import sys\nprint('RESULT: FAIL')\nsys.exit(1)\n",
            "import time\nprint('working', flush=True)\ntime.sleep(60)\n",
            "import sys\nprint('crashed')\nsys.exit(3)\n",
            "print('RESULT: PASS')\n",
        ], expect)
        assert "**Verdict: FAIL**" in fail_report, "the failure path was not FAIL:\n" + fail_report
        assert "Exit status: 1" in fail_report, "the failure path exit status was not 1"
        assert "| 2 | 8-link audio soak |" in fail_report and "| INCOMPLETE |" in fail_report, "the hung phase is not INCOMPLETE"
        assert "| 4 | full suite again |" in fail_report and "| PASS |" in fail_report, "a later phase did not run"
        assert "FAIL: the phase exited 3" in fail_report, "the crashed phase is not named"
        log("SIM: failed + hung + crashed phases recorded; phase 4 ran; verdict FAIL, exit 1")

        # 5. a version change must not be PASS, even when every phase passed.
        ver_report = sim_scenario("version", ["print('RESULT: PASS')\n"] * 4, expect, change_version=True)
        assert "**Verdict: FAIL**" in ver_report, "a version change did not fail the run"
        assert "changed from version `%s` to `0.2.0`" % expect in ver_report, "the version change is not named"
        log("SIM: version change %s -> 0.2.0 gives verdict FAIL" % expect)
        print("\nSIM PASS: rehearsal complete. Reports:")
        print("  " + os.path.join(OUT, "%s-overnight-report.md" % (time.strftime("%F") + "-sim-happy")))
        print("  " + os.path.join(OUT, "%s-overnight-report.md" % (time.strftime("%F") + "-sim-fail")))
        print("  " + os.path.join(OUT, "%s-overnight-report.md" % (time.strftime("%F") + "-sim-version")))
    except Exception as e:                                  # noqa: BLE001  (a rehearsal failure is the result)
        print("\nSIM FAILED: %r" % e)
        ok = False
    finally:
        if LOG_FILE:
            LOG_FILE.close()
            LOG_FILE = None
    return 0 if ok else 1


# ------------------------------------------------------------------ production

def preflight(status, config, hosts):
    """What would waste a two-network night, read from the node before it starts. Returns a list of problems."""
    net, out = status.get("net") or {}, []
    if net.get("via") != "ethernet":
        out.append("the node does not use Ethernet (it says %r): plug the cable in, and set Connection to "
                   "'Ethernet, with WiFi as backup'" % net.get("via"))
    elif not net.get("wifi_up"):
        out.append("Wi-Fi is not up next to Ethernet: set Connection to 'Ethernet, with WiFi as backup'")
    elif hosts[0] != net.get("ip") or hosts[1] != net.get("wifi_ip"):
        out.append("give the addresses in this order: --host %s --host %s (Ethernet, then Wi-Fi)" % (
            net.get("ip"), net.get("wifi_ip")))
    peers = {p.get("node"): p.get("host", "") for p in config.get("peers") or []}
    for n in (x.partition(":")[0] for x in LOAD_LINKS):
        if not re.match(r"^\d+\.\d+\.\d+\.\d+$", peers.get(n, "")):
            out.append("node %s has the address %r: names are looked up over Ethernet, so give it its IP address "
                       "in the static peers list for this run" % (n, peers.get(n, "")))
    return out


def main():
    global LOG_FILE, RUN, PLAN
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", action="append", help="node address (default: the bench node, 10.80.211.251); "
                    "give it twice, Ethernet then Wi-Fi, to test both networks at once")
    ap.add_argument("--password", default=os.environ.get("NODE_PW", ""))
    ap.add_argument("--com", default="COM28", help="serial port for the console, empty to skip")
    ap.add_argument("--until", default="08:00",
                    help="clock time the report must be ready (08:00 = the next one) or 'YYYY-MM-DD HH:MM'")
    ap.add_argument("--until-date", default="",
                    help="date for --until, YYYY-MM-DD (for example 2026-12-21 for Monday morning)")
    ap.add_argument("--cat", action="store_true",
                    help="add a CAT soak phase and pass --cat to both suites (radio on the CAT jack)")
    ap.add_argument("--cat-no-detect", action="store_true",
                    help="pass --no-detect to the CAT blocks (breadboard G90 wiring)")
    ap.add_argument("--cat-tune", action="store_true",
                    help="run the Tune action in the CAT block (the radio transmits; dummy load only)")
    ap.add_argument("--cat-soak-minutes", type=float, default=5.0,
                    help="CAT soak inside suite runs (default 5; 0 skips it)")
    ap.add_argument("--cat-burst-minutes", type=float, default=5.0,
                    help="minutes between bursts in the long CAT soak (default 5)")
    ap.add_argument("--expect-version", default=open(os.path.join(ROOT, "version.txt")).read().strip()
                    if os.path.exists(os.path.join(ROOT, "version.txt")) else "")
    ap.add_argument("--check", action="store_true", help="log in, check the node and the setup, and exit; no test runs")
    ap.add_argument("--dry-run", action="store_true", help="print the plan and exit; no test runs")
    ap.add_argument("--simulate", action="store_true",
                    help="rehearse all four phases with fake results; no node, no COM port")
    a = ap.parse_args()
    if a.simulate:
        return simulate(a.expect_version)
    hosts = a.host or ["10.80.211.251"]
    if len(hosts) > 2:
        sys.exit("give one address, or two: Ethernet and then Wi-Fi")
    a.host, two = hosts[0], len(hosts) == 2
    if two:
        RUN = [3]
    elif a.cat:
        PLAN = PLAN_CAT
        RUN = [1, 2, 3, 4, 5]
    if not a.password:
        sys.exit("NODE_PW (or --password) is needed: every block logs in")
    started = datetime.datetime.now()
    end_at = parse_until((a.until_date + " " + a.until).strip() if a.until_date else a.until)
    middle_end = end_at - datetime.timedelta(minutes=10 if two else 55)     # two networks: no suite after the soak
    nodes = [Node(h, a.password) for h in hosts]

    if a.check:
        bad = []
        for n in nodes:
            if not n.login() or n.status() is None:
                bad.append("%s does not answer, or refuses the login" % n.host)
        if two and not bad:
            bad = preflight(nodes[0].status() or {}, nodes[0].config(), hosts)
        for x in bad:
            print("NOT READY: " + x)
        if not bad:
            print("ready: %s answered" % " and ".join(hosts))
        return 1 if bad else 0

    if a.dry_run:
        print("now %s, report by %s, long phases must end by %s" % (
            started.strftime("%F %H:%M"), end_at.strftime("%F %H:%M"), middle_end.strftime("%F %H:%M")))
        if two:
            print("3 loadtest on both networks: starts now, until %s" % middle_end.strftime("%H:%M"))
            return 0
        print("1 suite --links%s: starts now, cap 55 min" % (" --cat" if a.cat else ""))
        if a.cat:
            print("2 soak8: 20% of the time left after phase 1, minus 5 min for setup")
            print("3 loadtest: 38% of that time, minus 5 min")
            print("4 cat soak: the rest of the time before %s" % middle_end.strftime("%H:%M"))
            print("5 suite --links --cat: the time left before %s" % (end_at - datetime.timedelta(minutes=8)).strftime("%H:%M"))
        else:
            print("2 soak8: 53% of the time left after phase 1, minus 8 min for setup")
            print("3 loadtest: the rest of the time before %s" % middle_end.strftime("%H:%M"))
            print("4 suite --links: the time left before %s" % (end_at - datetime.timedelta(minutes=8)).strftime("%H:%M"))
        return 0

    os.makedirs(OUT, exist_ok=True)
    LOG_FILE = open(LOG_PATH, "a", encoding="utf-8")
    if keep_awake():
        log("keep awake: on (a power button press or a lid close still sleeps the PC)")
    else:
        log("WARNING: keep awake is off; the PC may sleep and cut the run short")
    write_report.host, write_report.com = " and ".join(hosts), a.com or "none"
    write_report.final_status, write_report.final_limit = None, None
    log("plan: %s%s, report by %s, host %s, console %s" % (
        "phase 3 on both networks" if two else "%d phases" % len(PLAN),
        " with the CAT soak" if a.cat and not two else "",
        end_at.strftime("%F %H:%M"), " and ".join(hosts), a.com or "none"))
    log("version.txt says %s" % (a.expect_version or "nothing"))

    node = nodes[0]
    if not all([n.login() for n in nodes]):
        log("login failed: no test can run")
        emit_report(started, end_at, None, a.expect_version, [], [], None, "the login failed at the start")
        return 1
    base = node.status()
    if base is None:
        log("the node does not answer at the start")
        emit_report(started, end_at, None, a.expect_version, [], [], None, "the node did not answer at the start")
        return 1
    problems = preflight(base, node.config(), hosts) if two else []
    if problems:
        for x in problems:
            log("NOT READY: " + x)
        emit_report(started, end_at, base, a.expect_version, [], [], None, "not started: " + "; ".join(problems))
        return 1
    limit = node.config().get("max_links")
    write_report.final_limit = limit
    try:
        with open(os.path.join(OUT, DAY + "-overnight-config-before.json"), "w", encoding="utf-8") as f:
            json.dump(node.config(), f, indent=1)
    except OSError:
        pass
    version0 = base.get("version")
    log("start: version %s, uptime %ss, reset %r, max_links %s" % (
        version0, base.get("uptime"), (base.get("sys") or {}).get("reset_reason"), limit))
    note = ""
    if a.expect_version and version0 != a.expect_version:
        note = "the node runs `%s`, not the expected `%s`" % (version0, a.expect_version)
        log("NOTE: " + note)
    guarded_idle(node, limit)

    if a.com:
        try:
            import serial
            ser = serial.Serial()
            ser.port, ser.baudrate, ser.timeout = a.com, 115200, 0.5
            ser.dtr = ser.rts = False
            ser.open()
            ser.close()
        except Exception as e:                              # noqa: BLE001  (any open failure is fatal)
            log("cannot open %s: %s" % (a.com, e))
            emit_report(started, end_at, base, a.expect_version, [], [], None, "cannot open %s: %s" % (a.com, e))
            return 1

    stop, events, phases = threading.Event(), [], []
    threading.Thread(target=watch, args=(nodes, stop, events), kwargs={"com": a.com}, daemon=True).start()
    py = sys.executable
    last_idx = len(PLAN)

    def suite_cmd(with_cat):
        cmd = [py, "tools/suite.py", "--host", a.host, "--links",
               "--soak-minutes", "10", "--quality-minutes", "10"]
        if a.com:
            cmd += ["--com", a.com]
        if with_cat:
            cmd += ["--cat", "--cat-soak-minutes", str(a.cat_soak_minutes),
                    "--cat-soak-burst-every", "0"]
            if a.cat_no_detect:
                cmd += ["--cat-no-detect"]
            if a.cat_tune:
                cmd += ["--cat-tune"]
        return cmd

    try:
        if not two:
            cmd1 = suite_cmd(a.cat)
            running = dict(idx=1, log=phase_log(1, "suite"))
            emit_report(started, end_at, base, a.expect_version, phases, events, running, note)
            phases.append(guarded_phase(1, "suite", PLAN[0][1], cmd1,
                                        min(datetime.datetime.now() + datetime.timedelta(minutes=55),
                                            middle_end - datetime.timedelta(minutes=60)), node))
            guarded_idle(node, limit)

            left = minutes_until(middle_end)
            if a.cat:
                soak_min = int(left * 0.20) - 5          # about 8 h in a 44 h window
                load_share = int(left * 0.38) - 5        # about 16 h: the D1 proof needs 15 h or more
            else:
                soak_min = int(left * 0.53) - 8
                load_share = None
            if soak_min >= 20:
                cmd2 = [py, "tools/soak8.py", "--host", a.host, "--minutes", str(soak_min)]
                if a.com:
                    cmd2 += ["--com", a.com]
                running = dict(idx=2, log=phase_log(2, "soak8"))
                emit_report(started, end_at, base, a.expect_version, phases, events, running, note)
                phases.append(guarded_phase(2, "soak8", PLAN[1][1], cmd2,
                                            datetime.datetime.now() + datetime.timedelta(minutes=soak_min + 10), node))
                guarded_idle(node, limit)
            else:
                log("phase 2 skipped: only %.0f min left" % left)

            load_min = load_share if load_share is not None else int(minutes_until(middle_end)) - 14
        else:
            load_min = int(minutes_until(middle_end)) - 14
        if load_min >= 20:
            cmd3 = [py, "tools/loadtest.py", "--soak", str(load_min), "--audio", "--ptt"]
            for h in hosts:
                cmd3 += ["--host", h]
            for x in LOAD_LINKS:
                cmd3 += ["--link", x]
            if a.com:
                cmd3 += ["--com", a.com]
            running = dict(idx=3, log=phase_log(3, "load"))
            emit_report(started, end_at, base, a.expect_version, phases, events, running, note)
            phases.append(guarded_phase(3, "load", PLAN[2][1], cmd3,
                                        datetime.datetime.now() + datetime.timedelta(minutes=load_min + 14), node))
            guarded_idle(node, limit)
        else:
            log("phase 3 skipped: only %.0f min left" % minutes_until(middle_end))

        if not two:
            if a.cat:
                cat_min = int(minutes_until(middle_end)) - 12
                if cat_min >= 20:
                    cmd_cat = [py, "tools/cattest.py", "--host", a.host,
                               "--soak-minutes", str(cat_min),
                               "--soak-burst-every", str(a.cat_burst_minutes)]
                    if a.cat_no_detect:
                        cmd_cat += ["--no-detect"]
                    if a.cat_tune:
                        cmd_cat += ["--tune"]
                    running = dict(idx=4, log=phase_log(4, "cat"))
                    emit_report(started, end_at, base, a.expect_version, phases, events, running, note)
                    phases.append(guarded_phase(4, "cat", PLAN[3][1], cmd_cat,
                                                datetime.datetime.now() + datetime.timedelta(minutes=cat_min + 15), node))
                    guarded_idle(node, limit)
                else:
                    log("CAT soak phase skipped: only %.0f min left" % minutes_until(middle_end))

            left = minutes_until(end_at - datetime.timedelta(minutes=8))
            if left >= 18:
                cmd_final = suite_cmd(a.cat) if (a.cat or left >= 34) else [
                    py, "tools/suite.py", "--host", a.host, "--soak-minutes", "10"]
                if a.com:
                    cmd_final += ["--com", a.com]
                running = dict(idx=last_idx, log=phase_log(last_idx, "suite"))
                emit_report(started, end_at, base, a.expect_version, phases, events, running, note)
                phases.append(guarded_phase(last_idx, "suite", PLAN[last_idx - 1][1], cmd_final,
                                            end_at - datetime.timedelta(minutes=8), node))
            else:
                log("final suite skipped: only %.0f min left" % left)
    finally:
        stop.set()
        guarded_idle(node, limit, wait_min=3)
        final = node.status()
        write_report.final_status = final
        write_report.final_limit = node.config().get("max_links", write_report.final_limit)
        emit_report(started, end_at, base, a.expect_version, phases, events, None, note)
        log("report written to %s" % REPORT_PATH)
        if LOG_FILE:
            LOG_FILE.close()
            LOG_FILE = None

    with open(REPORT_PATH, encoding="utf-8") as f:
        ok = "**Verdict: PASS**" in f.read()
    log("final verdict: " + ("PASS" if ok else "not PASS"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
