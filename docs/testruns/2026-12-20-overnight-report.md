# Overnight test run, 2026-12-20 16:26 to 2026-12-21 08:00

**Verdict: FAIL**

Exit status: 1

Firmware on the node: `0.4.0` now (planned `0.4.0`). Node 10.80.211.251, console COM28.
Reset reason at the start: `USB`; uptime 111262 s.
Report written 07:52:04. Full log: `docs\testruns\2026-12-20-overnight.log`.

| # | Phase | Window | Result | Log |
|---|---|---|---|---|
| 1 | full suite, links, quality and CAT | 16:26 - 16:29 | FAIL | `docs\testruns\2026-12-20-overnight-1-suite.log` |
| 2 | 8-link audio soak | 16:29 - 16:30 | FAIL | `docs\testruns\2026-12-20-overnight-2-soak8.log` |
| 3 | 2-link audio, PTT and leak soak | 16:30 - 22:04 | FAIL | `docs\testruns\2026-12-20-overnight-3-load.log` |
| 4 | CAT control, tuner and pass-through soak | 22:04 - 07:31 | INCOMPLETE | `docs\testruns\2026-12-20-overnight-4-cat.log` |
| 5 | full suite with CAT again | 07:31 - 07:52 | INCOMPLETE | `docs\testruns\2026-12-20-overnight-5-suite.log` |

## What failed or needs a look

- 1 full suite, links, quality and CAT: `16:28:25 FAIL scheduler: preview, live run, refusals: TimeoutError: timed out`
- 1 full suite, links, quality and CAT: `RESULT: FAIL`
- 1 full suite, links, quality and CAT: `16:28:44 FAIL feature tests: exit 1 in 106 s`
- 1 full suite, links, quality and CAT: `16:28:53 FAIL CAT control: exit 1 in 9 s`
- 1 full suite, links, quality and CAT: `FAIL: the phase exited 1`
- 2 8-link audio soak: `FAIL: the phase exited 1`
- 3 2-link audio, PTT and leak soak: `22:04:44 FAIL longest outage on 10.80.211.251: 69 s without a status answer (limit 60 s)`
- 3 2-link audio, PTT and leak soak: `RESULT: FAIL`
- 3 2-link audio, PTT and leak soak: `FAIL: the phase exited 1`
- 4 CAT control, tuner and pass-through soak: `07:31:25 FAIL CAT checks: ConnectionResetError: [WinError 10054] An existing connection was forcibly closed by the remote host`
- 4 CAT control, tuner and pass-through soak: `INCOMPLETE: the phase was stopped at its deadline 07:07`
- 5 full suite with CAT again: `INCOMPLETE: the phase was stopped at its deadline 07:52`

## State at the end

- version `0.4.0`, uptime 166788 s, reset `USB`
- links []; max_links 8; internal RAM 26.3 KB; audio overruns 0

## Read this first in the morning

1. A PASS means all 5 phases exited 0; the phase logs hold the numbers behind it.
2. Any line in the section above names the check; open the log in the table for the full output.
3. If the version changed, or the node reset in the night, read the console log next to that phase.
4. Record the verdict in `docs/testruns/README.md` when you accept it.
