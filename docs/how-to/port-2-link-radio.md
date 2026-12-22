---
title: Set up port 2 as a link radio
---

# Set up port 2 as a link radio

Port 2 acts as a second AllStar node linked to this one, with its own private
node number. You link and drop it with the usual link commands, and it
appears in the link list like any other node. This page sets it up as a
simplex link radio to another site, and shows where a second local hotspot
differs.

Port 2 is a local link inside this node. It does not register with
AllStarLink, and it needs no internet connection.

## Choose the role

**Settings > Port 2**, setting *Port 2*:

| Role | Use it for | What the node does |
|---|---|---|
| Off | Nothing connected to port 2 | The port is ignored |
| Link radio (simplex RF link) | A simplex radio that carries traffic to another site, such as a remote receiver or a second coverage area | Adds the *Clear-channel wait* before it keys |
| Hotspot or repeater | A second local radio at this site | Set up like port 1 |

Both roles talk to the node through the same private node number and the
same link commands. The role changes one behaviour only: whether
*Clear-channel wait* applies (link radio only). Everything else, such as
levels, carrier detect and timeouts, you set the same way in both roles.

*Clear-channel wait* keeps a simplex link from doubling. Before port 2 keys
its transmitter from idle, it waits while the far end is still talking, for
up to the set time, then keys anyway. It does not apply while port 2 is
already transmitting.

## Set the Port 2 settings

All settings are in **Settings > Port 2**. The page saves a whole section at
once with *Save*.

| Setting | Default | Set it to |
|---|---|---|
| *Name shown on the dashboard* | Port 2 | A short name such as "Link to Mt. Ord". The dashboard and the link list show it. |
| *Port 2* | Off | *Link radio (simplex RF link)* |
| *Private node number* | 1999 | A private number, 1000 to 1999 is the usual range. Up to 6 digits. This is the number you link. |
| *At start-up* | Connect (transceive) | Connect (transceive) for a link that is always on. *Stay disconnected* leaves it for a command. |
| *Send network audio to this port* | On | On for a link site. Off makes port 2 carry port 1's local traffic only. |
| *Clear-channel wait before keying (s, 0 = off)* | 3 | 3 for a simplex link. Range 0 to 10. 0 turns the wait off. |
| *Carrier detect* | COS pin | COS pin if the radio has a squelch or COS output on mini-DIN pin 6. Then set *COS active high* to match the radio. |
| *Duplex mode* | 0 | 0 for a simplex link radio or hotspot. 1 adds courtesy tones. |
| *Station ID* | This controller IDs | This controller IDs. Port 2 is its own transmitter and needs its own ID. |
| *RX timeout timer (s)* | 120 | Leave it, or match port 1. Range 10 to 170. |
| *TX time-out (s)* | 120 | Leave it. Range 30 to 600. |
| *Stuck COS lockout (min, 0 = off)* | 10 | Leave it at 10. A carrier held longer is ignored until it drops. |
| *Accept commands from port 2* (Settings > DTMF commands) | Link and status commands only | See "Limit commands from the far site" below. |
| *RX gain* and *TX gain* | 0 and -6 | Set them like port 1: RX to about -12 dBFS on speech, TX with the port's 10 s PTT test on the System page. |

**Duplex mode 2 repeats local audio.** Only mode 2 makes the node repeat what
the port receives, so keep 0 or 1 for a link radio or hotspot. Modes 0 and 1
mean the port keys only for traffic from this node: the network, the
front-panel mic, the other port, and its own ID and time-out messages. Hang
time applies in modes 2 to 4 only; the default for this port is 500 ms.

**Station ID.** Each port identifies on its own timer. The in-use ID counts
traffic on that port only, so a quiet link radio does not send it. The ID
text is *CW ID text* under Settings > ID, or the callsign when
that field is empty.

## Link and drop port 2

Key these on port 1, in the *Send DTMF* tile on the dashboard, or over a
link. Replace 1999 with your private node number.

| Command | Effect |
|---|---|
| \*3 1999 | Link port 2, transceive: everyone hears everyone |
| \*2 1999 | Link port 2, monitor: port 1 and the network hear port 2, port 2 hears nothing from this node |
| \*808 1999 | Link port 2, local monitor: only port 1 hears port 2, the network does not |
| \*1 1999 | Drop port 2 |

The permanent-link commands also work on this number: **\*811** drops it,
**\*812**, **\*813** and **\*818** link it in monitor, transceive and local
monitor mode. Port 2 keeps no permanent flag, so these make the same link as
**\*2**, **\*3** and **\*808** and never redial on their own. Use *At start-up*
for a link that comes back after a restart.

**\*806** (disconnect all) also drops port 2, and **\*816** reconnects it in
the mode it had. Restarting the node applies *At start-up* again.

When you link port 2, the node sends **1999 CON** in CW, or the voice
announcement "node 1999 connected to node <your node>". A drop sends
**1999 DIS**. Linking a port that is already up in the same mode sends
*already connected* (**ALREADY**). With *Port 2* set to Off, the command is
refused with **?**.

You can also type the private number in the **Connect** tile on the
dashboard, the same as a network node number.

### Who hears whom

| Port 2 mode | Port 1 hears port 2 | Linked nodes hear port 2 | Port 2 hears port 1 | Port 2 hears linked nodes |
|---|---|---|---|---|
| Transceive | Yes | Yes | Yes, and the front-panel mic | Yes, if *Send network audio to this port* is on |
| Monitor | Yes | Yes | No | No |
| Local monitor | Yes | No | No | No |

In transceive with *Send network audio to this port* off, port 2 carries
port 1's local traffic only, never audio from linked nodes.

## Check it on the dashboard

Add the **Port 2** tile with *Customize dashboard* if your layout does not
have it. It shows the port name, then the private number and the link mode,
for example "Link to Mt. Ord · node 1999, transceive", or "not linked".

The tile lights COS, CTCSS or VOX (whichever carrier detect you chose), RX,
PTT, TIMEOUT, PTT FAULT, TX TIME-OUT and STUCK COS, and shows the RX and TX
meters.

A linked port 2 also appears in the **Connected nodes** tile, with its name
and the note "radio port 2". It has a Disconnect button. *Link status*
(\*70, \*713) lists the private number with **TX**, **MON** or **LMON**, like
any linked node.

If the tile says "no audio from codec 2", the audio converter for port 2 is
not answering. Check that the port's radio and cabling are on port 2, then
restart.

## Limit commands from the far site

*Accept commands from port 2*, under Settings > DTMF commands, controls
which DTMF commands the far site can run on this node:

| Choice | What the far site can do |
|---|---|
| No | Nothing. DTMF on port 2 is not read at all. |
| All commands | Every command in your table, with the same login rules as on port 1. |
| Link and status commands only | Link, drop and status commands, plus the user commands (ID, time, version, last login, radio status) and the DTMF login codes \*A1, \*A2 and \*A3. Control-operator commands such as \*903 and \*911 are refused with **?**. |

Use *Link and status commands only* (the default) so an operator at the far
site can connect and drop nodes but cannot turn your transmitter off or
change the control switches. The DTMF log shows a refused command with the
reason "not allowed from port 2".

The setting applies to DTMF from port 2's radio only. A command that arrives
from a linked node, a phone app or the web page is not filtered by it.

## Announcements and tones

Connect and drop announcements, command replies and the link status go to
the port chosen by *Announce on* under **Settings > Announcements and
voice**. The default is *Port 1 only*. Choose *Both ports* if the far site
must hear them.

Each port's own messages always go on that port: its CW ID, its **TO** after
an RX time-out on that port, and its transmitter's time-out.

When port 2 stops talking, port 1 plays the link courtesy tone if port 1 uses
courtesy tones (duplex mode 1 or higher), because port 2 is a node linked to
this one. For a different tone, turn on *Separate courtesy tone for audio from
the other port* under Settings > Courtesy tones and edit its segments there.

## Bands and desense

Use different bands on the two ports, or good filtering. A link radio
transmitting on the same band as the repeater's receiver will desense it.

## If it does not work

**The command answers "?".** *Port 2* is Off, or the number does not match
*Private node number*. Check both, then save the section.

**Port 2 never keys.** Check *Port 2* is not Off, the port is linked (the
Port 2 tile shows the mode), and *Carrier detect* and *COS active high* match
the radio. Watch the RX light on the tile.

**The far end cuts in and out.** Raise *Clear-channel wait before keying* a
little, or fix the squelch setting on both radios.

**The link doubles.** Both ends transmit at once when neither hears the
other in time. The clear-channel wait covers this while the far end holds
port 2's COS line up. If the radios cannot hear each other, use monitor mode
at one end so only one end repeats.
