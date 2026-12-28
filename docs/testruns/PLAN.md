# Test plan

How to run the whole test set on node 634936 (10.80.211.251), in an order that
keeps the risky tests late. Results go into [`README.md`](README.md), next to the
run logs. The scripts are:

- [`tools/loadtest.py`](../../tools/loadtest.py) — memory, HTTP and audio load, `--abuse`, soak.
- [`tools/linktest.py`](../../tools/linktest.py) — link quality, churn, `max_links`.
- [`tools/inboundtest.py`](../../tools/inboundtest.py) — calls dialing in, password limit (calls and registrations), password-leak check, NEW flood.
- [`tools/aredninbound.py`](../../tools/aredninbound.py) — real inbound links from AREDN mesh nodes, by hand; see [`AREDN-INBOUND.md`](AREDN-INBOUND.md).
- [`tools/featuretest.py`](../../tools/featuretest.py) — dashboard audio, OTA, scheduler, voice.
- [`tools/cattest.py`](../../tools/cattest.py) — CAT radio control and TCP pass-through, with a radio on the CAT jack (`--cat`).
- [`tools/soak8.py`](../../tools/soak8.py) — 8 links, HTTP and websocket load, audio, no reboot.
- [`tools/suite.py`](../../tools/suite.py) — runs the blocks in order and gives one verdict.
- [`tools/test_otarelease.py`](../../tools/test_otarelease.py) — the OTA release contract, offline (the suite runs it first).

Run one script at a time. Each one changes links, sockets or the boot slot.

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
   - free internal RAM is above 20 KB. The 0.4.0 image idles near 28 KB
     with the CAT radio on (the 12-16 image idled near 40 KB; the gate limit
     was lowered on 2026-12-19 to fit the current image).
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
answers. `--cat` adds the CAT control block (needs a radio on the CAT jack);
`--cat-freq MHz` picks its test frequency (default 14.074); `--cat-soak-minutes N`
sets its soak length (default 1, `0` skips the soak). `--cat-no-detect` skips
Detect radio: on the breadboard with a G90 the jack has no MOSFET inverters
and Detect says the tip is held low, so use it there. `--cat-tune` runs the
Tune action, which makes the radio transmit a carrier: dummy load only.
`--cat-soak-burst-every N` adds a 10-command burst and a TCP garbage pass
every N minutes of the CAT soak.

The release gate runs first and needs no node or network: `test_otarelease.py`
checks the contract against a local fake GitHub. Its output goes to the suite log
and to `docs/testruns/<date>-release-gate.log`.

| # | Block | What it proves | Time |
|---|---|---|---|
| 1 | release gate | 8 offline cases: no release, draft, prerelease, old tag, wrong asset, extra asset, stale image, good release | 5 s |
| 2 | health gate | three status reads: no reboot, same reset reason, internal RAM above 20 KB | 10 s |
| 3 | feature tests | dashboard audio, OTA slot read, live scheduler entry, voice pack | about 3 min |
| 4 | CAT control (with `--cat`) | radio control, power readback, tuner switch and (with `--cat-tune`) Tune, TCP pass-through, boundary values, command bursts, concurrent requests, TCP churn and garbage, no-radio and wrong-setting faults, and a soak with optional bursts; settings, tuner and radio state put back | about 3 min |
| 5 | misuse and load | 10 bad bodies, 9a–9g abuse: floods, socket churn, `max_links`, link-code refusal; no reboot | about 3 min |
| 6 | 8-link audio soak | 8 links up, HTTP and websocket load, a 10 s tone to the parrot every minute; no reboot, uptime up, `/api/status` answers every sample, 0 audio overruns, unbroken echo | 10 min |
| 7 | link and audio (with `--links`) | two links, 5 tone round trips through 1997 | about 3 min |
| 8 | link quality (with `--links`) | 10 min of link and audio checks | 10 min |
| 9 | inbound calls | refusals, NEW flood, phone MD5 login, 5-password limit; runs last because it locks this computer for 5 min | 1 min |

A failed block stops the run unless the node still answers. The exit code is 1 if
any block fails, so `python tools/suite.py …` is the pass/fail answer.

### What the 8-link soak asserts

- all 8 links up at the start, never fewer than 7 at any sample, each steady link
  up in at least 90 % of the samples, and all steady links up in the last sample.
  55553 is a public parrot node that hangs up after about 10 minutes by design:
  it is dialed again every time it leaves, and its gaps are reported but do not
  fail the block. Mark another such node with `--reconnect NODE`. A drop of two
  links at once, a steady link under 90 %, or a steady link down at the end fails
  the block;
- uptime never drops, the reset reason never changes, and uptime grows by at
  least 90 % of the wall time, so a reboot fails the block;
- `/api/status` answers at least 99 % of the samples (one quick retry per sample; 2
  misses are always allowed), and is never silent for more than 60 s;
- `audio_overruns` does not change and internal RAM stays above 8 KB;
- at least 99 % of the tones key the parrot and come back with at least 8 s of unbroken
  audio, and a pause over 2 s ends a stretch (1 miss is always allowed);
- under 5 % lost frames for the parrot link, and a clean console with `--com`.

It puts `max_links` and the links back at the end, on success and on failure.

A node that is down at the first dial fails the block with its name and the node's
reason. That is a test-environment fault, not a firmware limit: the firmware has
10 link slots, and the block uses 8.

## Misuse: `loadtest.py --abuse`

One opt-in phase for misuse traffic, off by default. It runs as phase 9, before
the soak, and pauses the status sampler while it runs, so a stall it causes is
not counted as an unreachable node. It waits 5 s at the end for the node to free
the sockets it left.

    python tools/loadtest.py --host 10.80.211.251 --password … --abuse

| Step | What it sends | PASS when |
|---|---|---|
| 9a | 10 bad bodies to `/api/config` and `/api/sched`: not JSON, null, array, wrong types, duplicate keys, 200-level nesting, 6 KB string, 16 KB junk, over the 16 KB cap, empty | Every answer is below 500, and the node answers `/api/status` after |
| 9b | 12 calls that need a login, with no cookie: config read and write, OTA info, logs, schedule, voice list and delete | Every call gets 401 or 403 |
| 9c | 3 wrong passwords | Every one is refused (this stays under the limit of 5 per address) |
| 9d | 5 more logins (the node keeps 4 sessions) | Status still answers after the oldest session is pushed out |
| 9e | 8 clients that read 16 bytes and then stop, held 10 s | The node closes at least one of them, and `/api/status` answers while they are held |
| 9f | 20 websocket handshakes | The node refuses or closes some, keeps at most 5 open (`WS_MAX`), and `/api/status` answers while they are held |
| 9g | Fill the table with the links already up, or with one static peer; set `max_links` to that count, then dial another static peer, then give it one slot more | The peer gets `no free link (limit is N)` from the link code, then links up with one slot more, so its name resolves; `max_links` goes back and only the links the step made are dropped |
| 9h | 2 KB junk OTA image (needs `--abuse-danger`) | Answer is 400 to 499, and the running firmware stays |

`--abuse-danger` also sends `/api/reboot`, `/api/factory_reset`, `/api/ota/install`
and `/api/ota/switch` without a login, and runs 9h. Without the flag these are
skipped and noted in the log. Use it only when you can reach the unit if it goes
away: a pass there is not certain.

## Feature tests: `tools/featuretest.py`

Four opt-in phases for user features that no other run touches. Nothing runs
without its flag.

    python tools/featuretest.py --host 10.80.211.251 --password … --audio-listen --sched --voice
    python tools/featuretest.py --host 10.80.211.251 --password … --ota
    python tools/featuretest.py --host 10.80.211.251 --password … --ota-install --ota-switch

| Flag | What it sends | Pass when |
|---|---|---|
| `--audio-listen` | 4 dashboard websockets send `L1`, then one closes and a 5th asks | The first 3 are accepted, the 4th gets `{"busy":true}`, and the slot works again after a close |
| `--ota` | Slot read, GitHub update check, two 2 KB junk uploads at the same time | Both uploads get 4xx, none is accepted, and the running version is unchanged |
| `--ota-install` | Check the release, `POST /api/ota/install`, then poll the progress | State `done`, the node reboots and comes back, and the version changed |
| `--ota-switch` | With `--ota-install`: `POST /api/ota/switch` | The node comes back on the old version (rollback works) |
| `--sched` | Read, `preview`, one real entry 3 minutes out (`*806`), then a bad entry and 21 entries | Preview times are future and sorted; the live entry runs with result `ok` and is deleted; both bad saves answer 400 and the stored list is unchanged |
| `--voice` | A 1 s clip for node 999999, list, delete; a clip, a pack and a delete over the limits | The round trip works, the over-limit uploads answer 400 before the body, and names and used bytes return to their old values |

If the clock is not set, or the first entry runs after boot, the preview has no
next time: that is reported as a warning, and the refusal checks still run.

`--sched` saves one entry only when the schedule is empty. It uses `*806`
(disconnect all, and there is nothing to disconnect), 3 minutes ahead, waits for
the node's own `result: ok`, then deletes it. A schedule that already has
entries is not touched. The live run is a warning when the clock is unset, the
time is within 3 minutes of midnight, a link is up (`*806` would drop it), or
`*806` is not in the command table.

Safety: `--voice` only adds and removes node 999999, and skips if such a clip
already exists. `--ota` never flashes a good image. `--ota-install` is the slow,
risky one: it needs internet on the node and a unit you can reach.
`--ota-install` checks the release first (`tools/otarelease.py`): normal latest
release, one asset named `esp32-allstar.bin`, tag above the running version, and
the asset's embedded version equal to the tag. A bad release stops it before the
node installs anything. The gate has its own fixture test, which needs no node
or network: the suite runs `tools/test_otarelease.py` first on every pass. It
covers no release, prerelease, draft, old tag, wrong asset, extra asset, stale
image and a good release (`2026-12-14-ota-release-check.log`).

## Inbound calls: `tools/inboundtest.py`

Every other run dials out. This one sends raw IAX2 to UDP 4569 and prints the
node's own answer to each call. The web login is only for the health checks.

    python tools/inboundtest.py --host 10.80.211.251 --password … \
        --phone-user bob --phone-pass secret

| Test | Pass when |
|---|---|
| Unknown caller (node 999999) | REJECT `Address does not match node registration` |
| Wrong node number (node 1) | REJECT `No such node` |
| No caller number | REJECT `Calling node number missing` |
| GSM-only codec | REJECT `No compatible codec (ulaw required)` |
| Phone login | AUTHREQ with a challenge, then ACCEPT after MD5(challenge + password); the link shows in `/api/status` and clears after HANGUP |
| Flood, 300 bogus NEW frames | The node answers `/api/status` after, uptime did not go back, reset reason is the same, and links return to the count before the flood |
| 5 wrong passwords | All 5 are refused, and the next try is refused with `Too many attempts, wait 5 minutes` before any challenge |

The flood shapes are: unknown caller, unknown user, cut-short datagram, junk
payload, IE length past the end, 1200-byte datagram, and a random type and
subclass.

The password phase runs last, because it locks this computer's address for 5
minutes, the web login too. The flood fills inbound link slots for 15 s each, so
the script stops if the node has links up unless you add `--allow-links`.
Without `--phone-user` the login and password tests are named as skipped: a
phone account must exist in the node's settings.

## CAT control: the radio on the CAT jack

`tools/cattest.py` tests radio control and the TCP pass-through end to end.
It needs a radio wired to the CAT jack and Settings > CAT port set to it (a
G90 on the breadboard: see [`../breadboard.md`](../breadboard.md)).
The suite runs it only with `--cat`, after the feature tests and before the
misuse block. `--freq` picks the test frequency in MHz. Without it, the block
uses a calling frequency for the selected radio profile: 14.074 when the
profile has 20 m, else 146.520 when it has 2 m, else the middle of its first
band. A `--freq` outside the profile bands stops the block before any change
and lists the profile's bands. In the suite, `--cat-freq` is passed through;
when it is not given, the block picks the calling frequency itself, for
example `python tools/suite.py … --cat --cat-freq 146.520` for a VHF or 70 cm
radio. `--soak-minutes N` sets the CAT soak (default 1; use 10 or more for a
long soak; `0` skips it). The suite passes `--cat-soak-minutes N` for the same
setting.

Safety: put the radio on a dummy load or a quiet frequency. The test changes
frequency and mode, sends low power and simplex where the model supports
them, and never keys the transmitter. It puts the radio's frequency and mode
back, and the CAT settings and pass-through back, at the end, on success and
on failure. The fault checks turn radio control Off and set a wrong baud rate
and CI-V address for a few seconds, then restore them. The override test
writes the node's radio profile override file (a bad file first, then a good
file that narrows one band around the test frequency) and puts the original
text back; it does not change the selected radio setting. Do not run it with
another script at the same time: the CAT jack and the radio must be free. A
true no-radio test (radio off or cord unplugged) needs a person at the bench.

What the block asserts:

- Settings: the selected radio profile id (`cat_profile`), label, baud rate,
  connection and CI-V address are read from Settings and shown in the log. If
  *Radio to control* is Off, the block runs *Detect radio* first.
- Radio answers and profile matches: `/api/status` has `cat.ok`, a frequency
  and a mode; the status label and capability bits (`caps`) match the active
  radio profile from `/api/cat/profiles`.
- Set frequency: `POST /api/cat` with a frequency, then the next poll reads
  that frequency back from the radio.
- Out-of-band frequency: a frequency outside the profile bands gets HTTP 409
  "frequency is outside this radio's bands" and the radio's frequency and
  mode do not change.
- Set mode: `POST /api/cat` with USB (LSB or CW if it was already USB) on a
  model with SSB, else FM (AM if it was FM), then the poll reads it back.
- Unsupported operations: each operation the model's capabilities lack gets
  HTTP 409 "not supported by this radio".
- Supported operations that are safe on the bench: low power, simplex shift,
  a 100.0 Hz tone and tone mode enc get HTTP 200; the status shows the tone.
  The tone and tone mode are put back.
- Power readback: on a CI-V profile with power, the lowest and highest watts
  are set and the polled status `power_w` must be within 1 W (2 W for a range
  profile of 10 W or more) of the value set.
- Tuner switch: on a tuner-capable profile, the tuner is turned to the other
  state and back, and the status `tuner` must read back 1 (off) or 2 (on).
  With `--tune`, `{"tune": true}` must get HTTP 200, the status must show 2 or
  3 (tuning), and the radio must leave tuning; the tuner switch then goes back
  to its original state. Without `--tune` the log says Tune was not sent.
- Boundary values and bad bodies: 33 bad API values just outside the limits
  (frequency 0, -1, 99 999 and 2 000 000 001 Hz; empty, lowercase and
  non-string modes; bad shifts, tones and power levels; memory -1, 10 001
  and 999 999; wrong types and empty bodies) each get HTTP 400. Seven
  malformed, deeply nested or over-16-KB bodies also get 400. The radio
  reading does not change. Bad settings (`cat_profile` 16 characters and a
  non-string, `cat_poll_ms` 249 and 10 001, `ser_baud` 8, `ser_line` 3,
  `ser_format` 3) get 400. Poll limits 250 and 10 000 ms are accepted, then
  the old poll setting is put back. On a tone-capable model the lowest
  (67.0 Hz) and highest (254.1 Hz) tones are accepted.
- Override file: the current `/api/cat/profiles/file` text is saved. A bad
  file gets HTTP 400 with a line number and the old profile stays active. A
  good file that narrows one band around the test frequency is accepted, the
  profile bands change, the test frequency is still accepted, and a probe
  frequency that was in the old band but is outside the narrowed band gets
  HTTP 409 "frequency is outside this radio's bands" and the radio does not
  change. The original override text (or clear state) is put back right after
  the override checks, and final cleanup tries again if that failed. If the
  node reports override state error or not_ready, or the file cannot be read,
  the test logs a WARN and skips it.
- TCP pass-through: turns the pass-through on if it was off, connects to the
  serial TCP port, sees `cat.paused` and `serial_client` in `/api/status`,
  gets 409 "a TCP client is using the serial port" for a command and for
  Detect radio, sends one poll query and gets the radio's reply, then closes
  and sees polling resume. The pass-through is put back as it was.
- Command burst: 30 commands in a row (frequency and mode alternating) all
  get HTTP 200, and the radio still reads the test frequency and mode.
- Concurrent requests: 4 workers send 32 commands while a fifth client reads
  `/api/status`; all commands and status reads get 200 and the radio still
  matches.
- TCP client churn and garbage: 20 quick connects, a second client replacing
  the first (the old socket closes), then protocol-safe garbage bytes on the
  pass-through. The listener and one poll query still work, and polling
  resumes with the radio on the test frequency and mode. The garbage frames
  cannot key the transmitter or change a memory: no CI-V frame is completed,
  ASCII commands are unknown, and Yaesu 5-byte frames use an unknown command
  byte.
- No-radio and wrong-settings faults: radio control Off makes `cat` disappear
  and a command gets 409 "radio control is off"; a wrong baud rate and, on a
  CI-V model, a wrong CI-V address show `cat.ok` false with "no reply from the
  radio"; invalid CI-V address text gives 409 "set the radio's CI-V address in
  Settings". After each fault the original setting is put back, and the radio
  answers on the test frequency and mode again.
- Soak (`--soak-minutes`, default 1): reads status about every second, sends a
  command every 3 s and one TCP poll query every 20 s. With
  `--soak-burst-every N` it also sends a 10-command burst and one TCP garbage
  pass every N minutes, and it logs a progress line every 30 min. It fails on
  a reboot, a changed reset reason, a missing status or command, a failed TCP
  query or burst, the radio stopping or changing frequency, or internal RAM
  below 8 KB.
- Detect radio: finds the radio and the message names it. A Xiegu answers
  CI-V as the Icom it imitates (a G90 as IC-7100), so that name is expected;
  the block gives the same result for any name and puts the saved settings
  back. On a breadboard wired straight to a G90, use `--no-detect`
  (`--cat-no-detect` in the suite): the jack has no MOSFET inverters and
  Detect reports that the tip is held low.
- Node health: uptime did not go back and the reset reason did not change.

Not in the block (check these by hand):

- True no-radio fault: turn the radio off or unplug its CAT cord, wait for
  `cat.ok` to go false with "no reply from the radio" (three polls), then
  reconnect. Polling must recover. Press *Detect radio* while it is off: it
  must say no radio answered, and the settings must not change.
- Radio power cycle during a poll: power the radio off and on while the test
  or dashboard polls it; the node must stay up and show the radio again after
  it boots. Check the radio display returns to the test frequency and mode.
- Wrong physical connection: with the radio on, select the wrong *Radio
  connection* or swap tip and ring; the node must show no reply, not key the
  radio and recover when the setting or wiring is put back.
- Memory recall: there is no readback, so the test does not send it.
- Radio profile bands (G90): 14.074 MHz is accepted, 146.520 MHz is refused
  with "frequency is outside this radio's bands", and the radio frequency
  does not change. Check the allowed TX bands under the tile's frequency
  field.
- Radio profile override persistence: save a good override that limits the
  G90 top band to 28-28.5 MHz; 29 MHz is refused without a reboot. A bad file
  shows its line number and keeps the old profile active. Reboot: the
  override is still active. Factory reset: the override is gone and built-ins
  are active.
- Radio profile override editing in Settings: the block tests the override
  file API and puts the original file back. Check custom profiles by hand
  in Settings > CAT port: copy a built-in, edit and save the copy, reload the
  page, delete it, then Delete all custom profiles.
- Built-in band edges and power against a real radio; mark the flagged rows
  in `docs/radio-profiles.md` as confirmed or fix them with
  an override.
- DTMF commands `*61`, `*66` and `*65`, and a password login when DTMF
  logins are set up. Unsupported controls and out-of-band frequencies answer
  `?`.
- The tile shows the new frequency and mode after a change, hides the buttons
  the profile has no command for, and shows the server message in the toast
  on a refused set.
- On an Icom, *CI-V transceive* is off (see the how-to).

Run it alone:

    NODE_PW=… python tools/cattest.py --host 10.80.211.251 --freq 14.074 --no-detect --soak-minutes 10

It prints PASS/FAIL for each check and one `RESULT:` line; exit code 1 means a
check failed. Record the result and the log in `README.md`.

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
11. For a CAT run: wire the radio to the CAT jack (G90 bench wiring in
    `docs/breadboard.md`), turn the radio on first, put it on a dummy load
    or a quiet frequency, and set Settings > CAT port (for a G90 on the
    breadboard: Xiegu G90, 19200, *3.5 mm (TX and RX), inverted*, CI-V address
    blank). The test never keys the transmitter, but it changes frequency,
    mode, and on some models power and tone. It also turns radio control Off,
    sets wrong baud/CI-V settings briefly, and writes a test override to the
    radio profile file before putting the original back. Keep a person at the
    bench for the manual cable and power steps.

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

With `--cat`, the suite runs the CAT control block after the feature tests and
before the misuse block. It needs the radio on the CAT jack; see CAT control
above. The block includes the stress and fault checks and a 1 min soak by
default; `--cat-soak-minutes 10` gives a longer soak. A full 10 min CAT soak
should be run with no other CAT or link test at the same time.

A longer 8-link hold is still a separate run (`soak8.py --minutes 120 --com COM28`).
Start it at 18:30 or later, and let runs longer than 2 h go overnight. The suite
proves 10 minutes on each pass; it does not replace a night soak.

### The unattended night run

For a night with no person watching, `tools/overnight.py` runs four phases: the
suite with `--links`, a long 8-link soak, a 2-link run with audio and PTT, and the
suite again. With `--cat` it runs five phases: both suites also run the CAT block
(with `--cat-no-detect` for the breadboard G90 wiring, and `--cat-tune` only on a
dummy load), and a long CAT soak with a burst and TCP garbage pass every
`--cat-burst-minutes` (default 5) runs between the load soak and the last suite.
It gives the long phases the time left before `--until` (default 08:00, or a date
and time such as `"2026-12-21 08:00"`), stops a phase that hangs at its deadline,
reboots the node after 10 minutes with no answer, and puts `max_links` and the
links back between phases. It writes
`docs/testruns/<date>-overnight-report.md` and rewrites it after every phase, so a
verdict is there at the end time even when something hangs.

    $env:NODE_PW = '…'
    powershell -NoProfile -ExecutionPolicy Bypass -File tools/start-overnight.ps1

The watchdog's restart is named in the report and in the phase log as the test's
own, so it does not read as a crash.

#### Both networks at once: is it the WiFi or the firmware?

With Ethernet and WiFi both up, a node on two networks can be watched on both
addresses at the same time. When only the WiFi address drops out, the node runs
and the WiFi path is at fault; when both drop out together, suspect the firmware.

    powershell -NoProfile -ExecutionPolicy Bypass -File tools/start-overnight.ps1 `
        -HostName <Ethernet address> -WifiHost 10.80.211.251

This night is phase 3 alone (1997 and 634930, audio, PTT), because the other phases
dial nodes that are not reachable over both networks. Before the start:

1. Settings > Network > Connection is *Ethernet, with WiFi as backup*, and the cable
   is in. The Node tile shows both addresses.
2. This computer reaches both addresses.
3. The static peers 1997 and 634930 have IP addresses, not `.local.mesh` names: name
   lookups go out through Ethernet, which does not know those names. Put the names
   back after the run.

The launcher checks 1 to 3 and starts nothing when one is missing
(`tools/overnight.py --host … --host … --check` runs the check alone). The node is
restarted only when both addresses are silent for 10 minutes. A fault on one network
is a WARN that names the address; a fault on both is a FAIL. The phase log ends with
the signal strength and ping results per hour, the WiFi drops seen on the console, and
every outage of 20 s or more.

The launcher starts the runner in a separate process, so it survives this window
closing. It takes `-Cat`, `-CatNoDetect`, `-CatTune` and `-CatBurstMinutes` (for
example `-CatBurstMinutes 2` for a harder CAT soak), and `-Until` with `-UntilDate`.
The runner keeps the computer awake against the idle sleep timer (it repeats the
request every minute and writes `keep awake: on` to the log). A power button press
or a lid close still sleeps the PC and cuts the run short, so leave the lid open.
The header of the script names every file it writes.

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
| `cattest.py` (CAT control) | about 3 minutes (includes 1 min soak) |
| `cattest.py --soak-minutes 10` | about 12 minutes |
| `featuretest --ota` | under 1 minute if GitHub answers |
| `featuretest --ota-install --ota-switch` | 10 to 30 minutes |
| 8-link soak in the suite | 10 minutes |
| Whole suite, default | about 16 minutes |
| Whole suite with `--cat` | about 18 minutes |

## Limits

| Check | Limit |
|---|---|
| `loadtest.py` status samples | 1 % may be missed, and always 2; no silence over 60 s (unchanged) |
| `loadtest.py` tones | 5 % may miss, and always 1 |
| `soak8.py` status samples | 1 % may be missed, and always 2; no silence over 60 s. A short silence no longer ends the soak |
| `soak8.py` tones and echoes | 1 % may miss, and always 1 |

A restart by the test's own watchdog is named as such and is not counted as a crash. The
10 min silence before it still fails the run.

### A PASS can hide a stall

`--audio` only fails below
95 % of tones keyed, and HTTP only fails below 99.5 % success and p99 5 s. One
stall in 76 531 requests stays inside both. Read the per-phase HTTP error line,
not only the final RESULT, when looking for this class of fault.

## Stop rules

- A FAIL is a result. Write it down and go on.
- A reboot, a watchdog reset, or a node that stops answering: stop the block,
  copy `loadtest-console.log` into `docs/testruns/`, and note the uptime at the
  last answer. Do not restart the block on a sick node.
- After the phone password test, do not log in from this computer for 5 minutes.
  The existing session still works.
- Before a block that links public nodes, check that their owners know.
