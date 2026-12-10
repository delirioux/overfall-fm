<p align="center">
<img src="assets/logo-banner.png" alt="Overfall FM" width="100%">
</p>

# Overfall FM

A live mixing groovebox for the M-VAVE FM-1, churned where the currents meet.

Overfall FM is a smaller version of [Overfall](https://github.com/delirioux/overfall), built for the FM-1. You
build a groove track by track, save what you hear as patterns, and chain the patterns into a song. When you want
help, a composer writes a part for a track, or a whole groove. It is not tied to one genre: you can make any kind of
music with it.

It brings [Overfall](https://github.com/delirioux/overfall)'s sounds, styles and workflow to the FM-1, on top of
[Felucca](https://github.com/hugelton/Felucca), built on the experience of [Sardine](https://github.com/delirioux/sardine).

> **Status:** 0.1, the first release. The test build follows the dev branch: it changes often and is not a release.

## Try it

This is the dev branch: its links are the test build's, under /dev/ (main's, without it, are the release's).

- **[Try it in your browser](https://delirioux.github.io/overfall-fm/dev/try/)**: this test build, running as on the FM-1.
- **[Install it on your FM-1](https://delirioux.github.io/overfall-fm/dev/install/)**: connect the FM-1 by USB and use
  Chrome or Edge. Back up your projects and presets first.
- The release (0.1): [try it](https://delirioux.github.io/overfall-fm/try/) or
  [install it](https://delirioux.github.io/overfall-fm/install/).

The buttons on one page: the [cheat sheet](https://delirioux.github.io/overfall-fm/cheatsheet/). What comes next is on the [roadmap](docs/ROADMAP.md).

## What it does

1. **Tracks:** a GROOVE track on top, then up to six tracks, built up one by one: DRUMS, BASS, CHORDS, LEAD, ARP (a
   chord arpeggiated) and SFX (risers, impacts, textures now and then). An empty groove has none; a generated one
   only some. Each has its own sound, pages, volume, mute and solo. A synth track's FX pages: TRACK, SOUND (CUTOFF,
   RESO, DRIVE, ENV), ARP, GATE, SPACE, PUMP, FEEL, FEEL 2, MANUAL. Its sound's fine-tuning is SOUND EDIT: SEQ on SOUND,
   then FX turns the engine's pages, as Overfall's (FM: ALGO, RATIOS, LEVELS, DECAYS, SUSTAINS, AMP, OP 1 to OP 4 on the
   knobs; ANALOG: OSC, CHARACTER, FILTER, FILTER ENV, AMP ENV; PHYSICAL, WAVETABLE and TAPE theirs), HOME back to SOUND.
   Drawn: the envelopes' shapes (the stage turned lit), FM's operators and who modulates whom, a bar or an envelope
   each. At once, the edited cards lit; the edits stay with that sound on that track, in the pattern and the session. A
   setting that does nothing on a track is hidden.
2. **Patterns:** SAVE twice (SAVE's second page, PATTERNS on STORE) stores the band exactly as it sounds into one of 8 patterns; nothing is saved until you do.
3. **CHAIN:** patterns in order, each played as often as you set: that is the song.
4. **The composer:** GENERATE writes a track's part, or a whole new groove, when you ask for it.
5. **EVOLVE:** the band keeps varying a little as it plays.
6. **Record from the keys:** REC records what you play on the keys or over MIDI into a track.
7. **Step editing:** EDIT opens a page per track, and one per drum of the kit (PRESETS turns through them). A drum: the
   16 lowest keys are the steps. A synth track: KNOB 1 picks the step, the key is the note (the chord's notes half lit).
   A key: the shortest note; again: a sixteenth longer, up to the bar's end; held: off. MIDI in works the same.
   EDIT is live: every change is in the loop at once. KNOB 1 STEP, KNOB 2 LENGTH (drums: ROLL, a hit split in X2 X3 X4 X6), KNOB 4 FILL on every EDIT page;
   FILL's CURR takes the track back to how EDIT found it (the cancel), SEQ is done.
8. **Overfall's sounds and styles:** Overfall's own synths (analog, FM, physical models, wavetables, the tape keyboard) with its 389 sounds and its 16 drum kits; its 27 styles, from house to nu-metal, melodic EDM and trap, plus 14 more club styles, on Overfall's sounds too. Every synth voice runs from RAM (Felucca's own synth engines retired; a groove saved with one of their sounds gets its role's first sound).
9. **Siren Space:** every track has its own place in the stereo field.
10. **Live moves:** fills, breaks, sweeps and fades on held buttons.

## At power-on

The start page, as on Overfall: CONTINUE LAST GROOVE (at power-on the groove you had before switching off; nothing else brings it back), NEW EMPTY GROOVE (HOUSE, C MAJOR, I V vi IV, 120 BPM, 4/4), COMPOSE A GROOVE (a groove in a style, key, tempo and time,
its tracks written by the composer: on its DONE, KNOB 1 picks A GROOVE, growing from an intro and evolving, or A SONG, intro
to outro as PATTERNS 1-5 in the CHAIN) and LOAD A GROOVE (THE DEMO first: Overfall's tour made again on the FM-1, its parts composed here, round and round, STOP ends it; then a session you saved). PRESETS or KNOB 1
picks, SEQ starts; HOME skips to the fresh groove.

**SESSIONS** (the SAVE button's page): eight sessions in the flash, each the groove playing,
its eight PATTERNS and the CHAIN's song. KNOB 1 picks, SEQ saves (LOAD is the start page's LOAD A GROOVE, where KNOB 1 and SEQ load one). A save while playing is written
once you stop; a load stops the band (PLAY plays it). Two copies of each: a power cut while saving loses nothing.

## Controls

| Button | Tap | Held |
| --- | --- | --- |
| HOME | the tracks; on HOME: VIEW (every track's scope and EQ, full screen) | the start page; then HOME: MENU, MIDI OUT, SYSTEM, DIAG |
| PRESETS | the next track | |
| FX | the track's next page; on HOME: opens the track picked (the GROOVE: its pages, ADD TRACK the last) | on HOME, a track's row: arms DELETE (SEQ deletes it) |
| GLO | the MIXER (a column per track, PRESETS picks a track: KNOB 1 LEVEL, 2 PUMP, 3 ENERGY, 4 ON / MUTE / SOLO), STYLE, LIVE, then PATTERNS (KNOB 1 picks a pattern, KNOB 2 the ACTION: PLAY, SAVE, CLEAR, SONG, COMPOSE; SEQ does it) and CHAIN (the patterns in order, each for its bars) | |
| SCL | the key, the scale (MINOR, DORIAN, PHRYGIAN, MAJOR, LYDIAN) and the chords; SCL again: CHORD (TRIADS, 7THS, 9THS), at once | |
| SELECT | the tempo, from any page | |
| ALGORITHM | | |
| SEQ | enter: drops what waits on the next bar; on a page, its own (START, ADD TRACK, DELETE, PATTERNS, EDIT: done) | GENERATE: the track picked or open written new by the composer, from the next bar (the GROOVE: new chords and every track) |
| SAVE | SESSIONS (KNOB 1 or PRESETS picks, SEQ saves the whole groove); again: PATTERNS on STORE (KNOB 1 picks 1–8, SEQ stores the band exactly as it sounds); again: SESSIONS | |
| EDIT | the step editor: a page per track, per drum (PRESETS through them) | tape stop |
| REC | records the keys or MIDI into the track picked (HOME) or open: a bar's count-in, then bar after bar until REC again (EDIT writes steps) | wobble |
| ENV | ADD TRACK: opens it (again: closes it) | fill |
| ARP / LFO | | break / sweep |
| OCT- / OCT+ | the keys' octave | wash / throw |
| PLAY | start / pause (on from there) | fade out, then stopped: from the 1 (paused: at once) |

The keys only play music or enter steps; they never change settings. On HOME they play the track picked (its row
opens wide, as Overfall's): along with the band, or to try its sound when stopped; the DRUMS: the kit across the keys,
kick lowest; the GROOVE: nothing. With a synth track picked, the notes of the chord playing are half lit on the keys.

**ADD TRACK**, the GROOVE's last page (ENV opens it from anywhere), as Overfall's: DRUMS, or a role of your choosing
(BASS, CHORDS, PAD, LEAD, PLUCK, ARP, SFX), as often as you like (four ARPs, two leads ...) up to six tracks: DRUMS
and five more. PRESETS or KNOB 1 picks, SEQ adds it (SEQ enters everywhere): it gets the style's sound of that kind (a
second one of a role: another sound), the composer writes its part by its role, it plays from the next bar, HOME shows
it picked. A composed LEAD moves on in 4-bar phrases (the motif, the motif moved, an answer, home to the root), on
over the CHAIN's patterns; steps you edit play as written. To delete one: FX held on its row, then SEQ within two seconds. A track's INSTR turns through the sounds its
role suits: LEAD the leads, keys and pads; CHORDS and PAD keys and pads; BASS the basses; PLUCK and ARP keys and leads;
SFX the FX sounds (an FX sound goes nowhere else). The last two slots play Overfall's own sounds only. The **MIXER** is Overfall's: a column for each track in the groove, PRESETS picks a track, the knobs its LEVEL, PUMP, ENERGY and ON / MUTE / SOLO.

**COMPOSE A GROOVE**, step by step as Overfall's: STYLE, KEY+TEMPO (key, scale, tempo, time), TRACKS (the bass, chords and lead sounds and
the kit), CHORDS (the progression, and Overfall's BEAT and BASS LINE on KNOBs 3 and 4), DONE; each step starts filled in from the
style. On a track, KNOB 4 is Overfall's BEAT on DRUMS, BASS LINE on BASS and DENSITY on the others (fewer or more notes); each
writes the part anew from the next bar. SEQ held: a new take, random each time. PRESETS goes through the steps, SEQ writes it (DONE: KNOB 1, A GROOVE or A SONG)
from any of them and opens HOME on it, playing from PLAY. COMPOSE has the same steps.

**MENU** (HOME held: the start page, HOME again: MENU): COLOR, LOOK, SNAP, CLOCK and the CPU (now, the highest since power-on, the worst audio block);
HOME again: MIDI OUT (every track with its channel: PRESETS picks, KNOB 1 the channel; ARP 4 and SFX 5 out of the box. MIDI in, on any channel, plays the track picked on HOME or open, as the keys do; over USB the notes on these channels are left alone, a DAW sending them back; by the TRS input every note is taken); again: SYSTEM (CORE 1: the second core, core 0 runs the rest; ON out of the box, a change from the next power-on; MSG: how long a message stays on the screen, 1 to 5 s); again: DIAG (KNOB 1 ON or OFF, OFF out of the box: the measuring costs CPU. ON: the CPU in the header, each track's share of it on HOME in place of its level, and this page: PEAK, the worst half of the last second, a crack over 100 %; each core's load now and its highest; BLOCK or SHED; MISS, the halves not done in time). Under load (the voices' gate, 70 %, or a MISS in the last second) the screen draws ten times a second at most and VIEW's scopes wait: the audio first.

## Licence

GPL-3.0, see [LICENSE](LICENSE).
