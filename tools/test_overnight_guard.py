#!/usr/bin/env python3
"""Sandbox proof for tools/overnight_guard.py. No node, no COM port.

  python tools/test_overnight_guard.py

Seven cases, each in its own directory under docs/testruns/sim/guard/:
  A  runner dead after phase 2         -> final report: FAIL, exit 1, phases 3/4 NOT-RUN
  B  runner alive, phase 3 past deadline, no new evidence -> INCOMPLETE, exit 1
  C  all four phases complete          -> the guard does nothing; the report is byte-identical
  D  runner alive in phase 2, on time   -> the guard does nothing; the report is byte-identical
  E  runner alive and still appending past its nominal deadline -> no write; byte-identical
  F  the finish-by time arrives during a healthy run -> complete INCOMPLETE report, exit 1
  G  phase 3 silent soak inside its planned end, past the nominal deadline -> no write

The phase logs are synthetic, in the same shape the runner writes. The guard is
run as a subprocess, so this is the real command and the real exit code.
"""
import hashlib, os, shutil, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GUARD = os.path.join(ROOT, "tools", "overnight_guard.py")
SIM = os.path.join(ROOT, "docs", "testruns", "sim", "guard")
DAY = "2026-12-14"
FAILS = []


def check(name, ok, detail=""):
    print(("PASS " if ok else "FAIL ") + name + ((": " + detail) if detail and not ok else ""))
    if not ok:
        FAILS.append(name)


def fmt(dt):
    return time.strftime("%Y-%m-%d %H:%M:%S", dt)


def hm(dt):
    return time.strftime("%H:%M", dt)


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)


def digest(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def phase_file(case, idx):
    key = {1: "suite", 2: "soak8", 3: "load", 4: "suite"}[idx]
    return os.path.join(case, "%s-overnight-%d-%s.log" % (DAY, idx, key))


def phase(case, idx, body):
    write(phase_file(case, idx), body)


def run(case, pid, extra):
    return subprocess.run([sys.executable, GUARD, "--once", "--pid", str(pid),
                           "--log", os.path.join(case, "night.log"),
                           "--report", os.path.join(case, "report.md"),
                           "--phase-dir", case, "--day", DAY,
                           "--out", os.path.join(case, "guard.log")] + extra,
                          capture_output=True, text=True, timeout=60)


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def report_rows(text):
    return [line for line in text.splitlines() if line.startswith("| ") and line[2:3].isdigit()]


def case_a():
    case = os.path.join(SIM, "a-dead")
    shutil.rmtree(case, ignore_errors=True)
    now = time.time()
    t = [time.localtime(now - 3600 + i * 60) for i in (0, 10, 20, 21, 40, 50, 51)]
    log = "".join([
        "%s start: version 0.3.0, uptime 2728s, reset 'restart', max_links 6\n" % fmt(t[0]),
        "%s plan: four phases\n" % fmt(t[0]),
        "%s phase 1 full suite, links and quality starts (deadline %s)\n" % (fmt(t[1]), hm(t[2])),
        "%s phase 1 full suite, links and quality ended: FAIL (exit 1)\n" % fmt(t[2]),
        "%s cleanup: max_links 8 -> 6\n" % fmt(t[2]),
        "%s phase 2 8-link audio soak starts (deadline %s)\n" % (fmt(t[3]), hm(t[4])),
        "%s phase 2 8-link audio soak ended: PASS (exit 0)\n" % fmt(t[4]),
        "%s cleanup: max_links 8 -> 6\n" % fmt(t[5]),
    ])
    write(os.path.join(case, "night.log"), log)
    phase(case, 1, "summary: PASS release gate\nsummary: FAIL link and audio\nsummary: FAIL link quality\n")
    phase(case, 2, "node 634936, max_links 6 -> 8\nPASS 8 links up: 8 of 8 up\nRESULT: PASS\n")
    write(os.path.join(case, "report.md"),
          "# Overnight test run\n\n**Verdict: RUNNING**\n\n| 2 | 8-link audio soak | from 18:11 | RUNNING |\n")
    r = run(case, 999999, ["--dead-grace", "0"])
    text = read(os.path.join(case, "report.md"))
    glog = read(os.path.join(case, "guard.log"))
    check("A exit code is 2 (finalized)", r.returncode == 2, "got %d: %s" % (r.returncode, r.stdout + r.stderr))
    check("A verdict FAIL", "**Verdict: FAIL**" in text)
    check("A exit status 1", "Exit status: 1" in text)
    check("A phase 1 FAIL", "| 1 | full suite, links and quality | FAIL |" in text)
    check("A phase 2 PASS", "| 2 | 8-link audio soak | PASS |" in text)
    check("A phase 3 NOT-RUN", "| 3 | 2-link audio, PTT and leak soak | NOT-RUN |" in text)
    check("A phase 4 NOT-RUN", "| 4 | full suite again | NOT-RUN |" in text)
    check("A reason names the gone runner", "is gone" in text and "999999" in text)
    check("A report has all four rows", len(report_rows(text)) == 4, str(report_rows(text)))
    check("A guard log records the finalize", "FINALIZED" in glog and "verdict FAIL" in glog)
    check("A report ends with a newline", text.endswith("\n"))
    return text


def case_b(child):
    case = os.path.join(SIM, "b-stalled")
    shutil.rmtree(case, ignore_errors=True)
    base = time.time() - 3600
    t = [time.localtime(base + i * 60) for i in (0, 10, 19, 20, 30, 39, 40, 50)]
    log = "".join([
        "%s start: version 0.3.0, uptime 2728s, reset 'restart', max_links 6\n" % fmt(t[0]),
        "%s plan: four phases\n" % fmt(t[0]),
        "%s phase 1 full suite, links and quality starts (deadline %s)\n" % (fmt(t[0]), hm(t[1])),
        "%s phase 1 full suite, links and quality ended: PASS (exit 0)\n" % fmt(t[2]),
        "%s phase 2 8-link audio soak starts (deadline %s)\n" % (fmt(t[3]), hm(t[4])),
        "%s phase 2 8-link audio soak ended: PASS (exit 0)\n" % fmt(t[5]),
        "%s phase 3 2-link audio, PTT and leak soak starts (deadline %s)\n" % (fmt(t[6]), hm(t[7])),
    ])
    write(os.path.join(case, "night.log"), log)
    phase(case, 1, "summary: PASS release gate\nsummary: PASS health gate\nsummary: PASS 8-link audio soak\n")
    phase(case, 2, "PASS 8 links up: 8 of 8 up\nRESULT: PASS\n")
    phase(case, 3, "phase: soak 100 min: 3 HTTP clients + 2 websockets\n")
    old = time.time() - 1800
    os.utime(phase_file(case, 3), (old, old))
    write(os.path.join(case, "report.md"),
          "# Overnight test run\n\n**Verdict: RUNNING**\n\n| 3 | 2-link audio, PTT and leak soak | from 18:20 | RUNNING |\n")
    os.utime(os.path.join(case, "report.md"), (old, old))
    r = run(case, child.pid, ["--stall-window", "0"])
    text = read(os.path.join(case, "report.md"))
    check("B exit code is 2 (finalized)", r.returncode == 2, "got %d: %s" % (r.returncode, r.stdout + r.stderr))
    check("B verdict INCOMPLETE", "**Verdict: INCOMPLETE**" in text)
    check("B exit status 1", "Exit status: 1" in text)
    check("B phase 1 PASS", "| 1 | full suite, links and quality | PASS |" in text)
    check("B phase 2 PASS", "| 2 | 8-link audio soak | PASS |" in text)
    check("B phase 3 INCOMPLETE", "| 3 | 2-link audio, PTT and leak soak | INCOMPLETE |" in text)
    check("B phase 4 NOT-RUN", "| 4 | full suite again | NOT-RUN |" in text)
    check("B reason names the deadline", "deadline" in text and "alive" in text)
    check("B report has all four rows", len(report_rows(text)) == 4)
    check("B report ends with a newline", text.endswith("\n"))
    return text


def case_c(child):
    case = os.path.join(SIM, "c-complete")
    shutil.rmtree(case, ignore_errors=True)
    t = [time.localtime(time.time() - 3600 + i * 60) for i in (0, 10, 20, 21, 40, 50, 60, 70)]
    log = "".join([
        "%s phase 1 full suite, links and quality starts (deadline %s)\n" % (fmt(t[0]), hm(t[1])),
        "%s phase 1 full suite, links and quality ended: PASS (exit 0)\n" % fmt(t[1]),
        "%s phase 2 8-link audio soak starts (deadline %s)\n" % (fmt(t[2]), hm(t[3])),
        "%s phase 2 8-link audio soak ended: PASS (exit 0)\n" % fmt(t[3]),
        "%s phase 3 2-link audio, PTT and leak soak starts (deadline %s)\n" % (fmt(t[4]), hm(t[5])),
        "%s phase 3 2-link audio, PTT and leak soak ended: PASS (exit 0)\n" % fmt(t[5]),
        "%s phase 4 full suite again starts (deadline %s)\n" % (fmt(t[6]), hm(t[7])),
        "%s phase 4 full suite again ended: PASS (exit 0)\n" % fmt(t[7]),
        "%s final verdict: PASS\n" % fmt(t[7]),
    ])
    write(os.path.join(case, "night.log"), log)
    for i in (1, 4):
        phase(case, i, "summary: PASS release gate\nsummary: PASS health gate\n")
    phase(case, 2, "RESULT: PASS\n")
    phase(case, 3, "RESULT: PASS\n")
    final = "# Overnight test run\n\n**Verdict: PASS**\n\nExit status: 0\n\n| 1 | all | PASS |\n"
    write(os.path.join(case, "report.md"), final)
    before = digest(os.path.join(case, "report.md"))
    r = run(case, child.pid, [])
    after = digest(os.path.join(case, "report.md"))
    glog = read(os.path.join(case, "guard.log"))
    check("C exit code is 0 (nothing to do)", r.returncode == 0, "got %d: %s" % (r.returncode, r.stdout + r.stderr))
    check("C report is byte-identical", before == after)
    check("C guard says nothing to do", "nothing to do" in glog and "final verdict" in glog)


def case_d(child):
    case = os.path.join(SIM, "d-healthy")
    shutil.rmtree(case, ignore_errors=True)
    now = time.time()
    t = [time.localtime(now - 600 + i * 60) for i in (0, 5, 6)]
    log = "".join([
        "%s start: version 0.3.0, uptime 2728s, reset 'restart', max_links 6\n" % fmt(t[0]),
        "%s phase 1 full suite, links and quality starts (deadline %s)\n" % (fmt(t[0]), hm(t[1])),
        "%s phase 1 full suite, links and quality ended: PASS (exit 0)\n" % fmt(t[1]),
        "%s phase 2 8-link audio soak starts (deadline %s)\n" % (fmt(t[2]), hm(time.localtime(now + 7200))),
    ])
    write(os.path.join(case, "night.log"), log)
    phase(case, 1, "summary: PASS release gate\nsummary: PASS health gate\n")
    phase(case, 2, "PASS 8 links up: 8 of 8 up\n")
    write(os.path.join(case, "report.md"),
          "# Overnight test run\n\n**Verdict: RUNNING**\n\n| 2 | 8-link audio soak | from 18:11 | RUNNING |\n")
    before = digest(os.path.join(case, "report.md"))
    r = run(case, child.pid, [])
    after = digest(os.path.join(case, "report.md"))
    glog = read(os.path.join(case, "guard.log"))
    check("D exit code is 0 (healthy)", r.returncode == 0, "got %d: %s" % (r.returncode, r.stdout + r.stderr))
    check("D report is byte-identical", before == after)
    check("D guard says phase 2 is running", "healthy: phase 2 is running" in glog)


def case_e(child):
    case = os.path.join(SIM, "e-progress")
    shutil.rmtree(case, ignore_errors=True)
    now = time.time()
    t = [time.localtime(now - 1800 + i * 60) for i in (0, 5, 6)]
    log = "".join([
        "%s start: version 0.3.0, uptime 2728s, reset 'restart', max_links 6\n" % fmt(t[0]),
        "%s phase 1 full suite, links and quality starts (deadline %s)\n" % (fmt(t[0]), hm(t[1])),
        "%s phase 1 full suite, links and quality ended: PASS (exit 0)\n" % fmt(t[1]),
        "%s phase 2 8-link audio soak starts (deadline %s)\n" % (fmt(t[2]), hm(time.localtime(now - 300))),
    ])
    write(os.path.join(case, "night.log"), log)
    phase(case, 1, "summary: PASS release gate\nsummary: PASS health gate\n")
    phase(case, 2, "PASS 8 links up: 8 of 8 up\n  tone 1: HTTP 200, keyed, played +800 (16.0 s)\n")
    write(os.path.join(case, "report.md"),
          "# Overnight test run\n\n**Verdict: RUNNING**\n\n| 2 | 8-link audio soak | from 18:11 | RUNNING |\n")
    before = digest(os.path.join(case, "report.md"))
    r = run(case, child.pid, ["--stall-window", "60"])
    after = digest(os.path.join(case, "report.md"))
    glog = read(os.path.join(case, "guard.log"))
    check("E exit code is 0 (still progressing)", r.returncode == 0,
          "got %d: %s" % (r.returncode, r.stdout + r.stderr))
    check("E report is byte-identical", before == after)
    check("E guard says past the nominal deadline", "past its nominal deadline" in glog)
    check("E guard says still writing", "still writing" in glog and "not finalizing" in glog)


def case_f(child):
    case = os.path.join(SIM, "f-finish")
    shutil.rmtree(case, ignore_errors=True)
    now = time.time()
    t = [time.localtime(now - 600 + i * 60) for i in (0, 5, 6)]
    log = "".join([
        "%s start: version 0.3.0, uptime 2728s, reset 'restart', max_links 6\n" % fmt(t[0]),
        "%s phase 1 full suite, links and quality starts (deadline %s)\n" % (fmt(t[0]), hm(t[1])),
        "%s phase 1 full suite, links and quality ended: PASS (exit 0)\n" % fmt(t[1]),
        "%s phase 2 8-link audio soak starts (deadline %s)\n" % (fmt(t[2]), hm(time.localtime(now + 7200))),
    ])
    write(os.path.join(case, "night.log"), log)
    phase(case, 1, "summary: PASS release gate\nsummary: PASS health gate\n")
    phase(case, 2, "PASS 8 links up: 8 of 8 up\n")
    write(os.path.join(case, "report.md"),
          "# Overnight test run\n\n**Verdict: RUNNING**\n\n| 2 | 8-link audio soak | from 18:11 | RUNNING |\n")
    r = run(case, child.pid, ["--finish-at", fmt(time.localtime(now - 1))])
    text = read(os.path.join(case, "report.md"))
    check("F exit code is 2 (finalized)", r.returncode == 2,
          "got %d: %s" % (r.returncode, r.stdout + r.stderr))
    check("F verdict INCOMPLETE", "**Verdict: INCOMPLETE**" in text)
    check("F exit status 1", "Exit status: 1" in text)
    check("F phase 1 PASS", "| 1 | full suite, links and quality | PASS |" in text)
    check("F phase 2 INCOMPLETE", "| 2 | 8-link audio soak | INCOMPLETE |" in text)
    check("F phase 3 NOT-RUN", "| 3 | 2-link audio, PTT and leak soak | NOT-RUN |" in text)
    check("F phase 4 NOT-RUN", "| 4 | full suite again | NOT-RUN |" in text)
    check("F reason names the finish-by time", "finish-by" in text)
    check("F report has all four rows", len(report_rows(text)) == 4)
    check("F report ends with a newline", text.endswith("\n"))


def case_g(child):
    case = os.path.join(SIM, "g-soak-schedule")
    shutil.rmtree(case, ignore_errors=True)
    now = time.time()
    t = [time.localtime(now - 1800 + i * 60) for i in (0, 5, 6, 7, 16, 17)]
    log = "".join([
        "%s start: version 0.3.0, uptime 2728s, reset 'restart', max_links 6\n" % fmt(t[0]),
        "%s phase 1 full suite, links and quality starts (deadline %s)\n" % (fmt(t[0]), hm(t[1])),
        "%s phase 1 full suite, links and quality ended: PASS (exit 0)\n" % fmt(t[1]),
        "%s phase 2 8-link audio soak starts (deadline %s)\n" % (fmt(t[2]), hm(t[3])),
        "%s phase 2 8-link audio soak ended: PASS (exit 0)\n" % fmt(t[3]),
        "%s phase 3 2-link audio, PTT and leak soak starts (deadline %s)\n" % (fmt(t[4]), hm(time.localtime(now - 300))),
    ])
    write(os.path.join(case, "night.log"), log)
    phase(case, 1, "summary: PASS release gate\nsummary: PASS health gate\n")
    phase(case, 2, "RESULT: PASS\n")
    phase(case, 3, "%s phase: soak 600 min: 3 HTTP clients + 2 websockets\n" % time.strftime("%H:%M:%S", t[4]))
    old = now - 1800
    os.utime(phase_file(case, 3), (old, old))
    write(os.path.join(case, "report.md"),
          "# Overnight test run\n\n**Verdict: RUNNING**\n\n| 3 | 2-link audio, PTT and leak soak | from 01:10 | RUNNING |\n")
    os.utime(os.path.join(case, "report.md"), (old, old))
    before = digest(os.path.join(case, "report.md"))
    r = run(case, child.pid, ["--stall-window", "60"])
    after = digest(os.path.join(case, "report.md"))
    glog = read(os.path.join(case, "guard.log"))
    check("G exit code is 0 (planned soak)", r.returncode == 0,
          "got %d: %s" % (r.returncode, r.stdout + r.stderr))
    check("G report is byte-identical", before == after)
    check("G guard says planned soak", "planned soak" in glog and "not finalizing" in glog)


def main():
    children = []
    try:
        print("case A: runner dead after phase 2")
        case_a()
        print("case B: runner alive, phase 3 past its deadline")
        child_b = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(30)"])
        children.append(child_b)
        case_b(child_b)
        print("case C: all four phases complete")
        child_c = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(30)"])
        children.append(child_c)
        case_c(child_c)
        print("case D: runner alive in phase 2, on time")
        case_d(child_c)
        print("case E: runner alive and still appending past its nominal deadline")
        case_e(child_c)
        print("case F: the finish-by time arrives during a healthy run")
        case_f(child_c)
        print("case G: phase 3 silent soak inside its planned end, past the nominal deadline")
        case_g(child_c)
        print("\nsandbox reports:")
        for name in ("a-dead", "b-stalled", "c-complete", "d-healthy", "e-progress", "f-finish", "g-soak-schedule"):
            print("  " + os.path.join(SIM, name, "report.md"))
    finally:
        for c in children:
            c.terminate()
            try:
                c.wait(5)
            except subprocess.TimeoutExpired:
                c.kill()
    if FAILS:
        print("\nFAILED: %d check(s): %s" % (len(FAILS), ", ".join(FAILS)))
        return 1
    print("\nPASS: all watchdog sandbox cases behaved as required")
    return 0


if __name__ == "__main__":
    sys.exit(main())
