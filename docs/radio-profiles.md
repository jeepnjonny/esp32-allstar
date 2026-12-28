# Built-in radio profiles: where the bands come from

The bands and powers in `main/radio_profiles.c` start from Hamlib. Rows
marked *verify* still need a check against the real radio. What a profile is,
the file format and the CAT fields are in
[how-to/radio-control-cat.md](how-to/radio-control-cat.md). The manual bench
checks are in [testruns/PLAN.md](testruns/PLAN.md).

## Findings

From the Hamlib master rig files and `include/bandplan.h`, checked 2026-12-16:

- Hamlib does not store "HF = 1.8-30". It expands `FRQ_RNG_HF(r,...)` into
  separate 160m to 10m segment entries. The built-in bands use the same
  segments.
- `HF(US)` below means region 2 (ITU2) segments: 1.8-2.0, 3.5-4.0, 7.0-7.3,
  10.1-10.15, 14.0-14.35, 18.068-18.168, 21.0-21.45, 24.89-24.99, 28.0-29.7
  MHz. It does not include 60 m.
- Hamlib region 2 60 m macro is 5.3515-5.3665 MHz. Some files hardcode wider
  ranges: TS-480/590/890 use 5.25-5.45, IC-705 and IC-7100 use 5.255-5.405.
  Use the value from each file and verify against the radio's region.
- Hamlib has two or more region lists per radio. The table uses region 2
  (USA). A user in another region overrides with the file.
- Hamlib stores separate AM and non-AM power entries. The table uses the non-AM
  value, and the firmware does not enforce AM power limits.
- Several rig files have wrong or missing data. They are marked below.

## Table (region 2, non-AM power)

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
