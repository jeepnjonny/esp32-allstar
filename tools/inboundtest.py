#!/usr/bin/env python3
"""Inbound IAX2 test for a running AllStar node: can it refuse bad callers, log a
phone in with MD5, stop a password guesser at 5 tries (on calls and on phone
registrations), keep its password to itself, and survive a flood of bogus NEW frames?

  python tools/inboundtest.py --host 10.80.211.251 --password ADMINPW
  python tools/inboundtest.py --host 10.80.211.251 --password ADMINPW \
      --phone-user bob --phone-pass secret

The web login is only for the health checks (uptime, reset reason, links). The
phone account must already exist in the node's settings; without --phone-user the
login phase, the password-leak phase and the password limit phases are skipped and
named as skipped.

The wrong-password phase locks this computer's address for 5 minutes, on the web
login too, so it runs last. The flood fills inbound link slots for 15 s each and
can knock real links off, so the script refuses to run while the node has links
up unless you give --allow-links. Needs UDP port 4569 open to the node.

Everything is printed: the answer to each call (ACCEPT, REJECT with the node's own
cause text, AUTHREQ with its challenge), the counts from the flood, and whether
the node stayed up. Exits 1 if a check fails.
"""
import argparse, hashlib, os, random, socket, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from loadtest import Node, log                      # web login, status, and a timestamped print


# ---- IAX2 wire format (RFC 5456, as in main/iax2_proto.c) -------------------
IAX_PORT = 4569
FT_IAX = 6
NEW, PING, PONG, ACK, HANGUP, REJECT, ACCEPT, AUTHREQ, AUTHREP = 1, 2, 3, 4, 5, 6, 7, 8, 9
REGREQ, REGAUTH, REGACK, REGREJ = 0x0D, 0x0E, 0x0F, 0x10
CALLTOKEN = 0x28
SUBNAME = {NEW: "NEW", PING: "PING", PONG: "PONG", ACK: "ACK", HANGUP: "HANGUP", REJECT: "REJECT",
           ACCEPT: "ACCEPT", AUTHREQ: "AUTHREQ", AUTHREP: "AUTHREP", CALLTOKEN: "CALLTOKEN",
           REGREQ: "REGREQ", REGAUTH: "REGAUTH", REGACK: "REGACK", REGREJ: "REGREJ"}

IE_CALLED, IE_CALLING, IE_NAME, IE_USER, IE_PASSWORD = 1, 2, 4, 6, 7
IE_CAP, IE_FMT, IE_VER, IE_AUTHMETHODS, IE_CHALLENGE, IE_MD5 = 8, 9, 11, 14, 15, 16
IE_CAUSE, IE_CAUSECODE, IE_CALLTOKEN = 22, 42, 54
FMT_GSM, FMT_ULAW = 2, 4


def ie_str(t, s):
    b = s.encode() if isinstance(s, str) else s
    return bytes([t, len(b)]) + b


def ie_u16(t, v):
    return bytes([t, 2]) + v.to_bytes(2, "big")


def ie_u32(t, v):
    return bytes([t, 4]) + v.to_bytes(4, "big")


def build_full(scall, dcall, ts, oseq, iseq, subclass, payload=b"", ftype=FT_IAX):
    b = bytearray(12)
    b[0] = 0x80 | ((scall >> 8) & 0x7F)
    b[1] = scall & 0xFF
    b[2] = (dcall >> 8) & 0x7F
    b[3] = dcall & 0xFF
    b[4:8] = (ts & 0xFFFFFFFF).to_bytes(4, "big")
    b[8] = oseq & 0xFF
    b[9] = iseq & 0xFF
    b[10] = ftype
    b[11] = subclass & 0xFF              # our subclasses are all below 0x80
    return bytes(b) + payload


def parse(data):
    """Header of a full frame, or None. Subclass 0x80+i is decoded to the bit value."""
    if len(data) < 12 or not data[0] & 0x80:
        return None
    sub = data[11]
    if sub & 0x80:
        sh = sub & 0x7F
        sub = 1 << sh if sh < 32 else 0
    return dict(scall=((data[0] & 0x7F) << 8) | data[1],
                dcall=((data[2] & 0x7F) << 8) | data[3],
                ts=int.from_bytes(data[4:8], "big"),
                oseq=data[8], iseq=data[9], type=data[10], sub=sub, payload=data[12:])


def parse_ies(p):
    out, i = {}, 0
    while i + 2 <= len(p):
        t, n = p[i], p[i + 1]
        if i + 2 + n > len(p):
            break
        out[t] = p[i + 2:i + 2 + n]
        i += 2 + n
    return out


def md5_hex(challenge, password):
    return hashlib.md5(challenge + password.encode()).hexdigest()


class Dial:
    """One inbound call: our socket, our call number, and the sequence state."""

    def __init__(self, host, port=IAX_PORT, timeout=5):
        self.host, self.port, self.timeout = host, port, timeout
        self.s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.s.settimeout(timeout)
        self.call = random.randint(0x100, 0x7FFF)
        self.peer, self.oseq, self.iseq, self.ts = 0, 0, 1, random.randint(0, 0xFFFF)

    def close(self):
        try:
            self.s.close()
        except OSError:
            pass

    def send(self, sub, payload=b"", consumes=True):
        self.s.sendto(build_full(self.call, self.peer, self.ts, self.oseq, self.iseq, sub, payload),
                      (self.host, self.port))
        self.ts = (self.ts + 20) & 0xFFFFFFFF
        if consumes:
            self.oseq = (self.oseq + 1) & 0xFF

    def send_new(self, called, calling="", user="", name="", cap=FMT_ULAW, fmt=FMT_ULAW, token=b""):
        p = ie_str(IE_CALLED, called)
        if calling:
            p += ie_str(IE_CALLING, calling)
        if name:
            p += ie_str(IE_NAME, name)
        if user:
            p += ie_str(IE_USER, user)
        p += ie_u32(IE_CAP, cap) + ie_u32(IE_FMT, fmt) + ie_u16(IE_VER, 2)
        p += ie_str(IE_CALLTOKEN, token)      # empty on the first try: that asks the node for one
        self.send(NEW, p)

    def recv(self, timeout=None):
        end = time.time() + (self.timeout if timeout is None else timeout)
        while time.time() < end:
            self.s.settimeout(max(0.05, end - time.time()))
            try:
                data, _ = self.s.recvfrom(4096)
            except socket.timeout:
                return None
            f = parse(data)
            if not f or f["dcall"] != self.call:
                continue
            self.peer = f["scall"]
            self.iseq = (f["oseq"] + 1) & 0xFF
            if f["sub"] == ACK:
                continue
            return f
        return None

    def hangup(self):
        try:
            self.send(HANGUP, ie_str(IE_CAUSE, "test done") + bytes([IE_CAUSECODE, 1, 16]))  # normal clearing
        except OSError:
            pass


def answer_text(f):
    if f is None:
        return "no answer in 5 s"
    ies = parse_ies(f["payload"])
    bits = []
    if IE_CAUSE in ies:
        bits.append(ies[IE_CAUSE].decode(errors="replace"))
    if IE_CHALLENGE in ies:
        bits.append("challenge " + ies[IE_CHALLENGE].decode(errors="replace"))
    if IE_AUTHMETHODS in ies:
        bits.append("authmethods 0x%x" % int.from_bytes(ies[IE_AUTHMETHODS], "big"))
    name = SUBNAME.get(f["sub"], "subclass %d" % f["sub"])
    return name + (": " + ", ".join(bits) if bits else "")


def start_new(d, called, calling="", user="", name="", cap=FMT_ULAW, fmt=FMT_ULAW):
    """Send NEW; if the node asks for a call token, send it again with the token."""
    d.send_new(called, calling, user, name, cap, fmt)
    f = d.recv()
    if f and f["sub"] == CALLTOKEN:
        tok = parse_ies(f["payload"]).get(IE_CALLTOKEN, b"")
        log("  the node asked for a call token; sending NEW again with it")
        d.oseq, d.ts = 0, (d.ts + 20) & 0xFFFFFFFF
        d.send_new(called, calling, user, name, cap, fmt, token=tok)
        f = d.recv()
    return f


def status_now(node):
    if node is None:
        return None
    try:
        return node.status()
    except OSError:
        return None


def links_json(st):
    return (st or {}).get("links", []) or []


def find_link(st, who):
    for l in links_json(st):
        if l.get("node") == who:
            return l
    return None


def try_dial(host, port, called, **kw):
    d = Dial(host, port)
    f = start_new(d, called, **kw)
    return f, d


def node_alive(host, port, timeout=3):
    """Any answer to a bogus call proves the node runs, even when the password phase blocks the web login."""
    try:
        d = Dial(host, port, timeout)
        d.send_new("1", calling="999999")
        f = d.recv(timeout)
        d.close()
        return f is not None
    except OSError:
        return False


def phase_refused(host, port, called, expect, **kw):
    """One bad call: the node must answer REJECT with the expected words in the cause."""
    f, d = try_dial(host, port, called, **kw)
    txt = answer_text(f)
    if f and f["sub"] in (ACCEPT, AUTHREQ):
        d.hangup()
    d.close()
    ok = f is not None and f["sub"] == REJECT and expect in txt.lower()
    return ("PASS" if ok else "FAIL", txt)


def phase_phone_login(host, port, called, user, password, node, name):
    """NEW with a phone user, MD5 answer to the challenge, then ACCEPT and a hangup."""
    d = Dial(host, port)
    f = start_new(d, called, user=user, name=name)
    if f is None:
        d.close()
        return ("FAIL", "no answer to NEW")
    if f["sub"] != AUTHREQ:
        txt = answer_text(f)
        if f["sub"] in (ACCEPT,):
            d.hangup()
        d.close()
        return ("FAIL", "expected AUTHREQ, got " + txt)
    ch = parse_ies(f["payload"]).get(IE_CHALLENGE, b"")
    if not ch:
        d.hangup()
        d.close()
        return ("FAIL", "AUTHREQ had no challenge")
    d.send(AUTHREP, ie_str(IE_MD5, md5_hex(ch, password)))
    f = d.recv()
    if f is None or f["sub"] != ACCEPT:
        txt = answer_text(f)
        d.close()
        return ("FAIL", "challenge %s, then %s" % (ch.decode(errors="replace"), txt))
    # the link must show in the node's own list while the call is up
    seen = False
    for _ in range(10):
        st = status_now(node)
        if st is not None and find_link(st, user):
            seen = True
            break
        time.sleep(0.5)
    d.hangup()
    gone = False
    for _ in range(10):
        st = status_now(node)
        if st is not None and not find_link(st, user):
            gone = True
            break
        time.sleep(0.5)
    d.close()
    ok = seen and gone
    return ("PASS" if ok else "FAIL",
            "challenge %s, then ACCEPT; link listed %s, cleared after hangup %s"
            % (ch.decode(errors="replace"), seen, gone))


def wrong_once(host, port, called, user, password):
    """One NEW + AUTHREP with a wrong MD5. Returns the node's answer."""
    d = Dial(host, port)
    try:
        f = start_new(d, called, user=user)
        if f is None or f["sub"] != AUTHREQ:
            return answer_text(f)
        ch = parse_ies(f["payload"]).get(IE_CHALLENGE, b"")
        d.send(AUTHREP, ie_str(IE_MD5, md5_hex(ch, password)))
        return answer_text(d.recv())
    finally:
        d.close()


def phase_wrong_password(host, port, called, user, password):
    """5 wrong passwords must be refused, and the 6th try must be blocked before the challenge."""
    refused = []
    for _ in range(5):
        refused.append(wrong_once(host, port, called, user, "not-the-password"))
        time.sleep(0.3)
    # the right password now: the node must refuse at NEW, without a challenge
    d = Dial(host, port)
    f = start_new(d, called, user=user)
    last = answer_text(f)
    if f and f["sub"] in (ACCEPT, AUTHREQ):
        d.hangup()
    d.close()
    # UDP can lose one answer. The final block still proves the node counted all 5 failures,
    # so a single missing answer is noted, not failed; any other answer text still fails.
    hits = [r for r in refused if "authentication failed" in r.lower()]
    lost = [r for r in refused if "no answer" in r.lower()]
    ok = (len(hits) >= 4 and len(hits) + len(lost) == 5 and "too many" in last.lower())
    return ("PASS" if ok else "FAIL",
            "5 wrong -> %s%s; then the right password -> %s"
            % (refused, " (1 answer lost, the limit still counted it)" if lost else "", last))


def phase_no_password_leak(host, port, called, user):
    """A caller must not be able to make the node answer an AUTHREQ with its own password.

    The node's password (the AllStarLink registration password) is only for calls the node places.
    Here the caller sends AUTHREQ itself, asking for plain text, on a call that waits for a login.
    Any AUTHREP back is a leak.
    """
    d = Dial(host, port)
    try:
        f = start_new(d, called, user=user)
        if f is None or f["sub"] != AUTHREQ:
            return ("FAIL", "expected AUTHREQ to start the call, got " + answer_text(f))
        d.send(AUTHREQ, ie_u16(IE_AUTHMETHODS, 1) + ie_str(IE_CHALLENGE, "123456789"))   # 1 = plain text
        f = d.recv(2)
        got = None if f is None else answer_text(f)
        leaked = f is not None and f["sub"] == AUTHREP
        d.hangup()
        return ("FAIL" if leaked else "PASS",
                "the node answered AUTHREQ with AUTHREP (password in the answer: %s)"
                % (IE_PASSWORD in parse_ies(f["payload"])) if leaked else "no AUTHREP (%s)" % (got or "silence"))
    finally:
        d.close()


def reg_answer(host, port, user, md5=None):
    """REGREQ with a call token (and a made-up MD5 answer when given). Returns the node's answer."""
    d = Dial(host, port)
    try:
        def send(tok):
            p = ie_str(IE_USER, user) + ie_str(IE_CALLTOKEN, tok)
            if md5:
                p += ie_str(IE_MD5, md5)
            d.send(REGREQ, p)
        send(b"")
        f = d.recv()
        if f and f["sub"] == CALLTOKEN:
            d.oseq, d.ts = 0, (d.ts + 20) & 0xFFFFFFFF
            send(parse_ies(f["payload"]).get(IE_CALLTOKEN, b""))
            f = d.recv()
        return f
    finally:
        d.close()


def phase_registration_locked(host, port, user):
    """Run after the wrong-password phase, while this address is locked. The lock must also stop the
    second step of a registration (the one that carries the MD5 answer), not just the first."""
    f = reg_answer(host, port, user, md5="0" * 32)
    txt = answer_text(f)
    ok = f is not None and f["sub"] == REGREJ and "too many" in txt.lower()
    return ("PASS" if ok else "FAIL", "locked address, REGREQ with an MD5 answer -> " + txt)


def drain(s, answers):
    while True:
        try:
            data, _ = s.recvfrom(4096)
        except (BlockingIOError, socket.timeout):
            return
        except OSError:
            return
        f = parse(data)
        if f:
            k = SUBNAME.get(f["sub"], "subclass %d" % f["sub"])
            answers[k] = answers.get(k, 0) + 1


def phase_flood(host, port, called, count, rate):
    """Send bogus NEW frames of several shapes. Count the answers; the health check is outside."""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setblocking(False)
    rnd = random.Random(int(time.time()))
    answers, sent = {}, 0
    for i in range(count):
        shape, callno = i % 7, rnd.randint(1, 0x7FFF)
        if shape == 0:                       # NEW, calling number that is not registered
            p = ie_str(IE_CALLED, called) + ie_str(IE_CALLING, str(rnd.randint(1000, 999999)))
            pkt = build_full(callno, 0, i, 0, 0, NEW, p)
        elif shape == 1:                     # NEW, phone user that does not exist
            p = ie_str(IE_CALLED, called) + ie_str(IE_USER, "flood%d" % rnd.randint(1, 999999))
            pkt = build_full(callno, 0, i, 0, 0, NEW, p)
        elif shape == 2:                     # cut short inside the header
            pkt = os.urandom(rnd.randint(0, 11))
        elif shape == 3:                     # NEW with a junk payload
            pkt = build_full(callno, 0, i, 0, 0, NEW, os.urandom(rnd.randint(1, 200)))
        elif shape == 4:                     # NEW with an IE length past the end
            pkt = build_full(callno, 0, i, 0, 0, NEW, bytes([IE_CALLED, 0xFF]) + os.urandom(4))
        elif shape == 5:                     # NEW that is far too large
            pkt = build_full(callno, 0, i, 0, 0, NEW, os.urandom(1200))
        else:                                # random type and subclass
            pkt = build_full(callno, 0, i, rnd.randint(0, 255), rnd.randint(0, 255),
                             rnd.randint(0, 255), os.urandom(8))
        try:
            s.sendto(pkt, (host, port))
            sent += 1
        except OSError:
            pass
        drain(s, answers)
        time.sleep(max(1.0 / rate - 0.0005, 0))
    end = time.time() + 3
    while time.time() < end:                 # answers still arriving
        drain(s, answers)
        time.sleep(0.05)
    s.close()
    return sent, answers


def wait_links_back(node, base, secs=30):
    end = time.time() + secs
    n = base
    while time.time() < end:
        st = status_now(node)
        if st is not None:
            n = len(links_json(st))
            if n <= base:
                return True, n
        time.sleep(2)
    return False, n


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", required=True)
    ap.add_argument("--password", default=os.environ.get("NODE_PW", ""), help="web admin password, for the health checks")
    ap.add_argument("--port", type=int, default=IAX_PORT)
    ap.add_argument("--node", help="this node's number (else read from /api/status)")
    ap.add_argument("--phone-user", help="a phone account in the node's settings")
    ap.add_argument("--phone-pass", help="that account's password")
    ap.add_argument("--phone-name", default="Test phone", help="caller name to send")
    ap.add_argument("--flood", type=int, default=300, help="bogus NEW packets (default 300)")
    ap.add_argument("--flood-rate", type=float, default=200.0, help="packets per second (default 200)")
    ap.add_argument("--no-flood", action="store_true")
    ap.add_argument("--allow-links", action="store_true", help="run even while the node has links up (the flood can knock them off)")
    a = ap.parse_args()

    if a.phone_user and not a.phone_pass:
        sys.exit("--phone-user needs --phone-pass")
    node = Node(a.host, a.password) if a.password else None
    st0 = status_now(node)
    if node and st0 is None:
        sys.exit("no status from the node: check --password and the address")
    called = a.node or (st0 or {}).get("node", "")
    if not called:
        sys.exit("need --node (or --password, to read the node number)")
    up0 = (st0 or {}).get("uptime", 0)
    rr0 = ((st0 or {}).get("sys") or {}).get("reset_reason", "")
    base_links = len(links_json(st0))
    log("node %s, uptime %ss, reset '%s', %d link(s) up" % (called, up0, rr0, base_links))
    if base_links and not a.allow_links:
        sys.exit("the node has %d link(s) up; the flood can knock them off. Stop the soak, or add --allow-links"
                 % base_links)
    if a.phone_user:
        log("note: the wrong-password phase will block %s for 5 minutes, web login too" % a.host)
    else:
        log("note: no --phone-user, so the MD5 login and the 5-try limit cannot be tested")

    checks = []

    def check(name, state, detail):
        checks.append(state)
        log("%s %s: %s" % (state, name, detail))

    def go(name, fn):
        try:
            state, detail = fn()
        except Exception as e:                  # a dead node must give a verdict, not a traceback
            state, detail = "FAIL", "%s: %s" % (type(e).__name__, e)
        check(name, state, detail)

    go("unknown caller is refused",
       lambda: phase_refused(a.host, a.port, called, "regist", calling="999999"))
    go("wrong node number is refused",
       lambda: phase_refused(a.host, a.port, "1", "no such node", calling="999999"))
    go("call with no caller number is refused", lambda: phase_refused(a.host, a.port, called, "calling"))
    go("call with an unsupported codec is refused",
       lambda: phase_refused(a.host, a.port, called, "codec", calling="999999", cap=FMT_GSM, fmt=FMT_GSM))

    if a.phone_user:
        go("phone logs in with MD5",
           lambda: phase_phone_login(a.host, a.port, called, a.phone_user, a.phone_pass, node, a.phone_name))
        go("a caller cannot make the node send its password",
           lambda: phase_no_password_leak(a.host, a.port, called, a.phone_user))
    else:
        log("SKIP phone logs in with MD5: needs --phone-user and --phone-pass")
        log("SKIP a caller cannot make the node send its password: needs --phone-user and --phone-pass")

    if not a.no_flood:
        a.flood_rate = max(a.flood_rate, 1.0)
        log("flood: %d bogus packets at about %g/s" % (a.flood, a.flood_rate))
        sent, answers = phase_flood(a.host, a.port, called, a.flood, a.flood_rate)
        log("flood: sent %d, answers %s" % (sent, answers or "none"))
        if node is None:
            log("note: no web login, so the flood's effect on uptime and links is not checked")
        else:
            st = status_now(node)
            check("node answers after the flood", "PASS" if st is not None else "FAIL",
                  "no status" if st is None else "uptime %ss, reset '%s'"
                  % (st.get("uptime"), (st.get("sys") or {}).get("reset_reason", "")))
            back, n = wait_links_back(node, base_links)
            check("links back to %d after the flood" % base_links, "PASS" if back else "FAIL",
                  "%d link(s) listed" % n)

    if a.phone_user:
        go("5 wrong passwords then the limit",
           lambda: phase_wrong_password(a.host, a.port, called, a.phone_user, a.phone_pass))
        go("the limit also stops a phone registration",
           lambda: phase_registration_locked(a.host, a.port, a.phone_user))
    else:
        log("SKIP 5 wrong passwords then the limit: needs --phone-user and --phone-pass")
        log("SKIP the limit also stops a phone registration: needs --phone-user and --phone-pass")

    st = status_now(node)
    if node is not None:
        up = (st or {}).get("uptime", 0)
        rr = ((st or {}).get("sys") or {}).get("reset_reason", "")
        if st is None and a.phone_user and node_alive(a.host, a.port):
            # the password phase locked this address, so a new web login cannot work
            check("node stayed up", "WARN", "the web login is blocked by the password phase; the node still answers IAX")
        else:
            check("node stayed up", "PASS" if st is not None and up >= up0 and rr == rr0 else "FAIL",
                  "uptime %ss, reset '%s' (was %ss, '%s')" % (up, rr, up0, rr0))
    print("\nRESULT:", "FAIL" if "FAIL" in checks else "PASS")
    sys.exit(1 if "FAIL" in checks else 0)


if __name__ == "__main__":
    main()
