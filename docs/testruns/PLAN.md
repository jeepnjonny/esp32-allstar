# Test plan

How to run the whole test set on node 634936 (10.80.211.251), in an order that
keeps the risky tests late. Results go into [`README.md`](README.md), next to the
run logs. The scripts are:

- [`tools/loadtest.py`](../../tools/loadtest.py) — memory, HTTP and audio load, `--abuse`, soak.
- [`tools/linktest.py`](../../tools/linktest.py) — link quality, churn, `max_links`.
- [`tools/inboundtest.py`](../../tools/inboundtest.py) — calls dialing in, password limit, NEW flood.
- [`tools/featuretest.py`](../../tools/featuretest.py) — dashboard audio, OTA, scheduler, voice.

Run one script at a time. Each one changes links, sockets or the boot slot.

State when this plan was written, 2026-12-13 22:29: the night soak was still
running. Its console held 12 watchdog resets, and the watchdog saw no answer from
the node at 22:20 and 22:28. Treat the node as unhealthy until the gate below
passes.

## Health gate: run this first

Do not start a block until the gate passes. A test on a node that resets measures
the reset, not the test.

1. Read the morning result in the night log (`docs/testruns/<date>-night.log`):
   the `RESULT:` line, every `WATCHDOG` line, and the reset count.
2. Ask the node for its state three times, 30 s apart:
   `curl -s http://10.80.211.251/api/status` after a login, or watch
   `/api/status` from a browser session.
3. The gate passes when, with no links up:
   - the node answers every time,
   - `uptime` only goes up (no reboot between reads),
   - `reset_reason` does not change,
   - `audio_overruns` is 0,
   - free internal RAM is above 35 KB.
4. Hold two monitor links for 10 minutes (`linktest.py quality --minutes 10`).
   The gate still passes if both links stay up and the node keeps answering.

If the gate fails, stop. Write the console capture into `docs/testruns/`, add the
facts to the Defects section, and fix D3 first, or run the rest on a second unit.
The safe feature blocks can still run on a sick node; the link blocks cannot.

## Setup

1. Wait for the soak to end (07:30) and read its verdict.
2. Put `max_links` back to 6 with `POST /api/config`, then confirm it in `/api/config`.
3. Save the settings: `GET /api/config` into `docs/testruns/config-before.json`,
   so a bad save can be compared with the old one.
4. Add a phone account in Settings, Phones: a user name and a password, enabled.
   Keep both for `inboundtest.py --phone-user … --phone-pass …`. Use a name that is
   not a real person.
5. Free COM28 for the console capture, and install `pyserial` if it is missing.
6. Check that the node has internet, for the OTA check, and that one GitHub
   release exists.
7. Have a serial cable and `esptool` ready before any OTA install.
8. Use one computer for the whole day: the password test locks its address for
   5 minutes, on the web login too.
9. Tell the owners of any public node before you link to it.
10. Clear 6 hours on Day 1 and 3 hours on Day 2. The OTA install block needs a
    person watching the unit.

## Timeline

### Day 1: Mon 14 Dec

| Time | Block | Command | Note |
|---|---|---|---|
| 07:30-08:00 | Review and gate | night log, then `/api/status` | Gate must pass before 08:00 |
| 08:00-08:40 | Safe features | `featuretest --sched --voice --audio-listen`, then `inboundtest` without a phone | No links up. `inboundtest` sends the flood |
| 09:15-10:00 | Inbound login | `inboundtest --phone-user … --phone-pass …` | Password limit runs last; then 5 minutes of no web login |
| 10:05-10:30 | Misuse | `loadtest --quick --abuse` | No links; 1 to 4 minutes |
| 10:45-12:00 | Load base | `loadtest --quick --link 1997:T --link 634930:T`, then with `--abuse` | 2 links, not 8, so D3 does not hide the result |
| 13:00-14:30 | OTA read | `featuretest --ota` | Reads slots, asks GitHub, sends two junk uploads. Nothing flashed |
| 14:30-15:30 | OTA install | `featuretest --ota-install --ota-switch` | Two reboots; watch the unit |
| 15:30-16:00 | Notes | write into `README.md` | Keep the logs beside the note |

### Day 2: Tue 15 Dec

| Time | Block | Command | Note |
|---|---|---|---|
| 09:00-11:00 | Full load | `loadtest --soak 110` with 8 links, audio, PTT, `--com COM28` | Reproduces D3 and runs the long soak with everything on |
| 11:00-12:00 | Wrap-up | compare with Day 1, list defects, restore settings | One place: `README.md` |

## How long each test takes

| Test | Time |
|---|---|
| `featuretest --sched` | about 5 s |
| `featuretest --voice` | about 5 s |
| `featuretest --audio-listen` | about 10 s |
| `inboundtest` without a phone | about 40 s |
| `inboundtest` with the password limit | about 60 s, then 5 minutes locked out |
| `loadtest --quick --abuse` | 1 to 4 minutes |
| `loadtest --quick` | about 2 minutes |
| `featuretest --ota` | under 1 minute if GitHub answers |
| `featuretest --ota-install --ota-switch` | 10 to 30 minutes |
| Soak block, 8 links | 2 hours |

## Stop rules

- A FAIL is a result. Write it down and go on.
- A reboot, a watchdog reset, or a node that stops answering: stop the block,
  copy `loadtest-console.log` into `docs/testruns/`, and note the uptime at the
  last answer. Do not restart the block on a sick node.
- After the phone password test, do not log in from this computer for 5 minutes.
  The existing session still works.
- Before a block that links public nodes, check that their owners know.
