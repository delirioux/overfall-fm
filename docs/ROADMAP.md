# Overfall FM: roadmap

Overfall FM started as [Sardine](https://github.com/delirioux/sardine) under a new name and grows into a smaller
[Overfall](https://github.com/delirioux/overfall), one piece at a time, each tested on an FM-1.

## Done

- **The base** (0.0.x): Sardine's code as Overfall FM, its name, power-on logo and identity (`FM-1_47683735`).
- **Felucca 1.8.4** underneath.
- **Overfall's sixteen drum kits** on the drum track's KIT.
- **Overfall's ten looks** (MENU's COLOR), OVERFALL the default.
- **HOME as Overfall's:** the GROOVE on top, a row per track (DRUMS, BASS, CHORDS, LEAD); PRESETS picks a row, FX
  opens it. Its VIEW: a scope per track.
- **Tracks, the composer, PATTERNS, CHAIN, COMPOSE, STEP BY STEP (as Overfall's five steps), time signatures and the
  start page** (1 to 6 below)
- **The picked track** on HOME: its lane two rows tall, the keys play it (stopped: try its sound)
- **REC** (7 below): the keys or MIDI into the track, a bar's count-in, overdubbed bar after bar
- **MENU:** the CPU now and the highest so far; MIDI OUT without its note log; SYSTEM: CORE 2 (Felucca's second core)
- **Cleaned up:** Felucca's song chain and the user sample slots off (some 14 KB of RAM back), Felucca's web editor out
  of the repo; ARC's WASH removed (no reverb throw on the build's last bar)

## Next, in this order

1. **Tracks:** on HOME the knobs follow the track picked (the GROOVE: FILTER FEEL PUMP SPACE; a track: VOLUME,
   INSTRUMENT …). A track's pages as Overfall's: TRACK (its scope, INSTR, VOLUME, TRANSPOSE, VARIATION), SOUND,
   ARP / GATE, SPACE, FEEL.
2. **The composer:** GENERATE on ALGORITHM writes the picked track's part new, fitted to the chords and the other
   tracks; on the GROOVE new chords and every part. EVOLVE (ALGORITHM held) keeps the band varying. A style decides
   the instruments, the drums, the bass, the tempo and the swing.
3. **PATTERNS:** sixteen snapshots of the band; SAVE stores the band exactly as it sounds into the one picked.
4. **CHAIN:** the patterns in order, each as often as set: the song.
5. **COMPOSE and STEP BY STEP, and time signatures:** COMPOSE writes a groove part by part; STEP BY STEP asks a
   style, a key, a tempo and a time signature and writes a whole song from intro to outro, as patterns in a chain.
   The sequencer learns 3/4, 6/8, 12/8, 5/4, 7/8 and the odd groupings.
6. **The start page** at power-on: NEW EMPTY GROOVE, LOAD, GENERATE, COMPOSE, STEP BY STEP.
7. **REC:** the keys or MIDI recorded into a track, with a count-in.
8. **LIVE and the held moves:** fills, breaks, sweeps, wash, throw, fade.
9. **Docs:** the manual and the cheat sheet; then 1.0.

## Overfall's sounds and styles (in)

- Overfall's synth engines on the FM-1 as one Felucca engine, OVERFALL (`sa_ofsynth.c`): ANALOG, FM, PHYS, WAVE and
  REELTAPE, Overfall's own code; GRAIN (it needs Overfall's sources and samples) as WAVE pads close to it
- Overfall's 388 sounds (its built-in ones, the SOUND page's hundred, the made library), first in the sound list, each
  at one loudness (measured trims); Sardine's sounds after them, those of the same name dropped
- Overfall's 25 styles first (SURPRISE ME rolls one of the others), then 14 of Sardine's club styles Overfall has none like
- To measure on the FM-1: the CPU with Overfall's synths (five voices a part; the second core)

## After the CPU is measured

- More tracks: done in 0.2 (ARP and SFX on Overfall voices of their own, outside Felucca's four parts); a second of a
  kind would need another part
- Overfall's pedals on each track's board (FX): FILTER, DRIVE, FUZZ, CHORUS, FLANGER, TAPE, CRUSH, TREMOLO, DELAY,
  COMP, WAH, AMP, SPRING; two or three a track to start

