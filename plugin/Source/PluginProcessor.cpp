#include "PluginProcessor.h"
#include "PluginEditor.h"

HarmonicsToldAudioProcessor::HarmonicsToldAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", HtParams::createLayout())
{
    for (const auto& b : HtParams::bindings())
    {
        values.push_back (apvts.getRawParameterValue (b.id));
        jassert (values.back() != nullptr);
    }
}

harmonicstold::Params HarmonicsToldAudioProcessor::readParams() const
{
    harmonicstold::Params p;
    const auto& table = HtParams::bindings();
    for (size_t i = 0; i < table.size(); ++i)
        table[i].set (p, values[i]->load (std::memory_order_relaxed));
    return p;
}

void HarmonicsToldAudioProcessor::setCurrentProgram (int index)
{
    index = juce::jlimit (0, getNumPrograms() - 1, index);
    const auto wanted = harmonicstold::presets::get (index);           // (0, Init: the defaults)
    for (const auto& b : HtParams::bindings())
        if (! b.isPlayers())
            if (auto* p = apvts.getParameter (b.id))
                p->setValueNotifyingHost (p->convertTo0to1 (b.get (wanted)));
    engine.setHandLocks (harmonicstold::presets::locks (index));
    program = index;
}

void HarmonicsToldAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setParams (readParams());
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (juce::roundToInt (engine.latencySamples()));
    resetWanted = false;
}

bool HarmonicsToldAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void HarmonicsToldAudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())                                engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())                          engine.noteOff (m.getNoteNumber());
    else if (m.isPitchWheel())                       engine.pitchBend ((float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f);
    else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff();
}

void HarmonicsToldAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = buffer.getNumChannels(), n = buffer.getNumSamples();
    if (numCh == 0 || n == 0) return;

    engine.setParams (readParams());
    if (resetWanted.exchange (false)) engine.restart();
    {
        double bpm = 120.0, ppq = 0.0, bar = 4.0;
        bool playing = false;
        if (auto* ph = getPlayHead())
            if (const auto pos = ph->getPosition())
            {
                if (const auto t = pos->getBpm()) bpm = *t;
                if (const auto q = pos->getPpqPosition()) { ppq = *q; playing = pos->getIsPlaying(); }
                if (const auto s = pos->getTimeSignature()) bar = s->denominator > 0 ? 4.0 * s->numerator / s->denominator : 4.0;
            }
        engine.setTransport (bpm, playing, ppq, bar, isNonRealtime());
    }

    float* chans[2] = { buffer.getWritePointer (0), buffer.getWritePointer (numCh > 1 ? 1 : 0) };
    const int useCh = numCh > 1 ? 2 : 1;
    auto render = [&] (int from, int to)
    {
        float* seg[2] = { chans[0] + from, chans[1] + from };
        engine.process (seg, useCh, to - from);
    };
    int pos = 0;
    for (const auto meta : midi)            // render up to each MIDI event, then apply it
    {
        const int at = juce::jlimit (0, n, meta.samplePosition);
        if (at > pos) { render (pos, at); pos = at; }
        handleMidi (meta.getMessage());
    }
    if (pos < n) render (pos, n);
    for (int c = 2; c < numCh; ++c) buffer.clear (c, 0, n);
    midi.clear();
}

juce::AudioProcessorEditor* HarmonicsToldAudioProcessor::createEditor()
{
    return new HarmonicsToldAudioProcessorEditor (*this);
}

void HarmonicsToldAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("zoom", zoom.load(), nullptr);
    state.setProperty ("preset", program.load(), nullptr);               // which Preset menu entry was chosen last
    state.setProperty ("locks", (int) engine.handLocks(), nullptr);      // bit 0 = the first harmonic
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        copyXmlToBinary (*xml, destData);
    }
}

void HarmonicsToldAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const auto tree = juce::ValueTree::fromXml (*xml);
            apvts.replaceState (tree);
            if (tree.hasProperty ("zoom")) setZoom ((int) tree["zoom"]);
            program = juce::jlimit (0, getNumPrograms() - 1, (int) tree.getProperty ("preset", 0));
            engine.setHandLocks ((uint32_t) (int) tree.getProperty ("locks", 0));
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new HarmonicsToldAudioProcessor();
}
