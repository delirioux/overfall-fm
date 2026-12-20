#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The Firmware Hub's card: fmhub.json and its picture within the hub's rules (docs/HUB.md).
   One wrong field and the hub drops the whole file: no picture, no PLAY, no cheat sheet.
     python3 tests/sa_hub_test.py [folder]        (exit 0: fine)"""
import json, os, re, sys
from PIL import Image

KINDS = {"synth", "groove", "drums", "chords", "tracker", "other"}
DEVICES = {"m-vave-fm-1", "m-vave-smk-37-pro", "m-vave-smk-37-elite", "m-vave-mke-p37"}
KEYS = {"what", "displayname", "author", "kinds", "video", "devices", "play", "editor", "cheat", "image",
        "sounds", "color", "verify"}
SOUNDS = r"none|own(: ?\S.*)?|CC0: ?\S.*|public domain: ?\S.*|licensed: ?\S.*, ?\S.*|"
LINK = r"https?:|www\.|[<>`]"


def check(root):
    bad = []
    try:
        with open(os.path.join(root, "fmhub.json"), encoding="utf-8") as f:
            d = json.load(f)
    except (OSError, ValueError) as e:
        return ["fmhub.json: %s" % e]
    if not isinstance(d, dict):
        return ["fmhub.json: not an object"]

    def text(key, lo, hi):
        v = d[key]
        if not isinstance(v, str) or not lo <= len(v) <= hi or re.search(LINK, v):
            bad.append("%s: plain text, %d to %d characters, no links or code" % (key, lo, hi))

    for k in sorted(set(d) - KEYS):
        bad.append("%s: not a field the hub knows" % k)
    if "what" not in d:
        bad.append("what: missing")
    for key, lo, hi in (("what", 1, 300), ("displayname", 2, 40), ("author", 2, 60)):
        if key in d:
            text(key, lo, hi)
    kinds = d.get("kinds")
    if not isinstance(kinds, list) or not kinds or not all(k in KINDS for k in kinds):
        bad.append("kinds: a list out of " + ", ".join(sorted(KINDS)))
    dev = d.get("devices", [])
    if not isinstance(dev, list) or not all(x in DEVICES for x in dev) or (dev and "m-vave-fm-1" not in dev):
        bad.append("devices: a list with m-vave-fm-1 in it, or left out")
    for key in ("play", "editor", "cheat", "video"):
        if key in d and not re.fullmatch(r"https://\S+", str(d[key])):
            bad.append("%s: a whole https:// address" % key)
    for key in ("play", "cheat"):
        if key not in d:
            bad.append("%s: missing (the hub does without, our card does not)" % key)
    if not re.fullmatch(SOUNDS, str(d.get("sounds", ""))):
        bad.append('sounds: exactly "none", or "own: <what>", "CC0: <source>", "public domain: <source>", '
                   '"licensed: <source>, <licence>"')
    if "color" in d and not re.fullmatch(r"#[0-9A-Fa-f]{6}", str(d["color"])):
        bad.append("color: #RRGGBB")
    img = d.get("image")
    if not isinstance(img, str) or not img or re.match(r"/|\w+:", img) or ".." in img:
        bad.append("image: the path of a file in the repository, not an address")
        return bad
    path = os.path.join(root, img)
    try:
        size = os.path.getsize(path)
        with Image.open(path) as im:
            (w, h), fmt = im.size, im.format
    except OSError as e:
        bad.append("image: %s" % e)
        return bad
    if fmt not in ("PNG", "WEBP", "JPEG"):
        bad.append("image: PNG, WebP or JPEG, not %s" % fmt)
    if w != h or not 240 <= w <= 1024:
        bad.append("image: square, 240 to 1024 pixels, not %d x %d" % (w, h))
    if size > 300000:
        bad.append("image: at most 300 KB, not %d bytes" % size)
    return bad


if __name__ == "__main__":
    here = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    errors = check(here)
    for line in errors:
        print("sa_hub_test: " + line, file=sys.stderr)
    if errors:
        sys.exit("sa_hub_test: the hub would drop fmhub.json, see docs/HUB.md")
    print("sa_hub_test: fmhub.json and its picture fit the hub's rules")
