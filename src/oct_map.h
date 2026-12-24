// oct_map.h - Shriekz: parameter values -> engine settings, and the factory programs. Shared with the tests.
//
// SPDX-License-Identifier: MIT

#pragma once

#include "oct_engine.h"
#include "oct_params.h"

#include <vector>

namespace sk {

// plain defaults, in parameter order
constexpr float kDef[kNumParams] = {
    0.f,                                        // Level dB
    50.f, 70.f, 1.f,                            // Volume, Boost, Engage
    30.f, 1.f, 0.f, 85.f, 50.f, 0.f, 0.f, 25.f, 0.f, 0.f, 0.f,   // Focus, Octave, Circuit, Balance, Tone, Blend, Oct 2, Steady, Low, Gate, Scoop
    0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f,     // bends, Diodes, Bend
};

inline Settings toSettings(const float* v)
{
    Settings s;
    s.level = v[kLevel]; s.volume = v[kVolume]; s.boost = v[kBoost]; s.engage = v[kEngage] >= 0.5f;
    s.focus = v[kFocus]; s.octave = v[kOctave] >= 0.5f; s.circuit = (int)(v[kCircuit] + 0.5f);
    s.balance = v[kBalance]; s.tone = v[kTone]; s.blend = v[kBlend]; s.oct2 = v[kOct2]; s.steady = v[kSteady];
    s.lowKeep = v[kLowKeep]; s.gate = v[kGate]; s.scoop = v[kScoop] >= 0.5f;
    s.howl = v[kBHowl]; s.starve = v[kBStarve]; s.cross = v[kBCross]; s.finger = v[kBFinger]; s.loose = v[kBLoose];
    s.whistle = v[kBWhistle]; s.diodes = (int)(v[kBDiodes] + 0.5f); s.bend = v[kBend] >= 0.5f;
    return s;
}

struct KV { int p; float v; };
struct ProgDef { const char* name; std::vector<KV> kv; };

inline const std::vector<ProgDef>& programs()
{
    static const std::vector<ProgDef> k = {
        { "Init", {} },
        { "Purple Sunrise",  { { kBoost, 85 }, { kFocus, 45 }, { kSteady, 45 }, { kVolume, 48 } } },
        { "Twelfth Fret",    { { kBoost, 60 }, { kFocus, 75 }, { kBalance, 95 }, { kSteady, 55 }, { kTone, 46 }, { kVolume, 60 } } },
        { "Glass Ringer",    { { kCircuit, kRinger }, { kBoost, 45 }, { kFocus, 35 }, { kSteady, 50 }, { kBalance, 100 } } },
        { "Bell Keys",       { { kCircuit, kRinger }, { kBoost, 30 }, { kFocus, 55 }, { kBlend, 45 }, { kSteady, 40 }, { kTone, 56 }, { kVolume, 78 } } },
        { "Velvet Rope",     { { kCircuit, kVelvet }, { kBoost, 72 }, { kTone, 42 }, { kVolume, 46 } } },
        { "Scooped Swarm",   { { kCircuit, kVelvet }, { kBoost, 88 }, { kScoop, 1 }, { kTone, 62 } } },
        { "Bass Halo",       { { kBoost, 58 }, { kFocus, 40 }, { kLowKeep, 75 }, { kBlend, 12 }, { kSteady, 40 } } },
        { "Break Shredder",  { { kCircuit, kRinger }, { kBoost, 75 }, { kBlend, 45 }, { kGate, 25 }, { kTone, 60 }, { kSteady, 20 } } },
        { "Two Floors Up",   { { kBoost, 65 }, { kOct2, 75 }, { kFocus, 55 }, { kSteady, 55 }, { kTone, 48 }, { kVolume, 60 } } },
        { "Just Fuzz",       { { kOctave, 0 }, { kBoost, 80 }, { kFocus, 15 }, { kTone, 46 }, { kVolume, 49 } } },
        { "Sitar Dust",      { { kCircuit, kVelvet }, { kBoost, 45 }, { kBalance, 45 }, { kBlend, 30 }, { kScoop, 1 }, { kTone, 66 }, { kVolume, 62 } } },
        { "Dub Siren Edge",  { { kBoost, 92 }, { kBalance, 55 }, { kTone, 30 }, { kGate, 30 }, { kLowKeep, 35 } } },
        { "Bent: Loose Leg",   { { kBend, 1 }, { kBoost, 72 }, { kBLoose, 80 }, { kBStarve, 25 } } },
        { "Bent: Peacock Call", { { kBend, 1 }, { kCircuit, kRinger }, { kBoost, 60 }, { kBWhistle, 45 }, { kBlend, 35 }, { kVolume, 62 } } },
        { "Bent: Crossed Coil", { { kBend, 1 }, { kBoost, 68 }, { kBCross, 70 }, { kBDiodes, 1 }, { kVolume, 55 } } },
        { "Bent: Dying Nine",   { { kBend, 1 }, { kCircuit, kVelvet }, { kBoost, 80 }, { kBStarve, 70 }, { kBFinger, 35 }, { kBHowl, 30 }, { kVolume, 53 } } },
    };
    return k;
}

inline void programValues(const ProgDef& p, float* v)
{
    for (int i = 0; i < kNumParams; ++i) v[i] = kDef[i];
    for (const KV& x : p.kv) v[x.p] = x.v;
}

}  // namespace sk
