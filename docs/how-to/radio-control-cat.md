---
title: Control a radio on the CAT port
---

# Control a radio on the CAT port

The node reads a radio's frequency and mode (and, on CI-V radios, the power
setting) about once a second, and can
change the frequency, mode, repeater shift, CTCSS tone, power and memory
channel. You drive it from the dashboard's *Radio control* tile or with DTMF
commands after `*6`. Two things must be true first: the radio is wired to the
rear CAT port, and Settings > CAT port names the right radio profile, speed
and jack. Use one radio at a time on the 3.5 mm jack; RS232 radios need an
external level-shifter cable. The same port also carries the TCP pass-through,
so the node stops talking to the radio while a pass-through client is
connected (step 7).

Each radio profile holds the model's TX bands, maximum power and capability
flags. The node checks every set path (web API, tile and DTMF) against the
active profile. A bad frequency or unsupported control is refused before
anything goes to the radio. The built-in table is in the firmware; a plain
text override file lets you change a band or add a model without a firmware
release (step 4).

## 1. Wire the radio

**3.5 mm jack (logic level).** Tip carries data to the radio, ring carries
data from the radio, sleeve is ground. Cords:

| Radio | Cord |
|---|---|
| Icom with a REMOTE (CI-V) jack | plain mono 3.5 mm cord, no CT-17 converter |
| Xiegu G90 | stereo cord |
| Yaesu FT-817, FT-818, FT-857, FT-897 | mini-DIN-8 to 3.5 mm cable (TXD, RXD, ground) |
| RS232 radios: Kenwood TS-480 / 590 / 890 / 2000, Yaesu FT-991A, FTDX10, Kenwood TM-V71 / TM-D710 (with a PG-5G) | external 3.3 V TTL-to-RS232 adapter (MAX3232 board): tip to its TTL TXD in, ring from its TTL RXD out, sleeve to ground; hold RTS on at the adapter for the TM-D710 |

**USB radios are not supported.** The CAT port is a serial port only, the
3.5 mm logic-level jack. The node has no USB host port, so a
radio that does CAT only over USB cannot connect. The FT-891, FT-710 and
IC-705 are in the radio profile list because they speak the same protocols,
but they have no serial CAT jack to wire.

A radio with a CI-V menu needs *CI-V transceive* off. That keeps the bus
quiet, so replies come back fastest and Detect radio reads them cleanly.

## 2. Let the node find the radio

1. Turn the radio on and set its CAT or CI-V port and speed in its menu.
2. Put the radio on a dummy load or a quiet frequency. An FT-817-family radio
   reads any 5 bytes as a command, so a probe sent at the wrong speed can
   reach it as noise.
3. Open **Settings > CAT port** and press **Detect radio**, under *Radio to
   control*.
4. Watch the line next to the button. The node tries the 3.5 mm tip for CI-V
   first, then the 5-byte Yaesu family, then Kenwood and Yaesu ASCII on the
   ring (both polarities), then CI-V on the ring. It takes up to
   15 seconds.
5. On a find, the node saves the suggested *Radio to control* profile,
   *Baud rate*, *Radio connection* and, for CI-V, the address it heard when
   that differs from the profile default. It uses 8N1 for CI-V and redraws
   the page. The message names the found profile, address, speed and jack.

If nothing answers, the message says so. It also reports a 3.5 mm tip that is
held low, and a mono plug in the jack with no Icom answering on CI-V.

Detect radio names the protocol family. A Xiegu answers CI-V as the Icom it
imitates, so a G90 is found as an IC-7100 and *Radio to control* is set to
`ic7100`. Choose **Xiegu G90** in the dropdown yourself so the G90 bands and
capabilities apply.

## 3. Or set the radio by hand

Do this when Detect radio finds nothing, or when the radio's port is not one
the node probes.

| Setting | What to set |
|---|---|
| *Radio to control* | The exact model profile. *Off* turns radio control off. Choose *Icom, other* for any CI-V radio not in the list; it has no band limit and needs the CI-V address. |
| *Baud rate* | 1200 to 115200, the same as the radio's own CAT or CI-V menu. |
| *Radio connection* | *3.5 mm (TX and RX)* for 3-wire radios and RS232 radios on a level-shifter cable. *3.5 mm, Icom CI-V (one wire)* for a mono CI-V cord. *3.5 mm (TX and RX), inverted* when a 3-wire radio needs the data the other way round. |
| *CI-V address (hex, blank = the radio's default)* | Used by Icom and Xiegu CI-V profiles. The field shows whenever a radio profile is selected; other protocols ignore it. Write the address from the radio's menu, for example `94` or `94h`. Values `01` to `DF` are accepted. |
| *Read the radio every (ms)* | Under *Advanced*. 1000 ms by default. The node never polls faster than 250 ms. |
| *Data format* | Used by the pass-through. 8N1 unless your CAT software needs another. |

A CI-V profile with no address set and no default address is not polled, and
the tile tells you to set the address. Saving the section starts the polling.

If a firmware update came from a version before radio profiles, *Radio to
control* starts *Off*. Pick the model again and save.

## 4. Radio profiles, bands and capabilities

The active profile decides which frequencies the node may set, which controls
it shows and which mode buttons work. The radio is still the final authority:
if it refuses a command, the node reports the refusal.

**Built-in profiles.** `HF(US)` below means the region 2 HF segments:
1.8-2, 3.5-4, 7-7.3, 10.1-10.15, 14-14.35, 18.068-18.168, 21-21.45,
24.89-24.99 and 28-29.7 MHz. It does not include 60 m or WARC gaps between
these segments.

| Profile ID | Radio | TX bands (MHz) | Max W | Controls |
|---|---|---|---|---|
| `ts480` | Kenwood TS-480 | HF(US), 60m 5.25-5.45, 6m 50-52 | 100 | SSB, power |
| `ts590` | Kenwood TS-590S/SG | HF(US), 60m 5.25-5.45, 6m 50-52 | 100 | SSB, power |
| `ts890` | Kenwood TS-890S | HF(US), 60m 5.25-5.45, 6m 50-52 | 100 | SSB, power |
| `ts2000` | Kenwood TS-2000 | HF(US), 6m 50-54, 2m 144-148, 70cm 430-450 | 100 | SSB, power |
| `tmd710` | Kenwood TM-D710 | 2m 144-148, 70cm 430-450 | 50 | shift, tone, power |
| `tmv71` | Kenwood TM-V71 | 2m 144-148, 70cm 430-450 | 50 | shift, tone, power |
| `ft991a` | Yaesu FT-991A | HF(US), 6m 50-54, 2m 144-148, 70cm 430-450 | 100 | SSB, shift, tone, power, memory, DIG |
| `ft891` | Yaesu FT-891 | HF(US), 6m 50-54 | 100 | SSB, shift, tone, power, memory, DIG |
| `ft710` | Yaesu FT-710 | HF(US), 6m 50-54, 4m 70-70.5 | 100 | SSB, shift, tone, power, memory, DIG |
| `ftdx10` | Yaesu FTDX10 | HF(US), 6m 50-54, 4m 70-70.5 | 100 | SSB, shift, tone, power, memory, DIG |
| `ft817` | Yaesu FT-817 | HF(US), 6m 50-54, 2m 144-148, 70cm 430-450 | 5 | SSB, shift, tone, DIG |
| `ft818` | Yaesu FT-818 | HF(US), 60m 5.3515-5.3665, 6m 50-54, 2m 144-148, 70cm 430-450 | 5 | SSB, shift, tone, DIG |
| `ft857` | Yaesu FT-857 | HF(US), 6m 50-54, 2m 144-148, 70cm 430-450 | 100 | SSB, shift, tone, DIG |
| `ft897` | Yaesu FT-897 | HF(US), 6m 50-54, 2m 144-148, 70cm 430-450 | 100 | SSB, shift, tone, DIG |
| `ic7300` | Icom IC-7300 | HF(US), 60m 5.3515-5.3665, 6m 50-54 | 100 | SSB, shift, tone, power, memory, tuner |
| `ic705` | Icom IC-705 | HF(US), 60m 5.255-5.405, 6m 50-54, 2m 144-148, 70cm 430-450 | 10 | SSB, shift, tone, power, memory, tuner |
| `ic7100` | Icom IC-7100 | HF(US), 60m 5.255-5.405, 6m 50-54, 2m 144-148, 70cm 430-450, 23cm 1240-1320 | 100 | SSB, shift, tone, power, memory, tuner |
| `ic9700` | Icom IC-9700 | 2m 144-148, 70cm 430-450, 23cm 1240-1300 | 100 | SSB, shift, tone, power, memory |
| `ic706mkiig` | Icom IC-706MKIIG | HF(US), 6m 50-54, 2m 144-148, 70cm 430-450 | 100 | SSB, shift, tone, power, memory |
| `ic_other` | Icom, other | any (0.1-2000) | 0 | SSB, shift, tone, memory |
| `g90` | Xiegu G90 | HF(US), 60m 5.3515-5.3665 | 20 | SSB, AM, power (1-20 W slider), tuner |
| `x6100` | Xiegu X6100 | HF(US), 6m 50-54 | 10 | SSB, memory |
| `x108g` | Xiegu X108G | HF(US), 6m 50-54 | 20 | SSB, memory |

Notes:

- AM works on every profile. FM needs `FM`; every built-in profile has it
  except the G90 (it has AM, not FM). LSB, USB and CW need `SSB`. DIG needs
  `DIG`. The Controls column does not list `FM`: every built-in profile has it
  except the G90.
- The TM-D710 and TM-V71 work on band A, in VFO mode. The node keeps the whole
  `FO` line the radio sends back, because that radio sets its VFO by echoing the
  line with the fields changed.
- Built-ins use region 2 (USA) bands. Values that still need a check on a real
  radio are listed in `docs/radio-profiles-plan.md`; a different region is a
  job for the override file. The built-in FT-991A, FT-891, FT-710, FTDX10 and
  X6100 rows do not include 60 m yet.
- `ic_other` has no band limit, so it accepts any frequency in the global
  0.1-2000 MHz range, but it has no power control and needs a CI-V address.
- Power has three models, set by the `power` key (see the override file
  format). Without the key a profile has *Low*, *Med* and *High*. Kenwood HF and
  Yaesu ASCII radios get 10, 50 and 100 % of `max_w` in watts (5 W floor, never
  above `max_w`). CI-V radios get 10, 50 and 100 % on the radio's 0 to 255
  scale. The Kenwood TM-D710 and TM-V71 get the radio's own three levels, and
  their buttons carry no watts. The tile prints the watts on the buttons where
  the node sends watts. With `power = 5, 100` (2 to 4 rising watt values) the
  tile shows one button per value, for a radio that has only low and high.
  With `power = 1-20` it shows a slider in whole watts. DTMF `*644` to `*646`
  still work: on a steps profile low is the first step, high the last, and
  medium the middle one (three or four steps; a two-step radio refuses it). On
  a range profile they send 10, 50 and 100 % of `max_w`. On profiles with no
  power control, `max_w` is not used.
- The FT-891, FT-710 and IC-705 profiles are present because they share a
  supported protocol, but they have no serial CAT jack on the node.

### Control fields that are built

| Field | Values and limits | Profiles that support it | Exposed by |
|---|---|---|---|
| Read frequency and mode | Poll every `cat_poll_ms` (250-10000 ms). Mode names: LSB, USB, CW, FM, AM, DIG | All profiles with a protocol | Status `cat.freq`, `cat.mode`; tile; DTMF `*65` |
| Set frequency | MHz input from API as Hz. Global guard 100000-2000000000 Hz, then a TX band check | All; needs a matching TX band, or `any` | `POST /api/cat {"freq":Hz}`; tile; DTMF `*61` |
| Set mode | LSB, USB, CW need `ssb`; DIG needs `dig`; FM and AM always | Profile `caps` | `{"mode":"..."}`; tile; DTMF `*66` |
| Repeater shift | `-`, simplex, `+`; DTMF shift digit 1, 2, 3 | `shift` | `{"shift":"-|s|+"}`; tile; DTMF `*61` |
| Tone mode | `off`, `enc`, `tsql` | `tone` | `{"tone_mode":"..."}`; tile; DTMF `*640`-`*643` |
| CTCSS tone | 50 standard tones; TM-D710/V71 leaves out 8 tones | `tone` | `{"tone":Hz}`; tile; DTMF `*62`/`*63` |
| Power | `low`, `med`, `high`; ASCII protocols use 10/50/100 % of `max_w` (floor 5 W, never above `max_w`); CI-V sends its 3 fixed levels | `power` and `max_w > 0` | `{"power":"..."}`; tile; DTMF `*644`-`*646` |
| Tuner switch and Tune | `1C 01` on/off, and `1C 01 02` to start a tuning cycle. The radio is asked first and only sent a change when it differs, because the G90 flips the tuner on every `1C 01` command and ignores the on/off byte. **Tune makes the radio transmit a carrier** while it matches the antenna | `tuner`, CI-V only (`ic7300`, `ic705`, `ic7100`, `g90`; add `tuner` to a copy for an X6100 or X108G) | `{"tuner":true|false}`, `{"tune":true}`; tile switch and Tune button (no DTMF) |
| Memory recall | API 0-9999; Yaesu ASCII 1-999; CI-V 0-9999 | `mem` | `{"mem":N}`; tile; DTMF `*60` |
| Detect radio | Sends probes, matches a reply, saves suggested profile, baud, line, CI-V address | `proto`, `civ` | Settings button; `/api/cat/detect` |
| TCP pass-through | Pauses polling and refuses CAT operations while a client is connected | Not a profile field | Serial bridge; `/api/cat` returns 409 |

When the profile says no or the frequency is outside its bands:

- Web API: HTTP 409 with `"frequency is outside this radio's bands"` for a
  band refusal, or `"not supported by this radio"` for a missing capability.
- Tile: hides controls the profile does not support. Shows the server message
  in the toast on a rejected set and keeps the entry.
- DTMF: replies `?`. Unsupported controls and out-of-range frequencies are
  refused; FM/AM, simplex and `*65` still work where their checks pass.

### Control fields that are not built

| Field (common CAT control) | Status | Reason |
|---|---|---|
| VFO A/B select, swap, equal | Not built | The node controls the active VFO only |
| Split on/off; TX/RX VFO pairing | Not built | Not needed by current features |
| RIT/XIT offset and on/off; RIT clear | Not built | Not needed by current features |
| CW pitch, keyer speed | Not built | CW is a mode only; ID tone is not radio CW |
| TX/RX state, PTT keying through CAT | Kept out | PTT is the node's hardware safety path; CAT must never key the radio |
| Read the power setting | Polled with frequency and mode (CI-V `14 0A`), turned into watts. A normal profile maps the radio's 0-255 to 0 to `max_w`; a range profile maps it to the two ends of the range (the G90 is 1 to 20 W). A value under 100 may come back as one byte, as the G90 sends it | CI-V profiles with `power` in `caps` and `max_w` above 0 | Status `cat.power_w`; the dashboard slider follows it |
| Read the tuner | Polled with the power (CI-V `1C 01`): off, on or tuning | CI-V profiles with `tuner` in `caps` | Status `cat.tuner` (0 off, 1 on, 2 tuning); the switch follows it |
| Readback of shift, tone, memory | Not built | Only frequency, mode and (CI-V) power are polled; other values are "last set from here". Kenwood and Yaesu power is not read back either |
| Attenuator, preamp, filter/bandwidth, squelch, AGC, NB/NR, compressor, antenna select, tuner | Not built | Out of scope |
| Memory write/edit, scan start/stop, band select command | Not built | Out of scope |
| Per-band mode limits | Not built | Modes come from profile `caps` only |
| Per-band or AM power limit | Not built | Profile `max_w` only |
| Per-region band selection | Not built | Built-ins use region 2; the override file changes bands |
| Tone skip list per profile | Not built | The TM-D710/V71 skip list stays in code |
| RX band limits | Not built | Read values are never rejected |
| Exact-model detection from CAT ID replies | Not built | Probes identify only a family |

### Profiles in the web page

Open **Settings > CAT port**. The **Radio profile** card under the radio
settings shows every value of the profile chosen in *Radio to control*, in
the file format below.

- **Built-in, read-only**: choose **Copy to a new profile**, enter an ID and
  a name, and the copy is saved and chosen as the radio (save the settings
  to keep that choice). Edit it in the card and choose **Save profile**.
- **Custom**: edit, then **Save profile**; **Discard edits** undoes them;
  **Delete profile** removes it. Changing the `profile <id>` line renames
  it, and the card picks the new ID in the radio list.
- **Custom, replaces built-in**: a custom profile with a built-in ID.
  **Show built-in** shows the original; delete the custom profile to go back.
- A copy keeps a `# copy of built-in <id>, version <tag>` line. When a
  firmware update changes that built-in profile, the card says so and
  **Show built-in** shows the new values. Your copy never changes by itself.
- Line errors show under the editor, counted from the top of the profile.
  Nothing is saved until the whole file is valid.

The card shows how many custom profiles and bytes are used. **Profile file**
at the bottom opens the whole file: edit it by hand, **Upload .txt**,
**Download**, or **Delete all custom profiles**. Saving or deleting while
the transmitter is keyed is refused with `"transmitting"`.

The file is plain text, up to 4096 bytes. A block with a built-in profile ID
replaces that profile; a new ID adds a profile. All changes apply at once,
without a reboot. One bad line rejects the whole file and keeps the old
profiles active. The override file survives a firmware update, and a factory
reset deletes it. The settings backup does not include it, so use **Download**
to keep a copy.

```text
# /v/radio-profiles.txt
profile g90
  name = Xiegu G90 (bench)
  proto = civ
  civ = 0x88
  caps = ssb, power, mem
  max_w = 20
  power = 1-20
  band = 1.8-2
  band = 3.5-4
  band = 7-7.3
  band = 14-14.35
  band = 28-29.7

profile myradio
  name = My HF radio
  proto = kenwood
  caps = ssb, fm, power
  max_w = 100
  power = 5, 100
  band = 14-14.35
```

Format rules:

- `#` or `;` starts a comment line. Blank lines are ignored. Lines end in LF
  or CRLF; one UTF-8 BOM at the start is skipped. Lines are at most 96
  characters, not counting the line end.
- Each block starts with `profile <id>`. An ID is 1 to 11 characters from
  `a-z`, `0-9`, `_` and `-`. IDs must be unique in the file.
-   Fields are `key = value`; the value is the rest of the line after spaces
  are trimmed. Keys and the values shown are lowercase. A block needs `name`,
  `proto` and at least one `band` line (or `band = any`); it does not inherit
  fields or bands from a built-in profile with the same ID.
- Keys: `name` (required, max 63 characters), `proto` (required: `kenwood`,
  `kenwood_fm`, `yaesu`, `yaesu5` or `civ`), `civ` (optional, `0x01` to
  `0xDF` hex or decimal, CI-V profiles only), `caps` (optional comma list of
  `ssb`, `fm`, `shift`, `tone`, `power`, `mem`, `dig`, `tuner`), `max_w` (optional 0 to
  65535 watts), `power` (optional: 2 to 4 rising watt values such as
  `5, 100`, or a range such as `1-20`; it needs `caps` to include `power`, a
  `max_w` at or above the top value, and a protocol other than `kenwood_fm`; a range maps to the radio's 0-255 scale, so it fits a radio like the G90 whose 0 is its lowest power; `tuner` needs `proto = civ`), `band` (`lo-hi` MHz with up to 6 decimals, or `any`).
- A Xiegu radio needs the mode filter byte on every mode change. The node
  sends it when the profile name starts with `Xiegu`, with a capital X and
  the rest in lowercase. The ID does not matter. Name a custom Xiegu profile
  `Xiegu ...`, for example `name = Xiegu G90 (bench)`. Any other name sends
  the Icom form and the radio refuses mode changes.
- Limits: 8 override profiles, 16 bands per profile, file 4096 bytes, band
  ends 0.1 to 2000 MHz, band low below high, no duplicate keys or IDs, no
  unknown keys.
- If one block has an error, the whole file is rejected with line numbers.
  Saving or resetting while the transmitter is keyed is refused with
  `"transmitting"`.

## 5. Use the Radio control tile

Add *Radio control* under *Customize dashboard*. It shows the model, the
frequency and mode (for example `146.520 000 FM`), and one status light:
*Radio answers*, *No reply*, or *TCP client has the port*. A tone light and
the reason for a failure follow when they apply.

| Part | Action |
|---|---|
| Frequency field and *Set* | Type MHz, for example `146.52`, and press Enter or *Set*. The allowed TX bands for the active profile show as a hint under the field. |
| *−100 kHz*, *−1 kHz*, *+1 kHz*, *+100 kHz* | Move the frequency by that step from the radio's current frequency. A button is greyed out while the radio's frequency is unknown or the new frequency is outside the profile's TX bands. |
| Mode buttons | LSB, USB, CW, FM, AM, DIG. The radio's current mode is lit. |
| *Shift* | `−`, *Simplex*, `+` |
| *Tone* | Pick one of the 50 standard tones, then *Set*. *Off* clears tone, *TX* sends it on transmit, *TSQL* sends and decodes it. |
| *Power* | *Low*, *Med*, *High* with the watts shown, or one button per watt step, or a slider, as the profile's `power` key says. The slider starts at its top value and shows the last value sent from this browser, because the radio is not asked. |
| *Memory* | Type a channel number and press *Recall* |

A control the profile has no CAT command for is hidden (including FM for a profile without the `fm` cap), so the tile shows only
what this radio can do. The controls need a login; a visitor sees the reading
only. After a change the node reads the radio back at once, so the display
agrees with the radio again. If the profile or the radio refuses a frequency
set, the toast shows the server message and the frequency stays in the field
so you can change it.

## 6. Use the DTMF commands

`*6` carries app_rpt's remote base codes. On AllStarLink `*6` is the
autopatch, which this node does not have.

| Command | Action |
|---|---|
| `*60` *ch* | Recall a memory channel |
| `*61` *MMM\*kkk\*o* | Set the frequency, for example `*61146*52*3`: 146.520 MHz plus shift |
| `*62` *ttt\*t* | Set the CTCSS tone, for example `*62100*0` for 100.0 Hz |
| `*63` *ttt\*t* | Set the same tone as a receive tone |
| `*65` | Say the frequency and mode |
| `*66` *m* | Mode: 1 FM, 2 USB, 3 LSB, 4 AM, 5 CW, 6 data |
| `*640` / `*641` | Tone squelch off / on |
| `*642` / `*643` | CTCSS encode off / on |
| `*644` / `*645` / `*646` | Low / medium / high power |

**Frequency digits.** Megahertz, then `*`, then kilohertz, then an optional
`*` and one shift digit: 1 minus, 2 simplex, 3 plus. Without the shift digit
the radio keeps the shift it has.

**Tone digits.** Whole hertz, `*`, tenths: `100*0` is 100.0 Hz and `88*5` is
88.5 Hz. Without the `*`, write a standard tone in whole hertz (`100`) or in
tenths (`885`). Any of the 50 standard tones is accepted; others are refused.

**Tone mode.** The two tone squelch and encode switches map onto the radio's
one tone setting: tone squelch if receive tone squelch is on, else encode if
encode is on, else off. So `*641 *643` gives tone squelch, and `*640` alone
leaves encode on if it was on.

**Replies.** `R` when the radio took the command, `?` when it did not: unknown
digits, a tone or mode the radio lacks, a frequency outside the profile
bands, a refusal from the radio, or no reply. A minus or plus shift on a
radio with no shift command is a refusal; simplex is always accepted.

Once DTMF logins are set up, the commands that change the radio need a login
first. `*65`, which only reads, does not.

## 7. Share the port with the TCP pass-through

- **A pass-through client has the port: radio control pauses.** The tile
  shows *TCP client has the port*, and the node does not poll. Commands and
  Detect radio are refused with "a TCP client is using the serial port".
- **Disconnect the client to get radio control back.** Polling restarts by
  itself; you do not save anything again.
- **A pass-through client replaces the radio's turn completely.** While it is
  connected, the node sends nothing to the radio, so CAT software on a
  computer always has the radio to itself.

The pass-through setup, its socket and its address limits are a separate
topic: see the user guide's *CAT port and pass-through* section.

## 8. When it does not work

| What you see | What to check |
|---|---|
| *No reply* and "check the cable, baud rate and the radio's CAT settings" | The radio is on, the cord is in the right jack, *Baud rate* and *Radio connection* match the radio's menu, and the radio's own CAT or CI-V port is on. |
| "set the radio's CI-V address in Settings" | Fill *CI-V address (hex)*, or choose *Icom, other* and fill it. |
| "frequency is outside this radio's bands" | Use a frequency in the allowed bands shown under the tile's frequency field, choose the right profile, or edit the profile's bands in the override file. |
| "saved radio profile is missing" | Choose a profile under *Radio to control* and save. A deleted or renamed custom profile leaves the old ID behind. |
| The profile file was rejected | Open *Profile file* in the Radio profile card, fix the lines listed, then save again. The old profiles stay active until the file is valid. |
| "Storage is not ready yet" | Wait a minute or two for the storage area to finish preparing after first boot, then reload the page. |
| "transmitting" when saving a profile | Wait until the node's transmitter is off, then save the profile file again. |
| Detect radio finds nothing | The 3.5 mm tip is shorted, a mono plug is in the jack with no Icom behind it, or the radio is off or still in a menu. Set the profile, speed and connection by hand. |
| Detect radio names an Icom where a Xiegu is wired | A Xiegu answers CI-V as the Icom it imitates, so a G90 is found as an IC-7100. Choose *Xiegu G90* under *Radio to control* yourself. |
| The tile shows *TCP client has the port* | A pass-through client is connected. Disconnect it. |
| A command answers `?` but the radio is fine | The profile has no command for that operation, the frequency is outside its bands, or the radio refused it. Check the table in step 4. |
| The reading jumps or drops out | Lower *Read the radio every (ms)* no faster than the radio can answer (250 ms is the floor), and turn CI-V transceive off. |

Firmware reference: `main/radio_profiles.c` (built-in profile table, override
parser and checks), `main/cat.c` (control and detection), `main/cat_proto.c`
(protocols), `main/serial_bridge.c` (port and pass-through), `main/web.c`
(profile API) and `main/cmd_table.c` (`*60` to `*66`, `*640` to `*646`).
