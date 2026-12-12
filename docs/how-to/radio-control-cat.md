# Control a radio on the CAT port

The node reads a radio's frequency and mode about once a second, and can
change the frequency, mode, repeater shift, CTCSS tone, power and memory
channel. You drive it from the dashboard's *Radio control* tile or with DTMF
commands after `*6`. Two things must be true first: the radio is wired to the
rear CAT port, and Settings > CAT port names the right model, speed and jack.
Use one radio at a time: the DB9 jack is for RS232 radios, the 3.5 mm jack
for logic-level radios. The same port also carries the TCP pass-through, so
the node stops talking to the radio while a pass-through client is connected
(step 7).

## 1. Wire the radio

**DB9 male (RS232).** The port is wired like a PC's serial port: pin 2
receive, pin 3 transmit, pin 7 RTS (held on), pin 5 ground. A straight cable
reaches the CAT port of a Kenwood TS-480, TS-590, TS-890 or TS-2000, a Yaesu
FT-991A or FTDX10, and a Kenwood TM-V71 or TM-D710 with a PG-5G cable.

**3.5 mm jack (logic level).** Tip carries data to the radio, ring carries
data from the radio, sleeve is ground. Cords:

| Radio | Cord |
|---|---|
| Icom with a REMOTE (CI-V) jack | plain mono 3.5 mm cord, no CT-17 converter |
| Xiegu G90 | stereo cord |
| Yaesu FT-817, FT-818, FT-857, FT-897 | mini-DIN-8 to 3.5 mm cable (TXD, RXD, ground) |

**USB radios are not supported.** The CAT port is a serial port only, DB9
RS232 or the 3.5 mm logic-level jack. The node has no USB host port, so a
radio that does CAT only over USB cannot connect. The FT-891, FT-710 and
IC-705 are in the model list because they speak the same protocols, but they
have no serial CAT jack to wire.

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
   DB9 and the ring (both polarities), then CI-V on the ring. It takes up to
   15 seconds.
5. On a find, the node saves *Radio to control*, *Baud rate*, *Radio
   connection* and, for CI-V, the address it heard, then redraws the page. The
   message names the model, the address, the speed and the jack.

If nothing answers, the message says so. It also reports a 3.5 mm tip that is
held low, and a mono plug in the jack with no Icom answering on CI-V.

## 3. Or set the radio by hand

Do this when Detect radio finds nothing, or when the radio's port is not one
the node probes.

| Setting | What to set |
|---|---|
| *Radio to control* | The model. *Off* turns radio control off. Choose *Icom, other* for any CI-V radio not in the list. |
| *Baud rate* | 1200 to 115200, the same as the radio's own CAT or CI-V menu. |
| *Radio connection* | *DB9 or 3.5 mm (TX and RX)* for RS232 and 3-wire radios. *3.5 mm, Icom CI-V (one wire)* for a mono CI-V cord. *3.5 mm (TX and RX), inverted* when a 3-wire radio needs the data the other way round. |
| *CI-V address (hex, blank = the radio's default)* | Icom and Xiegu only, shown for those models. Write the address from the radio's menu, for example `94` or `94h`. Values `01` to `DF` are accepted. |
| *Read the radio every (ms)* | Under *Advanced*. 1000 ms by default. The node never polls faster than 250 ms. |
| *Data format* | Used by the pass-through. 8N1 unless your CAT software needs another. |

A CI-V radio with no address set is not polled, and the tile tells you to set
the address. Saving the section starts the polling.

## 4. What each model can do

Frequency and the FM/AM modes work on every model. The rest depends on the
model's CAT commands:

| *Radio to control* | Radios | Shift | Tone | Power | Memory | Extra modes |
|---|---|---|---|---|---|---|
| Kenwood TS | TS-480, TS-590, TS-890, TS-2000 | no | no | yes | no | LSB, USB, CW |
| Kenwood TM-D710 / TM-V71 (band A) | TM-D710, TM-V71 | yes | yes | yes | no | none |
| Yaesu FT-991A family | FT-991A, FT-891, FT-710, FTDX10 | yes | yes | yes | yes | LSB, USB, CW, data |
| Yaesu FT-817 family | FT-817, FT-818, FT-857, FT-897 | yes | yes | no | no | LSB, USB, CW, data |
| Icom CI-V | IC-7300, IC-7100, IC-9700, IC-706MKIIG, others by address | yes | yes | yes | yes | LSB, USB, CW |
| Xiegu | G90, X6100, X108G | no | no | no | yes | LSB, USB, CW |

The TM-D710 and TM-V71 work on band A, in VFO mode. The node keeps the whole
`FO` line the radio sends back, because that radio sets its VFO by echoing the
line with the fields changed.

## 5. Use the Radio control tile

Add *Radio control* under *Customize dashboard*. It shows the model, the
frequency and mode (for example `146.520 000 FM`), and one status light:
*Radio answers*, *No reply*, or *TCP client has the port*. A tone light and
the reason for a failure follow when they apply.

| Part | Action |
|---|---|
| Frequency field and *Set* | Type MHz, for example `146.52`, and press Enter or *Set*. |
| Mode buttons | LSB, USB, CW, FM, AM, DIG. The radio's current mode is lit. |
| *Shift* | `−`, *Simplex*, `+` |
| *Tone* | Pick one of the 50 standard tones, then *Set*. *Off* clears tone, *TX* sends it on transmit, *TSQL* sends and decodes it. |
| *Power* | *Low*, *Med*, *High* |
| *Memory* | Type a channel number and press *Recall* |

A control the model has no CAT command for is hidden, so the tile shows only
what this radio can do. The controls need a login; a visitor sees the reading
only. After a change the node reads the radio back at once, so the display
agrees with the radio again.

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
digits, a tone or mode the radio lacks, a refusal from the radio, or no
reply. A minus or plus shift on a radio with no shift command is a refusal;
simplex is always accepted.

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
| Detect radio finds nothing | The 3.5 mm tip is shorted, a mono plug is in the jack with no Icom behind it, or the radio is off or still in a menu. Set the model, speed and connection by hand. |
| Detect radio names an Icom where a Xiegu is wired | A Xiegu answers CI-V as the Icom it imitates, so a G90 shows as an IC-7100. Choose *Xiegu* under *Radio to control* yourself. |
| The tile shows *TCP client has the port* | A pass-through client is connected. Disconnect it. |
| A command answers `?` but the radio is fine | The model has no CAT command for that operation, or the radio refused it. Check the table in step 4. |
| The reading jumps or drops out | Lower *Read the radio every (ms)* no faster than the radio can answer (250 ms is the floor), and turn CI-V transceive off. |

Firmware reference: `main/cat.c` (control and detection), `main/cat_proto.c`
(protocols and the model table), `main/serial_bridge.c` (port and
pass-through), `main/cmd_table.c` (`*60` to `*66`, `*640` to `*646`).
