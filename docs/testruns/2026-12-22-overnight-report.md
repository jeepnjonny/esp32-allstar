# Overnight test run, 2026-12-22 16:18 to 2026-12-23 08:00

**Verdict: PASS**

Exit status: 0

Firmware on the node: `0.4.0` now (planned `0.4.0`). Node 192.168.0.30 and 10.80.211.251, console COM28.
Reset reason at the start: `USB`; uptime 283582 s.
Report written 07:43:05. Full log: `docs\testruns\2026-12-22-overnight.log`.

| # | Phase | Window | Result | Log |
|---|---|---|---|---|
| 1 | full suite, links and quality | - | not planned | - |
| 2 | 8-link audio soak | - | not planned | - |
| 3 | 2-link audio, PTT and leak soak | 16:18 - 07:43 | PASS | `docs\testruns\2026-12-22-overnight-3-load.log` |
| 4 | full suite again | - | not planned | - |

## What failed or needs a look

- 3 2-link audio, PTT and leak soak: `07:43:01 WARN longest outage on 10.80.211.251: 62 s without a status answer (limit 60 s); the network path, not the node: another address kept answering`
- 3 2-link audio, PTT and leak soak: `RESULT: PASS with warnings`

## State at the end

- version `0.4.0`, uptime 339051 s, reset `USB`
- links []; max_links 8; internal RAM 26.5 KB; audio overruns 0

## Read this first in the morning

1. A PASS means every planned phase exited 0; the phase logs hold the numbers behind it.
2. Any line in the section above names the check; open the log in the table for the full output.
3. If the version changed, or the node reset in the night, read the console log next to that phase.
4. Record the verdict in `docs/testruns/README.md` when you accept it.
