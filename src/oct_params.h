// oct_params.h - Shriekz parameter list.
//
// SPDX-License-Identifier: MIT
//
// PARAMETER ORDER IS FROZEN once released (saved projects, the skin and the Q-Links depend on it). Only ever append.

#pragma once

namespace sk {

enum P
{
    kLevel,                                        // ours: output trim in dB (the host nudges parameter 0: harmless)
    // --- the pedal face, then the footswitch ----------------------------------------------------------------------
    kVolume, kBoost, kEngage,
    // --- the control deck (ours) ------------------------------------------------------------------------------------
    kFocus, kOctave, kCircuit, kBalance, kTone, kBlend, kOct2, kSteady, kLowKeep, kGate, kScoop,
    // --- BENT -------------------------------------------------------------------------------------------------------
    kBHowl, kBStarve, kBCross, kBFinger, kBLoose, kBWhistle, kBDiodes, kBend,
    kNumParams
};

enum Circuit { kScript, kRinger, kVelvet, kNumCircuits };
constexpr int kNumDiodeModes = 3;                  // stock, swapped (Ge <-> Si), LED
inline const char* const kCircuitName[kNumCircuits] = { "Script", "Ringer", "Velvet" };

}  // namespace sk
