# Overfall FM: roadmap

Overfall FM started as [Sardine](https://github.com/delirioux/sardine) under a new name and grows into a smaller
[Overfall](https://github.com/delirioux/overfall), one piece at a time, each tested on an FM-1.

## Done

- **The base** (0.0.x): Sardine's code as Overfall FM, its name, power-on logo and identity (`FM-1_47683735`).
- **Felucca 1.8.4** underneath.
- **Overfall's sixteen drum kits** on the drum track's KIT.
- **Overfall's ten looks** (MENU's COLOR), OVERFALL the default.
- **HOME as Overfall's:** the GROOVE on top, a row per track; PRESETS picks a row, FX opens it.
- **Tracks, the composer, PATTERNS, CHAIN, COMPOSE, STEP BY STEP (as Overfall's five steps), time signatures and the
  start page** (1 to 6 below)
- **The picked track** on HOME: its lane two rows tall, the keys play it (stopped: try its sound)
- **REC** (7 below): the keys or MIDI into the track, a bar's count-in, overdubbed bar after bar
- **MENU:** MIDI (OUT and IN, a channel each a track) without its note log; SYSTEM: CORE 1 (Felucca's second core); DIAG: the load, its scope, PEAK, MISS
- **SOUND EDIT** (each engine's pages as Overfall's, the shapes drawn), **DRUM EDIT** on EDIT (after fm1-loom's steps),
  the instruments sorted by how they sound, one CHORDS track
- **The CPU** (0.5): DIAG's BENCH (each engine's cost measured on the FM-1) and WORST (the busiest half: where in the
  bar, and what it went on); the sequencer from RAM, each bar worked out ahead a slice at a time, a full 1 over two
  halves; BASS and PAD at half rate; Siren Space lighter (no height, four virtual speakers); the drums slimmed
- **LIFEGUARD** (0.5): a note dropped rather than a crack (a load model before each note, the measured load, the bar
  line's tails, the voice budget, SHED, a deadline inside every half); a dot blinks while it works, its colour the step it took
- **Cleaned up:** Felucca's song chain and the user sample slots off (some 14 KB of RAM back), Felucca's web editor out
  of the repo; ARC's WASH removed (no reverb throw on the build's last bar)
- **0.6:** chords of your own (EDIT's MODE NOTE or CHORD, a step's own chord, CHORDS OFF, MY CHORDS); CINEMATIC and
  SCIFI, a style's own tracks; FREEZE while editing; LIFEGUARD's colours and its step 0 (quiet tails end sooner when
  busy, a muted track stops its voices); THE DEMO carried on by CONTINUE LAST GROOVE
- **0.6.1:** EVOLVE keeps each track's instrument and every turn changes something; AMBIENT without drums, its chords
  held (SCIFI's and CINEMATIC's too); no silent INTRO without drums; SCIFI's drone through the breaks
- **0.7:** EFFECT, one a track; UNDO and CATCH; the orchestra (31 instruments); MIDI IN with a channel a track, the
  sustain pedal, bend on the track played; the Trugschluss in a song; looks for colour blindness; the manual; GLIDE;
  the INSTRUMENT page (by KIND and MOOD), in TYPE's place; instruments reworked, doubles out of the lists; only knobs that
  do something shown
- **0.7.1:** ten notes at once by hand on LEAD and CHORDS (the instruments with a string or a pipe, and nature: five);
  a track deleted in THE DEMO stays out
- **0.7.2:** MIDI learn; pads and drones without ticks; CONTINUE LAST GROOVE the right one; notes shown before they
  play; a screen while installing; what Felucca had and Overfall FM never used cleaned out.
- **0.7.3:** a real STEEL DRUM; FLUTE, the strings, SITAR and HARMONICA by ear; the sounds named after a mood each their
  own; GLIDE on the INSTRUMENT page.
- **0.7.4:** the keys light up with the drums, to jam along.
- **0.7.5:** the cheat sheet starts with the basics.
- **0.9.4:** the USB cable out: no note left hanging; the manual checked against the code.
- **0.9.3:** EVOLVE brings chords in; COMPOSE takes MY CHORDS along.
- **0.9.2:** the GROOVE picked: the chord playing on the keys.
- **0.9.1:** saving stops the groove and saves at once.
- **0.9:** workflow: MINE, 32 sounds of your own; the notes on the tracks; REC's settings; GLIDE for chords.
- **0.8.3:** an LFO a track: CUTOFF, LEVEL or PITCH, in time.
- **0.8.2:** saved sessions no longer undo each other; loading mends one that lost its end.
- **0.8.1:** PROG on the MIDI page: a keyboard's program buttons pick the INSTRUMENT, or the TRACK.
- **0.8:** sound check: 39 near twins (basses, keys, pads, leads and winds) each their own sound; texts that show whole.
- **0.7.8:** LIFEGUARD counts the voices it swaps, and ARP's and SFX's: JAZZ's worst half 95 % in the load model (was over
  100), every style under it (tests/sa_load.sh).
- **0.7.7:** the whole mix finished: a fixed EQ, and GLUE, a compressor on GLO's MASTER page. (No small room of its own: the CPU is
  for the notes.)
- **0.7.6:** ten notes on the pianos, guitars and plucked strings; their high notes ring on; LIFEGUARD by each
  instrument's own cost; the pump on the beat at any tempo and in any time signature.

## Next

### 1.0: final testing

- **The test plan** (docs/testplan.md) on the FM-1, all of it: every instrument by ear, MIDI learn on a real FM-1
- ~~The manual and the cheat sheet checked against the code~~ (done)

After 1.0, if the CPU allows: **eight tracks** (Felucca's four parts stay; each track more is voices LIFEGUARD has to
make room for).

Done of the first list (0.1, 0.5, 0.5.1, 0.6, 0.6.1, 0.7, 0.7.1, 0.7.2, 0.7.3, 0.7.4, 0.7.5, 0.7.6, 0.7.7, 0.7.8, 0.8, 0.8.1, 0.8.2, 0.8.3, 0.9, 0.9.1, 0.9.2, 0.9.3, 0.9.4; 0.2 to 0.4 never released, the work in 0.5): the tracks and their pages, the composer, PATTERNS, CHAIN, COMPOSE and STEP BY
STEP with time signatures, the start page, REC, LIVE and the held moves, the cheat sheet.

## Overfall's instruments and styles (in)

- Overfall's synth engines on the FM-1 as one Felucca engine, OVERFALL (`sa_ofsynth.c`): ANALOG, FM, PHYS, WAVE and
  REELTAPE, Overfall's own code; GRAIN (it needs Overfall's sources and samples) as WAVE pads close to it
- Overfall's 389 instruments (its built-in ones, the SOUND page's hundred, the made library), each at one loudness
  (measured trims), the list checked against Overfall 1.2.3: all in; Sardine's instruments and Felucca's synth engines retired (0.2)
- Overfall's 25 styles first (SURPRISE ME rolls one of the others), then 14 of Sardine's club styles Overfall has none like
- The audio from RAM (0.2): the engines, the effects, Siren Space, each part's voice loop; the cracks under heavy
  load measured on the FM-1 and gone (0.5: the sequencer from RAM, LIFEGUARD)

## After the CPU is measured

- More tracks: done in 0.2 (ARP and SFX on Overfall voices of their own, outside Felucca's four parts); a second of a
  kind would need another part
- An EFFECT on each track: in (Felucca's insert: one of eight, on LEAD CHORD BASS DRUMS), in place of Overfall's
  pedalboard

