# Overnight test run, 2026-12-21 08:51 to 2026-12-22 09:00

**Verdict: FAIL**

Exit status: 1

Firmware on the node: `0.4.0` now (planned `0.4.0`). Node 10.80.211.251, console COM28.
Reset reason at the start: `USB`; uptime 170350 s.
Report written 08:30:26. Full log: `docs\testruns\2026-12-21-overnight.log`.

| # | Phase | Window | Result | Log |
|---|---|---|---|---|
| 1 | full suite, links, quality and CAT | 08:51 - 09:27 | FAIL | `docs\testruns\2026-12-21-overnight-1-suite.log` |
| 2 | 8-link audio soak | 09:27 - 13:54 | FAIL | `docs\testruns\2026-12-21-overnight-2-soak8.log` |
| 3 | 2-link audio, PTT and leak soak | 13:54 - 22:31 | PASS | `docs\testruns\2026-12-21-overnight-3-load.log` |
| 4 | CAT control, tuner and pass-through soak | 22:31 - 07:53 | FAIL | `docs\testruns\2026-12-21-overnight-4-cat.log` |
| 5 | full suite with CAT again | 07:53 - 08:30 | FAIL | `docs\testruns\2026-12-21-overnight-5-suite.log` |

## What failed or needs a look

- 1 full suite, links, quality and CAT: `09:02:20 FAIL reachable on 10.80.211.251: 93.3% of samples`
- 1 full suite, links, quality and CAT: `RESULT: FAIL`
- 1 full suite, links, quality and CAT: `09:02:20 FAIL misuse and load: exit 1 in 129 s`
- 1 full suite, links, quality and CAT: `09:17:05 FAIL tones transmitted: 5/6 keyed the link to 1997; 5 came back (an echo needs a parrot, so not required)`
- 1 full suite, links, quality and CAT: `RESULT: FAIL`
- 1 full suite, links, quality and CAT: `09:17:05 FAIL link and audio: exit 1 in 224 s`
- 1 full suite, links, quality and CAT: `09:27:24   FAIL misuse and load`
- 1 full suite, links, quality and CAT: `09:27:24   FAIL link and audio`
- 1 full suite, links, quality and CAT: `FAIL: the phase exited 1`
- 2 8-link audio soak: `13:54:08 FAIL tones keyed and came back: 262/262 keyed, 260/262 came back with 8 s or more of unbroken audio`
- 2 8-link audio soak: `13:54:08 FAIL audio continuity: shortest unbroken echo 7.8 s in 262 tones (needs 8 s, a pause over 2 s ends a run)`
- 2 8-link audio soak: `FAIL: the phase exited 1`
- 4 CAT control, tuner and pass-through soak: `07:53:42 FAIL CAT soak (561 min): 25805 status reads, 8898 commands, 1489 TCP queries, 271 bursts; slowest command 4.55 s; uptime +33661s in 33660s; heap low 24.1 KB, end 26.8 KB; radio answers=True; status TimeoutError: timed out; status did not answer`
- 4 CAT control, tuner and pass-through soak: `RESULT: FAIL`
- 4 CAT control, tuner and pass-through soak: `FAIL: the phase exited 1`
- 5 full suite with CAT again: `08:20:05 FAIL tones transmitted: 4/5 keyed the link to 1997; 4 came back (an echo needs a parrot, so not required)`
- 5 full suite with CAT again: `08:20:05 FAIL reachable on 10.80.211.251: 98.9% of samples`
- 5 full suite with CAT again: `RESULT: FAIL`
- 5 full suite with CAT again: `08:20:05 FAIL link and audio: exit 1 in 203 s`
- 5 full suite with CAT again: `08:30:23   FAIL link and audio`
- 5 full suite with CAT again: `FAIL: the phase exited 1`

## State at the end

- version `0.4.0`, uptime 255491 s, reset `USB`
- links []; max_links 8; internal RAM 24.2 KB; audio overruns 0

## Read this first in the morning

1. A PASS means all 5 phases exited 0; the phase logs hold the numbers behind it.
2. Any line in the section above names the check; open the log in the table for the full output.
3. If the version changed, or the node reset in the night, read the console log next to that phase.
4. Record the verdict in `docs/testruns/README.md` when you accept it.
