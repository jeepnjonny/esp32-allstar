---
title: Schedule commands and messages
---

# Schedule commands and messages

Use **Settings > Scheduler** to run a command, speak a phrase or send CW at a
set time. The page has a **Clock** card and an **Entries** list. An entry holds
a name, a rule that says when it runs, and an action that says what it does. The
node keeps up to 20 entries.

## Add one entry

1. Press **Add entry**, or pick a ready-made entry under **Add from a
   template...**.
2. Fill in **Name** (up to 15 characters), **When**, the fields the rule needs,
   and **Action**.
3. Read **Next runs** under the form: the next three times the entry will run.
4. Press **Done**, then **Save** for the section. The entry runs only after the
   save.

A new entry has **On** set. Switch **On** off to keep an entry in the list
without running it. The node rejects a bad entry with a message: "Give the entry
a name", "Say what the entry does", "choose at least one day", "interval must be
5-1440 minutes", "delay must be 0-600 seconds", "not a valid date".

## Pick the rule

| **When** | Fields | What it does |
|---|---|---|
| At a time of day | Time, Days | Runs at that time on the days you pick. Tap the S M T W T F S chips, or use Weekdays, Weekends, Every day. |
| Every so often | Every (minutes), Days, Window starts, Window ends | Runs every 5 to 1440 minutes. The count starts at midnight, so 60 runs on the hour. |
| After the node starts | Delay (seconds) | Runs 0 to 600 seconds after the node boots. It needs no clock. |
| Once a month | Time, Day of the month, Which, Weekday | Runs on a day of the month, or on the first to fourth or last named weekday. |
| One time only | Date, Time | Runs once, on a date from 2000 to 2099. After it runs, the entry switches itself off. |

**Window starts** and **Window ends** hold the runs to that part of the day. The
same start and end time means all day. A start later than the end crosses
midnight: 22:00 to 06:00 is legal. The end is exclusive, so a run at exactly
**Window ends** does not happen. A monthly entry set to day 31 never runs in a
30-day month, so use **Which** and **Weekday** for a rule such as the last
Sunday.

## Pick the action

| **Action** | Field | Notes |
|---|---|---|
| Run commands | Commands | Up to 3 codes with a space between them, for example `*81 *3123456`. **Add a command...** adds a code or a macro from your tables. |
| Say a phrase | Phrase | Spoken on the air. It needs the word pack from **Settings > Announcements and voice**. |
| Send CW | CW text | Sent at the **CW speed (WPM)** and **CW pitch (Hz)** set in **Settings > ID**. |

A **Commands** word may hold a run written the way you key it, so `*32000*81` is
one word and runs as two commands. One entry may hold up to 8 commands in total
after the words are split.

A phrase is a list of tokens with a space between them. The **Phrase** row has
chips that add the common ones.

| Token | Says |
|---|---|
| `T` | The time it plays at: "good evening, the time is nine fourteen p m" |
| `N2345` | A node: its uploaded name recording, or "node" and its digits |
| `custom/msg1` to `custom/msg8` | One of your uploaded custom messages |
| `custom/id` | The uploaded voice ID recording |
| `#123` | A number: "one hundred twenty three" |
| `CAB12` | Each character on its own |
| `PABC` | The phonetic alphabet |
| `~1000,100` | A tone of 1000 Hz for 100 ms. `~0,100` is silence |
| `digits/5` | Any sound file in the word pack, by name |

## How a command entry runs

A command entry runs as if the command were keyed on the web page. It needs no
DTMF login, but the control operator switches still apply: a link command is
refused while linking is off (`*912`) or the transmitter is off (`*903`).

The entry reports **ok** as soon as it hands a known command over. The command
answers **R** or **?** on the air, and the DTMF log gives the reason for a
refusal, such as "linking is disabled".

The node checks every code when you save. A code that is not in your command
table and not a macro cannot be saved, and the message names it.

## How say and CW entries wait

Say and CW go out over the air, so the node waits for a clear channel. Clear
means no carrier on either port, no audio from links or the front-panel mic, and
the node not already transmitting on the ports that **Announce on** covers. The
channel must stay clear for about 1 second before the node keys up.

A waiting entry shows **waiting**. If the channel stays busy for 2 minutes the
message is dropped and the entry shows **busy**. These entries are sent even
when **Announcements** is off, but never while the transmitter is disabled
(`*903`): the entry then shows **refused**. A say entry without a word pack is
also refused.

## Read the result

Each row shows **Next** and **Last: result**:

- **ok**: it ran.
- **refused**: it did not run, and the reason follows in brackets, for example
  "no voice pack".
- **waiting**: it is waiting for a clear channel.
- **busy**: it waited 2 minutes and was dropped.

An entry with no result has not run since the node restarted. Results live in
memory only.

**Run now** in a row, or in the dashboard's **Scheduler** tile, tries an entry
at once. Save first: with unsaved changes the page answers "Save the changes
first". **Run now** does not switch a one-time entry off; only its own scheduled
run does that.

## The clock

Entries use the node's local time, set by **Time zone (POSIX TZ)** under
**Settings > Network**. The node gets the time from the network (NTP) when it is
online. The **Clock** card shows the time and where it came from:

- kept from before the restart: the clock survived a restart of the firmware,
- set from a browser: an admin login set it, or you pressed **Set from this
  browser**,
- from the AllStarLink server: the registration reply carried the time,
- from the internet: NTP.

A power loss loses the time, and the card then reads "Clock not set. Timed
entries wait until it is." Log in and the page sets the clock from your browser;
**Set from this browser** does the same. A time from NTP always replaces a
browser time, and a browser time never replaces a time from a server or from
NTP. The AllStarLink server's time is used only when the node's clock is more
than 2 seconds away from it.

Until the clock is known, **After the node starts** entries still run, **Every so
often** entries count from boot and ignore the window and the days, and daily,
monthly and one-time entries wait. No run is made up later: a run missed while
the node was off, or while the clock was not set, is lost.

## Run a missed entry after a restart

Turn on **Run after a restart** on an entry that sets a state. After a restart,
or when the clock is first set, the node runs the latest time that entry should
have run in the past 7 days. It runs those entries oldest first, so a pair ends
in the state the newer one set.

## Worked example: linking off at night, on in the morning

This is the **Night mode: linking off at 22:00, on at 06:00** template. Add it
from **Add from a template...**, then check the two entries.

| Field | Entry 1 | Entry 2 |
|---|---|---|
| Name | Night mode on | Night mode off |
| On | set | set |
| When | At a time of day | At a time of day |
| Time | 22:00 | 06:00 |
| Days | every day | every day |
| Action | Run commands | Run commands |
| Commands | `*912` | `*911` |
| Run after a restart | set | set |

Press **Save**. At 22:00 the node refuses link commands; at 06:00 it accepts
them again. If the node restarts at 03:00, it re-applies the 22:00 entry, so
linking stays off. If it restarts at 07:00, the 06:00 entry wins and linking is
on.

## Switch the scheduler off and on

**Scheduler on at start-up** turns every entry on or off and is saved. The DTMF
command `sched_disable` stops the scheduler until the node restarts or
`sched_enable` turns it on again. The replies are **SKDIS** and **SKENA**. These
two codes have no default, so add them under **Settings > DTMF commands**. The
dashboard tile then says "Off by DTMF until restart". Switching the scheduler
back on does not make up runs missed while it was off, and start-up entries do
not run late either.

## Import and export rpt.conf schedules

**Import from rpt.conf** takes the `[schedule]` and `[macro]` stanzas from
AllStarLink's `rpt.conf`; macro text becomes the entry's commands, and the page
reports the lines it skipped. **Export as rpt.conf** writes the list back in
that form, with the entries AllStarLink cannot express as comments.

Entries are part of **Download backup** and of a restore, and a factory reset
removes them. The rest of the node is in [the user guide](../user-guide.md).
