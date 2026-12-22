---
title: Set up DTMF logins
---

# Set up DTMF logins

With at least one DTMF login set up, the protected commands work only after
someone logs in from the radio: `*A1`, then a 4-digit ID, then the 6-digit
code from an authenticator app. Linking and status commands still work for
anyone who can key the radio.

The web page never needs a DTMF login, and neither does the scheduler.

## What a login protects

Each row of the command table has a **Login** tick. With at least one login
set up, a ticked command is refused until someone is logged in.

The default table ticks these commands:

| Code | Command |
|---|---|
| `*902` / `*903` | Transmitter on / off |
| `*907` / `*908` | RX timeout timer on / off |
| `*911` / `*912` | Linking commands on / off |
| `*917` / `*918` | User commands on / off |
| `*919` / `*920` | Alternate hang time / normal hang time |
| `*933` / `*934` / `*935` | Announcements on / off / only after a command |
| `*945` / `*946` | Link activity timer on / off |
| `*949` / `*950` | Refuse / accept incoming links |
| `*60`, `*61`, `*62`, `*63`, `*66`, `*640` to `*646` | Radio control (not `*65`) |

These default commands need no login: `*1`, `*2`, `*3`, `*70`, `*711` to
`*725`, `*806` to `*818`, `*01` to `*05`, `*65` and `*A1` to `*A3`.

A command that the node refuses for another reason, such as linking while the
transmitter is off, stays refused after a login.

## Before you start

- Log in to the web page. The settings in this guide are on the **DTMF
  commands** page under **Settings**.
- Let the node know the correct time. It uses NTP when it has internet
  access. Without NTP, it takes the time from the browser when you log in to
  the web page.
- Install an authenticator app on your phone, for example Google
  Authenticator, Aegis or FreeOTP.

## Add a login and make its key

1. On **Settings > DTMF commands**, find the **DTMF logins** table.
2. Press **Add** and fill in:
   - **ID (4 digits)**: the ID you key after `*A1`, for example `1234`.
   - **Name**: a label for the list, for example your callsign.
3. Save the section.
4. Under the table, pick the ID in the list and press **Make a new key**.
   The node makes a random key and shows it once, with an *add to
   authenticator* link.
5. Type the key into the app as a time-based key (6 digits, 30 seconds), or
   open the link on the phone and add the entry.
6. Check the line under the table. It reads `Keys set: 1234 yes` when the ID
   has a key, and `1234 NO` when it does not.

The key is shown one time only. If you lose it, press **Make a new key** again
and confirm. The old entry in the app stops working.

You can add up to 8 logins. Each ID must be 4 digits and must be different
from the other IDs.

## Log in from a radio

Key `*A1`, then the ID and the code with no pause between them. End with `#`,
or wait 2 seconds:

```
*A1 1234 482913   ->  key *A11234482913 #
```

- The node answers **R** in CW, or two beeps in voice, when the login works.
- The node answers **?** when the login fails.
- Give the ID and the code as 10 digits after `*A1`. A pause of 2 seconds
  before the code ends the command early, and the node answers **?**.
- One person can be logged in at a time. A new login replaces the old one.
- `*A3` logs out. The node answers with the done tones.
- `*A2` always answers with the done tones, logged in or not. To see who is
  logged in, add the **Control operator** tile: it shows the ID and the time
  left, or *nobody*.

The login works from the radio on port 1, from the front-panel mic, from a
phone app, from a linked node, and from port 2. While it is open, the ticked
commands work for every source on this node. A macro needs the login when a
command inside it needs the login.

## How long a login lasts

A login ends on `*A3`, after 5 minutes with no command, or when the node
restarts. Any command you key starts the 5 minutes again, even a command that
the node refuses.

## When a login fails

The node answers **?** for all of these:

| Cause | What to do |
|---|---|
| The ID is not in the list | Add the ID and save it |
| The ID has no key | Press **Make a new key** for that ID |
| The code is wrong | Key it again from the app |
| The code was already used | Wait for the next code, 30 seconds later |
| The node clock is wrong | Set the clock with NTP, or log in to the web page |
| The ID is locked out | Wait one minute |

Five wrong codes for one ID lock that ID for one minute. Other IDs still work
during the lockout, and the node does not lock an ID that is not in the list.

Each code works one time. The app shows a new code every 30 seconds. The node
also accepts the code for the 30 seconds before and after the current one, to
cope with a small clock difference.

## Change or remove a login

- **Remove an ID**: press **Remove** on its row and save the section. Logins
  with that ID stop working. A login that is already open stays open until it
  times out or someone keys `*A3`.
- **The key of a removed ID stays in the node.** If you add the same ID again,
  the old key works again and the line reads `yes`.
- **Replace a key**: press **Make a new key** for that ID.
- **Turn protection off**: remove every ID and save. Then no command needs a
  login and every command works for anyone who can key the radio. `*A1` then
  answers **?**, because there is nothing to log in to.
- **Erase all keys**: a factory reset erases the settings and all keys.

A login ID and its key are not in a backup file made with **Download backup**.
