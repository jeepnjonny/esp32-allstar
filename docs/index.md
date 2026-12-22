---
title: ESP32 AllStar Node Documentation
---

# ESP32 AllStar Node documentation

A self-contained AllStarLink node and repeater controller on one ESP32-S3
board. No Raspberry Pi, no Asterisk. If you are new here, start with the
radio-less quick start: it needs only the node, a power supply and a phone or
computer.

<div class="cards">
  <div class="card">
    <h3><a href="quick-start-radio-less.html">Radio-less quick start</a></h3>
    <p>Set up the node with no radio, using the front-panel mic, a phone app or
    the web page. One printable sheet, front and back.</p>
    <p><a href="quick-start-radio-less.pdf">Printable PDF</a> &middot;
    <a href="quick-start-radio-less.html">Web page</a> &middot;
    <a href="quick-start-radio-less.md">Markdown</a></p>
  </div>
  <div class="card">
    <h3><a href="user-guide.html">User guide</a></h3>
    <p>Everything the node does: first-time setup, ports, repeater controller,
    linking, DTMF commands, phone apps, networking, updates and
    troubleshooting.</p>
  </div>
  <div class="card">
    <h3><a href="how-to/">How-to guides</a></h3>
    <p>One guide per task: DTMF logins, scheduler, CAT radio control, port 2
    link radio, voice announcements, audio levels.</p>
  </div>
  <div class="card">
    <h3><a href="radio-compatibility.html">Radio compatibility</a></h3>
    <p>Which radios plug into the mini-DIN ports, and which need an adapter or
    a different interface.</p>
  </div>
  <div class="card">
    <h3><a href="adapter-cables.html">Home-brew adapter cables</a></h3>
    <p>Wiring for radios without a mini-DIN data jack.</p>
  </div>
  <div class="card">
    <h3><a href="breadboard-full.html">Breadboard build</a></h3>
    <p>Wire the codecs and the Ethernet module to a dev board:
    <a href="breadboard-codecs.html">codecs</a> &middot;
    <a href="breadboard-ethernet.html">Ethernet</a>.</p>
  </div>
  <div class="card">
    <h3><a href="https://github.com/jeepnjonny/esp32-allstar">Source on GitHub</a></h3>
    <p>Firmware, web UI, hardware design, preset configs and releases.</p>
  </div>
</div>

## Quick links

- [Radio-less preset](https://github.com/jeepnjonny/esp32-allstar/blob/main/configs/presets/01-radio-less-mic-node.json)
  for the quick start guide.
- [All preset configurations](https://github.com/jeepnjonny/esp32-allstar/tree/main/configs/presets).
- [Hardware design](https://github.com/jeepnjonny/esp32-allstar/tree/main/hardware).
- [Releases and firmware](https://github.com/jeepnjonny/esp32-allstar/releases).

## QR code

The radio-less quick start sheet has this QR code, which opens this
documentation site:

<img src="images/qr-docs.svg" alt="QR code for the online documentation" width="150" height="150">

<https://jeepnjonny.github.io/esp32-allstar/>
