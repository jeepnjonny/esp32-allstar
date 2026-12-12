# Preset node configurations

Ready-made settings for common setups. Each file is a partial backup: load
it on the node with **System > Backup and restore > Restore** (choose the
file, check the list of changes, press *Apply restore*), the same way as a
backup made with *Download backup*.

| File | Port 1 | Port 2 | Front-panel mic |
|---|---|---|---|
| [01-radio-less-mic-node](01-radio-less-mic-node.json) | Off | Off | Talks to the network |
| [02-simplex-hotspot](02-simplex-hotspot.json) | Simplex hotspot, IDs | Off | Network and port 1 |
| [03-repeater-with-link-radio](03-repeater-with-link-radio.json) | Full-duplex repeater, IDs | Simplex RF link radio, IDs | Network and both ports |
| [04-dual-repeater](04-dual-repeater.json) | Full-duplex repeater, IDs | Full-duplex repeater, IDs | Network and both ports |
| [05-repeater-own-controller](05-repeater-own-controller.json) | Repeater with its own controller (it repeats and IDs) | Off | Network and port 1 |
| [06-dual-band-hotspot](06-dual-band-hotspot.json) | Simplex hotspot, IDs | Simplex hotspot, IDs | Network and both ports |

## What a preset changes, and what it keeps

A preset sets the same list of settings every time, so loading one preset
after another gives the same node as loading it on a fresh one:

- **Ports:** role, name, carrier detect, duplex mode, hang times, RX
  timeout, TX time-out, station ID on or off, stuck-COS lockout; for port 2
  also the start-up link, network audio, clear-channel wait and DTMF
  permissions.
- **Repeater and ID:** ID interval, idle ID, wait-for-a-gap, CTCSS with the
  ID, courtesy tone delay, the other-port courtesy tone.
- **Announcements:** on/off, which ports, wait-until-clear.
- **DTMF sources**, the front-panel mic and speaker routing, and the
  dashboard tiles.

It leaves alone everything that belongs to your station or your radios:
node number, callsign, CW ID text, network and WiFi, time zone, peers,
phone users, DTMF logins, passwords, the command table, macros, Quick
commands, courtesy tone sounds, the schedule, radio levels (RX and TX
gain), COS polarity, CTCSS tones, emphasis, radio control (CAT) and the
serial port. Check those in Settings after loading a preset.

On a new node, finish the setup page first (node number, callsign, WiFi),
then load the preset.

**Wiring assumed by all presets:** each radio's squelch (COS) output on its
mini-DIN pin 6, so *Carrier detect* is *COS pin*. If a radio has none,
change it to *VOX* or *CTCSS (firmware decode)* (section 6 of the
[user guide](../../docs/user-guide.md#6-setting-up-the-radio-ports)). Set
*COS active high* to match each radio, then set the levels with the RX
meter and the 10 s PTT test.

## The presets

### 01 Radio-less node with mic or speaker mic

No radio. A hand mic or Kenwood-style speaker mic in the front jack talks to
the linked nodes; the panel speaker (and the speaker mic's speaker) plays
the network. Both radio ports are off, so nothing transmits and no station
ID is needed. Commands work from the mic's keypad, phone apps, linked
nodes and the web page's *Send DTMF* tile.

Known limit: with both ports off the node has no transmitter to play
announcements and courtesy tones on, so the speaker doesn't play them
either. Link changes still show on the dashboard.

### 02 Simplex hotspot

One simplex radio on port 1. Duplex mode 1 (half duplex with courtesy
tones), as AllStarLink's usual simplex node, so a user hears a tone after
unkeying and knows the node heard them. Set duplex 0 for a silent hotspot.
The node sends the CW (or voice) ID every 9.5 minutes while in use.
Announcements play only for 2 minutes after a command (AllStarLink's
default), so a link dropping at night stays quiet.

### 03 Repeater with an RF link radio

Port 1 is a repeater with no controller of its own (receiver and
transmitter wired to the mini-DIN): the node repeats, sends courtesy tones
and IDs. Port 2 is a simplex link radio to another site, linked at start-up
as private node 1999 (`*1 1999` drops it, `*3 1999` links it again). Before
keying the link radio the node waits for the channel to be clear for 3 s.
The far site may use link and status commands only, not control-operator
commands. Network audio goes out on the link radio too; turn *Send network
audio to this port* off to keep the link to local repeater traffic.
Announcements go on the repeater only, as on a separate AllStarLink node.
Both transmitters ID, the link radio only when it has transmitted.

Put the two radios on different bands or use good filtering: a link radio
on the repeater's band desenses its receiver.

### 04 Dual repeater controller

Two repeaters, each with its own ID, linked to each other at start-up (port
2 as private node 1999), so a user on either one is heard on both and on
the network. Each port has its own hang time, RX timeout and TX time-out.
*Separate courtesy tone for audio from the other port* is on, so users can
tell when the last talker came from the other repeater. Announcements play
on both repeaters. Commands are accepted from both. To split them, `*1 1999`
drops the link between them.

Both transmitters send the same ID text (the callsign, or *CW ID text*);
the firmware has one ID text shared by the ports.

### 05 Repeater that has its own controller

The node plugs into an existing repeater controller's link or remote-base
port. The repeater repeats its own users and sends its own ID, so the node
only passes audio to and from the network: duplex mode 3 (full duplex, no
local repeat) and *The radio or repeater IDs itself*. Hang time is 0
because the repeater has its own. The node still sends its courtesy tones;
set duplex 0 if the controller's tones are enough.

### 06 Dual-band hotspot

Two simplex radios, for example 2 m on port 1 and 70 cm on port 2, linked
together at start-up so both bands and the network hear each other. Each
has its own ID and courtesy tones. Announcements go on both.

## Readings worth checking

These are the choices that a setting doesn't fix by itself:

- **Repeater TX time-out is 600 s** (the maximum) on full-duplex repeater
  ports. The firmware's TX time-out counts continuous transmitter time, and
  with a hang time a busy repeater stays keyed across many overs, so the
  usual 2 to 3 minutes would cut a normal conversation off. The RX timeout
  (*tot_s*, 120 s) is the AllStarLink-style time-out for one long talker.
  Simplex ports keep 165 s (one over at a time). The repeater-with-controller
  preset uses 300 s.
- **Port 2 as a second repeater or hotspot** uses role *Hotspot or
  repeater*; *Link radio* is only for a simplex link to another site (it
  adds the clear-channel wait and never repeats its own input).
- **Stuck COS lockout** is 10 minutes on every port that is on, off on
  ports that are off.
- *Panel speaker* is not in the presets: that setting is going away with
  the panel speaker switch (see [HANDOFF](../../docs/HANDOFF.md) FW-1), and
  a file naming it would then be refused.

## Checking the files

`make -C tests/host` loads every preset (and
[`../example-backup.json`](../example-backup.json), a full backup with
personal details replaced) through the firmware's own checks, the ones the
node runs on *Apply restore*. A setting renamed or removed in the firmware
fails the build until the presets follow.
