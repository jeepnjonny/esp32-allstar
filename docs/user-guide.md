---
title: esp32-allstar user guide
---

# esp32-allstar user guide

This guide covers firmware version 0.4. It explains how to set up and run
the node: first-time setup, connecting the radio, linking to other nodes,
the repeater controller, DTMF commands, phone apps, Ethernet, AREDN and
firmware updates.

> **Draft.** The firmware hasn't been run on the finished hardware yet.
> Levels, thresholds and some AllStarLink details may change after bench
> testing. Sections that depend on that testing are marked *(to confirm)*.

## Contents

1. [What the node does](#1-what-the-node-does)
2. [What you need](#2-what-you-need)
3. [Connections](#3-connections)
4. [First-time setup](#4-first-time-setup)
5. [The web interface](#5-the-web-interface)
6. [Setting up the radio ports](#6-setting-up-the-radio-ports)
7. [Front-panel mic and speaker](#7-front-panel-mic-and-speaker)
8. [Repeater controller](#8-repeater-controller)
9. [Linking to other nodes](#9-linking-to-other-nodes)
10. [DTMF commands](#10-dtmf-commands)
11. [Phone apps](#11-phone-apps)
12. [Networking: WiFi, Ethernet and port forwarding](#12-networking-wifi-ethernet-and-port-forwarding)
13. [AREDN mesh mode](#13-aredn-mesh-mode)
14. [Firmware updates](#14-firmware-updates)
15. [Backup, restore and reset](#15-backup-restore-and-reset)
16. [Status lights and button](#16-status-lights-and-button)
17. [Troubleshooting](#17-troubleshooting)
18. [Safety features](#18-safety-features)

Task-by-task guides for the more involved features are in
[How-to guides](how-to/). This guide keeps the overview; a how-to keeps the
steps for one task.

---

## 1. What the node does

The node is a complete AllStarLink node and repeater controller in one small
box. There is no Raspberry Pi and no Asterisk. It:

- connects up to two radios to the AllStarLink network: port 1 for a
  repeater or a simplex hotspot, port 2 for a simplex link radio to another
  site or a second hotspot,
- runs a repeater controller on each port, with hang time, courtesy tones,
  CW ID and timeout timers, or leaves those to a repeater that has its own
  controller,
- links to up to 6 other nodes at once (hard limit 10),
- accepts phone apps such as IAXRpt, Zoiper and DVSwitch Mobile,
- takes DTMF commands from the radio or from a hand mic on the front panel,
- has a front-panel speaker and mic jack, so it can also be used as a desk
  station,
- works on WiFi, on wired Ethernet with the included W5500 module, or on an
  AREDN mesh network.

## 2. What you need

- The node and a power supply (8 to 15 V DC, 12 V typical, or a 5 V USB-C
  supply).
- One or two radios with a data or accessory port (6-pin mini-DIN "data"
  jack, or a cable wired to your radio's accessory connector). Each radio
  provides audio, PTT and ideally a carrier detect (COS / squelch) signal.
- An AllStarLink node number and its node password, from the AllStarLink
  portal (allstarlink.org). Not needed for AREDN-only use.
- A phone or computer with a web browser, for setup.
- A network cable if you use Ethernet.
- Included in the kit: the W5500 Ethernet module, a speaker mic (K1 plug) and
  a radio cable (mini-DIN-6 male to male, or mini-DIN-6 to K1 for Kenwood
  and Chinese radios, add $10).

## 3. Connections

![Front and back panels](images/enclosure-panels.png)

*Panel sketch: the final enclosure may differ.*

| Connector | Panel | Use |
|---|---|---|
| DC jack (5.5 x 2.1 mm) | Back | 8 to 15 V DC, centre positive |
| USB-C | Front | 5 V power (no DC needed), first-time flashing and the debug console |
| Mini-DIN 6, port 1 (top socket) | Back | Radio port 1: audio in and out, PTT, squelch |
| Mini-DIN 6, port 2 (bottom socket) | Back | Radio port 2, the same signals |
| 3.5 mm CAT jack | Back | CAT control of a logic-level radio (Icom CI-V, FT-817 family, Xiegu), see [section 12](#cat-port-and-pass-through) |
| Ethernet | Back | W5500 Ethernet module (included) |
| K1 mic jacks (3.5 + 2.5 mm) | Front | Kenwood-style speaker mic or hand mic |
| CONFIG button | Back | See [section 16](#16-status-lights-and-button) |
| Green and red lights | Front | See [section 16](#16-status-lights-and-button) |
| Volume knob | Front | Panel speaker and speaker-mic volume |
| Panel speaker | Top | Built in |

If both DC and USB-C are connected, the node runs from DC.

**Radio port pinout.** Both ports are standard 6-pin mini-DIN data ports
and work at the same time, each with its own audio, PTT and COS.

| Mini-DIN pin | Signal |
|---|---|
| 1 | Audio to radio |
| 2 | Ground |
| 3 | PTT out |
| 4 | Receive audio, flat (often labelled 9600) |
| 5 | Receive audio, de-emphasized (often labelled 1200) |
| 6 | Squelch / COS in |

A 3-pin jumper next to each port picks pin 4 or pin 5 for receive audio.
Use pin 4 if the node should decode CTCSS itself. COS inputs accept 0 to
15 V logic. A radio without a data jack needs a cable from its accessory
connector to a mini-DIN plug. Which radios plug straight in is listed in
[Radio compatibility](radio-compatibility.md); radios without a data jack
need an [adapter cable](adapter-cables.md).

## 4. First-time setup

1. Connect the radio and power. The green light blinks fast
   after a few seconds: the node is in setup mode.
2. On your phone, join the WiFi network **ASL-xxxx** (no password). The
   setup page opens on its own. If it doesn't, browse to
   `http://192.168.4.1/`.
3. Choose an **admin password** (8 characters or more). You'll need it to
   log in from now on.
4. Pick your **WiFi network** and enter its password. If you're using
   Ethernet instead, plug in the cable and skip this; see
   [section 12](#12-networking-wifi-ethernet-and-port-forwarding).
5. The node joins your network. Reconnect your phone or computer to that
   network and browse to **http://allstar-node.local/** (the name follows
   *Hostname* under Settings > Network). Some Android phones and older
   Windows PCs don't support `.local` names; then find the node's address
   in your router's list of connected devices, or key **\*05** on the
   radio and the node says its IP address (in CW without the word pack).
6. Log in.
7. On **Settings**, fill in at least:
   - *Node number* and *Node password* (from the AllStarLink portal),
   - *Callsign* (used for the CW ID),
   - the **Port 1** section, and **Port 2** if a second radio is connected
     (see [section 6](#6-setting-up-the-radio-ports)),
   - the **Repeater** section (see [section 8](#8-repeater-controller)).
8. On the dashboard, *Registration* should show *registered* within a few
   minutes.

The setup network comes back on its own if the node can't reach any network
for 3 minutes, or when you hold the button for 5 seconds.

## 5. The web interface

The page has four tabs. On a phone they sit in a bar along the bottom.

| Tab | What's there |
|---|---|
| Dashboard | Tiles you choose: connect, send DTMF, quick command buttons, connected links, radio and front-panel lights and meters, node status, control operator switches, recent link activity |
| Wizard | A step-by-step check of one radio port: jumpers, receive level, transmit level with the 10 s test tone, then a summary. While it runs, the node is in radio test mode (see [section 6](#6-setting-up-the-radio-ports)) |
| Settings | Every setting, in twelve sections (below), with a search box |
| System | WiFi, admin password, PTT test, firmware updates, backup and restore, diagnostics, restart |

![Dashboard](images/web-dashboard.png)

**Help.** The *Help* button at the top open this guide in a new tab on the
node. It needs a login. The node's copy shows this guide only: the pictures
and the links to the how-to guides are on GitHub.

**Listen.** The *Listen* button at the top right plays what the node's
speaker plays (radio receive, links, tones, and the front-panel mic while
it talks) in your browser, on any tab, about a quarter second behind. The
panel volume knob doesn't affect it; use your phone or computer's volume.
It needs a login, and up to three browsers can listen at once. It is
listen-only: browsers allow the microphone only on HTTPS pages, and the
node serves plain HTTP. To talk from a phone, use a phone app
([section 11](#11-phone-apps)).

**Dashboard tiles.** Press *Customize dashboard* at the bottom of the
dashboard to choose the tiles and their order: switch a tile on or off and
move it with the arrows, then *Save layout*. The layout is stored on the
node, so every browser sees the same dashboard. A new node shows Connect,
Send DTMF, Connected nodes, Port 1, Port 2, Front panel and Node. The tiles
that control the node need a login.

| Tile | What it does |
|---|---|
| Connect | Link to a node (transceive, monitor or permanent), or drop all links. The list above the field holds your last eight connects (kept in that browser) and your static peers, by name. |
| Send DTMF | Run a command on this node, or send digits to a connected node. Your last five sends are buttons, to send again with one tap (kept in that browser). |
| Quick commands | Your own one-tap buttons (up to 6), such as *Parrot test*. Set them in Settings > DTMF commands > *Dashboard buttons*. |
| Connected nodes | Each link with its mode, direction, time connected, RX/TX lights, network stats and a Disconnect button |
| Port 1, Port 2 | The port's name (and port 2's link), activity lights (COS, CTCSS or VOX, RX, PTT, faults, stuck COS) and RX/TX meters |
| Front panel | Mic PTT, panel speaker, mic and speaker meters |
| Node | Uptime, firmware, network, registration, free RAM |

These tiles are off until you add them:

| Tile | What it does |
|---|---|
| Control operator | The \*9xx switches, DTMF login and link activity timer; red when not at the usual setting |
| Recent link activity | The last link connects, drops and refusals |
| Audio spectrum | (login) A live spectrum and waterfall of the node's audio, worked out in your browser from the Listen stream, so the node does no extra work. Pick the speaker mix, or port 1 or port 2 RX *before filters* (after RX level and de-emphasis, before the 300 Hz high-pass), so CTCSS tones and hum show. Views: 0 to 4 kHz (voice), 0 to 1 kHz (hum), 0 to 300 Hz (CTCSS, with the nearest standard tone). The audio is 8 kHz, so 4 kHz is the top. While the spectrum shows a port, *Listen* plays that port too, in every browser listening. |
| Audio levels | Port, mic and speaker levels in dBFS with a peak hold; red from -3 dBFS, with a count of clips since the tile opened |
| Link quality | For each connected node: round trip, jitter, packet loss (last minute and total), buffer, and a round-trip graph |
| Activity | Who keyed, when and for how long (the last 24 key-ups since restart, and a 10-minute strip); while a port is receiving or transmitting, the seconds left before its time-out |
| Node health | Supply voltage, WiFi signal, free memory, CPU load per core and uptime, with graphs of the last hour |
| DTMF log | (login) The last 16 commands: from where (radio, web, link, scheduler...), the digits and what ran or why it was refused. A DTMF login's secret digits show as x. |
| Radio control | (login to change) The frequency and mode of the radio on the CAT port, with a frequency field, ±1 kHz and ±100 kHz step buttons, and buttons for mode, shift, tone, power, memory and, on a radio with a built-in tuner, a tuner switch and a Tune button (Tune makes the radio transmit a carrier while it tunes). The allowed TX bands for the radio profile show under the frequency field. Buttons the radio has no CAT command for are hidden. |
| Scheduler | (login) The next three scheduled runs, and a note when the scheduler is off until a restart |

<img src="images/web-dashboard-phone.png" alt="Dashboard on a phone" width="260">

**Settings** are in twelve sections: *AllStar node*, *Network*, *Port 1*,
*Port 2*, *ID*, *Announcements and voice*, *Courtesy tones*,
*Front panel*, *DTMF commands*, *Scheduler*, *Peers and access* and
*CAT port*. On a computer they are a list down the left side; on a phone
the list opens each section on its own. Settings most people never change
are folded under *Advanced* at the bottom of their section. Type in *Search
settings* to find a setting by name from any section. Grey hints under
each setting explain it, and settings that don't apply to your choices are
hidden.

When you change anything in a section, a bar appears with *Save* and
*Discard*; it saves everything in the section at once, lists and passwords
included. Leaving with unsaved changes asks first. Changes to the network
settings take effect after a restart, and the page tells you when one is
needed. If a value is out of range, the setting is marked in red and
nothing is saved.

**Login.** After 5 wrong passwords from one device, that device has to wait
5 minutes; other devices can still log in. Changing the admin password logs
out every other browser.

To let people see the dashboard without logging in, turn on *Read-only
dashboard without login* under Settings > Peers and access. Visitors see
the tiles you chose, without the ones that control the node.

## 6. Setting up the radio ports

Each port has its own section, **Settings > Port 1** and **Settings >
Port 2**, with the same radio settings. Give each port a *Name* such as
"2 m repeater" or "Link to Mt. Ord"; the dashboard shows it.

![Settings, Port 1 section](images/web-settings-radio.png)

**Carrier detect.** How the node knows someone is transmitting:

| Choice | Use when |
|---|---|
| COS pin | The radio has a squelch or COS output on mini-DIN pin 6. Best choice. Set *COS active high* to match the radio. |
| CTCSS (firmware decode) | The node listens for the tone itself. Needs flat audio (jumper on pin 4). Set *CTCSS decode tone*. |
| VOX | No squelch signal at all. Set the *VOX threshold* just above the noise. |
| None | Receive is ignored (for testing). |

With COS you can also require the CTCSS tone, so carriers without the tone
don't open the port. With flat audio (pin 4), turn on *De-emphasize RX
audio*. It is a 6 dB per octave low-pass that undoes the transmitter's
pre-emphasis, so speech sounds natural instead of bright. A radio that
already de-emphasizes its receive audio (pin 5) needs it off.
*Pre-emphasize TX audio* does the reverse, for a radio that expects
pre-emphasized transmit audio.

**Levels.**

1. *RX gain*: talk into the radio while watching the port's RX meter on the
   dashboard. Adjust until normal speech peaks around -12 dBFS.
2. *TX gain*: on the System page, run that port's **10 s PTT test**. It
   transmits a 1 kHz tone at a fixed level. With a deviation meter on the
   radio, adjust *TX gain* until the deviation matches your channel. The
   firmware sets no deviation figure.

Step-by-step: [Tune the audio levels](how-to/tune-audio-levels.md).

**CTCSS encode.** To send a tone with your transmissions, set *CTCSS encode
tone*; it is mixed into the transmit audio. *CTCSS encode level* (default
-20 dBFS) sets its level, and *TX gain* does not change it, because the tone
is added after the limiter. A radio that makes its own tone needs nothing
here.

**Stuck COS lockout.** If a port's carrier stays up longer than the set
time (10 minutes by default, 0 turns it off), the node ignores that port
until the carrier drops, so a radio with its squelch left open can't hold the repeater and
the network. The port's tile shows *STUCK COS* meanwhile.

### Port 1: repeater or hotspot

Pick the *Duplex mode* for what is on port 1:

| What's connected | Duplex mode | Station ID |
|---|---|---|
| A repeater with no controller of its own (the node repeats) | 2 | This controller IDs |
| A repeater that repeats and IDs by itself | 3 (no local repeat); 0 if you want no courtesy tones from the node | The radio or repeater IDs itself |
| A simplex radio (hotspot) | 1 (with courtesy tones) or 0 | This controller IDs |

### Port 2: link radio or second hotspot

Set *Port 2* to:

- **Link radio** for a simplex radio that links to another site. The node
  waits for the channel to clear before keying it (*Clear-channel wait*,
  3 s by default), so both ends of the link don't talk over each other.
- **Hotspot or repeater** for a second local radio, set up like port 1.

Only duplex mode 2 repeats a port's own receive audio. A link radio and a
hotspot both use mode 0 or 1, so the node repeats nothing from that port
itself.

Port 2 behaves like a second AllStar node linked to this one, the way two
nodes on one AllStarLink server do. It has a private *node number* (1999 by
default), and the usual commands work on it:

| Command | Effect |
|---|---|
| \*3 1999 | Link port 2 (transceive): everyone hears everyone |
| \*2 1999 | Monitor: port 1 and the network hear port 2, port 2 hears nothing from here |
| \*808 1999 | Local monitor: only port 1 hears port 2 |
| \*1 1999 | Drop port 2 |

The permanent-link commands work on this number too: **\*811** drops port 2,
and **\*812**, **\*813** and **\*818** link it in monitor, transceive and
local monitor mode. Port 2 keeps no permanent flag, so these make the same
link as \*2, \*3 and \*808. **\*806** also drops port 2, and **\*816** links it
again in the mode it had. The private number is digits only, up to 6.

*At start-up* links port 2 when the node starts. While linked, port 2 shows
in the *Connected nodes* tile with a Disconnect button. *Send network audio
to this port* off keeps audio from other nodes off port 2, so it carries
port 1's local traffic only.

*Accept commands from port 2*, under Settings > DTMF commands beside the
port 1 switch, can ignore DTMF from port 2, accept every
command, or accept only linking and status commands (the default), so the
far site can connect nodes but not change control-operator settings. The
last choice still lets the far site use the user commands (ID, time,
version, last login, radio status) and the DTMF login codes \*A1 to \*A3.

Each port is its own transmitter, so each has its own ID timer, TX time-out
and RX timeout. A link radio IDs on its own schedule, only when it has
transmitted. By default announcements (link connects, command replies) go
on port 1 only, as they would on a separate ASL node; change *Announce on*
under Settings > Announcements and voice.

Use different bands on the two ports, or good filtering: a link radio
transmitting on the same band as the repeater's receiver will desense it.

Step-by-step: [Set up port 2 as a link radio](how-to/port-2-link-radio.md).

### Radio setup wizard (the Wizard tab)

**Wizard** in the menu steps through setting up one radio port. Choose
the port and what is connected (*Port*), check the audio and gain jumpers
and the TX pad switch (*Jumpers*), set the receive level and carrier detect
(*Receive*), set the transmit level with the 10 s PTT test tone (*Transmit*),
then see the results (*Finish*). The wizard shows live RX and TX meters, the
raw COS pin state and the PTT readback. Each step saves the settings you
change. Run the wizard again at any time to check your settings or change
radios.

While the wizard runs, the node is in **radio test mode**: links drop, repeating
and ID stop, DTMF commands are ignored, and scheduled runs that fall due are
skipped (a pause of a minute or so may still catch up). The meters, raw COS
pins and PTT test still work. Safety features stay on: the TX time-out, PTT
readback and heartbeat gate are not changed. The PTT test refuses a port
that is off. A station ID owed for traffic before setup, or for the test
tones, still goes out once radio test mode ends.

Only the browser window that started radio test mode can change or end it. Other
windows and other logged-in browsers see a banner and are read-only (they
can look, but saving settings or using controls is refused) until setup
mode ends.

Each step saves your changes when you move to another step (Next, Back or
the step buttons). The TX gain buttons (-3, -1, +1, +3 dB) apply at once,
also while the test tone plays.

Radio test mode ends when you press **Finish and leave test mode**, press
**Leave test mode**, or open another page. If the page closes, the phone
sleeps or the network drops, the page stops its keep-alive message and the
node leaves radio test mode after 3 minutes. A test tone in progress stops too.
Permanent links and the port 2 link come back when radio test mode ends.

Port 2 follows its settings at once (from the wizard or Settings): turning
it off drops its link, and turning it on or changing **At start-up** links
it in that mode (after radio test mode ends, if it is on). **Stay
disconnected** leaves a link made by hand alone.

After the first-run setup, **Log in and set up a radio** opens this wizard.

## 7. Front-panel mic and speaker

Under **Settings > Front panel**:

- *Microphone*: turn it on when a hand mic or speaker mic is plugged in,
  or off to ignore the mic jack. The panel speaker still plays either way.
- *Mic PTT wiring*: leave on *Detect automatically* unless PTT misbehaves.
- *Mic gain* sets the level of the front-panel mic. The Mic meter on the
  dashboard shows it.
- *Panel speaker* turns the built-in speaker on or off. DTMF **\*01** and
  **\*02** do the same. A plugged-in speaker mic's speaker always plays.
- *Speaker plays* picks what the speakers play: the network and both
  ports (the default), the network with one port, the ports only, one port
  only, or nothing.
- *Mic talks on* picks which radio ports transmit the mic. It always goes
  to linked nodes.

The **volume knob** on the front panel sets both the panel speaker and a
speaker mic's speaker.

Pressing the mic's PTT transmits on the chosen ports and to all links, like
a local user. DTMF keyed on a hand mic with a keypad works as commands.

## 8. Repeater controller

Duplex mode and hang time are set for each port, under **Settings > Port 1**
and **Port 2**. The ID settings are under **Settings > ID**; courtesy tones
under **Settings > Courtesy tones**.

**Duplex mode.**

| Mode | Behaviour |
|---|---|
| 0 | Half-duplex node. No courtesy tones. For simplex link radios. |
| 1 | Half-duplex with courtesy tones. |
| 2 | Full-duplex repeater. Local users are repeated. The normal choice for a repeater. |
| 3 | Full duplex, but local users aren't repeated (link-only audio). |
| 4 | Full duplex, courtesy tone only. |

**Hang time** keeps the transmitter up after a user unkeys, so the next
person can reply without the repeater dropping. \*919 switches to the
*Alternate hang time* until \*920 or a restart.

**Courtesy tones** play after a user unkeys: one tone for local users and
another for link users, so listeners can tell where the last talker was.
Edit them on the **Courtesy tones** page, where each tone is a card that
opens when you click its title. Each tone has up to 4 segments,
and a segment can be two tones at once. *Courtesy tone delay* sets the pause
before the tone.

**CW ID.** The node identifies at the *In-Use ID interval* (default 9.5 minutes)
while it's in use, and waits up to *Wait for a gap before ID* seconds for a
pause so it doesn't talk over someone. *CW ID text* defaults to the callsign. Set the speed, pitch and level to taste; one setting, *CW / tone level*, sets both the CW and the courtesy tones. **\*711** sends the ID
right away.

The in-use ID never goes more than 10 minutes after the last one: if the
interval plus the wait would pass 10 minutes, the wait is cut short and the
ID goes out over the talker.

*Idle ID interval* adds a second timer: when nothing has been on the air for
that long, the node IDs anyway. 0 (the default) turns it off; the FCC only
requires the in-use ID.

*Send CTCSS with the in-use ID* and *Send CTCSS with the idle ID* choose
whether the encode tone (and the CTCSS encode pin) stays on during each kind
of ID. With it off, listeners using tone squelch don't hear the ID. If the
ID has to go out over a talker, the tone stays on so their audio isn't cut.

### Announcements

<a id="announcements"></a>Under **Settings > Announcements and voice**. With the
word pack loaded (see [Voice](#voice)) the node speaks its announcements
the way AllStarLink does, from the same recordings. Without it, or with
*Announce in* set to CW, it sends them in CW:

| Event | Voice | CW |
|---|---|---|
| A link this node called comes up | "node 2000 connected to node 1999" | **2000 CON** |
| A link drops (after \*806 only the done tones / **R**) | "node 2000 disconnected" | **2000 DIS** |
| A connect fails | "node 2000 connection failed" | **2000 FAIL** |
| Already linked, directly or through another node | "already connected" | **ALREADY** |
| A command is done | two 1 kHz beeps (AllStarLink's) | **R** |
| A command is unknown or not allowed | | **?** (CW in both) |

Status replies follow the same pattern: in voice, \*80 says "good
evening, the time is nine fourteen p m", \*81 / \*82 link status says
each node and "transceive", "monitor", "local monitor" or "connecting"
("repeat only" with no links), and the control switches spell out
AllStarLink's words, such as "T O T D I S".

*Announcements* has three choices, as AllStarLink's `telemdefault`:
*Off*, *On*, or *Only after a command, for 2 minutes* (the AllStarLink
default). With the last one, a command from the radio, a linked node or
the web page turns announcements on for 2 minutes, so you hear its
result, and a link dropping on its own at 3 AM stays quiet. \*933,
\*934 and \*935 change this until a restart.

*Wait until nobody is talking* holds announcements until the channel is
clear. Otherwise an announcement goes out over a talker, *Level over a
talker* dB quieter. The ID and courtesy tones are not announcements: they
always go out.

### Voice

<a id="voice"></a>Voice needs the **word pack**, `words.pak`: Asterisk's
English prompts for digits, letters and numbers
(recorded by Allison Smith, CC BY-SA 3.0) and AllStarLink's own phrases
("connected to", "node", ...; GPL-2.0). These recordings are not part of
the firmware. Download `words.pak` from the latest release on GitHub:
https://github.com/jeepnjonny/esp32-allstar/releases/latest/download/words.pak
It is about 1.5 MB. To build it yourself instead, run
`python3 tools/voice/build_word_pack.py --download` (needs ffmpeg). Then in
**Settings > Announcements and voice > Word pack**, choose the file and
press *Upload*. *Hear the time* plays an
announcement on the front-panel speaker. *Credits and licenses* lists the
recordings' sources.

It is kept in the flash storage area, which has room for about 7.8 MB of
recordings. The pack itself can be up to 4 MB. The first time the node
starts, it prepares that area, which takes a minute or two (the node works
normally meanwhile).

**Voice ID.** Upload a recording of your ID (any audio file the browser
can play, up to 30 seconds) under *Voice ID recording*, and turn on *Voice
ID*. As in AllStarLink, when someone is talking at ID time the CW ID goes
instead. The browser converts the recording to the node's format (8 kHz
mono, peak at -3 dBFS).

**Node names.** Like AllStarLink's `nodenames` folder: upload a short
recording for a node number, such as "the Denver hub" for 2345, and
announcements say it instead of "node 2 3 4 5". Up to 32 names, 10
seconds each.

**Custom messages.** Upload up to 8 short recordings (30 seconds each)
under *Custom messages*. The scheduler's *Say* action plays them with the
phrase tokens `custom/msg1` to `custom/msg8`.

Step-by-step: [Set up voice announcements](how-to/voice-announcements.md).

*Voice level* sets the level of all voice audio.

**Timeouts.**

- *RX timeout timer*: a local user who talks longer than this stops being
  repeated until they unkey. 120 s by default, 10 to 170 s. \*908 turns it
  off until \*907 or a restart.
- *TX time-out* (default 120 s, 30 to 600 s): after this long keyed
  without a break, the transmitter stays off until whatever was keeping it
  up (a stuck carrier detect, a link that never stops talking, a held mic)
  has been quiet for 1 second. Then the node says "timeout" (in CW **TO**
  without the word pack) and works normally again. The dashboard shows
  *TX TIME-OUT* while it's holding.

### Scheduler

The scheduler runs things at set times: a DTMF command or macro, a voice
message, or a CW message. Open *Settings > Scheduler* to add entries (up to
20). Each entry has a name, a rule, and an action. *Add from a template*
starts from a ready-made entry, and *Import from rpt.conf* takes the
`[schedule]` and `[macro]` stanzas of an AllStarLink node.

**Rules**

- *Daily*: at a time of day, on the days you pick (tap the S M T W T F S
  chips, or use Weekdays, Weekends, Every day).
- *Every N minutes*: from 5 minutes to 24 hours, counted from midnight, so
  "every 30 minutes" runs at :00 and :30. Optionally only inside a window
  (07:00 to 22:00, or across midnight such as 22:00 to 06:00) and on chosen days.
- *At start-up*: a set number of seconds after the node boots.
- *Monthly*: on a day of the month, or on the 1st to 4th (or last) Sunday,
  Monday and so on.
- *Once*: on one date and time. The entry switches itself off afterwards.

Times are local time, using the time zone in *Settings > Network*.
The *Next runs* line shows when an entry will run, so you can check a rule.

**Actions**

- *Command*: up to 3 DTMF commands or macro codes, separated by spaces, for
  example `*81 *3123456`. They run as if keyed from the web page, so no DTMF login
  is needed, but the control operator switches still apply (a command to link is
  refused while linking is off).
- *Say*: a voice phrase, for example the time, a node name, or one of your
  custom messages 1 to 8 (uploaded under *Settings > Announcements and
  voice*).
  It needs the word pack.
- *CW*: text sent in CW.

Say and CW wait for a clear channel: nobody receiving on either port, no
audio from links, and the node not already sending. If the channel stays busy
for 2 minutes the message is dropped and the entry's result reads *busy*. They
are sent even when *Announcements* is off, but never while the transmitter is
disabled (DTMF \*903). Each entry shows its last run and result: *ok*,
*refused* (with the reason), *busy* or *waiting*. Use *Run now* to try an
entry at once.

**Missed runs.** If the node was off or had no clock at the time, the run is
skipped, not made up later. Turn on *Run after a restart* on an entry that sets a
state, such as "linking off at 22:00 and on at 06:00", and after a restart or
when the clock is first set the node runs the latest time it should have run in
the past 7 days.

**The clock.** The node gets the time from the network (NTP) when it is online.
With no internet it keeps the time across a restart, but not across a power
loss. Then the Scheduler page shows *Clock not set*; log in and the page sets
the node's clock from your browser (or press *Set from this browser*). A time
from NTP always replaces a browser time. If the node is registered with
AllStarLink (internet mode) and has no internet time, it takes the time from
the AllStarLink server's reply and shows the clock as *from the AllStarLink
server*. That is more trusted than the browser time and less than NTP, and a
clock that is already within 2 seconds is left alone. Until the clock is known, *At start-up*
entries still run, *Every N minutes* entries count from boot (ignoring their
window and days), and daily, monthly and once entries wait.

**Switching it off.** The *Scheduler on at start-up* setting and the switch on
the page turn it on or off for good. By DTMF, `sched_disable` (reply SKDIS)
stops it until the node restarts or `sched_enable` (reply SKENA) turns it on
again. These two commands have no default codes: add them under
*Settings > DTMF commands*. The dashboard's *Scheduler* tile (add it with
*Customize dashboard*; it needs a login) shows the next three runs and a
note when it is off by DTMF.

Step-by-step: [Schedule commands and messages](how-to/schedule-events.md).

Entries are included in *Download backup* and in a restore, and removed by a
factory reset.

## 9. Linking to other nodes

**From the web.** On **Connect**, enter a node number, or pick one from the
list of recent and saved nodes (your static peers, by the names you gave
them), and choose:

- *Transceive*: you hear them and they hear you.
- *Monitor only*: you hear them, they don't hear you.
- *Permanent*: transceive, and the node reconnects by itself if the link
  drops.

Connected links appear on the dashboard with their status, the time since
they last keyed, and link quality.

**At startup.** *Auto-connect node at boot* (Settings > AllStar node) links a
node every time the node starts, and relinks it if it drops.

**Inbound links.** Other nodes can link to yours when UDP port 4569 is
forwarded to the node (see [section 12](#12-networking-wifi-ethernet-and-port-forwarding)).
The node checks that each incoming node really comes from the address
AllStarLink lists for it. Inbound calls and phone registrations must also carry an IAX2 call token
(*Require IAX2 call tokens on inbound calls*, on by default), which blocks
spoofed calls; turn it off only for very old clients. You can limit who
links with the allow and deny lists, and set *Maximum links*.

To test your setup, link to the **parrot, node 55553**. It plays back what
you say.

**Link activity timer.** Like AllStarLink's `lnkactenable`: turn on *Link
activity timer* under Settings > AllStar node, and if nobody keys up on the
radio for *Link activity time* after a link connects, the node runs the
command you set (\*806, disconnect all, by default). It sends **LAT 30**
in CW 30 seconds before. The dashboard shows the time left. \*945 and
\*946 turn it on and off until a restart.

**Dropping a link on purpose** sends the other node AllStarLink's
`!!DISCONNECT!!` first, so a permanent link at that end doesn't redial.
This node does the same when the other end sends it.

## 10. DTMF commands

Key a command on the radio or the front-panel mic. A command ends with
**#**, or after 2 seconds without a key. The default commands are the ones
in AllStarLink's own `rpt.conf`, so they work the same as on an ASL node.
For example, **\*32000** connects to node 2000. Node **0** means the last
node a command named, so **\*10** disconnects it again.

| Command | Action |
|---|---|
| \*1 *node* | Disconnect a node (not a permanent link: use \*811) |
| \*2 *node* | Connect a node, monitor only |
| \*3 *node* | Connect a node, transceive |
| \*70 | Link status |
| \*711 / \*721 | Send ID now |
| \*712 / \*722 | Time of day (needs NTP) |
| \*713 / \*714 | Link status / full status |
| \*723 | Firmware version |
| \*725 | Last DTMF login |
| \*806 | Disconnect all links, permanent ones too |
| \*807 | Last node to key up |
| \*808 *node* | Connect a node, local monitor (heard here, not passed to other links) |
| \*811 *node* | Disconnect a node, permanent links too |
| \*812 *node* | Connect a node permanently, monitor only |
| \*813 *node* | Connect a node permanently, transceive |
| \*815 | Full status: all nodes, including the ones behind your links |
| \*816 | Reconnect what \*806 disconnected |
| \*818 *node* | Connect a node permanently, local monitor |
| \*902 / \*903 | Transmitter on / off. Off also refuses linking and incoming links. |
| \*907 / \*908 | RX timeout timer on / off |
| \*911 / \*912 | Linking commands on / off |
| \*917 / \*918 | User commands (ID, time, version) on / off |
| \*919 / \*920 | Alternate hang time / normal hang time |
| \*933 / \*934 / \*935 | Announcements on / off / only after a command |
| \*945 / \*946 | Link activity timer on / off |
| \*949 / \*950 | Refuse / accept incoming links |
| \*A1 *id code* | DTMF login (see below) |
| \*A2 / \*A3 | Login check (the done tones) / log out |
| \*01 / \*02 | Panel speaker off / on |
| \*03 / \*04 | Front-panel mic off / on |
| \*05 | Say the node's IP address (in CW without the word pack) |
| \*61 *MMM\*kkk\*o* | Radio control: set frequency, for example \*61146\*52\*3 (see [Radio control](#radio-control-cat)) |
| \*62 / \*63 *ttt\*t* | Radio control: CTCSS tone, for example \*62100\*0 |
| \*640 / \*641 | Radio control: tone squelch off / on |
| \*642 / \*643 | Radio control: CTCSS encode off / on |
| \*644 / \*645 / \*646 | Radio control: low / medium / high power |
| \*65 | Radio control: say frequency and mode |
| \*66 *m* | Radio control: mode 1 FM, 2 USB, 3 LSB, 4 AM, 5 CW, 6 data |
| \*60 *ch* | Radio control: recall memory channel |

\*4 is left free: on AllStarLink it is *command mode* on a link, which this
node doesn't have. The \*9xx switches last until the node restarts, as on
AllStarLink. The dashboard shows any that are not at their usual setting.
The \*9xx switches and the \*6x commands that change the radio are ticked
*Login* by default; \*65, which only reads the radio, is not.

**Updating from older firmware.** If you never changed the command table,
it moves to this layout by itself. If you did, your table stays as it is.
*Restore defaults* in Settings > DTMF commands loads the new layout.

**Replies.** In CW, commands answer **R** when done, **?** when the
command is unknown or not allowed (in voice: two beeps when done, CW **?**). Link status sends this node's number,
then each linked node and **TX** (transceive), **MON** (monitor), **LMON**
(local monitor) or **WAIT** (still connecting), or **RPT ONLY** with no
links. The control switches answer with AllStarLink's own words, such as
**TOTDIS** or **LNKENA**. See [Announcements](#announcements) for when
replies are sent.

**DTMF logins.** Anyone who can key your input can run any command. To
protect the control commands, add a login in Settings > DTMF commands: a
4-digit ID and a key for an authenticator app (Google Authenticator,
Aegis and so on). Press *Make a new key* after you save the ID, then add
the key to the app; the key is shown once. You can add up to 8 logins.
After that, commands ticked *Login* (the \*9xx switches and the radio
commands that change the radio, by default) need a login first: **\*A1**
and then the ID and the app's 6-digit code with no pause, for example
**\*A11234** and **482913** keyed as one string of 10 digits
(**\*A11234482913**), or end with **#**. A 2 second pause in the middle
ends the command. The login lasts until 5 minutes after the last command,
or until **\*A3**. Five wrong codes lock that ID out for a minute, and each
code works only once. The node's clock must be set: by NTP, or from your
browser when you log in to the web page. **\*A2** only answers with the
done tones; the *Control operator* tile shows who is logged in and the
time left. This is AllStarLink's TOTP login, with the same codes. With no
logins set up, every command works for everyone, as before. The web page
never needs a DTMF login.

Step-by-step: [Set up DTMF logins](how-to/dtmf-login.md).

![DTMF commands page](images/web-dtmf.png)

**Changing commands.** In **Settings > DTMF commands** you can change any
code, add codes (for example a second code for the same action), remove
codes, and add the front-panel *mic off / mic on* actions. Codes start with
\* and have 1 to 6 more digits (0 to 9, A to D). When two codes overlap the
longer one wins, so \*3 and \*31 can both exist. *Restore defaults* brings
back the table above.

**Macros** are shortcuts: a macro code runs another command. For example,
\*51 can run \*355553 to link the parrot. A macro can run
several commands one after another. Write them together, the way you would
key them (\*32000\*81 connects node 2000 and then says the time), or with
spaces (\*32000 \*81). Up to 8 commands and 47 characters. A \* starts the next
command, except inside a frequency or tone (\*61146\*520\*0 is one command).
Every command must be one from the table above; a macro cannot run another
macro. A macro runs with the same login rules as the commands in it, and
there is a short pause between commands so their replies do not overlap.

DTMF tones are muted from the repeater audio and the links unless you turn
off *Mute DTMF tones*. You can turn off commands from port 1, from the mic,
from phone apps and from linked nodes separately under Settings > DTMF
commands.

**From the web page.** The **Send DTMF** tile on the dashboard sends a
command to this node, or to a node you're connected to. On a phone the
field brings up the dial pad, with \* and #. Pick *Connected node ...* to
send the digits over the link. That node's own command table runs them, as
if they were keyed on its radio, so its owner decides what you can do
there. Your last five sends show as buttons under the field. For commands
you use often, add *Dashboard buttons* in Settings > DTMF commands and
show the *Quick commands* tile.

![Send DTMF tile](images/web-connect-dtmf.png)

**Commands from linked nodes.** A user on a linked AllStar node can send
commands to this node the same way, from their radio or web page. They use
this node's command table. Turn this off under Settings > DTMF commands > *Accept
commands from linked nodes*. Digits meant for another node are passed on
along the links, as AllStar does.

## 11. Phone apps

IAX2 phone apps such as IAXRpt, Zoiper or DVSwitch Mobile can connect
straight to the node.

1. In **Settings > Peers and access**, add a user (up to 8) with a username and callsign, save,
   then set its password.
2. Forward UDP port 4569 to the node if the phone will connect from outside
   your network.
3. In the app, enter:
   - Server: the node's public address (or its local IP on your network)
   - Port: 4569
   - Username and password: as set above
   - Number to call: your node number
   - Codec: µ-law (ulaw)

The phone shows up in the link list while it's connected and counts as a
link. After 5 wrong passwords from one address, phone logins and
registrations from there are refused for 5 minutes.

## 12. Networking: WiFi, Ethernet and port forwarding

**Connection** (Settings > Network) chooses how the node connects:

| Choice | Behaviour |
|---|---|
| WiFi | The default. |
| Ethernet add-on | Wired only. The node doesn't join WiFi. |
| Ethernet, with WiFi as backup | Wired when the cable is connected; WiFi when it isn't. |

**The Ethernet module** is the small W5500 module supplied with the kit. It
plugs into the socket on the board. Turn the power off before fitting it. If the setting asks for
Ethernet but no module is found, the dashboard says so and the node uses
WiFi. In Ethernet-only mode, if no network comes up within 30 seconds the
setup network starts so you can still reach the node.

**WiFi** power saving is always off, to keep audio smooth. The dashboard
shows the signal strength. Below about -70 dBm, expect dropouts on links.
*WiFi transmit power* is 17 dBm by default, which keeps RF out of the
radio audio; raise it to 20 dBm if the node is far from the access point.

**Static address.** *IP address: Static* sets a fixed address, netmask,
gateway and DNS server. With Ethernet, the static address is used on
Ethernet and backup WiFi uses automatic addressing. A DHCP reservation on
your router does the same job and is usually easier.

**WiFi and Ethernet on different networks.** With *Ethernet, with WiFi as
backup*, both can be up at once. Devices on each network's own subnet are
reached through that network, and the web page answers on either address
(the Node tile shows both). Everything else, the internet and AllStarLink
included, goes through Ethernet while its cable is in, and through WiFi when
it isn't; the DNS server follows. One limit: while Ethernet is up, IAX2
links and phone apps reaching the node through the WiFi network's router
from outside it won't connect, because the replies go out through Ethernet.
Forward the IAX2 port on the Ethernet network's router.

**Port forwarding.** For other nodes and phone apps to reach you, forward
**UDP 4569** (or your *IAX2 UDP port*) on your router to the node's
address. Outbound links work without it.

### CAT port and pass-through

The CAT port is one jack on the back. Use one radio at a time.

- **3.5 mm jack (logic level)**: tip = data to the radio, ring = data from
  the radio, sleeve = ground (the Digirig and Xiegu G90 pinout). An Icom's
  REMOTE (CI-V) jack takes a plain mono 3.5 mm cord; a Xiegu G90 a stereo
  cord; the FT-817 / 818 / 857 / 897 a mini-DIN-8 to 3.5 mm cable (TXD, RXD,
  ground). No CT-17 or CT-62 converter is needed.
- **RS232 radios** (Kenwood TS-480 / 590 / 890 / 2000, Yaesu FT-991A and
  FTDX10, Kenwood TM-V71 / TM-D710 with a PG-5G cable) need an external
  3.3 V TTL-to-RS232 adapter (a MAX3232 board) between the 3.5 mm jack and
  the radio: tip to the adapter's TTL TXD input, ring from its TTL RXD
  output, sleeve to ground. Radios that want RTS (TM-D710) need it held on
  at the adapter.

**USB radios are not supported.** The CAT port is a serial port only: the
3.5 mm logic-level jack. The node has no USB host port, so a
radio that does CAT only over USB cannot connect. The FT-891, FT-710 and
IC-705 are in the *Radio to control* list because they speak the same
protocols as the supported radios, but they have no serial CAT jack to wire.

The node can pass a TCP connection straight through to the port, so CAT
software on another computer can tune and read the radio at the site.

1. Settings > CAT port: turn on *TCP to serial pass-through*, set the
   baud rate, radio connection and data format the radio expects (or use
   *Detect radio*), and save. The default TCP port is 4001.
2. On the computer, make a network serial port that connects to the node's
   address and that port: for example a virtual COM port in "TCP client" or
   "raw" mode on Windows, or `socat pty,link=/tmp/rig tcp:allstar-node.local:4001`
   on Linux. Point the CAT program at that port. On the Icom CI-V connection
   the program hears its own bytes back, as on any CI-V bus.

One computer can use the port at a time; a new connection replaces the old
one. The socket has no password, so by default only addresses on the local
network (home ranges and AREDN 10.x) may connect. Choose *Any address* only
when the node is behind a VPN or a firewall rule, and never forward the port
on your router.

### Radio control (CAT)

The node can also control a radio on the CAT port itself: read its frequency and
mode, and change frequency, mode, repeater shift, CTCSS tone, power and
memory channel from the dashboard or by DTMF, the way an AllStarLink remote
base does. Each exact model is a radio profile with its own TX bands,
maximum power and controls. Choose the profile under **Settings > CAT port >
*Radio to control***. The built-in profiles cover:

| Profile family | Radios | Notes |
|---|---|---|
| Kenwood TS | TS-480, TS-590S/SG, TS-890S, TS-2000 | LSB, USB, CW and power |
| Kenwood TM-D710 / TM-V71 | TM-D710, TM-V71 | Band A, in VFO mode. FM/AM, shift, tone, power |
| Yaesu FT-991A family | FT-991A, FT-891, FT-710, FTDX10 | LSB, USB, CW, DIG, shift, tone, power, memory |
| Yaesu FT-817 family | FT-817, FT-818, FT-857, FT-897 | LSB, USB, CW, DIG, shift, tone; no power or memory command |
| Icom | IC-7300, IC-705, IC-7100, IC-9700, IC-706MKIIG | LSB, USB, CW, shift, tone, power, memory. No data mode. Tuner switch and Tune on the IC-7300, IC-705 and IC-7100 |
| Icom, other | Any CI-V radio not in the list | Any band 0.1-2000 MHz, no power control; needs the CI-V address |
| Xiegu | G90, X6100, X108G | LSB, USB, CW, memory (CI-V on separate TX and RX where needed). The G90 has AM but no FM and no CAT memory recall, a 1 to 20 W power slider, and a tuner switch and Tune button |

AM works on every profile; FM needs the `fm` capability, which every built-in profile has except the G90. The Power row on the dashboard follows the profile: three levels with watts, one button per watt step for a low/high radio, or a slider. On a CI-V radio (Icom, Xiegu) the node reads the power setting back from the radio, so the slider follows the radio's own knob or menu, and the tuner switch follows the radio's tuner; other radios show the last value set from the page. The built-in bands use region 2 (USA)
values; a few still need a check on a real radio, and the FT-991A, FT-891,
FT-710, FTDX10 and X6100 profiles do not include 60 m yet. The full band
table, the list of implemented and missing controls, and the override file
format are in the how-to guide.

1. Plug the radio in (above), turn it on and set its CAT or CI-V port and
   speed in its menu. For an Icom, turn *CI-V transceive* off.
2. Settings > CAT port > *Detect radio*. The node tries the 3.5 mm jack at
   the usual speeds for up to 15 seconds, then saves the suggested profile,
   speed and connection it found, the CI-V address it heard when that
   differs from the profile default, and 8N1 for CI-V. Have the radio on a
   dummy load or a quiet frequency: an FT-817-family radio reads any 5 bytes
   as a command, so the node pads its probes for the other makes and ends
   with "PTT off", but a probe at the wrong speed can still reach it as
   noise. If it finds nothing, pick the radio under *Radio to control* and
   set *Baud rate* and *Radio connection* yourself (and the CI-V address, if
   you changed it from the radio's default). *Read the radio every (ms)*,
   under *Advanced*, sets how often the frequency is read: 1000 ms by
   default, 250 ms at the least. A Xiegu answers CI-V as the Icom it
   imitates, so Detect radio names that Icom (a G90 shows as an IC-7100):
   pick *Xiegu G90* under *Radio to control* yourself.
3. Add the *Radio control* tile on the dashboard (*Customize dashboard*).
   It shows the frequency and mode about once a second, and its buttons
   change the radio. The allowed TX bands show under the frequency field.
   The −100 kHz, −1 kHz, +1 kHz and +100 kHz buttons step the frequency; one is
   greyed out when the step would leave the profile's TX bands. Buttons the profile has no CAT command for are hidden. A set outside the
   profile bands or without a matching control is refused before anything
   goes to the radio; the toast shows the server message and keeps your
   frequency entry.

If a firmware update came from a version before radio profiles, *Radio to
control* starts *Off*. Pick the profile again and save.

**The Radio profile card.** Under the CAT port settings, the *Radio
profile* card shows every value of the radio chosen in *Radio to control*:
protocol, CI-V address, controls, power and TX bands, written the way a
profile file holds them. Built-in profiles are read-only. To change one,
choose **Copy to a new profile**, give the copy an ID and a name, then edit
it and choose **Save profile**. The copy is chosen as the radio; save the
settings to keep it. Custom profiles show *Custom* and can be edited,
renamed (change the `profile` or `name` line) or deleted. A custom profile
with the same ID as a built-in one replaces it (*Custom, replaces
built-in*); delete it to go back. **Show built-in** puts the built-in
version beside a copy, and the card says when a firmware update has changed
the built-in profile a copy was made from. Nothing a firmware update brings
changes your copies.

Custom profiles live in one plain text file on the node: up to 8 profiles
and 4096 bytes, shown under the card. **Profile file** opens the whole file
to edit by hand, **Upload .txt** loads one, **Download** saves a copy (the
settings backup does not include it), and **Delete all custom profiles**
goes back to the built-ins. A file with a mistake is not saved: the card
lists each bad line and the old profiles stay active. Changes apply without
a restart, survive a firmware update, and a factory reset deletes them. On
first boot, wait a minute or two if the card says storage is not ready yet.

DTMF uses app_rpt's remote base codes after **\*6** (ASL's \*6 is the
autopatch, which this node doesn't have), so **\*61146\*52\*3** is
146.520 MHz with plus shift (shift digit 1 minus, 2 simplex, 3 plus; leave
it off and the radio keeps the shift it has), **\*62100\*0** sets a 100.0 Hz
tone and **\*65** reads back the frequency. A frequency outside the profile
bands or a control the profile lacks answers `?`. The commands that change
the radio need a DTMF login once logins are set up. Each is a row in
Settings > DTMF commands, so you can move them.

The pass-through and radio control share the port. While a TCP client is
connected the node stops talking to the radio (the dashboard tile says so),
so CAT software on a computer always has the radio to itself. *Detect radio*
and the DTMF radio commands are refused meanwhile, and polling starts again
by itself when the client disconnects.

Step-by-step: [Control a radio on the CAT port](how-to/radio-control-cat.md).

### Build a radio profile

Start from the built-in profile closest to your radio (same maker and
protocol), copy it, and change what differs. Each profile is a block like
this:

```text
profile g90_bench
  # copy of built-in g90, version f7d7e1b5
  name = Xiegu G90 (bench)
  proto = civ
  civ = 0x88
  caps = ssb, power, mem
  max_w = 20
  power = 1-20
  band = 7-7.3
  band = 14-14.35
```

| Line | What it sets |
|---|---|
| `profile <id>` | Starts the profile. The ID is 1 to 11 characters: `a-z`, `0-9`, `_` and `-`. The saved setting uses the ID, so a rename means choosing the radio again |
| `name` | Name in the radio list, up to 63 characters. Start a Xiegu radio's name with `Xiegu` (capital X) or mode changes fail |
| `proto` | Command set: `kenwood` (TS HF radios), `kenwood_fm` (TM-D710 / TM-V71), `yaesu` (FT-991A, FT-891, FT-710, FTDX10), `yaesu5` (FT-817 / 818 / 857 / 897), `civ` (Icom and Xiegu) |
| `civ` | CI-V radios only: the radio's default address, `0x01` to `0xDF`. *CI-V address* in the settings overrides it |
| `caps` | Controls the radio accepts: `ssb` (LSB, USB, CW), `fm`, `shift`, `tone`, `power`, `mem`, `dig`, `tuner` (CI-V radios with a built-in tuner). AM always works. Leave a control out and its buttons and DTMF commands are refused |
| `max_w` | Full power in watts. Power control needs it above 0 |
| `power` | How the power buttons work. Leave it out for Low / Med / High. `5, 100` gives one button per watt value (2 to 4 rising values), `1-20` a slider (the two ends are the radio's lowest and highest setting). Needs `power` in `caps` and a top value at or below `max_w` |
| `band` | One TX range in MHz, such as `144-148` (up to 16 lines), or `band = any` for no limit. The node refuses to tune outside these ranges |

Lines starting with `#` are notes. Keep the `# copy of built-in` line: the
card uses it to tell you when that built-in profile changes. A profile
holds no raw commands: the protocol decides the bytes sent, so a profile
can only describe a radio that speaks one of the five protocols. To try a
new profile, choose it, save the settings, and use the *Radio control*
tile: it reads the frequency once a second and shows any refusal from the
radio. Region 1 users often copy a built-in and narrow its `band` lines.

## 13. AREDN mesh mode

Set *Network mode* to **AREDN mesh**. The node then doesn't register with
AllStarLink or use internet DNS. It links only to and from the nodes in the
**Static peers** table (Settings > Peers and access): node number, a name of
your own (up to 23 characters, shown on the dashboard), host name or IP on
the mesh, and port.

Connecting the node to an AREDN node over Ethernet (using the included W5500
module) is the
most reliable way to join a mesh. WiFi works too, if the mesh node offers a
WiFi access point.

## 14. Firmware updates

Updates are on the **System** page, in the **Firmware** box. It shows the
running version, the previous version still stored on the node, and how the
last update went.

![Firmware box on the System page](images/web-firmware.png)

**Online update.** Press **Check for updates**. The node asks GitHub for
the newest release and shows its version and release notes. Press
**Install** to download and install it. The node needs internet access for
this.

**From a file.** Download `esp32-allstar.bin` from the
[releases page](https://github.com/jeepnjonny/esp32-allstar/releases) (or
build it yourself), choose it under **Install from a file**, and press
**Upload and install**. The node checks that the file is firmware for this
node before writing anything. The `-full.bin` file is for first-time
flashing over USB, not for this.

During any update:

- all links are dropped and the transmitter is allowed to unkey first,
- a progress bar shows the download or upload,
- the node restarts on the new version and the page reloads by itself.

Settings are kept across updates.

**Automatic rollback.** A new version has to show working audio and a
network connection within 5 minutes. If it doesn't, the node goes back to
the previous version by itself, and the Firmware box says what happened.

**Switch back.** **Switch back to** *version* restarts the node on the
previous version stored on it.

**First-time flashing over USB.** Get `esp32-allstar-full.bin` from the
**firmware** artifact of a
[build run](https://github.com/jeepnjonny/esp32-allstar/actions/workflows/build.yml)
or build it yourself. Connect USB-C and use the ESP web flasher or esptool
to write it at address 0:

```sh
esptool.py --chip esp32s3 write_flash 0x0 esp32-allstar-full.bin
```

## 15. Backup, restore and reset

On the **System** page:

- **Download backup** saves all settings as a file. Passwords aren't
  included. Custom radio profiles are separate; use **Download** under
  *Profile file* in the Radio profile card to keep a copy.
- **Restore** loads a backup file and shows exactly what will change before
  you apply it. A backup from firmware before radio profiles has an old
  `cat_model` key: the node refuses that unknown setting. Delete the
  `cat_model` line from the backup file before you restore, then pick *Radio
  to control* again under Settings > CAT port.
- **Presets.** [`configs/presets`](../configs/presets) has ready-made files
  for common setups (radio-less node, simplex hotspot, repeater with a link
  radio, dual repeater, and more). Load one with *Restore* like a backup: it
  changes only the port, repeater, ID and announcement settings, and keeps
  your node number, callsign, network, peers and passwords.
- **Reboot** restarts the node.
- **Factory reset** erases all settings and passwords (type RESET to
  confirm). It also deletes the radio profile override file and returns to
  the built-in profiles. The node then starts in setup mode.

Holding the button for 15 seconds also does a factory reset.

## 16. Status lights and button

The front panel has two lights.

| Green light | Meaning |
|---|---|
| Steady | Network up, ready |
| Steady with quick dips | Receiving (radio or front-panel mic) |
| Slow blink | No network |
| Fast blink | Setup network is on |

| Red light | Meaning |
|---|---|
| Steady | Transmitting |
| Fast blink | PTT fault: transmitter disabled |

You can turn both lights off under Settings > Front panel > *Front-panel lights*.

The CONFIG button is on the back. It works while the node is running:

| Button | Action |
|---|---|
| Hold 5 s | Start the setup network (ASL-xxxx) |
| Hold 15 s | Factory reset |

Don't hold it while powering up: that puts the chip into USB download mode
for flashing. If that happens by accident, release it and power-cycle.

## 17. Troubleshooting

**Registration says it failed.** Check the node number and node password
against the AllStarLink portal. Make sure the node has internet access and
*Network mode* is *Internet*. Registration retries every 3 minutes.

**Nobody can link in.** Check the UDP 4569 port forward and that your
router gives the node the same address every time. Outbound links working
but inbound not is almost always the port forward.

**Choppy audio on links.** Check WiFi signal strength on the dashboard, or
use Ethernet. The links table shows packet loss and late packets for each
link.

**The repeater doesn't key, or keys by itself.** Check the *Carrier detect
source* and *COS active high* setting. Watch the RX light on the dashboard
while someone transmits.

**The red light blinks fast (PTT fault).** The node saw the transmitter in a state it
didn't ask for, or its audio stopped. Check the radio cable, then restart.
See [section 18](#18-safety-features).

**The Radio control tile says "frequency is outside this radio's bands".**
Pick a frequency in the allowed bands shown under the frequency field, or
choose the right radio profile under Settings > CAT port. To change the
bands, copy the profile in the Radio profile card and edit the copy.

**The Radio control tile says "saved radio profile is missing".** Choose a
profile under *Radio to control* and save. A custom profile that was
deleted or renamed leaves the old ID behind.

**The Radio profile card says the profile file was rejected.** Open
*Profile file* at the bottom of the card, fix the lines it lists and save
again. The built-in profiles stay active until the file is valid.

**I forgot the admin password.** Hold the button for 15 seconds for a
factory reset, then set up again (restore your backup afterwards).

**Logs.** System > Diagnostics > **Show log** shows the node's recent log.
The same log comes out of the USB-C port as a serial console.

## 18. Safety features

A stuck transmitter is the worst thing a repeater controller can do, so the
node has several independent guards:

- **Hardware heartbeat.** The PTT circuit only stays keyed while the
  firmware keeps toggling a heartbeat signal. If the firmware stops, the
  transmitter drops within a fraction of a second.
- **TX time-out.** After *TX time-out* seconds keyed without a break, the
  transmitter stays off until the input goes quiet (see
  [section 8](#8-repeater-controller)). It always runs and can't be turned
  off. If the part of the firmware that runs it ever stops, the heartbeat
  stops too and the transmitter drops.
- **Watchdog.** If the audio, safety or network part of the firmware hangs
  for 5 seconds, the node restarts. System > Diagnostics shows *Last
  restart: watchdog* afterwards.
- **PTT readback.** The node reads back the real PTT line and shows a fault
  if it doesn't match what was asked for.
- **Audio watchdog.** If the audio stops running, PTT is released.
- **Updates** wait for the transmitter to unkey before writing.
