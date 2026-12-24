// Shriekz.cpp - Shriekz: an octave-up fuzz, three circuits on one switch, for standalone MPCs.
//
// SPDX-License-Identifier: MIT
//
// The DSP lives in src/oct_engine.h (signal flow at the top), the parameter list in src/oct_params.h, the programs in
// src/oct_map.h. Threads: the MoodRing 0.1.3 way. No host calls, no threads, prepare()/reset() only raise a flag.
// Latency is reported as 0: the resampling filters are allpass pairs (a few samples).

#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "oct_engine.h"
#include "oct_map.h"
#include "oct_params.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace sk;

class Shriekz : public mpc::Plugin
{
public:
    Shriekz() : mpc::Plugin(makeInfo()), engine_(new Engine())
    {
        using namespace mpc;
        auto pot = [&](const char* id, const char* name, int idx) { addParam(floatParam(id, name, 0.0f, 100.0f, kDef[idx], "", 1)); };
        auto sw = [&](const char* id, const char* name, int idx) { addParam(boolParam(id, name, kDef[idx] >= 0.5f)); };
        addParam(floatParam("level", "Level", -24.0f, 12.0f, kDef[kLevel], "dB", 1));   // output trim (host may nudge it)
        pot("volume", "Volume", kVolume);        // the pedal's output
        pot("boost", "Boost", kBoost);           // how hard the transistor stage drives the rectifier
        sw("engage", "Engage", kEngage);         // footswitch, true bypass
        pot("focus", "Focus", kFocus);           // low-pass before the rectifier: a clearer octave
        sw("octave", "Octave", kOctave);         // off lifts one diode: fuzz only
        addParam(choiceParam("circuit", "Circuit", { kCircuitName[0], kCircuitName[1], kCircuitName[2] }, 0));
        pot("balance", "Balance", kBalance);     // match of the two rectifier halves: weak .. pure octave
        pot("tone", "Tone", kTone);              // dark .. flat at noon .. bright
        pot("blend", "Blend", kBlend);           // dry signal back in
        pot("oct2", "Octave 2", kOct2);          // a second rectifier: two octaves up
        pot("steady", "Steady", kSteady);        // compression ahead of the gain
        pot("lowkeep", "Low Keep", kLowKeep);    // clean bass under it all
        pot("gate", "Gate", kGate);              // expander for noisy samples
        sw("scoop", "Scoop", kScoop);            // mid cut
        pot("b_howl", "Howl", kBHowl);           // output patched back to the input
        pot("b_starve", "Starve", kBStarve);     // a flat battery: sag and sputter
        pot("b_cross", "Cross", kBCross);        // one rectifier half wired to a late copy
        pot("b_finger", "Finger", kBFinger);     // body contact: mains buzz that follows the playing
        pot("b_loose", "Loose Leg", kBLoose);    // one diode comes and goes
        pot("b_whistle", "Whistle", kBWhistle);  // the coil squeals against the notes
        addParam(choiceParam("b_diodes", "Diodes", { "Stock", "Swap", "LED" }, 0));
        sw("b_bend", "Bend", kBend);
        if (numParams() != kNumParams) mpc::log("Shriekz: parameter count mismatch");
        addPrograms();
    }

    void prepare(double sampleRate, int) override
    {
        pendingFs_.store(sampleRate > 1000.0 ? sampleRate : 44100.0, std::memory_order_release);
        resetPending_.store(true, std::memory_order_release);
    }

    void reset() override { resetPending_.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override
    {
        const double newFs = pendingFs_.exchange(0.0, std::memory_order_acq_rel);
        if (newFs > 0.0) { engine_->prepare((float)newFs); resetPending_.store(true); }
        float v[kNumParams];
        for (int i = 0; i < kNumParams; ++i) v[i] = param(i).toPlain(getNormalised(i));
        engine_->set(toSettings(v));
        if (resetPending_.exchange(false, std::memory_order_acq_rel)) engine_->reset();
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : ctx.inputs[0];
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        engine_->process(inL, inR, outL, outR, ctx.numFrames);
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char buf[40];
        switch (index)
        {
            case kVolume: case kBoost: case kTone:
            {
                const int mins = (int)std::lround(std::clamp(v, 0.0f, 100.0f) * 6.0f);
                int h = 7 + mins / 60;
                const int m = mins % 60;
                if (h > 12) h -= 12;
                std::snprintf(buf, sizeof buf, "%d:%02d", h, m);
                out = buf; return true;
            }
            case kLevel:
                std::snprintf(buf, sizeof buf, "%+.1f", (double)v); out = buf; return true;      // the host adds "dB"
            case kBalance:
                std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(v)); out = buf; return true;
            case kFocus: case kBlend: case kOct2: case kSteady: case kLowKeep: case kGate:
            case kBHowl: case kBStarve: case kBCross: case kBFinger: case kBLoose: case kBWhistle:
                if (v < 0.5f) { out = "Off"; return true; }
                std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(v)); out = buf; return true;
            default: break;
        }
        return false;
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Shriekz";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('S', 'h', 'r', 'k');   // == "uid" in plugin.json
        i.version = 1000;
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.sendsMidi = false;
        i.wantsMidi = false;
        i.tailSamples = 0;
        return i;
    }

    void addPrograms()
    {
        for (const ProgDef& pd : programs())
        {
            float v[kNumParams];
            programValues(pd, v);
            addProgram(pd.name, std::vector<float>(v, v + kNumParams));
        }
    }

    std::unique_ptr<Engine> engine_;          // the diode tables are too big for the stack
    std::atomic<double> pendingFs_{ 0.0 };
    std::atomic<bool> resetPending_{ true };
};

GC_PLUGIN_ENTRY(Shriekz)
