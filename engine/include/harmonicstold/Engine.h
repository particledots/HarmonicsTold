// Harmonics Told engine: everything that makes sound. Plain C++17, no plugin code.
//
// The plugin wrapper hands it the settings (Params), the notes, pitch bend and Logic's tempo and place, and asks for audio.
//
//   N  one noise voice: low-passed noise times a sine at the note (two noise sidebands around the pitch).
//   H  three voices of 24 harmonics each, all locked to one phase per voice.
//   P  three phase modulation voices: two neighbouring whole-number modulators and a carrier, locked to the same phase.
//   Mode Spiraltone replaces H and P by ten sines that rise or fall for ever (half of them in H, half in P).
//
// Everything that decides (knobs, Movement, patterns, notes, locks, envelope) happens on a fixed grid of kTick internal
// samples that starts again when playback starts. Between two ticks every value moves in a straight line. So the same
// settings give the same sound whatever block sizes Logic uses, and nothing jumps.
//
// Up to 50 kHz the sound is made at twice the project's rate and filtered down; above that, at the project's rate.
//
// Random things (Movement's random shapes, the noise, the Spiraltone's drift) are worked out from Variation and the place
// in the song, never from a clock, so every bounce is the same.

#pragma once
#include "Chord.h"
#include "Decimator.h"
#include "Params.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace harmonicstold
{
    class Engine
    {
    public:
        static constexpr int kTick = 32;                 // internal samples between two decisions
        static constexpr float kCeiling = 0.891f;        // the limiter: -1 dBFS, always on

        Engine();

        void prepare (double sampleRate, int maxBlockSize);
        void restart();                                  // everything from the beginning (also when playback starts)

        // Audio thread only (the wrapper calls these from its processBlock, in time order).
        void setParams (const Params& p) { params = p; }
        // Once per block, before its notes. ppq = Logic's place in quarter notes. offline = bouncing.
        void setTransport (double tempo, bool playing, double ppq, double beatsPerBar, bool offline);
        void noteOn (int note, float velocity);
        void noteOff (int note);
        void allNotesOff();
        void pitchBend (float semitones) { bendTarget = semitones; }

        // The same engine fills one or two channels (one: both sides added, halved).
        void process (float* const* out, int numChannels, int numSamples);

        int oversamplingFactor() const { return factor; }
        double latencySamples() const { return factor > 1 ? decim[0].latency() : 0.0; }

        // ---- locks. Any thread. Bit 0 = the first harmonic.
        // Locks made by hand are saved with the project and come back whenever playback starts. Locks made by the pattern or
        // by automation last until they are cleared or playback starts.
        void toggleLock (int harmonic) { toggles.fetch_xor (1u << harmonic); }
        void pressedByHand() { handPress.store (true); }   // the next H-Lock / Clear press comes from the panel
        void setHandLocks (uint32_t mask);
        uint32_t handLocks() const;
        uint32_t liveLocks() const { return shownLocks.load (std::memory_order_relaxed); }

        // ---- for the panel
        struct Shown
        {
            std::atomic<float> harmonic[kNumHarmonics];   // 0..1: how loud each harmonic is, next to the loudest
            std::atomic<float> voice[3], noise;           // the notes sounding (MIDI notes, fractions allowed)
            std::atomic<float> centroid, flux, interval;  // 0..1, after Movement
            std::atomic<float> toneNote[kSpiralTones], toneLevel[kSpiralTones];
            std::atomic<int> steps, triad;                // Degree in steps; 1 on a triad
            std::atomic<int> dStep, hStep;                // the step each pattern is on, -1 = not running
            std::atomic<int> gates;                       // counts up with every change of Degree
        };
        const Shown& shown() const { return view; }
        float takeOutputPeak() { return outPeak.exchange (0.0f, std::memory_order_relaxed); }
        bool takeLimited() { return limited.exchange (false, std::memory_order_relaxed); }

    private:
        struct Envelope
        {
            enum Stage { Idle, Attack, Decay, Sustain, Release };
            Stage stage = Idle;
            float level = 0.0f;
            void gateOn()  { stage = Attack; }
            void gateOff() { if (stage != Idle) stage = Release; }
            float next (float attackStep, float decayCoef, float sustain, float releaseCoef);
        };
        struct Ramp                                       // a value that moves in a straight line between two ticks
        {
            float v = 0.0f, d = 0.0f, goal = 0.0f;
            void to (float target) { v = goal; goal = target; d = (goal - v) * (1.0f / (float) kTick); }   // once per tick
            void set (float x) { v = goal = x; d = 0.0f; }
        };
        struct Svf
        {
            float a = 0.0f, b = 0.0f;
            float low (float x, float g, float k)
            {
                const float a1 = 1.0f / (1.0f + g * (g + k)), v3 = x - b, v1 = a1 * a + g * a1 * v3, v2 = b + g * v1;
                a = 2.0f * v1 - a; b = 2.0f * v2 - b;
                return v2;
            }
        };

        void tick();
        void render (float* l, float* r, int n);          // n internal samples, never across a tick
        void harmonicLevels (double centroid, double flux, const double* hz, const double* weight, float dev, float fmHz);
        void spiralTick (double interval, double centroid, double flux, double note);
        double beatNow() const { return anchorBeat + (double) sinceAnchor * bpm / (60.0 * fs); }
        double moveValue (int which, double beat);
        float random (int which, int64_t index) const;    // -1..+1, always the same for the same Variation
        double smooth (double seconds) const;             // how far to go in one tick

        Params params;
        double sr = 48000.0, fs = 96000.0;
        int factor = 2;
        int tickPos = 0;
        int64_t ticks = 0;                                // since the last restart
        bool first = true;                                // the first tick after a restart: no gliding in

        // Logic's tempo and place
        double bpm = 120.0, anchorBeat = 0.0, barBeats = 4.0;
        int64_t sinceAnchor = 0;
        bool playing = false, offline = false;

        // Notes
        int noteStack[128] = {};
        int stackSize = 0, lastNote = -1;
        float noteVel = 1.0f, velNow = 1.0f, bendTarget = 0.0f, bend = 0.0f;
        bool notePulse = false;
        Envelope env;
        bool keyGate = false;
        double degreeGate = 0.0;                          // seconds the envelope stays open after a change of Degree

        // Degree, patterns and Movement
        double heldDegree = 0.0, freePos[kNumMoves] = {};
        int64_t lastDStep = INT64_MIN, lastHStep = INT64_MIN, lastRound = INT64_MIN;
        int lastSteps = 0, lastTriad = 1, nextShiftVoice = 0;
        double shiftNotes[3] = {};

        // Locks (audio thread's copies; see the top)
        uint32_t handSaved = 0, handLive = 0, patternLocks = 0;
        bool lockWas = false, clearWas = false;
        std::atomic<uint32_t> toggles { 0 }, newHand { 0 }, publishedHand { 0 }, shownLocks { 0 };
        std::atomic<bool> handPress { false }, hasNewHand { false };

        // Voices. Lanes 0..2 are the three voices, lane 3 is the noise voice's sine.
        alignas (32) double ph[4] = {}, inc[4] = {}, dInc[4] = {}, pull[4] = {};
        double pitchNow[4] = {}, tonicNow = 60.0;
        double share[3] = { 1.0, 1.0, 1.0 };              // voices on one and the same note share its level
        double fluxNow = 0.45, lockAmt[kNumHarmonics] = {};
        alignas (32) float hs[kNumHarmonics][4] = {}, hc[kNumHarmonics][4] = {}, dhs[kNumHarmonics][4] = {}, dhc[kNumHarmonics][4] = {};
        float ampA[kNumHarmonics][3] = {}, ampB[kNumHarmonics][3] = {};
        float phaseSin[kNumHarmonics] = {}, phaseCos[kNumHarmonics] = {}, harmonicSemis[kNumHarmonics] = {};
        static constexpr int kEarPoints = 1025;           // ear weighting (power) every quarter semitone
        float ear[kEarPoints] = {};
        float ratioA[9] = {}, ratioB[9] = {};
        Ramp ratioW[9], index, gainP[3];
        uint64_t rng = 1;
        Svf n1, n2;
        float noiseG = 0.1f, lastNoise = 0.0f;
        Ramp noiseSteady, noiseLevel;
        double fmPh = 0.0, fmInc = 0.0, dFmInc = 0.0;
        Ramp fmDev;

        // Spiraltone
        bool spiral = false;
        double spin = 0.0, spacing = 1.0;
        double tonePh[kSpiralTones] = {}, toneInc[kSpiralTones] = {}, dToneInc[kSpiralTones] = {}, toneDrift[kSpiralTones] = {};
        Ramp toneGain[kSpiralTones];

        // Mix
        float level[3] = {}, pan[3] = {}, volumeNow = 0.0f, ampNow = 0.0f, fadeNow = 0.0f;
        Ramp mixL[3], mixR[3], master;
        float lastL = 0.0f, lastR = 0.0f, tailL = 0.0f, tailR = 0.0f, tailCoef = 0.99f;
        float limiter = 1.0f, limiterCoef = 0.001f;
        Decimator decim[2];

        Shown view;
        std::atomic<float> outPeak { 0.0f };
        std::atomic<bool> limited { false };
    };
} // namespace harmonicstold
