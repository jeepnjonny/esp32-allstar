#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the voice word pack (words.pak) for the node's announcements.

The node speaks the way app_rpt does: it plays AllStarLink's rpt/ phrases
("connected to", "node", ...) and Asterisk's English prompts for digits,
letters and numbers, back to back. This script gathers those recordings,
converts them to 8 kHz mu-law and packs them into one file that you upload
on the node's Settings > Announcements and voice page.

The recordings are not stored in this repository. They come from:
  * Asterisk core sounds (English, mu-law), by Allison Smith,
    CC BY-SA 3.0: https://downloads.asterisk.org/pub/telephony/sounds/
  * AllStarLink's rpt sounds, from the asl3-asterisk package build
    (GPL-2.0): https://github.com/AllStarLink/asl3-asterisk/tree/<commit>/rpt-sounds
The pack carries these credits in its "_credits" entry; the node shows them.

Usage:
  build_word_pack.py --download -o words.pak
  build_word_pack.py --core asterisk-core-sounds-en-ulaw-1.6.1.tar.gz --rpt path/to/rpt-sounds -o words.pak

Needs ffmpeg (or sox) for the few rpt sounds stored as GSM.

Pack format (little-endian):
  "ASLW", u32 version (1), u32 count, then count entries of
  {char name[28] (NUL-padded), u32 offset, u32 length}, sorted by name,
  then the data. Offsets are from the start of the file. Audio entries are
  raw 8 kHz mu-law; "_credits" is UTF-8 text.
"""
import argparse
import io
import os
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile
import urllib.request

CORE_VERSION = "1.6.1"
CORE_URL = f"https://downloads.asterisk.org/pub/telephony/sounds/releases/asterisk-core-sounds-en-ulaw-{CORE_VERSION}.tar.gz"
RPT_COMMIT = "8b70289f3d166cbb2100d56598b97f00f5af00db"
RPT_URL = f"https://raw.githubusercontent.com/AllStarLink/asl3-asterisk/{RPT_COMMIT}/rpt-sounds/"
RPT_FILES = """act-timeout-warning.ulaw alllinksdisconnected.ulaw alllinksrestored.ulaw autopatch_on.ulaw
callproceeding.gsm callterminated.gsm connected-to.gsm connected.gsm connecting.ulaw connection_failed.gsm
down.gsm fast.gsm frequency.ulaw functioncomplete.pcm goodafternoon.ulaw goodevening.ulaw goodmorning.ulaw
hipwr.ulaw id.gsm in-call.ulaw invalid-freq.ulaw keyedfor.ulaw latitude.ulaw localmonitor.ulaw login.ulaw
longitude.ulaw lopwr.ulaw macro_busy.ulaw macro_notfound.ulaw medpwr.ulaw memory_notfound.ulaw minus.ulaw
monitor.ulaw node.gsm node_enabled.ulaw off.ulaw on.ulaw plus.ulaw quick.ulaw remote_already.gsm
remote_busy.ulaw remote_cmd.pcm remote_disc.gsm remote_go.ulaw remote_monitor.pcm remote_notfound.pcm
remote_tx.pcm repeat_only.gsm revpatch-intro.ulaw revpatch-noanswer.ulaw rxpl.ulaw seconds.ulaw simplex.ulaw
sitenorm.ulaw slow.gsm stop.ulaw thetemperatureis.ulaw thetimeis.ulaw thevoltageis.ulaw thewindis.ulaw
timeout-warning.ulaw timeout.ulaw transceive.ulaw txpl.ulaw unauthtx.ulaw unkeyedfor.ulaw up.gsm
version.ulaw""".split()

# The Asterisk prompts the node's phrases use (see main/voice_phrase.c)
CORE_WORDS = (
    [f"digits/{n}" for n in list(range(0, 21)) + list(range(30, 100, 10))]
    + ["digits/hundred", "digits/thousand", "digits/million", "digits/oh", "digits/a-m",
       "digits/p-m", "digits/minus", "digits/star", "digits/pound"]
    + [f"letters/{c}" for c in "abcdefghijklmnopqrstuvwxyz"]
    + ["letters/dot", "letters/dash", "letters/slash"]
    + [f"phonetic/{c}_p" for c in "abcdefghijklmnopqrstuvwxyz"]
    + ["and"]
)

CREDITS = f"""Voice word pack for the ESP32 AllStar node.

Digits, letters, numbers and the phonetic alphabet: Asterisk core sounds
(English) {CORE_VERSION}, recorded by Allison Smith, Copyright (C) 2003-2008
Allison Smith, licensed CC BY-SA 3.0 (creativecommons.org/licenses/by-sa/3.0/us/).
https://downloads.asterisk.org/pub/telephony/sounds/

AllStarLink phrases (rpt/*): AllStarLink asl3-asterisk rpt-sounds,
commit {RPT_COMMIT[:12]}, distributed by AllStarLink, Inc. under the GPL-2.0.
https://github.com/AllStarLink/asl3-asterisk

Converted to 8 kHz mu-law and packed by tools/voice/build_word_pack.py.
"""

NAME_LEN = 28
MULAW_EXT = (".ulaw", ".ul", ".pcm", ".mu")   # Asterisk's .pcm format is mu-law too


def fetch(url):
    with urllib.request.urlopen(url, timeout=60) as r:
        return r.read()


def to_mulaw(data, ext):
    """Return 8 kHz mono mu-law bytes for a sound file's contents."""
    if ext in MULAW_EXT:
        return data
    with tempfile.TemporaryDirectory() as d:
        src = os.path.join(d, "in" + ext)
        dst = os.path.join(d, "out.ul")
        with open(src, "wb") as f:
            f.write(data)
        if shutil.which("ffmpeg"):
            fmt = ["-f", "gsm"] if ext == ".gsm" else []
            cmd = ["ffmpeg", "-v", "error", "-y", *fmt, "-i", src, "-ac", "1", "-ar", "8000", "-f", "mulaw", dst]
        elif shutil.which("sox"):
            cmd = ["sox", src, "-r", "8000", "-c", "1", "-t", "ul", dst]
        else:
            sys.exit("need ffmpeg or sox to convert " + ext + " sounds")
        subprocess.run(cmd, check=True)
        with open(dst, "rb") as f:
            return f.read()


def core_sounds(src):
    """Map 'digits/5' -> mu-law bytes from the core sounds tarball or folder."""
    want = set(CORE_WORDS)
    out = {}
    if src is None:
        print("downloading", CORE_URL, file=sys.stderr)
        src = io.BytesIO(fetch(CORE_URL))
    if isinstance(src, str) and os.path.isdir(src):
        for w in want:
            p = os.path.join(src, w + ".ulaw")
            if os.path.exists(p):
                with open(p, "rb") as f:
                    out[w] = f.read()
    else:
        tf = tarfile.open(fileobj=src, mode="r:gz") if not isinstance(src, str) else tarfile.open(src, "r:*")
        for m in tf.getmembers():
            name = m.name[2:] if m.name.startswith("./") else m.name
            base, ext = os.path.splitext(name)
            if m.isfile() and ext == ".ulaw" and base in want:
                out[base] = tf.extractfile(m).read()
    missing = want - set(out)
    if len(missing) > 10:
        sys.exit("core sounds missing: " + ", ".join(sorted(missing)))
    if missing:     # the node skips a word it doesn't have
        print("warning: core sounds missing: " + ", ".join(sorted(missing)), file=sys.stderr)
    return out


def rpt_sounds(src):
    out = {}
    for fn in RPT_FILES:
        base, ext = os.path.splitext(fn)
        if src:
            p = os.path.join(src, fn)
            if not os.path.exists(p):
                sys.exit("rpt sound missing: " + p)
            with open(p, "rb") as f:
                data = f.read()
        else:
            data = fetch(RPT_URL + fn)
        out["rpt/" + base] = to_mulaw(data, ext)
    return out


def write_pack(entries, path):
    names = sorted(entries)
    for n in names:
        if len(n.encode()) >= NAME_LEN:
            sys.exit("name too long for the pack: " + n)
    head = 12 + len(names) * (NAME_LEN + 8)
    blob, index, off = bytearray(), bytearray(), head
    for n in names:
        d = entries[n]
        index += struct.pack("<%dsII" % NAME_LEN, n.encode(), off, len(d))
        blob += d
        off += len(d)
    with open(path, "wb") as f:
        f.write(b"ASLW" + struct.pack("<II", 1, len(names)) + index + blob)
    return off


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--download", action="store_true", help="fetch both sound sets from their official sources")
    ap.add_argument("--core", help="asterisk-core-sounds-en-ulaw tarball, or its extracted folder")
    ap.add_argument("--rpt", help="folder holding AllStarLink's rpt-sounds")
    ap.add_argument("-o", "--out", default="words.pak")
    a = ap.parse_args()
    if not a.download and not (a.core and a.rpt):
        ap.error("give --download, or both --core and --rpt")
    entries = {}
    entries.update(core_sounds(a.core))
    entries.update(rpt_sounds(a.rpt))
    entries["_credits"] = CREDITS.encode()
    size = write_pack(entries, a.out)
    secs = sum(len(v) for k, v in entries.items() if k != "_credits") / 8000
    print(f"{a.out}: {len(entries)} entries, {size / 1e6:.2f} MB, {secs:.0f} s of audio")


if __name__ == "__main__":
    main()
