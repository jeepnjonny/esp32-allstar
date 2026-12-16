# Overnight test run, finalized by the watchdog

**Verdict: FAIL**

Exit status: 1

Finalized at 2026-12-16 08:27:38 by `tools/overnight_guard.py` (PID 41728).

Reason: the runner (PID 999999) is gone; the last runner log line is 2026-12-16 08:17:38; the last phase to start was 2.

Firmware: `0.3.0` (from the runner log; no node was contacted).

| # | Phase | Result | Evidence | Log |
|---|---|---|---|---|
| 1 | full suite, links and quality | FAIL | summary: FAIL link quality | `docs\testruns\sim\guard\a-dead\2026-12-14-overnight-1-suite.log` |
| 2 | 8-link audio soak | PASS | RESULT: PASS | `docs\testruns\sim\guard\a-dead\2026-12-14-overnight-2-soak8.log` |
| 3 | 2-link audio, PTT and leak soak | NOT-RUN | no phase log | - |
| 4 | full suite again | NOT-RUN | no phase log | - |

## What this report is based on

- Runner log: `docs\testruns\sim\guard\a-dead\night.log` (last line at 2026-12-16 08:17:38).
- The runner's last report said `RUNNING`, written at 2026-12-16 08:27:38.
- Phase logs in `docs\testruns\sim\guard\a-dead`.
- The watchdog read only these files. It did not open COM28, did not call the node, and did not signal the runner or the soak.

## How to read this

1. `FAIL` means the phase's own log holds a failed verdict.
2. `INCOMPLETE` means the phase started but its log has no final verdict; the run stopped inside it.
3. `NOT-RUN` means the phase never started: the runner log has no start for it and there is no phase log.
4. The overall verdict is FAIL if any phase failed or the version changed, INCOMPLETE if a phase did not finish, and PASS only when all four phases passed.
