# Series 9

**A polyphonic guitar-to-instrument pedal for Akai MPC standalone, by ECHOSCAPE.**

![Series 9](images/pedal.png)

![All eight engines](images/engines.png)

![Trim page](images/trim.png)

Plug your guitar into the MPC, put Series 9 on the track and play chords. You hear tonewheel and combo
organs, tape-replay strings, flutes and choirs, electric pianos and bells, poly synths, string machines,
sub basses and chiptune arps. It works on the guitar's own audio, the way the hardware "9-series" style
pedals do: **no MIDI, no pitch detection, chords track instantly and never glitch.**

8 engines × 9 voices = 72 voices, each one a built-in program.

## Download

### Series 9 1.0.0: one zip per platform

| File | For |
|---|---|
| [Series-9-1.0.0-MPC-Gen1.zip](releases/Series-9-1.0.0-MPC-Gen1.zip) | MPC standalone, 32-bit models (Live, Live II, One, X, Key 61, Force) |
| [Series-9-1.0.0-MPC-Gen2.zip](releases/Series-9-1.0.0-MPC-Gen2.zip) | MPC standalone, 64-bit models (Live 3, One gen2 and newer) |
| [Series-9-1.0.0-Windows-VST3.zip](releases/Series-9-1.0.0-Windows-VST3.zip) | Windows 64-bit DAWs, VST3 |
| [Series-9-1.0.0-Windows-CLAP.zip](releases/Series-9-1.0.0-Windows-CLAP.zip) | Windows 64-bit DAWs, CLAP |

Each zip has an INSTALL.txt. Not sure which MPC zip you need? Install from the ECHOSCAPE Plugin Store, which works on every model.
The Windows versions open the plugin's own MPC touch-screen skin in their window (75% to 200% size): drag knobs (Shift for fine moves), double-click to reset, right-click a stepped control for its list of values.

## Pages

**PEDAL** (the stompbox; its colour and artwork change with the engine)

| Control | What it does |
|---|---|
| EFFECT | Level of the instrument sound |
| DRY | Level of your plain guitar |
| MOD | Engine-specific (printed above the knob, value shown in words) |
| CTRL | Engine-specific (printed above the knob, value shown in words) |
| VOICE | 9-position selector; the voice name shows in the window |
| OCTAVE | −1 / 0 / +1 for every voice |
| ENGAGE | Footswitch: effect on / true bypass (20 ms fade) |
| LATCH | Footswitch: holds what you're playing (infinite sustain); play over the drone |
| TRACKING | LED ladder: 16 pitch bands (low at the bottom) and the input level |
| Sens / Gate / Focus / Tone | Input trims (left panel) |
| Engine / Reverb / Width / Volume | Right panel |

**TRIM** (inside the pedal: sixteen trimpots): Sens, Gate, Focus, Octave · Attack, Release, Tone,
Bright · Mod, Ctrl, Engine, Voice · Effect, Dry, Reverb, Width.

### MOD and CTRL per engine

| Engine | MOD | CTRL | Voices |
|---|---|---|---|
| Tonewheel | Rotor speed (slow ↔ fast, with spin-up) | Drive | Full Bars, Jazz Club, Sunday Gospel, Rock Perc, Late Ballad, Blues Bars, Chapel, Whisper Bars, Overdrive |
| Combo | Vibrato / mod depth | Bright | Transistor, Compact, Reed Organ, Musette, Pipe Loft, Calliope, Surf Combo, Pedal Bass, Space Combo |
| Tape | Wow & flutter | Swell (attack) | Tape Strings, Tape Flute, Tape Choir, Tape Cello, Tape Brass, Tape Clarinet, Tape Orchestra, Low Choir, Tape Saxes |
| Keys | Tremolo / mod depth | Decay | Tine EP, Reed EP, Bell EP, Vibes, Clavinet, Toy Piano, Harpsichord, Music Box, Lo-Fi Keys |
| Synth | Filter envelope | Cutoff | Poly Saw, Square Lead, Sync Bite, Warm Pad, Filter Sweep, Power Fifths, Pluck, Synth Brass, Rave Hoover |
| Ensemble | Ensemble depth | Swell (attack) | String Machine, Violins, Violas Celli, Full Section, Vox Machine, Glass Strings, Slow Swell, Ooh Pad, Shimmer |
| Bass | Drive | Cutoff | Octave Sub, Double Sub, Synth Bass, Sine Sub, Reese, Fuzz Bass, Organ Bass, Wobble, Ladder Bass |
| Pixel | Arp / vibrato rate | Crush | Chip Square, Chip Arp, Octave Glitter, Handheld, Arp Up, Fifth Arp, Crystal, Crush Saw, Hyper Saw |

All names are original; nothing is copied from any pedal or synth.

### Trims

- **Sens** (dB): match your pickups. Watch the IN meter; hot humbuckers want less.
- **Gate** (dB): silences hum and pick noise between notes.
- **Focus** (%): a band sitting on the 2nd–8th harmonic of a louder note below it is turned down,
  so voices are built on the notes you play rather than the string's overtones. Higher = cleaner chords,
  lower = more of the guitar's own sparkle.
- **Attack / Release** (%): scale every voice's swell and fade.
- **Tone**: dark ↔ bright tilt. **Bright**: rounder (sine) ↔ edgier (saw/square) waveforms.
- **Reverb**, **Width** (stereo spread of the rotary, chorus, ensemble, tremolo and phaser).

**MPC Sample Knob FX:** knobs = Effect, Mod, Ctrl; SHIFT + knobs = Voice, Engine, Dry.

## How it works

A bank of 48 analytic band filters, 1.2 semitones apart from D2 to A#6, splits the guitar. Each band's
complex output rotates at the frequency of whatever sits in it, so every note of a chord gets its own band.
Each lit band then drives the voice's partials:

- Integer ratios (octaves up, the twelfth) are phase-locked powers of the band signal.
- Fractional ratios (octave down, two down, a fifth, bell ratios such as 2.75) come from half-angle
  rotations: the square root of a unit rotation u is (1+u)/|1+u|. That costs a few multiplies, with no FFT
  and no pitch detector.

Peak picking and Focus keep one band per note. Three envelopes per band (held, struck-short and
struck-long) give organs, pianos and bells their feel. After that come drive, a resonant filter opened by
your pick, formant (choir), lo-fi crush, modulation (rotary, scanner vibrato, tremolo, tape wow, ensemble,
chorus, phaser) and an FDN reverb. A peak limiter keeps the wet signal under −1 dBFS.

- **Latency:** 16 samples (0.3 ms) plus the band filters' response (about 20–40 ms on low strings,
  faster up the neck). That's similar to the hardware poly-octave pedals.
- **CPU:** about 5–8 % of one desktop core in the SDK's host simulator. Expect more on the MPC's ARM CPU.
  It's fine on the Live III; on older 32-bit MPCs, run one instance.
- **Levels:** every voice is calibrated to sit about 1 dB under your dry guitar.

## Tips

- Use a clean signal (no distortion before it) and a DI or preamp if your MPC input isn't Hi-Z.
- Neck pickup with the tone rolled back a bit gives the cleanest tracking. Raise Focus if chords sound smeared.
- Bass voices default to 45 % Dry so the sub sits under your guitar.
- Latch + a Tape Choir or Slow Swell voice makes an instant drone you can solo over.

## Not implemented / caveats

- Very low notes (below D2, e.g. drop C) are below the band bank and won't trigger voices.
- Like the hardware pedals, it can't separate two notes a semitone apart on the same band.
  Dissonant clusters smear.
- It works on whatever audio you feed it (keys, vocals, drum loops), but it's tuned for guitar.
- The LED ladder updates about 25 times a second.
- The `Image` film strips, radio buttons and footswitches use widgets the SDK marks as less tested on
  hardware. If anything looks off on your MPC, tell me.

## Requirements

- MPC OS 3.10.1 or newer.
- On the MPC, go to **Preferences → Enhancements (Beta)** and turn on **Enable Enhancements** and
  **External Plugin Support**.
- On the **MPC Sample**, it runs as a Knob FX: firmware v1.4.0+, then **MIDI Config → Dev
  Enhancements (Beta) → Custom Plug-In Support**.

## Building from source

This is a plugin for Akai's [MPC plugin builder SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk).

1. Copy this repository's contents into `plugins/Series 9/` inside the SDK.
2. `python3 "plugins/Series 9/tools/make_skin.py"` (redraws the pedal artwork into `skins/`).
3. `python3 tools/build.py "plugins/Series 9"`, then `python3 tools/package.py "plugins/Series 9"`.

## Support ECHOSCAPE

- **Bandcamp:** [thumper1.bandcamp.com](https://thumper1.bandcamp.com/)
- **Ko-fi:** [ko-fi.com/jamiestarrmusic](https://ko-fi.com/jamiestarrmusic)

## Licence

Code MIT. All artwork is generated by `tools/make_skin.py` and is original. Fonts: Titillium Web
(SIL Open Font License), from the SDK.

Made by **ECHOSCAPE**: [thumpermusic.us](https://www.thumpermusic.us/)

Akai and MPC are trademarks of inMusic Brands. Electro-Harmonix and Boss are trademarks of their owners.
This project isn't affiliated with or endorsed by any of them.
