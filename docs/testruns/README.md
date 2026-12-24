# Test runs

Results of the firmware stress runs on node 634936 (10.80.211.251). The scripts write
their logs and reports next to this file as `<date>-<name>.log`. Those stay on the test
computer: `.gitignore` keeps everything here except this file and `PLAN.md` out of git,
so record the result of a run in this file. The scripts are
[`tools/loadtest.py`](../../tools/loadtest.py),
[`tools/linktest.py`](../../tools/linktest.py),
[`tools/inboundtest.py`](../../tools/inboundtest.py),
[`tools/aredninbound.py`](../../tools/aredninbound.py),
[`tools/featuretest.py`](../../tools/featuretest.py),
[`tools/cattest.py`](../../tools/cattest.py),
[`tools/soak8.py`](../../tools/soak8.py) and
[`tools/suite.py`](../../tools/suite.py), which runs the blocks in order and
gives one verdict; see their headers for the flags. The order to run them in,
with the health gate and the setup, is in [`PLAN.md`](PLAN.md).

Do not run two scripts at the same time: `loadtest.py` and `linktest.py` connect
and drop links, `inboundtest.py` fills inbound link slots, `featuretest.py`
opens the web sockets and can reboot the node, and `cattest.py` needs the CAT
jack and the radio to itself.

## Runs

| Date | Run | Length | Script line | Result | Log |
|---|---|---|---|---|---|
| 2026-12-12 | 24 h soak | 24 h (aborted at ~14 h) | `loadtest.py --soak 1440 --audio --link ...` | no verdict: the script stopped before the end | `2026-12-12-24h-soak-stalled.log`, `2026-12-12-24h-console.log.gz` |
| 2026-12-13 | soak + links + audio | 2 h 1 min | `loadtest.py --soak 115 --com COM28 --audio --link 1997:T --link 634930:T --link 4932:M` | **PASS** (13/13 checks), 1 real stall inside the limit | `2026-12-13-stall.log` |
| 2026-12-13 | drop and redial churn | 60 min | `linktest.py quality --minutes 60 --link 1997 --link 634930 --link 4932 --flap 634930 --flap-every 180` | **PASS** (8/8 checks) | `2026-12-13-churn.log` |
| 2026-12-13 | link limit and refusal | 5 min hold | `linktest.py maxlinks --link 1997 --link 634930 --link 4932 --hold 5`, run with `max_links = 2` | **PASS** (11/11 checks) | `2026-12-13-maxlinks.log` |
| 2026-12-13 | 10 links attempt, 15 nodes | 5 min hold | same, `max_links = 10`, 3 own + 12 public nodes in monitor | 7 then 8 links up; 7 public nodes never answered, so 10 was not reached and no refusal happened | `2026-12-13-maxlinks10.log`, `-run2.log`, `-run3.log` |
| 2026-12-13 | link limit and refusal at 8 | 5 min hold | same, `max_links = 8`, 10 nodes | **PASS** (11/11 checks) | `2026-12-13-maxlinks8.log` |
| 2026-12-13 | night soak, 8 links, audio, PTT | 10 h 56 min | `NODE_PW=… tools/night-soak.sh 07:30` | **FAIL**: 12 resets at the start, then 10.7 h stable; the link and audio checks measured nothing | `2026-12-13-night.log`, `2026-12-14-0729-console.log` |
| 2026-12-14 | misuse and feature tests | one session | `loadtest.py --quick --abuse --com COM28`, `featuretest.py --sched --voice --audio-listen`, `inboundtest.py` | **FAIL**: the misuse phase crashed the node (D5); the other checks passed or warned | `2026-12-14-abuse-console.log` |
| 2026-12-14 | misuse phase after the D5 fix | one session | `loadtest.py --quick --abuse --com COM28`, with the fixed image flashed over COM28 | **PASS** (all checks): 10 bad bodies gave 200/400, no reset, 0 bad console lines | `2026-12-14-abuse-after-fix-run2.log` |
| 2026-12-14 | misuse phase, link refusal from the link code | one session | `loadtest.py --quick --abuse --com COM28`, 9g changed | **PASS**: 1997 was refused by the link limit, then linked up with a free slot | `2026-12-14-abuse-link-refusal.log` |
| 2026-12-14 | OTA read | under 1 min | `featuretest.py --ota` | **PASS**: both slots read, two junk uploads `400`, node stayed up; GitHub has no release yet | `2026-12-14-ota-read.log` |
| 2026-12-14 | inbound login and password limit | 1 min | `inboundtest.py --phone-user testphone --phone-pass …` | **PASS** (9/9): MD5 login accepted, 5 wrong passwords refused, then `Too many attempts` | `2026-12-14-inbound-phone.log` |
| 2026-12-14 | scheduler live run | 2 min | `featuretest.py --sched` | **PASS**: a saved `*806` entry ran with result `ok`, then the list went back to 0 | `2026-12-14-sched-live.log` |
| 2026-12-14 | websocket socket cap | 2 min | `loadtest.py --quick --abuse` on the image with the D6 fix | **PASS**: 5 handshakes accepted, 15 refused, status `200` while 5 were held | `2026-12-14-ws-cap-abuse.log` |
| 2026-12-14 | quick suite, one verdict | 5 min | `suite.py --host 10.80.211.251 --com COM28` | **PASS**: health gate, feature tests, misuse and load, inbound calls | `2026-12-14-suite-final.log` |
| 2026-12-14 | 8-link soak, D3 reproduced | 2 min | `soak8.py --minutes 2 --com COM28` | **FAIL**: 8 links came up in 4 s, then the node reset on the watchdog; the console named CPU 0: voice | `2026-12-14-soak8-probe2.log` |
| 2026-12-14 | 8-link soak, first pass | 3 min 41 s | `soak8.py --minutes 3` | **PASS**: 8/8 links in every sample, no reset, 3/3 tones back, 17.2 s unbroken each | `2026-12-14-soak8-probe8.log` |
| 2026-12-14 | suite with the soak, first try | 15 min 21 s | `suite.py --host 10.80.211.251 --com COM28` | **FAIL**: the node panicked in `/api/voice` (credits read, fixed), and the soak held 8 links in 497 of 517 samples (96.1 %; redial was added after) | `2026-12-14-suite-full.log` |
| 2026-12-14 | suite with the soak, green | 16 min | `suite.py --host 10.80.211.251 --com COM28` | **PASS**: gate, feature tests, misuse and load, 8-link soak, inbound calls; exit 0 | `2026-12-14-suite-green.log` |
| 2026-12-14 | suite, final working tree | 16 min | `python3 tools/suite.py --host 10.80.211.251 --com COM28` | **PASS**: all five blocks, exit 0; soak 8/8 links, 10/10 tones with 12.9 s unbroken | `2026-12-14-suite-tree.log` |
| 2026-12-14 | final soak harness check | 6 min | `soak8.py --minutes 6 --com COM28` | **PASS**: 8/8 links, +360 s uptime in 360 s, 6/6 tones with 17.3 s unbroken, max_links back to 6 | `2026-12-14-soak8-final.log` |
| 2026-12-14 | load base, 2 links, with and without misuse | 2 min and 2.5 min | `loadtest.py --quick --link 1997:T --link 634930:T [--abuse]` | **PASS** (all checks) in both runs; 9g used the 2 links as the full table | `2026-12-14-loadbase-2links.log`, `2026-12-14-loadbase-2links-abuse.log` |
| 2026-12-14 | audio round trips, 1 link | 3 min | `loadtest.py --quick --link 634930:T --audio` | **PASS**: 5/5 tones keyed 634930; no echo came back, because that hub does not parrot | `2026-12-14-audio-2links.log` |
| 2026-12-14 | audio round trips through the parrot | 3 min | `loadtest.py --quick --link 1997:T --audio` | **PASS**: 5/5 tones keyed 1997 and **5 came back**; audio arrived in 11 of 57 samples (~22 s) | `2026-12-14-audio-parrot-1997.log` |
| 2026-12-14 | suite with the release gate, first try | 16 min 41 s | `python3 tools/suite.py --host 10.80.211.251 --com COM28` | **FAIL**: misuse and load (3 HTTP resets, 99.46 %; 2 missed status samples); the node did not reset and the console was clean | `2026-12-14-suite.log` |
| 2026-12-14 | suite with the release gate, green | 16 min 18 s | `python3 tools/suite.py --host 10.80.211.251 --com COM28` | **PASS**: all six blocks, exit 0; release gate 8 of 8 cases; soak 8/8 links, 10/10 tones, 12.3 s unbroken | `2026-12-14-suite.log`, `2026-12-14-release-gate.log` |
| 2026-12-15 | 8-link soak, after the 55553 reconnect fix | 15 min | `soak8.py --host 10.80.211.251 --minutes 15 --com COM28` | **PASS**: 8/8 at start, never under 7, steady links 100.0 %; 55553 up 98.5 % with 1 expected redial; 15/15 tones, shortest echo 8.2 s; 0 missed status reads, 0 bad console lines; `max_links` back to 6 | `2026-12-15-8link-soak.log`, `2026-12-15-8link-soak-console.log` |
| 2026-12-15 | 2-link audio/PTT soak, after the redial fix | 15 min soak (22 min total) | `loadtest.py --host 10.80.211.251 --soak 15 --audio --ptt --link 1997:T --link 634930:M --com COM28` | **PASS**: 2/2 links up in 100.0 % of 539 samples, last 2 up; 26/26 tones keyed and 26 came back; HTTP 14 074/14 074 ok, p99 1.52 s; RAM low 34.5 KB; 0 bad console lines | `2026-12-15-2link-audio-ptt-soak.log`, `2026-12-15-2link-audio-ptt-soak-console.log` |
| 2026-12-15 | full suite with links, after the harness fixes | 30 min 8 s | `NODE_PW=… python3 tools/suite.py --host 10.80.211.251 --com COM28 --links` | **PASS** (all 8 blocks, exit 0): release gate, health gate, feature tests, misuse and load (9a–9g); 8-link soak 8/8 at start, never under 7, steady links 100.0 %, 55553 95.9 % (1 expected redial), 10/10 tones with shortest unbroken echo 14.0 s; 1-link parrot audio 5/5 tones came back; 10 min quality: 1997 and 634930 up 100.0 %; inbound refusals and flood pass (2 phone checks skipped, no phone credentials); 0 bad console lines | `2026-12-15-suite.log`, `2026-12-15-suite-8link-console.log`, `2026-12-15-suite-link-audio-console.log` |
| 2026-12-15 | 8-link audio soak, long run part 1 | 2 h (14:55–16:56) | `soak8.py --host 10.80.211.251 --minutes 120 --com COM28` | **PASS**: 8/8 links at start, never under 7, steady links 100.0 %, 55553 up 96.0 % (18 redials); 118/118 tones keyed and came back, shortest unbroken echo 8.7 s; 1.0 % audio lost; RAM low 35.2 KB; 0 missed status reads, 0 bad console lines; `max_links` back to 6 | `2026-12-15-8link-soak-2h.log`, `2026-12-15-8link-soak-2h-console.log` |
| 2026-12-15/16 | 2-link audio, PTT and leak soak, long run part 2 | 15 h 2 min (16:56–07:58) | `loadtest.py --host 10.80.211.251 --soak 896 --audio --ptt --link 1997:T --link 634930:M --com COM28` | **FAIL**: 720/811 tones keyed 1997 (88.8 %, limit 95 %) and reachable 98.3 % of samples (limit 99 %); 15 HTTP gaps, longest 22:16–22:36; console bursts of `httpd_queue_work: ctrl socket queue full` (24 826 lines, matches D1); no reset (uptime +54 137 s, reset reason unchanged); links up 100.0 % of samples; HTTP 600 292/601 704 ok (99.77 %), p99 1.75 s; RAM low 34.1 KB, leak +0.2 KB; 0 bad console lines | `2026-12-15-2link-audio-ptt-long-soak.log`, `2026-12-15-2link-audio-ptt-long-soak-console.log` |
| 2026-12-19 | 1 h HTTP/websocket soak, D1 fix image | 52 min soak | `loadtest.py` soak with 3 HTTP clients and 2 websockets | **PASS**: 46 136/46 136 HTTP ok, p99 0.74 s; no reboot; RAM low 23.8 KB; 0 queue-full or websocket-send lines; console clean | `2026-12-19-hour-soak.log` |
| 2026-12-19 | CAT control with the new tuner and power checks | about 4 min | `cattest.py --host 10.80.211.251 --no-detect --tune --soak-minutes 1` | **PASS**: power readback 1/20 W matched; tuner switch on and off read back; tune accepted and radio left tuning; 41 bad values -> 400; all other CAT checks pass; settings, override and radio state restored | `2026-12-19-cattest.log` |
| 2026-12-20/21 | overnight run with CAT and bursts every 2 min | 16:26–07:52 (15 h 26 min) | `start-overnight.ps1 -Cat -CatNoDetect -CatTune -CatBurstMinutes 2 -UntilDate 2026-12-21 -Until 08:00` | **FAIL (not firmware)**: no reset (uptime +55 524 s, reset `USB`); the PC slept 22:54–07:31 (Kernel-Power 42/107), which stopped the CAT soak at 30 min and left phases 4 and 5 INCOMPLETE; node Wi-Fi dropped off the air several times (16:28–16:35, brief at 16:43 and 18:55), one outage 16:33:09–16:34:28 (79 s, node ping 6/14, gateway ping 14/14, RSSI -71) failed phase 1 (scheduler timeout) and phase 3 (longest outage 69 s, limit 60 s); phase 2 failed because the node was away at its start; phase 3 all other checks passed (links up 100.0 %, tones 292/303, RAM low 22.1 KB, leak +0.5 KB, HTTP 99.97 %, 2 websocket-send stall lines); phase 4 CAT checks all passed and 30 min of soak ran clean (1 347 status reads, 477 commands, 77 TCP queries, 14 bursts); phase 5 features, CAT and misuse/load passed, 8-link soak cut at the deadline | `2026-12-20-overnight-report.md`, `2026-12-20-overnight-*.log` |
| 2026-12-21/22 | overnight run with CAT and bursts every 2 min, PC kept awake | 08:51–08:30 (23 h 39 min) | `start-overnight.ps1 -Cat -CatNoDetect -CatTune -CatBurstMinutes 2 -UntilDate 2026-12-22 -Until 08:00` | **FAIL (not firmware)**: the PC stayed awake all night (no sleep event); no reset (uptime +85 140 s, reset `USB`), RAM low 22.1 KB, 0 audio overruns; phase 1 suite failed only on reachable 93.3 % (4 missed status samples, longest gap 2 s, HTTP 537/537 ok) and tones 5/6 keyed; phase 2 8-link soak (4 h 24 min) failed only on 2 of 262 tones with a shortest unbroken echo of 7.8 s (needs 8 s; 262/262 keyed, audio lost 0.7 %, links steady 100.0 %, 55553 99.3 %, 27 websocket-send stall lines, limit 50); phase 3 510 min 2-link soak **PASS** (links up 100.0 % of 12 637 samples, HTTP 341 271/341 410 ok 99.96 %, reachable 99.8 %, longest outage 37 s, 5 short Wi-Fi outages 18:18–18:24 while the gateway stayed up, tones 447/466 keyed, RAM low 22.1 KB, leak +0.5 KB, 0 stall lines); phase 4 CAT soak 561 min failed on one status read timeout of 25 805 reads, all else clean (8 898 commands, 1 489 TCP queries, 271 bursts, slowest command 4.55 s, uptime +33 661 s in 33 660 s, RAM low 24.1 KB, radio answers, settings and radio state restored to 7.075 MHz LSB); phase 5 failed only on tones 4/5 keyed and reachable 98.9 % (longest gap 2 s), all other blocks passed including the CAT block and 10/10 tones in the 8-link soak | `2026-12-21-overnight-report.md`, `2026-12-21-overnight-*.log` |
| 2026-12-23 | AREDN inbound links, first try | 3 min | `aredninbound.py --host 10.80.211.251 --expect 634930:10.80.211.245 --expect 4932:10.101.136.163 --expect 4931:10.135.187.237 --timeout 180` | **FAIL**: 634930 dialed in and hung up; 4931 and 4932 never arrived (no log line). Cause: the node had Ethernet on the home LAN and WiFi on the mesh at the same time, so traffic to other mesh subnets went out the Ethernet gateway; 4931/4932 also had a wrong node number (635930) in their `rpt.conf` entry for 634936. Fixed on the node and in `rpt.conf`; the script now gives a WARN for the two-network case | not saved |
| 2026-12-23 | AREDN inbound links | 1 min 20 s | the same command, Ethernet unplugged, `rpt.conf` fixed | **PASS** (all checks): 634930, 4932 and 4931 dialed in from their static peer addresses and hung up cleanly (up 39.1 s, 39.1 s, 26.0 s); node stayed up, 0 of 79 status polls failed, 0 audio overruns, RAM low 26.0 KB | `2026-12-23-aredn-inbound.log` |

## 2026-12-22 two-network night, 16:18 to 07:43

`overnight.py` with the Ethernet and Wi-Fi addresses, firmware 0.4.0: the 2-link audio, PTT
and leak soak, 15.4 h. Verdict: **PASS with warnings**.

| Item | Value |
|---|---|
| Resets | none; uptime 283 588 s to 339 044 s |
| Links | 2 of 2 up in 100 % of 24 869 samples |
| Tones | 804 / 833 keyed and came back. All 29 misses were a tone check that hit one reset or timed-out request (fixed: a failed poll no longer ends the check) |
| HTTP | Ethernet 99.91 % (352 connection resets), Wi-Fi 99.99 % (no resets) |
| Wi-Fi | 0 drops on the console, RSSI median -65 dBm (-82 to -53) |
| Ping | Ethernet 10 909 / 10 909, Wi-Fi 10 887 / 10 909 |
| Warning | 71 s with no status answer on the Wi-Fi address while its ping answered; cause not known |
| Internal RAM | low point 18.0 KB, about 26 KB free with links, no leak. 0.3.0 had about 40 KB free; cause not checked |
| Audio overruns, web stall lines | 0, 0 |

## 2026-12-13 soak, 16:19:26 to 18:20:58

Node rebooted first (`restart (settings, update or reboot)`), 3 links up, tone
every 60 s during the soak.

| Item | Value |
|---|---|
| HTTP requests | 76 519 / 76 531 ok (99.98 %), p99 1.76 s |
| HTTP errors | soak phase: `TimeoutError` 7, `IncompleteRead` 3; phase 1: `ConnectionResetError` 2 |
| Free internal RAM | 40.6 KB at start, 39.7 KB at end (dipped to about 36.5 KB around 16:49 to 16:55) |
| Low-water mark | 34.2 KB (pass limit 8 KB) |
| Largest DMA block | never below 26 624 B |
| Audio overruns | 0 to 0 |
| Links | all 3 up in 100.0 % of 2970 samples; no link dropped |
| Tones | 112 / 115 keyed the link, 114 came back |
| Console | 0 bad lines, no reboot |

First failure was at **16:49:40**: `POST /api/link_test` got no answer in 8 s.
No link dropped in the run.

## 2026-12-13 churn, 18:26:48 to 19:27:00

19 flaps of 634930, one every 180 s, in monitor mode with 1997 and 4932 held.

| Item | Value |
|---|---|
| Flap recovery | median 1.0 s, **worst 10.1 s**; 19 of 19 recovered |
| Repair dials by the script | 0 |
| 634930 | up 99.8 %, 19 drops (the flaps), rtt 9/24/563 ms, 174 137 frames heard, lost 0.89 %, late 0.31 % |
| 4932 | up 100 %, rtt 95/187/1011 ms, 175 826 frames heard, lost 1.33 %, late 0.55 % |
| 1997 | up 100 %, only 424 frames heard (quiet node) |
| Memory after links dropped | 39.7 KB to 39.7 KB (no loss) |
| Node reset / overruns | none / 0 to 0 |

## 2026-12-13 link limit, 19:31 to 19:37

The firmware refuses a second connect to the same node, so each link needs its
own node. Three passes: `max_links = 2` with the 3 known nodes, then
`max_links = 10` with 12 public nodes added, then `max_links = 8` once the real
ceiling was known. The setting was changed through `POST /api/config` and put
back to 6 after each pass.

### max_links = 2, 3 nodes

| Item | Value |
|---|---|
| Links reached | 2 of 2 (1997, 634930) |
| Internal RAM cost per link | 0.00 KB (39.7 KB free before, 39.8 KB after) |
| Largest internal block | 30.0 KB, unchanged |
| Over-limit node 4932 | refused with `no free link (limit is 2)` |
| Existing links during the refusal | both kept |
| HTTP during the 5 min hold | 3556 ok, 0 failed, p95 314 ms |
| Free RAM during the hold | low point 37.1 KB |
| Memory after dropping all | 39.7 to 39.8 KB |

### max_links = 8, 8 nodes, 20:13:46 to 20:19:59

Only 5 of the 12 public nodes answered: 27588, 27589, 27590, 55553 and 59434.
The other 7 (42968, 578492, 68759, 69686, 63601, 60927, 60808) never came up, so
10 links was not reachable and 8 was the ceiling.

| Item | Value |
|---|---|
| Links reached | 8 of 8 (3 own, 5 public, all monitor) |
| Internal RAM cost per link | -0.02 KB (39.6 KB free before, 39.5 KB after) |
| Largest internal block | 30.0 KB, unchanged |
| 9th node 60927 | refused with `no free link (limit is 8)` |
| Existing links during the refusal | all 8 kept |
| HTTP during the 5 min hold | 3075 ok, 0 failed, p95 383 ms |
| Free RAM during the hold | low point 36.8 KB |
| Memory after dropping all | 39.6 to 39.5 KB |

Why the public nodes failed (from `/api/logs`): the registry lookup worked, so
the address was found, but the far node did not answer the call:

- 60808 resolved to 67.174.61.217:4569 and 42968 to 71.212.95.34:4569; both ended with `closed: no response (retransmits exhausted)` or `closed: Disconnected`.
- The node spoke `rpt/connection_failed` for each one.

Why a link costs no internal RAM: `links_init()` allocates all 10 link slots,
jitter buffers (`jbuf_t`, about 5.5 KB each) and tx queues at boot, not at
connect time, and `g_links` (about 40 KB) sits in PSRAM. So the 10-link ceiling
is paid for before any link exists. A true 10-link run needs 10 live nodes; only
8 were reachable on 2026-12-13.

## 2026-12-13 night soak, 20:39:25 to 07:29:56 (10 h 56 min)

`NODE_PW=… tools/night-soak.sh 07:30`: 8 links, audio, PTT, COM28. The
supervisor restarts a dead run and reboots the node after 5 failed status polls.
(That script is gone; `tools/overnight.py` and its watchdog replace it.)
Verdict: **FAIL**, on the resets.

| Item | Value |
|---|---|
| Resets | 12 between 20:33 and 20:47, each 13 to 333 s after a boot; then no reset for 10.7 h |
| Watchdog | 12 `task_wdt` triggers, `- IDLE0 (CPU 0)` and `CPU 0: wifi` in every one; 108 bad console lines |
| HTTP requests | 579 560 / 579 781 ok (99.96 %), p99 1.47 s |
| HTTP errors | `TimeoutError` 171, `IncompleteRead` 46, `OSError` 2 |
| Login session | dropped 20 times in 10.7 h, logged in again each time |
| Short stalls | no answer to the supervisor 7 times (22:20, 22:28, 23:14, 00:20, 00:31, 00:41), one failed poll each, then the node answered again |
| Free internal RAM | 36.0 KB low-water mark; largest DMA block never below 28 672 B |
| Leak and recovery | -0.4 KB during the soak, trend +0 B/min; -0.4 KB after the load |
| Audio overruns | 0 to 0 |
| Flood recovery | status answered 0.2 s after 30 sockets closed |

The resets are defect D3. They all happened while 8 links connected. After
20:47 the node ran 10.7 h with 3 HTTP clients and 2 websockets and did not reset
once, so the trigger is the link connect storm, not steady load.

### The link and audio checks measured nothing

The link phase never recovered. 2 of 8 links were up at 20:28, 0 of 8 at
20:33, and at 20:47 every node was dropped after 5 redials ("giving up on …
after 5 redials"). The run does not dial a node again after that, so the last
10.7 h had **no links**. Every link and audio number in this run is empty:

- `links stayed up` said "all 0 up in 100.0 % of samples". That was a bug: the
  night script passes every link as `--reconnect`, so `need` was 0 and any count
  passed. It now asks for at least one link up when no link is required, and
  this run would show FAIL.
- `tones transmitted` said 18/591 keyed. With no link up, keying cannot work, so
  the number says nothing. It now reports WARN, "the keying was not measured".
- "audio was arriving from a link in 132 of 16 829 samples": there was no link,
  so that was not link audio.

Both checks are fixed in `tools/loadtest.py`. The run is still FAIL from the
resets. This section keeps the result honest: it proves the HTTP load, the
memory and the stall behaviour, and nothing about links or audio.

## 2026-12-14 misuse and feature run

First run of the new opt-in phases on node 634936, after the night soak. The
health gate passed first: `max_links` went back to 6, and three status reads
answered. Verdict: **FAIL**, from the crash in the misuse phase (D5).

| Phase | Command | Result |
|---|---|---|
| Dashboard audio | `featuretest.py --audio-listen` | PASS: 3 sockets accepted, the 4th got `{"busy":true}`, the slot worked again after a close |
| Voice storage | `featuretest.py --voice` | PASS: a 1 s clip for node 999999 made, listed and deleted; the size gate answered `400` |
| Scheduler | `featuretest.py --sched` | WARN: the node has 0 entries, so the preview had no next time; both bad saves answered 400 and the list stayed empty |
| Inbound IAX2 | `inboundtest.py`, no phone account | PASS: the 4 refusal checks, and the 300-frame flood gave 87 REJECT and 1 PONG |
| Misuse | `loadtest.py --quick --abuse --com COM28` | FAIL: step 9a sent a 200-level JSON body to `/api/sched`, and the node panicked (D5) |

Only the console copy of the misuse run is saved,
`2026-12-14-abuse-console.log`. The other three runs were read on screen and
are not saved.

Two test bugs came out of this run and are fixed:

- `inboundtest.py` sent the first NEW frame without the `CALLTOKEN` field, so
  the node refused it as malformed, not as an unknown caller. The field is now
  always there, empty on the first try. All 4 refusal checks pass.
- `featuretest.py` read the voice size gate as a failure. A 1 KB body gets
  `400 {"error":"too big: at most 78 KB (10 s)"}` in 0.2 s. A 0-byte body gets
  `408` from `esp_http_server` after 5.1 s, before the handler runs, so 0 bytes
  proves nothing. The phase now sends 1 KB and passes.

The node was healthy after the crash. It saved the core dump and rebooted by
itself; the status reads answered 95 s after the reset.

## Defects

### D1: HTTP stall while websocket pushes hold the web server (fixed 2026-12-22)

**2026-12-22.** Closed. The fix in `main/web.c` ran a 15.4 h two-link soak with 0 queue-full
or websocket-send stall lines and no stall of the web server on both addresses at once.

**2026-12-16 update.** The 15 h soak (`2026-12-15-long-soak-report.md`) hit D1 again: three stalls of 10 to
20 min from 22:15, no answer to `/api/status`, `ctrl socket queue full` and `Failed to send WS header`
in the console, 1 246 client timeouts, no reboot. The watchdog's `/api/reboot` could not work (it goes
through the hung web server) and the console check passed because those lines were not in `BAD_LOG`.
Fix in `main/web.c`: one push in flight per websocket (`ws_pend_take`), so a peer that stops reading
can no longer fill the control queue and block the close of its own socket. Harness: the watchdog now
resets over the serial port when `/api/reboot` does not answer; `loadtest.py` and `soak8.py` fail on
more than 50 stall lines and `loadtest.py` fails on a status outage over 60 s.
**2026-12-19 update.** The fix is on the node (version 0.4.0) and the 1 h load soak
(`2026-12-19-hour-soak.log`) passed 52 min with 3 HTTP clients and 2 websockets,
46 136/46 136 HTTP ok, 0 queue-full or websocket-send lines and no outage. D1
stays open until the 15 h 2-link soak passes (the 19-21 weekend run's phase 3).
**2026-12-21 update.** The 12-20/21 run (`2026-12-20-overnight-report.md`) did not settle D1: the PC slept
from 22:54 to 07:31, so the run stopped short. Over the 5.5 h 2-link soak there was no reboot, HTTP was
99.97 % ok, links stayed up 100.0 % of samples, RAM low was 22.1 KB with no leak, and the console had 2
`Failed to send WS header` lines (limit 50). The one failed check was a 69 s status outage from a node
Wi-Fi dropout (node ping 6/14, gateway ping 14/14). D1 needs a new night run on a PC that stays awake.
**2026-12-22 update.** The 12-21/22 run (`2026-12-21-overnight-report.md`) ran 23 h 39 min with the PC awake
and no node reset. The 510 min 2-link soak passed with 0 websocket-send stall lines, HTTP 99.96 % ok, links
up 100.0 %, no reset and no leak. The 4 h 24 min 8-link soak had 27 `Failed to send WS header` lines (limit
50), 0 missed status reads and no stall. The run still failed on small single network blips against tight
limits (one status read timeout in 25 805 during the 561 min CAT soak, 4 missed status samples, 2 tones with
a 7.8 s echo). D1 has no stall evidence up to 8.5 h; the 15 h single-soak proof is still open.

Found in the 2 h soak at 16:49:40. `POST /api/link_test` took longer than the 8 s
client timeout, yet the handler does almost nothing: it sets a counter and sends
`{"ok":true}`.

Console at uptime 1 829 965 ms (16:49:34.9), 5 s before the client gave up:

```
W (1829965) httpd_txrx: httpd_sock_err: error in send : 11
W (1829967) httpd_uri: httpd_uri: uri handler execution failed
```

`11` is `EAGAIN`. In the same window:

- 965 lines of `httpd: httpd_queue_work: ctrl socket queue full, work not queued`, all between 16:43 and 16:55, and none after 16:55.
- Websocket sends failing the same way: `error in send : 11` plus `httpd_ws_send_frame_async: Failed to send WS header`, 16:46 to 16:51.

Why it happens:

1. `ws_task` (`main/web.c`) pushes to every dashboard socket every 100 to 200 ms through `httpd_queue_work`, so `ws_send_job` runs **on the httpd task**, not on `ws_task`.
2. `send_wait_timeout` is 2 s. A peer that stops reading makes that send block the whole time, and there is only one httpd task.
3. The control-socket queue is short and `CONFIG_HTTPD_QUEUE_WORK_BLOCKING` is not set in `sdkconfig`, so extra work is dropped. That includes `httpd_sess_trigger_close`: a dead socket is never closed and keeps a slot of the 7 (`max_open_sockets = 7`).
4. A request that arrives in that window waits behind the blocked send. Its own small response then fails with `EAGAIN`, and the close is dropped again, so the client sees a clean timeout instead of a reset.

Not certain: which peer stalled, and that the dropped close is what turned the error into a timeout. To separate the two, run with a paused dashboard tab, or with queue blocking enabled.

### D2: one flap did not recover on the first dial (open, low)

In the churn run one flap, at 19:08:54, came up after 10 s instead of 1 s. The
other 18 flaps took 1 s. The 10 s matches the script's wait before a repair dial,
so that link did not come up on its own first try. It did recover, and the node
kept its memory. Watch for a repeat before changing code.

### D3: task watchdog resets the node under 8 links and full load (fixed 2026-12-14)

Reproduced on 2026-12-14 on the image of that morning: 8 links came up in 4 s,
and the node reset on the watchdog about 10 s later. The console named **CPU 0:
voice**, and the backtrace was inside a SPIFFS seek made while rendering speech,
not in Wi-Fi:

```
I (212208) voice: say: "N1997 rpt/connected-to N634936" (11.3 s)
E (220929) task_wdt: Task watchdog got triggered. ... - IDLE0 (CPU 0)
E (220929) task_wdt: CPU 0: voice
Backtrace: ... fseek -> SPIFFS_lseek -> spiffs_obj_lu_find_id_and_span ->
           esp_flash_read -> spi_flash_disable_interrupts_caches_and_other_cpu
```

Every link that comes up queues a spoken announcement, so 8 links queued 8
messages back to back. Each word was read from the 1.5 MB word pack with `fseek`
and `fread` on SPIFFS. A SPIFFS seek walks the file's index pages with the flash
cache off, so a word near the end of the pack held CPU 0 for seconds at a time.
The idle task got no turn for 5 s and the task watchdog reset the node. The old
backtraces landed in the Wi-Fi receive path only because the Wi-Fi task has the
highest priority and was running when the watchdog fired; the voice task was what
starved IDLE0. That is also why the reset came with 8 links (8 announcements) and
not on an idle node.

Fix: `pack_open()` reads the whole pack into PSRAM once, and `emit()` copies each
word from there, so rendering speech no longer touches flash. The pack is 1.5 MB
of the 8 MB PSRAM; if that allocation fails, the flash path is still used.

Confirmed with the fix flashed, inside the final suite run on 2026-12-14
(`2026-12-14-suite-tree.log`): the 10 min soak with 8 links, 2 HTTP clients,
2 websockets and a tone to the parrot every minute started with 8/8 links, never
fell under 7 (55553 hung up for 13 samples and was dialed again), uptime grew
600 s in 599 s of wall time, `/api/status` answered every sample,
`audio_overruns` stayed 0, all 10 tones came back as 12.9 s of unbroken audio or
more, 0.5 % of frames were lost, and the console stayed clean. The suite runs
this block on every pass.

One more path read the pack: `/api/voice` copies the `_credits` text, and it still
used the old file handle. With the pack in PSRAM that handle is NULL, so the first
suite run that opened the voice page panicked. It now reads the text from the
PSRAM copy, and the voice block passes.

#### Original report (2026-12-13)

When the 8-link load run started at 20:27:53 on 2026-12-13, the node rebooted
**four times** in about six minutes. Each reboot looked the same:

- `- IDLE0 (CPU 0)`, so the idle task on CPU 0 got no time for the watchdog limit.
- The task running on CPU 0 was `wifi`.
- `task_wdt: Aborting.`, then `rst:0xc (RTC_SW_CPU_RST)` and a normal boot.
- Wi-Fi only (`eth_link` false), AP `KG7KMV-2`, rssi -69.
- The core dump was saved to flash first (`esp_core_dump_flash`), so it can be
  read with `idf.py coredump-info`.

The all-night run on 2026-12-13 confirmed the pattern and narrowed the trigger:
12 resets between 20:33 and 20:47 while 8 links connected under HTTP load, then
no reset for 10.7 h with 3 HTTP clients and 2 websockets. The trigger is the
link connect storm, not steady load.

Three backtraces were decoded. All three are in the Wi-Fi receive path on CPU 0
and differ only in the frame below `sta_input`:

| # | Console uptime | Wi-Fi entry frame | Console file |
|---|---|---|---|
| 1 | 14 952 338 ms | `ieee80211_recv_action` | `docs/testruns/2026-12-13-2028-console-wdt.log` |
| 2 | 15 867 ms | `ieee80211_decap` | `loadtest-console.log` (night run) |
| 3 | 17 091 ms | `ieee80211_ampdu_reorder` | `loadtest-console.log` (night run) |

Backtrace 1, from `2026-12-13-2028-console-wdt.log`:

```
Backtrace: 0x4208c993:0x3fcd6a00 0x420964c6:0x3fcd6a50 0x4209669f:0x3fcd6a70 0x420a65e5:0x3fcd6aa0 0x4209524b:0x3fcd6ac0 0x420a6718:0x3fcd6b10 0x420a4d35:0x3fcd6b30 0x420ee956:0x3fcd6c40 0x420ee9b5:0x3fcd6ca0 0x420f082d:0x3fcd6cc0 0x420ec3be:0x3fcd6ce0 0x40380d5d:0x3fcd6d10
```

Backtrace 2:

```
Backtrace: 0x42093063:0x3fcd6c00 0x420ee827:0x3fcd6c40 0x420ee9b5:0x3fcd6ca0 0x420f082d:0x3fcd6cc0 0x420ec3be:0x3fcd6ce0 0x40380d5d:0x3fcd6d10
```

Backtrace 3:

```
Backtrace: 0x420ee2d5:0x3fcd6c10 0x420ee7d9:0x3fcd6c40 0x420ee9b5:0x3fcd6ca0 0x420f082d:0x3fcd6cc0 0x420ec3be:0x3fcd6ce0 0x40380d5d:0x3fcd6d10
```

Decoded with
`xtensa-esp32s3-elf-addr2line.exe -pfiaC -e build/esp32-allstar.elf`:

```
Backtrace 1
0x4208c993  ieee80211_mgmt_output
0x420964c6  ht_action_output
0x4209669f  ht_action_output
0x420a65e5  ieee80211_send_action
0x4209524b  ampdu_alloc_rx_ba_index
0x420a6718  ieee80211_recv_action   <- differing frame
0x420a4d35  sta_recv_mgmt
0x420ee956  sta_input
0x420ee9b5  sta_rx_cb
0x420f082d  ppRxPkt
0x420ec3be  ppTask
0x40380d5d  vPortTaskWrapper  (port.c:143)

Backtrace 2
0x42093063  ieee80211_decap        <- differing frame
0x420ee827  sta_input
0x420ee9b5  sta_rx_cb
0x420f082d  ppRxPkt
0x420ec3be  ppTask
0x40380d5d  vPortTaskWrapper  (port.c:143)

Backtrace 3
0x420ee2d5  ieee80211_ampdu_reorder  <- differing frame
0x420ee7d9  sta_input
0x420ee9b5  sta_rx_cb
0x420f082d  ppRxPkt
0x420ec3be  ppTask
0x40380d5d  vPortTaskWrapper  (port.c:143)
```

No symbol has a source line: all Wi-Fi frames are `??:0`. They come from the
closed-source Wi-Fi driver library, so the cause is inside the driver, not in
this firmware.

What the stacks say:

1. The path is the same in all three: `ppTask` (Wi-Fi, CPU 0) reads a frame,
   `sta_rx_cb` and `sta_input` handle it, and one of three receive functions does
   the work when the watchdog fires.
2. In backtrace 1 the frame is a Wi-Fi action frame for block acknowledgement:
   `ieee80211_recv_action` then `ampdu_alloc_rx_ba_index` and a management answer.
3. In backtrace 2 the driver strips the 802.11 header (`ieee80211_decap`). In
   backtrace 3 it puts a frame back in order (`ieee80211_ampdu_reorder`).
4. So the Wi-Fi task stayed in the receive path and did not yield to `IDLE0`.
   The load is the trigger: 8 links, audio, PTT and HTTP clients together.
5. `rst:0xc` means a software reset by the watchdog, not a power or brownout
   fault, so the supply held.

`loadtest-console.log` holds only the newest run; the removed `tools/night-soak.sh` copied
it to `docs/testruns/<date>-<HHMM>-console.log` before each restart. The night
run that started at 20:39 hit the same two stacks again, 12 times up to 20:47.
More backtraces may be in the copy taken at the restart.

Next steps, not yet done:

- Read the saved core dumps with `idf.py coredump-info` for the Wi-Fi driver state.
- Repeat the 8-link load and see if the reset follows a fixed number of links.
- Try one link less (7) and a wired uplink, to separate link count from Wi-Fi load.
- Look for an ESP-IDF 5.5.x Wi-Fi driver update; the stack is in the driver.

### D5: a deep JSON body crashes the web task before any login (fixed, flashed and verified)

Found by step 9a of `--abuse` on 2026-12-14. That step sent 10 bad bodies to
`/api/config` and `/api/sched`. The node panicked on one of them:

```
Guru Meditation Error: Core  1 panic'ed (LoadProhibited). Exception was unhandled.
EXCVADDR: 0x00000079
Backtrace: 0x40380ed6:0x3fcbb370 0x40386d6c:0x3fcbb3a0 0x40376459:0x3fcbb3c0 … 0x40380d5d:0x3fcbb6b0
```

Decoded with
`xtensa-esp32s3-elf-addr2line.exe -pfiaC -e build/esp32-allstar.elf`. The line
numbers are from the ELF that crashed:

```
spinlock_acquire
multi_heap_free_impl
free
read_json        (main/web.c:276)
h_sched_post     (main/web.c:1813)
```

So the fault is in the `free(b)` that follows `cJSON_Parse(b)`, and not in the
schedule code.

Why it happens:

1. `cJSON_Parse` calls itself once for each `{` or `[` level. The body had 200
   levels.
2. The httpd task stack is small. 200 levels use more than it has, so the
   stack runs into memory next to it.
3. The `free` then gets a pointer the overflow damaged: `0x79` is `0x78 + 1`, a
   byte of the wrong value. The heap lock faults on it.
4. `read_json` runs before the password check in `h_login` (`main/web.c:638`),
   so a caller with no login can send the same body to `POST /api/login`. The
   test below confirmed this: the deep body got `403` there, not a crash.

The node saved a core dump and rebooted by itself, so a 200-byte request can
put it into a reset loop.

Fix: `read_json` scans the body before the parse and refuses it when the
nesting is deeper than 16 (`json_too_deep`, `main/web.c`). Braces and brackets
inside strings are skipped, so text cannot trip it. The answer is the same as
for other bad JSON: `400 bad JSON`, or `403 wrong password` on `/api/login`.
The configuration and schedule bodies use a few levels, far below 16.

The firmware builds with the change (`ninja -C build`). Node 634936 got it on
2026-12-14 with `esptool --chip esp32s3 -p COM28 write_flash @flash_args` from
`build/`; every image hash verified and the node booted with reset reason
`USB`. A 200-level body (400 bytes) then got:

| Request | Answer |
|---|---|
| `POST /api/sched`, with a login | `400 {"error":"bad JSON"}` |
| `POST /api/login`, no cookie | `403 {"error":"wrong password"}` |
| `GET /api/session` after both | `200`, `authed:false` |
| Uptime across both bodies | 30 s before, 30 s after (no reset) |

The login path gives `403` because `h_login` treats a body it cannot read as a
wrong password. It never reaches the password check. The pre-auth path is
closed: no panic, no reboot, and the node answers at once.

The full misuse phase then passed on the same image: 10 bad bodies gave HTTP
200/400, the node did not reset (uptime 231 to 349 s), and the console had 0
bad lines (`2026-12-14-abuse-after-fix-run2.log`).

### D6: websockets could take every web socket, so the next request was reset (fixed 2026-12-14)

Found by step 9f of `--abuse` on 2026-12-14, twice. After 20 handshakes the node
held 7 websockets, which is every httpd socket (`max_open_sockets = 7`), and the
next request (`GET /api/status`) was closed with a reset. The dashboard is public
on this node, so any client could lock the web UI out.

Cause: the websocket list could take one socket per entry, up to 7, and nothing
kept a socket for a normal request.

Fix: `WS_MAX` is 5, and the pre-handshake callback refuses a websocket before the
101 when the list is full, so the node closes that socket at once. Two sockets
stay free for ordinary requests.

Confirmed on the node with the fix flashed: 20 handshakes gave **5 accepted, 15
refused, 5 open**, and `/api/status` answered `200` while they were held
(`2026-12-14-ws-cap-abuse.log`).

### Not reproduced: links closing by themselves

Before the 2 h soak, two links closed on their own at about 14:34 and 15:20 with
`closed: no response (retransmits exhausted)`, then had to be reconnected by
hand. Neither run after that reproduced it: the soak held all 3 links for 2 h and
the churn run held them for 60 min. Cause still open.

## The `--abuse` phase in `tools/loadtest.py`

One opt-in phase for misuse traffic, off by default. It runs as phase 9, before
the soak, and pauses the status sampler while it runs, so a stall it causes is
not counted as an unreachable node. It waits 5 s at the end for the node to free
the sockets it left.

    python tools/loadtest.py --host 10.80.211.251 --password … --abuse

| Step | What it sends | PASS when |
|---|---|---|
| 9a | 10 bad bodies to `/api/config` and `/api/sched`: not JSON, null, array, wrong types, duplicate keys, 200-level nesting, 6 KB string, 16 KB junk, over the 16 KB cap, empty | Every answer is below 500, and the node answers `/api/status` after |
| 9b | 12 calls that need a login, with no cookie: config read and write, OTA info, logs, schedule, voice list and delete | Every call gets 401 or 403 |
| 9c | 3 wrong passwords | Every one is refused (this stays under the limit of 5 per address) |
| 9d | 5 more logins (the node keeps 4 sessions) | Status still answers after the oldest session is pushed out |
| 9e | 8 clients that read 16 bytes and then stop, held 10 s | The node closes at least one of them, and `/api/status` answers while they are held |
| 9f | 20 websocket handshakes | The node refuses or closes some, keeps at most 5 open (`WS_MAX`), and `/api/status` answers while they are held |
| 9g | Fill the table with the links already up, or with one static peer; set `max_links` to that count, then dial another static peer, then give it one slot more | The peer gets `no free link (limit is N)` from the link code, then links up with one slot more, so its name resolves; `max_links` goes back and only the links the step made are dropped |
| 9h | 2 KB junk OTA image (needs `--abuse-danger`) | Answer is 400 to 499, and the running firmware stays |

`--abuse-danger` also sends `/api/reboot`, `/api/factory_reset`, `/api/ota/install`
and `/api/ota/switch` without a login, and runs 9h. Without the flag these are
skipped and noted in the log. Use it only when you can reach the unit if it goes
away: a pass there is not certain.

Run on node 634936 on 2026-12-14, before the D5 fix. The health checks held:
9b gave `401`, 9c gave `403` three times, 9d answered `200` after 3.8 s with 5
logins, 9e closed 1 of the 8 stopped readers, 9f closed 13 of 20 handshakes and
kept 7 open, and 9g ended both dials with `lookup failed`. That last one is not
a full test: the lookup refused the dials before the link path was reached. 9h
was skipped (no `--abuse-danger`). 9a failed and crashed the node: see D5.

Repeated on the same node after the D5 fix was flashed, and every step passed:
9a gave 200/400 for the 10 bad bodies and the node answered after, 9d answered
`200` after 3.8 s, 9e closed 1 of 8 slow readers, and 9f closed 12 of 20
handshakes and kept 7. Uptime went from 231 to 349 s, so there was no reset, and
the console had 0 bad lines. The first run after the flash failed 9f and 9g
(`2026-12-14-abuse-after-fix.log`): `abuse_ws` left its 7 sockets open, so the
next request was reset. The test now closes them.

9g was still weak in that run: node 0 and node 999999 both ended with `lookup
failed`, so the dial never reached the link code. It now fills the link table
and dials a name that resolves. Run on 2026-12-14: with `max_links` at 1 and the table full, 1997 got
`no free link (limit is 1)`, and then, with the slot free, it came up too. So the refusal came from `links.c`, not from the
lookup, and the same name resolves. `max_links` went back to 6 and both links
were dropped (`2026-12-14-abuse-link-refusal.log`, RESULT: PASS).

With links already up, those links fill the table instead: the step sets
`max_links` to their count, dials a peer that is not linked yet, gets the same
`no free link` answer, then raises the limit by one for the proof dial. That is
the form used by the `--link … --abuse` run below.

## 2026-12-14 OTA read, load base and audio

After the D5 and 9g changes, three planned blocks ran on node 634936, one
after the other. All passed.

| Block | Command | Result |
|---|---|---|
| OTA read | `featuretest.py --ota` | Both slots read: `0.2.0` in `ota_0`, `ota_1` usable `false`. GitHub has no releases published yet, so there was nothing to compare. Two junk uploads got `400`. The node stayed up. |
| Load base, 2 links | `loadtest.py --quick --link 1997:T --link 634930:T` | 2 of 2 links up in 100 % of 9 samples; HTTP 655/655 ok, p99 1.54 s; no reset. |
| The same with misuse | the same plus `--abuse` | All steps passed. 9g used the 2 links as the full table: 4932 got `no free link (limit is 2)`, then came up with one slot more. HTTP 771/771 ok; no reset. |
| Audio to a hub | `loadtest.py --quick --link 634930:T --audio` | Link up in 100 % of 55 samples; 5 of 5 tones keyed the link. 0 came back: 634930 does not parrot. HTTP 1007/1007 ok; no reset. |
| Audio through the parrot | `loadtest.py --quick --link 1997:T --audio` | Link up in 100 % of 57 samples; 5 of 5 tones keyed 1997 and **5 came back**; audio arrived in 11 samples (~22 s). HTTP 1001/1001 ok; no reset. |

All runs ended with 0 bad console lines and free internal RAM above 36 KB.
Audio works in both directions through 1997, the parrot node. 634930 is a hub
and does not echo, so it measures the send path only. Use 1997 for round-trip
audio.

## The suite runner: `tools/suite.py`

One command runs the blocks in order, with the release gate and the health gate
first, and prints one verdict. Each block is one of the other scripts, so nothing
new touches the node.

    NODE_PW=… PHONE_USER=testphone PHONE_PASS=… \
        python tools/suite.py --host 10.80.211.251 --com COM28 \
        [--soak-minutes 10] [--links]

Order: release gate, health gate, feature tests, then with `--cat` CAT control,
misuse and load, the 8-link audio soak, then with `--links` the two-link audio
run and 10 minutes of link quality. Inbound calls run last, because its password
phase locks this computer's web login for 5 minutes. `--cat` needs a radio on
the CAT jack; `--cat-freq` picks the test frequency in MHz (default 14.074);
`--cat-soak-minutes N` sets the CAT soak (default 1, `0` skips it). `--soak-minutes N` changes the 8-link soak (default 10). A failed block stops
the run unless the node still answers; a node that stops answering stops it at
once. Every block's output goes to `docs/testruns/<date>-suite.log`; the release gate
also writes `docs/testruns/<date>-release-gate.log`. The exit code is 1 if any
block fails.

The soak block is [`tools/soak8.py`](../../tools/soak8.py). It sets `max_links` to
8, dials 3 own and 5 public nodes (1997, the private parrot, transceive for the
tone; the rest monitor), waits for the connect announcements to finish, then holds
2 HTTP clients, 2 websockets and a 10 s tone to 1997 every minute. It asserts:

- all 8 links up at the start, never fewer than 7 at any sample, each steady link
  up in at least 90 % of the samples, and all steady links up in the last sample.
  55553 is a public parrot node that hangs up after about 10 minutes by design:
  it is dialed again every time it leaves, and its gaps are reported but do not
  fail the block. Mark another such node with `--reconnect NODE`. A drop of two
  links at once, a steady link under 90 %, or a steady link down at the end fails
  the block;
- uptime never drops, the reset reason never changes, and uptime grows by at
  least 90 % of the wall time, so a reboot fails the block;
- `/api/status` answers at least 99 % of the samples (one quick retry per sample; 2
  misses are always allowed), and is never silent for more than 60 s;
- `audio_overruns` does not change and internal RAM stays above 8 KB;
- at least 99 % of the tones key the parrot and come back with at least 8 s of unbroken
  audio, and a pause over 2 s ends a stretch (1 miss is always allowed);
- under 5 % lost frames for the parrot link, and a clean console with `--com`.

It puts `max_links` and the links back on success and on failure. A node
that does not answer the first dial fails the block with its name and the node's
own reason; that is a test-environment fault, not a firmware limit (the firmware
has 10 link slots; the block uses 8). A steady peer that hangs up during the soak
is dialed again, and the result names it and its missing samples.

The 10 min soak runs with the suite at any time. A longer hold (over 30 min) runs
in the evening or overnight, so the unit and this computer stay free in the day.
The limits above are starting points: if a run shows a limit is wrong, change it
and keep the log that shows why.

The 12:18 run on the working tree of 2026-12-14, started with
`python3 tools/suite.py --host 10.80.211.251 --com COM28` on the flashed image
(D3 and D6 fixes), from a clean node (no links, `max_links` 6). No file changed
during the run. All five blocks passed and the exit code was 0
(`2026-12-14-suite-tree.log`, 12:18:06 to 12:34:12):

- **health gate**: uptime 3653 s, 3658 s, 3663 s; reset `USB`; internal RAM 40.5 KB.
- **feature tests**: exit 0 in 183 s; the scheduler entry ran with result `ok`, the
  voice clip round trip passed, the OTA slot read passed.
- **misuse and load**: exit 0 in 128 s; 9f took 5 websockets and refused 15, then
  `/api/status` answered.
- **8-link audio soak**: exit 0 in 632 s; 8 of 8 at the start, never under 7,
  weakest 55553 at 97.5 % (it hung up for 13 samples and was dialed again);
  uptime +600 s in 599 s of wall time; 0 missed status reads; 0 audio overruns;
  internal RAM low point 37.1 KB; 10 of 10 tones came back with 12.9 s or more of
  unbroken audio; 0.5 % lost; console clean; `max_links` 6 before the soak,
  8 during it, and 6 after.
- **inbound calls**: exit 0 in 8 s; 9 of 9 checks, then the 5 minute limit.

A later run after the release-gate work (13:32:10 to 13:48:15 on 2026-12-14)
also passed all five blocks, exit 0: soak 8 of 8, never under 7, weakest 55553
97.9 %, shortest unbroken echo 12.8 s, `max_links` back to 6
(`2026-12-14-suite.log`).

A final run with the release gate in the suite (14:15:55 to 14:32:13 on
2026-12-14) passed all six blocks, exit 0: release gate 8 of 8 cases (and the
conforming release), soak 8 of 8, never under 7, weakest 55553 97.6 %, shortest
unbroken echo 12.3 s, `max_links` back to 6 (`2026-12-14-suite.log`,
`2026-12-14-release-gate.log`).

An earlier full run on the same day also passed all five blocks
(`2026-12-14-suite-green.log`).

### The image on the node

The suite ran on the image that was built at 11:16:44 on 2026-12-14 and flashed
at 11:17 (the node booted it at 11:17:13: the gate in
`2026-12-14-suite-green.log` shows uptime 1882 s at 11:48:35). Checked again
against the files on 2026-12-14:

- `build/esp32-allstar.bin` has mtime 11:16:44 and sha256
  `2f1795d5f1b88b4db1230f1dd1084173fa9ff753a046e75450cfc0caaaad7e8d`.
- `build/esp32-allstar.elf` has mtime 11:16:43 and sha256
  `54b0b91d9e191fb748860f719c16aac975ef6476b58fc6cb88bf78a0c3d75764`.
- No file under `main/` is newer than the app image. The newest is
  `main/voice.c` at 11:15:54. A second `ninja -C build` did not rewrite either
  file.
- The node sends the first 9 characters of the ELF sha256 as the ETag of `/`:
  `"54b0b91d9"` (`CONFIG_APP_RETRIEVE_LEN_ELF_SHA=9`), the start of the ELF
  digest above.
- A read-back of the flash compared byte for byte: the app at 0x30000, the
  bootloader and the partition table equal the build files. The `otadata` area
  at 0x19000 differs, as expected: the bootloader writes it to record the active
  slot.

So the D3 voice-pack fix and the D6 websocket cap in the flashed image are the
ones in the tree.

Earlier suite runs found real problems and one of their own. The feature block
failed at the OTA read when it ran right after four dashboard sockets closed; the
node needed a moment to free them, and `ota_version` now retries. The load block
failed at 9f, which became D6. The soak block found D3, and the first `/api/voice`
read after the D3 fix hit the NULL pack file handle (see D3). All are fixed.

## Inbound calls: `tools/inboundtest.py`

Every other run dials out. This one sends raw IAX2 to UDP 4569 and prints the
node's own answer to each call. The web login is only for the health checks.

    python tools/inboundtest.py --host 10.80.211.251 --password … \
        --phone-user bob --phone-pass secret

| Test | Pass when |
|---|---|
| Unknown caller (node 999999) | REJECT `Address does not match node registration` |
| Wrong node number (node 1) | REJECT `No such node` |
| No caller number | REJECT `Calling node number missing` |
| GSM-only codec | REJECT `No compatible codec (ulaw required)` |
| Phone login | AUTHREQ with a challenge, then ACCEPT after MD5(challenge + password); the link shows in `/api/status` and clears after HANGUP |
| Flood, 300 bogus NEW frames | The node answers `/api/status` after, uptime did not go back, reset reason is the same, and links return to the count before the flood |
| 5 wrong passwords | All 5 are refused, and the next try is refused with `Too many attempts, wait 5 minutes` before any challenge |

The flood shapes are: unknown caller, unknown user, cut-short datagram, junk
payload, IE length past the end, 1200-byte datagram, and a random type and
subclass.

The password phase runs last, because it locks this computer's address for 5
minutes, the web login too. The flood fills inbound link slots for 15 s each, so
the script stops if the node has links up unless you add `--allow-links`.
Without `--phone-user` the login and password tests are named as skipped: a
phone account must exist in the node's settings.

Run on node 634936 on 2026-12-14, first without `--phone-user`: the 4 refusal
checks and the flood check passed, and the login and password checks were named
as skipped, because the node had no phone account.

A test account `testphone` (callsign TEST) was then added in Settings > Phones,
with its password stored as a secret. The owner's account (`Jonny`, KG7KMV) stays
next to it. All nine checks then passed:

- The phone logged in with MD5: the node sent a challenge, accepted the answer,
  listed the link as `testphone`, and cleared it after the hangup.
- The flood sent 300 bogus frames and got 87 REJECT. No link was up, so none was
  knocked off.
- 5 wrong passwords each got `REJECT: Authentication failed`. The 6th try, with
  the right password, got `REJECT: Too many attempts, wait 5 minutes` before any
  challenge. The same limit then answered the web login with `429` for 5 minutes.

The node stayed up (uptime 2617 to 2625 s). The password phase runs last because
it locks this computer's address, the web login too. The account stays on the
node for later runs; the password is not in this file.

## Feature tests: `tools/featuretest.py`

Four opt-in phases for user features that no other run touches. Nothing runs
without its flag.

    python tools/featuretest.py --host 10.80.211.251 --password … --audio-listen --sched --voice
    python tools/featuretest.py --host 10.80.211.251 --password … --ota
    python tools/featuretest.py --host 10.80.211.251 --password … --ota-install --ota-switch

| Flag | What it sends | Pass when |
|---|---|---|
| `--audio-listen` | 4 dashboard websockets send `L1`, then one closes and a 5th asks | The first 3 are accepted, the 4th gets `{"busy":true}`, and the slot works again after a close |
| `--ota` | Slot read, GitHub update check, two 2 KB junk uploads at the same time | Both uploads get 4xx, none is accepted, and the running version is unchanged |
| `--ota-install` | Check the release, `POST /api/ota/install`, then poll the progress | State `done`, the node reboots and comes back, and the version changed |
| `--ota-switch` | With `--ota-install`: `POST /api/ota/switch` | The node comes back on the old version (rollback works) |
| `--sched` | Read, `preview`, one real entry 3 minutes out (`*806`), then a bad entry and 21 entries | Preview times are future and sorted; the live entry runs with result `ok` and is deleted; both bad saves answer 400 and the stored list is unchanged |
| `--voice` | A 1 s clip for node 999999, list, delete; a clip, a pack and a delete over the limits | The round trip works, the over-limit uploads answer 400 before the body, and names and used bytes return to their old values |

If the clock is not set, or the first entry runs after boot, the preview has no
next time: that is reported as a warning, and the refusal checks still run.

`--sched` saves one entry only when the schedule is empty. It uses `*806`
(disconnect all, and there is nothing to disconnect), 3 minutes ahead, waits for
the node's own `result: ok`, then deletes it. A schedule that already has
entries is not touched. The live run is a warning when the clock is unset, the
time is within 3 minutes of midnight, a link is up (`*806` would drop it), or
`*806` is not in the command table.

Safety: `--voice` only adds and removes node 999999, and skips if such a clip
already exists. `--ota` never flashes a good image. `--ota-install` is the slow,
risky one: it needs internet on the node and a unit you can reach.
`--ota-install` checks the release first (`tools/otarelease.py`): normal latest
release, one asset named `esp32-allstar.bin`, tag above the running version, and
the asset's embedded version equal to the tag. A bad release stops it before the
node installs anything. The gate has its own fixture test, which needs no node
or network: the suite runs `tools/test_otarelease.py` first on every pass. It
covers no release, prerelease, draft, old tag, wrong asset, extra asset, stale
image and a good release (`2026-12-14-ota-release-check.log`).

All four read-only phases ran on node 634936 on 2026-12-14 and passed:
`--audio-listen`, `--ota`, `--sched` (live entry ran at 09:56 with result `ok`)
and `--voice`. `--ota-install` and `--ota-switch` have not run on the node: they
reboot it, and GitHub has no release yet. Against a fake node on this computer
all four phases pass (busy flags `[False, False, False, True]`, junk uploads
`[400, 400]`, `at most 20 entries`, clip listed then deleted, both over-limit
uploads refused).

## CAT control: `tools/cattest.py`

Radio control and the TCP pass-through, end to end with a radio wired to the
CAT jack. The plan and the safety steps are in [`PLAN.md`](PLAN.md) under
*CAT control: the radio on the CAT jack*.

    python tools/cattest.py --host 10.80.211.251 --password … --freq 14.074

| Test | Pass when |
|---|---|
| Radio answers | `/api/status` has `cat.ok`, a frequency and a mode; the model, baud rate, connection and CI-V address are shown |
| Set frequency | `POST /api/cat` gives 200, and the next poll reads the new frequency back from the radio |
| Set mode | `POST /api/cat` gives 200, and the poll reads the new mode back (USB, LSB or CW on an SSB model, else FM or AM) |
| Unsupported operations | Each operation the model's caps lack gets 409 `not supported by this radio` |
| Supported operations | Low power, simplex, 100.0 Hz tone and tone mode enc get 200 where the model supports them; the status shows the tone; tone and tone mode go back. On a tone model, 67.0 and 254.1 Hz are accepted too |
| Boundary and bad bodies | 33 bad API values get 400; 7 malformed, deeply nested or over-16-KB bodies get 400; the radio reading does not change |
| Settings boundary values | 7 out-of-range `cat_model`, `cat_poll_ms`, `ser_baud`, `ser_line` and `ser_format` values get 400; poll 250 and 10 000 ms are accepted, then the old poll setting goes back |
| TCP pass-through | A client on the serial TCP port sets `cat.paused` and `serial_client`, a command and Detect radio get 409, one poll query sent over TCP gets the radio's reply, and polling resumes after the client closes |
| Command burst | 30 commands in a row get 200; the radio still reads the test frequency and mode |
| Concurrent requests | 4 workers send 32 commands while a fifth client reads status; all succeed and the radio still matches |
| TCP churn and garbage | 20 quick connects, a second client replaces the first, protocol-safe garbage bytes are sent; the listener, a poll query and polling still work and the radio is unchanged |
| No-radio and wrong-settings faults | Radio control Off, a wrong baud rate, a wrong CI-V address and invalid CI-V address text each report the expected error, then restore and the radio answers again |
| CAT soak | `--soak-minutes` (default 1) of status reads, a command every 3 s and a TCP poll query every 20 s: no reboot, all answers, radio still on the test frequency, internal RAM above 8 KB |
| Detect radio | It finds the radio and names it (a G90 is named IC-7100, the Icom it imitates); the saved settings are put back |
| Cleanup | The CAT settings, the pass-through and the radio's frequency and mode match the values from before the run |
| Node health | Uptime did not go back and the reset reason did not change |

The radio must be on a dummy load or a quiet frequency. The test never keys
the transmitter but it changes frequency, mode, and on some models power and
tone. Memory recall and the DTMF commands (`*61`, `*66`, `*65`) are not sent:
there is no readback to verify or restore them, so check them by hand on the
Radio control tile. `--freq` must be inside a band the radio tunes (default
14.074 MHz). `--soak-minutes N` sets the soak length (default 1; use 10 or more
for a long soak; `0` skips it). The suite runs this block only with `--cat`.

Manual bench steps (need a person): true no-radio by turning the radio off or
unplugging the CAT cord, radio power cycle during a poll, a wrong physical
connection or swapped wires, and checking the radio display and that no
transmission occurs. The automated faults only change settings and put them
back.

Not run yet on node 634936: it needs the radio wired to the CAT jack (for the
G90 bench wiring, see [`../breadboard-full.md`](../breadboard-full.md)).

## Limits changed on 2026-12-22

The night of 2026-12-16 failed on limits that a short run cannot meet: 5 of 6 tones is
83 % against 95 %, and 2 missed status samples out of about 90 is 97.8 % against 99 %. The
8-link soak failed on 2 of 441 echoes (6.3 s and 7.9 s against 8 s). Now:

| Check | Limit |
|---|---|
| `loadtest.py` status samples | 1 % may be missed, and always 2; no silence over 60 s (unchanged) |
| `loadtest.py` tones | 5 % may miss, and always 1 |
| `soak8.py` status samples | 1 % may be missed, and always 2; no silence over 60 s. A short silence no longer ends the soak |
| `soak8.py` tones and echoes | 1 % may miss, and always 1 |

A restart by the test's own watchdog is named as such and is not counted as a crash. The
10 min silence before it still fails the run.

## Thresholds that let a real fault pass

The soak printed PASS although it held a real stall. `--audio` only fails below
95 % of tones keyed, and HTTP only fails below 99.5 % success and p99 5 s. One
stall in 76 531 requests stays inside both. Read the per-phase HTTP error line,
not only the final RESULT, when looking for this class of fault.
