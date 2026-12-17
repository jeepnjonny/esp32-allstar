#!/usr/bin/env python3
"""Link quality and link-limit tests for a running node. Standard library only.

  python tools/linktest.py quality --host IP --password PW --link 4931:M --link 4933:M --link 4932:M [--minutes 60]
  python tools/linktest.py maxlinks --host IP --password PW --link 4931 --link 4932 ... [--hold 10]

Do not run it at the same time as loadtest.py on the same node: both connect and drop links.

quality   Connects the nodes (monitor mode unless you say :T, so no audio is sent) and samples every
          second for --minutes. Per link it reports drops (state left "up", with how long each lasted),
          redial time, rtt, jitter, jitter-buffer depth, and lost/late frames as a share of frames
          played. Jitter, lost, late and played only count while the far end is keyed, so a quiet
          repeater shows flat counters: the report says how many frames were heard so you can tell.
          --flap NODE (own nodes only: each cycle makes the far end announce) hangs up and redials
          that link every --flap-every seconds and checks the node recovers cleanly with no memory loss.
          Nothing here fails because a far repeater is flaky. It fails if THIS node resets, runs low
          on memory, overruns audio, or a drop never recovers after a redial.

maxlinks  Reads max_links from the node, connects the --link nodes one at a time (needs max_links+1
          or more of them to test the refusal), and after each step records free memory, status
          latency and link states. Then it holds all links for --hold minutes under light HTTP load,
          checks that the one over the limit was refused with a clear message and did not disturb the
          others, drops the links one at a time, and checks memory returns to where it started.
          Change max_links on the node's Settings page first (1..10; the firmware's hard cap is 10).
          Every connect makes that node announce it, so tell the owners.
"""
import argparse, atexit, os, statistics, sys, threading, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from loadtest import Node, Stats, hammer, log          # noqa: E402

HEAP_MIN_PASS = 8192        # same limits as loadtest.py
RECOVER_MAX = 2048          # bytes below the starting level after all links drop
DOWN_STATES = ("lookup", "calling", "auth", "closing")


def parse_links(items, default_mode):
    modes = {}
    for it in items:
        n, _, m = it.partition(":")
        modes[n] = (m or default_mode).upper()
    return modes


def link_map(node):
    j = node.status() or {}
    return {l["node"]: l for l in j.get("links", []) if l.get("kind") == "node"}, j


def pct(v, p):
    s = sorted(v)
    return s[min(len(s) - 1, int(len(s) * p))] if s else 0


def sys_of(j):
    return j.get("sys", {})


def node_ok(j0, j1, res):
    """Checks about this node only."""
    s0, s1 = sys_of(j0), sys_of(j1)
    res.append(("node did not reset", j1.get("uptime", 1) >= j0.get("uptime", 0),
                f"uptime {j0.get('uptime')} -> {j1.get('uptime')}"))
    res.append(("internal RAM low-water mark", s1.get("heap_int_min", 0) >= HEAP_MIN_PASS,
                f"{s1.get('heap_int_min', 0)/1024:.1f} KB (limit {HEAP_MIN_PASS/1024:.0f})"))
    res.append(("no audio overruns added", s1.get("audio_overruns", 0) <= s0.get("audio_overruns", 0),
                f"{s0.get('audio_overruns')} -> {s1.get('audio_overruns')}"))


def report(res):
    bad = 0
    for name, ok, detail in res:
        log(("PASS" if ok else "FAIL"), name, "-", detail)
        bad += not ok
    log("RESULT:", "FAIL" if bad else "PASS")
    return 1 if bad else 0


def connect(node, n, mode):
    node.req("POST", "/api/connect", {"node": n, "mode": mode})


def drop_all(node, nodes):
    for n in nodes:
        try:
            node.req("POST", "/api/disconnect", {"node": n})
        except Exception:
            pass


# ---------------------------------------------------------------- quality

def quality(a):
    modes = parse_links(a.link, "M")
    node = Node(a.host, a.password)
    atexit.register(drop_all, node, list(modes))
    m0, j0 = link_map(node)
    log("start: uptime", j0.get("uptime"), "links already up:", sorted(m0))
    for n, m in modes.items():
        connect(node, n, m)
    st = {n: dict(down_since=None, drops=[], redials=0, up_state=False, last=None, rtt=[], jit=[], jb=[],
                  lost=0, late=0, played=0, tot_up=0.0, samples=0, rec=[]) for n in modes}
    flap_t = {n: time.time() + a.flap_every for n in a.flap}
    flap_wait = {}                                         # node -> time we redialed after a flap
    end = time.time() + a.minutes * 60
    last_redial = {}
    while time.time() < end:
        t = time.time()
        try:
            lm, j = link_map(node)
        except Exception as e:
            log("status failed:", type(e).__name__)
            time.sleep(1)
            continue
        for n, m in modes.items():
            s, l = st[n], lm.get(n)
            up = bool(l and l["state"] == "up")
            s["samples"] += 1
            if up:
                s["tot_up"] += 1
                s["rtt"].append(l["rtt"]); s["jit"].append(l["jit"]); s["jb"].append(l["jb_ms"])
                cur = (l["lost"], l["late"], l["played"])
                p = s["last"]
                if p and all(c >= q for c, q in zip(cur, p)):          # counters restart on a new call: skip that delta
                    s["lost"] += cur[0] - p[0]; s["late"] += cur[1] - p[1]; s["played"] += cur[2] - p[2]
                s["last"] = cur
                if s["down_since"] is not None:
                    d = t - s["down_since"]
                    s["drops"].append(d)
                    log(f"link {n} back up after {d:.0f} s down")
                    if n in flap_wait:
                        s["rec"].append(t - flap_wait.pop(n))
                    s["down_since"] = None
                s["up_state"] = True
            else:
                s["last"] = None
                if s["down_since"] is None and (s["up_state"] or n in flap_wait):
                    s["down_since"] = t
                    log(f"link {n} DOWN ({l['state'] if l else 'gone'})")
                # a link that left the table, or sat down for 10 s: dial it again (the node does not redial non-permanent links)
                if (l is None or l["state"] in ("free", "closing")) and t - last_redial.get(n, 0) > 10:
                    if s["down_since"] is None:
                        s["down_since"] = t
                    last_redial[n] = t
                    s["redials"] += 1
                    connect(node, n, m)
        for n in a.flap:
            if t >= flap_t[n] and st[n]["up_state"] and n not in flap_wait:
                log(f"flap {n}: hang up and redial")
                node.req("POST", "/api/disconnect", {"node": n})
                time.sleep(2)
                connect(node, n, modes[n])
                flap_wait[n] = time.time()
                st[n]["down_since"] = time.time()
                flap_t[n] = t + a.flap_every
        time.sleep(1)

    _, j1 = link_map(node)
    res = []
    node_ok(j0, j1, res)
    log("")
    log(f"{'link':>8} {'up%':>5} {'drops':>5} {'longest':>7} {'redial':>6} {'rtt p50/p95/max':>16} {'jit p95/max':>12} "
        f"{'jbuf ms':>9} {'heard':>7} {'lost%':>6} {'late%':>6}")
    for n, s in st.items():
        heard = s["played"]
        tot = heard + s["lost"]
        log(f"{n:>8} {100*s['tot_up']/max(s['samples'],1):5.1f} {len(s['drops']):5d} {max(s['drops'], default=0):6.0f}s {s['redials']:6d} "
            f"{pct(s['rtt'],.5):5.0f}/{pct(s['rtt'],.95):4.0f}/{max(s['rtt'], default=0):4.0f} "
            f"{pct(s['jit'],.95):5.0f}/{max(s['jit'], default=0):4.0f} "
            f"{min(s['jb'], default=0):3.0f}-{max(s['jb'], default=0):3.0f} {heard:7d} "
            f"{100*s['lost']/tot if tot else 0:6.2f} {100*s['late']/max(heard,1):6.2f}")
        if heard < 50:
            log(f"         ({n}: under 50 frames heard, so lost/late/jitter say little; rtt and drops still count)")
        if n in a.flap and s["rec"]:
            log(f"         flap recovery {n}: median {statistics.median(s['rec']):.1f} s, worst {max(s['rec']):.1f} s")
        res.append((f"{n} is up at the end", bool(link_map(node)[0].get(n, {}).get("state") == "up"), "ends with a live link"))
    for n in a.flap:
        res.append((f"flap {n} always recovered", len(st[n]["rec"]) > 0 and n not in flap_wait,
                    f"{len(st[n]['rec'])} recoveries"))
    drop_all(node, list(modes))
    time.sleep(10)
    f_end = (node.status() or {}).get("sys", {}).get("heap_int", 0)
    f_start = sys_of(j0).get("heap_int", 0)
    res.append(("memory back after links dropped", f_start - f_end <= RECOVER_MAX,
                f"{f_start/1024:.1f} -> {f_end/1024:.1f} KB"))
    return report(res)


# ---------------------------------------------------------------- maxlinks

def maxlinks(a):
    modes = parse_links(a.link, "M")
    nodes = list(modes)
    node = Node(a.host, a.password)
    atexit.register(drop_all, node, nodes)
    s, body, _ = node.req("GET", "/api/config")
    import json
    limit = json.loads(body).get("max_links") if s == 200 else None
    if limit is None:
        sys.exit("could not read max_links from /api/config")
    m0, j0 = link_map(node)
    free0 = sys_of(j0).get("heap_int", 0)
    log(f"max_links = {limit}; {len(nodes)} nodes given; {len(m0)} links already up; internal free {free0/1024:.1f} KB")
    if len(nodes) <= limit:
        log(f"WARNING: only {len(nodes)} nodes for a limit of {limit}: the refusal check is skipped. "
            f"Give {limit + 1} or more, or lower max_links.")
    res, rows = [], []
    room = max(limit - len(m0), 0)
    wanted = nodes[:room]
    ups = lambda: sum(l["state"] == "up" for l in link_map(node)[0].values())
    for n in wanted:
        connect(node, n, modes[n])
        t0 = time.time()
        while time.time() - t0 < 30:
            lm, j = link_map(node)
            if lm.get(n, {}).get("state") == "up":
                break
            time.sleep(1)
        else:
            res.append((f"{n} came up", False, "not up after 30 s"))
            continue
        time.sleep(3)
        t1 = time.time()
        _, j = link_map(node)
        rows.append((n, sys_of(j).get("heap_int", 0), sys_of(j).get("heap_int_largest", 0), time.time() - t1, ups()))
        log(f"up {rows[-1][4]:2d}/{limit}: +{n} internal free {rows[-1][1]/1024:.1f} KB, largest {rows[-1][2]/1024:.1f} KB, "
            f"status {rows[-1][3]*1000:.0f} ms")
    res.append((f"reached {len(m0) + len(wanted)} links", ups() == len(m0) + len(wanted), f"{ups()} up"))
    if len(nodes) > room:
        extra = nodes[room]
        before = {k: v["up_s"] for k, v in link_map(node)[0].items() if v["state"] == "up"}
        connect(node, extra, modes[extra])
        time.sleep(5)
        lm, j = link_map(node)
        msgs = [e["msg"] for e in j.get("events", []) if e["node"] == extra]
        res.append((f"link {extra} over the limit is refused", extra not in lm or lm[extra]["state"] != "up",
                    f"events: {msgs[:2]}"))
        res.append(("refusal says why", any("limit" in m or "no free link" in m for m in msgs), str(msgs[:1])))
        res.append(("existing links undisturbed", all(k in lm and lm[k]["state"] == "up" and lm[k]["up_s"] >= v for k, v in before.items()),
                    f"{len(before)} links kept"))
        if extra in lm:
            node.req("POST", "/api/disconnect", {"node": extra})
    if a.hold > 0:
        log(f"holding {ups()} links for {a.hold:g} min with 2 HTTP clients")
        http = Stats()
        ts = hammer(node, a.hold * 60, 2, http)
        low, drops = [], 0
        end = time.time() + a.hold * 60
        up_n = ups()
        while time.time() < end:
            time.sleep(5)
            try:
                lm, j = link_map(node)
                low.append(sys_of(j).get("heap_int", 0))
                now = sum(l["state"] == "up" for l in lm.values())
                if now < up_n:
                    drops += 1
                    log(f"links up fell to {now}")
                up_n = now
            except Exception as e:
                log("status failed:", type(e).__name__)
        [t.join() for t in ts]
        res.append(("HTTP stayed up under max links", http.fail <= http.ok * 0.01,
                    f"{http.ok} ok, {http.fail} failed, p95 {pct(http.lat, .95)*1000:.0f} ms"))
        res.append(("no link lost during the hold", drops == 0, f"{drops} drops (a far node hanging up counts)"))
        res.append(("free memory steady during the hold", not low or min(low) >= HEAP_MIN_PASS, f"min {min(low or [0])/1024:.1f} KB"))
    _, j1 = link_map(node)
    node_ok(j0, j1, res)
    for n in wanted:
        node.req("POST", "/api/disconnect", {"node": n})
        time.sleep(2)
    time.sleep(15)
    _, j2 = link_map(node)
    f2 = sys_of(j2).get("heap_int", 0)
    res.append(("memory returns after dropping all", free0 - f2 <= RECOVER_MAX, f"{free0/1024:.1f} -> {f2/1024:.1f} KB"))
    per = (rows[0][1] - rows[-1][1]) / max(len(rows) - 1, 1) if len(rows) > 1 else 0
    log(f"internal RAM cost per link, first to last: {per/1024:.2f} KB")
    return report(res)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("test", choices=["quality", "maxlinks"])
    ap.add_argument("--host", required=True)
    ap.add_argument("--password", default=os.environ.get("NODE_PW", ""))
    ap.add_argument("--link", action="append", default=[], help="NODE or NODE:M / NODE:T; repeat")
    ap.add_argument("--minutes", type=float, default=60, help="quality: how long to watch")
    ap.add_argument("--flap", action="append", default=[], help="quality: own node to hang up and redial; repeat")
    ap.add_argument("--flap-every", type=float, default=120, help="quality: seconds between flaps")
    ap.add_argument("--hold", type=float, default=10, help="maxlinks: minutes to hold all links up")
    a = ap.parse_args()
    if not a.password or not a.link:
        sys.exit("--password and at least one --link are required")
    if set(a.flap) - set(n.partition(":")[0] for n in a.link):
        sys.exit("--flap nodes must also be --link nodes")
    sys.exit(quality(a) if a.test == "quality" else maxlinks(a))


if __name__ == "__main__":
    main()
