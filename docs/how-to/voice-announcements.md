---
title: Set up voice announcements
---

# Set up voice announcements

Spoken announcements need one file on the node: the word pack
`words.pak`. Upload it once and the node speaks its link messages, status
replies and scheduled phrases with AllStarLink's own recordings, word by
word. Until the pack is loaded, every announcement goes out in CW.

This guide covers the word pack, the recordings you can add, and the phrase
tokens that a scheduler *Say* entry uses. It does not cover the courtesy
tones, the CW ID settings or the DTMF command table; the
[user guide](../user-guide.md) has those.

## 1. Choose CW or voice

*Settings > Announcements and voice > Announce in* has two choices:

| Choice | What the node does |
|---|---|
| CW | Sends every announcement in Morse. Works with no pack. |
| Voice | Speaks the announcement with the word pack. With no pack loaded, the node sends the announcement in CW. |

Announcements are the link messages, the command replies and the scheduled
phrases. The ID and the courtesy tones always go out, whatever this setting
says.

## 2. Get words.pak

The recordings are not in the firmware or in this repository. Download the
ready-made pack:

**[Download words.pak](https://github.com/jeepnjonny/esp32-allstar/releases/latest/download/words.pak)**

It is a file in the [latest release](https://github.com/jeepnjonny/esp32-allstar/releases/latest),
about 1.5 MB. No extra software is needed.

To build the pack yourself from the original sources instead:

  ```sh
  python3 tools/voice/build_word_pack.py --download -o words.pak
  ```

  The script downloads Asterisk's core sounds (English, mu-law, 1.6.1) and
  AllStarLink's `rpt` sounds, converts them to 8 kHz mu-law and writes one
  pack. A few of the AllStarLink sounds are stored as GSM, so the script
  needs `ffmpeg`, or `sox` as a fallback, to convert them. Without either
  it stops with `need ffmpeg or sox to convert .gsm sounds`.

  To use sound files you already have, pass `--core` and `--rpt` instead of
  `--download` (the tarball, or its extracted folder, and a folder holding
  AllStarLink's `rpt-sounds`).

The pack holds the digits, letters, phonetic alphabet, numbers and the
AllStarLink phrases ("connected to", "node", ...) that the node's phrases
use, plus a credits text. It plays the same words as an AllStarLink node.

## 3. Upload the pack

1. Open *Settings > Announcements and voice*.
2. Under **Word pack**, choose `words.pak` and press **Upload**.

The node checks the file before it uses it. A file that does not start with
the pack header is refused with `not a word pack (build it with
tools/voice/build_word_pack.py)`, and the pack already on the node stays.
The page then shows the number of words and the size, and the storage used.

The pack is a single file: a new upload replaces the whole pack. To remove
it, press **Delete**; announcements go back to CW.

## 4. Storage and first boot

The word pack and all your recordings live in the *storage* flash area
(7.8 MB), not in the settings. The page shows `Storage: x of y used`.

The node prepares that area on its first start. The preparation takes about
two minutes and runs in the background; the node works normally meanwhile,
but the voice page reports that the area is being prepared until it ends.
Wait and reload the page.

Limits:

| Item | Limit |
|---|---|
| Word pack | 4 MB |
| Voice ID recording | 30 seconds |
| Each custom message | 30 seconds |
| Each node name | 10 seconds |
| Node names | 32 in total |

An upload also needs 64 KB free above the file size. When the area is full,
the node refuses the upload with `not enough room in storage`.

## 5. Record the voice ID

1. Record your ID, for example "This is N0CALL repeater". The recording must
   contain the callsign.
2. Under **Voice ID recording**, choose any audio file the browser can play
   (WAV, MP3, M4A and so on) and press **Upload**. The file can be up to 30
   seconds long.
3. Turn on **Voice ID**.

The browser converts the file to the node's format: 8 kHz mono mu-law, with
the peak at -3 dBFS. The node stores it and loads it at start.

At ID time the node plays the recording if nobody is talking. When someone
is talking, the CW ID goes instead, as AllStarLink does, so the ID never
talks over a user. With **Voice ID** off, the node always uses CW.

**Play on speaker** checks the recording without putting it on the air.

## 6. Add node names

A node name is a short recording that replaces "node" and the digits, like
AllStarLink's `nodenames` folder.

1. Under **Node names**, type the node number (1 to 7 digits).
2. Choose a recording of up to 10 seconds, for example "the Denver hub", and
   press **Upload**.

Any announcement that names that node now says the recording instead of
"node 2 3 4 5". The table lists each number with **Play** and **Delete**.
The node accepts up to 32 names; deleting one makes room for another.

The name you give a node in *Settings > Peers and access* (up to 23
characters) is a different thing: it is a label in the web page and is
never spoken.

## 7. Upload custom messages

Custom messages are recordings that the scheduler can put on the air, for
example "Net starts in five minutes".

1. Under **Custom messages**, choose an audio file of up to 30 seconds for
   message 1 to 8 and press **Upload**.
2. In a scheduler entry, choose *Say* and add the token `custom/msg1` (up to
   `custom/msg8`). The *Custom message* list in the entry editor adds it for
   you.

Each message has **Replace**, **Play** and **Delete**.

## 8. Write a phrase for the scheduler

A *Say* entry holds a phrase: words separated by spaces, each word a token
that names one sound. The field holds up to 47 characters. The phrase is
built and played when the entry runs, so a bare time token says the time it
runs at.

| Token | What it says |
|---|---|
| `N<number>` | The node name recording for that node, or "node" and its digits. `N2345` |
| `#<number>` | The number in words. `#123` says "one hundred twenty three". A minus sign says minus. Zero says "zero". |
| `C<text>` | Each character on its own: digits, letters `a` to `z`, and `.` `-` `/` `*` `#`. `_` is a quarter second of silence. Other characters are skipped. `CN0CALL` |
| `P<text>` | The phonetic alphabet for the letters, so `PN0CALL` says "november zero charlie ...". Digits and other characters are read as characters. |
| `T` | The time it runs at: "good evening, the time is nine fourteen p m". |
| `T<hhmm>` | A fixed time, 24-hour clock, four digits. `T2114` says "nine fourteen p m". The greeting follows the hour: before noon "good morning", before 18:00 "good afternoon", otherwise "good evening". Minutes below ten get "oh", so 21:05 says "nine oh five". |
| `<name>/<word>` | One sound from the pack by name. `rpt/connected-to`, `rpt/node`, `rpt/thetimeis`, `digits/5`, `letters/a`, `phonetic/a_p`. |
| `~<hz>,<ms>` | A tone, or silence when the frequency is 0. `~1000,100` is a 100 ms beep, `~0,100` is silence. An optional third number sets the level, 2048 of 32768 by default. |
| `custom/id` | Your voice ID recording. |
| `custom/msg1` to `custom/msg8` | The custom messages. |

Examples:

| Phrase | Result |
|---|---|
| `T` | The time, spoken at the moment the entry runs. |
| `custom/msg1` | Your first custom message. |
| `N2345 rpt/connected-to N1999` | "the Denver hub connected to node 1 9 9 9", as a link announcement sounds. |
| `~1000,100 ~0,100 custom/msg2` | A beep, a pause, then message 2. |

Rules that catch people out:

- A token with a `/` is a sound name unless it starts with an uppercase `C`
  or `P`. That is how `custom/msg1` and `rpt/node` are told apart from
  `Cfoo` and `Pfoo`.
- A word that is not in the pack is skipped. The log (System > Diagnostics)
  reports it as `words not in the word pack`.
- One phrase plays at most 30 seconds of audio. A longer phrase is cut.
- A *Say* entry needs the word pack. Without it the entry is refused and its
  result reads `no voice pack`; it is not sent in CW. A *CW* entry always
  works.
- Say and CW messages wait for a clear channel, and are dropped if the
  channel stays busy for 2 minutes.

## 9. Set the voice level

*Voice level* sets the level of the words and of your recordings, on the air
and on the front-panel speaker. It starts at -6 dB and takes -30 to +6 dB.
The setting appears only when *Announce in* is *Voice* or **Voice ID** is on.

An announcement plays like AllStarLink telemetry. With *Wait until nobody is
talking* on, it is held for a clear channel. Otherwise it goes out over a
talker, *Level over a talker* dB quieter.

## 10. Check it works

1. Press **Hear the time** in the Word pack box. It plays on the front-panel
   speaker only, never on the air.
2. Press **Play on speaker** next to the voice ID, a message or a node name.
3. Make a link come up or drop with announcements on. The node speaks the
   change on the ports chosen under *Announce on*.
4. If a phrase sounds wrong, check System > Diagnostics for words that the
   pack does not hold.

Credits for the recordings are inside the pack: open **Credits and
licenses** under the Word pack box. Asterisk's core sounds are by Allison
Smith (CC BY-SA 3.0); AllStarLink's `rpt` sounds are GPL-2.0.
