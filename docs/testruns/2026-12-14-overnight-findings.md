# Overnight run findings, 2026-12-14

The unattended run started at 17:41 on version 0.3.0 (node 634936, COM28). This
note explains the two failures in phase 1, the first suite pass. The morning
report is `2026-12-14-overnight-report.md`.

## 1. Link and audio: one missed status sample

`loadtest.py --quick --link 1997:T --audio` ended with
`FAIL reachable on 10.80.211.251: 98.9% of samples`, one miss in about 90. The
same block had `HTTP success: 806/806 ok (100.00%)`, p99 1.51 s, and a clean
console on the node. The block started at 17:58:13, the same second that the
8-link soak dropped 8 peers, so the miss is at the hand-over from one block to
the next.

The suite now waits 20 s after the 8-link soak before this block. This does not
change a limit: it removes the effect of the block before it. If the miss comes
back in the 07:00 pass, it is a real stall and belongs with D1 in `README.md`.

## 2. Link quality: the block passed, the suite said FAIL

The 10 min `linktest.py quality` block exited 0 with all 6 checks PASS, but
`suite.py` marked it FAIL. Cause: `linktest.py` printed `PASS` and `FAIL` lines
but no `RESULT:` line, and the suite reads that line for the verdict.

`linktest.py` now prints `RESULT: PASS` or `RESULT: FAIL` at the end of both
tests, like the other tools. The block was never green in the suite before this:
the `--links` path of the suite was not run as a whole until tonight.

## The night itself

The suite's own 8-link soak passed before these failures: 8 of 8 links, 10 of 10
tones back with 9.0 s or more of unbroken audio, 0.5 % lost, `max_links` back to
6, console clean.

The long phase 2, `soak8.py --minutes 401`, started at 18:11:59 with 8 links up.
The runner continues with the 2-link audio and PTT soak, then a second full
suite at about 07:00. Both fixes take effect there, because every block is a new
process.

Read `2026-12-14-overnight-report.md` for the verdict and the state at the end.
