// oct_engine.h - Shriekz: octave-up fuzz, three circuits, modelled stage by stage.
//
// SPDX-License-Identifier: MIT
//
// Signal flow, per channel (volts in the modelled circuit; 1.0 full scale = kVin volts):
//
//   in -> STEADY (compression ahead of the gain)
//      -> [4x up] -> FOCUS low-pass (two poles)
//      -> SCRIPT: PNP gain stage -> BOOST stage -> FOCUS pole -> transformer (low-frequency loss + core saturation,
//                 leakage roll-off) -> two unequal halves -> two germanium diodes into one load (full-wave)
//         RINGER: small gain stage -> transistor phase splitter -> two silicon diodes
//         VELVET: high-gain fuzz -> splitter -> two germanium diodes -> a second clipper
//         (OCTAVE off lifts one diode: half-wave, the fundamental comes back)
//      -> OCTAVE 2: two square-law doublings of the input, riding the fuzz's level -> [4x down]
//      -> TONE, SCOOP, DC blocker, VOLUME -> LOW KEEP + BLEND (dry, through the same resamplers) -> GATE -> LEVEL
//
// The diode pair is read from tables solved once at load (no transcendental functions per sample).
// Nothing here allocates.

#pragma once

#include "oct_params.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace sk {

constexpr float kVin = 0.40f;              // volts at the pedal's input for a full-scale sample
constexpr float kPiF = 3.14159265358979f;
constexpr int kChunk = 32;                 // control rate, samples
constexpr int kTab = 4096;
constexpr float kUmax = 6.f;               // volts: range of the diode tables

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float sat(float v, float lim) { const float u = v / lim; return v / std::sqrt(1.f + u * u); }

// ----- a soft clipper, v / sqrt(1 + (v/lim)^2), with its own anti-aliasing (the mean between two samples) -------
struct SoftClip
{
    float x = 0.f, r = 1.f;                  // last input and its root
    float run(float v, float up, float down)
    {
        const float l = v > 0.f ? up : down, u = v / l, s = std::sqrt(1.f + u * u);
        float out;
        if (v * x > 0.f) out = (v + x) / (s + r);                                   // same side: exact
        else
        {
            const float d = v - x;
            const float f1 = v * v / (s + 1.f), f0 = x * x / (r + 1.f);
            out = std::fabs(d) > 0.01f ? (f1 - f0) / d : 0.5f * (v + x);
        }
        x = v; r = s;
        return out;
    }
};

// ----- one diode feeding a load resistor: output voltage against source voltage ---------------------------------
struct DiodeTable
{
    float y[kTab], F[kTab];                  // the curve and its antiderivative
    // i = is (exp((u - i r) / nvt) - 1); out = i * load
    void build(double is, double nvt, double load, double series)
    {
        const double r = load + series;
        for (int k = 0; k < kTab; ++k)
        {
            const double u = -kUmax + 2.0 * kUmax * k / (kTab - 1);
            // solve for the diode voltage v: v + r is (exp(v/nvt) - 1) = u
            double v = u > 0 ? std::min(u, nvt * std::log1p(u / (r * is))) : u + r * is;
            for (int it = 0; it < 80; ++it)
            {
                const double ex = std::exp(v / nvt), f = v + r * is * (ex - 1.0) - u, df = 1.0 + r * is * ex / nvt;
                const double step = f / df;
                v -= step;
                if (std::fabs(step) < 1e-10) break;
            }
            y[k] = (float)(load * is * (std::exp(v / nvt) - 1.0));
        }
        double sum = 0;
        for (int k = 0; k < kTab; ++k)
        {
            F[k] = (float)sum;
            if (k + 1 < kTab) sum += 0.5 * (y[k] + y[k + 1]) * (2.0 * kUmax / (kTab - 1));
        }
    }
    float at(float u) const
    {
        float p = (u + kUmax) * ((kTab - 1) / (2.f * kUmax));
        p = p > 0.f ? (p < kTab - 1.001f ? p : kTab - 1.001f) : 0.f;       // NaN-proof
        const int i = (int)p;
        return y[i] + (p - (float)i) * (y[i + 1] - y[i]);
    }
    // antiderivative anti-aliasing: the mean of the curve between the last source voltage and this one
    float area(float u) const
    {
        float p = (u + kUmax) * ((kTab - 1) / (2.f * kUmax));
        p = p > 0.f ? (p < kTab - 1.001f ? p : kTab - 1.001f) : 0.f;
        const int i = (int)p;
        const float d = p - (float)i;
        return F[i] + (2.f * kUmax / (kTab - 1)) * d * (y[i] + 0.5f * d * (y[i + 1] - y[i]));
    }
    float adaa(float u, float& last, float& lastF) const
    {
        u = clampf(u, -kUmax + 0.01f, kUmax - 0.01f);
        const float f = area(u), du = u - last;
        const float out = std::fabs(du) > 0.02f ? (f - lastF) / du : at(0.5f * (u + last));
        last = u; lastF = f;
        return out;
    }
};
enum DiodeKind { kGe, kSi, kLed, kNumKinds };

// ----- half-band polyphase allpass pairs (elliptic design; the standard closed formulas) -------------------------
template <int N> struct HalfBandCoefs
{
    float c[N];
    void design(double tbw)
    {
        const double pi = 3.14159265358979323846;
        double k = std::tan((1.0 - 2.0 * tbw) * pi / 4.0);
        k *= k;
        const double kk = std::pow(1.0 - k * k, 0.25);
        const double e = 0.5 * (1.0 - kk) / (1.0 + kk), e4 = e * e * e * e;
        const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
        const int order = 2 * N + 1;
        for (int i = 0; i < N; ++i)
        {
            const int ci = i + 1;
            double num = 0.0, den = 0.0, sign = 1.0;
            for (int m = 0; m < 12; ++m) { num += sign * std::pow(q, m * (m + 1)) * std::sin((2 * m + 1) * ci * pi / order); sign = -sign; }
            sign = -1.0;
            for (int m = 1; m < 12; ++m) { den += sign * std::pow(q, m * m) * std::cos(2 * m * ci * pi / order); sign = -sign; }
            const double ww = num * std::pow(q, 0.25) / (den + 0.5);
            const double ww2 = ww * ww;
            const double x = std::sqrt((1.0 - ww2 * k) * (1.0 - ww2 / k)) / (1.0 + ww2);
            c[i] = (float)((1.0 - x) / (1.0 + x));
        }
    }
};

template <int N> struct HalfBand
{
    float x[N] = {}, y[N] = {};
    void reset() { std::memset(x, 0, sizeof x); std::memset(y, 0, sizeof y); }
    inline float run(const float* c, float in, int first)
    {
        for (int i = first; i < N; i += 2)
        {
            const float out = c[i] * (in - y[i]) + x[i];
            x[i] = in; y[i] = out; in = out;
        }
        return in;
    }
    void up(const float* c, float in, float& a, float& b) { a = run(c, in, 0); b = run(c, in, 1); }
    float down(const float* c, float a, float b) { return 0.5f * (run(c, b, 0) + run(c, a, 1)); }
};

constexpr int kN1 = 8, kN2 = 3;
struct Resampler
{
    HalfBand<kN1> u1, d1;
    HalfBand<kN2> u2, d2;
    void reset() { u1.reset(); d1.reset(); u2.reset(); d2.reset(); }
    void up4(const float* c1, const float* c2, float in, float* o)
    {
        float a, b;
        u1.up(c1, in, a, b);
        u2.up(c2, a, o[0], o[1]);
        u2.up(c2, b, o[2], o[3]);
    }
    float down4(const float* c1, const float* c2, const float* s)
    {
        const float a = d2.down(c2, s[0], s[1]);
        const float b = d2.down(c2, s[2], s[3]);
        return d1.down(c1, a, b);
    }
};

// ----- settings ---------------------------------------------------------------------------------------------------
struct Settings
{
    float level = 0.f;                       // dB
    float volume = 50.f, boost = 70.f;
    bool engage = true;
    float focus = 30.f;
    bool octave = true;
    int circuit = kScript;
    float balance = 80.f, tone = 50.f, blend = 0.f, oct2 = 0.f, steady = 25.f, lowKeep = 0.f, gate = 0.f;
    bool scoop = false;
    float howl = 0.f, starve = 0.f, cross = 0.f, finger = 0.f, loose = 0.f, whistle = 0.f;
    int diodes = 0;
    bool bend = false;
};

struct Rng
{
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed) {}
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(s >> 8) * (1.f / 16777216.f); }
};

struct Lp1 { float z = 0.f; float lp(float x, float a) { z += a * (x - z); return z; } float hp(float x, float a) { return x - lp(x, a); } };

// ----- the engine -----------------------------------------------------------------------------------------------
class Engine
{
public:
    Engine() : rng_(0x2b7e15u)
    {
        tab_[kGe].build(1.6e-6, 0.046, 22e3, 600.0);       // 1N34A-like: leaky, very soft knee
        tab_[kSi].build(2.5e-9, 0.0453, 47e3, 600.0);
        tab_[kLed].build(3.0e-18, 0.050, 22e3, 600.0);
        c1_.design(0.04);
        c2_.design(0.24);
        prepare(44100.f);
    }

    void prepare(float fs)
    {
        fs_ = fs > 8000.f ? fs : 44100.f;
        os_ = fs_ > 60000.f ? 2 : 4;
        fsOs_ = fs_ * (float)os_;
        envA_ = 1.f - std::exp(-1.f / (0.0006f * fs_));
        envR_ = 1.f - std::exp(-1.f / (0.090f * fs_));
        dcR_ = 1.f - 2.f * kPiF * 10.f / fs_;
        aLow_ = coef(190.f, fs_);
        aShelf_ = coef(1500.f, fs_);
        aIn_ = coef(30.f, fsOs_);
        aPre_ = coef(9000.f, fsOs_);
        aCpl_ = coef(70.f, fsOs_);
        aRingIn_ = coef(130.f, fsOs_);
        aRingHp_ = coef(45.f, fsOs_);
        aTx_ = coef(420.f, fsOs_);                        // the little transformer gives up its lows here
        aLeak_ = coef(6500.f, fsOs_);                     // and its highs here
        aOutHp_ = coef(110.f, fsOs_);
        aVelHp_ = coef(95.f, fsOs_);
        aVelLp_ = coef(6000.f, fsOs_);
        aVelOut_ = coef(5200.f, fsOs_);
        aOct_ = coef(120.f, fsOs_);
        aEnv_ = coef(18.f, fsOs_);
        aOctLp_ = coef(900.f, fsOs_);
        setScoop();
        reset();
    }

    void reset()
    {
        for (Channel& c : ch_) c.reset();
        first_ = true;
        env_ = 0.f; kind_ = -1; comp_ = 1.f; hum_ = 0.f; whis_ = 0.f; duck_ = 1.f; looseN_ = 0; lift_ = 0.f; liftT_ = 0.f; sag_ = 0.f; fbPos_ = 0;
        rng_ = Rng(0x2b7e15u);
    }

    void set(const Settings& s) { set_ = s; }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        int done = 0;
        while (done < n)
        {
            const int m = std::min(kChunk, n - done);
            chunk(inL + done, inR + done, outL + done, outR + done, m);
            done += m;
        }
    }

private:
    struct Smoothed
    {
        float volume, boost, focus, octave, balance, tone, blend, oct2, steady, lowKeep, gate, scoop, level;
        float howl, starve, cross, finger, loose, whistle;
    };
    struct Ramp
    {
        float v = 0.f, d = 0.f;
        void go(float from, float target, int m) { v = from; d = (target - from) / (float)m; }
        float next() { v += d; return v; }
    };
    struct Channel
    {
        Resampler wet, dry;
        Lp1 in, f1, f2, pre, cpl, f3, leak, outHp, ringIn, ringHp, velHp, velLp, velOut, oct, octDc;
        Lp1 tone, shelf, low1, low2, o1, o2, oct2;
        SoftClip s1, s2;
        float ua = 0.f, ub = 0.f, fa = 0.f, fb2 = 0.f;      // the rectifier's last inputs
        float im = 0.f, z1 = 0.f, z2 = 0.f, dcX = 0.f, dcY = 0.f;
        float fb[128] = {}, line[256] = {};
        int lp = 0;
        void reset()
        {
            wet.reset(); dry.reset();
            in = f1 = f2 = pre = cpl = f3 = leak = outHp = ringIn = ringHp = velHp = velLp = velOut = oct = octDc = Lp1{};
            tone = shelf = low1 = low2 = o1 = o2 = oct2 = Lp1{};
            s1 = s2 = SoftClip{};
            ua = ub = fa = fb2 = 0.f;
            im = z1 = z2 = dcX = dcY = 0.f;
            std::memset(fb, 0, sizeof fb); std::memset(line, 0, sizeof line);
            lp = 0;
        }
    };

    static float coef(float hz, float fs) { return 1.f - std::exp(-2.f * kPiF * std::min(hz, 0.45f * fs) / fs); }
    static float db(float v) { return std::pow(10.f, v * 0.05f); }

    void setScoop()                      // a peaking cut, 800 Hz, -12 dB
    {
        const float w = 2.f * kPiF * 800.f / fs_, al = std::sin(w) / (2.f * 0.8f), a = std::pow(10.f, -12.f / 40.f);
        const float a0 = 1.f + al / a;
        sb0_ = (1.f + al * a) / a0; sb1_ = -2.f * std::cos(w) / a0; sb2_ = (1.f - al * a) / a0;
        sa1_ = sb1_; sa2_ = (1.f - al / a) / a0;
    }

    void chunk(const float* inL, const float* inR, float* outL, float* outR, int m)
    {
        const Settings& s = set_;
        const bool bend = s.bend;
        const int wantCircuit = std::clamp(s.circuit, 0, (int)kNumCircuits - 1);
        const int wantDiodes = bend ? std::clamp(s.diodes, 0, kNumDiodeModes - 1) : 0;

        Smoothed t;
        t.volume = s.volume * 0.01f; t.boost = s.boost * 0.01f; t.focus = s.focus * 0.01f; t.octave = s.octave ? 1.f : 0.f;
        t.balance = s.balance * 0.01f; t.tone = s.tone * 0.01f; t.blend = s.blend * 0.01f; t.oct2 = s.oct2 * 0.01f;
        t.steady = s.steady * 0.01f; t.lowKeep = s.lowKeep * 0.01f; t.gate = s.gate * 0.01f; t.scoop = s.scoop ? 1.f : 0.f;
        t.level = s.level;
        t.howl = bend ? s.howl * 0.01f : 0.f; t.starve = bend ? s.starve * 0.01f : 0.f;
        t.cross = bend ? s.cross * 0.01f : 0.f; t.finger = bend ? s.finger * 0.01f : 0.f;
        t.loose = bend ? s.loose * 0.01f : 0.f; t.whistle = bend ? s.whistle * 0.01f : 0.f;

        if (first_) { cur_ = t; circuit_ = wantCircuit; diodes_ = wantDiodes; duck_ = 1.f; }
        const float k = first_ ? 1.f : 1.f - std::exp(-(float)m / (0.012f * fs_));
        float* c = &cur_.volume;
        const float* tg = &t.volume;
        for (int i = 0; i < (int)(sizeof(Smoothed) / sizeof(float)); ++i)
        {
            c[i] += k * (tg[i] - c[i]);
            if (std::fabs(tg[i] - c[i]) < 1e-4f) c[i] = tg[i];
        }

        // a circuit or diode swap happens behind a short fade so it never clicks
        float duckTo = 1.f;
        if (wantCircuit != circuit_ || wantDiodes != diodes_)
        {
            if (duck_ <= 0.001f)
            {
                circuit_ = wantCircuit; diodes_ = wantDiodes;
                for (Channel& ch : ch_)
                {
                    ch.pre = ch.cpl = ch.f3 = ch.leak = ch.outHp = ch.ringIn = ch.ringHp = ch.velHp = ch.velLp = ch.velOut = Lp1{};
                    ch.im = 0.f; ch.ua = ch.ub = ch.fa = ch.fb2 = 0.f;
                }
            }
            else duckTo = 0.f;
        }
        const float duckStep = (float)m / (0.006f * fs_);
        const float duckNext = duckTo >= duck_ ? std::min(1.f, duck_ + duckStep) : std::max(0.f, duck_ - duckStep);

        // which diodes
        int kind = circuit_ == kRinger ? kSi : kGe;
        if (diodes_ == 1) kind = kind == kSi ? kGe : kSi;
        else if (diodes_ == 2) kind = kLed;
        const DiodeTable& dt = tab_[kind];
        const float drive = diodes_ == 2 ? 2.4f : 1.f;       // LEDs need more swing
        if (kind != kind_)
        {
            kind_ = kind;
            for (Channel& ch : ch_) { ch.ua = ch.ub = 0.f; ch.fa = ch.fb2 = dt.area(0.f); }
        }

        const float bo = cur_.boost;
        const float taper = 0.15f * bo + 0.85f * bo * bo * bo;
        const float gScript = 0.6f + 34.f * taper;
        const float gRing = 5.f + 26.f * bo * bo;
        const float gVel = 6.f + 18.f * taper;
        const float gVel2 = 5.f + 45.f * taper;
        const float mis = 0.30f + 0.68f * cur_.balance;      // second half against the first: never quite 1
        const float aF = coef(20000.f * std::pow(650.f / 20000.f, cur_.focus), fsOs_);
        const float aF3 = coef(14000.f * std::pow(1100.f / 14000.f, cur_.focus), fsOs_);
        const float to = cur_.tone;
        const float aTone = coef(to < 0.5f ? 700.f * std::pow(20.f, 2.f * to) : 14000.f, fs_);
        const float shelf = to > 0.5f ? (to - 0.5f) * 2.0f : 0.f;

        const float vol = 4.f * cur_.volume * cur_.volume;
        const float outK = vol * circuitTrim(circuit_) * (diodes_ == 2 ? 0.45f : (kind == kSi && circuit_ != kRinger ? 1.1f : 1.f));
        const float level = db(cur_.level);
        const float thr = db(-64.f + 36.f * cur_.gate);

        // STEADY: gain ahead of the fuzz, from the envelope; falls back to 1 when there is only noise
        float compTo = 1.f;
        if (cur_.steady > 0.f)
        {
            compTo = clampf(std::pow(0.22f / (env_ + 1e-4f), 0.75f * cur_.steady), 0.5f, 9.f);
            if (env_ < 0.006f) compTo = 1.f + (compTo - 1.f) * env_ / 0.006f;
        }
        const float compK = 1.f - std::exp(-(float)m / ((compTo < comp_ ? 0.002f : 0.030f) * fs_));
        const float compNext = comp_ + compK * (compTo - comp_);

        Ramp rc, ro, rl, re, rd;
        if (first_) { outG_ = outK; levelG_ = level; engageG_ = s.engage ? 1.f : 0.f; }
        rc.go(comp_, compNext, m); comp_ = compNext;
        ro.go(outG_, outK, m); outG_ = outK;
        rl.go(levelG_, level, m); levelG_ = level;
        const float eStep = (float)m / (0.008f * fs_);
        const float eNext = s.engage ? std::min(1.f, engageG_ + eStep) : std::max(0.f, engageG_ - eStep);
        re.go(engageG_, eNext, m); engageG_ = eNext;
        rd.go(duck_, duckNext, m); duck_ = duckNext;

        // LOOSE LEG: one diode's joint comes and goes
        if (cur_.loose > 0.f)
        {
            if (looseN_ <= 0)
            {
                liftT_ = rng_.next() < cur_.loose * 0.6f ? 1.f : 0.f;
                looseN_ = (int)(fs_ * (0.02f + 0.16f * rng_.next()));
            }
            looseN_ -= m;
        }
        else { liftT_ = 0.f; lift_ = 0.f; looseN_ = 0; }
        const float liftK = 1.f - std::exp(-(float)m / (0.004f * fs_));
        lift_ += liftK * (liftT_ - lift_);
        const float second = cur_.octave * (1.f - lift_);
        const float starve = cur_.starve;
        if (starve <= 0.f) sag_ = 0.f;
        const float crossAmt = cur_.cross;

        const bool needDry = cur_.blend > 0.f || cur_.lowKeep > 0.f;
        const float* ins[2] = { inL, inR };
        float* outs[2] = { outL, outR };
        const int os = os_, circ = circuit_;
        float env = env_;

        for (int i = 0; i < m; ++i)
        {
            float x[2] = { ins[0][i], ins[1][i] };
            const float dryOut[2] = { x[0], x[1] };
            for (int ch = 0; ch < 2; ++ch) if (!(std::fabs(x[ch]) < 100.f)) x[ch] = 0.f;      // NaN / inf guard

            const float key = std::max(std::fabs(x[0]), std::fabs(x[1]));
            env += (key > env ? envA_ : envR_) * (key - env);
            float g = env / thr;
            g = g >= 1.f ? 1.f : (g > 0.03f ? g * g * g * g : 0.f);       // no denormals

            const float cg = rc.next(), og = ro.next(), lev = rl.next(), eng = re.next(), dk = rd.next();

            float humV = 0.f, whisV = 1.f, rail = 1.f;
            if (bend)
            {
                hum_ += 50.f / fs_; if (hum_ >= 1.f) hum_ -= 1.f;
                const float h1 = 4.f * (hum_ - 0.5f) * (1.f - std::fabs(2.f * hum_ - 1.f));
                humV = cur_.finger * (0.30f * h1 + 0.10f * (hum_ > 0.5f ? 1.f : -1.f)) * std::min(1.f, env * 14.f);
                if (cur_.whistle > 0.f)
                {
                    whis_ += (240.f + 900.f * cur_.whistle + 500.f * env) / fs_; if (whis_ >= 1.f) whis_ -= 1.f;
                    const float wsn = 4.f * (whis_ - 0.5f) * (1.f - std::fabs(2.f * whis_ - 1.f)) * 4.f * 0.25f;
                    whisV = 1.f - cur_.whistle + cur_.whistle * 1.6f * wsn;
                }
                // the rail droops while you play and creeps back
                sag_ += (std::min(1.f, env * 5.f) - sag_) * (8.f / fs_);
                rail = 1.f - starve * (0.45f + 0.5f * sag_);
            }

            // both channels are stepped together: their recursions are independent, so the processor can overlap them
            float up[2][4], dn[2][4];
            const float dith = (i & 1) ? 1e-18f : -1e-18f;
            for (int ch = 0; ch < 2; ++ch)
            {
                Channel& q = ch_[ch];
                float in = x[ch] * kVin * cg;
                if (bend && cur_.howl > 0.f)
                {
                    const float f = q.fb[(fbPos_ - 53) & 127];
                    in += cur_.howl * cur_.howl * 0.22f * f / (1.f + std::fabs(f));
                }
                in += humV * 0.02f;
                if (os == 4) q.wet.up4(c1_.c, c2_.c, in + dith, up[ch]);
                else q.wet.u1.up(c1_.c, in + dith, up[ch][0], up[ch][1]);
            }
            for (int j = 0; j < os; ++j)
                for (int ch = 0; ch < 2; ++ch)
                {
                    Channel& q = ch_[ch];
                    float v = q.in.hp(up[ch][j], aIn_);
                    v = q.f2.lp(q.f1.lp(v, aF), aF);
                    float a, b, y;
                    if (circ == kScript)
                    {
                        float v1 = v * 14.f;
                        v1 = q.s1.run(v1, 2.4f * rail, 1.3f);
                        v1 = q.pre.lp(v1, aPre_);
                        float v2 = q.cpl.hp(v1, aCpl_) * gScript;
                        v2 = q.s2.run(v2, 3.6f * rail, 3.1f);
                        v2 = q.f3.lp(v2, aF3);
                        // transformer: the magnetising current is the lost low end; the core saturates it
                        float w = v2 - q.im * (1.f + 0.30f * q.im * q.im);
                        q.im = clampf(q.im + aTx_ * w, -3.f, 3.f);
                        w = q.leak.lp(w, aLeak_) * 0.36f * drive;
                        float w2 = w;
                        if (crossAmt > 0.f)                           // the second half wired to a late copy
                        {
                            q.line[q.lp & 255] = w;
                            w2 = w + crossAmt * (q.line[(q.lp - 97 - (int)(120.f * crossAmt)) & 255] - w);
                        }
                        a = w; b = -w2 * mis;
                        y = dt.adaa(a, q.ua, q.fa) + second * dt.adaa(b, q.ub, q.fb2) + (1.f - second) * 0.25f * a;
                        y = q.outHp.hp(y, aOutHp_) * 1.6f;
                    }
                    else if (circ == kRinger)
                    {
                        float v1 = q.ringIn.hp(v, aRingIn_) * gRing;
                        v1 = q.s1.run(v1, 3.8f * rail, 3.8f);
                        v1 = q.f3.lp(v1, aF3) * drive;
                        float w2 = v1;
                        if (crossAmt > 0.f)
                        {
                            q.line[q.lp & 255] = v1;
                            w2 = v1 + crossAmt * (q.line[(q.lp - 97 - (int)(120.f * crossAmt)) & 255] - v1);
                        }
                        a = v1; b = -w2 * mis;
                        y = dt.adaa(a, q.ua, q.fa) + second * dt.adaa(b, q.ub, q.fb2) + (1.f - second) * 0.20f * a;
                        y = q.ringHp.hp(y, aRingHp_);
                        y = q.leak.lp(y, aLeak_);
                    }
                    else
                    {
                        float v1 = q.s1.run(v * gVel, 2.2f * rail, 2.2f);
                        v1 = q.velLp.lp(q.velHp.hp(v1, aVelHp_), aVelLp_);
                        v1 = q.f3.lp(v1, aF3) * 0.75f * drive;
                        float w2 = v1;
                        if (crossAmt > 0.f)
                        {
                            q.line[q.lp & 255] = v1;
                            w2 = v1 + crossAmt * (q.line[(q.lp - 97 - (int)(120.f * crossAmt)) & 255] - v1);
                        }
                        a = v1; b = -w2 * mis;
                        y = dt.adaa(a, q.ua, q.fa) + second * dt.adaa(b, q.ub, q.fb2) + (1.f - second) * 0.25f * a;
                        y = q.ringHp.hp(y, aCpl_);
                        y = q.velOut.lp(q.s2.run(y * gVel2, 0.62f * rail, 0.62f), aVelOut_);      // the second fuzz: thick
                    }
                    if (bend && starve > 0.f)                         // a flat battery swallows the quiet parts
                    {
                        const float dz = 0.05f * starve * starve;
                        y -= clampf(y, -dz, dz);
                    }
                    if (cur_.oct2 > 0.f)
                    {
                        // square-law doubling twice from the rounded-off input: note -> 2f -> 4f, at the fuzz's level
                        const float u = q.o2.lp(q.o1.lp(v, aOctLp_), aOctLp_);
                        const float e = q.oct.lp(u * u, aEnv_);
                        const float two = clampf(u * u / (e + 1.0e-6f) - 1.f, -1.6f, 1.6f);
                        const float four = q.oct2.hp(two * two, aOct_);
                        const float lvl = q.octDc.lp(std::fabs(y), aEnv_);
                        const float r2 = four * lvl * 2.6f * (e / (e + 2.0e-5f));
                        y += cur_.oct2 * (r2 - y);
                    }
                    dn[ch][j] = y;
                    q.lp = (q.lp + 1) & 255;
                }

            for (int ch = 0; ch < 2; ++ch)
            {
                Channel& q = ch_[ch];
                float y = os == 4 ? q.wet.down4(c1_.c, c2_.c, dn[ch]) : q.wet.d1.down(c1_.c, dn[ch][0], dn[ch][1]);

                float cl = 0.f;
                if (needDry)                                  // the clean path, through the same filters so it stays in step
                {
                    float u[4];
                    if (os == 4) { q.dry.up4(c1_.c, c2_.c, x[ch] + dith, u); cl = q.dry.down4(c1_.c, c2_.c, u); }
                    else { q.dry.u1.up(c1_.c, x[ch] + dith, u[0], u[1]); cl = q.dry.d1.down(c1_.c, u[0], u[1]); }
                }

                // tone, scoop
                const float lp = q.tone.lp(y, aTone);
                float z = lp + shelf * (lp - q.shelf.lp(lp, aShelf_));
                const float sc = sb0_ * z + q.z1;
                q.z1 = sb1_ * z - sa1_ * sc + q.z2;
                q.z2 = sb2_ * z - sa2_ * sc;
                z += cur_.scoop * (sc * 1.35f - z);

                // DC blocker, volume
                const float o = z - q.dcX + dcR_ * q.dcY;
                q.dcX = z; q.dcY = std::fabs(o) > 1e-15f ? o : 0.f;
                float wet = o * og * whisV * (1.f + 0.7f * cur_.cross);
                q.fb[fbPos_ & 127] = o * 4.f;

                // BLEND, then the clean bass under it
                wet += cur_.blend * (cl - wet);
                if (needDry) wet += cur_.lowKeep * 1.15f * q.low2.lp(q.low1.lp(cl, aLow_), aLow_);
                wet *= g;

                float v = wet * lev;
                const float av = std::fabs(v);
                if (av > 0.70f) { const float d = av - 0.70f; v = (v > 0.f ? 1.f : -1.f) * (0.70f + 0.19f * d / (d + 0.19f)); }
                v *= dk;
                if (eng >= 1.f) outs[ch][i] = v;
                else if (eng <= 0.f) outs[ch][i] = dryOut[ch];                      // bypass: the input, bit for bit
                else { const float d = std::fabs(dryOut[ch]) < 100.f ? dryOut[ch] : 0.f; outs[ch][i] = d + eng * (v - d); }
            }
            fbPos_ = (fbPos_ + 1) & 127;
        }
        env_ = env > 1e-12f ? env : 0.f;
        first_ = false;
    }

    static float circuitTrim(int c)          // volts to full scale, set from the level measurements
    {
        static const float k[kNumCircuits] = { 0.37f, 0.55f, 0.30f };
        return k[c];
    }

    DiodeTable tab_[kNumKinds];
    HalfBandCoefs<kN1> c1_;
    HalfBandCoefs<kN2> c2_;
    Channel ch_[2];
    Settings set_;
    Smoothed cur_{};
    Rng rng_;
    bool first_ = true;
    int circuit_ = kScript, kind_ = -1, diodes_ = 0, os_ = 4, fbPos_ = 0, looseN_ = 0;
    float fs_ = 44100.f, fsOs_ = 176400.f, envA_ = 0.05f, envR_ = 0.0003f, dcR_ = 0.999f;
    float aLow_ = 0.f, aShelf_ = 0.f, aIn_ = 0.f, aPre_ = 0.f, aCpl_ = 0.f, aRingIn_ = 0.f, aRingHp_ = 0.f, aTx_ = 0.f, aLeak_ = 0.f,
          aOutHp_ = 0.f, aVelHp_ = 0.f, aVelLp_ = 0.f, aVelOut_ = 0.f, aOct_ = 0.f, aOctLp_ = 0.f, aEnv_ = 0.f;
    float sb0_ = 1.f, sb1_ = 0.f, sb2_ = 0.f, sa1_ = 0.f, sa2_ = 0.f;
    float env_ = 0.f, comp_ = 1.f, hum_ = 0.f, whis_ = 0.f, duck_ = 1.f, lift_ = 0.f, liftT_ = 0.f, sag_ = 0.f;
    float outG_ = 0.f, levelG_ = 1.f, engageG_ = 1.f;
};

}  // namespace sk
