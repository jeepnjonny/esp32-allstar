# Overnight test run, 2026-12-19 12:26 to 2026-12-21 08:00

**Verdict: RUNNING**

Exit status: still running

Firmware on the node: `0.4.0` now (planned `0.4.0`). Node 10.80.211.251, console COM28.
Reset reason at the start: `USB`; uptime 10471 s.
Report written 13:03:59. Full log: `docs\testruns\2026-12-19-overnight.log`.

| # | Phase | Window | Result | Log |
|---|---|---|---|---|
| 1 | full suite, links, quality and CAT | 12:26 - 13:03 | FAIL | `docs\testruns\2026-12-19-overnight-1-suite.log` |
| 2 | 8-link audio soak | from 13:03 | RUNNING | `docs\testruns\2026-12-19-overnight-2-soak8.log` |
| 3 | 2-link audio, PTT and leak soak | - | not run | - |
| 4 | CAT control, tuner and pass-through soak | - | not run | - |
| 5 | full suite with CAT again | - | not run | - |

## What failed or needs a look

- 1 full suite, links, quality and CAT: `12:49:46 FAIL tones keyed and came back: 10/10 keyed, 9/10 came back with 8 s or more of unbroken audio`
- 1 full suite, links, quality and CAT: `12:49:46 FAIL audio continuity: shortest unbroken echo 7.8 s in 10 tones (needs 8 s, a pause over 2 s ends a run)`
- 1 full suite, links, quality and CAT: `12:49:46 FAIL 8-link audio soak: exit 1 in 660 s`
- 1 full suite, links, quality and CAT: `13:03:56   FAIL 8-link audio soak`
- 1 full suite, links, quality and CAT: `FAIL: the phase exited 1`

## State at the end

- The node did not answer the last status read.

## Read this first in the morning

1. A PASS means all 5 phases exited 0; the phase logs hold the numbers behind it.
2. Any line in the section above names the check; open the log in the table for the full output.
3. If the version changed, or the node reset in the night, read the console log next to that phase.
4. Record the verdict in `docs/testruns/README.md` when you accept it.
