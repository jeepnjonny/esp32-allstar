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
        host, gw = "n", "g"
        rows = [(100 + i * 5, None if 110 <= 100 + i * 5 <= 160 else 3.0, 2.0) for i in range(20)]
    samples = [dict(t=100 + i * 2, host="n", ok=not (110 <= 100 + i * 2 <= 160), rssi=-67) for i in range(40)]
    netwatch.report(out.append, P, samples, "n")
    text = "\n".join(out)
    assert "gateway 2.0" not in text and "g " in text
    assert "outage" in text and "node ping 0/" in text and "gateway ping" in text, text
    assert "RSSI -67 to -67" in text, text


for name, fn in list(globals().items()):
    if name.startswith("test_"):
        fn()
        print("  ok", name)
print("RESULT: PASS")
