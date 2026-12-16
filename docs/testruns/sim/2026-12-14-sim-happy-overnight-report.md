# Overnight test run, 2026-12-14 18:21 to 2026-12-14 20:21

**Verdict: PASS**

Exit status: 0

Firmware on the node: `0.3.0` now (planned `0.3.0`). Node sim, console none.
Reset reason at the start: `USB`; uptime 5000 s.
Report written 18:21:23. Full log: `docs\testruns\sim\2026-12-14-sim-happy-overnight.log`.

| # | Phase | Window | Result | Log |
|---|---|---|---|---|
| 1 | full suite, links and quality | 18:21 - 18:21 | PASS | `docs\testruns\sim\2026-12-14-sim-happy-overnight-1-suite.log` |
| 2 | 8-link audio soak | 18:21 - 18:21 | PASS | `docs\testruns\sim\2026-12-14-sim-happy-overnight-2-soak8.log` |
| 3 | 2-link audio, PTT and leak soak | 18:21 - 18:21 | PASS | `docs\testruns\sim\2026-12-14-sim-happy-overnight-3-load.log` |
| 4 | full suite again | 18:21 - 18:21 | PASS | `docs\testruns\sim\2026-12-14-sim-happy-overnight-4-suite.log` |

## What failed or needs a look

- Nothing: every phase exited 0 with no FAIL and no WARN line.

## State at the end

- version `0.3.0`, uptime 5000 s, reset `USB`
- links []; max_links 6; internal RAM 39.1 KB; audio overruns 0

## Read this first in the morning

1. A PASS means all four phases exited 0; the phase logs hold the numbers behind it.
2. Any line in the section above names the check; open the log in the table for the full output.
3. If the version changed, or the node reset in the night, read the console log next to that phase.
4. Record the verdict in `docs/testruns/README.md` when you accept it.
