---
title: Tune the audio levels
---

# Tune the audio levels

Set the levels in this order: RX gain, TX gain, the CTCSS encode tone, then
the tone and voice levels and the mic. The node shows every meter in the
browser, so you need no test gear, except a deviation meter for the TX step.
Saving a settings section reloads the audio settings, so a level change applies
at once and needs no restart.

Every level is in dBFS: 0 dBFS is the largest sample the audio path can carry.
The meters show RMS, not peak, so a sine reads about 3 dB below its set peak
level.

## The tools

| Tool | Where | What it gives you |
|---|---|---|
| Port 1 / Port 2 tiles | Dashboard > *Customize dashboard* | RX and TX lights and meters for each port |
| *Audio levels* tile | Dashboard > *Customize dashboard* | One bar per meter: RX and TX for each port, Mic and Speaker. A peak tick holds for 2 s, then falls 10 dB per second. The bar turns red at -3 dBFS and counts each crossing. |
| *Radio test* | System page | Per port, `<name>: 10 s PTT test`: keys that port for 10 s with a 1 kHz tone |
| *Audio spectrum* tile | Dashboard > *Customize dashboard* | Live spectrum and waterfall, with a peak readout, a clipping badge and a CTCSS view |
| *Listen* | Top right of the page | Plays the speaker mix, plus the front-panel mic while the mic talks |

The bars cover -60 to 0 dBFS. A level below -60 dBFS shows as `< -60 dBFS`.

## Where each meter reads

| Meter | Taken | Not included |
|---|---|---|
| Port RX | After *RX gain*, after de-emphasis if on, after the 300 Hz high-pass | Hum and CTCSS (the high-pass removes them) |
| Port TX | After pre-emphasis, *TX gain*, the soft limiter, and the CTCSS encode mix | Nothing else in the node; this is the audio that leaves for the radio |
| Mic | After *Mic gain* and the 300 Hz high-pass | Nothing |
| Speaker | The speaker mix, after the soft limiter | The front-panel volume knob, which is after the DAC |

Use the *Audio spectrum* tile for anything the meters hide. With the source
set to a port it shows that port's receive audio after *RX gain* and
de-emphasis and before the 300 Hz high-pass. Its speaker source is the same
mix as *Listen*, taken before the volume knob.

## 1. Set the RX gain

1. Add the *Audio levels* tile.
2. Have someone talk into the radio at a normal level, and watch that port's
   RX bar and its peak tick.
3. Change *RX gain* in Settings > Port 1 or Port 2 until speech peaks around
   -12 dBFS. This is the firmware's own guidance: *Adjust until a normal voice
   peaks around -12 dBFS on the RX meter*.
4. If the radio gives flat receive audio (the jumper on mini-DIN pin 4), turn
   on *De-emphasize RX audio*. It is a 6 dB per octave low-pass that undoes the
   high-frequency boost the sending transmitter applies, so the audio comes
   back to its natural balance. A radio that already de-emphasizes its receive
   audio (pin 5) needs this off.
5. The same gain sets the level that goes to linked nodes, because the links
   carry this port's receive audio after the gain.
6. CTCSS decode and VOX work on this same signal, so a gain that is too low
   makes both unreliable.

VOX uses the same signal as the RX meter, so set *VOX threshold* after the RX
gain, not before it.

## 2. Set the TX gain

1. On the System page, under *Radio test*, press `<name>: 10 s PTT test`. The
   node keys the radio for 10 seconds with a 1 kHz tone at -10 dBFS, before
   *TX gain*. The firmware caps this test at 10 s.
2. Watch that port's TX bar and a deviation meter on the radio.
3. Change *TX gain*. Each 6 dB doubles or halves the level. With the default
   -6 dB the tone reads about -19 dBFS on the TX meter (about -13 dBFS of
   tone, less 6 dB of gain).
4. Set the deviation your radio and your licence need. The firmware sets no
   number. Measure it: the tone level is fixed, so the deviation moves only
   with *TX gain*.
5. Because the tone is 1 kHz and pre-emphasis is unity at 1 kHz,
   *Pre-emphasize TX audio* does not change the level of the test tone.
   Turn pre-emphasis on for a radio that expects pre-emphasized transmit
   audio, and off otherwise.
6. The tone is steady, so it shows the transmit level without the peaks of
   speech. Set the level by deviation, then check speech on the same bar.

The soft limiter starts to compress above 0.7 of full scale, which is about
-3 dBFS for a sine, the same point where the bar turns red.

## 3. Set the CTCSS encode tone

1. In the port's section, set *CTCSS encode tone into TX audio* in Hz. 0 turns
   the tone off. The tone goes out only while that port transmits.
2. Set *CTCSS encode level*. The default is -20 dBFS.
3. The tone is added after the limiter, so *TX gain* and the limiter do not
   change it: its level stays where you set it. Keyed with no speech, the TX
   meter reads about the tone level, 3 dB lower because it is a sine
   (about -23 dBFS at the default).
4. Check it with the *Audio spectrum* tile on the port's *before filters*
   source, in the *0 to 300 Hz (CTCSS)* view. The peak readout names the
   nearest standard tone.
5. The encoder is switched off while the node sends an ID that is set to go
   without CTCSS (*Send CTCSS with the in-use ID* and *Send CTCSS with the
   idle ID*), so those listeners do not hear the ID.

A radio that makes its own CTCSS tone needs this off, and its own tone set in
its menu.

## 4. Set the tone, CW and voice levels

Two settings set the level of everything the node generates itself:

| Setting | Default | Range | Covers |
|---|---|---|---|
| *CW / tone level (dBFS)* | -18 | -40 to 0 | Courtesy tones, CW ID, CW replies and messages |
| *Voice level (dB)* | -6 | -30 to +6 | Voice announcements, the voice ID and node names |

Both are mixed in before pre-emphasis and *TX gain*, so they follow the TX
gain of the port that plays them. Use the *Test on speaker* button on the
Courtesy tones page and *Hear the time* on the Announcements and voice page to
check them without transmitting.

Announcements that go out over a talker are made quieter by *Level over a
talker* (default -15 dB). The ID and courtesy tones ignore that setting.

## 5. Set the mic and the speaker

- *Mic gain* (Settings > Front panel) sets the front-panel mic. The Mic meter
  reads the mic at all times, even with PTT released, so you can set the gain
  by talking and watching the bar.
- Press PTT and use *Listen*: it plays the speaker mix plus the mic while the
  mic talks, so you hear the level that goes to the radio ports and the links.
  The mic is muted for 260 ms after PTT is pressed, because the switch puts a
  click on the audio.
- *Panel speaker* switches the built-in speaker on and off. The Speaker meter
  shows the mix that reaches it, but the front-panel volume knob is after the
  DAC, so the meter and *Listen* do not follow the knob.

There is no target level for the mic in the firmware. Judge it by the
deviation meter during a real transmission, as in step 2.

## 6. Check for clipping and hum

- **Clipping.** The spectrum tile shows a *Clipping* badge when a sample
  reaches 0.97 of full scale, about -0.3 dBFS. The Audio levels tile counts
  each crossing of -3 dBFS. Clipping means less RX or less TX gain.
- **Hum.** Switch the spectrum to the speaker source and the *0 to 1 kHz
  (hum)* view. A peak at 50 or 60 Hz and its harmonics is mains hum, not an
  audio level problem: check the cabling and the supply.
- **CTCSS on receive.** The same port source shows the tone the radio sends,
  which is how you confirm a decode tone before you set it.

## Defaults and ranges

| Setting | Section | Default | Range |
|---|---|---|---|
| RX gain (dB) | Port 1, Port 2 | 0 | -20 to +20 |
| TX gain (dB) | Port 1, Port 2 | -6 | -40 to +6 |
| De-emphasize RX audio | Port 1, Port 2 | off | on or off |
| Pre-emphasize TX audio | Port 1, Port 2 | off | on or off |
| CTCSS encode tone (Hz) | Port 1, Port 2 | 0 (off) | 0 to 260 |
| CTCSS encode level (dBFS) | Port 1, Port 2 | -20 | -40 to 0 |
| CW / tone level (dBFS) | ID | -18 | -40 to 0 |
| Voice level (dB) | Announcements and voice | -6 | -30 to +6 |
| Level over a talker (dB) | Announcements and voice | -15 | -40 to 0 |
| Mic gain (dB) | Front panel | 0 | -20 to +20 |
