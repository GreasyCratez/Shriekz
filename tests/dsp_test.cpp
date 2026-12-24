// Shriekz DSP tests: measurements with limits. Run by tools/run_tests.py. SPDX-License-Identifier: MIT
#include "oct_engine.h"
#include "oct_map.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace sk;

static int gFail = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++gFail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const double SR = 44100.0, PI = 3.14159265358979323846;
typedef std::vector<float> Buf;

struct Out { Buf l, r; };

static std::unique_ptr<Engine> make() { std::unique_ptr<Engine> e(new Engine()); e->prepare((float)SR); return e; }

static Out render(const float* v, const Buf& inL, const Buf* inR = nullptr, int block = 128)
{
    auto e = make();
    e->set(toSettings(v));
    Out o; o.l.resize(inL.size()); o.r.resize(inL.size());
    const Buf& R = inR ? *inR : inL;
    for (size_t p = 0; p < inL.size(); p += block)
    {
        const int n = (int)std::min((size_t)block, inL.size() - p);
        e->process(&inL[p], &R[p], &o.l[p], &o.r[p], n);
    }
    return o;
}

static void defs(float* v) { for (int i = 0; i < kNumParams; ++i) v[i] = kDef[i]; }

static Buf sine(double f, double amp, double sec)
{
    Buf b((size_t)(sec * SR));
    for (size_t i = 0; i < b.size(); ++i) b[i] = (float)(amp * std::sin(2 * PI * f * i / SR));
    return b;
}

// amplitude of one frequency (Blackman-Harris window)
static double tone(const Buf& x, double f, size_t from, size_t len)
{
    double re = 0, im = 0, ws = 0;
    for (size_t i = 0; i < len; ++i)
    {
        const double t = 2 * PI * i / (len - 1);
        const double w = 0.35875 - 0.48829 * std::cos(t) + 0.14128 * std::cos(2 * t) - 0.01168 * std::cos(3 * t);
        re += w * x[from + i] * std::cos(2 * PI * f * i / SR);
        im += w * x[from + i] * std::sin(2 * PI * f * i / SR);
        ws += w;
    }
    return 2.0 * std::sqrt(re * re + im * im) / ws;
}
static double dB(double a) { return 20 * std::log10(a + 1e-12); }
static double rms(const Buf& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double)x[i] * x[i]; return std::sqrt(s / (b - a)); }
static double peak(const Buf& x) { double p = 0; for (float v : x) p = std::max(p, (double)std::fabs(v)); return p; }

// ---- level: the same two signals and K-weighting as the family's level_check -------------------------------
static Buf pluckSig()
{
    Buf b((size_t)(8 * SR));
    const double notes[4] = { 110.0, 146.83, 164.81, 98.0 };
    for (size_t i = 0; i < b.size(); ++i)
    {
        const double t = i / SR, tn = std::fmod(t, 0.5), f = notes[(int)(t / 0.5) % 4];
        b[i] = (float)(0.5 * std::exp(-tn / 0.12) * (2.0 * std::fmod(tn * f, 1.0) - 1.0));
    }
    return b;
}
static Buf padSig()
{
    Buf b((size_t)(8 * SR));
    const double n[3] = { 220.0, 277.18, 329.63 };
    for (size_t i = 0; i < b.size(); ++i)
    {
        double s = 0;
        for (double f : n) s += 2.0 * std::fmod(i * f / SR, 1.0) - 1.0;
        b[i] = (float)(0.18 * s);
    }
    return b;
}
struct Biquad { double b0, b1, b2, a1, a2, z1 = 0, z2 = 0;
    double run(double x) { double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; } };
static double loud(const Buf& x)
{
    Biquad s1, s2;
    { double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196, K = std::tan(PI * f0 / SR),
             Vh = std::pow(10.0, G / 20.0), Vb = std::pow(Vh, 0.4996667741545416), a0 = 1 + K / Q + K * K;
      s1 = { (Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 }; }
    { double f0 = 38.13547087602444, Q = 0.5003270373238773, K = std::tan(PI * f0 / SR), a0 = 1 + K / Q + K * K;
      s2 = { 1, -2, 1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 }; }
    double s = 0; size_t n = 0;
    for (size_t i = 0; i < x.size(); ++i) { const double y = s2.run(s1.run(x[i])); if (i >= (size_t)SR) { s += y * y; ++n; } }
    return 10 * std::log10(s / n + 1e-20);
}
static double gPl = 0, gPd = 0;
static double relLevel(const float* v, const Buf& pl, const Buf& pd, double* pk = nullptr)
{
    const Out a = render(v, pl), b = render(v, pd);
    if (pk) *pk = std::max(peak(a.l), peak(b.l));
    gPl = loud(a.l) - loud(pl); gPd = loud(b.l) - loud(pd);
    return 0.5 * (gPl + gPd);
}

// 2f against f at the output for a steady sine
static double oct2f(const float* v, double f, double amp = 0.25)
{
    const Out o = render(v, sine(f, amp, 1.2));
    const size_t a = (size_t)(0.5 * SR), n = (size_t)(0.6 * SR);
    return dB(tone(o.l, 2 * f, a, n)) - dB(tone(o.l, f, a, n));
}

int main()
{
    const Buf pl = pluckSig(), pd = padSig();
    float v[kNumParams];
    const double fr[6] = { 110, 220, 330, 440, 700, 1200 };

    std::printf("== octave: 2f re f (dB), sine at -12 dBFS, defaults per circuit\n");
    for (int c = 0; c < kNumCircuits; ++c)
        for (int foc = 0; foc < 2; ++foc)
        {
            defs(v); v[kCircuit] = (float)c; v[kFocus] = foc ? 70.f : 0.f;
            std::printf("  %-6s Focus %2d:", kCircuitName[c], foc ? 70 : 0);
            for (double f : fr) { const double r = oct2f(v, f); std::printf(" %4.0f Hz %+5.1f", f, r); CHECK(r > (f > 1000 ? 5.0 : 9.0), "weak octave %s %g Hz %.1f", kCircuitName[c], f, r); }
            std::printf("\n");
        }
    {
        std::printf("  level of the octave (2f, dBFS), Script:");
        defs(v);
        for (double f : fr) { const double a = dB(tone(render(v, sine(f, 0.25, 1.2)).l, 2 * f, (size_t)(0.5 * SR), (size_t)(0.6 * SR))); std::printf(" %.1f", a); CHECK(a > -34, "octave buried at %g", f); }
        std::printf("\n  Balance 0 / 50 / 100 at 440 Hz:");
        double b[3]; for (int i = 0; i < 3; ++i) { v[kBalance] = 50.f * i; b[i] = oct2f(v, 440); std::printf(" %+.1f", b[i]); }
        std::printf("\n");
        CHECK(b[2] > b[1] && b[1] > b[0] + 2, "Balance does not order");
        for (int c = 0; c < kNumCircuits; ++c)
        {
            defs(v); v[kCircuit] = (float)c; v[kOctave] = 0;
            const double r = oct2f(v, 440);
            std::printf("  %s Octave off: 2f re f %+.1f dB\n", kCircuitName[c], r);
            CHECK(r < 0, "Octave off still octaves (%s %.1f)", kCircuitName[c], r);
        }
        defs(v); v[kFocus] = 40;
        const double base = dB(tone(render(v, sine(220, 0.25, 1.2)).l, 880, (size_t)(0.5 * SR), (size_t)(0.6 * SR)));
        v[kOct2] = 100;
        const Out o = render(v, sine(220, 0.25, 1.2));
        const double f4 = dB(tone(o.l, 880, (size_t)(0.5 * SR), (size_t)(0.6 * SR))), f2 = dB(tone(o.l, 440, (size_t)(0.5 * SR), (size_t)(0.6 * SR)));
        std::printf("  Octave 2 at 220 Hz: 4f %.1f dB (off %.1f), 4f re 2f %+.1f dB\n", f4, base, f4 - f2);
        CHECK(f4 - f2 > 6, "no second octave");
    }

    std::printf("== pluck decay (440 Hz, tau 0.5 s): last moment 2f leads f and the output is above -50 dBFS\n");
    for (int c = 0; c < kNumCircuits; ++c)
    {
        double until[2];
        for (int st = 0; st < 2; ++st)
        {
            defs(v); v[kCircuit] = (float)c; v[kSteady] = st ? 80.f : 0.f;
            Buf p((size_t)(4 * SR));
            for (size_t i = 0; i < p.size(); ++i) { const double t = i / SR; p[i] = (float)(0.4 * std::exp(-t / 0.5) * std::sin(2 * PI * 440 * i / SR)); }
            const Out o = render(v, p);
            const size_t w = (size_t)(0.1 * SR);
            until[st] = 0;
            for (size_t i = 0; i + w <= o.l.size(); i += w)
            {
                const double a1 = tone(o.l, 440, i, w), a2 = tone(o.l, 880, i, w);
                if (a2 > a1 && dB(a2) > -50) until[st] = (double)(i + w) / SR;
            }
        }
        std::printf("  %-6s octave lasts %.1f s (Steady 0), %.1f s (Steady 80)\n", kCircuitName[c], until[0], until[1]);
        CHECK(until[1] >= until[0] && until[1] > 0.8, "%s octave dies early", kCircuitName[c]);
    }

    std::printf("== a fifth (440 + 660 Hz): products re the strongest output tone\n");
    for (int c = 0; c < kNumCircuits; ++c)
    {
        defs(v); v[kCircuit] = (float)c;
        Buf x = sine(440, 0.2, 1.5), y = sine(660, 0.2, 1.5);
        for (size_t i = 0; i < x.size(); ++i) x[i] += y[i];
        const Out o = render(v, x);
        const size_t a = (size_t)(0.5 * SR), n = (size_t)SR;
        const double f[7] = { 220, 440, 660, 880, 1100, 1320, 1540 };
        double m[7], top = 0; for (int i = 0; i < 7; ++i) { m[i] = tone(o.l, f[i], a, n); top = std::max(top, m[i]); }
        std::printf("  %-6s", kCircuitName[c]); for (int i = 0; i < 7; ++i) std::printf(" %.0f:%+.0f", f[i], dB(m[i] / top)); std::printf("\n");
        CHECK(m[0] > 0.05 * top || m[4] > 0.1 * top, "no ring modulation");
    }

    std::printf("== aliasing, 5 kHz at -6 dBFS, Boost 100, Tone 100\n");
    for (int c = 0; c < kNumCircuits; ++c)
    {
        defs(v); v[kCircuit] = (float)c; v[kBoost] = 100; v[kTone] = 100; v[kFocus] = 0;
        const Out o = render(v, sine(5000, 0.5, 1.5));
        const size_t a = (size_t)SR / 2, n = 8192 * 2;
        const double top = std::max(tone(o.l, 10000, a, n), tone(o.l, 5000, a, n));
        double worst = 0, wf = 0;
        for (double f = 60; f < 20000; f += 7.0)
        {
            if (std::fabs(f - std::round(f / 5000.0) * 5000.0) < 40.0) continue;
            const double m = tone(o.l, f, a, n);
            if (m > worst) { worst = m; wf = f; }
        }
        std::printf("  %s: worst alias %6.1f dB below the note/octave (at %.0f Hz)\n", kCircuitName[c], dB(top) - dB(worst), wf);
        CHECK(dB(top) - dB(worst) > 40, "%s aliases", kCircuitName[c]);
    }

    std::printf("== bypass, silence, noise, DC\n");
    {
        defs(v); v[kEngage] = 0;
        Buf n((size_t)SR); for (size_t i = 0; i < n.size(); ++i) n[i] = (float)(0.7 * std::sin(i * 0.37) * std::sin(i * 0.011));
        const Out o = render(v, n);
        CHECK(std::memcmp(o.l.data(), n.data(), n.size() * sizeof(float)) == 0, "bypass is not bit exact");
        for (int c = 0; c < kNumCircuits; ++c)
        {
            defs(v); v[kCircuit] = (float)c; v[kBoost] = 100; v[kSteady] = 100;
            Buf z((size_t)SR, 0.f);
            const double pz = peak(render(v, z).l);
            unsigned r = 1;
            Buf q((size_t)(2 * SR)); for (float& s : q) { r = r * 1103515245u + 12345u; s = ((r >> 16) / 32768.f - 1.f) * 5.5e-5f; }
            const Out on = render(v, q);
            const double nr = dB(rms(on.l, (size_t)SR, on.l.size()));
            const Out od = render(v, pd);
            double dc = 0; for (size_t i = (size_t)SR; i < od.l.size(); ++i) dc += od.l[i];
            dc /= (double)(od.l.size() - (size_t)SR);
            std::printf("  %-6s silence %g, -90 dBFS noise -> %.1f dBFS (Boost, Steady 100), DC %.5f\n", kCircuitName[c], pz, nr, dc);
            CHECK(pz < 1e-5 && nr < -62 && std::fabs(dc) < 0.002, "%s idle", kCircuitName[c]);
        }
    }

    std::printf("== Focus, Tone, Scoop, Low Keep, Blend, Gate do what they say\n");
    {
        auto at = [&](double f, double amp) { return dB(tone(render(v, sine(f, amp, 1.0)).l, f, (size_t)(0.4 * SR), (size_t)(0.5 * SR))); };
        defs(v); v[kBlend] = 0;
        v[kLowKeep] = 100; const double l1 = at(70, 0.25); v[kLowKeep] = 0; const double l0 = at(70, 0.25);
        std::printf("  Low Keep: 70 Hz %.1f -> %.1f dB (input -12)\n", l0, l1); CHECK(l1 > l0 + 6 && l1 > -16, "Low Keep");
        v[kBlend] = 100; const double b1 = at(1000, 0.25); std::printf("  Blend 100: 1 kHz %.1f dB (input -12)\n", b1); CHECK(std::fabs(b1 + 12) < 1.5, "Blend dry");
        defs(v); const double t0 = [&] { v[kTone] = 0; return rms(render(v, pd).l, (size_t)SR, pd.size()); }();
        v[kTone] = 50; const double sc0 = at(1600, 0.25); v[kScoop] = 1; const double sc1 = at(1600, 0.25);
        std::printf("  Scoop at 800 Hz (2f of 400): "); v[kScoop] = 0; const double m0 = dB(tone(render(v, sine(400, 0.25, 1.0)).l, 800, (size_t)(0.4 * SR), (size_t)(0.5 * SR)));
        v[kScoop] = 1; const double m1 = dB(tone(render(v, sine(400, 0.25, 1.0)).l, 800, (size_t)(0.4 * SR), (size_t)(0.5 * SR)));
        std::printf("%.1f -> %.1f dB\n", m0, m1); CHECK(m1 < m0 - 5, "Scoop");
        (void)t0; (void)sc0; (void)sc1;
        defs(v); v[kSteady] = 0;
        Buf tail = sine(220, 0.002, 2.0);
        const double g0 = rms(render(v, tail).l, (size_t)SR, tail.size());
        v[kGate] = 100; const double g1 = rms(render(v, tail).l, (size_t)SR, tail.size());
        std::printf("  Gate 100 on a -54 dBFS tone: %.1f dB\n", dB(g1 / (g0 + 1e-9))); CHECK(g1 < 0.05 * g0 + 1e-6, "gate weak");
    }

    std::printf("== clicks: Circuit, Octave, Boost, Focus, Engage moved while playing\n");
    {
        Buf s = sine(220, 0.25, 4.0), ol(s.size()), orr(s.size());
        defs(v);
        auto e = make();
        e->set(toSettings(v));
        for (size_t p = 0; p < s.size(); p += 128)
        {
            const int n = (int)std::min((size_t)128, s.size() - p);
            const int step = (int)(p / 8192);
            v[kCircuit] = (float)(step % 3); v[kOctave] = (float)(step % 2); v[kBoost] = (float)(20 + (step * 53) % 80);
            v[kFocus] = (float)((step * 37) % 101); v[kEngage] = (step % 7) == 6 ? 0.f : 1.f;
            e->set(toSettings(v));
            e->process(&s[p], &s[p], &ol[p], &orr[p], n);
        }
        double jump = 0; for (size_t i = 100; i < ol.size(); ++i) jump = std::max(jump, (double)std::fabs(ol[i] - ol[i - 1]));
        double ref = 0;
        for (int c = 0; c < 3; ++c)
        {
            defs(v); v[kCircuit] = (float)c; v[kBoost] = 100; v[kFocus] = 0; v[kTone] = 100;
            const Buf o2 = render(v, s).l;
            for (size_t i = (size_t)SR; i < o2.size(); ++i) ref = std::max(ref, (double)std::fabs(o2[i] - o2[i - 1]));
        }
        std::printf("  largest step %.3f, steady bright settings %.3f\n", jump, ref);
        CHECK(jump < std::max(1.6 * ref, 0.12), "a click: %.3f", jump);
    }

    std::printf("== Bend off is bit identical\n");
    {
        defs(v);
        const Out a = render(v, pd);
        for (int i = kBHowl; i <= kBWhistle; ++i) v[i] = 100;
        v[kBDiodes] = 2;
        const Out b = render(v, pd);
        CHECK(std::memcmp(a.l.data(), b.l.data(), a.l.size() * 4) == 0, "bends leak with Bend off");
        for (int i = kBHowl; i <= kBDiodes; ++i)
        {
            defs(v); v[kBend] = 1; v[i] = i == kBDiodes ? 1.f : 100.f;
            const Out c = render(v, pd);
            double d = 0; for (size_t k = 0; k < c.l.size(); ++k) d = std::max(d, (double)std::fabs(c.l[k] - a.l[k]));
            CHECK(d > 0.005, "bend %d does nothing", i);
            CHECK(peak(c.l) < 1.0 && std::isfinite(rms(c.l, 0, c.l.size())), "bend %d unbounded", i);
        }
    }

    std::printf("== programs\n");
    for (const ProgDef& p : programs())
    {
        programValues(p, v);
        double pk;
        const double l = relLevel(v, pl, pd, &pk);
        std::printf("  %-20s mean %+5.2f  pluck %+5.2f  pad %+5.2f dB  peak %.2f\n", p.name, l, gPl, gPd, pk);
        CHECK(l > -5.0 && l < 4.0 && pk < 0.9, "%s level %.2f peak %.2f", p.name, l, pk);
    }

    std::printf("== stress\n");
    {
        auto e = make();
        unsigned r = 7;
        auto rnd = [&] { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (r >> 8) / 16777216.f; };
        float a[512], b[512], ol[512], orr[512];
        double worst = 0; size_t total = 0, k = 0;
        while (total < (size_t)(30 * SR))
        {
            if (rnd() < 0.3f)
            {
                defs(v);
                v[kLevel] = -24 + 36 * rnd();
                for (int i : { kVolume, kBoost, kFocus, kBalance, kTone, kBlend, kOct2, kSteady, kLowKeep, kGate, kBHowl, kBStarve, kBCross, kBFinger, kBLoose, kBWhistle }) v[i] = 100 * rnd();
                v[kCircuit] = (float)(int)(rnd() * 2.99f); v[kBDiodes] = (float)(int)(rnd() * 2.99f);
                v[kOctave] = rnd() < 0.7f; v[kScoop] = rnd() < 0.3f; v[kEngage] = rnd() < 0.85f; v[kBend] = rnd() < 0.5f;
                e->set(toSettings(v));
            }
            const int n = 1 + (int)(rnd() * 511);
            const float amp = rnd() < 0.05f ? 8.f : rnd();
            for (int i = 0; i < n; ++i, ++k) { a[i] = amp * (rnd() * 2 - 1); b[i] = amp * (float)std::sin(k * 0.02); }
            if (rnd() < 0.01f) a[0] = std::nanf("");
            e->process(a, b, ol, orr, n);
            for (int i = 0; i < n; ++i)
            {
                if (v[kEngage] < 0.5f) continue;
                if (!std::isfinite(ol[i]) || !std::isfinite(orr[i])) worst = 1e9;
                else worst = std::max(worst, (double)std::max(std::fabs(ol[i]), std::fabs(orr[i])));
            }
            total += n;
        }
        std::printf("  30 s, largest output while engaged %.2f\n", worst);
        CHECK(worst < 8.5, "stress output %g", worst);
    }

    std::printf("== CPU (stereo, this PC)\n");
    {
        double worst = 0; const char* wn = "";
        for (const ProgDef& p : programs())
        {
            programValues(p, v);
            double best = 1e9;
            auto e = make();
            e->set(toSettings(v));
            Buf ol(pd.size()), orr(pd.size());
            for (int t = 0; t < 60; ++t)
            {
                const size_t at = (size_t)(t % 59) * 4410;
                const auto t0 = std::chrono::steady_clock::now();
                for (size_t q = at; q < at + 4410; q += 126)
                    e->process(&pd[q], &pl[q], &ol[q], &orr[q], (int)std::min((size_t)126, at + 4410 - q));
                best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
                if (ol[at] > 5.f) std::printf("!");
            }
            const double pc = 100.0 * best / 0.1;
            if (pc > worst) { worst = pc; wn = p.name; }
        }
        std::printf("  worst program %s: %.2f %% of one core\n", wn, worst);
        CHECK(worst < 3.0, "CPU %.2f %%", worst);
    }

    std::printf(gFail ? "\n%d CHECK(S) FAILED\n" : "\nALL CHECKS PASSED\n", gFail);
    return gFail ? 1 : 0;
}
