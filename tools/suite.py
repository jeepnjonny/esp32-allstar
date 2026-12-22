#!/usr/bin/env python3
"""Run the real-world test blocks against a node, one after the other, and give one verdict.

  NODE_PW=… python tools/suite.py --host 10.80.211.251 --com COM28
  NODE_PW=… PHONE_USER=testphone PHONE_PASS=… python tools/suite.py --host … --links

Order: release gate (offline OTA release contract), health gate, feature tests,
then (with --cat) CAT control, stress, faults and soak with a radio on the CAT
jack, misuse and load, the 8-link audio soak, then (with --links) two links with
audio, then inbound calls.
Inbound calls run last because its password phase locks this computer's address
for 5 minutes, the web login too.
The soak block sets max_links, dials 8 nodes, holds them with HTTP and websocket load
and a tone to the parrot, and puts the settings back on success and on failure.

Every block is one of the other scripts; this file only runs them and reads their
"RESULT:" line. The output of every block goes to docs/testruns/<date>-suite.log;
the release gate also writes docs/testruns/<date>-release-gate.log. Exits 1 if any
block fails or the gate does not pass.
"""
import argparse, os, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from loadtest import Node                                  # noqa: E402  (login and status)
OUT_DIR = os.path.join(HERE, "..", "docs", "testruns")
HEAP_MIN = 20 * 1024          # the 0.4.0 image idles near 28 KB with the CAT radio on
TIMEOUT_S = {"release": 120, "feature": 1500, "cat": 600, "load": 1200, "soak": 1200,
             "links": 1800, "quality": 1800, "inbound": 600}


def log(*a):
    print(time.strftime("%H:%M:%S"), *a, flush=True)


def gate(node, reads=3, gap=5):
    """Three status reads: uptime must not go back, the reset reason must hold, RAM must be above 20 KB."""
    seen = []
    for i in range(reads):
        st = node.status()
        if st is None:
            return False, "no answer on read %d of %d" % (i + 1, reads)
        seen.append(st)
        if i + 1 < reads:
            time.sleep(gap)
    ups = [s.get("uptime", 0) for s in seen]
    rrs = {(s.get("sys") or {}).get("reset_reason", "") for s in seen}
    heaps = [(s.get("sys") or {}).get("heap_int", 0) for s in seen]
    ok = all(b >= a for a, b in zip(ups, ups[1:])) and len(rrs) == 1 and min(heaps) > HEAP_MIN
    return ok, "uptime %s, reset %s, internal RAM %s" % (ups, sorted(rrs), ["%.1f KB" % (h / 1024) for h in heaps])


def as_text(v):
    return v.decode(errors="replace") if isinstance(v, bytes) else (v or "")


def block_state(rc, text):
    """A block passes only when it exits 0 and prints RESULT: PASS.

    The RESULT line is the block's own verdict; the exit code catches a crash.
    A block that prints only PASS lines and no RESULT line is not trusted, because
    a block can pass its checks and still fail to report them (this happened with
    linktest.py on 2026-12-14).
    """
    return "PASS" if rc == 0 and "RESULT: PASS" in text else "FAIL"


def run_block(name, key, args, out, password, log_path=None):
    cmd = [sys.executable, os.path.join(HERE, args[0])] + args[1:]
    env = dict(os.environ)
    env["NODE_PW"] = password
    log("block %s: %s" % (name, " ".join(args)))
    t0 = time.time()
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=TIMEOUT_S[key], env=env)
        text = p.stdout + p.stderr
        state = block_state(p.returncode, text)
        detail = "exit %d in %.0f s" % (p.returncode, time.time() - t0)
    except subprocess.TimeoutExpired as e:
        text = as_text(e.stdout) + as_text(e.stderr)
        state, detail = "FAIL", "no result after %d s" % TIMEOUT_S[key]
    out.write("\n===== %s (%s) =====\n" % (name, detail))
    out.write(text)
    out.flush()
    if log_path:
        with open(log_path, "w", encoding="utf-8") as f:
            f.write(text)
    for line in text.splitlines():
        if "RESULT:" in line or "FAIL " in line or "PASS " in line:
            print("   " + line.strip(), flush=True)
    log("%s %s: %s" % (state, name, detail))
    return state, detail


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", action="append", required=True, help="repeat for Ethernet and Wi-Fi addresses")
    ap.add_argument("--password", default=os.environ.get("NODE_PW", ""))
    ap.add_argument("--com", help="serial port for the console capture, e.g. COM28")
    ap.add_argument("--links", action="store_true", help="add the two-link audio block and a 10 min quality run")
    ap.add_argument("--cat", action="store_true", help="add the CAT control block (needs a radio on the CAT jack)")
    ap.add_argument("--cat-freq", type=float, default=None, help="CAT test frequency in MHz (default: a calling frequency for the radio profile)")
    ap.add_argument("--cat-soak-minutes", type=float, default=1.0, help="minutes of CAT soak (default 1; 0 skips it)")
    ap.add_argument("--cat-no-detect", action="store_true",
                    help="skip Detect radio (a breadboard wired straight to a G90 has no MOSFET inverters)")
    ap.add_argument("--cat-tune", action="store_true",
                    help="run the Tune action: the radio transmits a carrier, dummy load only")
    ap.add_argument("--cat-soak-burst-every", type=float, default=0.0,
                    help="minutes between a command burst and TCP churn in the CAT soak (0 = off)")
    ap.add_argument("--quality-minutes", type=float, default=10)
    ap.add_argument("--soak-minutes", type=float, default=10, help="length of the 8-link audio soak (default 10)")
    ap.add_argument("--phone-user", default=os.environ.get("PHONE_USER", ""))
    ap.add_argument("--phone-pass", default=os.environ.get("PHONE_PASS", ""))
    a = ap.parse_args()
    if not a.password:
        sys.exit("--password (or NODE_PW) is needed: every block logs in")
    if a.cat_soak_minutes < 0:
        sys.exit("--cat-soak-minutes must be 0 or more")
    if a.cat_soak_burst_every < 0:
        sys.exit("--cat-soak-burst-every must be 0 or more")
    host = a.host[0]
    os.makedirs(OUT_DIR, exist_ok=True)
    log_name = os.path.join(OUT_DIR, time.strftime("%Y-%m-%d") + "-suite.log")
    out = open(log_name, "a", encoding="utf-8")
    out.write("\n##### suite %s on %s #####\n" % (time.strftime("%Y-%m-%d %H:%M:%S"), host))

    results = []
    # The release contract is offline and needs no node. Run it first, so a bad
    # release is named even when the node is away; it gets its own log too.
    rel_log = os.path.join(OUT_DIR, time.strftime("%Y-%m-%d") + "-release-gate.log")
    rel_state, rel_detail = run_block("release gate", "release", ["test_otarelease.py"],
                                      out, a.password, log_path=rel_log)
    results.append(("release gate", rel_state))
    if rel_state == "FAIL":
        log("release gate failed: the node blocks still run, and the suite exits 1")

    node = Node(host, a.password)                         # exits if the login fails
    ok, why = gate(node)
    log(("PASS" if ok else "FAIL") + " health gate: " + why)
    out.write("gate: %s %s\n" % ("PASS" if ok else "FAIL", why))
    results.append(("health gate", "PASS" if ok else "FAIL"))
    if not ok:
        log("stop: the gate failed, so the blocks would measure the fault, not the test")
        out.close()
        return 1

    def block(name, key, args):
        state, detail = run_block(name, key, args, out, a.password)
        results.append((name, state))
        if state == "FAIL":
            st = node.status()
            if st is None:
                log("stop: the node stopped answering after %s" % name)
                return False
        return True

    feature = ["featuretest.py", "--host", host, "--audio-listen", "--sched", "--voice", "--ota", "--help-page"]
    load = ["loadtest.py", "--host", host, "--quick", "--abuse"] + (["--com", a.com] if a.com else [])
    soak = ["soak8.py", "--host", host, "--minutes", str(a.soak_minutes)] + (["--com", a.com] if a.com else [])
    inbound = ["inboundtest.py", "--host", host]
    if a.phone_user:
        inbound += ["--phone-user", a.phone_user, "--phone-pass", a.phone_pass]

    if not block("feature tests", "feature", feature):
        return finish(results, out)
    if a.cat:
        TIMEOUT_S["cat"] = max(600, int(a.cat_soak_minutes * 60) + 300)
        cat = ["cattest.py", "--host", host]
        if a.cat_freq is not None:
            cat += ["--freq", str(a.cat_freq)]
        if a.cat_no_detect:
            cat += ["--no-detect"]
        if a.cat_tune:
            cat += ["--tune"]
        cat += ["--soak-minutes", str(a.cat_soak_minutes),
                "--soak-burst-every", str(a.cat_soak_burst_every)]
        if not block("CAT control", "cat", cat):
            return finish(results, out)
    if not block("misuse and load", "load", load):
        return finish(results, out)
    time.sleep(15)   # let the peers from the misuse block release the old link first
    log("cooldown before the soak: 15 s")
    TIMEOUT_S["soak"] = int(a.soak_minutes * 60) + 300
    if not block("8-link audio soak", "soak", soak):
        return finish(results, out)
    if a.links:
        time.sleep(20)   # the soak just dropped 8 peers: give the node and the routers a moment
        log("cooldown after the soak: 20 s")
        audio = ["loadtest.py", "--host", host, "--quick", "--link", "1997:T", "--audio"]
        if not block("link and audio", "links", audio):
            return finish(results, out)
        quality = ["linktest.py", "quality", "--host", host, "--minutes", str(a.quality_minutes),
                   "--link", "1997", "--link", "634930"]
        if not block("link quality", "quality", quality):
            return finish(results, out)
    # last: its password phase locks this computer's web login for 5 minutes
    block("inbound calls", "inbound", inbound)
    return finish(results, out)


def finish(results, out):
    log("summary:")
    bad = 0
    for name, state in results:
        log("  %s %s" % (state, name))
        out.write("summary: %s %s\n" % (state, name))
        bad += state == "FAIL"
    out.close()
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
