// s9_engine.h - Series 9 poly engine: turns a guitar into organ, tape, keys, synth, strings,
// bass and chiptune voices without MIDI and without pitch detection.
//
// SPDX-License-Identifier: MIT
//
// HOW IT WORKS
//
//   guitar --> HP 50 Hz --> 48 analytic band filters (1.2 semitones apart, D2 .. A#6)
//                              |
//              each band k gives a complex signal z_k whose rotation per sample IS the
//              frequency of whatever string partial sits in that band, and whose size is
//              its level. Several notes = several bands lit = full polyphony, no tracking
//              errors, ~20-40 ms response (like the hardware poly-octave pedals).
//                              |
//      per band: peak-picking (only the loudest of 3 neighbours speaks), "Focus" (a band an
//      octave or a twelfth above a louder band is a string harmonic, so it is turned down),
//      noise gate, then three envelopes: held (attack/release), struck-short, struck-long.
//                              |
//      per band, per voice partial: a new oscillator turning at ratio x the band's rotation.
//      Integer ratios are phase-locked powers of z (z^2 = octave up). Fractional ratios use
//      half-angle rotations: sqrt(u) = (1+u)/|1+u| for a unit rotation u, so 0.5 (octave down),
//      0.25, 0.125 and every multiple of 1/8 (1.5 = fifth, 2.75, 5.25 bells) cost a few
//      multiplies and one inverse square root - no atan2, no FFT.
//      Each oscillator gets a waveform (sine -> saw-ish or square-ish, band-limited per band).
//                              |
//   sum --> click / breath noise --> drive --> 2 x SVF low-pass (pick-triggered envelope,
//           optional LFO) --> formant (choir vowels) --> lo-fi crush --> tone tilt
//           --> modulation (rotary / scanner vibrato / tremolo / tape wow / ensemble /
//               chorus / phaser) --> stereo --> FDN reverb --> wet out
//
// CPU: analysis is ~48 x 6 multiplies per sample; synthesis only runs for bands that are
// sounding (a chord lights about 6-15 bands). Coefficients update every 16 samples.
// Everything is allocated in prepare(); process() does no allocation, locking or I/O.

#pragma once
#include "s9_voices.h"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace s9 {

constexpr int kBands = 48;
constexpr int kSub = 16;                    // control-rate sub-block
constexpr int kMeterBins = 16;
// band offsets of harmonics 2..8 (10 bands per octave) and how strongly each one is trusted
constexpr int kHarmOff[7] = { 10, 16, 20, 23, 26, 28, 30 };
constexpr float kHarmW[7] = { 1.0f, 1.4f, 1.8f, 2.2f, 2.6f, 3.0f, 3.4f };
constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

struct C { float r, i; };
static inline C cmul(C a, C b) { return { a.r * b.r - a.i * b.i, a.r * b.i + a.i * b.r }; }
static inline C cmulc(C a, C b) { return { a.r * b.r + a.i * b.i, a.i * b.r - a.r * b.i }; }   // a * conj(b)
static inline float rsq(float x) { return 1.0f / std::sqrt(x); }
static inline C cnorm(C a) { const float m = a.r * a.r + a.i * a.i; if (m < 1e-30f) return { 1.0f, 0.0f }; const float k = rsq(m); return { a.r * k, a.i * k }; }
static inline C halfRot(C u) { return cnorm({ 1.0f + u.r, u.i }); }   // sqrt of a unit rotation (|angle| < pi)
static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float ftanh(float x) { x = clampf(x, -3.0f, 3.0f); const float x2 = x * x; return x * (27.0f + x2) / (27.0f + 9.0f * x2); }
static inline float coefMs(float ms, float rate) { return 1.0f - std::exp(-1.0f / (std::fmax(ms, 0.01f) * 0.001f * rate)); }

// ------------------------------------------------------------------ small DSP blocks
struct Svf
{
    float g = 0, k = 1.414f, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    void set(float fc, float q01, float sr)
    {
        fc = clampf(fc, 20.0f, sr * 0.45f);
        g = std::tan(kPi * fc / sr);
        k = 2.0f - 1.96f * clampf(q01, 0.0f, 1.0f);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void setK(float fc, float kk, float sr) { set(fc, 0, sr); k = kk; a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    inline void tick(float x, float& lp, float& bp)
    {
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2; lp = v2; bp = v1;
    }
    void reset() { ic1 = ic2 = 0; }
};

struct Delay
{
    std::vector<float> buf; int mask = 0, w = 0;
    void alloc(int minLen) { int n = 1; while (n < minLen) n <<= 1; buf.assign((size_t)n, 0.0f); mask = n - 1; w = 0; }
    void reset() { std::fill(buf.begin(), buf.end(), 0.0f); w = 0; }
    inline void push(float x) { buf[(size_t)w] = x; w = (w + 1) & mask; }
    inline float read(float d) const   // d samples ago (>= 1)
    {
        d = clampf(d, 1.0f, (float)mask - 2.0f);
        const float p = (float)w - d; int i = (int)std::floor(p); const float f = p - (float)i;
        const float a = buf[(size_t)(i & mask)], b = buf[(size_t)((i + 1) & mask)];
        return a + (b - a) * f;
    }
};

// quadrature LFO: no per-sample sin()
struct Lfo
{
    C s{ 1, 0 }, rot{ 1, 0 };
    void setRate(float hz, float sr) { const float w = kTwoPi * hz / sr; rot = { std::cos(w), std::sin(w) }; }
    void setPhase(float ph) { s = { std::cos(ph), std::sin(ph) }; }
    inline void step() { s = cmul(s, rot); }
    void renorm() { const float m = s.r * s.r + s.i * s.i; const float k = 1.5f - 0.5f * m; s.r *= k; s.i *= k; }
    float sinv() const { return s.i; }
    float cosv() const { return s.r; }
};

struct Reverb   // 4-line FDN, Householder mix, damped
{
    Delay d[4]; float lp[4] = { 0, 0, 0, 0 }; int len[4] = { 0, 0, 0, 0 };
    float fb = 0.8f, damp = 0.35f;
    void alloc(float sr)
    {
        const int base[4] = { 1687, 2053, 2389, 2903 };
        for (int i = 0; i < 4; ++i) { len[i] = (int)(base[i] * sr / 48000.0f); d[i].alloc(len[i] + 8); }
    }
    void reset() { for (auto& x : d) x.reset(); for (float& v : lp) v = 0; }
    inline void tick(float inL, float inR, float& oL, float& oR)
    {
        float y[4];
        for (int i = 0; i < 4; ++i) { y[i] = d[i].read((float)len[i]); lp[i] += (y[i] - lp[i]) * (1.0f - damp); y[i] = lp[i]; }
        const float s = 0.5f * (y[0] + y[1] + y[2] + y[3]);
        d[0].push((y[0] - s) * fb + inL); d[1].push((y[1] - s) * fb + inR);
        d[2].push((y[2] - s) * fb + inL * 0.7f); d[3].push((y[3] - s) * fb - inR * 0.7f);
        oL = y[0] + 0.6f * y[2]; oR = y[1] + 0.6f * y[3];
    }
};

// ------------------------------------------------------------------ controls from the plugin
struct Controls
{
    int engine = 0, voice = 0;
    float mod = 0.5f, ctrl = 0.5f;       // 0..1, 0.5 = the voice as designed
    float sensDb = 0, gateDb = -66, focus = 0.7f;
    float attackScale = 1, releaseScale = 1;
    float tone = 0, bright = 0;          // -1..1
    int octave = 0;                      // -1, 0, +1
    float reverb = 0.15f, width = 0.5f;  // 0..1
    bool latch = false;
};

// what the knobs turn the voice into (worked out once per block)
struct Eff
{
    float shape, attackMs, releaseMs, percMs, longMs, cutoff, reso, envAmt, drive, modRate, modDepth, formant, crush;
    int mod;
};

class Engine
{
public:
    std::atomic<float> meters[kMeterBins + 1];   // band levels (0..1) + input level, read by the plugin

    Engine() { for (auto& m : meters) m.store(0.0f); }

    void prepare(double sampleRate)
    {
        sr_ = (float)sampleRate; fc_ = sr_ / (float)kSub;
        for (int k = 0; k < kBands; ++k)
        {
            Band& b = bands_[k];
            b.freq = 73.416f * std::pow(2.0f, (float)k / 10.0f);
            const float bw = std::fmax(9.0f, b.freq * 0.11f);           // per stage, Hz
            const float r = std::exp(-kPi * bw / sr_);
            const float w = kTwoPi * b.freq / sr_;
            b.pole = { r * std::cos(w), r * std::sin(w) };
            b.gain = 1.0f - r;
        }
        dl1_.alloc((int)(0.05f * sr_) + 16);
        dl2_.alloc((int)(0.01f * sr_) + 16);
        rev_.alloc(sr_);
        hpA_ = std::exp(-kTwoPi * 50.0f / sr_);
        tiltA_ = std::exp(-kTwoPi * 700.0f / sr_);
        limRel_ = 1.0f - std::exp(-1.0f / (0.12f * sr_));
        reset();
        curEngine_ = curVoice_ = -1;
    }

    void reset()
    {
        for (auto& b : bands_) b.clear();
        hpX_ = hpY_ = 0; f1_.reset(); f2_.reset(); fm1_.reset(); fm2_.reset(); fm3_.reset(); xov_.reset(); brf_.reset();
        dl1_.reset(); dl2_.reset(); rev_.reset();
        for (int i = 0; i < 12; ++i) { ap_[0][i] = ap_[1][i] = 0; }
        phFbL_ = phFbR_ = 0; tilt_ = 0; crushHold_ = 0; crushCnt_ = 0;
        gFast_ = gSlow_ = gSus_ = fenv_ = clickEnv_ = 0; gCool_ = 0; gateGain_ = 0;
        hornRate_ = drumRate_ = 0.8f; trillStep_ = 0; trillCnt_ = 0;
        for (float& g : trillGate_) g = 1.0f;
        xfade_ = 0.0f; limG_ = 1.0f; lfoA_.setPhase(0); lfoB_.setPhase(1.6f); lfoC_.setPhase(0.7f); hornL_.setPhase(0); drumL_.setPhase(2.0f);
        for (auto& m : meters) m.store(0.0f);
    }

    // in: mono guitar (already summed). out: stereo wet signal. n any length.
    void process(const float* in, float* outL, float* outR, int n, const Controls& c)
    {
        int done = 0;
        while (done < n)
        {
            const int m = std::min(kSub - subPos_, n - done);
            for (int i = 0; i < m; ++i) inBuf_[subPos_ + i] = in[done + i];
            for (int i = 0; i < m; ++i) { outL[done + i] = outBufL_[subPos_ + i]; outR[done + i] = outBufR_[subPos_ + i]; }
            subPos_ += m; done += m;
            if (subPos_ == kSub) { runSub(c); subPos_ = 0; }
        }
    }

    int latencySamples() const { return kSub; }

    // ---- the knob mapping (also used by the plugin to print MOD / CTRL values) ----
    static Eff effective(const Voice& v, const Controls& c)
    {
        Eff e;
        e.shape = clampf(v.shape + c.bright, -1.0f, 1.0f);
        e.attackMs = v.attackMs * c.attackScale; e.releaseMs = v.releaseMs * c.releaseScale;
        e.percMs = v.percMs; e.longMs = v.longMs;
        e.cutoff = v.cutoff; e.reso = v.reso; e.envAmt = v.envAmt; e.drive = v.drive;
        e.mod = v.mod; e.modRate = v.modRate; e.modDepth = v.modDepth; e.formant = v.formant; e.crush = v.crush;
        const float km = clampf(c.mod, 0, 1), kc = clampf(c.ctrl, 0, 1);
        const float bm = (km - 0.5f) * 2.0f, bc = (kc - 0.5f) * 2.0f;
        switch (c.engine)
        {
            case kTonewheel:
                if (e.mod == kModRotary) e.modRate = 0.4f * std::pow(2.0f, km * 4.1f);       // 0.4 .. 7 Hz
                else e.modDepth = clampf(e.modDepth * 2.0f * km, 0, 1);
                e.drive = clampf(e.drive + bc * 0.6f, 0, 1);
                break;
            case kCombo:
                e.modDepth = clampf(e.modDepth * 2.0f * km, 0, 1);
                e.shape = clampf(e.shape + bc * 0.6f * (e.shape < 0 ? -1.0f : 1.0f), -1, 1);
                e.cutoff *= std::pow(2.0f, bc * 1.5f);
                break;
            case kTape:
            case kEnsemble:
                e.modDepth = clampf(e.modDepth * 2.0f * km, 0, 1);
                e.attackMs *= std::pow(4.0f, bc);
                break;
            case kKeys:
                e.modDepth = clampf(e.modDepth * 2.0f * km, 0, 1);
                e.percMs *= std::pow(3.0f, bc); e.longMs *= std::pow(3.0f, bc);
                break;
            case kSynth:
                e.envAmt = clampf(e.envAmt + bm * 2.5f, -1.0f, 5.0f);
                e.cutoff *= std::pow(4.0f, bc);
                break;
            case kBass:
                e.drive = clampf(e.drive + bm * 0.7f, 0, 1);
                e.cutoff *= std::pow(3.0f, bc);
                break;
            case kPixel:
                e.modRate *= std::pow(2.0f, bm * 1.5f);
                e.crush = clampf(e.crush + bc * 0.7f, 0, 1);
                break;
            default: break;
        }
        e.cutoff = clampf(e.cutoff, 60.0f, 18000.0f);
        return e;
    }

private:
    struct Band
    {
        C pole{ 0, 0 }; float gain = 0, freq = 100;
        C y1{ 0, 0 }, y2{ 0, 0 }, zp{ 1, 0 };
        C osc[kMaxPartials];
        float cur[3] = { 0, 0, 0 }, step[3] = { 0, 0, 0 };
        float sus = 0, slow = 0, peak = 0, pS = 0, pL = 0; int cool = 0;
        bool active = false;
        int hm[kMaxPartials];
        void clear()
        {
            y1 = y2 = { 0, 0 }; zp = { 1, 0 };
            for (auto& o : osc) o = { 1, 0 };
            for (int i = 0; i < 3; ++i) cur[i] = step[i] = 0;
            sus = slow = peak = pS = pL = 0; cool = 0; active = false;
        }
    };

    // ------------------------------------------------------------ voice set-up
    void applyVoice(const Controls& c)
    {
        curEngine_ = c.engine; curVoice_ = c.voice; curOct_ = c.octave;
        const Voice& v = voice(c.engine, c.voice);
        np_ = v.np; maxPow_ = 0; maxLock_ = 0; needH_ = needQ_ = needE_ = false;
        float sum2 = 0;
        for (int j = 0; j < np_; ++j)
        {
            float r = v.p[j].ratio * (c.octave < 0 ? 0.5f : (c.octave > 0 ? 2.0f : 1.0f));
            int e8 = (int)std::lround(r * 8.0f);
            if (e8 < 1) e8 = 1; if (e8 > 96) e8 = 96;
            pn_[j] = e8; pa_[j] = v.p[j].amp; penv_[j] = v.p[j].env;
            lock_[j] = (e8 % 8) == 0;
            if (lock_[j]) maxLock_ = std::max(maxLock_, e8 / 8);
            else
            {
                maxPow_ = std::max(maxPow_, e8 >> 3);
                if ((e8 >> 2) & 1) needH_ = true;
                if ((e8 >> 1) & 1) { needH_ = true; needQ_ = true; }
                if (e8 & 1) { needH_ = needQ_ = needE_ = true; }
            }
            sum2 += pa_[j] * pa_[j];
        }
        normGain_ = (sum2 > 0 ? 1.0f / std::sqrt(sum2) : 1.0f) * 1.6f * v.gain * voiceCal(c.engine, c.voice);
        for (auto& b : bands_)
        {
            for (int j = 0; j < np_; ++j)
            {
                const float f = b.freq * (float)pn_[j] / 8.0f;
                b.hm[j] = (int)std::floor(sr_ * 0.42f / std::fmax(f, 1.0f));
            }
            for (auto& o : b.osc) o = { 1, 0 };
        }
        // fixed formant filters for this voice
        static const float F[5][3] = { { 0, 0, 0 }, { 800, 1150, 2900 }, { 450, 800, 2830 }, { 300, 2300, 3000 }, { 325, 700, 2530 } };
        const int vw = clampi(v.vowel, 0, 4);
        if (vw > 0) { fm1_.setK(F[vw][0], 0.18f, sr_); fm2_.setK(F[vw][1], 0.12f, sr_); fm3_.setK(F[vw][2], 0.1f, sr_); }
        brf_.setK(2600.0f, 1.0f, sr_);
        trillStep_ = 0; trillCnt_ = 0;
        for (int j = 0; j < kMaxPartials; ++j) trillGate_[j] = (v.mod == kModTrill) ? (j == 0 ? 1.0f : 0.0f) : 1.0f;
    }
    static int clampi(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }

    // ------------------------------------------------------------ one 16-sample sub-block
    void runSub(const Controls& c)
    {
        // voice changes crossfade through silence (15 ms)
        const bool want = (c.engine != curEngine_ || c.voice != curVoice_ || c.octave != curOct_);
        if (want && xfade_ <= 0.0f) { applyVoice(c); }
        const float xfTarget = want ? 0.0f : 1.0f;
        const float xfStep = (float)kSub / (0.015f * sr_);

        const Voice& v = voice(curEngine_ < 0 ? 0 : curEngine_, curVoice_ < 0 ? 0 : curVoice_);
        const Eff e = effective(v, c);

        // ---- input conditioning: high-pass, sensitivity
        const float sens = std::pow(10.0f, c.sensDb * 0.05f);
        float x[kSub]; float pk = 0;
        for (int i = 0; i < kSub; ++i)
        {
            const float s = inBuf_[i] * sens;
            hpY_ = hpA_ * (hpY_ + s - hpX_); hpX_ = s;      // one-pole DC/rumble high-pass
            x[i] = hpY_; pk = std::fmax(pk, std::fabs(hpY_));
        }

        // ---- global envelopes (gate, pick onset for filter / click, breath level)
        gFast_ = pk > gFast_ ? pk : gFast_ + (pk - gFast_) * coefMs(30.0f, fc_);
        gSlow_ += (pk - gSlow_) * coefMs(140.0f, fc_);
        gSus_ += (gFast_ - gSus_) * coefMs(60.0f, fc_);
        const float gateLin = std::pow(10.0f, c.gateDb * 0.05f);
        const float gateT = gFast_ > gateLin ? 1.0f : 0.0f;
        gateGain_ += (gateT - gateGain_) * (gateT > gateGain_ ? 0.6f : coefMs(40.0f, fc_));
        if (gCool_ > 0) --gCool_;
        if (gCool_ == 0 && gFast_ > 1.7f * gSlow_ + 0.004f && gFast_ > gateLin)
        { fenv_ = 1.0f; clickEnv_ = std::fmin(1.0f, gFast_ * 4.0f); gCool_ = (int)(0.06f * fc_); }
        if (fenv_ < 1e-6f) fenv_ = 0; if (clickEnv_ < 1e-6f) clickEnv_ = 0;
        fenv_ *= std::exp(-1.0f / (std::fmax(0.05f, e.percMs * 0.0012f + 0.18f) * fc_));
        meters[kMeterBins].store(clampf((20.0f * std::log10(gFast_ + 1e-6f) + 60.0f) / 60.0f, 0, 1), std::memory_order_relaxed);

        // ---- trill (chiptune arp) gates for this sub-block
        float tg[kMaxPartials];
        if (e.mod == kModTrill && np_ > 0)
        {
            trillCnt_ += kSub;
            const int period = std::max(kSub, (int)(sr_ / clampf(e.modRate, 1.0f, 40.0f)));
            if (trillCnt_ >= period) { trillCnt_ -= period; trillStep_ = (trillStep_ + 1) % np_; }
            for (int j = 0; j < np_; ++j)
            {
                const float t = (j == trillStep_) ? 1.0f : 0.0f;
                trillGate_[j] += (t - trillGate_[j]) * 0.5f;
                if (trillGate_[j] < 1e-5f) trillGate_[j] = 0.0f;
                tg[j] = trillGate_[j];
            }
        }
        else for (int j = 0; j < kMaxPartials; ++j) tg[j] = 1.0f;

        // ---- bands: analysis + synthesis
        float wet[kSub]; for (float& w : wet) w = 0;
        const float shape = e.shape;
        const float shapeNorm = 1.0f / (1.0f + 0.55f * std::fabs(shape));
        float pa[kMaxPartials]; for (int j = 0; j < np_; ++j) pa[j] = pa_[j] * tg[j] * shapeNorm;
        float amps[kBands];

        for (int k = 0; k < kBands; ++k)
        {
            Band& b = bands_[k];
            const C p = b.pole; const float g = b.gain;
            C y1 = b.y1, y2 = b.y2;
            if (!b.active)
            {
                for (int i = 0; i < kSub; ++i)
                {
                    const float xi = x[i] * g;
                    y1 = { xi + p.r * y1.r - p.i * y1.i, p.r * y1.i + p.i * y1.r };
                    y2 = { g * y1.r + p.r * y2.r - p.i * y2.i, g * y1.i + p.r * y2.i + p.i * y2.r };
                }
            }
            else
            {
                C zp = b.zp;
                float a0 = b.cur[0], a1 = b.cur[1], a2 = b.cur[2];
                const float s0 = b.step[0], s1 = b.step[1], s2 = b.step[2];
                for (int i = 0; i < kSub; ++i)
                {
                    const float xi = x[i] * g;
                    y1 = { xi + p.r * y1.r - p.i * y1.i, p.r * y1.i + p.i * y1.r };
                    y2 = { g * y1.r + p.r * y2.r - p.i * y2.i, g * y1.i + p.r * y2.i + p.i * y2.r };
                    a0 += s0; a1 += s1; a2 += s2;
                    const C z = cnorm(y2);
                    const C u = cmulc(z, zp); zp = z;
                    C h{ 1, 0 }, q{ 1, 0 }, ee{ 1, 0 };
                    if (needH_) h = halfRot(u);
                    if (needQ_) q = halfRot(h);
                    if (needE_) ee = halfRot(q);
                    C up[13]; up[0] = { 1, 0 }; up[1] = u;
                    for (int t = 2; t <= maxPow_; ++t) up[t] = cmul(up[t - 1], u);
                    C zl[13]; zl[0] = { 1, 0 }; zl[1] = z;
                    for (int t = 2; t <= maxLock_; ++t) zl[t] = cmul(zl[t - 1], z);
                    float acc = 0;
                    for (int j = 0; j < np_; ++j)
                    {
                        const int n8 = pn_[j];
                        C o;
                        if (lock_[j]) o = zl[n8 >> 3];
                        else
                        {
                            C r = up[n8 >> 3];
                            if ((n8 >> 2) & 1) r = cmul(r, h);
                            if ((n8 >> 1) & 1) r = cmul(r, q);
                            if (n8 & 1) r = cmul(r, ee);
                            o = b.osc[j] = cmul(b.osc[j], r);
                        }
                        const float amp = (penv_[j] == kSus ? a0 : (penv_[j] == kPerc ? a1 : a2)) * pa[j];
                        if (amp != 0.0f) acc += amp * wave(o, b.hm[j], shape);
                    }
                    wet[i] += acc;
                }
                b.zp = zp;
                b.cur[0] = a0; b.cur[1] = a1; b.cur[2] = a2;
                for (auto& o : b.osc) { const float mm = o.r * o.r + o.i * o.i; const float kk = 1.5f - 0.5f * mm; o.r *= kk; o.i *= kk; }
            }
            b.y1 = y1; b.y2 = y2;
            amps[k] = 2.0f * std::sqrt(y2.r * y2.r + y2.i * y2.i);
        }

        // ---- band control: peak picking, focus, gate, envelopes
        const float atkC = coefMs(std::fmax(1.0f, e.attackMs), fc_);
        const float relC = c.latch ? 0.0f : coefMs(std::fmax(5.0f, e.releaseMs), fc_);
        const float slowC = coefMs(90.0f, fc_);
        const float decS = std::exp(-1.0f / (std::fmax(0.01f, e.percMs * 0.001f) * fc_));
        const float decL = std::exp(-1.0f / (std::fmax(0.01f, e.longMs * 0.001f) * fc_));
        const float dampC = c.latch ? 1.0f : std::exp(-1.0f / (0.07f * fc_));
        const int coolN = (int)(0.05f * fc_);
        const float invSub = 1.0f / (float)kSub;
        float binAcc[kMeterBins]; for (float& m : binAcc) m = 0;
        for (int k = 0; k < kBands; ++k)
        {
            Band& b = bands_[k];
            const float a = amps[k];
            const float lo = k > 0 ? amps[k - 1] : 0.0f, hi = k < kBands - 1 ? amps[k + 1] : 0.0f;
            const float mx = std::fmax(a, std::fmax(lo, hi));
            float w = mx > 1e-9f ? a / mx : 0.0f; w *= w; w *= w;
            // Focus: a band sitting on the 2nd..8th harmonic of a band below it is (mostly) a
            // string harmonic, not a note: turn it down so the voice is built on the fundamentals.
            for (int h = 0; h < 7; ++h)
            {
                const int j = k - kHarmOff[h];
                if (j < 0) break;
                const float lo2 = std::fmax(amps[j], std::fmax(j > 0 ? amps[j - 1] : 0.0f, j < kBands - 1 ? amps[j + 1] : 0.0f));
                w *= 1.0f - c.focus * clampf(lo2 * kHarmW[h] / (a + 1e-9f) - 0.15f, 0.0f, 1.0f);
            }
            const float d = a * w * gateGain_;

            b.sus += (d - b.sus) * (d > b.sus ? atkC : relC);
            b.slow += (d - b.slow) * slowC;
            if (b.cool > 0) { --b.cool; if (d > b.peak) b.peak = d; }
            else if (d > 1.6f * b.slow + 0.0015f) { b.peak = d; b.pS = b.pL = 1.0f; b.cool = coolN; }
            b.pS *= decS; b.pL *= decL;
            if (d < 0.12f * b.peak) { b.pS *= dampC; b.pL *= dampC; }
            if (b.pS < 1e-6f) b.pS = 0; if (b.pL < 1e-6f) b.pL = 0; if (b.sus < 1e-9f) b.sus = 0; if (b.slow < 1e-9f) b.slow = 0;
            const float t0 = b.sus, t1 = b.peak * b.pS, t2 = b.peak * b.pL;
            const bool on = (t0 > 2e-5f || t1 > 2e-5f || t2 > 2e-5f || b.cur[0] > 2e-5f || b.cur[1] > 2e-5f || b.cur[2] > 2e-5f);
            if (on && !b.active) { b.zp = cnorm(b.y2); for (auto& o : b.osc) o = b.zp; }
            if (!on && b.active) { b.cur[0] = b.cur[1] = b.cur[2] = 0; }
            b.active = on;
            b.step[0] = (t0 - b.cur[0]) * invSub; b.step[1] = (t1 - b.cur[1]) * invSub; b.step[2] = (t2 - b.cur[2]) * invSub;
            binAcc[k * kMeterBins / kBands] = std::fmax(binAcc[k * kMeterBins / kBands], std::fmax(t0, std::fmax(t1, t2)));
        }
        for (int m = 0; m < kMeterBins; ++m)
            meters[m].store(clampf((20.0f * std::log10(binAcc[m] + 1e-6f) + 54.0f) / 48.0f, 0, 1), std::memory_order_relaxed);

        // ---- post chain coefficient updates (once per sub-block)
        const float lfoMod = (e.mod == kModFiltLfo) ? lfoA_.sinv() * e.modDepth * 2.5f : 0.0f;
        const float fcut = clampf(e.cutoff * std::pow(2.0f, e.envAmt * fenv_ + lfoMod), 40.0f, sr_ * 0.45f);
        const bool useFilter = (fcut < 16000.0f) || e.reso > 0.01f;
        if (useFilter) { f1_.setK(fcut, 1.414f, sr_); f2_.set(fcut, e.reso * 0.92f, sr_); }
        const float drivePre = 1.0f + e.drive * 10.0f, drivePost = 1.0f / std::sqrt(drivePre);
        const float crushDiv = 1.0f + std::floor(e.crush * e.crush * 14.0f);
        const float crushQ = std::pow(2.0f, 15.0f - e.crush * 11.0f);
        const float tilt = c.tone;
        const float revAmt = c.reverb;
        rev_.damp = 0.3f; rev_.fb = 0.82f;
        const float width = c.width;
        const float clickDec = std::exp(-1.0f / (0.004f * sr_));
        const float mdepth = e.modDepth;
        setModRates(e);

        for (int i = 0; i < kSub; ++i)
        {
            xfade_ += (xfTarget > xfade_) ? std::fmin(xfStep / kSub, xfTarget - xfade_) : -std::fmin(xfStep / kSub, xfade_ - xfTarget);
            float s = wet[i] * normGain_ * xfade_;
            // pick click and breath noise
            if (v.click > 0 && clickEnv_ > 1e-4f) { s += noise() * clickEnv_ * v.click * 0.25f; }
            clickEnv_ *= clickDec;
            if (v.breath > 0) { float lp, bp; brf_.tick(noise(), lp, bp); s += bp * v.breath * gSus_ * 0.9f * xfade_; }
            if (e.drive > 0.001f) s = ftanh(s * drivePre) * drivePost;
            if (useFilter) { float lp, bp; f1_.tick(s, lp, bp); f2_.tick(lp, lp, bp); s = lp; }
            if (e.formant > 0.001f)
            {
                float l1, b1, l2, b2, l3, b3;
                fm1_.tick(s, l1, b1); fm2_.tick(s, l2, b2); fm3_.tick(s, l3, b3);
                s = s * (1.0f - e.formant) + e.formant * 2.2f * (b1 + 0.7f * b2 + 0.35f * b3);
            }
            if (e.crush > 0.001f)
            {
                if (++crushCnt_ >= (int)crushDiv) { crushCnt_ = 0; crushHold_ = std::round(s * crushQ) / crushQ; }
                s = crushHold_;
            }
            tilt_ += (s - tilt_) * (1.0f - tiltA_);
            s = tilt_ * (1.0f - 0.5f * tilt) + (s - tilt_) * (1.0f + tilt);

            float L, R;
            modulate(s, e.mod, mdepth, width, L, R);
            if (revAmt > 0.001f)
            {
                float rl, rr; rev_.tick(L * revAmt * 0.35f, R * revAmt * 0.35f, rl, rr);
                L = L * (1.0f - 0.25f * revAmt) + rl; R = R * (1.0f - 0.25f * revAmt) + rr;
            }
            // wet peak limiter: instant attack, 120 ms release, ceiling 0.89 (-1 dBFS), soft knee above
            const float pkLR = std::fmax(std::fabs(L), std::fabs(R));
            const float need = pkLR > 0.89f ? 0.89f / pkLR : 1.0f;
            limG_ = need < limG_ ? need : limG_ + (need - limG_) * limRel_;
            L *= limG_; R *= limG_;
            outBufL_[i] = L; outBufR_[i] = R;
        }
        lfoA_.renorm(); lfoB_.renorm(); lfoC_.renorm(); hornL_.renorm(); drumL_.renorm();
    }

    static inline float wave(C o, int hm, float s)
    {
        const float x = o.r, y = o.i;
        float out = y;
        if (s > 0.001f)
        {
            if (hm >= 2)
            {
                const float s2 = 2.0f * x * y; float add = 0.5f * s2;
                if (hm >= 3) { add += 0.3333f * y * (3.0f - 4.0f * y * y); if (hm >= 4) add += 0.25f * 2.0f * s2 * (x * x - y * y); }
                out += s * add;
            }
        }
        else if (s < -0.001f)
        {
            if (hm >= 3)
            {
                const float y2 = y * y; float add = 0.3333f * y * (3.0f - 4.0f * y2);
                if (hm >= 5) add += 0.2f * y * (16.0f * y2 * y2 - 20.0f * y2 + 5.0f);
                out -= s * add;
            }
        }
        return out;
    }

    // ------------------------------------------------------------ modulation section
    void setModRates(const Eff& e)
    {
        switch (e.mod)
        {
            case kModRotary:
            {
                const float tgt = e.modRate;
                hornRate_ += (tgt - hornRate_) * coefMs(700.0f, fc_);
                drumRate_ += (tgt * 0.85f - drumRate_) * coefMs(2500.0f, fc_);
                hornL_.setRate(hornRate_, sr_); drumL_.setRate(drumRate_, sr_);
                break;
            }
            case kModWow: lfoA_.setRate(e.modRate, sr_); lfoB_.setRate(7.3f, sr_); lfoC_.setRate(0.13f, sr_); break;
            case kModEns: lfoA_.setRate(e.modRate, sr_); lfoB_.setRate(6.1f, sr_); break;
            default: lfoA_.setRate(e.modRate, sr_); break;
        }
    }

    inline void modulate(float s, int mod, float depth, float width, float& L, float& R)
    {
        const float ms = sr_ * 0.001f;
        switch (mod)
        {
            case kModVibCho:
            {
                dl1_.push(s); lfoA_.step();
                const float dL = dl1_.read(ms * (1.4f + 0.9f * depth * lfoA_.sinv()));
                const float dR = dl1_.read(ms * (1.4f + 0.9f * depth * (lfoA_.sinv() * (1.0f - width) - lfoA_.cosv() * width)));
                L = 0.5f * s + 0.6f * dL; R = 0.5f * s + 0.6f * dR; return;
            }
            case kModRotary:
            {
                float lp, bp; xov_.tick(s, lp, bp);                    // 800 Hz crossover
                const float horn = s - lp;
                dl2_.push(horn); hornL_.step(); drumL_.step();
                const float hs = hornL_.sinv(), hc = hornL_.cosv(), ds = drumL_.sinv();
                const float hd = dl2_.read(ms * (1.0f + 0.55f * depth * hs));
                const float am = 1.0f - 0.32f * depth * (0.5f + 0.5f * hc);
                const float pw = 0.42f * width;
                L = lp * (1.0f - 0.18f * depth * (0.5f + 0.5f * ds)) + hd * am * (0.62f + pw * hs);
                R = lp * (1.0f - 0.18f * depth * (0.5f - 0.5f * ds)) + hd * am * (0.62f - pw * hs);
                return;
            }
            case kModTrem:
            {
                lfoA_.step();
                const float sL = lfoA_.sinv();
                const float sR = sL * (1.0f - 2.0f * width);            // width 1 = full autopan
                L = s * (1.0f - depth * (0.5f + 0.5f * sL)); R = s * (1.0f - depth * (0.5f + 0.5f * sR)); return;
            }
            case kModWow:
            {
                dl1_.push(s); lfoA_.step(); lfoB_.step(); lfoC_.step();
                const float d = ms * (6.0f + depth * (1.7f * lfoA_.sinv() + 0.12f * lfoB_.sinv() + 0.8f * lfoC_.sinv()));
                const float y = dl1_.read(d);
                L = y; R = dl1_.read(d + ms * 0.35f * width); return;
            }
            case kModEns:
            {
                dl1_.push(s); lfoA_.step(); lfoB_.step();
                const float a = lfoA_.sinv(), ac = lfoA_.cosv(), b = lfoB_.sinv(), bc = lfoB_.cosv();
                // three taps 120 degrees apart: sin(x + 120) = -0.5 sin + 0.866 cos
                const float s1 = a, s2 = -0.5f * a + 0.866f * ac, s3 = -0.5f * a - 0.866f * ac;
                const float f1 = b, f2 = -0.5f * b + 0.866f * bc, f3 = -0.5f * b - 0.866f * bc;
                const float t1 = dl1_.read(ms * (7.0f + depth * (2.2f * s1 + 0.25f * f1)));
                const float t2 = dl1_.read(ms * (7.0f + depth * (2.2f * s2 + 0.25f * f2)));
                const float t3 = dl1_.read(ms * (7.0f + depth * (2.2f * s3 + 0.25f * f3)));
                const float m = 0.45f * (t1 + t2 + t3) * 0.6667f;
                L = 0.3f * s + (1.0f - width) * m + width * 0.55f * (t1 + 0.6f * t2);
                R = 0.3f * s + (1.0f - width) * m + width * 0.55f * (t3 + 0.6f * t2);
                return;
            }
            case kModChorus:
            {
                dl1_.push(s); lfoA_.step();
                const float tL = dl1_.read(ms * (11.0f + 4.0f * depth * lfoA_.sinv()));
                const float tR = dl1_.read(ms * (11.0f + 4.0f * depth * lfoA_.cosv()));
                const float mm = 0.5f * (tL + tR);
                L = 0.65f * s + 0.55f * (mm + (tL - mm) * width * 2.0f) * 0.8f;
                R = 0.65f * s + 0.55f * (mm + (tR - mm) * width * 2.0f) * 0.8f;
                return;
            }
            case kModPhaser:
            {
                lfoA_.step();
                L = phaser(s, 0, lfoA_.sinv(), depth, phFbL_);
                R = phaser(s, 1, lfoA_.sinv() * (1.0f - width) + lfoA_.cosv() * width, depth, phFbR_);
                return;
            }
            case kModFiltLfo:
            case kModTrill:
            case kModNone:
            default:
                if (mod == kModFiltLfo) lfoA_.step();
                L = R = s; return;
        }
    }

    inline float phaser(float s, int ch, float lfo, float depth, float& fb)
    {
        // sweep 220 Hz .. 2.2 kHz (approx exp via quadratic in lfo)
        const float t = 0.5f + 0.5f * lfo * depth;
        const float f = 220.0f * (1.0f + t * (2.0f + t * 7.0f));
        const float w = kPi * f / sr_;
        const float a = (1.0f - w) / (1.0f + w);                    // first-order all-pass coefficient (approx tan)
        float y = s + fb * 0.45f;
        for (int st = 0; st < 6; ++st)
        {
            float& z = ap_[ch][st];
            const float o = -a * y + z; z = y + a * o; y = o;
        }
        fb = y;
        return 0.5f * (s + y);
    }

    inline float noise()
    {
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        return (float)(int32_t)rng_ * (1.0f / 2147483648.0f);
    }

    // ------------------------------------------------------------ state
    float sr_ = 48000, fc_ = 3000;
    Band bands_[kBands];
    int curEngine_ = -1, curVoice_ = -1, curOct_ = 0;
    int np_ = 0, maxPow_ = 0, maxLock_ = 0;
    bool needH_ = false, needQ_ = false, needE_ = false;
    int pn_[kMaxPartials] = { 8, 8, 8, 8, 8, 8 };
    float pa_[kMaxPartials] = { 0, 0, 0, 0, 0, 0 };
    int penv_[kMaxPartials] = { 0, 0, 0, 0, 0, 0 };
    bool lock_[kMaxPartials] = { true, true, true, true, true, true };
    float normGain_ = 1;

    float inBuf_[kSub] = {}, outBufL_[kSub] = {}, outBufR_[kSub] = {};
    int subPos_ = 0;
    float hpA_ = 0.99f, hpX_ = 0, hpY_ = 0, tiltA_ = 0.9f, tilt_ = 0;
    float gFast_ = 0, gSlow_ = 0, gSus_ = 0, fenv_ = 0, clickEnv_ = 0, gateGain_ = 0; int gCool_ = 0;
    float xfade_ = 0, limG_ = 1.0f, limRel_ = 0.0002f;
    int trillStep_ = 0, trillCnt_ = 0; float trillGate_[kMaxPartials] = { 1, 1, 1, 1, 1, 1 };
    float crushHold_ = 0; int crushCnt_ = 0;
    Svf f1_, f2_, fm1_, fm2_, fm3_, xov_, brf_;
    Delay dl1_, dl2_;
    Reverb rev_;
    Lfo lfoA_, lfoB_, lfoC_, hornL_, drumL_;
    float hornRate_ = 0.8f, drumRate_ = 0.7f;
    float ap_[2][12] = {};
    float phFbL_ = 0, phFbR_ = 0;
    uint32_t rng_ = 0x9E3779B9u;

public:
    void initCrossover() { xov_.setK(800.0f, 1.414f, sr_); }
};

} // namespace s9
