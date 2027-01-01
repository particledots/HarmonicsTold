// The plugin wrapper. It talks to Logic, reads the control values, the MIDI and Logic's tempo and place, and passes them
// to the engine. It contains no sound-making code.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <harmonicstold/Engine.h>
#include <harmonicstold/Presets.h>
#include "Parameters.h"

class HarmonicsToldAudioProcessor : public juce::AudioProcessor
{
public:
    HarmonicsToldAudioProcessor();
    ~HarmonicsToldAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override { resetWanted = true; }
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }   // the longest Release

    // Programs = the Preset menu: 0 is "Init" (every control at its default), then the factory presets (engine Presets.h).
    // A preset never changes Pitch Snap, Scale or Key. It does set the locks made by hand.
    int getNumPrograms() override { return harmonicstold::presets::kNumPresets; }
    int getCurrentProgram() override { return program.load(); }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int i) override { return harmonicstold::presets::name (juce::jlimit (0, getNumPrograms() - 1, i)); }
    void changeProgramName (int, const juce::String&) override {}

    // Saved with the project: every control, the preset chosen last, the zoom, and the locks made by hand.
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }
    harmonicstold::Params readParams() const;                         // what the engine is given
    harmonicstold::Engine& getEngine() { return engine; }

    // The panel's zoom (saved with the project). Index into kZooms.
    static constexpr int kNumZooms = 5;
    static constexpr float kZooms[kNumZooms] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
    static constexpr int kDefaultZoom = 1;
    int getZoom() const { return zoom.load(); }
    void setZoom (int z) { zoom = juce::jlimit (0, kNumZooms - 1, z); }

private:
    void handleMidi (const juce::MidiMessage&);

    juce::AudioProcessorValueTreeState apvts;
    harmonicstold::Engine engine;
    std::vector<std::atomic<float>*> values;              // the controls' current values, in the order of HtParams::bindings()
    std::atomic<int> zoom { kDefaultZoom }, program { 0 };
    std::atomic<bool> resetWanted { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmonicsToldAudioProcessor)
};
