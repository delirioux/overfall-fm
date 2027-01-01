<p align="center">
<img src="assets/logo-banner.png" alt="Overfall FM" width="100%">
</p>

<h3 align="center">A live groovebox for the M-VAVE FM-1, churned where the currents meet.</h3>

<p align="center">
<a href="https://delirioux.github.io/overfall-fm/try/"><b>▶ Play it in your browser</b></a> &nbsp;·&nbsp;
<a href="https://delirioux.github.io/overfall-fm/install/"><b>Install it on your FM-1</b></a> &nbsp;·&nbsp;
<a href="https://delirioux.github.io/overfall-fm/cheatsheet/"><b>Cheat sheet</b></a> &nbsp;·&nbsp;
<a href="docs/MANUAL.md"><b>Manual</b></a>
</p>

<p align="center">
<a href="https://thefirmwarehub.com/firmware/overfallfm/#watch"><img src="docs/readme/preview.webp" alt="Overfall FM on the FM-1: picking a style, adding a track, a break and the drop" width="100%"></a>
<br>
<a href="https://thefirmwarehub.com/firmware/overfallfm/#watch"><b>Watch the video, with sound</b></a> (40 seconds)
</p>

Build a groove track by track, save what you hear as patterns, and chain the patterns into a song. Stuck, or just
curious? The composer writes a part for you, or a whole groove. It is not tied to one genre: make any kind of music
with it.

Overfall FM is the smaller sister of [Overfall](https://github.com/delirioux/overfall), made to fit the FM-1.

## Try it

- **[In your browser](https://delirioux.github.io/overfall-fm/try/):** the release, running as on the FM-1. Nothing to install.
- **[On your FM-1](https://delirioux.github.io/overfall-fm/install/):** connect it by USB and use Chrome or Edge. Back up your projects and
  presets first.

Living dangerously? The test build changes often and is not a release:
[try it](https://delirioux.github.io/overfall-fm/dev/try/) or [install it](https://delirioux.github.io/overfall-fm/dev/install/).

## Your first groove

1. On the start page, turn **PRESETS** to COMPOSE A GROOVE and press **SEQ**. SEQ is "enter", everywhere.
2. Turn **KNOB 1** to a style and press **SEQ**.
3. Press **PLAY**.
4. Not your taste? Hold **SEQ** for new parts. Went too far? Hold **SCL** to undo.

<table>
<tr>
<td width="50%"><img src="docs/readme/compose.jpg" alt="The COMPOSE page with the style SYNTHWAVE"><br><b>Pick a style.</b> Every next step is filled in for you.</td>
<td width="50%"><img src="docs/readme/home.jpg" alt="HOME with the groove and its tracks"><br><b>See the whole band.</b> HOME shows every track and its notes.</td>
</tr>
<tr>
<td><img src="docs/readme/add-track.jpg" alt="The ADD TRACK page with CHORDS picked"><br><b>Add a track.</b> It drops in on the next bar.</td>
<td><img src="docs/readme/live.jpg" alt="A BREAK held while the groove plays"><br><b>Play it live.</b> Hold for a break, let go for the drop.</td>
</tr>
</table>

## Ten reasons to try it

1. **Six tracks:** drums, bass, chords, pad, lead, pluck, arp and SFX, in the mix you like.
2. **502 instruments:** analog, FM, physical models, wavetables and tape, with an orchestra of 31 made for the FM-1.
3. **43 styles and 16 drum kits,** from house and trap to nu-metal and film score.
4. **A composer that waits to be asked:** one part, a whole groove, or a song from intro to outro.
5. **Your own sounds:** SOUND EDIT opens up every instrument, with 32 places to keep what you make.
6. **Your own notes:** steps on the keys, REC, and CATCH for the good bar you forgot to record.
7. **Your own chords:** a ready progression, or up to eight chords of your choosing.
8. **A groove that moves:** EVOLVE, ARC and an LFO keep it alive. FREEZE holds it still.
9. **Live moves:** fills, breaks, sweeps, tape stop and wobble, all on held buttons.
10. **Songs:** eight patterns, a CHAIN to put them in order, and eight sessions to keep it all.

And there is more: Siren Space, which puts every track somewhere around you, an effect per track, MIDI in and out with
MIDI learn, and colours for colour blindness.

## Three ways to play

**Build up from nothing.** Choose NEW EMPTY GROOVE and press PLAY. ENV and SEQ add the drums; do it again for a bass, a
pad, a lead. Mute and bring back tracks in the MIXER (GLO).

**Play a set.** Store a few versions of your groove as patterns (SAVE twice), then switch between them from GLO's PATTERNS
page. They change on the bar. Fill the gaps with ENV held for a fill and ARP held for a break.

**Play along.** Pick the LEAD and play: the notes of the chord are half lit on the keys. When something good comes by, hold
SAVE. The last bar is now in the track.

## Find your way

[![The Overfall FM button map basic: where each button takes you](docs/button-map-basic.png)](docs/button-map-basic.png)

| Read this | When you want |
| --- | --- |
| [Cheat sheet](https://delirioux.github.io/overfall-fm/cheatsheet/) | every button on one page |
| [Manual](docs/MANUAL.md) | to learn it, from your first groove to MIDI |
| [Details](docs/DETAILS.md) | every page and rule, voices, and how LIFEGUARD keeps the sound whole |
| [Roadmap](docs/ROADMAP.md) | to see what comes next |
| [Building](BUILDING.md) | to build it yourself |

Something wrong, or an idea? [Open an issue](https://github.com/delirioux/overfall-fm/issues).

## Credits

- [Felucca](https://github.com/hugelton/Felucca) 1.8.4 by hugelton: the firmware underneath.
- [Overfall](https://github.com/delirioux/overfall): its synths, instruments, styles and workflow.
- [fm1-loom](https://github.com/charlesvestal/fm1-loom) by Charles Vestal: DRUM EDIT is built after its steps;
  [fm1-base](https://github.com/charlesvestal/fm1-base), his platform layer of the FM-1 firmwares.
- [Sardine](https://github.com/delirioux/sardine): the experience it grew from.
- [Inter Tight](https://github.com/rsms/inter-tight) by the Inter Project Authors: the typeface (OFL).
- [felucca-bsp](https://github.com/hugelton/felucca-bsp): the update loader's screen by Charles Vestal and Henri David, its key lights by KarolGralewski.
- JieLi's AC79 SDK: the chip's platform.
- The [VIBE FM SDK](https://github.com/Vibe-FM-SDK/vibe-fm-sdk)'s `vibe_dsp` by Sven Trogus: the maths Overfall's synths and drums are built on.

Everything, with its licence: [CREDITS.md](CREDITS.md). MENU > CREDITS on the FM-1 rolls the list.

## Licence

GPL-3.0, see [LICENSE](LICENSE).
