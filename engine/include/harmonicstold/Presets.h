// Harmonics Told engine: the factory presets (the Preset menu). Plain C++, no plugin code. Header only.
//
// Entry 0 is Init (every control at its default). Entries 1..8 follow the patch examples of the module's manual with what
// this plugin has: Movement plays the part of the envelopes, sequencers and random sources. The rest are my own designs.
// Entries are only ever added at the END of the list: the Preset menu's choice is saved with a project, so the order of
// existing entries must never change.
//
// A preset sets every control that makes the sound (each one it does not mention goes back to its default) and the locks
// made by hand. It never changes Pitch Snap, Scale or Key: those are the player's own set-up.
//
// Level matched: each preset's Volume is chosen so it plays about as loud as Init (the engine test checks it).

#pragma once
#include "Params.h"
#include <cstdint>

namespace harmonicstold
{
namespace presets
{
    constexpr int kNumPresets = 14;      // Init + 8 after the manual + 5 of my own

    inline const char* name (int i)
    {
        static const char* const names[kNumPresets] = {
            "Init",
            "Sequential Harmonics", "Additive Rows", "Interstellar Drone", "Ascending Run", "Degree Bass", "Wind Chimes",
            "Broken Arpeggios", "Spiral Drift",
            "Locked Choir", "Slow Cadence", "Glass Ratios", "Breath Organ", "Falling Glass" };
        return (i >= 0 && i < kNumPresets) ? names[i] : "";
    }

    // The harmonics locked by hand (bit 0 = the first).
    inline uint32_t locks (int i)
    {
        if (i == 3) return (1u << 1) | (1u << 6);                     // Interstellar Drone: 2 and 7
        if (i == 9) return (1u << 2) | (1u << 4);                     // Locked Choir: 3 and 5
        if (i == 12) return (1u << 0) | (1u << 1) | (1u << 3);        // Breath Organ: 1, 2 and 4
        return 0;
    }

    // Clock menu entries, by name.
    enum MoveClocks { Free = 0, Bars16, Bars8, Bars4, Bars2, Bar1, HalfDot, Half, HalfT, QuarterDot, Quarter, QuarterT, EighthDot, Eighth, EighthT, Sixteenth, ThirtySecond };
    enum StepClocks { Off = 0, StepBars4, StepBars2, StepBar, StepHalf, StepQuarterDot, StepQuarter, StepQuarterT, StepEighthDot, StepEighth, StepEighthT, StepSixteenth, StepSixteenthT, StepThirtySecond };

    inline Params get (int i)
    {
        Params p;
        if (i <= 0 || i >= kNumPresets) return p;
        Move &degree = p.move[MoveDegree], &interval = p.move[MoveInterval], &centroid = p.move[MoveCentroid], &flux = p.move[MoveFlux];
        auto steps = [] (bool (&s)[kNumSteps], unsigned pattern) { for (int k = 0; k < kNumSteps; ++k) s[k] = (pattern >> k) & 1u; };

        switch (i)
        {
            case 1:   // Sequential Harmonics (manual p. 19): Centroid stepped by a sequencer, Flux opened slowly, H and P.
                p.tonic = 48.0f; p.interval = 0.8f; p.centroid = 0.34f; p.flux = 0.62f;
                centroid = { 0.34f, ShapeRandomSteps, Eighth, 0.2f };
                flux = { 0.28f, ShapeSine, Bars2, 0.2f };
                p.levelN = 0.0f; p.levelH = 0.9f; p.levelP = 0.35f;
                break;
            case 2:   // Additive Rows (p. 20): each round writes four new harmonics and clears the old ones.
                p.tonic = 45.0f; p.interval = 0.8f; p.centroid = 0.3f; p.flux = 0.8f;
                centroid = { 0.3f, ShapeRandomSteps, Eighth, 0.2f };
                p.hClock = StepEighth; p.hClearEvery = 1; steps (p.hStep, 0x0Fu);
                p.levelN = 0.0f; p.levelH = 1.0f; p.levelP = 0.0f; p.panH = 0.0f;
                break;
            case 3:   // Interstellar Drone (p. 21): the noise voice patched into FM, two slow movements.
                p.tonic = 40.0f; p.interval = 0.5f; p.centroid = 0.25f; p.flux = 0.55f;
                p.fmWave = FmNoise; p.fmDepth = 0.22f;
                centroid = { 0.25f, ShapeTriangle, Free, 0.07f };
                flux = { 0.25f, ShapeSine, Free, 0.11f };
                p.levelN = 0.12f; p.levelH = 0.9f; p.levelP = 0.3f;
                break;
            case 4:   // Ascending Run (p. 21): a rising ramp into Degree, sampled by a clock; each change strikes the envelope.
                p.tonic = 60.0f; p.interval = 0.8f; p.centroid = 0.1f; p.flux = 0.5f;
                degree = { 0.5f, ShapeRampUp, Bars2, 0.2f };
                p.dClock = StepEighth; steps (p.dStep, 0xFFu); p.dLength = 0.4f;
                p.ampMode = AmpEnv; p.envFrom = EnvDegree;
                p.envAttack = 0.1f; p.envDecay = 0.55f; p.envSustain = 0.35f; p.envRelease = 0.6f;
                p.levelN = 0.0f; p.levelH = 0.9f; p.levelP = 0.4f;
                break;
            case 5:   // Degree Bass (p. 22): the keys play Degree, so every key is the right chord; P, struck.
                p.tonic = 36.0f; p.interval = 0.33f; p.midiNotes = NotesDegree; p.centroid = 0.02f; p.flux = 0.42f;
                p.ampMode = AmpEnv; p.envAttack = 0.08f; p.envDecay = 0.6f; p.envSustain = 0.4f; p.envRelease = 0.5f;
                p.levelN = 0.0f; p.levelH = 0.0f; p.levelP = 1.0f; p.panP = 0.0f;
                break;
            case 6:   // Wind Chimes (p. 22): random harmonics locked and cleared, with wind behind them.
                p.tonic = 60.0f; p.interval = 0.8f; p.centroid = 0.5f; p.flux = 0.74f;
                centroid = { 0.5f, ShapeRandomSteps, Eighth, 0.2f };
                flux = { 0.16f, ShapeRandomGlide, Bar1, 0.2f };
                p.hClock = StepEighth; p.hClearEvery = 1; steps (p.hStep, 0x5Bu);
                p.levelN = 0.35f; p.levelH = 0.8f; p.levelP = 0.0f;
                break;
            case 7:   // Broken Arpeggios (p. 24): the Shift Register, one voice after the other.
                p.mode = ModeShift; p.tonic = 60.0f; p.interval = 0.42f; p.centroid = 0.06f; p.flux = 0.5f;
                degree = { 0.5f, ShapeRandomSteps, Eighth, 0.2f };
                centroid = { 0.12f, ShapeTriangle, Bars4, 0.2f };
                p.dClock = StepEighth; steps (p.dStep, 0xFFu);
                p.levelN = 0.0f; p.levelH = 0.8f; p.levelP = 0.5f;
                break;
            case 8:   // Spiral Drift (p. 31): a slow endless rise, its two halves left and right.
                p.mode = ModeSpiral; p.tonic = 60.0f; p.interval = 0.66f; p.centroid = 0.0f; p.flux = 0.25f;
                p.levelN = 0.0f; p.levelH = 1.0f; p.levelP = 1.0f; p.panH = -0.7f; p.panP = 0.7f;
                break;

            case 9:   // Locked Choir: two harmonics always on, others written and cleared around them.
                p.tonic = 60.0f; p.interval = 0.33f; p.centroid = 0.32f; p.flux = 0.45f;
                centroid = { 0.24f, ShapeRandomGlide, Free, 0.2f };
                flux = { 0.14f, ShapeSine, Bars4, 0.2f };
                p.hClock = StepQuarter; p.hClearEvery = 2;
                p.levelN = 0.35f; p.levelH = 0.8f; p.levelP = 0.6f;
                break;
            case 10:  // Slow Cadence: a new triad every bar, sliding gently.
                p.tonic = 55.0f; p.interval = 0.2f; p.glide = 0.55f; p.centroid = 0.1f; p.flux = 0.5f;
                degree = { 0.4f, ShapeRandomSteps, Bar1, 0.2f };
                interval = { 0.14f, ShapeRandomSteps, Bar1, 0.2f };
                flux = { 0.12f, ShapeTriangle, Bars4, 0.2f };
                p.levelN = 0.12f; p.levelH = 0.8f; p.levelP = 0.6f;
                break;
            case 11:  // Glass Ratios: struck phase modulation with a high, blended ratio.
                p.tonic = 60.0f; p.interval = 1.0f; p.centroid = 0.36f; p.flux = 0.62f;
                p.ampMode = AmpEnv; p.envAttack = 0.02f; p.envDecay = 0.8f; p.envSustain = 0.0f; p.envRelease = 0.75f; p.velocity = 0.7f;
                p.levelN = 0.0f; p.levelH = 0.0f; p.levelP = 1.0f; p.panP = 0.0f;
                break;
            case 12:  // Breath Organ: three drawn harmonics and a little air.
                p.tonic = 60.0f; p.interval = 0.5f; p.centroid = 0.0f; p.flux = 0.72f;
                p.ampMode = AmpEnv; p.envAttack = 0.5f; p.envDecay = 0.5f; p.envSustain = 0.9f; p.envRelease = 0.6f; p.velocity = 0.3f;
                p.levelN = 0.3f; p.levelH = 0.9f; p.levelP = 0.0f; p.panH = 0.0f;
                break;
            case 13:  // Falling Glass: close tones sinking for ever, loosened by random drift.
                p.mode = ModeSpiral; p.tonic = 72.0f; p.interval = 0.34f; p.centroid = 0.2f; p.flux = 0.4f;
                p.levelN = 0.05f; p.levelH = 1.0f; p.levelP = 1.0f; p.panH = -0.5f; p.panP = 0.5f;
                break;
            default: break;
        }
        // Volume, matched to Init (see the top of this file).
        static const float volume[kNumPresets] = { 0.42f, 0.438f, 0.433f, 0.441f, 0.635f, 0.855f, 0.453f, 0.435f, 0.356f, 0.409f, 0.41f, 0.76f, 0.483f, 0.346f };
        p.volume = volume[i];
        return p;
    }
} // namespace presets
} // namespace harmonicstold
