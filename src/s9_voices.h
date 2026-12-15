// s9_voices.h - Series 9 voice tables: 8 engines x 9 voices.
//
// SPDX-License-Identifier: MIT
//
// A voice is a recipe for the shared poly engine (s9_engine.h): which partials to generate
// from each tracked band of the guitar (ratios in eighths of the input pitch: 0.5 = one
// octave down, 1.5 = a fifth up ...), how each partial is enveloped (held while the string
// rings, or struck and decaying like a piano or bell), the waveform, the filter, and which
// modulation effect follows. All names are original. Nothing here needs MIDI: every voice
// is made from the guitar's own audio, so chords track instantly.

#pragma once
#include <cstring>

namespace s9 {

enum EnvClass { kSus = 0, kPerc = 1, kLong = 2 };

enum ModType {
    kModNone = 0,
    kModVibCho,     // scanner-style vibrato/chorus
    kModRotary,     // two-rotor speaker
    kModTrem,       // tremolo + autopan
    kModWow,        // tape wow and flutter
    kModEns,        // three-phase string ensemble
    kModChorus,     // stereo chorus
    kModPhaser,     // six-stage phaser
    kModTrill,      // chiptune arpeggio: steps through the partials
    kModFiltLfo,    // LFO on the filter cutoff (wobble)
};

enum Vowel { kVowelNone = 0, kVowelAh, kVowelOh, kVowelEe, kVowelOo };

constexpr int kMaxPartials = 6;
constexpr int kEngines = 8;
constexpr int kVoicesPerEngine = 9;

struct Partial { float ratio = 0.0f; float amp = 0.0f; int env = kSus; };

struct Voice
{
    const char* name = "";
    Partial p[kMaxPartials];
    int np = 0;
    float shape = 0.0f;        // -1 square-ish (odd harmonics) .. 0 sine .. +1 saw-ish
    float attackMs = 8.0f;     // swell time of held partials
    float releaseMs = 120.0f;  // fade after the string stops
    float percMs = 220.0f;     // decay of kPerc partials
    float longMs = 1600.0f;    // decay of kLong partials
    float cutoff = 12000.0f;   // low-pass (Hz)
    float reso = 0.0f;         // 0..1
    float envAmt = 0.0f;       // filter envelope, octaves (pick attack opens it)
    float drive = 0.0f;        // 0..1
    int   mod = kModNone;
    float modRate = 1.0f;      // Hz
    float modDepth = 0.5f;     // 0..1
    int   vowel = kVowelNone;
    float formant = 0.0f;      // 0..1 formant filter amount
    float breath = 0.0f;       // breath/air noise
    float click = 0.0f;        // key click on each pick
    float crush = 0.0f;        // 0..1 lo-fi bit/rate crush
    float reverb = 15.0f;      // default reverb of the factory program (0..100)
    float gain = 1.0f;

    // tiny builder so the table below reads like a patch sheet
    Voice& n(const char* s) { name = s; return *this; }
    Voice& pt(float r, float a, int e = kSus) { if (np < kMaxPartials) { p[np].ratio = r; p[np].amp = a; p[np].env = e; ++np; } return *this; }
    Voice& sh(float v) { shape = v; return *this; }
    Voice& att(float v) { attackMs = v; return *this; }
    Voice& rel(float v) { releaseMs = v; return *this; }
    Voice& perc(float v) { percMs = v; return *this; }
    Voice& lng(float v) { longMs = v; return *this; }
    Voice& lp(float hz, float r = 0.0f, float env = 0.0f) { cutoff = hz; reso = r; envAmt = env; return *this; }
    Voice& drv(float v) { drive = v; return *this; }
    Voice& md(int type, float rate, float depth) { mod = type; modRate = rate; modDepth = depth; return *this; }
    Voice& vow(int v, float amt) { vowel = v; formant = amt; return *this; }
    Voice& br(float v) { breath = v; return *this; }
    Voice& clk(float v) { click = v; return *this; }
    Voice& cr(float v) { crush = v; return *this; }
    Voice& rv(float v) { reverb = v; return *this; }
    Voice& g(float v) { gain = v; return *this; }
};

// Engine families. MOD and CTRL mean something different on each one (like the pedals).
enum EngineFamily { kTonewheel = 0, kCombo, kTape, kKeys, kSynth, kEnsemble, kBass, kPixel };

inline const char* engineName(int e)
{
    static const char* n[kEngines] = { "Tonewheel", "Combo", "Tape", "Keys", "Synth", "Ensemble", "Bass", "Pixel" };
    return n[(e < 0 || e >= kEngines) ? 0 : e];
}
inline const char* engineModName(int e)
{
    static const char* n[kEngines] = { "Rotor Speed", "Vibrato", "Wow", "Tremolo", "Filter Env", "Ensemble", "Drive", "Arp Rate" };
    return n[(e < 0 || e >= kEngines) ? 0 : e];
}
inline const char* engineCtrlName(int e)
{
    static const char* n[kEngines] = { "Drive", "Bright", "Swell", "Decay", "Cutoff", "Swell", "Cutoff", "Crush" };
    return n[(e < 0 || e >= kEngines) ? 0 : e];
}

// The table. Built once (function-local static) so nothing runs before main().
inline const Voice* voiceTable()
{
    static Voice v[kEngines * kVoicesPerEngine];
    static bool built = false;
    if (built) return v;
    int i = 0;
    auto V = [&]() -> Voice& { return v[i++]; };

    // ---- 0 TONEWHEEL (drawbar organ: 16' = 0.5, 5 1/3' = 1.5, 8' = 1, 4' = 2, 2 2/3' = 3, 2' = 4)
    V().n("Full Bars").pt(0.5f, 1).pt(1.5f, .8f).pt(1, 1).pt(2, .8f).pt(3, .6f).pt(4, .6f).att(4).rel(60).clk(.35f).drv(.15f).md(kModRotary, 0.8f, .8f).rv(18);
    V().n("Jazz Club").pt(0.5f, 1).pt(1.5f, .9f).pt(1, 1).pt(3, .8f, kPerc).att(4).rel(60).perc(240).clk(.4f).md(kModRotary, 0.8f, .7f).rv(14);
    V().n("Sunday Gospel").pt(0.5f, 1).pt(1.5f, .7f).pt(1, 1).pt(2, .9f).pt(3, .5f).pt(4, .8f).att(4).rel(80).clk(.3f).drv(.3f).md(kModRotary, 6.5f, .9f).rv(22);
    V().n("Rock Perc").pt(0.5f, .9f).pt(1, 1).pt(2, .6f).pt(2, .9f, kPerc).att(3).rel(50).perc(180).clk(.5f).drv(.55f).md(kModRotary, 0.8f, .8f).rv(12);
    V().n("Late Ballad").pt(1, 1).pt(2, .6f).pt(4, .3f).att(10).rel(140).clk(.15f).md(kModVibCho, 6.8f, .6f).rv(28);
    V().n("Blues Bars").pt(0.5f, 1).pt(1.5f, .8f).pt(1, 1).pt(3, .5f).att(4).rel(70).clk(.35f).drv(.45f).md(kModRotary, 0.8f, .8f).rv(15);
    V().n("Chapel").pt(0.5f, .8f).pt(1, 1).pt(2, .7f).pt(3, .35f).pt(4, .5f).att(70).rel(400).md(kModNone, 1, 0).rv(55).g(.9f);
    V().n("Whisper Bars").pt(1, 1).pt(3, .25f).att(25).rel(200).md(kModTrem, 4.5f, .3f).rv(30);
    V().n("Overdrive").pt(0.5f, 1).pt(1.5f, 1).pt(1, 1).pt(2, 1).pt(3, .7f).pt(4, .7f).att(3).rel(60).clk(.4f).drv(.85f).md(kModRotary, 6.5f, .9f).rv(12).g(.8f);

    // ---- 1 COMBO (transistor and reed organs: squarer tones)
    V().n("Transistor").pt(1, 1).pt(2, .6f).pt(4, .3f).sh(-.8f).att(5).rel(60).md(kModVibCho, 6.2f, .5f).rv(15);
    V().n("Compact").pt(1, 1).pt(2, .8f).pt(.5f, .5f).sh(-1).att(4).rel(50).lp(7000).md(kModVibCho, 5.5f, .4f).rv(12);
    V().n("Reed Organ").pt(1, 1).pt(2, .5f).sh(.45f).att(45).rel(160).lp(4500).md(kModWow, .5f, .15f).br(.06f).rv(25);
    V().n("Musette").pt(1, 1).pt(2, .45f).sh(.35f).att(20).rel(90).lp(5000).md(kModChorus, 5.8f, .9f).br(.04f).rv(18);
    V().n("Pipe Loft").pt(.5f, .8f).pt(1, 1).pt(2, .6f).pt(3, .3f).pt(4, .4f).sh(-.2f).att(120).rel(500).rv(60).g(.9f);
    V().n("Calliope").pt(1, 1).pt(2, .3f).att(25).rel(80).br(.3f).md(kModVibCho, 7.5f, .7f).rv(20);
    V().n("Surf Combo").pt(1, 1).pt(2, .7f).sh(-.6f).att(5).rel(60).md(kModTrem, 6.0f, .6f).rv(35);
    V().n("Pedal Bass").pt(.5f, 1).pt(.25f, .6f).sh(-.4f).att(8).rel(90).lp(700).rv(8);
    V().n("Space Combo").pt(1, 1).pt(2, .6f).pt(4, .5f).sh(-.6f).att(10).rel(120).md(kModPhaser, .35f, .8f).rv(40);

    // ---- 2 TAPE (tape-replay keyboards: slow attack, wow, limited top end)
    V().n("Tape Strings").pt(1, 1).pt(2, .5f).pt(.5f, .3f).sh(.6f).att(90).rel(350).lp(4500).md(kModWow, .55f, .45f).rv(30);
    V().n("Tape Flute").pt(1, 1).pt(2, .15f).att(70).rel(250).lp(6000).br(.35f).md(kModWow, .6f, .4f).rv(28);
    V().n("Tape Choir").pt(1, 1).pt(.5f, .4f).pt(2, .4f).sh(.5f).att(150).rel(450).lp(5000).vow(kVowelAh, .8f).md(kModWow, .5f, .45f).rv(38);
    V().n("Tape Cello").pt(.5f, 1).pt(1, .7f).sh(.7f).att(95).rel(300).lp(3000).md(kModWow, .55f, .4f).rv(26);
    V().n("Tape Brass").pt(1, 1).pt(2, .6f).sh(.9f).att(45).rel(200).lp(2200, .15f, 1.2f).md(kModWow, .55f, .35f).rv(22);
    V().n("Tape Clarinet").pt(1, 1).pt(2, .1f).sh(-.8f).att(55).rel(200).lp(3200).br(.08f).md(kModWow, .6f, .35f).rv(24);
    V().n("Tape Orchestra").pt(.5f, .6f).pt(1, 1).pt(2, .5f).sh(.6f).att(110).rel(400).lp(4200).md(kModWow, .5f, .45f).rv(36);
    V().n("Low Choir").pt(.5f, 1).pt(1, .6f).sh(.4f).att(170).rel(500).lp(3500).vow(kVowelOh, .85f).md(kModWow, .45f, .45f).rv(42);
    V().n("Tape Saxes").pt(1, 1).pt(2, .4f).sh(.8f).att(40).rel(180).lp(3800).vow(kVowelAh, .35f).drv(.3f).md(kModWow, .6f, .35f).rv(22);

    // ---- 3 KEYS (struck keys: partials decay on their own; damped when you mute)
    V().n("Tine EP").pt(1, 1, kLong).pt(2, .35f, kPerc).pt(3, .2f, kPerc).att(2).rel(140).perc(150).lng(2600).drv(.15f).md(kModTrem, 4.5f, .45f).rv(22);
    V().n("Reed EP").pt(1, 1, kLong).pt(2, .55f, kLong).pt(3, .3f, kPerc).sh(-.3f).att(2).rel(110).perc(160).lng(1800).drv(.4f).md(kModTrem, 5.5f, .35f).rv(18);
    V().n("Bell EP").pt(1, 1, kLong).pt(3.5f, .35f, kPerc).pt(2, .2f, kLong).att(2).rel(160).perc(350).lng(2800).md(kModChorus, .7f, .5f).rv(30);
    V().n("Vibes").pt(1, 1, kLong).pt(4, .4f, kPerc).att(2).rel(250).perc(450).lng(3500).md(kModTrem, 5.5f, .5f).rv(35);
    V().n("Clavinet").pt(1, 1, kPerc).pt(2, .8f, kPerc).pt(3, .6f, kPerc).pt(4, .4f, kPerc).sh(.8f).att(1).rel(60).perc(500).lp(1600, .45f, 2.2f).drv(.2f).md(kModPhaser, .5f, .4f).rv(10);
    V().n("Toy Piano").pt(1, 1, kPerc).pt(2.75f, .6f, kPerc).pt(5.25f, .3f, kPerc).att(1).rel(80).perc(420).rv(30);
    V().n("Harpsichord").pt(1, 1, kPerc).pt(2, .7f, kPerc).pt(3, .5f, kPerc).pt(4, .4f, kPerc).sh(.9f).att(1).rel(60).perc(900).rv(28);
    V().n("Music Box").pt(2, 1, kPerc).pt(4, .3f, kPerc).pt(6, .15f, kPerc).att(1).rel(100).perc(1400).rv(45);
    V().n("Lo-Fi Keys").pt(1, 1, kLong).pt(2, .3f, kPerc).att(2).rel(140).perc(200).lng(2000).lp(2500).cr(.25f).md(kModWow, .7f, .55f).rv(25);

    // ---- 4 SYNTH (poly synth: saws, squares, resonant filter opened by your pick)
    V().n("Poly Saw").pt(1, 1).pt(2, .3f).sh(1).att(6).rel(150).lp(2600, .25f, 1.0f).md(kModChorus, .6f, .5f).rv(20);
    V().n("Square Lead").pt(1, 1).sh(-1).att(5).rel(120).lp(4500, .2f, .5f).md(kModVibCho, 5.5f, .25f).rv(18);
    V().n("Sync Bite").pt(1, 1).pt(1.5f, .5f).pt(2, .7f).pt(3, .4f).sh(1).att(3).rel(120).lp(1500, .6f, 2.0f).drv(.3f).rv(15);
    V().n("Warm Pad").pt(.5f, .5f).pt(1, 1).pt(2, .4f).sh(.7f).att(320).rel(700).lp(1800, .15f, 0).md(kModEns, .6f, .6f).rv(45);
    V().n("Filter Sweep").pt(1, 1).pt(.5f, .6f).sh(1).att(5).rel(200).lp(380, .75f, 3.0f).rv(22);
    V().n("Power Fifths").pt(1, 1).pt(1.5f, .8f).pt(.5f, .5f).sh(.8f).att(5).rel(150).lp(3000, .2f, .8f).drv(.25f).rv(18);
    V().n("Pluck").pt(1, 1, kLong).pt(2, .5f, kPerc).sh(.9f).att(1).rel(120).perc(160).lng(900).lp(900, .35f, 2.4f).rv(24);
    V().n("Synth Brass").pt(1, 1).pt(2, .4f).sh(1).att(70).rel(200).lp(1200, .2f, 1.6f).md(kModChorus, .5f, .3f).rv(20);
    V().n("Rave Hoover").pt(.5f, 1).pt(1, .8f).pt(1.5f, .3f).sh(1).att(8).rel(200).lp(5000, .1f, .6f).drv(.5f).md(kModEns, 1.2f, 1.0f).rv(25).g(.85f);

    // ---- 5 ENSEMBLE (string machines and choirs, big and slow)
    V().n("String Machine").pt(1, 1).pt(2, .6f).sh(.8f).att(220).rel(600).lp(5500).md(kModEns, .6f, .8f).rv(35);
    V().n("Violins").pt(2, 1).pt(1, .4f).sh(.9f).att(160).rel(500).lp(7000).md(kModEns, .6f, .7f).rv(35);
    V().n("Violas Celli").pt(.5f, .8f).pt(1, 1).sh(.8f).att(180).rel(550).lp(3500).md(kModEns, .55f, .7f).rv(35);
    V().n("Full Section").pt(.5f, .6f).pt(1, 1).pt(2, .7f).sh(.8f).att(200).rel(650).lp(5000).md(kModEns, .6f, .85f).rv(40);
    V().n("Vox Machine").pt(1, 1).pt(2, .5f).sh(.6f).att(240).rel(700).lp(5000).vow(kVowelAh, .75f).md(kModEns, .5f, .7f).rv(45);
    V().n("Glass Strings").pt(2, 1).pt(4, .4f).sh(.5f).att(200).rel(700).md(kModPhaser, .25f, .7f).rv(50);
    V().n("Slow Swell").pt(1, 1).pt(2, .5f).sh(.7f).att(900).rel(900).lp(4000).md(kModEns, .5f, .7f).rv(50);
    V().n("Ooh Pad").pt(1, 1).pt(.5f, .5f).sh(.3f).att(300).rel(800).lp(3000).vow(kVowelOo, .9f).md(kModEns, .5f, .6f).rv(50);
    V().n("Shimmer").pt(1, .8f).pt(2, .7f).pt(4, .6f).sh(.4f).att(300).rel(1200).md(kModChorus, .4f, .7f).rv(75);

    // ---- 6 BASS (subs and synth basses from your guitar)
    V().n("Octave Sub").pt(.5f, 1).att(4).rel(80).lp(1200).rv(0);
    V().n("Double Sub").pt(.25f, 1).pt(.5f, .6f).att(5).rel(90).lp(600).rv(0);
    V().n("Synth Bass").pt(.5f, 1).sh(1).att(3).rel(90).lp(500, .35f, 1.6f).rv(0);
    V().n("Sine Sub").pt(.5f, 1).att(6).rel(120).lp(300).rv(0);
    V().n("Reese").pt(.5f, 1).pt(1, .3f).sh(1).att(5).rel(120).lp(900, .15f, 0).drv(.35f).md(kModEns, .4f, .9f).rv(0);
    V().n("Fuzz Bass").pt(.5f, 1).pt(1, .4f).sh(-1).att(3).rel(80).lp(2500).drv(.85f).rv(0).g(.8f);
    V().n("Organ Bass").pt(.5f, 1).pt(1, .4f).sh(-.3f).att(5).rel(90).lp(1500).rv(5);
    V().n("Wobble").pt(.5f, 1).pt(1, .3f).sh(1).att(5).rel(120).lp(700, .5f, 0).drv(.3f).md(kModFiltLfo, 4.0f, .8f).rv(0);
    V().n("Ladder Bass").pt(.5f, 1).pt(1, .6f).sh(1).att(3).rel(90).lp(450, .5f, 1.8f).rv(0);

    // ---- 7 PIXEL (chiptune and hyperpop: squares, arps, crush, sparkle)
    V().n("Chip Square").pt(1, 1).sh(-1).att(2).rel(60).cr(.3f).rv(12);
    V().n("Chip Arp").pt(1, 1).pt(2, 1).pt(4, 1).sh(-1).att(2).rel(80).cr(.2f).md(kModTrill, 16.0f, 1).rv(15);
    V().n("Octave Glitter").pt(2, 1).pt(4, .6f).pt(1, .4f).sh(-.5f).att(3).rel(200).md(kModChorus, .9f, .6f).rv(45);
    V().n("Handheld").pt(1, 1).sh(-.7f).att(2).rel(80).cr(.5f).md(kModVibCho, 7.0f, .45f).rv(10);
    V().n("Arp Up").pt(.5f, 1).pt(1, 1).pt(2, 1).pt(4, 1).sh(-.8f).att(2).rel(80).md(kModTrill, 12.0f, 1).rv(18);
    V().n("Fifth Arp").pt(1, 1).pt(1.5f, 1).pt(2, 1).pt(3, 1).sh(-.8f).att(2).rel(80).cr(.15f).md(kModTrill, 14.0f, 1).rv(18);
    V().n("Crystal").pt(2, 1, kLong).pt(4, .6f, kPerc).pt(6, .3f, kPerc).sh(.3f).att(1).rel(300).perc(400).lng(2500).rv(55);
    V().n("Crush Saw").pt(1, 1).pt(2, .3f).sh(1).att(3).rel(100).lp(6000, .2f, .8f).cr(.7f).rv(12);
    V().n("Hyper Saw").pt(1, 1).pt(2, .6f).sh(1).att(4).rel(250).lp(9000, .1f, .5f).md(kModEns, 1.0f, 1.0f).rv(35).g(.9f);

    built = true;
    return v;
}

inline const Voice& voice(int engine, int idx)
{
    if (engine < 0) engine = 0; if (engine >= kEngines) engine = kEngines - 1;
    if (idx < 0) idx = 0; if (idx >= kVoicesPerEngine) idx = kVoicesPerEngine - 1;
    return voiceTable()[engine * kVoicesPerEngine + idx];
}

// Level calibration, measured offline: each voice's loudest 50 ms of a strummed E chord sits ~1 dB under
// the dry guitar, averaged over a bright pick and a warm neck-pickup tone. Folded into the output gain.
inline float voiceCal(int engine, int idx)
{
    static const float k[kEngines * kVoicesPerEngine] = {
    1.391f, 1.610f, 1.214f, 0.964f, 2.781f, 1.017f, 2.712f, 2.576f, 1.122f,
    3.641f, 3.524f, 2.562f, 2.699f, 3.214f, 2.542f, 3.197f, 1.655f, 4.480f,
    2.859f, 2.643f, 1.734f, 3.013f, 2.486f, 3.389f, 2.854f, 1.889f, 1.132f,
    1.872f, 1.528f, 2.852f, 2.392f, 2.111f, 1.976f, 1.842f, 2.000f, 2.331f,
    2.815f, 3.958f, 1.143f, 6.494f, 2.381f, 1.725f, 2.447f, 2.999f, 2.927f,
    5.158f, 4.579f, 6.113f, 5.152f, 2.202f, 5.556f, 9.199f, 2.761f, 4.293f,
    1.379f, 1.220f, 1.864f, 1.529f, 1.961f, 1.389f, 1.706f, 1.319f, 1.933f,
    2.968f, 4.553f, 2.799f, 3.344f, 4.545f, 4.500f, 2.126f, 2.279f, 3.608f,
    };
    return k[engine * kVoicesPerEngine + idx];
}

} // namespace s9
