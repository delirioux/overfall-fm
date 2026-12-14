# Overfall FM 0.5 – test plan

0.5 goes to main when every box below is ticked on the FM-1, with headphones, on the latest dev build, and nothing
cracks.

## How to test

- Build: the latest dev CI build (0.5), CORE 1 ON unless a step says otherwise.
- MENU > DIAG ON throughout. Note per test: WORST (with SEQ, NOTE, VOICE), MISS, and how often LIFEGUARD's dot blinks (top centre) and in which colour (yellow, blue, orange, purple; red a MISS)
  shows.
- DIAG off and on again between tests: that resets WORST.
- A failed step: write under it what you did and what happened.

## 1. Load and cracks

- [x] THE DEMO from start to end: no crack, no spike. WORST under 100 %, MISS 0. (The emulator's estimate: worst
      half 92 % on two cores.)
- [ ] The heavy test song (DRUMS, PAD, CHORDS, ARP and more): no crack at the pattern starts or in the middle.
- [ ] A busy groove of each kind: HOUSE, 80S POP, EURODANCE, DRUM & BASS, BREAKS, FANFARE: no crack; LIFEGUARD's dot
      blinking at most now and then, the music still sounding whole.
- [ ] The same busy groove with CORE 1 OFF: notes held back more often, still no crack.
- [ ] DIAG > BENCH (KNOB 2): runs through, the groove stops and comes back with its own instruments afterwards. Send the
      table: the model is checked against it.
- [ ] DIAG off: the header shows no CPU, the screen as fast as before.

## 2. Sequencer and harmony

- [ ] Patterns in CHAIN: the next one starts exactly on the bar line, its sound and mix at once (no jump a few ms
      into the bar), notes ringing on over the change (no cut).
- [ ] A pattern with another time signature after a 4/4 one: its first bar complete, the ARP right.
- [ ] Editing a step in the middle of a bar: heard later in that same bar.
- [ ] ARC 16 BARS: the build's last bar a dominant (V7), the drop home on the tonic; the next cycle's drop on VI
      (Trugschluss), the tonic one bar later.
- [ ] ARC OFF: the progression loops as before.

## 3. Tracks and instruments

- [ ] ADD TRACK: with a CHORDS track in, CHORDS is passed over; SEQ on it says ONE CHORDS TRACK ONLY. PAD can still
      go in.
- [ ] TYPE on a CHORDS track PADS > KEYS > PADS: the PADS instrument it had comes back, both ways.
- [ ] INSTR steps through the instruments from dark and soft to bright and hard, engine by engine.
- [ ] A new PAD from the composer sits an octave lower and plays three notes per chord (7THS/9THS too).
- [ ] BASS and PAD sound as they did (half rate): no dullness on a bass, a pad's top still fine.
- [ ] The Sardine instruments (OVERFALL patches) play in their styles: none silent, none far too loud.

## 4. Editors and pages

- [ ] DRUMS > EDIT: DRUM EDIT opens from any DRUMS page; EDIT again (or HOME) back to that page.
- [ ] DRUM EDIT: white keys toggle steps, black keys pick the drum; a step held: ACCENT, CHANCE, ROLL, NUDGE;
      KNOB 2 SOLO stays on until leaving; KNOB 4 FILL, CURR undoes it.
- [ ] SOUND > SEQ: SOUND EDIT with its drawings: the chain of pages on top, OSC waves, CHAR, FILTER curve, the
      envelope's dot moving while a note plays, FM operators, WAVETABLE's wave and frames, knobs elsewhere.
- [ ] FEEL shows only what the track hears (ARP: one page, SWING GROOVE BRIGHT HUMAN).
- [ ] ARP MODE goes round: OFF > UP .. 3+1 > OFF; from OFF it starts at UP.
- [ ] MENU > DIAG: WORST line readable, the load scope moving.

- [ ] EDIT on PAD: KNOB 3 MODE shows CHORD; a lit key records the chord and plays it, the key its lowest note (C, E or G
      on C: three inversions heard); an unlit key does nothing; MODE to NOTE and back: no step lost.
- [ ] REC on PAD (MODE CHORD): the chord's notes lit as the chords change; a key records the chord on the step; a chord
      from a MIDI keyboard: its lowest note the chord's.

- [ ] A new empty groove: CHORDS OFF (SCL); a composed track stays on the key's chord.
- [ ] SCL > CHORDS on MY CHORDS: filled with the progression before it; SCL: its page, ROOT TYPE COUNT and a key as the
      root; Fmaj7 and G a bar each heard, outside the key too; EVOLVE leaves them.
- [ ] EDIT, MODE NOTE: F A C E together on a step: Fmaj7 on it (the hint says so), heard whatever the chords do.

## 5. Siren Space and drums

- [ ] Tracks placed round you as before (four virtual speakers): front, sides, back still told apart; ORBIT smooth.
- [ ] A track ORBIT: goes round 360 degrees without a jump; SPEED from 4 BARS.
- [ ] Drums: no tails cut audibly short; a busy fill with many drums at once sounds whole (four ring at most).
- [ ] A muted drum lane in DRUM EDIT: silent, and back at once when unmuted.

## 6. Saves and power

- [ ] SAVE: a session saved and loaded again plays the same; patterns (STORE) likewise.
- [ ] A session from 0.1: loads, or says it cannot; nothing breaks.
- [ ] Power off and on: the session list, DIAG's setting and CORE 1 as left.

## 7. Release steps

- [x] docs/RELEASE.md filled in with 0.5's changes.
- [x] fm1-loom (Charles Vestal) in the credits, the credits page scrolling if long.
- [x] README and cheat sheet checked against the pages as they are.
- [x] dev merged into main, tagged v0.5 and v0.5.1, the releases on GitHub with the build.
