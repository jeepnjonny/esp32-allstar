"""Offline checks for netwatch.py: python tools/test_netwatch.py"""
import os, sys, threading, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import netwatch


class FakeSerial:
    rts = False
    dtr = False
    pulses = []

    def __setattr__(self, k, v):
        if k == "rts":
            FakeSerial.pulses.append(v)
        object.__setattr__(self, k, v)


def test_reset_handoff():
    ser, done = FakeSerial(), threading.Event()

    def console():                              # the phase's console reader
        while not done.is_set():
            netwatch.serve_reset(ser)
            time.sleep(0.05)
    threading.Thread(target=console, daemon=True).start()
    assert netwatch.request_reset(), "the console reader should have taken the request"
    done.set()
    assert FakeSerial.pulses == [True, False], FakeSerial.pulses
    assert not os.path.exists(netwatch.RESET_FILE)


def test_reset_with_nobody_listening():
    t0 = time.time()
    netwatch.request_reset.__globals__["time"].sleep = lambda s: None     # do not wait 15 s in a test
    try:
        assert not netwatch.request_reset(), "no reader: the caller must open the port itself"
    finally:
        netwatch.request_reset.__globals__["time"].sleep = time.sleep
    assert not os.path.exists(netwatch.RESET_FILE)


def test_report():
    out = []

    class P:
        hosts, gw = ["n"], "g"
        rows = [(100 + i * 5, [None if 110 <= 100 + i * 5 <= 160 else 3.0], 2.0) for i in range(20)]
    samples = [dict(t=100 + i * 2, host="n", ok=not (110 <= 100 + i * 2 <= 160), rssi=-67) for i in range(40)]
    netwatch.report(out.append, P, samples, "n")
    text = "\n".join(out)
    assert "gateway 2.0" not in text and "g " in text
    assert "outage of n" in text and "ping n 0/" in text and "gateway 11/11" in text, text
    assert "RSSI -67 to -67" in text, text


def two_addresses(eth_down, wifi_down):
    """Status samples every 2 s for 200 s, with one silent stretch per address (start, end) or None."""
    out = []
    for i in range(100):
        t = 1000 + i * 2
        for h, d in (("eth", eth_down), ("wifi", wifi_down)):
            out.append(dict(t=t, host=h, ok=not (d and d[0] <= t <= d[1])))
    return out


def test_one_silent_address_is_the_path():
    s = two_addresses(None, (1050, 1110))
    assert netwatch.path_outages(s, "wifi", ["eth"]) == [(1050, 1112)]
    assert netwatch.path_outages(s, "eth", ["wifi"]) == []


def test_ping_decides_the_wording():
    class P:
        hosts = ["eth", "wifi"]
        rows = [(1000 + i * 5, [2.0, None if i < 10 else 3.0], 1.0) for i in range(20)]
    assert "network path" in netwatch.why_one_address(P, "wifi", [(1000, 1045)])
    assert "cause not known" in netwatch.why_one_address(P, "wifi", [(1060, 1095)])


def test_both_silent_is_not_the_path():
    s = two_addresses((1050, 1110), (1050, 1110))
    assert netwatch.outages(s, "wifi") == [(1050, 1112)]
    assert netwatch.path_outages(s, "wifi", ["eth"]) == []


def test_watchdog_restart_is_not_a_crash():
    s = [dict(t=1000, up=500), dict(t=1100, up=40), dict(t=1200, up=140), dict(t=1300, up=10)]
    assert netwatch.reboots(s, [1055]) == [(1060, True), (1290, False)]


def test_console_wifi():
    w = netwatch.ConsoleWifi()
    for line in ("I (71551740) wifi:state: run -> init (0x0)", "I (4681) wifi:state: auth -> init (0x200)",
                 "I (3679) wifi:state: init -> auth (0xb0)"):
        w.feed(line)
    assert (len(w.drops), len(w.join_fails)) == (1, 1)


for name, fn in list(globals().items()):
    if name.startswith("test_"):
        fn()
        print("  ok", name)
print("RESULT: PASS")
