// Series9.cpp - ECHOSCAPE Series 9: polyphonic guitar-to-instrument pedal for the MPC.
//
// SPDX-License-Identifier: MIT
//
// Plug a guitar into the MPC, put Series 9 on the track and play chords: it turns them into
// tonewheel and combo organs, tape-replay strings / flutes / choirs, electric pianos and
// bells, poly synths, string machines, sub basses and chiptune arps. Like the hardware
// "9-series" style pedals it works on the audio itself (no MIDI, no pitch detection), so
// chords track instantly and nothing glitches. The DSP is in s9_engine.h; the 72 voices
// (8 engines x 9 voices) are in s9_voices.h.
//
// SIGNAL FLOW
//
//   guitar L+R --> mono --> [ Series 9 engine: band tracker -> partials -> filter -> mod -> reverb ]
//        |                                                                    |
//        +-------- DRY ---------------------------------+------- EFFECT -------+
//                                                       |
//                                       ENGAGE (footswitch, 20 ms fade) --> VOLUME --> out
//
// PEDAL CONTROLS (page PEDAL): EFFECT and DRY levels, MOD and CTRL (their job depends on the
// engine, exactly like the pedals: e.g. Tonewheel MOD = rotor speed, CTRL = drive; Synth
// MOD = filter envelope, CTRL = cutoff), ENGINE, VOICE (1-9), ENGAGE and LATCH footswitches.
// TRIM PAGE: input sensitivity, gate, focus, attack / release scale, tone, bright, octave,
// reverb, stereo width. 17 read-only meter parameters feed the pedal's LED ladder.

#include "mpc_plugin.h"
#include "dsp/smoother.h"

#include "s9_engine.h"
#include "s9_voices.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// ---- parameter layout (PERMANENT: append only) --------------------------------------
enum ParamIndex
{
    kMaster = 0,   // dB   output volume (param 0 is nudged by the MPC on load: harmless)
    kEffect,       // %    level of the instrument voice
    kDry,          // %    level of the plain guitar
    kMod,          // %    engine-specific modulation knob (50 = as designed)
    kCtrl,         // %    engine-specific tone/feel knob (50 = as designed)
    kEngine,       //      Tonewheel / Combo / Tape / Keys / Synth / Ensemble / Bass / Pixel
    kVoice,        //      1..9 within the engine
    kEngage,       //      footswitch: effect on / bypass
    kLatch,        //      footswitch: hold the current chord (infinite sustain)
    kSens,         // dB   input sensitivity
    kGate,         // dB   noise gate threshold
    kFocus,        // %    turns down bands that are string harmonics (cleaner chords)
    kAttack,       // %    scales every voice's swell time
    kRelease,      // %    scales every voice's release time
    kTone,         //      dark .. bright tilt
    kBright,       //      sine .. saw/square shape offset
    kOctave,       //      -1 / normal / +1
    kReverb,       // %
    kWidth,        // %    stereo width of the modulation
    kNumUser,
    kMeterBase = kNumUser,                       // 16 band meters + 1 input meter (read only)
    kInputMeter = kMeterBase + s9::kMeterBins,
    kNumParams
};

} // namespace

class Series9 : public mpc::Plugin
{
public:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Series 9";
        i.vendor = "ECHOSCAPE";
        i.uniqueId = MPC_FOURCC('E', 'W', 'N', '8');   // == "uid" in plugin.json
        i.version = 1000;
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.tailSamples = 48000 * 3;
        return i;
    }

    Series9() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        std::vector<std::string> engines;
        for (int e = 0; e < s9::kEngines; ++e) engines.push_back(s9::engineName(e));
        std::vector<std::string> voices;
        for (int v = 1; v <= s9::kVoicesPerEngine; ++v) voices.push_back(std::to_string(v));

        addParam(floatParam("master", "Volume", -24.0f, 6.0f, 0.0f, "dB", 1));
        addParam(floatParam("effect", "Effect", 0.0f, 100.0f, 80.0f, "%", 0));
        addParam(floatParam("dry", "Dry", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam(floatParam("mod", "Mod", 0.0f, 100.0f, 50.0f, "", 0));
        addParam(floatParam("ctrl", "Ctrl", 0.0f, 100.0f, 50.0f, "", 0));
        addParam(choiceParam("engine", "Engine", engines, 0));
        addParam(choiceParam("voice", "Voice", voices, 0));
        addParam(boolParam("engage", "Engage", true));
        addParam(boolParam("latch", "Latch", false));
        addParam(floatParam("sens", "Sens", -12.0f, 24.0f, 0.0f, "dB", 1));
        addParam(floatParam("gate", "Gate", -84.0f, -30.0f, -66.0f, "dB", 0));
        addParam(floatParam("focus", "Focus", 0.0f, 100.0f, 70.0f, "%", 0));
        addParam(logParam("attack", "Attack", 25.0f, 400.0f, 100.0f, "%", 0));
        addParam(logParam("release", "Release", 25.0f, 400.0f, 100.0f, "%", 0));
        addParam(floatParam("tone", "Tone", -100.0f, 100.0f, 0.0f, "", 0));
        addParam(floatParam("bright", "Bright", -100.0f, 100.0f, 0.0f, "", 0));
        addParam(choiceParam("octave", "Octave", { "-1 Oct", "Normal", "+1 Oct" }, 1));
        addParam(floatParam("reverb", "Reverb", 0.0f, 100.0f, 15.0f, "%", 0));
        addParam(floatParam("width", "Width", 0.0f, 100.0f, 50.0f, "%", 0));
        for (int b = 0; b < s9::kMeterBins; ++b)
        {
            char id[16], nm[16];
            std::snprintf(id, sizeof(id), "led%02d", b);
            std::snprintf(nm, sizeof(nm), "LED %02d", b + 1);
            Param p = floatParam(id, nm, 0.0f, 1.0f, 0.0f, "", 2);
            p.automatable = false;
            addParam(p);
        }
        {
            Param p = floatParam("inlevel", "In Level", 0.0f, 1.0f, 0.0f, "", 2);
            p.automatable = false;
            addParam(p);
        }
        if (numParams() != kNumParams) mpc::log("Series 9: parameter count mismatch (%d)", numParams());
        addPrograms();
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        engine_.prepare(sampleRate);
        engine_.initCrossover();
        for (auto* s : { &master_, &effect_, &dry_, &engage_ }) s->setTime(20.0f, sampleRate);
        meterEvery_ = (int)(sampleRate / 25.0);
    }

    void reset() override
    {
        engine_.reset();
        master_.snap(dbToGain(get(kMaster)));
        effect_.snap(get(kEffect) * 0.01f);
        dry_.snap(get(kDry) * 0.01f);
        engage_.snap(getBool(kEngage) ? 1.0f : 0.0f);
        wasOff_ = !getBool(kEngage);
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const s9::Controls c = readControls();
        master_.setTarget(dbToGain(get(kMaster)));
        effect_.setTarget(get(kEffect) * 0.01f);
        dry_.setTarget(get(kDry) * 0.01f);
        const bool engaged = getBool(kEngage);
        engage_.setTarget(engaged ? 1.0f : 0.0f);

        const float* inL = (ctx.numInputs > 0 && ctx.inputs) ? ctx.inputs[0] : nullptr;
        const float* inR = (ctx.numInputs > 1 && ctx.inputs) ? ctx.inputs[1] : inL;
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];

        // fully bypassed: pass the guitar through untouched and rest the engine
        if (!engaged && engage_.value() < 1e-4f)
        {
            for (int i = 0; i < ctx.numFrames; ++i)
            {
                const float l = inL ? inL[i] : 0.0f, r = inR ? inR[i] : 0.0f;
                const float g = master_.process(); effect_.process(); dry_.process(); engage_.process();
                outL[i] = l * g; if (outR != outL) outR[i] = r * g;
            }
            wasOff_ = true;
            return;
        }
        if (wasOff_) { engine_.reset(); wasOff_ = false; }

        constexpr int kChunk = 256;
        float mono[kChunk], dl[kChunk], dr[kChunk], wl[kChunk], wr[kChunk];
        int pos = 0;
        while (pos < ctx.numFrames)
        {
            const int n = std::min(kChunk, ctx.numFrames - pos);
            for (int i = 0; i < n; ++i)
            {
                dl[i] = inL ? inL[pos + i] : 0.0f; dr[i] = inR ? inR[pos + i] : dl[i];
                mono[i] = 0.5f * (dl[i] + dr[i]);
            }
            engine_.process(mono, wl, wr, n, c);
            for (int i = 0; i < n; ++i)
            {
                const float g = master_.process(), fx = effect_.process(), dy = dry_.process(), on = engage_.process();
                const float l = dl[i] * (1.0f - on + on * dy) + wl[i] * fx * on;
                const float r = dr[i] * (1.0f - on + on * dy) + wr[i] * fx * on;
                outL[pos + i] = l * g;
                if (outR != outL) outR[pos + i] = r * g;
            }
            pos += n;
        }

        meterCount_ += ctx.numFrames;
        if (meterCount_ >= meterEvery_)
        {
            meterCount_ = 0;
            for (int b = 0; b <= s9::kMeterBins; ++b) setNormalised(kMeterBase + b, engine_.meters[b].load(std::memory_order_relaxed));
        }
    }

    // ---- value text --------------------------------------------------------------------
    bool formatValue(int index, float plain, std::string& out) override
    {
        if (index >= kMeterBase) { out = ""; return true; }
        char b[48];
        if (index == kVoice)
        {
            const int e = getInt(kEngine), v = (int)std::lround(plain);
            std::snprintf(b, sizeof(b), "%d %s", v + 1, s9::voice(e, v).name);
            out = b; return true;
        }
        if (index == kMod || index == kCtrl)
        {
            s9::Controls c = readControls();
            if (index == kMod) c.mod = plain * 0.01f; else c.ctrl = plain * 0.01f;
            const s9::Voice& v = s9::voice(c.engine, c.voice);
            const s9::Eff e = s9::Engine::effective(v, c);
            describe(index == kMod, c.engine, e, plain, b, sizeof(b));
            out = b; return true;
        }
        if (index == kTone || index == kBright)
        {
            const int p = (int)std::lround(plain);
            if (p == 0) out = index == kTone ? "Flat" : "Voice";
            else { std::snprintf(b, sizeof(b), "%+d", p); out = b; }
            return true;
        }
        return false;
    }

private:
    static float dbToGain(float db) { return std::pow(10.0f, db * 0.05f); }

    s9::Controls readControls() const
    {
        s9::Controls c;
        c.engine = getInt(kEngine); c.voice = getInt(kVoice);
        c.mod = get(kMod) * 0.01f; c.ctrl = get(kCtrl) * 0.01f;
        c.sensDb = get(kSens); c.gateDb = get(kGate); c.focus = get(kFocus) * 0.01f;
        c.attackScale = get(kAttack) * 0.01f; c.releaseScale = get(kRelease) * 0.01f;
        c.tone = get(kTone) * 0.01f; c.bright = get(kBright) * 0.01f;
        c.octave = getInt(kOctave) - 1;
        c.reverb = get(kReverb) * 0.01f; c.width = get(kWidth) * 0.01f;
        c.latch = getBool(kLatch);
        return c;
    }

    // what MOD / CTRL are doing right now, in words
    static void describe(bool isMod, int engine, const s9::Eff& e, float plain, char* b, size_t n)
    {
        using namespace s9;
        const int pct = (int)std::lround(plain);
        if (isMod)
        {
            switch (engine)
            {
                case kTonewheel:
                    if (e.mod == kModRotary) std::snprintf(b, n, "Rotor %.1f Hz", (double)e.modRate);
                    else std::snprintf(b, n, "Vibrato %d%%", (int)std::lround(e.modDepth * 100));
                    return;
                case kSynth: std::snprintf(b, n, "Env %+.1f oct", (double)e.envAmt); return;
                case kBass: std::snprintf(b, n, "Drive %d%%", (int)std::lround(e.drive * 100)); return;
                case kPixel: std::snprintf(b, n, "Rate %.1f Hz", (double)e.modRate); return;
                default:
                    if (e.mod == kModNone || e.mod == kModTrill) std::snprintf(b, n, "%d%% (no mod)", pct);
                    else std::snprintf(b, n, "%s %d%%", engineModName(engine), (int)std::lround(e.modDepth * 100));
                    return;
            }
        }
        switch (engine)
        {
            case kTonewheel: std::snprintf(b, n, "Drive %d%%", (int)std::lround(e.drive * 100)); return;
            case kCombo: std::snprintf(b, n, "Bright %+d", (int)std::lround((plain - 50.0f) * 2.0f)); return;
            case kTape: case kEnsemble: std::snprintf(b, n, "Swell %d ms", (int)std::lround(e.attackMs)); return;
            case kKeys: std::snprintf(b, n, "Decay %.1f s", (double)(e.longMs > e.percMs ? e.longMs : e.percMs) * 0.001); return;
            case kSynth: case kBass:
                if (e.cutoff >= 1000.0f) std::snprintf(b, n, "Cutoff %.1fk", (double)e.cutoff * 0.001);
                else std::snprintf(b, n, "Cutoff %d Hz", (int)std::lround(e.cutoff));
                return;
            case kPixel: std::snprintf(b, n, "Crush %d%%", (int)std::lround(e.crush * 100)); return;
            default: std::snprintf(b, n, "%d%%", pct); return;
        }
    }

    // ---- built-in programs: one per voice, 72 in all -----------------------------------
    void addPrograms()
    {
        for (int e = 0; e < s9::kEngines; ++e)
            for (int v = 0; v < s9::kVoicesPerEngine; ++v)
            {
                std::vector<float> p((size_t)kNumUser);
                for (int i = 0; i < kNumUser; ++i) p[(size_t)i] = param(i).def;
                const s9::Voice& vc = s9::voice(e, v);
                p[kEngine] = (float)e; p[kVoice] = (float)v;
                p[kReverb] = vc.reverb;
                p[kEffect] = 80.0f;
                p[kDry] = (e == s9::kBass) ? 45.0f : 0.0f;    // basses sit under the guitar
                char nm[48];
                std::snprintf(nm, sizeof(nm), "%s %d %s", s9::engineName(e), v + 1, vc.name);
                addProgram(nm, p);
            }
    }

    s9::Engine engine_;
    mpc::dsp::Smoother master_, effect_, dry_, engage_;
    bool wasOff_ = false;
    int meterCount_ = 0, meterEvery_ = 1920;
};

MPC_PLUGIN_ENTRY(Series9)
