# Overfall FM 1.0.1

The install screen now lights the keys from left to right along with its bar, moves while it waits, and says USB LOST
when the cable drops. Nothing else changed: your sessions and the sounds in MINE stay as they are.

# Overfall FM 1.0

The first full release: no longer a beta. The firmware is 0.9.4's, with nothing changed but the version, so your sessions and the sounds
in MINE stay as they are.

- **A whole band on the FM-1:** up to six tracks, 502 instruments, 43 styles, and a composer that writes every part when you ask.
- **Make it yours:** SOUND EDIT and 32 places for sounds of your own, steps on the keys, REC and CATCH, your own chords.
- **It moves by itself, if you like:** EVOLVE, ARC and an LFO on every melodic track. Or play it live: fills, breaks, tape stop.
- **Songs:** eight patterns, a CHAIN, and eight sessions that are safe the moment the screen says SAVED.

New here? The [manual](https://github.com/delirioux/overfall-fm/blob/main/docs/MANUAL.md) starts with your first groove. Something wrong?
Tell it in an issue on GitHub.

# Overfall FM 0.9.4

**Have a MIDI keyboard? Please try it with this version.** This is meant to become 1.0, and MIDI is what still needs testing on a real
FM-1: notes and chords, the sustain pedal, pitch bend, and MIDI learn, over USB or the TRS input. Something wrong, or all fine: tell it
in an issue on GitHub.

- **The USB cable pulled out with a key down:** the note stops. It went on sounding, and a pedal held down stayed down.
- The manual and the cheat sheet checked against the firmware and put right.

# Overfall FM 0.9.3

- **EVOLVE brings chords in:** a new empty groove starts on one chord. On MORE it now grows into a progression: two chords first, later
  four. Not when you turned CHORDS to OFF yourself, or have notes of your own in a melodic track.
- **EVOLVE no longer gets stuck on one chord:** MORE could change the progression to OFF, and never brought one back.
- **COMPOSE takes MY CHORDS along,** in the key you pick; it showed them and gave one chord. From a groove without chords, its CHORDS
  step now starts on I V VI IV.

# Overfall FM 0.9.2

- **The chord on the keys:** with the GROOVE picked on HOME, the keys light up with the chord that is playing.

# Overfall FM 0.9.1

- **Saving stops the groove and saves at once,** a session as well as a sound in MINE. Before, one saved while playing waited for
  STOP, and switching off first lost it.

# Overfall FM 0.9: workflow

- **GLIDE for chords:** KNOB 4 on INSTRUMENT has OFF in the middle now. Right, POLY: chords slide, each note from the nearest
  one of the chord before, on LEAD, PLUCK, CHORDS and pads. Left, SOLO: one note at a time, as GLIDE was, on LEAD, PLUCK
  and BASS. What you had set is SOLO, the same length.
- **Mallets and bells bend:** GLIDE, pitch bend and the LFO's PITCH did nothing on them. And a string or piano sliding down no
  longer starts thin, or now and then not at all.
- **REC has settings,** on a page of its own after MIDI (HOME held, then HOME). QUANT: 1/16, 1/8, 1/4. COUNT: off, one bar or
  two. STOP: by hand, or by itself after 1, 2 or 4 times round the bar. TAKE: NEW empties the bar first, ADD goes on top. As
  it comes, REC does what it always did.
- **See the notes:** while it plays, a track shows which notes, not only its steps: higher ones higher, long ones long, the
  ones sounding lit and named (F4 A4 C5). On HOME, small on every track, larger on the one picked; across the whole panel on
  its TRACK page. DRUMS keep a row a drum.
- **MINE:** keep the sounds you make, 32 of them. In SOUND EDIT, SEQ opens SAVE: pick a place, change the name if you like,
  SEQ again. They are the last KIND on INSTRUMENT, for every track and every groove (effects stay SFX's). Five plain ones
  are there to start from: NEW ANALOG, NEW FM, NEW WAVE, NEW STRING, NEW TAPE. A groove keeps its own copy of the sound.

# Overfall FM 0.8.3

- **LFO:** one on every track but DRUMS, its own page after GATE. TO: CUTOFF, LEVEL or PITCH; RATE in time with the groove,
  4 bars to 1/16; DEPTH; SHAPE: sine, triangle, saw up, saw down, square, random. OFF until you pick something. PITCH goes
  a semitone each way, on SFX an octave; not on ARP, whose notes are too short for it.

# Overfall FM 0.8.2

- **Saved sessions no longer undo each other.** From 0.7 to 0.8.1 a session was a little longer than its room in the
  flash, so saving one could lose another, without a word. Fixed, and loading checks for it: a session that lost its
  end is mended (MENDED: only pattern 8 may miss SFX's SOUND edits, DRUM EDIT's and GLIDE); save it again and it is
  whole. Sessions saved with this version cannot be read by an older one.

# Overfall FM 0.8.1

- **PROG:** your keyboard's program buttons can pick the track too, not only its instrument. On the MIDI page, the last
  row, KEYBOARD: KNOB 1, INSTR (as it was) or TRACK (the first button is the first track on HOME). Kept over power-off.

# Overfall FM 0.8: sound check

- **Texts that show whole:** the MIXER's track names with six tracks (DRM, CHD, PLK where DRUMS, CHORDS, PLUCK do not fit),
  the page title beside a badge, the GROOVE's line without tracks; more of a sound's name in its slim rows.
- **Nine basses no longer sound like another one:** SQUARE (hollow, woody), FUNK BASS (short, a quacking wah), LOFI BASS
  (a worn tape), PURE SUB (a bare sine that swells in and rings on), WAVE BASS (driven, gritty), WARM BASS (fat, opening
  slowly), SQUARE PUNCH (a hard, short click), DREAMY BASS SAW (wide and slow), WARM BASS FM (round, no bite). A groove
  that uses one gets its new sound.
- **Nor do fifteen keys and pads:** DUB CHORD (dark, long), SPACE STAB (high, a sweep), HARD KEYS TAPE (biting, short),
  DARK KEYS TAPE (muffled, slow), BRIGHT PAD TAPE (thin, airy), DARK PAD TAPE (deep, an old tape), WARM DRONE TAPE (a low
  hum), WARM KEYS FM (soft, no metal), SATIN KEYS (silky, slow, glass on top), WARM PLUCK FM (wooden), DUSTY KEYS (worn,
  drifting), FM PAD (slow, glassy), SHIMMER (octaves up), VELVET HUM (low, closed), LULLABY (clear, a gentle vibrato).
- **Nor do fifteen leads and winds:** PULSE (thin, its width moving slowly), WOBBLER (a steady wobble), STRING LEAD
  (bowed), TORNADO (it swirls), CREAMY SAW (thick, a long glide), SMOOTH OPERATOR (pure and round), FUNK LEAD (a snappy
  wah), RUBBER (bends up into the note), SCREECH (harsh), OCARINA (breath, a chiff), TROMBONE (its slide), ENGLISH HORN,
  BASSOON (a dry reed), SAXOPHONE (breath and growl), OBOE (thin, piercing).

# Overfall FM 0.7.8

- **JAZZ no longer asks more than the FM-1 has:** LIFEGUARD now counts every voice it swaps for another, and ARP's and SFX's
  voices ask it as the other tracks do. Nearly every style runs lighter for it at its busiest; a few more old notes' tails
  end early when it gets full.

# Overfall FM 0.7.7

- **The whole mix finished:** a little less boxy in the low-mids and more open on top.
- **GLUE**, a compressor over the whole mix: GLO on to its new MASTER page, KNOB 1: SOFT, FULL or OFF, kept over
  power-off. The sound stays the same wherever the MASTER knob is.

# Overfall FM 0.7.6

- **LIFEGUARD** reckons with each instrument's own cost, not its engine's: a piano voice is some 1.7 times an
  ordinary one, FLUTE 1.8, GOSPEL 2. It steps in sooner with those, before the sound cracks.
- **Ten notes for the pianos, guitars and plucked strings** on LEAD and CHORDS. From the sixth note on, those strings
  run at half rate (a touch less top end) until the part is quiet again; up to five they sound as before.
- **GRAND PIANO and PIANO:** the top notes ring on (they stopped within a tenth of a second), two or three times as long
  from the C two octaves above the middle one.
- **Guitars and plucked strings:** their high notes die away by themselves too, no longer cut short.
- **PUMP** with SOURCE on BEAT, 8THS or OFF stays on the beat after a tempo change and over a long set, and follows
  the time signature: in 7/8 and the like it is on every bar's 1. It could slide off until the next PLAY.

# Overfall FM 0.7.5

- **The cheat sheet** starts with the basics: PLAY, HOME, PRESETS, FX, the knobs, SEQ and the keys.

# Overfall FM 0.7.4

- **DRUMS picked on HOME:** the keys light up as the drums hit, every key that plays that drum, to jam along.

# Overfall FM 0.7.3

- **STEEL DRUM** is one now: a new PHYSICAL model, STEEL PAN, made from measurements of real pans. Its octave swells up
  just after the strike, the harder you play the more, and shimmers; a soft mallet, no vibrato.
- **FLUTE** speaks at once: its breath came first and the tone late, or not at all on soft low notes and quick repeats.
- **MUTED TRUMPET** has more of the mute, **VIOLA** less air, **SOLO VIOLIN** more of the bow's hair, **CELLO** a slower
  bow. **STRING LEAD** and **DISCO STRINGS** lost their hiss.
- **SITAR** twangs: its strings buzz on the bridge, the buzz sliding down the overtones, and ring longer.
- **HARMONICA** is a reed, not a horn. The **DRONE TAPEs** were one and the same choir: DARK, BRIGHT, COLD, DREAMY and
  HARD have a tape or a layer of their own.
- **HAUNTED CHOIR** has voices now; it was nearly WIND CHOIR.
- **DREAMY PLUCK DIGI** is softer and shimmers; it was nearly WARM PLUCK DIGI. **HARD KEYS DIGI** hits hard;
  it was nearly COLD KEYS DIGI. **HARD PLUCK FM** snaps; it was nearly BRIGHT PLUCK FM.
- **CHOIR AIR** is higher and breathes; it was nearly CHOIR. **ORCH HIT** and **BOWED** are under STRINGS.
- **GLIDE** is on the INSTRUMENT page now, KNOB 4 (it was on MANUAL).
- **INSECT SWARM** is gone from the instruments (a groove that has it still plays it).
- **37 sounds named after a mood** (mostly DARK, BRIGHT, COLD, DREAMY and HARD) were nearly a neighbour of theirs: each has its own
  character now. DARK an octave under it, BRIGHT one over it, COLD hollow and thin, DREAMY slow and floating, HARD fast
  and biting. A groove that has one sounds different.
- **VIOLINS** and **PWM STR** are strings now: the first was as dull as a horn, the second as hollow as an organ.

# Overfall FM 0.7.2

- **MIDI learn:** a knob, fader or button of your controller on LEVEL, MUTE, CUTOFF, RESO, DRIVE, ENV, GLIDE, EFFECT or any
  SOUND EDIT knob, sixteen at most: MENU > MIDI, KNOB 3.
- **Controllers 7 and 74** turn the track's LEVEL and CUTOFF themselves: on the screen, saved, with UNDO.
- **Fixed: CONTINUE LAST GROOVE** brought back another groove: every start took THE DEMO for the one you left, and three
  seconds on the start page saved power-on's own groove over yours.
- **Fixed: ticks and hiccups in pads and drones** (GLASS PAD, COLD DRONE GLASS, MOTHERSHIP and the like): a note starting
  again on a voice still sounding goes on smoothly, and a voice taken over for another note fades out first.
- **Fixed:** CORE 1 turned off stays off.
- **HOME shows a track's notes before they play:** an ARP's from its first bar, and a track you add at once.
- **The installer's screen:** CHECKING and INSTALLING with a percentage, then DONE, in place of a black screen.

# Overfall FM 0.7.1

- **Ten notes at once** on LEAD and CHORDS, on the keys or over MIDI, also when they all start together. It was five.
  Instruments with a string or a pipe in them (the pianos, guitars, plucked ones, flutes) and the nature sounds stay at
  five. With a full band playing fewer fit: LIFEGUARD decides, as before.
- **THE DEMO:** a track you delete stays out. The demo's next part brought it back.
- **DIAG's BENCH** has two new cases: ten ANALOG and ten FM notes (AN 10, FM 10).
- **Fixed:** Siren Space wrote a few values past the end of its own memory.

Ten notes at once have been tested in the emulator; their load on a real FM-1 has not been measured yet. Grooves play
as they did in 0.7.

# Overfall FM 0.7

- **EFFECT:** one on each of LEAD, CHORDS, BASS and DRUMS: SOFT, HARD, FOLD, FUZZ, CRUSH, PHASER, FLANGE or CHORUS. Four
  knobs, and a picture of what they do. One FX tap after SOUND.
- **An orchestra:** 31 new instruments, among them a trumpet, horns, winds, solo strings, mallets and a pipe organ. They
  slide into a note, open up, and start their vibrato when you hold it.
- **UNDO:** hold SCL. Again: forward.
- **CATCH:** forgot REC? Hold SAVE: the last bar you played along goes into the track.
- **STYLE on the GROOVE:** FX, KNOB 1. Your tracks stay; what you add or GENERATE follows the new style. PARTS comes
  before SPACE now.
- **A track you add** starts in the middle (ANGLE 0), without the effect or movement of one you deleted before.
- **INSTRUMENT**, a new page after TRACK: the list by KIND and MOOD. TYPE, on MANUAL, is gone: one click there changed the
  instrument.
- **Reworked instruments:** GRAND PIANO and PIANO have struck strings (a new PHYSICAL model, PIANO); CLARINET more reed and
  a slow tremolo; FLUTE breath and a chiff; BRASS LEAD and HORNS a french horn's start; GOSPEL and GOSPEL ORGAN two more
  drawbars and a rotor that spins up as you hold; CELESTA a touch of bell; DROPLETS falls on the note you play.
  DISCO STRINGS is a bowed section, the hair heard; what it was is now COSMO BRASS.
- **Doubles gone:** every instrument compared with every other. Fifteen that shared another's sound have their own: DRONE,
  BOWED, FRETLESS, SLAP, GROWL, ROBOT, VOX CHOP, ORGAN BASS, FULL ORGAN, TECH STAB, E-PIANO, WOW BASS, ROBOT CHOIR, STRING
  LEAD, VIOLA. 43 that sound nearly the same as another are out of the lists; a saved groove that has one keeps it.
- **GLIDE** (portamento) on BASS, LEAD and PLUCK tracks: MANUAL, KNOB 4, for any instrument; MIDI controllers 5 and 65.
  SOUND EDIT's GLIDE, which never did anything, is gone.
- **Only knobs that do something:** CUTOFF, RESO and ENV are hidden where the instrument has nothing for them (bells,
  mallets, rain), and so are SOUND EDIT's, per model and per setting: no WAVE 2 with BLEND at 0, no DECAY with SUSTAIN at
  100 %.
- **Songs:** EFFECT's knobs and MANUAL stay as you set them when the next section starts.
- **Back to the official firmware:** M-VAVE's own updater (3.11 and later) should find the FM-1 again: it gets the
  short identity it accepts (not tried with it yet; the installer page is the sure way). The installer page says that it takes V16 as well as V15, as it did.
- **Program Change** picks the track's instrument from the list on the INSTRUMENT page, its KIND and MOOD.
- **MIDI in:** any channel plays the track you picked, over USB too; or give a track a channel of its own (MENU > MIDI,
  IN). The sustain pedal works. Pitch bend and the mod wheel go to the track you play, they always went to LEAD.
  Notes that come in over USB are no longer sent out again.
- **Songs** (COMPOSE, A SONG) mostly hold one deceptive cadence now: V vi IV V before or in the last chorus, then home.
- **Looks for colour blindness:** PROTAN, DEUTAN, TRITAN and MONO, under MENU > COLOR.
- **Fixed:** 24 tape instruments fell silent when held longer than 8 seconds. With CHORDS OFF, ARC stays on one chord.
- **A manual:** docs/MANUAL.md.

Your sessions and patterns load as before; a reworked instrument sounds different in them, and SOUND EDIT's changes to one
may not fit it. A song you wrote earlier does not get the new cadence: write a new one.

# Overfall FM 0.6.1

- **EVOLVE keeps each track's instrument:** its turn, written ahead, could bring back the instrument of the groove
  before, or the one you had just changed.
- **EVOLVE always changes something:** many turns wrote the same part again (a sustained bass, a held ARP). It now
  writes until the notes differ, or gives the turn to another track.
- **AMBIENT** has no drums and always its chords, as it says: NO BEAT, LONG TAILS.
- **Held chords** in AMBIENT, SCIFI and CINEMATIC: a bar or two halves, no stabs, also when EVOLVE or GENERATE writes
  them. DENSITY up: halves more often.
- **INTRO without drums** starts at once, with the bass, or the chords when there is no bass. It was silent for its
  first half.
- **SCIFI's drone** plays on through a STEP BY STEP song's intro and break, and through ARC's break. BREAK by hand
  still takes it out.

Grooves and patterns you saved keep their parts: pick the style again for its new tracks, chords and drone.

# Overfall FM 0.6

- **Chords of your own:** EDIT's MODE on every synth track but BASS and LEAD: CHORD follows the progression (the
  chord's keys lit, one key records the whole chord, a key a step for its inversion), NOTE plays what you play. In
  MODE NOTE, keys pressed together on a step make that step's own chord (8 types). CHORDS OFF is the first value on the
  CHORDS card, and a new empty groove starts on it. MY CHORDS, its last value, is a progression of your own: up to 8
  chords, any root, 16 types, on its own page (SCL, between KEY and KEY 2).
- **Two new styles:** CINEMATIC (slow, wide chords, a few drums) and SCIFI (slow and dark: a deep drone, chords, a
  second pad and a cold arp, no drums). A style can set its own tracks: CHAMBER gets no drums, as it says.
- **FREEZE:** the groove stays put while you edit: no EVOLVE, ARC, CHAIN step or LIVE build. On by itself in EDIT,
  DRUM EDIT and SOUND EDIT; by hand on HOME, FX twice, KNOB 4.
- **LIFEGUARD:** its dot has a colour per step (yellow HOLD, blue TAILS, orange SHED, purple CUT, red MISS). A new
  step 0 nobody hears: release tails end sooner the busier it gets (-66 to -48 dB), and a muted track stops its
  voices. The deadline cuts before a bar line, and a quiet tail it cuts stops at once.
- **THE DEMO:** CONTINUE LAST GROOVE carries it on from the part it was in (it looped that one part).
- **ARC** rolls the drums only when there are drums.

# Overfall FM 0.5.1

- **THE DEMO through without a crack:** on the FM-1, all of it with DIAG on: MISS 0, WORST 99 %. The bar line's own
  work was the last spike: the load model now asks a few steps per note (its split worked out once a half), the bar
  is checked ahead on its last tick, a full 1 spreads over two halves, and in a half with a bar line LIFEGUARD's
  limit is lower; inside every half a deadline lets voices go rather than finish late.
- **LIFEGUARD's red dot** blinks at the top of the screen while it holds notes back or lets voices go (it was a
  message in the footer).
- **MENU > CREDITS** (HOME after DIAG): who it is built on, rolling up the screen; CREDITS.md and the README list it.
- **One name for one thing:** LEVEL for a track's level everywhere (three cards said VOLUME), RESO on SOUND EDIT as
  on FX, DIVERGE and OFFBEAT written out; kits without KIT in their names (Overfall's SOFT KIT is PLUSH, its LO-FI
  KIT VINYL); the docs say instrument for what a track plays (INSTR) and sound for how it sounds (SOUND, SOUND EDIT).
- **DIAG's WORST** says where in the bar it was and what the sequencer spent: the bar line, the slices, the notes.

# Overfall FM 0.5

- **Tracks built up one by one:** an empty groove has none; ENV opens ADD TRACK (DRUMS, BASS, CHORDS, LEAD, ARP, SFX),
  SEQ adds the one picked; FX held on a track, then SEQ, deletes it. Generated grooves, styles and songs use only some of them.
- **ARP and SFX:** two new tracks on Overfall voices of their own, outside Felucca's four parts: a chord arpeggiated,
  and an FX instrument now and then. Each with its own pages, level, mute and solo; the MIXER has six channels.
- **The right instruments per track:** INSTR turns through what suits the track; FX instruments only on SFX (a LEAD is never AIR).
- **More Overfall, less Sardine:** GENERATE is SEQ held (the track picked or open; the GROOVE: new chords and every
  track), a new take each time; KNOB 4 DENSITY (on DRUMS Overfall's BEAT, on BASS its BASS LINE). Styles, COMPOSE, STEP BY STEP and power-on have the composer
  write every track, each style with its own beat and bass line (Overfall's). EVOLVE works as Overfall's: every 4 bars
  a track or two written anew. Gone: the pattern library, the modifiers (MOD), PART A/B, PHRASE, STYLE MIX,
  GENERATE A GROOVE; a track that still had a library pattern is written by the composer when it loads.
- **EDIT as Overfall's:** a page per track and per drum of the kit (PRESETS turns through them). A key on a step: the
  shortest note; again: longer, up to the bar's end; held: off. Synth tracks: KNOB 1 the step, the key the note, the
  chord's notes half lit on the keys. MIDI in edits too. A drum's length goes out as its MIDI note's length.
  EDIT is live, as every step sequencer's: a change is in the loop at once, nothing waits for SEQ. SEQ is done; FILL's
  CURR (KNOB 4 on every EDIT page) is the cancel. A drum's KNOB 2 is its LENGTH (a rest turned up: a hit), KNOB 3 SOLO.
- **An instrument changed while the CHAIN plays** (a track's INSTR or TYPE, a drum's, the KIT) is the same in every
  pattern of the CHAIN, as Overfall's instruments are the song's.
- **Plucked sounds quieter:** as loud at their strike as a held sound, they stood out: down by how fast they die
  away, up to 5 dB (a PLUCK at least 3 dB).
- **The installers say which build they write** before Install is pressed (the release's points to dev's test build),
  and main's release is named by its own version on the site.
- **HOME without cards:** the tracks get the room (every track at once); a knob turned shows its name and value in the
  header. The GROOVE gone into (FX on its row) is a page of its own.
- **The chord on the keys:** a melodic track picked on HOME or open: the notes that fit the chord playing half lit, its
  TRANSPOSE counted, the notes it plays full lit; muted or out by a SOLO: only the chord, to play along. The drums and
  the other pages leave the keys dark.
- **The start page:** NEW EMPTY GROOVE, COMPOSE A GROOVE, STEP BY STEP (LOAD A PATTERN gone: PATTERNS is on GLO).
  PATTERNS' ACTION NEW (a generated groove) gone too: COMPOSE writes one.
- **SEQ is ENTER everywhere:** on PATTERNS too, SEQ does the ACTION picked (it was REC); REC only records.
- ARC no longer throws everything into the reverb on a build's last bar.
- **PLAY pauses:** a tap pauses and goes on from there; held: fades out and stops, the next PLAY from the 1 (paused:
  stops at once). THE DEMO starts over from its opening after a stop.
- **SAVE:** SESSIONS (the whole groove); again: PATTERNS on STORE (the band into a pattern); again: SESSIONS. MENU is
  MENU, MIDI OUT, SYSTEM, DIAG.
- **SOUND EDIT:** a synth track's FX pages are the same nine for every engine (TRACK SOUND ARP GATE SPACE PUMP FEEL
  FEEL 2 MANUAL); SEQ on SOUND opens the engine's own pages, drawn: envelopes, FM's operators, bars. A setting that
  does nothing on a track is hidden.
- **The composer:** a LEAD moves on in 4-bar phrases over the CHAIN's patterns; never an SFX track; a cowbell twice a
  pattern at most. A track added or deleted is in or out of the CHAIN's patterns to come too. CONTINUE LAST GROOVE
  goes on with the CHAIN where it was on. STEP BY STEP: KEY+TEMPO; the scales MINOR, MAJOR, then the modes.
- **ARP:** 2+1 and 3+1, two or three notes at once then one.
- **Siren Space:** one SPACE page; ANGLE goes round; SPEED on KNOB 3, 4 BARS at first.
- **The audio first:** every synth voice, the effects, Siren Space and each part's voice loop and modulation run from
  RAM, off the flash's cache; a voice given up fades out instead of clicking; under load the screen draws less. DIAG
  (MENU): the load measured on demand, a scope of it, PEAK, MISS.
- **No cracks, LIFEGUARD:** a note is dropped rather than the sound cracking. A load model with each engine's cost
  measured on the FM-1 holds a note back when it is too busy; the measured load, the bar line's tails, the voice
  budget, SHED and a deadline inside every audio half do the rest. A red dot blinks at the top while it works. The
  sequencer runs from RAM, each bar is worked out ahead a slice at a time and a full 1 is spread over two halves;
  BASS and PAD run at half rate, Siren Space and the drums are lighter. DIAG: BENCH (each engine's cost) and WORST
  (the busiest half: where in the bar, and what it went on).
- **DRUM EDIT on EDIT** (after fm1-loom's steps): the white keys the 16 steps, the black keys the drums, ACCENT,
  CHANCE, ROLL and NUDGE on a held step; KIT, TUNE, TONE, DECAY and LEVEL on FX.
- **The instruments sorted by how they sound** on INSTR; TYPE back gives a track the instrument it had in that type. One
  CHORDS track, as one ARP. ARP's MODE goes round.
- **ARC's cadence:** the build's last bar on V7, the drop home to i (every other time by VI first).
- **THE DEMO:** GLIDE BASS in the opening, VELVET SUB in NU-METAL, a lead and moving chords in LO-FI.
- **Leaner:** Felucca's own synth engines and Sardine's 75 instruments retired (the club styles play Overfall's instruments),
  HOME's VIEW and the key pressure gone: some 125 KB of flash back.
- Patterns saved by 0.1 are not read (the pattern format changed).

## 0.1

The first release: [Overfall](https://github.com/delirioux/overfall)'s sounds, styles and workflow on the M-VAVE FM-1,
on top of [Felucca](https://github.com/hugelton/Felucca) 1.8.4.

- **Overfall's synths and sounds:** its analog, FM, physical-model, wavetable and tape-keyboard engines with its 388
  sounds, and its 16 drum kits.
- **Overfall's styles:** 25, from house to nu-metal (SURPRISE ME rolls one), plus 14 club styles.
- **The workflow:** HOME with the GROOVE and a row per track; the picked track opens wide and the keys play it. Each
  track's pages (TRACK, SOUND, ARP, GATE, SPACE with Siren Space, PUMP, FEEL, MOD); the composer on ALGORITHM.
- **Songs:** 8 patterns, SAVE from any page, CHAIN; STEP BY STEP writes a whole song (STYLE, TEMPO, TRACKS, CHORDS),
  COMPOSE a groove that grows from an intro and keeps evolving; time signatures beyond 4/4.
- **REC:** the keys or MIDI into a track after a bar's count-in, bar after bar.
- **Live:** STYLE MIX, LIVE, fills, breaks, sweep, wash, throw, wobble, fade.
- **The start page** at power-on and with HOME held; MENU with the CPU load and its highest, MIDI OUT per track, and
  Felucca's second core (BETA) on SYSTEM.

Install: connect the FM-1 by USB, open https://delirioux.github.io/overfall-fm/install/ in Chrome or Edge. Back up
your projects and presets first.
