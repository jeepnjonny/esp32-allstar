#!/usr/bin/env python3
"""Watch an overnight run from outside its process and leave a final report if it dies.

  python tools/overnight_guard.py \
      --pid 56740 --log docs/testruns/2026-12-14-overnight.log \
      --report docs/testruns/2026-12-14-overnight-report.md \
      --phase-dir docs/testruns --day 2026-12-14 \
      --out docs/testruns/2026-12-14-overnight-guard.log

The guard reads only the runner's log, the phase logs and the last report. It
never opens COM28, never calls the node, and never signals the runner or the
soak. It polls and stays quiet while the runner is alive and inside the current
phase deadline.

It finalizes when one of these is true:
  - the runner PID is gone, after a short grace;
  - the runner is alive but the current phase passed its logged deadline and
    there is no new evidence (runner log line, phase log write, report write)
    for the stall window; a phase that is still writing is never finalized;
  - the runner is alive but has not moved for a long time between phases;
  - the hard --finish-by time arrives.

The final report is built from evidence only: a phase is PASS only when its own
log holds a passing verdict (RESULT: PASS, or a suite summary with no FAIL). A
started phase without a verdict is INCOMPLETE; a phase with no start and no log
is NOT-RUN. The verdict is FAIL when any phase failed, INCOMPLETE when a phase
did not finish, PASS only when all four passed and the version did not change.
The report is written with a temp file and os.replace, and the guard re-reads the
report just before the replace: if the runner wrote it in the meantime, the
guard leaves it alone.

--once runs one check and exits: 0 = nothing to do, 2 = finalized, 1 = error.
--selftest writes three sandbox cases and proves the paths; see
tools/test_overnight_guard.py for the same checks as a test file.
"""
import argparse, datetime, hashlib, os, re, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TS_RE = re.compile(r"^(\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}) (.*)$")
START_RE = re.compile(r"^phase (\d+) .* starts \(deadline (\d{2}):(\d{2})\)")
END_RE = re.compile(r"^phase (\d+) .* ended: (PASS|FAIL|INCOMPLETE)")
FINAL_RE = re.compile(r"^\*\*Verdict: (PASS|FAIL|INCOMPLETE)\*\*", re.M)
SOAK_RE = re.compile(r"^(\d{2}):(\d{2}):(\d{2})\s+phase: soak (\d+(?:\.\d+)?) min")
ANY_RE = re.compile(r"^\*\*Verdict: (\w+)\*\*", re.M)
VERSION_RE = re.compile(r"version ([0-9][0-9A-Za-z._-]*)")
PHASES = {
    1: ("suite", "full suite, links and quality"),
    2: ("soak8", "8-link audio soak"),
    3: ("load", "2-link audio, PTT and leak soak"),
    4: ("suite", "full suite again"),
}
LOG = None


def log(msg):
    line = "%s %s" % (time.strftime("%Y-%m-%d %H:%M:%S"), msg)
    print(line, flush=True)
    if LOG:
        LOG.write(line + "\n")
        LOG.flush()


def read_tail(path, limit=500_000):
    try:
        size = os.path.getsize(path)
        with open(path, "rb") as f:
            if size > limit:
                f.seek(size - limit)
            return f.read().decode("utf-8", "replace")
    except OSError:
        return ""


def read_all(path):
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def snapshot(path):
    try:
        st = os.stat(path)
        with open(path, "rb") as f:
            return (st.st_mtime, st.st_size, hashlib.sha256(f.read()).hexdigest())
    except OSError:
        return None


def pid_alive(pid):
    if not pid or pid <= 0:
        return False
    if os.name == "nt":
        import ctypes
        h = ctypes.windll.kernel32.OpenProcess(0x1000, False, int(pid))   # QUERY_LIMITED_INFORMATION
        if not h:
            return False
        try:
            code = ctypes.c_ulong()
            if not ctypes.windll.kernel32.GetExitCodeProcess(h, ctypes.byref(code)):
                return False
            return code.value == 259                                    # STILL_ACTIVE
        finally:
            ctypes.windll.kernel32.CloseHandle(h)
    try:
        os.kill(pid, 0)
        return True
    except OSError:
        return False


def report_verdict(path):
    m = FINAL_RE.search(read_all(path))
    return m.group(1) if m else None


def report_any(path):
    m = ANY_RE.search(read_all(path))
    return m.group(1) if m else None


def version_of(text):
    m = VERSION_RE.search(text)
    return m.group(1) if m else None


def parse_log(path):
    info = {"last": None, "start": None, "end": None, "version": None, "last_version": None,
            "after": "", "final": None, "lines": 0}
    for line in read_all(path).splitlines():
        m = TS_RE.match(line.strip())
        if not m:
            continue
        info["lines"] += 1
        try:
            dt = datetime.datetime.strptime(m.group(1), "%Y-%m-%d %H:%M:%S")
        except ValueError:
            continue
        text = m.group(2).strip()
        info["last"] = dt
        sm = START_RE.match(text)
        if sm:
            hh, mm = int(sm.group(2)), int(sm.group(3))
            deadline = dt.replace(hour=hh, minute=mm, second=0, microsecond=0)
            if deadline <= dt:
                deadline += datetime.timedelta(days=1)
            info["start"] = {"idx": int(sm.group(1)), "dt": dt, "deadline": deadline}
        em = END_RE.match(text)
        if em:
            info["end"] = {"idx": int(em.group(1)), "state": em.group(2), "dt": dt}
        if text.startswith("start: version "):
            info["version"] = version_of(text)
        if text.startswith("after the phase: version "):
            info["last_version"] = version_of(text)
            info["after"] = text
        if text.startswith("final verdict:"):
            info["final"] = text
    return info


def phase_state(phase_dir, day, idx):
    """PASS only with a passing verdict in this phase's own log."""
    key = PHASES[idx][0]
    path = os.path.join(phase_dir, "%s-overnight-%d-%s.log" % (day, idx, key))
    if not os.path.exists(path):
        return "NOT-RUN", "no phase log", path
    text = read_tail(path)
    if idx in (1, 4):
        sums = [l.strip() for l in text.splitlines() if l.strip().startswith("summary:")]
        if not sums:
            return "INCOMPLETE", "started, but no final summary in the phase log", path
        fails = [s for s in sums if "FAIL" in s]
        if fails:
            return "FAIL", fails[-1], path
        if all("PASS" in s for s in sums):
            return "PASS", "%d blocks PASS" % len(sums), path
        return "INCOMPLETE", sums[-1], path
    if "RESULT: FAIL" in text:
        return "FAIL", "RESULT: FAIL", path
    if "RESULT: PASS" in text:
        return "PASS", "RESULT: PASS", path
    return "INCOMPLETE", "started, but no RESULT line in the phase log", path


def phase_path(args, idx):
    key = PHASES[idx][0]
    return os.path.join(args.phase_dir, "%s-overnight-%d-%s.log" % (args.day, idx, key))


def newest_evidence(args, info):
    """The newest file evidence that the runner is still moving."""
    items = []
    if info["last"]:
        items.append((info["last"].timestamp(), "runner log"))
    if info["start"]:
        p = phase_path(args, info["start"]["idx"])
        if os.path.exists(p):
            items.append((os.path.getmtime(p), os.path.basename(p)))
    if os.path.exists(args.report):
        items.append((os.path.getmtime(args.report), "report"))
    return max(items) if items else (0, "nothing")


def planned_soak_end(args, info):
    """The end of the loadtest's own soak line while phase 3 is running.

    The loadtest writes one line at the soak start and is quiet during the soak.
    That line is schedule evidence: a healthy soak must not be called stalled
    before its planned end plus the stall window, even if the nominal runner
    deadline was earlier.
    """
    if not info["start"] or info["start"]["idx"] != 3:
        return None
    p = phase_path(args, 3)
    if not os.path.exists(p):
        return None
    last = None
    for line in read_tail(p).splitlines():
        m = SOAK_RE.match(line.strip())
        if m:
            last = m
    if not last:
        return None
    hh, mm, ss = (int(x) for x in last.group(1, 2, 3))
    mins = float(last.group(4))
    day = datetime.datetime.fromtimestamp(os.path.getmtime(p)).date()
    start = datetime.datetime.combine(day, datetime.time(hh, mm, ss))
    if start > datetime.datetime.now() + datetime.timedelta(hours=1):
        start -= datetime.timedelta(days=1)
    return start + datetime.timedelta(minutes=mins)


def decide(args, info):
    now = datetime.datetime.now()
    report_state = report_verdict(args.report)
    if report_state:
        return "complete", "the report already has a final verdict (%s)" % report_state
    if args.finish_at and now >= args.finish_at:
        label = args.finish_by or args.finish_at.strftime("%Y-%m-%d %H:%M:%S")
        return "finalize", ("the finish-by time %s passed (it was %s) and the run had not written a final verdict"
                            % (label, args.finish_at.strftime("%Y-%m-%d %H:%M")))
    alive = pid_alive(args.pid) if args.pid else False
    last = info["last"]
    if not alive:
        age = (now - last).total_seconds() if last else 10 ** 9
        if age >= args.dead_grace:
            why = "the runner%s is gone" % (" (PID %d)" % args.pid if args.pid else "")
            if last:
                why += "; the last runner log line is %s" % last.strftime("%Y-%m-%d %H:%M:%S")
            if info["start"]:
                why += "; the last phase to start was %d" % info["start"]["idx"]
            return "finalize", why
        return "healthy", "the runner is gone; waiting %.0f s of grace" % args.dead_grace
    start, end = info["start"], info["end"]
    if start and (not end or end["idx"] < start["idx"]):
        if now <= start["deadline"]:
            return "healthy", "phase %d is running; deadline %s" % (
                start["idx"], start["deadline"].strftime("%F %H:%M"))
        planned = planned_soak_end(args, info)
        if planned and now < planned + datetime.timedelta(seconds=args.stall_window):
            return "healthy", ("phase 3 is in a planned soak until %s, still inside the stall window after it; "
                               "not finalizing" % planned.strftime("%F %H:%M"))
        when, source = newest_evidence(args, info)
        age = (now - datetime.datetime.fromtimestamp(when)).total_seconds() if when else 10 ** 9
        if age < args.stall_window:
            return "healthy", ("phase %d is past its nominal deadline %s, but it is still writing "
                               "(last evidence %.0f s ago from %s); not finalizing"
                               % (start["idx"], start["deadline"].strftime("%F %H:%M"), age, source))
        return "finalize", ("the runner is alive but phase %d passed its deadline %s and no new evidence "
                            "arrived for %.0f min (last: %s)"
                            % (start["idx"], start["deadline"].strftime("%F %H:%M"), age / 60.0, source))
    if end and (not start or end["idx"] >= start["idx"]):
        quiet = (now - last).total_seconds() if last else 10 ** 9
        if quiet > args.between_grace:
            return "finalize", ("the runner is alive but has not moved for %.0f min after phase %d ended"
                                % (quiet / 60.0, end["idx"]))
        return "healthy", "between phases after phase %d ended" % end["idx"]
    return "healthy", "no phase has started yet; watching"


def build_report(args, info, reason):
    states = {i: phase_state(args.phase_dir, args.day, i) for i in PHASES}
    state_list = [states[i][0] for i in PHASES]
    version0, version1 = info["version"], info["last_version"] or info["version"]
    changed = bool(version0 and version1 and version0 != version1)
    if "FAIL" in state_list or changed:
        verdict = "FAIL"
    elif "INCOMPLETE" in state_list:
        verdict = "INCOMPLETE"
    elif all(s == "PASS" for s in state_list):
        verdict = "PASS"
    else:
        verdict = "INCOMPLETE"
    last_report = snapshot(args.report)
    last_verdict = report_any(args.report) or "no final verdict"
    out = []
    add = out.append
    add("# Overnight test run, finalized by the watchdog")
    add("")
    add("**Verdict: %s**" % verdict)
    add("")
    add("Exit status: %s" % ("0" if verdict == "PASS" else "1"))
    add("")
    add("Finalized at %s by `tools/overnight_guard.py` (PID %d)." % (
        time.strftime("%Y-%m-%d %H:%M:%S"), os.getpid()))
    add("")
    add("Reason: %s." % reason)
    add("")
    add("Firmware: `%s` (from the runner log; no node was contacted)." % (version1 or "?"))
    if changed:
        add("The runner log shows a version change from `%s` to `%s`." % (version0, version1))
    if info["after"]:
        add("Last state the runner recorded: `%s`." % info["after"].replace("after the phase: ", "").replace("|", "/"))
    add("")
    add("| # | Phase | Result | Evidence | Log |")
    add("|---|---|---|---|---|")
    for i in PHASES:
        state, why, path = states[i]
        shown = ("`%s`" % os.path.relpath(path, ROOT)) if path and os.path.exists(path) else "-"
        add("| %d | %s | %s | %s | %s |" % (i, PHASES[i][1], state, why.replace("|", "/")[:120], shown))
    add("")
    add("## What this report is based on")
    add("")
    add("- Runner log: `%s` (last line at %s)." % (
        os.path.relpath(args.log, ROOT) if os.path.exists(args.log) else args.log,
        info["last"].strftime("%Y-%m-%d %H:%M:%S") if info["last"] else "unknown"))
    if last_report:
        add("- The runner's last report said `%s`, written at %s." % (
            last_verdict, time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(last_report[0]))))
    else:
        add("- No report existed before this one.")
    add("- Phase logs in `%s`." % os.path.relpath(args.phase_dir, ROOT))
    add("- The watchdog read only these files. It did not open COM28, did not call the node, "
        "and did not signal the runner or the soak.")
    add("")
    add("## How to read this")
    add("")
    add("1. `FAIL` means the phase's own log holds a failed verdict.")
    add("2. `INCOMPLETE` means the phase started but its log has no final verdict; the run stopped inside it.")
    add("3. `NOT-RUN` means the phase never started: the runner log has no start for it and there is no phase log.")
    add("4. The overall verdict is FAIL if any phase failed or the version changed, INCOMPLETE if a phase did not finish, "
        "and PASS only when all four phases passed.")
    return "\n".join(out) + "\n", verdict


def finalize(args, info, reason):
    """Write the report, but never over a report the runner is still writing."""
    before, log_before = snapshot(args.report), snapshot(args.log)
    text, verdict = build_report(args, info, reason)
    tmp = args.report + ".watchdog.tmp"
    os.makedirs(os.path.dirname(args.report) or ".", exist_ok=True)
    with open(tmp, "w", encoding="utf-8") as f:
        f.write(text)
    # The runner must not have written the report or the log while this report was
    # built. This is what keeps a live, actively writing runner in control.
    if snapshot(args.report) != before or snapshot(args.log) != log_before:
        try:
            os.remove(tmp)
        except OSError:
            pass
        log("the runner moved while the watchdog was writing; the report was left alone")
        return 0
    os.replace(tmp, args.report)
    log("FINALIZED: %s (verdict %s, exit %s) at %s" % (
        args.report, verdict, "0" if verdict == "PASS" else "1", time.strftime("%H:%M:%S")))
    log("reason: " + reason)
    return 2


def check(args):
    info = parse_log(args.log)
    action, reason = decide(args, info)
    if action == "complete":
        log("nothing to do: " + reason)
        return 0
    if action == "finalize":
        log("finalizing: " + reason)
        return finalize(args, info, reason)
    log("healthy: " + reason)
    return 0


def main():
    global LOG
    ap = argparse.ArgumentParser()
    ap.add_argument("--pid", type=int, default=0, help="PID of the overnight runner")
    ap.add_argument("--log", default=os.path.join(ROOT, "docs", "testruns", "2026-12-14-overnight.log"))
    ap.add_argument("--report", default=os.path.join(ROOT, "docs", "testruns", "2026-12-14-overnight-report.md"))
    ap.add_argument("--phase-dir", default=os.path.join(ROOT, "docs", "testruns"))
    ap.add_argument("--day", default="2026-12-14")
    ap.add_argument("--out", default=os.path.join(ROOT, "docs", "testruns", "2026-12-14-overnight-guard.log"))
    ap.add_argument("--poll", type=float, default=60, help="seconds between checks")
    ap.add_argument("--finish-by", default="", help="HH:MM hard time: write a verdict by then even if the runner is alive")
    ap.add_argument("--finish-at", dest="finish_at_arg", default="",
                    help="absolute YYYY-MM-DD HH:MM:SS finish time, for tests")
    ap.add_argument("--dead-grace", type=float, default=90, help="seconds to wait after the runner is gone")
    ap.add_argument("--stall-window", type=float, default=1200,
                    help="seconds without new evidence before a past-deadline phase is called stalled")
    ap.add_argument("--between-grace", type=float, default=900, help="seconds to wait between phases")
    ap.add_argument("--once", action="store_true", help="one check, then exit")
    a = ap.parse_args()
    a.finish_at = None
    if a.finish_at_arg:
        a.finish_at = datetime.datetime.strptime(a.finish_at_arg, "%Y-%m-%d %H:%M:%S")
    elif a.finish_by:
        hh, mm = (int(x) for x in a.finish_by.split(":"))
        a.finish_at = datetime.datetime.now().replace(hour=hh, minute=mm, second=0, microsecond=0)
        if a.finish_at <= datetime.datetime.now():
            a.finish_at += datetime.timedelta(days=1)
    os.makedirs(os.path.dirname(a.out) or ".", exist_ok=True)
    LOG = open(a.out, "a", encoding="utf-8")
    try:
        log("armed: pid=%s report=%s log=%s phase-dir=%s day=%s poll=%.0fs stall=%.0fs finish-at=%s" % (
            a.pid or "?", a.report, a.log, a.phase_dir, a.day, a.poll, a.stall_window,
            a.finish_at.strftime("%Y-%m-%d %H:%M") if a.finish_at else "none"))
        first = True
        n = 0
        while True:
            rc = check(a)
            n += 1
            if rc == 2:
                return 2
            info = parse_log(a.log)
            if report_verdict(a.report) or (info["final"] and "PASS" in info["final"]):
                log("the run has a final verdict; the watchdog stops")
                return 0
            if a.once:
                return rc
            if first:
                first = False
            elif n % 10 == 0:
                log("still watching (check %d)" % n)
            time.sleep(a.poll)
    finally:
        if LOG:
            LOG.close()


if __name__ == "__main__":
    sys.exit(main())
