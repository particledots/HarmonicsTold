// The Harmonics Told panel in the "gold sections" look. Laid out at 860 x 800 units like the approved draft (2026-12-31)
// and scaled to the window by the Zoom menu (75% to 200%, saved with the project).
//
// Drawing is split in two so the panel stays light to draw (as in TZULATOR):
//   - the fixed artwork (frames, titles, the flow lines) is a child component drawn once into a stored picture (again only
//     when the window opens or the zoom changes);
//   - 30 times a second the live parts (the harmonics, the notes, lamps, values and names that dim) are looked at, and
//     only those that changed are redrawn. Nothing is drawn while the window is closed.

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"
#include <array>

class HarmonicsToldPanel : public juce::Component, private juce::Timer
{
public:
    explicit HarmonicsToldPanel (HarmonicsToldAudioProcessor&);
    ~HarmonicsToldPanel() override;

    void paintOverChildren (juce::Graphics&) override;
    void attachPopups (juce::Component* parent);
    void tickNow() { timerCallback(); }     // for the check program: what the timer does 30 times a second

    std::function<void (int)> onZoomChosen;
    juce::ComboBox& getZoomMenu() { return zoomMenu; }

    // For the check program: the fixed artwork layer, and the areas that can be redrawn 30 times a second (panel units).
    juce::Component& getBackdrop() { return backdrop; }
    juce::Array<juce::Rectangle<int>> liveAreas() const;
    const juce::Array<juce::Rectangle<int>>& lastTickAreas() const { return tickAreas; }
    // For the check program: the box of every text the artwork and the live parts draw now (panel units).
    std::vector<juce::Rectangle<float>> textBoxes();
    // For the check program: a control by its parameter id, the Preset menu, the bars, and what a live part shows now.
    juce::Component* findControl (const juce::String& id) const;
    juce::ComboBox& getPresetMenu() { return presetMenu; }
    HtBars& getBars() { return bars; }
    juce::String shownText (const juce::String& id) const;

private:
    struct Backdrop : public juce::Component
    {
        void paint (juce::Graphics& g) override { HarmonicsToldPanel::paintArt (g); }
    };
    // One live part: where it is, how to draw it, and what it depends on (redrawn when that changes).
    struct Live
    {
        juce::String id;
        juce::Rectangle<float> area;
        std::function<juce::String()> state;                // what is shown now
        std::function<void (juce::Graphics&, const juce::String&)> draw;
        juce::String shown;
    };
    // What the Notes section shows
    struct Notes
    {
        juce::String big, words, right, names, noise;
        int start = 36;                                     // the first C on the ruler
        float note[harmonicstold::kSpiralTones] = {}, level[harmonicstold::kSpiralTones] = {};
        int count = 0;
        float noiseNote = 60.0f;
        bool gate = false;
    };

    static void paintArt (juce::Graphics&);
    void timerCallback() override;
    void keep (const juce::String& name, std::unique_ptr<juce::Component>, juce::Rectangle<float>);
    // A knob with its name above and its value below
    void knob (const char* id, const char* name, float cx, float cy, float ring, std::function<juce::String()> text);
    void segs (const char* id, juce::StringArray labels, juce::Rectangle<float> r);
    HtMenu& menu (const char* id, const juce::String& name, juce::Rectangle<float> r, const char* title = nullptr);
    void button (const char* id, const char* name, float cx, float cy);
    void steps (const char* const* ids, float x, float y, float step, std::function<int()> now);
    void words (const juce::String& id, const juce::String& owner, std::function<juce::String()> text, float x, float y, float width,
                float size, float spacing, juce::Colour);
    void updateDimming();
    void updateHarmonics();
    void updateNotes();
    void drawHarmonics (juce::Graphics&) const;
    void drawNotes (juce::Graphics&) const;
    bool isDimmed (const juce::String& id) const;

    HarmonicsToldAudioProcessor& proc;
    HtLookAndFeel lnf;
    Backdrop backdrop;
    HtBars bars;
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<std::pair<juce::String, juce::Component*>> byId;
    std::vector<Live> lives;
    juce::Array<juce::Rectangle<int>> tickAreas;
    juce::ComboBox presetMenu, zoomMenu;
    HtMenu *scaleMenu = nullptr, *snapMenu = nullptr, *ratioMenu = nullptr;
    int shownProgram = -1;
    harmonicstold::Params now;                                 // the settings at this tick
    // The harmonics: each bar's height in half units, whether it is locked, and Centroid's place (in tenths)
    std::array<int, harmonicstold::kNumHarmonics> barHeight {};
    uint32_t locked = 0;
    int centroidAt = 0;
    Notes notes;
    int lastGates = 0, gateFor = 0, limitFor = 0;              // ticks the lamps stay lit
};

class HarmonicsToldAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit HarmonicsToldAudioProcessorEditor (HarmonicsToldAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    HarmonicsToldPanel& getPanel() { return panel; }

private:
    void applyZoom (int zoomIndex);
    HarmonicsToldAudioProcessor& proc;
    HarmonicsToldPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmonicsToldAudioProcessorEditor)
};
