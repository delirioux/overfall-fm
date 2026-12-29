<p align="center">
<img src="assets/logo-banner.png" alt="Overfall FM" width="100%">
</p>

# Overfall FM

A live mixing groovebox for the M-VAVE FM-1, churned where the currents meet.

Overfall FM is a smaller version of [Overfall](https://github.com/delirioux/overfall), built for the FM-1. You
build a groove track by track, save what you hear as patterns, and chain the patterns into a song. When you want
help, a composer writes a part for a track, or a whole groove. It is not tied to one genre: you can make any kind of
music with it.

It brings [Overfall](https://github.com/delirioux/overfall)'s instruments, styles and workflow to the FM-1, on top of
[Felucca](https://github.com/hugelton/Felucca), built on the experience of [Sardine](https://github.com/delirioux/sardine).

> **Status:** 0.9.4. The test build follows the dev branch: it changes often and is not a release.

## Try it

This is the dev branch: its links are the test build's, under /dev/ (main's, without it, are the release's).

- **[Try it in your browser](https://delirioux.github.io/overfall-fm/dev/try/)**: this test build, running as on the FM-1.
- **[Install it on your FM-1](https://delirioux.github.io/overfall-fm/dev/install/)**: connect the FM-1 by USB and use
  Chrome or Edge. Back up your projects and presets first.
- The release (0.9.4): [try it](https://delirioux.github.io/overfall-fm/try/) or
  [install it](https://delirioux.github.io/overfall-fm/install/).

How it all works: the [manual](docs/MANUAL.md). The buttons on one page: the [cheat sheet](https://delirioux.github.io/overfall-fm/cheatsheet/). What comes next is on the [roadmap](docs/ROADMAP.md).

Where each button takes you: the [Overfall FM button map basic](docs/button-map-basic.png).

## What it does

1. **Tracks:** a GROOVE track on top, then up to six tracks, built up one by one: DRUMS, BASS, CHORDS, LEAD, ARP (a
   chord arpeggiated: UP, DOWN, UP-DN, DN-UP, CONVRG, DIVRG, RANDOM, THUMB, PINKY, STRUM, 2+1 and 3+1, two or three
   notes at once then one) and SFX (risers, impacts, textures, by hand only: the composer never adds it). An empty
   groove has none; a generated one only some. Each has its own instrument, pages, level, mute and solo. A synth track's FX pages: TRACK, INSTRUMENT (the list by KIND and MOOD, with GLIDE), SOUND (CUTOFF,
   RESO, DRIVE, ENV), EFFECT, ARP, GATE, SPACE, PUMP, FEEL, FEEL 2, MANUAL (with MUTE). Its instrument's fine-tuning is SOUND EDIT: SEQ on SOUND,
   then FX turns the engine's pages, as Overfall's (FM: ALGO, RATIOS, LEVELS, DECAYS, SUSTAINS, AMP, OP 1 to OP 4 on the
   knobs; ANALOG: OSC, CHARACTER, FILTER, FILTER ENV, AMP ENV; PHYSICAL, WAVETABLE and TAPE theirs), HOME back to SOUND.
   Drawn: the envelopes' shapes (the stage turned lit), FM's operators and who modulates whom (ALGO: CHAIN, 2 PAIRS,
   3 TO 1, 1 TO 3), a bar or an envelope each. At once, the edited cards lit; the edits stay with that instrument on that track, in the pattern and the session. A
   setting that does nothing on a track is hidden. EFFECT, on LEAD, CHORDS, BASS and DRUMS: one a track, SOFT, HARD, FOLD, FUZZ, CRUSH,
   PHASER, FLANGE or CHORUS, its DEPTH, TONE (the moving ones: SPEED) and MIX, drawn as you turn. DRUM EDIT (after fm1-loom's steps): EDIT on DRUMS (again: out); the white
   keys the 16 steps (a tap a hit on or off; held, its tricks on the knobs: ACCENT, CHANCE 100 to 25 %, ROLL, NUDGE),
   the black keys the drums (KICK first: picked and heard); KNOB 1 the drum, 2 SOLO, 4 FILL; STEPS shows two rows of eight, the drum's hits filled, the
   others' a tick; FX: KIT, the drum's own TUNE, TONE, DECAY and its LEVEL; HOME back.
2. **Patterns:** SAVE twice (SAVE's second page, PATTERNS on STORE) stores the band exactly as it sounds into one of 8 patterns; nothing is saved until you do.
3. **CHAIN:** patterns in order, each played as often as you set: that is the song.
4. **The composer:** GENERATE writes a track's part, or a whole new groove, when you ask for it.
5. **EVOLVE:** the band keeps varying a little as it plays.
   **FREEZE** stops everything that moves on by itself (EVOLVE, ARC, CHAIN, LIVE's builds; INTRO plays all in) so
   the groove stays put while you work on it: on by itself while EDIT, DRUM EDIT or SOUND EDIT is open, and by hand
   on HOME, the GROOVE, FX, KNOB 4. KNOB 1 there is the STYLE: your tracks stay, what you add or GENERATE follows it. "FREEZE" shows in the top bar; the settings are kept.
6. **Record from the keys:** REC records what you play on the keys or over MIDI into a track. Forgot REC? SAVE held, CATCH, puts
   the last bar you played along into its track. SCL held is UNDO.
7. **Step editing:** EDIT opens a page per track, and one per drum of the kit (PRESETS turns through them). A drum: the
   16 lowest keys are the steps. A synth track: KNOB 1 picks the step, the key is the note (the chord's notes half lit).
   A key: the shortest note; again: a sixteenth longer, up to the bar's end; held: off. MIDI in works the same.
   KNOB 3 MODE (every synth track but BASS and LEAD; CHORDS and PAD start on CHORD): **NOTE**, a key a note; **CHORD**,
   the steps follow the chord progression: the chord's notes lit, a lit key records the chord (and plays it) with
   itself as the lowest note (root, third or fifth: the inversion, kept as the chords change); the other keys do
   nothing. A chord played on MIDI: its lowest note picks. REC works the same. Turning MODE turns every step over
   (a note to the chord there, a chord to its lowest note): none lost. In MODE NOTE, keys pressed together on a step
   (or a chord on MIDI, or with REC) make that step's own chord, whatever the progression: its root and its type
   (MAJ MIN 7 MAJ7 MIN7 DIM SUS2 SUS4, the nearest), e.g. F A C E: Fmaj7.
   EDIT is live: every change is in the loop at once. KNOB 1 STEP, KNOB 2 LENGTH (drums: ROLL, a hit split in X2 X3 X4 X6), KNOB 4 FILL on every EDIT page;
   FILL's CURR takes the track back to how EDIT found it (the cancel), SEQ is done.
8. **Overfall's instruments and styles:** Overfall's own synths (analog, FM, physical models, wavetables, the tape keyboard) with its 389 instruments and its 16 drum kits, and an orchestra of 31 made for the FM-1 (brass, winds, solo strings, mallets, an organ: they slide into a note, open up, and start their vibrato when held); its 27 styles, from house to nu-metal, melodic EDM and trap, and two of its own: CINEMATIC (wide chords, a few drums) and SCIFI (slow and dark: a deep drone, chords, a second pad and an arp, no drums), plus 14 more club styles, on Overfall's instruments too. Every synth voice runs from RAM (Felucca's own synth engines retired; a groove saved with one of their instruments gets its role's first instrument).
9. **Siren Space:** every track has its own place around you, on its SPACE page: ANGLE (round and round, past +180 to
   -175), DIST, SPEED (16 BARS to 1/8 BAR, 4 BARS at first) and MOVE (STILL, ORBIT, SWAY, FLY-BY); the GROOVE's SPACE
   page: CUES, how strong the cues are (at 0 plain panning).
10. **Live moves:** fills, breaks, sweeps and fades on held buttons.

## Voices, and LIFEGUARD

What the FM-1 plays at once:

- **BASS, CHORDS and LEAD:** up to 5 voices each. Together with the drums they share 16 voices at a time.
- **ARP:** 3 voices of its own. **SFX:** 2 of its own.
- **DRUMS:** any hit, with at most 4 drums ringing at once (the kick is never the one cut short).
- In all, up to 20 synth voices and 4 ringing drums, at 44.1 kHz, rendered in halves of 128 samples (2.9 ms).
- **Two cores:** the tracks are shared out over the FM-1's two cores (MENU > SYSTEM > CORE 1).

Expensive sound is expensive. Every voice costs the chip time, and not every instrument costs the same: a drum ringing,
an FM voice and the tape keyboard cost the most; a wavetable voice the least. To give you more, BASS and PAD voices
run at half the sample rate (their sound lives low), the sequencer runs from RAM, and the notes of each bar are
worked out ahead, a slice at a time, so the bar line costs little extra.

When it gets too busy, **LIFEGUARD** steps in. It would rather drop a note than let the sound crack:

0. **Tails you can't hear:** a release ends once its real level (envelope, velocity and the track's LEVEL) drops
   under −66 dB, and sooner the busier it gets: −60 dB from 50 % load, −54 dB from 65 %, −48 dB from 80 %. A busy
   groove hides more. A muted track stops its voices once faded out and starts no new
   notes; unmuted, it comes back on its next note. Nothing audible changes, so this step has no dot.
1. **Before a note:** a load model, with each engine's cost as measured on the FM-1 (MENU > DIAG > BENCH), adds up
   what sounds and what the new note would add. Over 80 % (68 % in a half with a bar line, which has work of its own),
   the note is not played.
2. **The load measured:** with four voices or more sounding and the audio over 70 %, no new voice starts, and voices
   given up fade out faster.
3. **On the bar line:** when the model is over its limit, the oldest release tails fade out first, to make room for
   the new bar's notes. A full 1 is spread over two halves: the drums, the bass and the lead on the beat, the chords
   2.9 ms later.
4. **The voice budget:** at 16 voices, a new note takes over the oldest released or spare voice, never the lowest
   note of a chord or the last of the lead or bass line.
5. **After a busy half:** a half over 85 % of its time lets the quietest fading voice go (SHED).
6. **Inside every half:** before each of its four blocks the time is checked. When the half would not finish in
   time, three voices stop at once (faded over 0.7 ms): a note lost, not a crack. In a half with a bar line six stop;
   and when the half before was already over 85 %, six stop before the bar line's half even starts.

While LIFEGUARD is at work, a **dot blinks at the top of the screen**, in the colour of the strongest step it took
in the last three quarters of a second: **yellow** a note held back (steps 1 and 2), **blue** tails let go on the bar line (3),
**orange** a voice let go after a busy half (5), **purple** voices cut inside a half (6). **Red**: a half finished late
anyway (a MISS: that is a crack). MENU > DIAG shows how close it is: PEAK and
WORST (the busiest half, as % of its time, and what it went on), MISS (halves that did not finish: those are the
cracks) and SHED (voices let go).

## At power-on

The start page, as on Overfall: CONTINUE LAST GROOVE (at power-on the groove you had before switching off; nothing else brings it back), NEW EMPTY GROOVE (HOUSE, C MAJOR, I V vi IV, 120 BPM, 4/4), COMPOSE A GROOVE (a groove in a style, key, tempo and time,
its tracks written by the composer: on its DONE, KNOB 1 picks A GROOVE, growing from an intro and evolving, or A SONG, intro
to outro as PATTERNS 1-5 in the CHAIN) and LOAD A GROOVE (THE DEMO first: Overfall's tour made again on the FM-1, its parts composed here, round and round, STOP ends it; then a session you saved). PRESETS or KNOB 1
picks, SEQ starts; HOME skips to the fresh groove.

**SESSIONS** (the SAVE button's page): eight sessions in the flash, each the groove playing,
its eight PATTERNS and the CHAIN's song. KNOB 1 picks, SEQ saves (LOAD is the start page's LOAD A GROOVE, where KNOB 1 and SEQ load one). A save stops the band
and is written at once; a load stops it too (PLAY plays it). Two copies of each: a power cut while saving loses nothing.

## Controls

| Button | Tap | Held |
| --- | --- | --- |
| HOME | the tracks; on a GROOVE page: back to the tracks | the start page; then HOME: MENU, MIDI, REC, SYSTEM, DIAG |
| PRESETS | the next track | |
| FX | the track's next page; on HOME: opens the track picked (the GROOVE: its pages, ADD TRACK the last) | on HOME, a track's row: arms DELETE (SEQ deletes it) |
| GLO | the MIXER (a column per track, PRESETS picks a track: KNOB 1 LEVEL, 2 PUMP, 3 ENERGY, 4 ON / MUTE / SOLO), STYLE, LIVE, then PATTERNS (KNOB 1 picks a pattern, KNOB 2 the ACTION: PLAY, SAVE, CLEAR, SONG, COMPOSE; SEQ does it) CHAIN (the patterns in order, each for its bars), and MASTER (GLUE, the mix's compressor) | |
| SCL | the key, the scale (MINOR, MAJOR, DORIAN, PHRYGIAN, LYDIAN) and the chords: OFF (no progression: a new empty groove's), a progression, or MY CHORDS; on MY CHORDS SCL again: its chords (KNOB 1 which, 2 ROOT or a key, 3 TYPE: MAJ MIN 7 MAJ7 MIN7 DIM SUS2 SUS4 AUG 6 MIN6 9 MIN9 ADD9 7SUS4 M7B5, 4 COUNT up to 8); SCL again: CHORD (TRIADS, 7THS, 9THS), at once | UNDO: the groove before your last change, from the next bar; again: forward |
| SELECT | the tempo, from any page | |
| ALGORITHM | | |
| SEQ | enter: drops what waits on the next bar; on a page, its own (START, ADD TRACK, DELETE, PATTERNS, EDIT: done) | GENERATE: the track picked or open written new by the composer, from the next bar (the GROOVE: new chords and every track) |
| SAVE | SESSIONS (KNOB 1 or PRESETS picks, SEQ saves the whole groove); again: PATTERNS on STORE (KNOB 1 picks 1–8, SEQ stores the band exactly as it sounds); again: SESSIONS | CATCH: the last bar played along, REC off, into its track (a line in its place, drums onto the beat) |
| EDIT | the step editor: a page per track, per drum (PRESETS through them) | tape stop |
| REC | records the keys or MIDI into the track picked (HOME) or open: a bar's count-in, then bar after bar until REC again (EDIT writes steps) | wobble |
| ENV | ADD TRACK: opens it (again: closes it; one CHORDS track, as one ARP: a chord costs the FM-1 the most) | fill |
| ARP / LFO | | break / sweep |
| OCT- / OCT+ | the keys' octave | wash / throw |
| PLAY | start / pause (on from there) | fade out, then stopped: from the 1 (paused: at once) |

The keys only play music or enter steps; they never change settings. On HOME they play the track picked (its row
opens wide, as Overfall's): along with the band, or to try its sound when stopped; the DRUMS: the kit across the keys,
kick lowest; the GROOVE: nothing, the chord playing lit. With a melodic track picked or open, the notes of the chord playing are half lit on the
keys and the notes it plays full lit; muted (or out by a SOLO): only the chord, to play along.

**ADD TRACK**, the GROOVE's last page (ENV opens it from anywhere), as Overfall's: DRUMS, or a role of your choosing
(BASS, CHORDS, PAD, LEAD, PLUCK, ARP, SFX), as often as you like (four ARPs, two leads ...) up to six tracks: DRUMS
and five more. PRESETS or KNOB 1 picks, SEQ adds it (SEQ enters everywhere): it gets the style's instrument of that kind (a
second one of a role: another instrument), the composer writes its part by its role, it plays from the next bar, HOME shows
it picked. A composed LEAD moves on in 4-bar phrases (the motif, the motif moved, an answer, home to the root), on
over the CHAIN's patterns; steps you edit play as written. To delete one: FX held on its row, then SEQ within two seconds. A track's INSTR turns through the instruments its
role suits: LEAD the leads, keys and pads; CHORDS and PAD keys and pads; BASS the basses; PLUCK and ARP keys and leads;
SFX the FX instruments (an FX instrument goes nowhere else). The **MIXER** is Overfall's: a column for each track in the groove, PRESETS picks a track, the knobs its LEVEL, PUMP, ENERGY and ON / MUTE / SOLO.

**COMPOSE A GROOVE**, step by step as Overfall's: STYLE, KEY+TEMPO (key, scale, tempo, time), TRACKS (the bass, chords and lead instruments and
the kit; the composer may add more tracks, an ARP now and then), CHORDS (the progression, and Overfall's BEAT and BASS LINE on
KNOBs 3 and 4), DONE; each step starts filled in from the style. The scales turn MINOR, MAJOR, DORIAN, PHRYGIAN, LYDIAN. A
PERC row's cowbell plays twice a pattern at most. On a track, KNOB 4 is Overfall's BEAT on DRUMS, BASS LINE on BASS and DENSITY on the others (fewer or more notes); each
writes the part anew from the next bar. SEQ held: a new take, random each time. PRESETS goes through the steps, SEQ writes it (DONE: KNOB 1, A GROOVE or A SONG)
from any of them and opens HOME on it, playing from PLAY. COMPOSE has the same steps.

**MENU** (HOME held: the start page, HOME again: MENU): COLOR (four of them for colour blindness: PROTAN,
   DEUTAN, TRITAN, MONO), LOOK, SNAP, CLOCK, the version and the build;
HOME again: MIDI (every track with its channels: PRESETS picks; KNOB 1 OUT, the one it sends on, ARP 4 and SFX 5 out of the box; KNOB 2 IN: ANY, MIDI in plays the track picked on HOME or open, as the keys do, or a channel that always plays this track, whatever is picked. The sustain pedal holds a note on the track it started on; bend and the wheel go to the channel's track. A note the FM-1 just sent that comes back over USB, a DAW's thru, is not played again); again: REC (QUANT, COUNT, STOP, TAKE). HOME again: SYSTEM (CORE 1: the second core, core 0 runs the rest; ON out of the box, a change from the next power-on; MSG: how long a message stays on the screen, 1 to 5 s); again: DIAG (KNOB 1 ON or OFF, OFF out of the box: the measuring costs CPU. ON: the CPU in the header, each track's share of it on HOME in place of its level, and this page: a load scope (about 9 s: each column the worst half of 46 ms, lines at 70 % and 100 %), PEAK, the worst half of the last second, a crack over 100 %; each core's load now and its highest; BLOCK or SHED; MISS, the halves not done in time). Under load (the voices' gate, 70 %, or a MISS in the last second) the screen draws ten times a second at most: the audio first. HOME again: CREDITS, who it is built on, rolling up the screen.

## Credits

- [Felucca](https://github.com/hugelton/Felucca) 1.8.4 by hugelton: the firmware underneath.
- [Overfall](https://github.com/delirioux/overfall): its synths, instruments, styles and workflow.
- [fm1-loom](https://github.com/charlesvestal/fm1-loom) by Charles Vestal: DRUM EDIT is built after its steps;
  [fm1-base](https://github.com/charlesvestal/fm1-base), his platform layer of the FM-1 firmwares.
- [Sardine](https://github.com/delirioux/sardine): the experience it grew from.
- [Inter Tight](https://github.com/rsms/inter-tight) by the Inter Project Authors: the typeface (OFL).
- JieLi's AC79 SDK: the chip's platform.
- The [VIBE FM SDK](https://github.com/Vibe-FM-SDK/vibe-fm-sdk)'s `vibe_dsp` by Sven Trogus: the maths Overfall's synths and drums are built on.

Everything, with its licence: [CREDITS.md](CREDITS.md). MENU > CREDITS on the FM-1 rolls the list.

## Licence

GPL-3.0, see [LICENSE](LICENSE).
