# Radio profiles: implementation plan

Status: implemented; real G90 bench checks pending. Date: 2026-12-16.

## 1. Goal

Give each radio model its own profile: TX band limits, maximum power and
capability flags. The firmware carries a built-in table. A plain text file on
the device can replace or add profiles. The user edits that file from the web
page, so a band fix or a new model needs no firmware release.

The profile is the authority for what the node may send to the radio. The
radio stays the final authority: if it refuses a command, the node reports the
refusal.

## 2. Scope and non-goals

In scope:

- Per-model profiles for the radios in the current list, split by exact model.
- TX band limits, maximum power and capability flags per profile.
- Plain text override file, editable and uploadable from the web page.
- Band and mode checks on every set path: web API, tile and DTMF.
- Profile data exposed once through an API for the UI and `tools/cattest.py`.
- Docs that state which control fields are implemented and which are not.

Not in scope:

- New CAT operations (split, RIT/XIT, CW pitch, VFO A/B, attenuator, etc.).
- Exact model detection. Detect radio still names the protocol family.
- Per-band mode lists, per-band power limits, AM power limits, region switch.
- RX band limits. A value read from the radio is always accepted.
- Legacy profile groups, old numeric model indexes and migration of saved
  `cat_model` values. Old settings load with radio control Off.

## 3. Decisions taken

| Question | Decision |
|---|---|
| Compatibility | None. No legacy grouped entries, no index mapping, no migration. Rewrite the model handling in the CAT modules around profile IDs. |
| Storage | Plain text file on the existing SPIFFS partition: `/v/radio-profiles.txt`, max 4096 bytes. SPIFFS has 7.8 MB free; NVS is 64 KB and shared. |
| Bad file | All-or-nothing. One error rejects the file and the previous state stays active (built-ins at boot). Errors give the line number. |
| Profile identity | Stable string ID (`g90`, `ic9700`, ...). The config stores the ID, not an index. |
| Selector field | Remove `cat_model`. Add `cat_profile` (string ID, empty = Off). |
| Match with built-in ID | The file block replaces that built-in profile. A new ID adds a profile. |
| Band source | Hamlib `tx_range_list` region 2 (USA) as a starting reference. Values marked `verify` need a bench check. |
| Band limits | Discrete TX ranges, not broad ranges. 1.8-54 is not a band limit: it would allow CB and WARC gaps. |
| Reload | Parse into a spare buffer, validate, then swap the active pointer. No reboot needed. |

## 4. Profile data model

```c
#define RP_MAX_BANDS      16    // full HF + 6m + 2m + 70cm + 23cm
#define RP_MAX_OVERRIDE   8     // profiles added or replaced by the file
#define RP_MAX_PROFILES   (RP_BUILTIN_COUNT + RP_MAX_OVERRIDE)
#define RP_LINE_MAX       96
#define RP_FILE_MAX       4096

typedef struct {
    uint32_t low_hz;
    uint32_t high_hz;
} rp_band_t;                    // 8 bytes, inclusive TX range

typedef struct {
    char        id[12];         // stable ID: a-z, 0-9, _ and -
    const char *label;          // name shown in Settings
    const rp_band_t *bands;     // flash array, or RAM pool for an override
    uint8_t     nbands;         // 0 = no band limit (only ic_other and "any")
    uint8_t     proto;          // cat_proto_t
    uint8_t     civ;            // default CI-V address
    uint8_t     caps;           // CATCAP_* flags (unchanged)
    uint16_t    max_w;          // full power in watts, 0 = no power control
    bool        builtin;        // true for a built-in profile
} radio_profile_t;
```

Rules:

- A set frequency must fall inside one TX band. Band edges are inclusive.
- `nbands = 0` means no band limit. The generic Icom profile uses this.
- Modes come from `caps`: FM and AM always work; LSB, USB, CW need `ssb`;
  DIG needs `dig`. A radio that supports SSB/CW only by band is not modelled.
- Capabilities keep the current names: `ssb`, `shift`, `tone`, `power`, `mem`,
  `dig`. Frequency and FM/AM always work.
- `max_w` is the profile's highest power. It drives the low/med/high mapping.
  Per-band power differences are not enforced (for example IC-9700 100/75/10 W).
- RX limits are not stored or enforced.

## 5. File format

Line-based plain text. `#` or `;` starts a comment line. Blank lines are
ignored. One block per profile starts with `profile <id>`. Fields are
`key = value`. Strings need no quotes; the value is the rest of the line after
spaces are trimmed. Frequencies are MHz with up to 6 decimals and convert to
integer Hz without floating point.

```text
# /v/radio-profiles.txt
# A block with a built-in ID replaces that profile.
# A block with a new ID adds a profile.

profile g90
  name = Xiegu G90 (bench)
  proto = civ
  civ = 0x88
  caps = ssb, mem
  max_w = 20
  band = 1.8-2
  band = 3.5-4
  band = 5.3515-5.3665
  band = 7-7.3
  band = 10.1-10.15
  band = 14-14.35
  band = 18.068-18.168
  band = 21-21.45
  band = 24.89-24.99
  band = 28-29.7

profile ic9700
  name = Icom IC-9700
  proto = civ
  civ = 0xA2
  caps = ssb, shift, tone, power, mem
  max_w = 100
  band = 144-148
  band = 430-450
  band = 1240-1300
```

Keys:

| Key | Required | Value |
|---|---|---|
| `name` | yes | label shown in Settings, max 63 chars |
| `proto` | yes | `kenwood`, `kenwood_fm`, `yaesu`, `yaesu5`, `civ` |
| `civ` | no | `0x01` to `0xDF`, hex or decimal; CI-V profiles only |
| `caps` | no | comma list of `ssb`, `shift`, `tone`, `power`, `mem`, `dig` (none = empty) |
| `max_w` | no | 0..65535, watts |
| `band` | yes | `lo-hi` MHz, or `any` (no band limit). Up to 16 lines. |

Rules:

- A block replaces the whole profile. It does not inherit fields or bands.
- A block needs at least one `band` line or `band = any`.
- A block with any error rejects the whole file. The active set does not change.
- Limits: file 4096 bytes, line 96 chars, 8 override profiles, 16 bands per
  profile, band low < high, 0.1 to 2000 MHz, one `profile` block per ID,
  unknown keys rejected, duplicate IDs rejected.
- Lines end in LF or CRLF. One UTF-8 BOM at the start is skipped.
- `civ` is an error on a non-CI-V profile.

## 6. Built-in profiles

### 6.1 Hamlib check

I checked the Hamlib master rig files and `include/bandplan.h`. Findings:

- Hamlib does not store "HF = 1.8-30". It expands `FRQ_RNG_HF(r,...)` into
  separate 160m to 10m segment entries. Plan profile bands use the same
  segments.
- `HF(US)` below means region 2 (ITU2) segments: 1.8-2.0, 3.5-4.0, 7.0-7.3,
  10.1-10.15, 14.0-14.35, 18.068-18.168, 21.0-21.45, 24.89-24.99, 28.0-29.7
  MHz. It does not include 60 m.
- Hamlib region 2 60 m macro is 5.3515-5.3665 MHz. Some files hardcode wider
  ranges: TS-480/590/890 use 5.25-5.45, IC-705 and IC-7100 use 5.255-5.405.
  Use the value from each file and verify against the radio's region.
- Hamlib has two or more region lists per radio. Plan defaults to region 2
  (USA). A user in another region overrides with the file.
- Hamlib stores separate AM and non-AM power entries. Plan uses the non-AM
  value and does not enforce AM power limits.
- Several rig files have wrong or missing data. They are marked below.

### 6.2 Table (region 2, non-AM power)

| ID | Radio | TX bands (MHz) | Max W | Hamlib file | Flags |
|---|---|---|---|---|---|
| `ts480` | Kenwood TS-480 | HF(US), 60m 5.25-5.45, 6m 50-52 | 100 | `kenwood/ts480.c` | 6m stops at 52, not 54; verify |
| `ts590` | Kenwood TS-590S/SG | HF(US), 60m 5.25-5.45, 6m 50-52 | 100 | `kenwood/ts590.c` | 6m 50-52; S and SG share ranges; verify |
| `ts890` | Kenwood TS-890S | HF(US), 60m 5.25-5.45, 6m 50-52 | 100 | `kenwood/ts890s.c` | 6m 50-52; verify |
| `ts2000` | Kenwood TS-2000 | HF(US), 6m 50-54, 2m 144-148, 70cm 430-450 | 100 | `kenwood/ts2000.c` | No 23 cm in Hamlib; optional module not listed; verify |
| `tmd710` | Kenwood TM-D710 | 2m 144-148, 70cm 430-450 | 50 | `kenwood/tmd710.c` | Band A only; verify |
| `tmv71` | Kenwood TM-V71 | 2m 144-148, 70cm 430-450 | 50 | `kenwood/tmd710.c` | Same range table as TM-D710; verify |
| `ft991a` | Yaesu FT-991A | HF(US), 60m, 6m 50-54, 2m 144-148, 70cm 430-450 | 100 | `yaesu/ft991.c` | Hamlib has FT-991 only, not FT-991A; file gives one continuous 1.8-54 TX range for HF/6m, narrowed here to segments; 60m missing; verify |
| `ft891` | Yaesu FT-891 | HF(US), 6m 50-54 | 100 | `yaesu/ft891.c` | 60m missing in Hamlib; USB only, no serial CAT jack; verify |
| `ft710` | Yaesu FT-710 | HF(US), 6m 50-54, 4m 70-70.5 | 100 | `yaesu/ft710.c` | Hamlib says 200 W; actual is 100 W; 4m is region-specific; verify |
| `ftdx10` | Yaesu FTDX10 | HF(US), 6m 50-54, 4m 70-70.5 | 100 | `yaesu/ftdx10.c` | Hamlib says 200 W; actual is 100 W; 4m likely wrong; 60m missing; verify |
| `ft817` | Yaesu FT-817 | HF(US), 6m 50-54, 2m 144-148, 70cm 430-450 | 5 | `yaesu/ft817.c` | No 60m |
| `ft818` | Yaesu FT-818 | HF(US), 60m, 6m 50-54, 2m 144-148, 70cm 430-450 | 5 | `yaesu/ft817.c` | 60m added over FT-817 |
| `ft857` | Yaesu FT-857 | HF(US), 6m 50-54, 2m 144-148, 70cm 430-450 | 100 | `yaesu/ft857.c` | 2m 50 W, 70cm 20 W |
| `ft897` | Yaesu FT-897 | HF(US), 6m 50-54, 2m 144-148, 70cm 430-450 | 100 | `yaesu/ft897.c` | Same ranges as FT-857; verify |
| `ic7300` | Icom IC-7300 | HF(US), 60m 5.3515-5.3665, 6m 50-54 | 100 | `icom/ic7300.c` | 4m 70-70.5 (50 W) in region 1 only; verify regional 4m |
| `ic705` | Icom IC-705 | HF(US), 60m 5.255-5.405, 6m 50-54, 2m 144-148, 70cm 430-450 | 10 | `icom/ic705.c` | USB only, no serial CAT jack; many discrete bands; verify |
| `ic7100` | Icom IC-7100 | HF(US), 60m 5.255-5.405, 6m 50-54, 2m 144-148, 70cm 430-450, 23cm 1240-1320 | 100 | `icom/ic7100.c` | Hamlib says 2m 100 W and 70cm 75 W; maker spec is 50 W and 35 W; suspect; 23cm is an option, 10 W; verify |
| `ic9700` | Icom IC-9700 | 2m 144-148, 70cm 430-450, 23cm 1240-1300 | 100 | `icom/ic9700.c` | No HF; region 1 is 144-146 and 430-440; power is 100/75/10 W |
| `ic706mkiig` | Icom IC-706MKIIG | HF(US), 6m 50-54, 2m 144-148, 70cm 430-450 | 100 | `icom/ic706.c` | 2m 50 W, 70cm 20 W; verify |
| `ic_other` | Icom, other | `any` (no band limit) | 0 | none | Needs CI-V address in Settings |
| `g90` | Xiegu G90 | HF(US), 60m 5.3515-5.3665 | 20 | `icom/xiegu.c` | RX 0.5-30; TX only ham segments; verify 60m and band edges |
| `x6100` | Xiegu X6100 | HF(US), 6m 50-54 | 10 | `icom/xiegu.c` | 60m missing; RX list in Hamlib looks wrong; verify |
| `x108g` | Xiegu X108G | HF(US), 6m 50-54 | 20 | none usable | Hamlib lists 100 W and 2m/70cm, clearly copied from another radio; do not use; verify power and 6m on bench |

Notes:

- FT-891, FT-710 and IC-705 have no serial CAT jack on the node. They stay in
  the list because they use supported protocols, and the docs say so.
- FT-991A/FT-891/FT-710/FTDX10/X6100 60m needs a bench check before adding.
- Any radio not in this table can be added with the override file.

## 7. Control fields: implemented and not implemented

### 7.1 Implemented CAT control fields

| Field | Values and limits | Profiles that support it | Exposed by |
|---|---|---|---|
| Read frequency and mode | Poll every `cat_poll_ms` (250-10000 ms). Mode names: LSB, USB, CW, FM, AM, DIG | All profiles with a protocol | Status `cat.freq`, `cat.mode`; tile; DTMF `*65` |
| Set frequency | MHz input from API as Hz. Global guard 100000-2000000000 Hz, then a TX band check | All; needs a matching TX band, or `any` | `POST /api/cat {"freq":Hz}`; tile; DTMF `*61` |
| Set mode | LSB, USB, CW need `ssb`; DIG needs `dig`; FM and AM always | Profile `caps` | `{"mode":"..."}`; tile; DTMF `*66` |
| Repeater shift | `-`, simplex, `+`; DTMF shift digit 1, 2, 3 | `shift` | `{"shift":"-|s|+"}`; tile; DTMF `*61` |
| Tone mode | `off`, `enc`, `tsql` | `tone` | `{"tone_mode":"..."}`; tile; DTMF `*640`-`*643` |
| CTCSS tone | 50 standard tones; TM-D710/V71 leaves out 8 tones | `tone` | `{"tone":Hz}`; tile; DTMF `*62`/`*63` |
| Power | `low`, `med`, `high`; ASCII protocols use 10/50/100 % of `max_w` (floor 5 W); CI-V sends its 3 fixed levels | `power` and `max_w > 0` | `{"power":"..."}`; tile; DTMF `*644`-`*646` |
| Memory recall | API 0-9999; Yaesu ASCII 1-999; CI-V 0-9999 | `mem` | `{"mem":N}`; tile; DTMF `*60` |
| Detect radio | Sends probes, matches a reply, saves model, baud, line, CI-V address | `proto`, `civ` | Settings button; `/api/cat/detect` |
| TCP pass-through | Pauses polling and refuses CAT operations while a client is connected | Not a profile field | Serial bridge; `/api/cat` returns 409 |

Error behavior when a profile says "not supported" or "out of band":

- Web API: 409 with a clear message. New message for an out-of-band
  frequency: `"frequency is outside this radio's bands"`. Existing message
  `"not supported by this radio"` stays for a missing capability.
- Tile: hides controls the profile does not support. Shows the error under
  the tile on a rejected set.
- DTMF: `?`. The capability checks in `main/commands.c` stay.

### 7.2 Control fields not implemented

| Field (OmniRig or common CAT control) | Status | Reason |
|---|---|---|
| VFO A/B select, swap, equal; `pmFreqA` / `pmFreqB` | Not built | Node controls the active VFO only |
| Split on/off; TX/RX VFO pairing | Not built | Not needed by current features |
| RIT/XIT offset and on/off; RIT clear | Not built | Not needed by current features |
| CW pitch, keyer speed | Not built | CW is a mode only; ID tone is not radio CW |
| TX/RX state, PTT keying through CAT | Kept out | PTT is the node's hardware safety path; CAT must never key the radio |
| Readback of shift, tone, power, memory | Not built | Only frequency and mode are polled; other values are "last set from here" |
| Attenuator, preamp, filter/bandwidth, squelch, AGC, NB/NR, compressor, antenna select, tuner | Not built | Out of scope |
| Memory write/edit, scan start/stop, band select command | Not built | Out of scope |
| Per-band mode limits | Not built | Modes come from profile `caps` only |
| Per-band or AM power limit | Not built | Profile `max_w` only |
| Per-region band selection | Not built | Built-ins use region 2; override file changes bands |
| Tone skip list per profile | Not built | TM-D710/V71 skip list stays in code |
| RX band limits | Not built | Read values are never rejected |
| Exact-model detection from CAT ID replies | Not built | Current probes identify only a family |

## 8. Firmware design

### 8.1 New module: `main/radio_profiles.h`, `main/radio_profiles.c`

- Built-in profile table and band arrays, all `const` in flash.
- Parser and validator. No ESP-IDF calls in the parser core so host tests
  compile it. Integer arithmetic only; no dynamic allocation.
- Active table: built-ins plus parsed override in a static RAM buffer. Spare
  buffer for a pending override. A short mutex protects the swap. A generation
  counter tells `cat.c` to re-resolve its profile pointer.
- Storage helpers: read `/v/radio-profiles.txt`, validate, write temp file,
  validate temp file, then `remove()` and `rename()` the old file. Max 4 open
  files on SPIFFS; open the file only for the read or write, never across UART
  waits.
- Factory reset deletes the override file.
- OTA keeps the file (SPIFFS is separate from OTA slots).
- SPIFFS mounts in the voice task and formats on first boot. `radio_profiles`
  starts with built-ins. A hook after mount calls `radio_profiles_storage_ready()`
  to load the file. Until then the API reports `"override": "not_ready"`.

API in `radio_profiles.h`:

```c
void radio_profiles_init(void);                    // built-ins
void radio_profiles_storage_ready(void);           // load file, called after mount
int  radio_profiles_count(void);
const radio_profile_t *radio_profiles_get(int idx);
const radio_profile_t *radio_profiles_find_id(const char *id);
int  radio_profiles_find_civ(uint8_t civ);         // suggested profile, -1 if none
bool radio_profile_freq_ok(const radio_profile_t *p, uint32_t hz);
bool radio_profiles_apply_file(const char *text, int len,
                               rp_error_t *errors, int max_errors, int *count);
bool radio_profiles_clear(void);
int  radio_profiles_text(char *out, int cap);
unsigned radio_profiles_generation(void);
```

### 8.2 Config change

- Remove `cat_model` from `CONFIG_FIELDS` and from all code.
- Add `cat_profile` (string, max 15 chars, default `""`). Empty means radio
  control Off; otherwise it holds a profile ID.
- `/api/schema` and the settings page build the radio selector from the active
  profile list, not from a fixed enum option string.
- Old NVS configs that contain `cat_model` load with `cat_profile = ""` (radio
  control Off). Old backups that restore `cat_model` are refused as an unknown
  key; docs say to delete that key from old backups.
- No config version bump.

### 8.3 CAT module rewrite

No compatibility shims. Rewrite the model handling in place:

- `main/cat_proto.h/.c`:
  - Delete `cat_model_t`, `CAT_MODELS`, `CAT_MODEL_COUNT`, `civ_model()` and
    every literal model index (`i != 11`, `10`, etc.).
  - `cat_ctx_t` holds `const radio_profile_t *p` and `civ`.
  - `cat_ctx_init(cat_ctx_t *c, const radio_profile_t *p, int civ_addr)`.
  - `cat_encode()` checks `CATOP_CAP` against `p->caps` only.
  - `cat_probe_match()` returns the family protocol plus a suggested profile
    ID (or -1). CI-V address to profile ID mapping lives in
    `radio_profiles.c`. Xiegu caveat stays: G90 answers as IC-7100 (0x88), so
    Detect suggests `ic7100`; the user picks `g90`.
- `main/cat.c`:
  - `config_follow()`: resolve `g_cfg.cat_profile` with
    `radio_profiles_find_id()`. If it is missing, turn radio control off and
    set error `"saved radio profile is missing"`. Re-resolve when the profile
    generation changes. Fill `s_st.caps` from the profile.
  - `run()`: before `cat_encode()`, check `CATOP_FREQ` with
    `radio_profile_freq_ok()` and mode with `profile->caps`. Reject with the
    messages in 7.1.
  - `detect_task()`: print the profile label and save the suggested profile ID
    in `cat_profile`.
- `main/serial_bridge.c`: use `g_cfg.cat_profile[0] != 0`.
- `main/web.c`: `add_cat_json()` uses the profile label; the set path keeps
  the coarse 100 kHz-2 GHz parse guard and relies on the profile check.
- `main/commands.c`: capability checks stay. Range errors arrive from
  `cat_set()` as `?`.
- `main/voice.c`: call `radio_profiles_storage_ready()` after a successful
  SPIFFS mount.
- `main/main.c`: call `radio_profiles_init()` after `config_init()`, before
  `cat_start()`.

### 8.4 API

All endpoints need login (`REQUIRE_AUTH`). JSON bodies for writes, so a
cross-site form post cannot change the file. Size checks happen on the header
and again on the body.

| Method and path | Purpose | Reply |
|---|---|---|
| `GET /api/cat/profiles` | One-time list of active profiles and status | `{"profiles":[{"id","label","source":"builtin|file","proto","civ","caps":["ssb","mem"],"max_w","any_band":false,"bands":[{"low_hz","high_hz"}],"base":{...}}],"override":{"state":"none|active|error|not_ready","count":N,"errors":[{"line":N,"message":"..."}]}}` |
| `GET /api/cat/profiles/file` | Current override text | `text/plain`, empty if none |
| `POST /api/cat/profiles/file` | Validate and save override | Body `{"text":"..."}`, max 4096 bytes of text. Reply `{"ok":true,"profiles":N,"errors":[]}` or 400 with line errors. If transmitting, 409 `"transmitting"`. |
| `POST /api/cat/profiles/clear` | Delete override, return to built-ins | `{"ok":true}` |

A file profile whose ID matches a built-in also carries `base`: the built-in
profile in the same shape, so the page can show it.

Periodic status JSON does not get band arrays. `/api/cat` keeps its current
fields; the tile and `cattest.py` read `/api/cat/profiles` once.

### 8.5 Web UI

In Settings > Serial, under the CAT port fields, add a "Radio profiles"
subsection:

- Dropdown "Radio to control" is filled from the active profile list. The
  selected value is the profile ID (`cat_profile`).
- A "Radio profile" card shows the chosen profile's values in file format.
  Built-ins are read-only with "Copy to a new profile" (ID and name; the copy
  carries `# copy of built-in <id>, version <tag>` so the page can flag a
  changed built-in after a firmware update). Custom profiles: Save profile,
  Discard edits, Delete profile, Show built-in. (Revised 2026-12-19.)
- A "Profile file" fold edits the whole override: Save file, Upload `.txt`,
  Download, Delete all custom profiles. Status and line errors show there.
- Frequency field in the Radio control tile shows the allowed TX bands for the
  current profile as a hint. Out-of-band toast shows the server message.

Rebuild `web/dist` after UI changes (`npm run build`).

## 9. Tools and tests

### 9.1 Host C tests (`tests/host`)

Add `radio_profiles.c` to the host build and tests to `test_main.c`:

- Parse a valid override with two profiles; check IDs, caps, bands, watt values
  and MHz-to-Hz conversion.
- Comments, CRLF, BOM, blank lines, spaces around `=`, `band = any`.
- Reject: unknown key, bad hex CI-V, CI-V out of range, `civ` on a non-CI-V
  profile, bad proto, bad cap, duplicate ID, more than 8 override profiles,
  more than 16 bands, line over 96 chars, file over 4096 bytes, low >= high,
  bad MHz digits, missing `band`.
- Whole-file reject leaves the previous table active and returns line numbers.
- Replacing a built-in with no `band` lines is rejected; it does not inherit.
- `freq_ok` inclusive band edges; `any` profile accepts all; narrow band
  rejects neighbours.
- Built-in table has unique IDs, valid proto, valid caps and sorted bands.
- Remove old tests that expect `CAT_MODELS` or `cat_model` indexes.

### 9.2 Python tools (`tools/cattest.py`, `tools/suite.py`)

- Change settings writes from `cat_model` to `cat_profile` (ID string).
- On start, read the selected radio and its profile. `--freq` default is the
  first TX band's calling frequency (14.074 MHz for HF profiles, 146.520 MHz
  for VHF/UHF profiles) instead of a fixed 14.074 MHz. If `--freq` is outside
  the profile bands, stop with the band list.
- Check returned `caps` match the profile.
- Out-of-band test: pick a frequency clearly outside the profile bands (for
  example 146.520 MHz on G90, 14 MHz on IC-9700), expect the band error and no
  change to the radio. Keep the 50 Hz and 2 GHz guard checks too.
- Override test: read and save the current override text. Upload a bad file
  (expect 400 and a line number, old profile still active). Upload a good
  override that narrows one band (expect rejection outside it). Restore or
  clear the override in cleanup.
- Keep `--soak-minutes` and all stress checks. Update the temporary fake node
  with the new endpoints for the smoke test.
- `suite.py` flags stay the same. Add a manual plan note for the override
  check because it writes radio profile files on the node.

### 9.3 Manual bench checks (G90 on node 634936)

1. G90 profile: 14.074 MHz accepted; 146.520 MHz refused with the band error,
   and the radio frequency does not change.
2. Upload a file that sets the G90 top band to 28 MHz; 29 MHz is then refused
   with no reboot.
3. Save a bad file: error shows the line number, old profile still works.
4. Reboot: override still active. Factory reset: override gone, built-ins
   only.
5. Check each built-in band edge and power against the real radio and mark it
   confirmed in the table. Start with the flagged rows.
6. Check the tile hides shift/tone/power for G90, and DTMF stays `?` for
   unsupported fields.

## 10. Work order

| Phase | Work | Done when |
|---|---|---|
| 1 | `radio_profiles.h/.c`: structs, parser, built-in table, checks, host tests | Host tests pass for parser and checks |
| 2 | Rewrite CAT model handling (`cat_proto`, `cat.c`, `config`, `serial_bridge`, `commands`, `web` cat paths): delete `cat_model`, add `cat_profile` | Build passes; old index tests removed; CAT smoke test passes |
| 3 | Storage load/save on SPIFFS, storage-ready hook, factory reset clears file | API round trip works on device; bad file keeps old profile |
| 4 | Web API endpoints and Settings editor; rebuild `web/dist` | Page shows profiles and errors; manual check on node |
| 5 | Update `cattest.py`, fake node smoke test, `suite.py` if needed | Smoke test passes; script passes against the real G90 |
| 6 | Docs: update `docs/how-to/radio-control-cat.md` (model table, bands, file format, implemented/not implemented table), `docs/testruns/PLAN.md`, `docs/radio-compatibility.md` | Docs match behavior |

## 11. Memory and CPU estimate

| Item | Estimate |
|---|---|
| Built-in profiles (~24) with up to 16 bands each | ~1.5-2 KB flash (`.rodata`), 0 RAM |
| Override active table (8 profiles, up to 16 bands each) | ~1.2 KB RAM, plus 4 KB text buffer and a spare parse buffer during save (~6 KB total) |
| Parsing one 4 KB file | One pass, no dynamic allocation, under 1 ms in the web task |
| CAT polling | No change: profile pointer resolved once per config change |
| CAT set | One capability test and scan of at most 16 bands (under 5 us) before encode |
| Flash wear | File written only on Save/Upload/Clear, not on boot |

## 12. Risks and mitigations

- **Wrong band data blocks a legal frequency.** Table values are marked
  `verify`. The user can fix a value in the file without a release. `band`
  lines are required, so a profile cannot lose its limits by accident.
- **Hamlib data errors** (FT-710/FTDX10 power, X108G ranges, IC-7100 power,
  missing 60m). The table marks these; the first bench pass checks them before
  they are trusted.
- **SPIFFS not mounted at boot.** CAT starts on built-ins and reloads when
  storage is ready. First-boot format takes up to 2 minutes; status says so.
- **Storage busy with a voice upload.** Profile save returns "storage is not
  ready" and keeps the old file. CAT keeps running.
- **Bad file locks out the radio profile.** All-or-nothing keeps the old state
  active. Clear/reset always works and returns to built-ins.
- **Old settings after upgrade.** Radio control comes up Off until the user
  picks a profile. This is intended; release notes state it.
- **Override survives OTA.** Expected, but document it: a newer firmware may
  change a built-in profile that the file still replaces.
- **CI-V power ignores `max_w`.** Existing behavior; documented in 7.1.
