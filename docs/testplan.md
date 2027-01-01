# Overfall FM 1.0.1 – test plan

Only what the host tests and the emulator cannot judge: the sound, the real load, the real hardware. On the FM-1, with
headphones, MENU > DIAG on, CORE 1 on. DIAG off and on again resets its numbers. A step that fails: write under it what
you did and what happened.

## Before a release

- [ ] **Load:** a busy groove (DRUMS, BASS, CHORDS, LEAD, ARP) with an EFFECT on the first four, PHASER and SOFT the
      dearest. MISS stays 0; LIFEGUARD's dot at most now and then.
- [ ] **MIDI:** a keyboard over USB on channel 1. A chord, the pedal down, another track picked, the pedal up: nothing
      hangs. Pitch bend on BASS and on LEAD. A track with an IN channel plays whatever is picked.
- [ ] **The orchestra:** TRUMPET, OBOE, SOLO VIOLIN, TIMPANI, PIPE ORGAN, CLASSIC GUITAR: recognisable, none far too loud.
- [ ] **The reworked ones:** GRAND PIANO, FULL ORGAN, GOSPEL ORGAN, DISCO STRINGS, DRONE, E-PIANO: chords of five with the
      groove playing, MISS stays 0; none far too loud.
- [ ] **INSTRUMENT:** KIND and MOOD change only the list; KNOB 1 goes through it, each one heard.
- [ ] **Back and forth:** sessions saved elsewhere or dispensable; the official V16 with the installer page, Overfall FM again,
      the official one with M-VAVE's updater, Overfall FM again. The Firmware Hub still knows it as Overfall FM.
- [ ] **Program Change:** KIND on BRASS; the keyboard's program buttons go through the brass on the track it plays.
- [ ] **GLIDE:** INSTRUMENT, KNOB 4: SOLO (left) on BASS and on LEAD with TRUMPET; POLY (right) on CHORDS with a pad and
      on LEAD with a piano, chords by hand; over MIDI too (controllers 5, 65). In a song it stays
      at the next section, as EFFECT and MANUAL do.
- [ ] **UNDO and CATCH:** while playing, play a line along, hold SAVE, hold SCL, hold SCL again.
- [ ] **A song:** COMPOSE, A SONG, from start to end: every change on the bar line, no crack.
- [ ] **Power:** an EFFECT, an IN channel and a COLOR set; stopped, a few seconds, off and on: all three back.

## Now and then

- [ ] THE DEMO from start to end: MISS 0.
- [ ] DIAG > BENCH: runs through, the groove comes back with its own instruments.
- [ ] Tape instruments held longer than 8 seconds keep sounding.
- [ ] SPACE: front, sides and back told apart; ORBIT smooth.
- [ ] A session saved **while it plays**: the groove stops, SAVED; off at once, on again: it is there. A sound to MINE too.
- [ ] A session saved, loaded, plays the same; a session from 0.6 loads.
- [ ] CLOCK on EXT follows a DAW.

## Release steps

- [ ] sa_version.h, docs/RELEASE.md, README, the cheat sheet and the manual name the version.
- [ ] dev into main; CI makes the tag and the release.
