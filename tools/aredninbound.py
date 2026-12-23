#!/usr/bin/env python3
"""Watch inbound IAX2 links on a node in AREDN mesh mode while other nodes on
the mesh dial in by hand. Checks that each expected node is accepted from the
address in Static peers, holds the link, hangs up cleanly, and leaves the node
healthy.

  NODE_PW=... python tools/aredninbound.py --host 10.80.211.10 \
      --expect 634930:10.80.211.251 --expect 4932:10.51.0.22 --timeout 180

Start the script, then tell the operator at each --expect node to dial this
node (DTMF *3 <this node> or from its web page). When all the links are up,
tell them to hang up (*1 <this node> or *806). The script ends when every
expected node has been seen up and then gone, or at --timeout.

--expect-reject NODE[:IP] checks the node log for a refused call from that
node or address (for example a mesh node that is not in Static peers). Make
that call by hand during the run.

Without --password the script reads the public status page only, and the
preflight and log checks are skipped. Exits 1 if a check fails and prints one
RESULT line. See docs/testruns/AREDN-INBOUND.md for the test plan.
"""
import argparse, os, socket, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from loadtest import Node, log                      # web login, status, timestamped print

REJECT_WORDS = ("reject", "refused", "blocked", "no free link", "too many links")


def parse_pair(text):
    node, _, ip = text.partition(":")
    return node.strip(), ip.strip()


def resolve(host):
    try:
        return socket.gethostbyname(host)
    except OSError:
        return ""


def link_of(st, node):
    for l in (st or {}).get("links", []) or []:
        if l.get("node") == node:
            return l
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", required=True)
    ap.add_argument("--password", default=os.environ.get("NODE_PW", ""), help="web admin password")
    ap.add_argument("--expect", action="append", default=[], metavar="NODE[:IP]",
                    help="node number expected to dial in, with its mesh IP if you want it checked")
    ap.add_argument("--expect-reject", action="append", default=[], metavar="NODE[:IP]",
                    help="node or address whose call must be refused in the node log")
    ap.add_argument("--timeout", type=float, default=180, help="seconds to wait for all calls (default 180)")
    ap.add_argument("--interval", type=float, default=1.0, help="status poll interval (default 1 s)")
    ap.add_argument("--wait", type=float, default=15, help="seconds to keep watching after all links are down (default 15)")
    a = ap.parse_args()

    if not a.expect:
        sys.exit("give at least one --expect NODE[:IP]")
    expect = {parse_pair(x)[0]: parse_pair(x)[1] for x in a.expect}
    reject = [parse_pair(x) for x in a.expect_reject]

    def safe_status():
        try:
            return node.status()
        except (OSError, ValueError):
            return None

    node = Node(a.host, a.password) if a.password else None
    st0 = safe_status() if node else None
    if node and st0 is None:
        sys.exit("no status from the node: check --password and the address")
    called = (st0 or {}).get("node", "")
    up0 = (st0 or {}).get("uptime", 0)
    rr0 = ((st0 or {}).get("sys") or {}).get("reset_reason", "")
    log("node %s at %s, uptime %ss, reset '%s'" % (called or "?", a.host, up0, rr0))
    log("have each remote node dial %s (DTMF *3 %s, or from its web page); then hang up (*1 %s or *806)"
        % (called or "this node", called or "NUMBER", called or "NUMBER"))

    checks = []

    def check(name, state, detail):
        checks.append(state)
        log("%s %s: %s" % (state, name, detail))

    # ---- preflight: is this node ready to take inbound calls on the mesh? ----
    if node is None:
        log("note: no --password, so settings, logs and health are not checked")
    else:
        cfg = None
        s, b, _ = node.req("GET", "/api/config")
        if s == 200:
            import json
            cfg = json.loads(b)
        mode = ((st0 or {}).get("net") or {}).get("mode", "?")
        check("network mode is AREDN mesh", "PASS" if mode == "aredn" else "FAIL",
              "mode '%s' (set Settings > Network > Network mode)" % mode)
        ctl = (st0 or {}).get("ctl") or {}
        blocked = ctl.get("no_incoming") or ctl.get("tx_disabled")
        check("node accepts inbound links", "PASS" if not blocked else "FAIL",
              "no_incoming=%s, tx_disabled=%s (*950 accepts, *902 turns the transmitter on)"
              % (ctl.get("no_incoming"), ctl.get("tx_disabled")))
        max_links = (cfg or {}).get("max_links", 0)
        check("maximum links fits the test", "PASS" if max_links >= len(expect) else "FAIL",
              "%d link slot(s) allowed, %d node(s) expected" % (max_links, len(expect)))
        check("call tokens are required", "WARN" if cfg and not cfg.get("require_token") else "PASS",
              "Require IAX2 call tokens on inbound calls is off" if cfg and not cfg.get("require_token")
              else "on")
        net = (st0 or {}).get("net") or {}
        wifi_ip = net.get("wifi_ip", "")
        if wifi_ip:
            prefix = ".".join(wifi_ip.split(".")[:3]) + "."
            off = [ip for ip in expect.values() if ip and not ip.startswith(prefix)]
            if off:
                check("node reaches the other mesh subnets", "WARN",
                      "Ethernet (%s) and WiFi (%s) are both up, so traffic to %s goes out the Ethernet gateway, not the mesh; "
                      "unplug Ethernet or set Settings > Network > Connection to WiFi only"
                      % (net.get("ip", "?"), wifi_ip, ", ".join(off)))
        peers = {p.get("node"): p for p in (cfg or {}).get("peers", []) if p.get("node")}
        allow = [x.strip() for x in str((cfg or {}).get("allow_list", "")).split(",") if x.strip()]
        deny = [x.strip() for x in str((cfg or {}).get("deny_list", "")).split(",") if x.strip()]
        for n, ip in expect.items():
            p = peers.get(n)
            if not p:
                check("static peer for %s" % n, "FAIL",
                      "not in Static peers; AREDN mode uses only that table for the inbound address check")
                continue
            got = resolve(p.get("host", ""))
            ok_ip = not ip or got == ip
            state = "PASS" if got and ok_ip else "FAIL"
            detail = "host '%s' resolves to %s" % (p.get("host"), got or "nothing")
            if ip:
                detail += ", expected %s" % ip
            check("static peer for %s" % n, state, detail)
            check("allow list permits %s" % n,
                  "FAIL" if n in deny or (allow and n not in allow) else "PASS",
                  "deny list has it" if n in deny else "not in allow list" if allow and n not in allow
                  else "no allow list" if not allow else "in allow list")
        already = [n for n in expect if link_of(st0, n)]
        if already:
            log("note: %s already linked; the run checks the link that is already up too" % ", ".join(already))

    # ---- watch ----
    t0 = time.monotonic()
    deadline = t0 + a.timeout
    seen_up, up_from = {}, {}
    first_up, down_at = {}, {}
    went_down = {}
    unexpected = {}
    fails, samples, low_heap = 0, 0, None
    up_prev, rr_prev, ovr0 = up0, rr0, ((st0 or {}).get("sys") or {}).get("audio_overruns", 0)
    rebooted, ovr_ok = False, True
    all_down_at, st = None, st0

    while True:
        now = time.monotonic()
        st = safe_status() if node else None
        if st is not None:
            samples += 1
            sy = st.get("sys") or {}
            up = st.get("uptime", 0)
            rr = sy.get("reset_reason", "")
            if (up < up_prev or rr != rr_prev) and not rebooted:
                rebooted = True
                log("FAIL node rebooted or reset reason changed (uptime %s -> %s, reset '%s' -> '%s')"
                    % (up_prev, up, rr_prev, rr))
            up_prev, rr_prev = up, rr
            low_heap = sy.get("heap_int", low_heap) if low_heap is None else min(low_heap, sy.get("heap_int", low_heap))
            if sy.get("audio_overruns", ovr0) != ovr0:
                ovr_ok = False
            cur = {l.get("node"): l for l in st.get("links", []) or []}
            for n in expect:
                l = cur.get(n)
                is_up = bool(l and l.get("dir") == "in" and l.get("state") == "up")
                if is_up and not seen_up.get(n):
                    seen_up[n] = True
                    first_up[n] = now
                    up_from[n] = l.get("ip", "")
                    log("node %s: inbound link UP from %s (t=+%.1f s)" % (n, up_from[n] or "?", now - t0))
                if not is_up and seen_up.get(n) and not went_down.get(n):
                    went_down[n] = True
                    down_at[n] = now
                    log("node %s: link down after %.1f s (t=+%.1f s)"
                        % (n, now - first_up[n], now - t0))
            for n, l in cur.items():
                if l.get("dir") == "in" and l.get("state") == "up" and n not in expect:
                    if n not in unexpected:
                        unexpected[n] = l.get("ip", "")
                        log("note: unexpected inbound link from node %s at %s" % (n, unexpected[n] or "?"))
            if all(went_down.get(n) for n in expect):
                if all_down_at is None:
                    all_down_at = now
                    log("all expected links are down; watching for %.0f s more" % a.wait)
                elif now - all_down_at >= a.wait:
                    break
        else:
            fails += 1
            log("WARN no status answer (sample %d)" % (samples + 1))
            if fails > 5 and node is None:
                break
        if now >= deadline:
            log("timeout after %.0f s" % a.timeout)
            break
        time.sleep(max(0.05, a.interval - (time.monotonic() - now)))

    # ---- verdict on the links ----
    for n, ip in expect.items():
        if not seen_up.get(n):
            l = link_of(st, n)
            check("node %s dialed in" % n, "FAIL",
                  "never seen as an inbound up link%s" % ("" if not l else " (state '%s', dir '%s')"
                                                          % (l.get("state"), l.get("dir"))))
            continue
        ok_ip = not ip or up_from.get(n) == ip
        check("node %s dialed in from its static peer address" % n, "PASS" if ok_ip else "FAIL",
              "source %s%s" % (up_from.get(n) or "?", "" if ok_ip else ", expected %s" % ip))
        check("node %s hung up cleanly" % n, "PASS" if went_down.get(n) else "FAIL",
              "up %.1f s, then gone from the link list" % (down_at[n] - first_up[n])
              if went_down.get(n) else "still linked at the end")
    if unexpected:
        check("no other node dialed in", "WARN", "also saw %s" % ", ".join(
            "%s at %s" % (n, i or "?") for n, i in unexpected.items()))
    if node is not None:
        st_end = safe_status()
        up_end = (st_end or {}).get("uptime", 0)
        rr_end = ((st_end or {}).get("sys") or {}).get("reset_reason", "")
        check("node stayed up", "PASS" if not rebooted and up_end >= up0 and rr_end == rr0 else "FAIL",
              "uptime %ss, reset '%s' (was %ss, '%s')" % (up_end, rr_end, up0, rr0))
        check("node answered every status poll", "PASS" if fails == 0 else "FAIL",
              "%d of %d samples failed" % (fails, samples))
        check("no audio overruns", "PASS" if ovr_ok else "FAIL", "audio_overruns changed from %d" % ovr0)
        if low_heap is not None:
            check("internal RAM above 20 KB", "PASS" if low_heap > 20 * 1024 else "WARN",
                  "low point %.1f KB" % (low_heap / 1024.0))

    # ---- node log ----
    if node is not None:
        try:
            s, b, _ = node.req("GET", "/api/logs")
        except OSError:
            s, b = 0, b""
        text = b.decode(errors="replace") if s == 200 else ""
        lines = [l.strip() for l in text.splitlines() if l.strip()]
        shown = [l for l in lines if any(k in l.lower() for k in
                 ("inbound", "rejected", "address check", "allow/deny", "too many links",
                  "hangup from", "remote hangup", "already linked"))]
        if shown:
            log("log lines from the node (last %d of interest):" % len(shown))
            for l in shown[-40:]:
                log("  " + l)
        else:
            log("note: no inbound or rejection lines in the node log (the ring may have wrapped)")
        for n, ip in reject:
            hit = [l for l in lines if (n in l or (ip and ip in l))
                   and any(w in l.lower() for w in REJECT_WORDS)]
            check("call from %s was refused" % n, "PASS" if hit else "FAIL",
                  hit[-1] if hit else "no rejection line for %s%s in the node log"
                  % (n, " / " + ip if ip else ""))
        for n in expect:
            hit = [l for l in lines if "hangup from %s" % n in l]
            if seen_up.get(n) and went_down.get(n) and not hit:
                log("note: no 'hangup from %s' line in the log; the link still left the list" % n)

    print("\nRESULT:", "FAIL" if "FAIL" in checks else "PASS")
    sys.exit(1 if "FAIL" in checks else 0)


if __name__ == "__main__":
    main()
