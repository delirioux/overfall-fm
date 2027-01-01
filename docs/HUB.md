# The Firmware Hub's card

Read this before changing `fmhub.json`, the card's picture (`docs/overfall-fm-hub.png`), or anything they point to.

The card on [thefirmwarehub.com](https://thefirmwarehub.com/#fw-overfallfm) is made from `fmhub.json` in the root of
the default branch, `main`. A program reads it: **one wrong field and the hub drops the whole file**, so the picture,
PLAY, the cheat sheet and the colour all go. Installing keeps working, as name, version and package come from the release.

## The steps

1. Look at the hub's own rules, they may have changed: <https://thefirmwarehub.com/kb/#fmhub>. If they differ from the
   table, change the table and `tests/sa_hub_test.py` first.
2. Make the change on `dev` and run `python3 tests/sa_hub_test.py` (`tests/sa_tests.sh`, and so the build, runs it too).
3. Once it is on `main`: the hub's "Check your file" on that same page, with `delirioux/overfall-fm`. It must say "Fine".
4. The hub reads the file every three hours and serves its own copy of the picture, so the card follows later. The
   list "What the hub read last" says whether the file is on the card, and if not, why.

## New versions

The hub finds a release's package by its file name. Its pattern for Overfall FM (`assetPkg` in
<https://thefirmwarehub.com/catalog.json>) is `overfall-fm-[\d.]+-55206a6\.fwsc`: the commit of 0.6 is fixed in it, so
our own names, with a new commit each time, do not match. Most likely that is why the card stayed at 0.7.8 (2 January 2027).

So each release carries its package twice, byte for byte the same: under its own name, and as
`overfall-fm-X.Y-55206a6.fwsc` for the hub (the `release` job in `.github/workflows/firmware.yml`). Once the hub's pattern
takes any commit (`overfall-fm-[\d.]+-[0-9a-f]+\.fwsc`, as Sardine's does), the second one can go.

## The fields (as of 20 December 2026)

| Field | What the hub takes |
|---|---|
| `what` | English, plain text, up to 300 characters (longer is cut); no HTML, code or links; this version, not plans |
| `displayname` | optional; 2 to 40 characters, not another firmware's name |
| `author` | optional; 2 to 60 characters, no links |
| `kinds` | a list out of `synth`, `groove`, `drums`, `chords`, `tracker`, `other`; the first counts |
| `devices` | optional, the FM-1 when left out; a list without `m-vave-fm-1` takes the card off the FM-1 page |
| `play`, `editor`, `cheat` | optional; a whole `https://` address. Our card always has `play` and `cheat` |
| `video` | optional; about a minute: YouTube, Vimeo, or an `.mp4` over https |
| `image` | a **path in the repository**, not an address; square, 240 to 1024 pixels, PNG, WebP or JPEG, at most 300 KB |
| `sounds` | where samples come from, in one of these forms only: `none`, `own`, `own: <what>`, `CC0: <source>`, `public domain: <source>`, `licensed: <source>, <licence>` |
| `color` | optional; `#RRGGBB`, and not very dark |
| `verify` | only needed to get listed; may stay |

`none` takes no explanation after it. It is right as long as the firmware and the repository carry no samples; when one
comes in, `sounds` changes in the same commit.
