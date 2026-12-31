# Shriekz

![Shriekz](docs/screenshots/shriekz.png)

An octave-up fuzz for standalone MPCs, by GreasyCratez. Three octave makers on one switch: a transformer and
germanium-diode rectifier, a phase-splitter ringer and a thicker two-fuzz circuit (our reading).

**Status: 0.1.0, tested on an MPC Key 61 (MPC OS 3.11.0.12).**

## Controls

On the pedal: **Volume**, **Boost**, footswitch.

On the control deck (ours):

| Control | What it does |
|---|---|
| Circuit | Script (coil and germanium diodes, big fuzz), Ringer (silicon, clean ring), Velvet (two fuzzes, thick) |
| Octave | off lifts one diode: fuzz only |
| Focus | low-pass ahead of the rectifier: a clearer octave |
| Balance | match of the two rectifier halves: weak .. pure octave |
| Octave 2 | a second doubling, two octaves up |
| Steady | compression ahead of the gain: holds the octave as notes decay |
| Tone, Blend, Low Keep, Mids, Gate, Output Trim | tone tilt, dry signal, clean bass underneath, mid cut, expander, level |

The octave speaks best on single notes above the 12th fret, or with Focus up. Chords ring-modulate; that is the circuit.

**BENT** page: Howl, Starve, Cross, Finger, Loose Leg, Whistle, Diodes (Stock / Swap / LED) and Bend (off = untouched sound).

## Where it runs

Standalone MPCs with MPC OS 3.10.1 or later: enable Preferences > Enhancements (Beta) > Enable Enhancements and External
Plugin Support, then copy the built folder into a `VST2 Plugins` folder on a drive.

MPC Sample (Knob FX, firmware v1.4.0 or later; MIDI Config > Dev Enhancements (Beta), then Custom Plug-In Support; copy by
SD Card Access mode): knobs Boost, Focus, Volume; with SHIFT Octave, Circuit, Blend. Everything else stays as in program Init.

## Build

    python tools/build_all.py

## Not done

No expression or CV, no MIDI (the pedal has none). CPU: about 2.5 to 3.3 % of one core (the higher figures while the PC was busy) of the development PC for stereo;
not measured on an MPC.

## Changes

* **0.1.0** (2026-12-23): first version.

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf) ·
[Reddit u/GreasyCratez](https://www.reddit.com/user/GreasyCratez/),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez) and [mpcplug.com](https://mpcplug.com).
The plugins are free. [Leave a tip](https://ko-fi.com/greazy).

## Licence

MIT licence. The script lettering, scrollwork frame and peacock are our own drawings. Fonts: Barlow, Montserrat,
Sedgwick Ave (SIL OFL).
