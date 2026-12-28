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

Fix in `main/web.c` (2026-12-16): one push in flight per websocket (`ws_pend_take`), so a peer that
stops reading can no longer fill the control queue and block the close of its own socket. The 15 h soak
of 2026-12-15 had shown three stalls of 10 to 20 min, which the watchdog could not end because
`/api/reboot` goes through the same web server. It now resets over the serial port, and `loadtest.py` and
`soak8.py` fail on more than 50 stall lines.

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

The first reports (2026-12-13) named the `wifi` task: 12 resets in 14 minutes while 8 links connected, all
`task_wdt` with `IDLE0 (CPU 0)`. The decoded backtraces are in the git history of this file.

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
