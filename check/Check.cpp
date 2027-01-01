// HarmonicsToldCheck: runs the plugin layer without a host.
//
//   1. The list of controls is exactly the stored one (golden/layout-0.1.0.txt: ids, order, version, ranges, defaults,
//      menu lists). From 0.1.0 on nothing may be renamed, reordered, re-ranged or removed; new controls only at the end.
//   2. Saved projects: this version's state comes back exactly (with the zoom, the preset and the locks made by hand), and a
//      project saved by every earlier version (golden/state-<version>.xml, written once by that version) loads as it was.
//   3. The programs (Preset menu): each sets exactly what the engine's Presets.h says, and none touches Snap, Scale or Key.
//   4. Playing as Logic does: it drones with no note, a bounce is the same every time, MIDI, mono, bypass of odd blocks.
//   5. The panel: opens at every zoom with the right window size; the title fits between its ornaments (measured in the drawn
//      pixels); every text fits, none touches another or a control; no controls overlap; every control of the list is there;
//      the right things are dimmed; buttons, step lamps, bars and menus work; the harmonics and the notes are shown live.
//   6. Drawing: the fixed artwork is a stored picture; the live update costs much less than drawing the whole panel.
//   7. Heavy random automation through the plugin stays finite and never passes the limiter.  8. CPU of the plugin layer.
//
// The build workflow runs it on every push and fails if any check fails. "--snapshot <folder>" writes panel pictures.

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include <harmonicstold/Presets.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <vector>

using namespace harmonicstold;

static int checks = 0, failures = 0;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond);          \
            std::printf (__VA_ARGS__);                                     \
            std::printf ("\n");                                            \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

static constexpr int kShippedControls = 71;                   // 0.1.0
static const char* const kVersions[] = { "0.1.0" };           // every version whose saved state is stored in golden/
static constexpr int kGoldenPreset = 5;                       // the preset chosen in state-0.1.0.xml (then every control moved)
static constexpr uint32_t kGoldenLocks = 0x00A0F1u;

static std::vector<juce::RangedAudioParameter*> allParams (HarmonicsToldAudioProcessor& proc)
{
    std::vector<juce::RangedAudioParameter*> v;
    for (auto* base : proc.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base))
            v.push_back (p);
    return v;
}

static float realValue (juce::RangedAudioParameter* p) { return p->convertFrom0to1 (p->getValue()); }
static void setReal (juce::RangedAudioParameter* p, float v) { p->setValueNotifyingHost (p->convertTo0to1 (v)); }
static juce::RangedAudioParameter* param (HarmonicsToldAudioProcessor& proc, const char* id)
{
    return dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
}
static void set (HarmonicsToldAudioProcessor& proc, const char* id, float v) { setReal (param (proc, id), v); }

// ------------------------------------------------------------------------------------------------ 1. the control list

static juce::StringArray dumpLayout (HarmonicsToldAudioProcessor& proc)
{
    juce::StringArray lines;
    int i = 0;
    for (auto* p : allParams (proc))
    {
        const auto& r = p->getNormalisableRange();
        juce::String line;
        line << i++ << " " << p->paramID << " v" << p->getVersionHint() << " | " << p->getName (100)
             << " | range " << juce::String (r.start, 4) << ".." << juce::String (r.end, 4) << " step " << juce::String (r.interval, 4)
             << " skew " << juce::String (r.skew, 4)
             << " | default " << juce::String (p->convertFrom0to1 (p->getDefaultValue()), 4);
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) line << " | choices " << c->choices.joinIntoString (";");
        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) line << " | switch";
        lines.add (line);
    }
    return lines;
}

static void testControlList (HarmonicsToldAudioProcessor& proc, const juce::File& goldenDir)
{
    const auto now = dumpLayout (proc);
    juce::StringArray old;
    old.addLines (goldenDir.getChildFile ("layout-0.1.0.txt").loadFileAsString());
    old.removeEmptyStrings();
    CHECK (old.size() == kShippedControls, "reference list has %d controls", old.size());
    CHECK (now.size() >= old.size(), "control count %d is smaller than the shipped %d", now.size(), old.size());
    int same = 0;
    for (int i = 0; i < old.size() && i < now.size(); ++i)
    {
        if (old[i] == now[i]) ++same;
        else std::printf ("control %d differs:\n   shipped: %s\n   now:     %s\n", i, old[i].toRawUTF8(), now[i].toRawUTF8());
    }
    CHECK (same == old.size(), "%d of %d controls identical to 0.1.0 (ids, order, version, range, default, menus)", same, old.size());
    for (int i = old.size(); i < now.size(); ++i)
        CHECK (now[i].contains (" v2 "), "control added after 0.1.0 must be version 2: %s", now[i].toRawUTF8());
    // ids: no hyphens, spaces or accents
    for (auto* p : allParams (proc))
        CHECK (p->paramID.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"), "id %s", p->paramID.toRawUTF8());
    std::printf ("control list: %d controls, first %d identical to 0.1.0\n", now.size(), same);
}

// Written once per version (an existing file is never replaced): the control list of 0.1.0, and a saved state in the
// shape this version writes, a preset chosen and then every control at a random value.
static void writeGolden (const juce::File& goldenDir)
{
    goldenDir.createDirectory();
    const auto list = goldenDir.getChildFile ("layout-0.1.0.txt");
    if (! list.existsAsFile() && juce::String (JucePlugin_VersionString) == "0.1.0")
    {
        HarmonicsToldAudioProcessor proc;
        list.replaceWithText (dumpLayout (proc).joinIntoString ("\n") + "\n", false, false, "\n");
        std::printf ("wrote %s\n", list.getFullPathName().toRawUTF8());
    }
    const auto f = goldenDir.getChildFile (juce::String ("state-") + JucePlugin_VersionString + ".xml");
    if (f.existsAsFile()) { std::printf ("%s exists: not replaced\n", f.getFullPathName().toRawUTF8()); return; }
    HarmonicsToldAudioProcessor proc;
    proc.setCurrentProgram (kGoldenPreset);
    std::mt19937 g (2026u);
    for (auto* p : allParams (proc))
        p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
    proc.setZoom (3);
    proc.getEngine().setHandLocks (kGoldenLocks);
    juce::MemoryBlock block;
    proc.getStateInformation (block);
    if (auto xml = juce::AudioProcessor::getXmlFromBinary (block.getData(), (int) block.getSize()))
    {
        xml->writeTo (f);
        std::printf ("wrote %s\n", f.getFullPathName().toRawUTF8());
    }
}

// ------------------------------------------------------------------------------------------------ 2. saved projects

static void compareAll (HarmonicsToldAudioProcessor& a, HarmonicsToldAudioProcessor& b, const char* what)
{
    auto pa = allParams (a), pb = allParams (b);
    CHECK (pa.size() == pb.size(), "%s: control count", what);
    int different = 0;
    for (size_t i = 0; i < pa.size() && i < pb.size(); ++i)
        if (std::fabs (realValue (pa[i]) - realValue (pb[i])) > 1.0e-4f)
        {
            ++different;
            std::printf ("  %s: %s is %g, expected %g\n", what, pa[i]->paramID.toRawUTF8(), realValue (pb[i]), realValue (pa[i]));
        }
    CHECK (different == 0, "%s: %d controls changed", what, different);
}

static void testSavedProjects (const juce::File& goldenDir)
{
    // This version: every control random, a zoom chosen
    {
        HarmonicsToldAudioProcessor a;
        std::mt19937 g (31u);
        for (auto* p : allParams (a)) p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
        a.setZoom (4);
        a.getEngine().setHandLocks (0x123456u);
        juce::MemoryBlock block;
        a.getStateInformation (block);
        HarmonicsToldAudioProcessor b;
        b.setStateInformation (block.getData(), (int) block.getSize());
        compareAll (a, b, "project saved by this version");
        CHECK (b.getZoom() == 4, "zoom saved with the project (%d)", b.getZoom());
        CHECK (b.getEngine().handLocks() == 0x123456u, "locks saved with the project (%x)", b.getEngine().handLocks());
    }
    // Every earlier version: its stored state file, loaded control by control
    for (const char* version : kVersions)
    {
        const auto f = goldenDir.getChildFile (juce::String ("state-") + version + ".xml");
        auto xml = juce::XmlDocument::parse (f);
        CHECK (xml != nullptr, "stored state of %s exists (%s)", version, f.getFullPathName().toRawUTF8());
        if (xml == nullptr) continue;
        juce::MemoryBlock block;
        juce::AudioProcessor::copyXmlToBinary (*xml, block);
        HarmonicsToldAudioProcessor loaded;
        loaded.setStateInformation (block.getData(), (int) block.getSize());
        int checked = 0, wrong = 0;
        for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
        {
            auto* p = param (loaded, e->getStringAttribute ("id").toRawUTF8());
            if (p == nullptr) { ++wrong; std::printf ("  %s: control %s is gone\n", version, e->getStringAttribute ("id").toRawUTF8()); continue; }
            ++checked;
            const float want = (float) e->getDoubleAttribute ("value");
            if (std::fabs (realValue (p) - want) > 1.0e-4f) { ++wrong; std::printf ("  %s: %s is %g, saved %g\n", version, p->paramID.toRawUTF8(), realValue (p), want); }
        }
        CHECK (checked >= kShippedControls && wrong == 0, "project saved by %s: %d controls restored, %d wrong", version, checked, wrong);
        CHECK (loaded.getZoom() == (xml->hasAttribute ("zoom") ? xml->getIntAttribute ("zoom") : HarmonicsToldAudioProcessor::kDefaultZoom), "%s: zoom", version);
        // the Preset menu shows the preset that was chosen
        CHECK (loaded.getCurrentProgram() == kGoldenPreset, "%s: the Preset menu shows %d (%d)", version, kGoldenPreset, loaded.getCurrentProgram());
        CHECK (loaded.getEngine().handLocks() == kGoldenLocks, "%s: locks %x", version, loaded.getEngine().handLocks());
        std::printf ("saved project of %s: %d controls restored exactly\n", version, checked);
    }
    HarmonicsToldAudioProcessor fresh;
    CHECK (fresh.getZoom() == HarmonicsToldAudioProcessor::kDefaultZoom && HarmonicsToldAudioProcessor::kZooms[fresh.getZoom()] == 1.0f, "default zoom 100%%");
}

// ------------------------------------------------------------------------------------------------ 3. presets

static int differences (const Params& a, const Params& b, bool withPlayers)
{
    int n = 0;
    for (const auto& x : HtParams::bindings())
        if ((withPlayers || ! x.isPlayers()) && std::fabs (x.get (a) - x.get (b)) > 2.0e-3f * std::max (1.0f, std::fabs (x.get (a)))) ++n;
    return n;
}

static void testPresets()
{
    {
        HarmonicsToldAudioProcessor proc;
        CHECK (HtParams::bindings().size() == allParams (proc).size(), "every control is bound to a setting");
        size_t i = 0;
        for (auto* p : allParams (proc)) { CHECK (p->paramID == HtParams::bindings()[i].id, "control %d is %s", (int) i, p->paramID.toRawUTF8()); ++i; }
        CHECK (differences (Params(), proc.readParams(), true) == 0, "the control defaults are the engine's first-load settings");
        // each control moves its own setting and no other
        int wrong = 0;
        i = 0;
        for (auto* p : allParams (proc))
        {
            const auto before = proc.readParams();
            p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
            const auto after = proc.readParams();
            for (size_t k = 0; k < HtParams::bindings().size(); ++k)
                if ((HtParams::bindings()[k].get (before) != HtParams::bindings()[k].get (after)) != (k == i)) ++wrong;
            ++i;
        }
        CHECK (wrong == 0, "%d settings moved by the wrong control", wrong);
    }
    int wrong = 0;
    for (int i = 0; i < presets::kNumPresets; ++i)
    {
        HarmonicsToldAudioProcessor proc;
        CHECK (proc.getProgramName (i) == presets::name (i) && proc.getNumPrograms() == presets::kNumPresets, "program %d is %s", i, presets::name (i));
        std::mt19937 g (200u + (unsigned) i);
        for (auto* p : allParams (proc)) p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
        const Params before = proc.readParams();
        proc.setCurrentProgram (i);
        const Params got = proc.readParams();
        const bool kept = got.snap == before.snap && got.scale == before.scale && got.key == before.key;
        if (differences (presets::get (i), got, false) != 0 || ! kept || proc.getCurrentProgram() != i || proc.getEngine().handLocks() != presets::locks (i))
            if (++wrong < 5) std::printf ("  preset %s: %d values wrong, Snap/Scale/Key %s\n", presets::name (i), differences (presets::get (i), got, false), kept ? "kept" : "CHANGED");
    }
    CHECK (wrong == 0, "%d presets set the wrong values or touch Snap, Scale or Key", wrong);
    std::printf ("presets: %d programs, each sets its values and locks, none touches Snap, Scale or Key\n", presets::kNumPresets);
}

// ------------------------------------------------------------------------------------------------ 4. playing as Logic does

struct Head : public juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setBpm (bpm);
        i.setPpqPosition (ppq);
        i.setIsPlaying (playing);
        i.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
        return i;
    }
};

struct Runner
{
    HarmonicsToldAudioProcessor proc;
    Head head;
    double rate;
    int block, channels;
    juce::AudioBuffer<float> buffer { 2, 1 };
    juce::MidiBuffer midi;
    std::vector<float> out;

    explicit Runner (double sr = 48000.0, int blockSize = 256, bool mono = false) : rate (sr), block (blockSize), channels (mono ? 1 : 2)
    {
        if (mono)
        {
            auto layout = proc.getBusesLayout();
            layout.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
            CHECK (proc.setBusesLayout (layout), "mono output is accepted");
        }
        proc.setPlayHead (&head);
        proc.setRateAndBufferSizeDetails (sr, blockSize);
        proc.prepareToPlay (sr, blockSize);
        buffer.setSize (channels, blockSize);
    }
    void noteOn (int note, int sample = 0, int vel = 100) { midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) vel), sample); }
    void noteOff (int note, int sample = 0) { midi.addEvent (juce::MidiMessage::noteOff (1, note), sample); }
    void run (int blocks)
    {
        for (int b = 0; b < blocks; ++b)
        {
            buffer.clear();
            proc.processBlock (buffer, midi);
            midi.clear();
            if (head.playing) head.ppq += block / rate * head.bpm / 60.0;
            const float* l = buffer.getReadPointer (0);
            out.insert (out.end(), l, l + block);
        }
    }
};

static double rmsOf (const std::vector<float>& v, size_t from, size_t to)
{
    double a = 0.0;
    for (size_t i = from; i < to && i < v.size(); ++i) a += (double) v[i] * v[i];
    return std::sqrt (a / (double) std::max<size_t> (1, to - from));
}
static bool finiteAndBounded (const std::vector<float>& v, double limit, double& maxAbs)
{
    maxAbs = 0.0;
    for (float x : v) { if (! std::isfinite (x)) return false; maxAbs = std::max (maxAbs, (double) std::fabs (x)); }
    return maxAbs < limit;
}

static void testPlaying()
{
    // No note, Logic stopped: it drones
    {
        Runner r;
        r.run (200);
        const double db = 20.0 * std::log10 (rmsOf (r.out, 24000, r.out.size()));
        CHECK (db > -30.0 && db < -10.0, "first load, no note: %.1f dB RMS", db);
        std::printf ("first load: drones with no note at %.1f dB RMS\n", db);
    }
    // Two bounces of the same bars, the second after playing around: the same samples
    {
        auto bounce = [] (bool before)
        {
            Runner r;
            r.proc.setCurrentProgram (9);
            r.run (4);
            if (before) { r.noteOn (70); r.run (90); r.noteOff (70); r.run (30); }
            r.proc.setNonRealtime (true);
            r.out.clear();
            r.head.playing = true;
            r.head.ppq = 16.0;
            r.run (400);
            return r.out;
        };
        const auto a = bounce (false), b = bounce (true);
        CHECK (a == b, "two bounces of the same bars are identical");
    }
    // Env: a note starts where it is in the block (to within the engine's 16-sample grid)
    {
        Runner r (48000.0, 512);
        set (r.proc, "ampMode", 1.0f);
        r.run (20);
        r.out.clear();
        r.noteOn (60, 300);
        r.run (2);
        CHECK (rmsOf (r.out, 0, 300) < 1.0e-7 && rmsOf (r.out, 400, 1000) > 0.003, "a note at sample 300: silent before (%g), sounding after (%g)", rmsOf (r.out, 0, 300), rmsOf (r.out, 400, 1000));
    }
    // A key sets the tonic, pitch bend arrives
    {
        Runner r;
        r.noteOn (67);
        r.run (40);
        CHECK (std::fabs (r.proc.getEngine().shown().voice[0].load() - 67.0f) < 0.01f, "key 67 sets the tonic");
        r.midi.addEvent (juce::MidiMessage::pitchWheel (1, 16383), 0);
        r.run (60);
        CHECK (std::fabs (r.proc.getEngine().shown().voice[0].load() - 69.0f) < 0.02f, "pitch bend (%.2f)", r.proc.getEngine().shown().voice[0].load());
    }
    // Mono, long and empty blocks
    {
        Runner r (48000.0, 256, true);
        r.run (60);
        CHECK (rmsOf (r.out, 4800, r.out.size()) > 0.01, "mono output sounds");
        Runner s (48000.0, 64);
        juce::AudioBuffer<float> big (2, 4000), none (2, 0);
        juce::MidiBuffer m;
        big.clear();
        s.proc.processBlock (big, m);
        s.proc.processBlock (none, m);
        CHECK (big.getMagnitude (0, 0, 4000) > 0.01f && std::isfinite (big.getSample (0, 3999)), "an over-long block plays");
    }
    std::printf ("playing: bounces identical, notes, bend, mono and odd blocks work\n");
}

// ------------------------------------------------------------------------------------------------ 5. the panel

static void collect (juce::Component& c, std::vector<juce::Component*>& out)
{
    out.push_back (&c);
    for (auto* child : c.getChildren()) collect (*child, out);
}

static std::vector<juce::Component*> controlsOf (HarmonicsToldPanel& panel)
{
    std::vector<juce::Component*> controls;
    for (auto* c : panel.getChildren())
        if (c != &panel.getBackdrop())
            controls.push_back (c);
    return controls;
}

// Texts: on the panel, none touching another, none on a control. Returns how many texts there are.
static int checkTexts (HarmonicsToldPanel& panel, const char* what)
{
    using namespace HtStyle;
    const auto boxes = panel.textBoxes();
    int outside = 0, touching = 0, onControl = 0;
    auto show = [] (const juce::Rectangle<float>& r) { return r.toString(); };
    for (size_t i = 0; i < boxes.size(); ++i)
    {
        const auto& b = boxes[i];
        if (b.getX() < 4.0f || b.getRight() > (float) panelW - 4.0f || b.getY() < 0.0f || b.getBottom() > (float) panelH) ++outside;
        for (size_t j = i + 1; j < boxes.size(); ++j)
            if (b.reduced (0.3f).intersects (boxes[j].reduced (0.3f)))
                if (++touching < 8) std::printf ("  %s: texts touch: %s and %s\n", what, show (b).toRawUTF8(), show (boxes[j]).toRawUTF8());
        for (auto* c : controlsOf (panel))
        {
            const auto r = c->getBounds().toFloat();
            bool hit;
            if (dynamic_cast<HtKnob*> (c) != nullptr)
            {
                const auto m = r.getCentre();
                const float ring = r.getWidth() * 0.5f - 2.0f;
                const auto near = b.getConstrainedPoint (m);
                hit = near.getDistanceFrom (m) < ring - 0.5f;
            }
            else
                hit = b.reduced (0.3f).intersects (r.reduced (1.0f));
            if (hit && ++onControl < 8)
                std::printf ("  %s: text %s lies on control %s %s\n", what, show (b).toRawUTF8(), c->getName().toRawUTF8(), c->getBounds().toString().toRawUTF8());
        }
    }
    CHECK (outside == 0 && touching == 0 && onControl == 0, "%s: %d texts: %d off the panel, %d pairs touching, %d on a control",
           what, (int) boxes.size(), outside, touching, onControl);
    return (int) boxes.size();
}

static void testPanel()
{
    using namespace HtStyle;
    const float w = titleWidth();
    CHECK (w > 60.0f && w <= titleRight - titleLeft, "title width %.1f fits the title area (%.0f)", w, titleRight - titleLeft);
    std::printf ("title \"HARMONICS TOLD\": %.1f of %.0f panel units\n", w, titleRight - titleLeft);

    // Every zoom: window size, and the title in the drawn pixels
    for (int z = 0; z < HarmonicsToldAudioProcessor::kNumZooms; ++z)
    {
        HarmonicsToldAudioProcessor proc;
        proc.setZoom (z);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        const float s = HarmonicsToldAudioProcessor::kZooms[z];
        CHECK (ed->getWidth() == juce::roundToInt (panelW * s) && ed->getHeight() == juce::roundToInt (panelH * s),
               "zoom %.0f%%: window %d x %d", s * 100.0f, ed->getWidth(), ed->getHeight());
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        CHECK (img.isValid() && img.getWidth() == ed->getWidth(), "zoom %.0f%%: the panel draws", s * 100.0f);
        int spill = 0, inside = 0;
        for (int y = (int) (10 * s); y < (int) (40 * s); ++y)
        {
            for (int x = (int) std::ceil (titleLeft * s); x < (int) (titleRight * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++inside;
            for (int x = (int) std::ceil ((ornamentLeftEnd + 4.5f) * s); x < (int) ((titleLeft - 0.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
            for (int x = (int) std::ceil ((titleRight + 0.5f) * s); x < (int) ((ornamentRightStart - 4.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
        }
        CHECK (inside > 60 && spill == 0, "zoom %.0f%%: title drawn inside its ornaments (%d lit pixels inside, %d outside)", s * 100.0f, inside, spill);
    }

    HarmonicsToldAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> edBase (proc.createEditor());
    auto* ed = dynamic_cast<HarmonicsToldAudioProcessorEditor*> (edBase.get());
    if (ed == nullptr) { CHECK (false, "the panel opens"); return; }
    auto& panel = ed->getPanel();
    CHECK (panel.getBackdrop().getCachedComponentImage() != nullptr, "the panel's fixed artwork is stored as a picture");
    const int texts = checkTexts (panel, "first load");

    // Controls: inside the panel, not overlapping, labels and menu entries fit
    std::vector<juce::Component*> all;
    collect (panel, all);
    int menus = 0, tooWide = 0, switches = 0, notFit = 0, outside = 0, overlapping = 0;
    const auto controls = controlsOf (panel);
    for (auto* c : controls)
    {
        if (c->getX() < 0 || c->getY() < 0 || c->getRight() > panelW || c->getBottom() > panelH) ++outside;
        if (auto* cb = dynamic_cast<juce::ComboBox*> (c))
        {
            ++menus;
            const float room = HtLookAndFeel::menuTextRoom (*cb);
            for (int i = 0; i < cb->getNumItems(); ++i)
            {
                const float t = widthOf (cb->getItemText (i), menuFont());
                if (t > room && ++tooWide < 4) std::printf ("  menu text too wide: %s (%.1f of %.1f)\n", cb->getItemText (i).toRawUTF8(), t, room);
            }
        }
        if (auto* sg = dynamic_cast<HtSegments*> (c))
        {
            ++switches;
            if (! sg->labelsFit() && ++notFit < 4) std::printf ("  switch labels do not fit: %s\n", sg->getLabels().joinIntoString (",").toRawUTF8());
        }
    }
    for (size_t i = 0; i < controls.size(); ++i)
        for (size_t j = i + 1; j < controls.size(); ++j)
            if (controls[i]->getBounds().intersects (controls[j]->getBounds()))
                if (++overlapping < 6) std::printf ("  controls overlap: %s (%s) and %s (%s)\n",
                    controls[i]->getName().toRawUTF8(), controls[i]->getBounds().toString().toRawUTF8(),
                    controls[j]->getName().toRawUTF8(), controls[j]->getBounds().toString().toRawUTF8());
    CHECK (outside == 0, "%d controls outside the panel", outside);
    CHECK (overlapping == 0, "%d pairs of controls overlap", overlapping);
    CHECK (tooWide == 0, "%d menu entries too wide (of %d menus)", tooWide, menus);
    CHECK (notFit == 0, "%d switches whose labels do not fit (of %d)", notFit, switches);
    std::printf ("panel: %d texts and %d controls, none touching or overlapping; %d menus and %d switches whose texts all fit\n",
                 texts, (int) controls.size(), menus, switches);

    // Every control of the list is on the panel
    int missing = 0;
    for (auto* p : allParams (proc))
        if (panel.findControl (p->paramID) == nullptr && ++missing < 5) std::printf ("  not on the panel: %s\n", p->paramID.toRawUTF8());
    CHECK (missing == 0, "%d controls not on the panel", missing);

    auto lit = [&] (const char* id) { return HtStyle::dimOf (*panel.findControl (id)) > 0.99f; };
    auto value = [&] (const char* id) { return realValue (param (proc, id)); };
    auto shown = [&] (const char* id) { return panel.shownText (id).trimCharactersAtEnd ("\n"); };
    auto choose = [&] (const char* id, float v) { set (proc, id, v); panel.tickNow(); };
    auto play = [&] (int blocks)
    {
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer m;
        for (int i = 0; i < blocks; ++i) { b.clear(); proc.processBlock (b, m); }
        panel.tickNow();
    };
    proc.prepareToPlay (48000.0, 512);
    play (20);

    // Dimming
    CHECK (lit ("hLock") && lit ("fmRatio") && ! lit ("fmRate") && ! lit ("dLength") && ! lit ("dStep1") && ! lit ("hStep1") && ! lit ("envAttack") && ! lit ("degMoveRate") && lit ("cenMoveRate"),
           "dimmed at first load: what does nothing");
    choose ("ampMode", 1.0f);  CHECK (lit ("envAttack") && lit ("velocity") && lit ("envFrom"), "Env wakes the envelope");
    choose ("envFrom", 1.0f);  CHECK (! lit ("velocity") && lit ("envRelease"), "started by Degree: no velocity");
    choose ("dClock", 6.0f);   CHECK (lit ("dLength") && lit ("dStep1"), "a clock wakes the D-Gate pattern");
    choose ("hClock", 6.0f);   CHECK (lit ("hStep1") && lit ("hClearEvery"), "a clock wakes the H-Lock pattern");
    choose ("fmTrack", 1.0f);  CHECK (lit ("fmRate") && ! lit ("fmRatio"), "FM in Hz: Rate instead of Ratio");
    choose ("mode", 2.0f);     CHECK (! lit ("fmDepth") && ! lit ("hLock") && ! lit ("hStep1") && lit ("dStep1"), "Spiraltone uses neither FM nor locks");
    play (30);
    CHECK (shown ("interval").contains ("oct/s") && shown ("centroid").endsWith ("st") && panel.shownText ("notes").contains ("falling"), "Spiraltone: %s, %s", shown ("interval").toRawUTF8(), shown ("centroid").toRawUTF8());
    checkTexts (panel, "Spiraltone");
    choose ("mode", 1.0f);
    play (30);
    CHECK (shown ("interval") == "minor" && panel.shownText ("notes").contains ("shift register"), "Shift register: Interval picks the %s set", shown ("interval").toRawUTF8());
    checkTexts (panel, "Shift register");
    proc.setCurrentProgram (0);
    play (30);

    // The notes and the harmonics, live
    CHECK (panel.shownText ("notes").startsWith ("I|major|root position|C3   E3   G3|noise C3"), "the notes: %s", panel.shownText ("notes").toRawUTF8());
    choose ("degree", 4.0f / 7.0f);
    play (30);
    CHECK (panel.shownText ("notes").startsWith ("V|major|root position|G3   B3   D4"), "Degree +4: %s", panel.shownText ("notes").toRawUTF8());
    CHECK (shown ("degree") == "V (+4)", "under the knob: %s", shown ("degree").toRawUTF8());
    choose ("interval", 0.8f);
    play (60);
    CHECK (panel.shownText ("notes").startsWith ("+7 st||unison|G3   G3   G3"), "unison: %s", panel.shownText ("notes").toRawUTF8());
    choose ("degree", 0.0f);
    choose ("interval", 0.33f);
    {
        auto& bars = panel.getBars();
        const auto before = panel.shownText ("harmonics");
        bars.onClick (bars.barAt (5.5f / 24.0f * (float) bars.getWidth()));
        play (10);
        CHECK (proc.getEngine().liveLocks() == (1u << 5) && proc.getEngine().handLocks() == (1u << 5) && panel.shownText ("harmonics") != before, "a click on bar 6 locks harmonic 6");
        bars.onClick (5);
        play (10);
        CHECK (proc.getEngine().liveLocks() == 0, "a second click frees it");
        choose ("centroid", 2.0f / 23.0f);
        auto press = [&] (const char* id)
        {
            auto* b = dynamic_cast<HtButton*> (panel.findControl (id));
            CHECK (b != nullptr, "button %s", id);
            if (b == nullptr) return;
            b->press(); play (4);
            CHECK (b->isDown() && value (id) == 1.0f, "%s is on while it is held", id);
            b->release(); play (4);
            CHECK (! b->isDown() && value (id) == 0.0f, "... and off when let go");
        };
        press ("hLock");
        CHECK (proc.getEngine().handLocks() == (1u << 2), "H-Lock locks the harmonic under Centroid (%x)", proc.getEngine().handLocks());
        press ("hClear");
        CHECK (proc.getEngine().handLocks() == 0, "Clear clears");
    }
    // Step lamps
    if (auto* s = dynamic_cast<HtStep*> (panel.findControl ("dStep2")))
    {
        s->click();
        CHECK (value ("dStep2") == 1.0f && s->isLit(), "a click lights a step");
        s->click();
        CHECK (value ("dStep2") == 0.0f && ! s->isLit(), "another click puts it out");
    }
    else CHECK (false, "step lamps exist");

    // The longest values still fit: every knob at each end and in the middle of its decimals, in every mode
    for (int mode = 0; mode < 3; ++mode)
        for (const float at : { 0.0f, 0.123f, 0.457f, 0.7f, 0.987f, 1.0f })
        {
            for (auto* p : allParams (proc))
                if (dynamic_cast<juce::AudioParameterFloat*> (p) != nullptr) p->setValueNotifyingHost (at);
            set (proc, "mode", (float) mode);
            for (const char* id : { "degMoveClock", "intMoveClock", "cenMoveClock", "fluMoveClock" }) set (proc, id, 0.0f);
            play (40);
            checkTexts (panel, ("every knob at " + juce::String (at) + ", mode " + juce::String (mode)).toRawUTF8());
        }
    for (int d = -14; d <= 14; ++d)
    {
        proc.setCurrentProgram (0);
        set (proc, "degree", (float) d / 7.0f);
        set (proc, "pitchScale", (float) (d + 14));
        play (30);
        checkTexts (panel, "every Degree");
    }
    set (proc, "pitchScale", 0.0f);

    // The Preset menu, and every preset's texts
    {
        auto& pm = panel.getPresetMenu();
        pm.setSelectedId (8, juce::sendNotificationSync);          // Broken Arpeggios
        CHECK (proc.getCurrentProgram() == 7 && value ("mode") == 1.0f, "choosing Broken Arpeggios applies it");
        for (int i = presets::kNumPresets - 1; i >= 0; --i)
        {
            proc.setCurrentProgram (i);
            play (30);
            CHECK (pm.getText() == presets::name (i), "the Preset menu follows (%s)", pm.getText().toRawUTF8());
            checkTexts (panel, presets::name (i));
        }
    }
    // Closed menus say what is chosen in words
    for (const char* id : { "pitchScale", "pitchSnap" })
        if (auto* cb = dynamic_cast<juce::ComboBox*> (panel.findControl (id)))
        {
            CHECK (cb->getText().endsWith (" Off"), "closed menu reads %s", cb->getText().toRawUTF8());
            choose (id, 1.0f);
            CHECK (! cb->getText().endsWith (" Off") && cb->getText().isNotEmpty(), "and follows (%s)", cb->getText().toRawUTF8());
            choose (id, 0.0f);
            CHECK (cb->getText().endsWith (" Off"), "and back");
        }
    if (auto* cb = dynamic_cast<juce::ComboBox*> (panel.findControl ("fmRatio")))
        CHECK (cb->getText() == juce::String::fromUTF8 ("\xc3\x97 2"), "the FM ratio reads %s", cb->getText().toRawUTF8());
    auto& zoom = panel.getZoomMenu();
    CHECK (zoom.getNumItems() == 5 && zoom.getItemText (1) == "100%", "Zoom menu: %d entries", zoom.getNumItems());
    zoom.setSelectedId (4, juce::sendNotificationSync);
    CHECK (proc.getZoom() == 3 && ed->getWidth() == juce::roundToInt (panelW * 1.5f), "choosing Zoom 150%% resizes the window (%d)", ed->getWidth());
}

// ------------------------------------------------------------------------------------------------ 6. drawing cost

static void testDrawingCost()
{
    for (const int z : { 1, 4 })
    {
        Runner r (48000.0, 512);
        r.proc.setCurrentProgram (9);               // Locked Choir: the harmonics move all the time
        r.proc.setZoom (z);
        r.head.playing = true;
        std::unique_ptr<juce::AudioProcessorEditor> edBase (r.proc.createEditor());
        auto* ed = dynamic_cast<HarmonicsToldAudioProcessorEditor*> (edBase.get());
        if (ed == nullptr) { CHECK (false, "the panel opens"); return; }
        const float s = HarmonicsToldAudioProcessor::kZooms[z];
        auto& panel = ed->getPanel();
        r.run (40); panel.tickNow();
        r.run (3);  panel.tickNow();                // about a thirtieth of a second later
        const auto areas = panel.lastTickAreas();
        CHECK (areas.size() >= 1 && areas.size() <= 12, "zoom %.0f%%: a tick redraws %d of %d live parts", s * 100.0f, areas.size(), panel.liveAreas().size());
        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
        juce::RectangleList<int> live;
        for (const auto& a : areas) live.add (a.toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
        auto timeIt = [&] (bool liveOnly, int n)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i)
            {
                juce::Graphics g (img);
                if (liveOnly) g.reduceClipRegion (live);
                ed->paintEntireComponent (g, true);
            }
            return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / n;
        };
        auto& backdrop = panel.getBackdrop();
        backdrop.setBufferedToImage (false);
        timeIt (false, 3);
        const double whole = timeIt (false, 20);
        backdrop.setBufferedToImage (true);
        timeIt (true, 3);
        const double tick = timeIt (true, 60);
        std::printf ("drawing at zoom %.0f%%: live update %.2f ms (%d parts), whole panel every time %.2f ms\n", s * 100.0f, tick, areas.size(), whole);
        CHECK (tick < 0.6 * whole && tick < 8.0, "zoom %.0f%%: the live update takes %.2f ms, the whole panel %.2f ms", s * 100.0f, tick, whole);
    }
}

// ------------------------------------------------------------------------------------------------ 7. automation, 8. CPU

static void testAutomation()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        Runner r (rate, 512);
        std::mt19937 g (77u + (unsigned) rate);
        auto ps = allParams (r.proc);
        for (int b = 0; b < 500; ++b)
        {
            for (auto* p : ps)
                if (std::uniform_int_distribution<int> (0, 5) (g) == 0)
                    p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
            if (b % 7 == 0) r.noteOn (36 + (int) (g() % 49), 100);
            if (b % 11 == 0) r.noteOff (36 + (int) (g() % 49), 200);
            if (b % 37 == 0) r.proc.setCurrentProgram ((b / 37) % presets::kNumPresets);
            if (b % 23 == 0) { r.head.playing = ! r.head.playing; r.head.ppq = (double) (g() % 32); }
            if (b % 41 == 0) r.proc.reset();
            r.run (1);
        }
        double mx;
        CHECK (finiteAndBounded (r.out, 0.9, mx), "automation at %.0f Hz: finite, max %g", rate, mx);
        std::printf ("heavy automation through the plugin, every control, %.0f Hz: max output %.3f\n", rate, mx);
    }
}

static void testCpu()
{
    Runner r (48000.0, 512);
    r.proc.setCurrentProgram (9);
    r.head.playing = true;
    r.run (20);
    const auto t0 = std::chrono::steady_clock::now();
    const int blocks = (int) (8.0 * 48000.0 / 512.0);
    for (int b = 0; b < blocks; ++b) { r.buffer.clear(); r.proc.processBlock (r.buffer, r.midi); }
    const double c = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 8.0 * 100.0;
    std::printf ("plugin cpu (%% of one core, 48 kHz, 512 block), Locked Choir: %.2f\n", c);
    CHECK (c < 8.0, "the plugin costs %.2f%% (limit 8%%)", c);
}

// ------------------------------------------------------------------------------------------------ pictures

static void writeSnapshots (const juce::File& dir)
{
    dir.createDirectory();
    auto shoot = [&] (const juce::String& name, int preset, int zoom, int blocks, std::function<void (HarmonicsToldAudioProcessor&)> more = {})
    {
        Runner r;
        r.proc.setCurrentProgram (preset);
        if (more) more (r.proc);
        r.proc.setZoom (zoom);
        r.head.playing = true;
        std::unique_ptr<juce::AudioProcessorEditor> editor (r.proc.createEditor());
        for (int b = 0; b < blocks; b += 6)
        {
            r.run (6);
            if (auto* e = dynamic_cast<HarmonicsToldAudioProcessorEditor*> (editor.get())) e->getPanel().tickNow();
        }
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream out (dir.getChildFile (name));
        out.setPosition (0);
        out.truncate();
        png.writeImageToStream (image, out);
    };
    shoot ("panel-first-load-100.png", 0, 1, 60);
    shoot ("panel-locked-choir-200.png", 9, 4, 700);           // the approved draft's setting
    shoot ("panel-spiral-drift-100.png", 8, 1, 300);
    shoot ("panel-broken-arpeggios-125.png", 7, 2, 400);
    shoot ("panel-ascending-run-150.png", 4, 3, 300);
    shoot ("panel-scale-75.png", 10, 0, 300, [] (HarmonicsToldAudioProcessor& p) { set (p, "pitchScale", 13.0f); set (p, "pitchSnap", 1.0f); set (p, "fmTrack", 1.0f); });
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    juce::File goldenDir (HARMONICSTOLD_GOLDEN_DIR);
    for (int i = 1; i < argc; ++i)
    {
        const juce::String a (argv[i]);
        if (a == "--snapshot" && i + 1 < argc) { writeSnapshots (juce::File::getCurrentWorkingDirectory().getChildFile (argv[i + 1])); return 0; }
        if (a == "--write-golden") { writeGolden (goldenDir); return 0; }
    }
    {
        HarmonicsToldAudioProcessor proc;
        testControlList (proc, goldenDir);
    }
    testSavedProjects (goldenDir);
    testPresets();
    testPlaying();
    testPanel();
    testDrawingCost();
    testAutomation();
    testCpu();

    std::printf ("plugin checks: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
