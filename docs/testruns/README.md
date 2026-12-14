# Test runs

Results of the firmware stress runs on node 634936 (10.80.211.251). Raw output
stays next to this file as `<date>-<name>.log`. The scripts are
[`tools/loadtest.py`](../../tools/loadtest.py),
[`tools/linktest.py`](../../tools/linktest.py),
[`tools/inboundtest.py`](../../tools/inboundtest.py) and
[`tools/featuretest.py`](../../tools/featuretest.py); see their headers for the
flags. The order to run them in, with the health gate and the setup, is in
[`PLAN.md`](PLAN.md).

Do not run two scripts at the same time: `loadtest.py` and `linktest.py` connect
and drop links, `inboundtest.py` fills inbound link slots, and `featuretest.py`
opens the web sockets and can reboot the node.

## Runs

| Date | Run | Length | Script line | Result | Log |
|---|---|---|---|---|---|
| 2026-12-12 | 24 h soak | 24 h (aborted at ~14 h) | `loadtest.py --soak 1440 --audio --link ...` | no verdict: the script stopped before the end | `2026-12-12-24h-soak-stalled.log`, `2026-12-12-24h-console.log.gz` |
| 2026-12-13 | soak + links + audio | 2 h 1 min | `loadtest.py --soak 115 --com COM28 --audio --link 1997:T --link 634930:T --link 4932:M` | **PASS** (13/13 checks), 1 real stall inside the limit | `2026-12-13-stall.log` |
| 2026-12-13 | drop and redial churn | 60 min | `linktest.py quality --minutes 60 --link 1997 --link 634930 --link 4932 --flap 634930 --flap-every 180` | **PASS** (8/8 checks) | `2026-12-13-churn.log` |
| 2026-12-13 | link limit and refusal | 5 min hold | `linktest.py maxlinks --link 1997 --link 634930 --link 4932 --hold 5`, run with `max_links = 2` | **PASS** (11/11 checks) | `2026-12-13-maxlinks.log` |
| 2026-12-13 | 10 links attempt, 15 nodes | 5 min hold | same, `max_links = 10`, 3 own + 12 public nodes in monitor | 7 then 8 links up; 7 public nodes never answered, so 10 was not reached and no refusal happened | `2026-12-13-maxlinks10.log`, `-run2.log`, `-run3.log` |
| 2026-12-13 | link limit and refusal at 8 | 5 min hold | same, `max_links = 8`, 10 nodes | **PASS** (11/11 checks) | `2026-12-13-maxlinks8.log` |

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

## Defects

### D1: HTTP stall while websocket pushes hold the web server (open)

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

### D3: task watchdog resets the node under 8 links and full load (open)

When the 8-link load run started at 20:27:53 on 2026-12-13, the node rebooted
**four times** in about six minutes. Each reboot looked the same:

- `- IDLE0 (CPU 0)`, so the idle task on CPU 0 got no time for the watchdog limit.
- The task running on CPU 0 was `wifi`.
- `task_wdt: Aborting.`, then `rst:0xc (RTC_SW_CPU_RST)` and a normal boot.
- Wi-Fi only (`eth_link` false), AP `KG7KMV-2`, rssi -69.
- The core dump was saved to flash first (`esp_core_dump_flash`), so it can be
  read with `idf.py coredump-info`.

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

`loadtest-console.log` holds only the newest run; `tools/night-soak.sh` copies
it to `docs/testruns/<date>-<HHMM>-console.log` before each restart. The night
run that started at 20:39 hit the same two stacks again, 12 times up to 20:47.
More backtraces may be in the copy taken at the restart.

Next steps, not yet done:

- Read the saved core dumps with `idf.py coredump-info` for the Wi-Fi driver state.
- Repeat the 8-link load and see if the reset follows a fixed number of links.
- Try one link less (7) and a wired uplink, to separate link count from Wi-Fi load.
- Look for an ESP-IDF 5.5.x Wi-Fi driver update; the stack is in the driver.

### Not reproduced: links closing by themselves

Before the 2 h soak, two links closed on their own at about 14:34 and 15:20 with
`closed: no response (retransmits exhausted)`, then had to be reconnected by
hand. Neither run after that reproduced it: the soak held all 3 links for 2 h and
the churn run held them for 60 min. Cause still open.

## The `--abuse` phase in `tools/loadtest.py` (not run against the node yet)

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
| 9f | 20 websocket handshakes with 7 sockets | The node refuses or closes some, and no more than 7 stay open |
| 9g | Dial node 0 and node 999999 | Each dial ends with a refusal event (`ok` false in `events`) and no link stays in any state |
| 9h | 2 KB junk OTA image (needs `--abuse-danger`) | Answer is 400 to 499, and the running firmware stays |

`--abuse-danger` also sends `/api/reboot`, `/api/factory_reset`, `/api/ota/install`
and `/api/ota/switch` without a login, and runs 9h. Without the flag these are
skipped and noted in the log. Use it only when you can reach the unit if it goes
away: a pass there is not certain.

Not run against node 634936 yet. Only `py_compile` and a fake node on this
computer were used: the fake refuses over 7 sockets and closes stopped readers
(PASS), or accepts everything (FAIL). The real status codes, event text and
timings are unchecked. Run it on a second unit, or after D3 is fixed: the node
now resets under load, so the phase would measure the reset.

## Inbound calls: `tools/inboundtest.py` (not run against the node yet)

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

Not run against node 634936 yet. Only `py_compile` and a fake IAX node on this
computer were used: all seven checks pass against the fake, and a fake that
accepts an unknown caller fails the caller check and exits 1.

## Feature tests: `tools/featuretest.py` (not run against the node yet)

Four opt-in phases for user features that no other run touches. Nothing runs
without its flag.

    python tools/featuretest.py --host 10.80.211.251 --password … --audio-listen --sched --voice
    python tools/featuretest.py --host 10.80.211.251 --password … --ota
    python tools/featuretest.py --host 10.80.211.251 --password … --ota-install --ota-switch

| Flag | What it sends | Pass when |
|---|---|---|
| `--audio-listen` | 4 dashboard websockets send `L1`, then one closes and a 5th asks | The first 3 are accepted, the 4th gets `{"busy":true}`, and the slot works again after a close |
| `--ota` | Slot read, GitHub update check, two 2 KB junk uploads at the same time | Both uploads get 4xx, none is accepted, and the running version is unchanged |
| `--ota-install` | `POST /api/ota/install`, then poll the progress | State `done`, the node reboots and comes back, and the version changed |
| `--ota-switch` | With `--ota-install`: `POST /api/ota/switch` | The node comes back on the old version (rollback works) |
| `--sched` | Read, `preview` of the first entry, then a bad entry and 21 entries | Preview times are future and sorted, both saves answer 400, and the saved list is unchanged |
| `--voice` | A 1 s clip for node 999999, list, delete; a clip, a pack and a delete over the limits | The round trip works, the over-limit uploads answer 400 before the body, and names and used bytes return to their old values |

If the clock is not set, or the first entry runs after boot, the preview has no
next time: that is reported as a warning, and the refusal checks still run.

Safety: `--sched` never saves (every POST must fail and the list is compared
before and after). `--voice` only adds and removes node 999999, and skips if such
a clip already exists. `--ota` never flashes a good image. `--ota-install` is the
slow, risky one: it needs internet on the node and a unit you can reach.

Not run against node 634936 yet. `py_compile` passes and all four phases pass
against a fake node on this computer (busy flags `[False, False, False, True]`,
junk uploads `[400, 400]`, `at most 20 entries`, clip listed then deleted, both
over-limit uploads refused). The real codes, the busy message, the OTA progress
states and the voice limits are unchecked.

## Thresholds that let a real fault pass

The soak printed PASS although it held a real stall. `--audio` only fails below
95 % of tones keyed, and HTTP only fails below 99.5 % success and p99 5 s. One
stall in 76 531 requests stays inside both. Read the per-phase HTTP error line,
not only the final RESULT, when looking for this class of fault.
