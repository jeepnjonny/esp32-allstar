---
title: Radio-less quick start
---

# Radio-less quick start

Set up the node with no radio on port 1 or 2. Talk and listen with the
front-panel mic, a phone app or the web page.

The printable version is one sheet, front and back, plus an FCC page:
[PDF](quick-start-radio-less.pdf) or
[printable HTML](quick-start-radio-less.html).

## What you need

- The node.
- Power: 12 V DC (8 to 15 V) or 5 V USB-C.
- AllStarLink node number and node password, from the AllStarLink portal.
- A phone or computer with a web browser.
- A network cable if you use Ethernet.
- Included in the kit: a speaker mic (front K1 jacks) and the W5500 Ethernet
  module.

Do not connect radios to the two mini-DIN ports. Both ports must be off.

## Setup steps

1. **Connect the mic and power.**
   - Plug the mic into the front K1 jacks.
   - Plug in DC or USB-C power.
   - Wait a few seconds. The green light blinks fast: the setup network is on.
2. **Join the setup WiFi.**
   - On your phone or computer, join `ASL-xxxx` (no password).
   - The setup page opens by itself. If it does not, browse to
     `http://192.168.4.1/`.
   - Choose an admin password (8 characters or more).
   - Pick your WiFi network and enter its password.
   - Using Ethernet? Plug in the cable and skip WiFi.
3. **Open the node.**
   - Reconnect your phone or computer to your normal network.
   - Browse to `http://allstar-node.local/` and log in.
   - If `.local` does not open, find the node's address in your router's
     connected-device list and browse to `http://<address>/`.
4. **Enter your node identity.**
   - Open **Settings > AllStar node**.
   - Fill in **Node number** and **Node password** (from the AllStarLink
     portal) and **Callsign**.
   - Press **Save**.
5. **Turn off both radio ports.**
   - **Quick way: radio-less preset.**
     1. Download `01-radio-less-mic-node.json` from `configs/presets` on GitHub.
     2. Open **System > Backup and restore > Restore** and choose the file.
     3. Check the list of changes, then press **Apply restore**.
   - **Or set it by hand:**
     - **Settings > Port 1**: set **Port 1** to **Off**, Save.
     - **Settings > Port 2**: set **Port 2** to **Off**, Save.
     - **Settings > Front panel**: set **Microphone** to **Hand mic or speaker
       mic** and **Mic talks on** to **The network only**, Save.
6. **Check registration.**
   - Open the **Dashboard**.
   - The **Node** tile shows **registered** within a few minutes.
   - If it says failed, check the node number and password again.
7. **Test with the parrot.**
   - In the **Connect** tile, enter node `55553`, choose **Transceive** and
     press **Connect**.
   - Press the mic PTT, say "test one two three", then release.
   - The node plays your voice back on the speaker.
   - Drop the link with **Disconnect** in the **Connected nodes** tile.

## Use the node

- **Transmit:** press the mic PTT and talk. The mic audio goes to all linked
  nodes.
- **Listen:** the panel speaker and a speaker mic's speaker play the network
  audio. Use the front volume knob. The web page's **Listen** button plays the
  same audio in a browser (needs a login, listen-only, up to 3 browsers).

### Link and control from the dashboard

| Task | Where |
|---|---|
| Connect to a node | **Connect** tile: enter the node number, choose Transceive, Monitor only or Permanent, then press **Connect** |
| Drop one link | **Connected nodes** tile: press **Disconnect** |
| Drop all links | **Connect** tile: press **Disconnect all** |
| One-tap commands | **Quick commands** tile (set buttons in Settings > DTMF commands) |
| Run a command | **Send DTMF** tile, for example `*714` for full status |

### Phone app (optional)

Third-party IAX2 apps such as IAXRpt, Zoiper and DVSwitch Mobile can connect
to an AllStar node as a link. To use one, add a user under **Settings > Peers
and access** (username, callsign, password). In the app, enter the node's
address, port `4569`, that username and password, your node number to call,
and codec µ-law (ulaw). For access from the internet, see the user guide.

## Good to know

- With both radio ports off, the node has no radio-port transmitter. WiFi
  still transmits. Announcements,
  courtesy tones and CW replies do not play on the speaker. Link connects and
  drops show on the dashboard (**Connected nodes** and **Recent link
  activity** tiles).
- No station ID is needed while both ports are off. If you later connect a
  radio, set the port role, callsign and audio levels again.
- The node's IP address is not spoken in this setup. Find it in your router's
  device list.

## Lights and button

| Green light | Meaning |
|---|---|
| Steady | Network up and ready |
| Fast blink | Setup network is on |
| Slow blink | No network |
| Red light | Off in a radio-less setup |

| CONFIG button | Action |
|---|---|
| Hold 5 s | Start the setup network |
| Hold 15 s | Factory reset |

## If something does not work

| Problem | Try this |
|---|---|
| Green light blinks fast | Node is in setup mode. Join `ASL-xxxx` and set up WiFi, or hold CONFIG for 5 seconds to start setup mode. |
| Green light blinks slowly | No network. Check the WiFi name and password, or the Ethernet cable. |
| `allstar-node.local` does not open | Use the node's IP address from your router's device list. |
| Registration failed | Recheck the node number and password and the internet connection. The node retries every 3 minutes. |
| No sound from the speaker | Turn up the volume knob. Check **Speaker plays the network** under Settings > Front panel. Try the **Listen** button. |
| Forgot the admin password | Hold CONFIG for 15 seconds for a factory reset, then set up again. |

## FCC information (US only)

**Pre-production unit, not for sale.** This device has not been authorized as
required by the rules of the Federal Communications Commission. This device is
not, and may not be, offered for sale or lease, or sold or leased, until
authorization is obtained.

- **Model:** ESP32-ALLSTAR
- **Contains Transmitter Module FCC ID:** 2AC7Z-ESPS3WROOM1

Changes or modifications not expressly approved by the party responsible for
compliance could void the user's authority to operate the equipment.

**RF exposure:** Install and operate this equipment with at least 20 cm (8 in)
between the antenna and any person. The internal antenna must not be moved or
replaced. Keep metal parts and cables out of the marked antenna area.

<!-- HOLD until the emissions tests pass. Then delete the pre-production
paragraph above and move this text out of the comment.

### Supplier's Declaration of Conformity

Product: ESP32-ALLSTAR. This device complies with part 15 of the FCC Rules.
Operation is subject to the following two conditions: (1) This device may not
cause harmful interference, and (2) This device must accept any interference
received, including interference that may cause undesired operation.

Responsible party: Jon Glauser, 3838 W Leland Way, Boise, ID 83709, USA,
<https://github.com/jeepnjonny/esp32-allstar/issues>

### Class B digital device

This equipment has been tested and found to comply with the limits for a Class
B digital device, pursuant to part 15 of the FCC Rules. These limits are
designed to provide reasonable protection against harmful interference in a
residential installation. This equipment generates, uses and can radiate radio
frequency energy and, if not installed and used in accordance with the
instructions, may cause harmful interference to radio communications. However,
there is no guarantee that interference will not occur in a particular
installation. If this equipment does cause harmful interference to radio or
television reception, which can be determined by turning the equipment off and
on, the user is encouraged to try to correct the interference by one or more
of the following measures:

- Reorient or relocate the receiving antenna.
- Increase the separation between the equipment and receiver.
- Connect the equipment into an outlet on a circuit different from that to
  which the receiver is connected.
- Consult the dealer or an experienced radio/TV technician for help.

This equipment complies with FCC radiation exposure limits set forth for an
uncontrolled environment.
-->

## Online documentation

Scan the QR code or open
<https://jeepnjonny.github.io/esp32-allstar/> for the user guide, how-to
guides, radio compatibility and troubleshooting.

<div class="qr-row">
  <img src="images/qr-docs.svg" alt="QR code for the online documentation" width="150" height="150">
  <div>
    <strong>Online documentation</strong><br>
    <a href="https://jeepnjonny.github.io/esp32-allstar/">https://jeepnjonny.github.io/esp32-allstar/</a><br>
    User guide, how-to guides, radio compatibility and quick start.
  </div>
</div>
