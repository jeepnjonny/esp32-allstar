---
title: Radio-less quick start
---

# Radio-less quick start

Set up the node with no radio on port 1 or 2. Talk and listen with the
front-panel mic, a phone app or the web page.

The printable version is one sheet, front and back:
[PDF](quick-start-radio-less.pdf) or
[printable HTML](quick-start-radio-less.html).

## What you need

- The node, with the WiFi antenna fitted.
- Power: 12 V DC (8 to 15 V) or 5 V USB-C.
- AllStarLink node number and node password, from the AllStarLink portal.
- A phone or computer with a web browser.
- Optional: hand mic or Kenwood-style speaker mic (front K1 jacks),
  W5500 Ethernet module and cable.

Do not connect radios to the two mini-DIN ports. Both ports must be off.

## Setup steps

1. **Connect antenna, mic and power.** Screw the WiFi antenna on first. Plug
   the mic into the front K1 jacks. Connect DC or USB-C power. After a few
   seconds the green light blinks fast: the setup network is on.
2. **Join the setup WiFi.** Join `ASL-xxxx` (no password). The setup page opens
   by itself; if not, browse to `http://192.168.4.1/`. Choose an admin password
   (8 characters or more), pick your WiFi network and enter its password. If
   you use Ethernet, plug in the cable and skip WiFi.
3. **Open the node.** Reconnect to your normal network and browse to
   `http://allstar-node.local/`. Log in. If `.local` does not open, find the
   node's address in your router's device list and browse to
   `http://<address>/`.
4. **Enter your node identity.** In **Settings > AllStar node**, fill in
   **Node number**, **Node password** and **Callsign**. Press **Save**.
5. **Turn off both radio ports.** The quick way is the
   [radio-less preset](https://github.com/jeepnjonny/esp32-allstar/blob/main/configs/presets/01-radio-less-mic-node.json):
   on the node, open **System > Backup and restore > Restore**, choose the
   file, check the changes and press **Apply restore**.
   By hand: **Settings > Port 1**: set **Port 1** to **Off**, Save.
   **Settings > Port 2**: set **Port 2** to **Off**, Save.
   **Settings > Front panel**: set **Microphone** to **Hand mic or speaker
   mic** and **Mic talks on** to **The network only**, Save.
6. **Check registration.** On the **Dashboard**, the **Node** tile shows
   **registered** within a few minutes.
7. **Test with the parrot.** In the **Connect** tile, enter node `55553`,
   choose **Transceive** and connect (or key `*355553` on the mic keypad).
   Press the mic PTT, say "test one two three" and release. The node plays your
   voice back. Drop the link with `*1 55553` or `*806`.

## Use the node

- **Transmit:** press the mic PTT and talk. The mic audio goes to all linked
  nodes.
- **Listen:** the panel speaker and a speaker mic's speaker play the network
  audio. Use the front volume knob. The web page's **Listen** button plays the
  same audio in a browser (needs a login, listen-only, up to 3 browsers).
- **Link to nodes:** use the **Connect** tile, the **Send DTMF** tile, the mic
  keypad or a linked node.

| DTMF | Action |
|---|---|
| `*3 node` | Connect, transceive |
| `*2 node` | Connect, monitor only |
| `*1 node` | Disconnect a node |
| `*806` | Disconnect all links |
| `*70` | Link status |
| `*714` | Full status |

A DTMF command ends with `#`, or after 2 seconds without a key press.

**Phone app (optional).** In **Settings > Peers and access**, add a user with
a username and callsign, save, then set its password. In IAXRpt, Zoiper or
DVSwitch Mobile, set the server to the node's address, port `4569`, your
username and password, number to call = your node number, codec µ-law (ulaw).
For access from outside your network, forward UDP 4569 to the node.

## Good to know

- With both radio ports off, the node has no transmitter. Announcements,
  courtesy tones and CW replies do not play on the speaker. Link connects and
  drops show on the dashboard (**Connected nodes** and **Recent link
  activity** tiles).
- No station ID is needed while both ports are off. If you later connect a
  radio, set the port role, callsign and audio levels again.
- The node's IP address is not spoken in this setup. Find it in your router's
  device list.

## If something does not work

| Problem | Try this |
|---|---|
| Green light blinks fast | Node is in setup mode. Join `ASL-xxxx` and set up WiFi, or hold CONFIG for 5 seconds to start setup mode. |
| Green light blinks slowly | No network. Check the WiFi name and password, or the Ethernet cable. |
| `allstar-node.local` does not open | Use the node's IP address from your router's device list. |
| Registration failed | Recheck the node number and password and the internet connection. The node retries every 3 minutes. |
| No sound from the speaker | Turn up the volume knob. Check **Speaker plays the network** under Settings > Front panel. Try the **Listen** button. |
| Forgot the admin password | Hold CONFIG for 15 seconds for a factory reset, then set up again. |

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
