# Test plan

How to run the whole test set on node 634936 (10.80.211.251), in an order that
keeps the risky tests late. Results go into [`README.md`](README.md), next to the
run logs. The scripts are:

- [`tools/loadtest.py`](../../tools/loadtest.py) — memory, HTTP and audio load, `--abuse`, soak.
- [`tools/linktest.py`](../../tools/linktest.py) — link quality, churn, `max_links`.
- [`tools/inboundtest.py`](../../tools/inboundtest.py) — calls dialing in, password limit, NEW flood.
- [`tools/featuretest.py`](../../tools/featuretest.py) — dashboard audio, OTA, scheduler, voice.
- [`tools/soak8.py`](../../tools/soak8.py) — 8 links, HTTP and websocket load, audio, no reboot.
- [`tools/suite.py`](../../tools/suite.py) — runs the blocks in order and gives one verdict.
- [`tools/test_otarelease.py`](../../tools/test_otarelease.py) — the OTA release contract, offline (the suite runs it first).

Run one script at a time. Each one changes links, sockets or the boot slot.

State on 2026-12-14: the suite is the normal way to test the node. One command
runs every block and prints one verdict. D3 is fixed (the word pack is in PSRAM
now, so an announcement cannot stop CPU 0 for seconds); the 10 min 8-link soak
in the suite proves it on each run. The last full run, 14:15 to 14:32,
exited 0 with all six blocks (the release gate included):
`docs/testruns/2026-12-14-suite.log`. The
image on the node was checked against the tree (app, bootloader and partition
table match the build files; the `/` ETag `54b0b91d9` is the start of the built
ELF sha256); see `README.md`.

## Health gate: run this first

Do not start a block until the gate passes. A test on a node that resets measures
the reset, not the test.

1. Read the last suite verdict (`docs/testruns/<date>-suite.log`): the `RESULT:`
   lines and any reset or watchdog line in the console part.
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
facts to the Defects section, and fix the cause first, or run the rest on a second
unit. The safe feature blocks can still run on a sick node; the link blocks cannot.
The suite runs this gate itself and stops when it fails.

## The suite: one command, one verdict

    NODE_PW=… PHONE_USER=testphone PHONE_PASS=… \
        python tools/suite.py --host 10.80.211.251 --com COM28

`--soak-minutes N` changes the soak length (default 10). `--links` adds the
two-link audio block and `linktest.py quality`. `--com` gives the misuse block and
the soak block the console, so a panic is caught even when the web server still
answers.

The release gate runs first and needs no node or network: `test_otarelease.py`
checks the contract against a local fake GitHub. Its output goes to the suite log
and to `docs/testruns/<date>-release-gate.log`.

| # | Block | What it proves | Time |
|---|---|---|---|
| 1 | release gate | 8 offline cases: no release, draft, prerelease, old tag, wrong asset, extra asset, stale image, good release | 5 s |
| 2 | health gate | three status reads: no reboot, same reset reason, internal RAM above 35 KB | 10 s |
| 3 | feature tests | dashboard audio, OTA slot read, live scheduler entry, voice pack | about 3 min |
| 4 | misuse and load | 10 bad bodies, 9a–9g abuse: floods, socket churn, `max_links`, link-code refusal; no reboot | about 3 min |
| 5 | 8-link audio soak | 8 links up, HTTP and websocket load, a 10 s tone to the parrot every minute; no reboot, uptime up, `/api/status` answers every sample, 0 audio overruns, unbroken echo | 10 min |
| 6 | link and audio (with `--links`) | two links, 5 tone round trips through 1997 | about 3 min |
| 7 | link quality (with `--links`) | 10 min of link and audio checks | 10 min |
| 8 | inbound calls | refusals, NEW flood, phone MD5 login, 5-password limit; runs last because it locks this computer for 5 min | 1 min |

A failed block stops the run unless the node still answers. The exit code is 1 if
any block fails, so `python tools/suite.py …` is the pass/fail answer.

### What the 8-link soak asserts

- All 8 nodes link up (3 own, 5 public that answered on 2026-12-13), at least 7
  stay up in every status sample, and each link is up in at least 90 % of the
  samples. A public peer that hangs up is dialed again and named in the result;
  a drop of two links at once, or one link under 90 %, fails the block.
- Uptime never goes back, the reset reason never changes, and uptime grows by at
  least 90 % of the wall time, so a reboot fails the block.
- `/api/status` answers every sample (one quick retry per sample).
- `audio_overruns` does not change, and internal RAM stays above 8 KB.
- Every tone keys the parrot and comes back with at least 8 s of unbroken audio.
  A pause of more than 2 s inside the echo ends the run and fails the block. The
  wait before the echo is not a gap: the parrot records the tone and repeats it
  after unkey.
- Lost frames stay under 5 % of played plus lost for the parrot link.
- `max_links` and the links are put back at the end, on success and on failure.

A public node that is down fails the block with its name and the node's reason.
That is a test-environment fault, not a firmware limit: the firmware has 10
link slots, and the block uses 8.

## Setup

1. Read the last suite verdict in `docs/testruns/<date>-suite.log`.
2. Leave `max_links` at 6 for normal use; the soak block sets it to 8 and puts it
   back. Confirm it with `GET /api/config`.
3. Save the settings: `GET /api/config` into `docs/testruns/config-before.json`,
   so a bad save can be compared with the old one.
4. Add a phone account in Settings, Phones: a user name and a password, enabled.
   Keep both for `inboundtest.py --phone-user … --phone-pass …`. Use a name that is
   not a real person.
5. Free COM28 for the console capture, and install `pyserial` if it is missing.
6. Check that the node has internet, for the OTA check, and that one GitHub
   release exists. The release must be the latest one (not a draft or a
   pre-release), it must have an asset named `esp32-allstar.bin`, and its version
   must be above the running one. To get a higher version, raise `version.txt`,
   rebuild, and tag the release with that number. An image that still says 0.2.0
   installs, but the test fails because the version does not change. Check the
   release first with `python tools/otarelease.py --repo jeepnjonny/esp32-allstar --running 0.2.0`;
   it names the first fault and flashes nothing.
7. Have a serial cable and `esptool` ready before any OTA install.
8. Use one computer for the whole day: the password test locks its address for
   5 minutes, on the web login too.
9. Tell the owners of any public node before you link to it.
10. Clear about 30 minutes for the suite, and 30 more for an OTA install. The OTA
    install block needs a person watching the unit.

## Timeline

### The normal run, every time

| Step | Block | Note |
|---|---|---|
| 1 | release gate | Offline; a bad release fails the run before the node work |
| 2 | suite gate | Stops before any node block if the node is not healthy |
| 3 | safe features | Feature tests, then misuse and load, with no links up |
| 4 | 8-link soak | The D3 proof. Needs the 5 public nodes; check them first |
| 5 | inbound | Last: it locks this computer's login and password for 5 minutes |
| 6 | notes | Write the verdict and any FAIL into `README.md` |

OTA install (`featuretest --ota-install --ota-switch`) is not in the suite: it
reboots the node twice, and it needs a GitHub release to point at. Run it alone,
with a person watching the unit. The install phase checks the release before it
posts the install: a normal latest release, one asset named `esp32-allstar.bin`,
a tag above the running version, and the asset's own version equal to the tag. A
bad release stops it before anything is flashed.

A longer 8-link hold is still a separate run (`soak8.py --minutes 120 --com COM28`).
Start it at 18:30 or later, and let runs longer than 2 h go overnight. The suite
proves 10 minutes on each pass; it does not replace a night soak.

The limits in this plan are starting points. If a run shows that a limit is wrong,
change it and keep the log that shows why.

## How long each test takes

| Test | Time |
|---|---|
| `featuretest --sched` | about 3 minutes (it waits for a live entry) |
| `featuretest --voice` | about 5 s |
| `featuretest --audio-listen` | about 10 s |
| `inboundtest` without a phone | about 40 s |
| `inboundtest` with the password limit | about 60 s, then 5 minutes locked out |
| `loadtest --quick --abuse` | 1 to 4 minutes |
| `loadtest --quick` | about 2 minutes |
| `test_otarelease.py` (release gate) | about 5 s |
| `featuretest --ota` | under 1 minute if GitHub answers |
| `featuretest --ota-install --ota-switch` | 10 to 30 minutes |
| 8-link soak in the suite | 10 minutes |
| Whole suite, default | about 16 minutes |

## Stop rules

- A FAIL is a result. Write it down and go on.
- A reboot, a watchdog reset, or a node that stops answering: stop the block,
  copy `loadtest-console.log` into `docs/testruns/`, and note the uptime at the
  last answer. Do not restart the block on a sick node.
- After the phone password test, do not log in from this computer for 5 minutes.
  The existing session still works.
- Before a block that links public nodes, check that their owners know.
