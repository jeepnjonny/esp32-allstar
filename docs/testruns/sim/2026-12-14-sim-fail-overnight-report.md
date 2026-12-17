# Overnight test run, 2026-12-14 18:21 to 2026-12-14 20:21

**Verdict: FAIL**

Exit status: 1

Firmware on the node: `0.3.0` now (planned `0.3.0`). Node sim, console none.
Reset reason at the start: `USB`; uptime 5000 s.
Report written 18:21:30. Full log: `docs\testruns\sim\2026-12-14-sim-fail-overnight.log`.

| # | Phase | Window | Result | Log |
|---|---|---|---|---|
| 1 | full suite, links and quality | 18:21 - 18:21 | FAIL | `docs\testruns\sim\2026-12-14-sim-fail-overnight-1-suite.log` |
| 2 | 8-link audio soak | 18:21 - 18:21 | INCOMPLETE | `docs\testruns\sim\2026-12-14-sim-fail-overnight-2-soak8.log` |
| 3 | 2-link audio, PTT and leak soak | 18:21 - 18:21 | FAIL | `docs\testruns\sim\2026-12-14-sim-fail-overnight-3-load.log` |
| 4 | full suite again | 18:21 - 18:21 | PASS | `docs\testruns\sim\2026-12-14-sim-fail-overnight-4-suite.log` |

## What failed or needs a look

- 1 full suite, links and quality: `RESULT: FAIL`
- 1 full suite, links and quality: `FAIL: the phase exited 1`
- 2 8-link audio soak: `INCOMPLETE: the phase was stopped at its deadline 18:21`
- 3 2-link audio, PTT and leak soak: `FAIL: the phase exited 3`

## State at the end

- version `0.3.0`, uptime 5000 s, reset `USB`
- links []; max_links 6; internal RAM 39.1 KB; audio overruns 0

## Read this first in the morning

1. A PASS means all four phases exited 0; the phase logs hold the numbers behind it.
2. Any line in the section above names the check; open the log in the table for the full output.
3. If the version changed, or the node reset in the night, read the console log next to that phase.
4. Record the verdict in `docs/testruns/README.md` when you accept it.
