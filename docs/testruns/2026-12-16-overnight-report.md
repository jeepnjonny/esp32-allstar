# Overnight test run, 2026-12-16 16:05 to 2026-12-17 08:00

**Verdict: FAIL**

Exit status: 1

Firmware on the node: `0.3.0` now (planned `0.3.0`). Node 10.80.211.251, console COM28.
Reset reason at the start: `USB`; uptime 27197 s.
Report written 07:27:14. Full log: `docs\testruns\2026-12-16-overnight.log`.

| # | Phase | Window | Result | Log |
|---|---|---|---|---|
| 1 | full suite, links and quality | 16:05 - 16:35 | FAIL | `docs\testruns\2026-12-16-overnight-1-suite.log` |
| 2 | 8-link audio soak | 16:35 - 00:09 | FAIL | `docs\testruns\2026-12-16-overnight-2-soak8.log` |
| 3 | 2-link audio, PTT and leak soak | 00:09 - 06:57 | FAIL | `docs\testruns\2026-12-16-overnight-3-load.log` |
| 4 | full suite again | 06:57 - 07:27 | FAIL | `docs\testruns\2026-12-16-overnight-4-suite.log` |

## What failed or needs a look

- 1 full suite, links and quality: `16:05:33 FAIL audio listeners: 3 allowed, 4th busy: websocket handshake failed for listener 4`
- 1 full suite, links and quality: `RESULT: FAIL`
- 1 full suite, links and quality: `16:08:12 FAIL feature tests: exit 1 in 170 s`
- 1 full suite, links and quality: `16:25:23 FAIL tones transmitted: 5/6 keyed the link to 1997; 5 came back (an echo needs a parrot, so not required)`
- 1 full suite, links and quality: `RESULT: FAIL`
- 1 full suite, links and quality: `16:25:24 FAIL link and audio: exit 1 in 224 s`
- 1 full suite, links and quality: `16:35:46   FAIL feature tests`
- 1 full suite, links and quality: `16:35:46   FAIL link and audio`
- 1 full suite, links and quality: `FAIL: the phase exited 1`
- 2 8-link audio soak: `00:08:46 FAIL tones keyed and came back: 441/441 keyed, 439/441 came back with 8 s or more of unbroken audio`
- 2 8-link audio soak: `00:08:46 FAIL audio continuity: shortest unbroken echo 6.3 s in 441 tones (needs 8 s, a pause over 2 s ends a run)`
- 2 8-link audio soak: `FAIL: the phase exited 1`
- 3 2-link audio, PTT and leak soak: `06:57:08 FAIL no reboot: uptime 56253s -> 9165s`
- 3 2-link audio, PTT and leak soak: `06:57:08 FAIL tones transmitted: 325/369 keyed the link to 1997; 344 came back (an echo needs a parrot, so not required)`
- 3 2-link audio, PTT and leak soak: `06:57:08 FAIL longest outage on 10.80.211.251: 162 s without a status answer (limit 60 s)`
- 3 2-link audio, PTT and leak soak: `06:57:08 FAIL console clean: 1 bad lines: rst:0xc (RTC_SW_CPU_RST),boot:0x2b (SPI_FAST_FLASH_BOOT)`
- 3 2-link audio, PTT and leak soak: `RESULT: FAIL`
- 3 2-link audio, PTT and leak soak: `FAIL: the phase exited 1`
- 4 full suite again: `07:16:53 FAIL reachable on 10.80.211.251: 97.8% of samples`
- 4 full suite again: `RESULT: FAIL`
- 4 full suite again: `07:16:53 FAIL link and audio: exit 1 in 204 s`
- 4 full suite again: `07:27:11   FAIL link and audio`
- 4 full suite again: `FAIL: the phase exited 1`
- watchdog: rebooted the node at 04:24:01 after 10 min with no answer

## State at the end

- version `0.3.0`, uptime 10971 s, reset `restart (settings, update or reboot)`
- links []; max_links 6; internal RAM 40.2 KB; audio overruns 0

## Read this first in the morning

1. A PASS means all four phases exited 0; the phase logs hold the numbers behind it.
2. Any line in the section above names the check; open the log in the table for the full output.
3. If the version changed, or the node reset in the night, read the console log next to that phase.
4. Record the verdict in `docs/testruns/README.md` when you accept it.
