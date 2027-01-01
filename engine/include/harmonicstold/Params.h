// Harmonics Told engine: every setting the engine reads. Plain values, no plugin code.
//
// The list matches the plugin's full control list, which is fixed from the first build (0.1.0) so that saved projects
// never change. The order of every menu below is part of that list: new entries could only ever be added at the end.

#pragma once

namespace harmonicstold
{
    constexpr int kNumHarmonics = 24;
    constexpr int kNumSteps = 8;             // steps of the two patterns
    constexpr int kSpiralTones = 10;

    enum Mode { ModeChords = 0, ModeShift = 1, ModeSpiral = 2 };
    enum MidiNotes { NotesIgnored = 0, NotesTonic = 1, NotesDegree = 2 };
    enum FmWave { FmSine = 0, FmTriangle = 1, FmNoise = 2 };
    enum FmTrack { FmRatio = 0, FmHz = 1 };
    enum AmpMode { AmpDrone = 0, AmpEnv = 1 };
    enum EnvFrom { EnvKeys = 0, EnvDegree = 1, EnvBoth = 2 };
    enum MoveShape { ShapeSine = 0, ShapeTriangle, ShapeRampUp, ShapeRampDown, ShapeSquare, ShapeRandomSteps, ShapeRandomGlide, kNumShapes };
    // The four things Movement moves, in the order of their controls.
    enum MoveWhat { MoveDegree = 0, MoveInterval, MoveCentroid, MoveFlux, kNumMoves };

    // The Movement clock menu. 0 = Free (the Rate knob, in Hz); the rest follow Logic's tempo.
    // Lengths in quarter notes; negative = that many bars.
    constexpr int kNumMoveClocks = 17;
    constexpr double kMoveClock[kNumMoveClocks] = { 0.0, -16.0, -8.0, -4.0, -2.0, -1.0, 3.0, 2.0, 4.0 / 3.0, 1.5, 1.0, 2.0 / 3.0,
                                                    0.75, 0.5, 1.0 / 3.0, 0.25, 0.125 };
    // The pattern clock menu: the length of one step. 0 = Off.
    constexpr int kNumStepClocks = 14;
    constexpr double kStepClock[kNumStepClocks] = { 0.0, -4.0, -2.0, -1.0, 2.0, 1.5, 1.0, 2.0 / 3.0, 0.75, 0.5, 1.0 / 3.0, 0.25,
                                                    1.0 / 6.0, 0.125 };
    // "Clear every": after this many rounds of the H-Lock pattern (0 = never).
    constexpr int kNumClearEvery = 5;
    constexpr int kClearEvery[kNumClearEvery] = { 0, 1, 2, 4, 8 };

    // The FM oscillator's frequency as a multiple of the note (the same list as TZULATOR's Source oscillator).
    constexpr int kNumRatios = 16;
    constexpr float kRatios[kNumRatios] = { 0.25f, 0.5f, 1.0f, 1.41f, 1.5f, 2.0f, 2.5f, 3.0f, 3.5f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 11.0f, 16.0f };

    struct Move
    {
        float depth = 0.0f;              // -1..+1
        int shape = ShapeSine;
        int clock = 0;                   // index into kMoveClock
        float rate = 0.2f;               // Hz, used when clock is Free
    };

    struct Params
    {
        int mode = ModeChords;
        int variation = 0;               // menu index: 0..63 shown as 1..64. Picks every random thing.
        // Pitch
        float tonic = 60.0f;             // MIDI note, 24..96 (C0..C6 in Logic's names), continuous
        float fine = 0.0f;               // semitones, -1..+1
        float degree = 0.0f;             // octaves, -2..+2
        float interval = 0.33f;          // 0..1
        float glide = 0.0f;              // 0 = off, up to 2 s
        int midiNotes = NotesTonic;
        // Timbre
        float centroid = 0.09f;          // 0..1: harmonic 1..24, ratio 1..8
        float flux = 0.45f;              // 0..1
        bool hLock = false;              // each change from off to on locks the harmonic under Centroid
        bool hClear = false;             // each change from off to on clears the locks
        // FM
        float fmDepth = 0.0f;            // 0..1
        int fmWave = FmSine;
        int fmTrack = FmRatio;
        int fmRatio = 5;                 // index into kRatios ("2")
        float fmRate = 5.0f;             // Hz
        float fmFine = 0.0f;             // semitones, -1..+1
        // Movement: Degree, Interval, Centroid, Flux
        Move move[kNumMoves] = { { 0.0f, ShapeRandomSteps, 7, 0.2f }, { 0.0f, ShapeTriangle, 2, 0.2f },
                                 { 0.0f, ShapeRandomGlide, 0, 0.2f }, { 0.0f, ShapeSine, 3, 0.2f } };
        // D-Gate pattern
        int dClock = 0;                  // Off: Degree is always open
        float dLength = 0.5f;            // 0.05..1 of a step
        bool dStep[kNumSteps] = { true, false, false, true, false, false, true, false };
        // H-Lock pattern
        int hClock = 0;
        int hClearEvery = 2;             // index into kClearEvery ("2 rounds")
        bool hStep[kNumSteps] = { true, false, true, true, false, false, true, false };
        // Mix
        float levelN = 0.2f, panN = 0.0f, levelH = 0.8f, panH = -0.3f, levelP = 0.5f, panP = 0.3f;
        float volume = 0.42f;            // 0..1
        // Amp
        int ampMode = AmpDrone;
        int envFrom = EnvKeys;
        float envAttack = 0.15f, envDecay = 0.55f, envSustain = 0.7f, envRelease = 0.5f;   // 0..1 each
        float velocity = 0.5f;
        // The player's own pitch set-up (presets never change these three)
        int snap = 0;                    // 0 Off, 1 Semitones, 2 Steps
        int scale = 0;                   // 0 Off, 1..28
        int key = 0;                     // 0 = C .. 11 = B
    };
} // namespace harmonicstold
