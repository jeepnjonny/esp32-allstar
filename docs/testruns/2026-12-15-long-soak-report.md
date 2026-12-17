# Long soak, 2026-12-15 14:55 to 2026-12-16 08:00

**Verdict: FAIL**

Firmware on the node: `0.3.0` at the start, `0.3.0` now. Node 10.80.211.251, console COM28.

Reset reason at the start: `restart (settings, update or reboot)`; uptime 79123 s; max_links 6.

Report written 2026-12-16 07:58:29. Runner log: `docs\testruns\2026-12-15-long-soak.log`.

| # | Phase | Window | Result | Log | Console |
|---|---|---|---|---|---|
| 1 | 8-link audio soak, 2 h | 14:55 - 16:56 | PASS | `docs\testruns\2026-12-15-8link-soak-2h.log` | `docs\testruns\2026-12-15-8link-soak-2h-console.log` |
| 2 | 2-link audio, PTT and leak soak until 08:00 | 16:56 - 07:58 | FAIL | `docs\testruns\2026-12-15-2link-audio-ptt-long-soak.log` | `docs\testruns\2026-12-15-2link-audio-ptt-long-soak-console.log` |

## What failed or needs a look

- 2: `07:58:26 FAIL tones transmitted: 720/811 keyed the link to 1997; 727 came back (an echo needs a parrot, so not required)`
- 2: `07:58:27 FAIL reachable on 10.80.211.251: 98.3% of samples`
- 2: `RESULT: FAIL`
- 2: `FAIL: the phase exited 1`
- watchdog: watchdog: rebooted the node at 22:24:32 after 10 min with no answer
- watchdog: watchdog: rebooted the node at 22:52:50 after 10 min with no answer
- watchdog: watchdog: rebooted the node at 23:06:48 after 10 min with no answer

## Key lines

### 1. 8-link audio soak, 2 h

- `14:55:19 PASS 8 links up: 8 of 8 up`
- `16:56:03 PASS no reboot, uptime up: uptime 79162s -> 86373s (+7211s in 7210s of wall time, 0 drops), reset ['restart (settings, update or reboot)']`
- `16:56:03 PASS links stayed up: 8 of 8 at the start, never under 7, weakest steady 1997 100.0 %; reconnecting 55553 up 96.0 % (18 redials)`
- `16:56:03 PASS /api/status answered: 0 missed samples`
- `16:56:03 PASS audio overruns: 0 -> 0`
- `16:56:03 PASS internal RAM: low point 35.2 KB`
- `16:56:03 PASS tones keyed and came back: 118/118 keyed, 118/118 came back with 8 s or more of unbroken audio`
- `16:56:03 PASS audio continuity: shortest unbroken echo 8.7 s in 118 tones (needs 8 s, a pause over 2 s ends a run)`
- `16:56:03 PASS audio loss: 1.0 % lost of 108933 played + 1143 lost (limit 5 %)`
- `16:56:03 PASS console clean: 0 bad lines`
- `16:56:03 PASS settings and links put back: max_links 6 (was 6), links left none`

### 2. 2-link audio, PTT and leak soak until 08:00

- `07:58:26 PASS no reboot: uptime 86380s -> 140517s`
- `07:58:26 PASS internal RAM low-water mark: 34.1 KB (pass >= 8, fail < 4)`
- `07:58:26 PASS largest DMA block: never below 26624 B (needs >= 2048)`
- `07:58:26 PASS leak during soak: +0.2 KB vs level after connecting, trend -0 B/min over the 2nd half`
- `07:58:26 PASS recovery after load: +0.1 KB vs baseline 15-30 s after`
- `07:58:26 PASS links stayed up: all 2 up in 100.0% of 20502 samples; last 2 up; redials: 1997 x1, 634930 x1`
- `07:58:26 FAIL tones transmitted: 720/811 keyed the link to 1997; 727 came back (an echo needs a parrot, so not required)`
- `07:58:26 PASS audio overruns: 0 -> 0`
- `07:58:27 PASS HTTP success: 600292/601704 ok (99.77%), p99 1.75s, errors {'IncompleteRead': 117, 'TimeoutError': 1246, 'ConnectionResetError': 44, 'ConnectionAbortedError': 2, 'RemoteDisconnected': 2, 'OSError': 1}`
- `07:58:27 PASS flood recovery: status answered 0.2s after the sockets closed`
- `07:58:27 FAIL reachable on 10.80.211.251: 98.3% of samples`
- `07:58:27 PASS console clean: 0 bad lines`
- `RESULT: FAIL`
- `FAIL: the phase exited 1`

## State at the end

- version `0.3.0`, uptime 140519 s, reset `restart (settings, update or reboot)`
- links []; max_links 6; internal RAM 39.6 KB; audio overruns 0

Note: the watchdog logged `rebooting the node` three times, but the node did not reset. Uptime ran 86 380 s to 140 517 s over 15 h 2 min, the reset reason did not change, and the console has no boot line. The node was alive (AllStarLink registration kept working, both links stayed up), but its web server stopped answering while it logged bursts of `httpd_queue_work: ctrl socket queue full` (24 826 lines). This matches open defect D1 in `README.md`.

Record the verdict in `docs/testruns/README.md` when you accept it.

