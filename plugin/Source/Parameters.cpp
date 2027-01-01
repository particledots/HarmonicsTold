#include "Parameters.h"
#include <harmonicstold/Chord.h>
#include <harmonicstold/Scales.h>
#include <cstddef>

namespace HtParams
{
using harmonicstold::Params;
using harmonicstold::Move;

// ------------------------------------------------------------------------------------------------ bindings

float Binding::get (const Params& p) const
{
    const auto* at = reinterpret_cast<const char*> (&p) + offset;
    if (type == Float)  return *reinterpret_cast<const float*> (at);
    if (type == Choice) return (float) *reinterpret_cast<const int*> (at);
    return *reinterpret_cast<const bool*> (at) ? 1.0f : 0.0f;
}

void Binding::set (Params& p, float v) const
{
    auto* at = reinterpret_cast<char*> (&p) + offset;
    if (type == Float)       *reinterpret_cast<float*> (at) = v;
    else if (type == Choice) *reinterpret_cast<int*> (at) = juce::roundToInt (v);
    else                     *reinterpret_cast<bool*> (at) = v > 0.5f;
}

bool Binding::isPlayers() const
{
    const juce::String s (id);
    return s == pitchSnap || s == pitchScale || s == pitchKey;
}

const std::vector<Binding>& bindings()
{
    static_assert (std::is_standard_layout<Params>::value, "the table below finds each value by its place in Params");
    static const std::vector<Binding> table = []
    {
        std::vector<Binding> t;
        auto f = [&t] (const char* id, size_t at) { t.push_back ({ id, Binding::Float, at }); };
        auto c = [&t] (const char* id, size_t at) { t.push_back ({ id, Binding::Choice, at }); };
        auto b = [&t] (const char* id, size_t at) { t.push_back ({ id, Binding::Switch, at }); };
        c (mode, offsetof (Params, mode));             c (variation, offsetof (Params, variation));
        f (tonic, offsetof (Params, tonic));           f (fine, offsetof (Params, fine));
        f (degree, offsetof (Params, degree));         f (interval, offsetof (Params, interval));
        f (glide, offsetof (Params, glide));           c (midiNotes, offsetof (Params, midiNotes));
        f (centroid, offsetof (Params, centroid));     f (flux, offsetof (Params, flux));
        b (hLock, offsetof (Params, hLock));           b (hClear, offsetof (Params, hClear));
        f (fmDepth, offsetof (Params, fmDepth));       c (fmWave, offsetof (Params, fmWave));
        c (fmTrack, offsetof (Params, fmTrack));       c (fmRatio, offsetof (Params, fmRatio));
        f (fmRate, offsetof (Params, fmRate));         f (fmFine, offsetof (Params, fmFine));
        for (size_t i = 0; i < 4; ++i)
        {
            const size_t at = offsetof (Params, move) + i * sizeof (Move);
            f (moveDepth[i], at + offsetof (Move, depth));
            c (moveShape[i], at + offsetof (Move, shape));
            c (moveClock[i], at + offsetof (Move, clock));
            f (moveRate[i], at + offsetof (Move, rate));
        }
        c (dClock, offsetof (Params, dClock));         f (dLength, offsetof (Params, dLength));
        for (size_t i = 0; i < 8; ++i) b (dStep[i], offsetof (Params, dStep) + i * sizeof (bool));
        c (hClock, offsetof (Params, hClock));         c (hClearEvery, offsetof (Params, hClearEvery));
        for (size_t i = 0; i < 8; ++i) b (hStep[i], offsetof (Params, hStep) + i * sizeof (bool));
        f (levelN, offsetof (Params, levelN));         f (panN, offsetof (Params, panN));
        f (levelH, offsetof (Params, levelH));         f (panH, offsetof (Params, panH));
        f (levelP, offsetof (Params, levelP));         f (panP, offsetof (Params, panP));
        f (volume, offsetof (Params, volume));
        c (ampMode, offsetof (Params, ampMode));       c (envFrom, offsetof (Params, envFrom));
        f (envAttack, offsetof (Params, envAttack));   f (envDecay, offsetof (Params, envDecay));
        f (envSustain, offsetof (Params, envSustain)); f (envRelease, offsetof (Params, envRelease));
        f (velocity, offsetof (Params, velocity));
        c (pitchSnap, offsetof (Params, snap));        c (pitchScale, offsetof (Params, scale));
        c (pitchKey, offsetof (Params, key));
        return t;
    }();
    return table;
}

// ------------------------------------------------------------------------------------------------ texts

juce::String percentText (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }

juce::String signedPercentText (float v)
{
    const int p = juce::roundToInt (v * 100.0f);
    return (p > 0 ? "+" : "") + juce::String (p) + "%";
}

juce::String noteName (float note)
{
    static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int n = juce::roundToInt (note), pitch = harmonicstold::chord::wrap (n, 12);
    return juce::String (names[pitch]) + juce::String (harmonicstold::chord::floorDiv (n, 12) - 2);
}

juce::String noteText (float note)
{
    const int cents = juce::roundToInt ((note - std::round (note)) * 100.0f);
    return noteName (note) + (cents == 0 ? juce::String() : (cents > 0 ? " +" : " ") + juce::String (cents));
}

juce::String centText (float semitones)
{
    const int c = juce::roundToInt (semitones * 100.0f);
    return (c > 0 ? "+" : "") + juce::String (c) + " ct";
}

juce::String semitoneText (int s) { return (s > 0 ? "+" : "") + juce::String (s) + " st"; }
juce::String degreeText (float octaves) { return (octaves > 0.004f ? "+" : "") + juce::String (octaves, 2) + " oct"; }

juce::String intervalText (float v)
{
    namespace ch = harmonicstold::chord;
    switch (ch::inversion (v))
    {
        case ch::SecondInversion: return "2nd inversion";
        case ch::FirstInversion:  return "1st inversion";
        case ch::RootPosition:    return "root triad";
        default: break;
    }
    const auto n = ch::notes (0.0, v, 0, 0, 0);
    if (v < ch::kFifth - ch::kFlat) return "triad > fifth";
    if (std::fabs (v - ch::kFifth) < ch::kFlat)  return "fifth";
    if (std::fabs (v - ch::kUnison) < ch::kFlat) return "unison";
    if (v > 1.0f - ch::kFlat) return "octaves";
    return (v > ch::kUnison ? juce::String::fromUTF8 ("\xc2\xb1") : juce::String ("+")) + juce::String (n.voice[2], 1) + " st";
}

juce::String harmonicText (float v) { return juce::String (1.0f + 23.0f * v, 1); }

juce::String rateText (float hz)
{
    return hz < 10.0f ? juce::String (hz, 2) + " Hz" : (hz < 100.0f ? juce::String (hz, 1) + " Hz" : juce::String (juce::roundToInt (hz)) + " Hz");
}

juce::String timeText (float knob)
{
    const float s = 0.001f * std::pow (10000.0f, knob);           // same mapping as the engine: 1 ms .. 10 s
    return s < 1.0f ? juce::String (juce::roundToInt (s * 1000.0f)) + " ms" : juce::String (s, 2) + " s";
}

juce::String glideText (float knob)
{
    if (knob <= 0.0f) return "off";
    const float s = 0.002f * std::pow (1000.0f, knob);            // same mapping as the engine: 2 ms .. 2 s
    return s < 1.0f ? juce::String (juce::roundToInt (s * 1000.0f)) + " ms" : juce::String (s, 2) + " s";
}

juce::String volumeText (float v)
{
    const float g = v * v * 2.0f;                                 // same curve as the engine
    return g <= 0.00001f ? juce::String ("-inf dB") : juce::String (juce::Decibels::gainToDecibels (g), 1) + " dB";
}

juce::String panText (float v)
{
    const int p = juce::roundToInt (std::fabs (v) * 100.0f);
    return p == 0 ? juce::String ("centre") : juce::String (p) + (v < 0.0f ? " L" : " R");
}

// ------------------------------------------------------------------------------------------------ the control list

namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

    void addRange (Layout& l, const char* id, const juce::String& name, juce::NormalisableRange<float> range, float def,
                   juce::String (*text) (float))
    {
        l.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, std::move (range), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([text] (float v, int) { return text (v); })));
    }
    void addFloat (Layout& l, const char* id, const juce::String& name, float lo, float hi, float def, juce::String (*text) (float))
    {
        addRange (l, id, name, juce::NormalisableRange<float> (lo, hi, 0.0f), def, text);
    }
    void addSkewed (Layout& l, const char* id, const juce::String& name, float lo, float hi, float centre, float def, juce::String (*text) (float))
    {
        juce::NormalisableRange<float> r (lo, hi, 0.0f);
        r.setSkewForCentre (centre);
        addRange (l, id, name, r, def, text);
    }
    void addChoice (Layout& l, const char* id, const juce::String& name, const juce::StringArray& items, int def)
    {
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
    }
    void addBool (Layout& l, const char* id, const juce::String& name, bool def)
    {
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    Layout l;
    const Params d;                           // the engine's defaults are the first-load sound

    addChoice (l, mode, "Mode", { "Chords", "Shift register", "Spiraltone" }, d.mode);
    juce::StringArray variations;
    for (int i = 1; i <= 64; ++i) variations.add (juce::String (i));
    addChoice (l, variation, "Variation", variations, d.variation);

    addFloat  (l, tonic, "Tonic", 24.0f, 96.0f, d.tonic, noteText);
    addFloat  (l, fine, "Fine", -1.0f, 1.0f, d.fine, centText);
    addFloat  (l, degree, "Degree", -2.0f, 2.0f, d.degree, degreeText);
    addFloat  (l, interval, "Interval", 0.0f, 1.0f, d.interval, intervalText);
    addFloat  (l, glide, "Glide", 0.0f, 1.0f, d.glide, glideText);
    addChoice (l, midiNotes, "MIDI notes", { "Ignored", "Set Tonic", "Set Degree" }, d.midiNotes);

    addFloat  (l, centroid, "Centroid", 0.0f, 1.0f, d.centroid, harmonicText);
    addFloat  (l, flux, "Flux", 0.0f, 1.0f, d.flux, percentText);
    addBool   (l, hLock, "H-Lock", d.hLock);
    addBool   (l, hClear, "Clear locks", d.hClear);

    addFloat  (l, fmDepth, "FM depth", 0.0f, 1.0f, d.fmDepth, percentText);
    addChoice (l, fmWave, "FM wave", { "Sine", "Triangle", "Noise voice" }, d.fmWave);
    addChoice (l, fmTrack, "FM follows", { "Ratio", "Hz" }, d.fmTrack);
    addChoice (l, fmRatio, "FM ratio", { "0.25", "0.5", "1", "1.41", "1.5", "2", "2.5", "3", "3.5", "4", "5", "6", "7", "8", "11", "16" }, d.fmRatio);
    addSkewed (l, fmRate, "FM rate", 0.05f, 2000.0f, 20.0f, d.fmRate, rateText);
    addFloat  (l, fmFine, "FM fine", -1.0f, 1.0f, d.fmFine, centText);

    const char* const names[4] = { "Degree", "Interval", "Centroid", "Flux" };
    const juce::StringArray shapes { "Sine", "Triangle", "Ramp up", "Ramp down", "Square", "Random steps", "Random glide" };
    const juce::StringArray clocks { "Free", "16 bars", "8 bars", "4 bars", "2 bars", "1 bar", "1/2 dot", "1/2", "1/2 trip", "1/4 dot",
                                     "1/4", "1/4 trip", "1/8 dot", "1/8", "1/8 trip", "1/16", "1/32" };
    for (int i = 0; i < 4; ++i)
    {
        const juce::String n = juce::String (names[i]) + " move ";
        addFloat  (l, moveDepth[i], n + "depth", -1.0f, 1.0f, d.move[i].depth, signedPercentText);
        addChoice (l, moveShape[i], n + "shape", shapes, d.move[i].shape);
        addChoice (l, moveClock[i], n + "clock", clocks, d.move[i].clock);
        addSkewed (l, moveRate[i], n + "rate", 0.01f, 20.0f, 0.5f, d.move[i].rate, rateText);
    }

    const juce::StringArray stepClocks { "Off", "4 bars", "2 bars", "1 bar", "1/2", "1/4 dot", "1/4", "1/4 trip", "1/8 dot", "1/8",
                                         "1/8 trip", "1/16", "1/16 trip", "1/32" };
    addChoice (l, dClock, "D-Gate clock", stepClocks, d.dClock);
    addFloat  (l, dLength, "D-Gate length", 0.05f, 1.0f, d.dLength, percentText);
    for (int i = 0; i < 8; ++i) addBool (l, dStep[i], "D-Gate step " + juce::String (i + 1), d.dStep[i]);
    addChoice (l, hClock, "H-Lock clock", stepClocks, d.hClock);
    addChoice (l, hClearEvery, "Clear locks every", { "Never", "1 round", "2 rounds", "4 rounds", "8 rounds" }, d.hClearEvery);
    for (int i = 0; i < 8; ++i) addBool (l, hStep[i], "H-Lock step " + juce::String (i + 1), d.hStep[i]);

    addFloat  (l, levelN, "N level", 0.0f, 1.0f, d.levelN, percentText);
    addFloat  (l, panN, "N pan", -1.0f, 1.0f, d.panN, panText);
    addFloat  (l, levelH, "H level", 0.0f, 1.0f, d.levelH, percentText);
    addFloat  (l, panH, "H pan", -1.0f, 1.0f, d.panH, panText);
    addFloat  (l, levelP, "P level", 0.0f, 1.0f, d.levelP, percentText);
    addFloat  (l, panP, "P pan", -1.0f, 1.0f, d.panP, panText);
    addFloat  (l, volume, "Volume", 0.0f, 1.0f, d.volume, volumeText);

    addChoice (l, ampMode, "Amp", { "Drone", "Env" }, d.ampMode);
    addChoice (l, envFrom, "Envelope starts from", { "Keys", "Degree changes", "Both" }, d.envFrom);
    addFloat  (l, envAttack,  "Attack",  0.0f, 1.0f, d.envAttack, timeText);
    addFloat  (l, envDecay,   "Decay",   0.0f, 1.0f, d.envDecay, timeText);
    addFloat  (l, envSustain, "Sustain", 0.0f, 1.0f, d.envSustain, percentText);
    addFloat  (l, envRelease, "Release", 0.0f, 1.0f, d.envRelease, timeText);
    addFloat  (l, velocity, "Velocity", 0.0f, 1.0f, d.velocity, percentText);

    addChoice (l, pitchSnap, "Pitch Snap", { "Off", "Semitones", "Steps" }, d.snap);
    juce::StringArray scaleNames { "Off" };
    for (int i = 0; i < harmonicstold::scales::kNumScales; ++i)
        scaleNames.add (harmonicstold::scales::kScales[i].name);
    addChoice (l, pitchScale, "Pitch Scale", scaleNames, d.scale);
    addChoice (l, pitchKey, "Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, d.key);

    return l;
}

} // namespace HtParams
