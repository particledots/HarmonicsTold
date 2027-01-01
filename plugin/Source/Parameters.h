// Every control of Harmonics Told, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists are fixed from the first build (0.1.0) and must never
// change. Saved projects and automation refer to them. HarmonicsToldCheck keeps a copy of the list and fails if it
// differs. If something must be added one day, add it at the END with ParameterID version 2.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <harmonicstold/Params.h>

namespace HtParams
{
    inline constexpr const char* mode        = "mode";
    inline constexpr const char* variation   = "variation";
    inline constexpr const char* tonic       = "tonic";
    inline constexpr const char* fine        = "fine";
    inline constexpr const char* degree      = "degree";
    inline constexpr const char* interval    = "interval";
    inline constexpr const char* glide       = "glide";
    inline constexpr const char* midiNotes   = "midiNotes";
    inline constexpr const char* centroid    = "centroid";
    inline constexpr const char* flux        = "flux";
    inline constexpr const char* hLock       = "hLock";
    inline constexpr const char* hClear      = "hClear";
    inline constexpr const char* fmDepth     = "fmDepth";
    inline constexpr const char* fmWave      = "fmWave";
    inline constexpr const char* fmTrack     = "fmTrack";
    inline constexpr const char* fmRatio     = "fmRatio";
    inline constexpr const char* fmRate      = "fmRate";
    inline constexpr const char* fmFine      = "fmFine";
    // Movement, in the order of enum harmonicstold::MoveWhat: Degree, Interval, Centroid, Flux
    inline constexpr const char* moveDepth[4] = { "degMoveDepth", "intMoveDepth", "cenMoveDepth", "fluMoveDepth" };
    inline constexpr const char* moveShape[4] = { "degMoveShape", "intMoveShape", "cenMoveShape", "fluMoveShape" };
    inline constexpr const char* moveClock[4] = { "degMoveClock", "intMoveClock", "cenMoveClock", "fluMoveClock" };
    inline constexpr const char* moveRate[4]  = { "degMoveRate", "intMoveRate", "cenMoveRate", "fluMoveRate" };
    // The two patterns
    inline constexpr const char* dClock      = "dClock";
    inline constexpr const char* dLength     = "dLength";
    inline constexpr const char* dStep[8]    = { "dStep1", "dStep2", "dStep3", "dStep4", "dStep5", "dStep6", "dStep7", "dStep8" };
    inline constexpr const char* hClock      = "hClock";
    inline constexpr const char* hClearEvery = "hClearEvery";
    inline constexpr const char* hStep[8]    = { "hStep1", "hStep2", "hStep3", "hStep4", "hStep5", "hStep6", "hStep7", "hStep8" };
    // Mix and amp
    inline constexpr const char* levelN      = "levelN";
    inline constexpr const char* panN        = "panN";
    inline constexpr const char* levelH      = "levelH";
    inline constexpr const char* panH        = "panH";
    inline constexpr const char* levelP      = "levelP";
    inline constexpr const char* panP        = "panP";
    inline constexpr const char* volume      = "volume";
    inline constexpr const char* ampMode     = "ampMode";
    inline constexpr const char* envFrom     = "envFrom";
    inline constexpr const char* envAttack   = "envAttack";
    inline constexpr const char* envDecay    = "envDecay";
    inline constexpr const char* envSustain  = "envSustain";
    inline constexpr const char* envRelease  = "envRelease";
    inline constexpr const char* velocity    = "velocity";
    // The player's own pitch set-up
    inline constexpr const char* pitchSnap   = "pitchSnap";
    inline constexpr const char* pitchScale  = "pitchScale";
    inline constexpr const char* pitchKey    = "pitchKey";

    // Which value of the engine's Params each control holds, in the order of the control list.
    struct Binding
    {
        enum Type { Float, Choice, Switch };
        const char* id;
        Type type;
        size_t offset;
        float get (const harmonicstold::Params& p) const;
        void set (harmonicstold::Params& p, float v) const;
        bool isPlayers() const;                // Pitch Snap, Scale, Key: presets leave them alone
    };
    const std::vector<Binding>& bindings();

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // How values are written, in Logic and on the panel.
    juce::String percentText (float v);
    juce::String signedPercentText (float v);
    juce::String noteText (float note);        // "C3", or "C3 +25 ct"
    juce::String noteName (float note);        // the nearest note, in Logic's names (60 = C3)
    juce::String centText (float semitones);
    juce::String semitoneText (int semitones);
    juce::String degreeText (float octaves);
    juce::String intervalText (float v);       // what the Interval knob means for chords
    juce::String harmonicText (float v);
    juce::String rateText (float hz);
    juce::String timeText (float knob);        // envelope times
    juce::String glideText (float knob);
    juce::String volumeText (float v);
    juce::String panText (float v);
}
