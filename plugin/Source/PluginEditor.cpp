#include "PluginEditor.h"
#include <harmonicstold/Chord.h>

using namespace HtStyle;
using J = juce::Justification;
namespace ht = harmonicstold;
namespace chord = harmonicstold::chord;

namespace
{
    // Section geometry (panel units), shared by the controls and the artwork. The numbers are the approved draft's.
    constexpr float kLeft = 14.5f, kWide = 831.0f;
    constexpr float kAY = 54.0f, kAH = 36.0f;                       // preset, mode, variation
    constexpr float kBY = 102.0f, kBH = 164.0f;                     // harmonics, notes
    constexpr float kCY = 280.0f, kCH = 160.0f;                     // pitch, timbre, FM
    constexpr float kDY = 454.0f, kDH = 118.0f, kCol = kWide / 4.0f;    // movement
    constexpr float kEY = 586.0f, kEH = 84.0f;                      // the two patterns
    constexpr float kFY = 684.0f, kFH = 104.0f;                     // mix, envelope, out
    // The bars
    constexpr float kBarX = 40.0f, kBarStep = 22.5f, kBarTop = 122.0f, kBarBase = 232.0f;
    // The ruler of notes: four octaves
    constexpr float kRulerX = 606.0f, kRulerW = 224.0f, kRulerY = 196.0f;

    void frame (juce::Graphics& g, float x, float y, float w, float h, const juce::String& title, float offset = 18.0f)
    {
        g.setColour (gold());
        g.drawRoundedRectangle (x, y, w, h, 10.0f, 0.9f);
        const float tw = widthOf (title, capsFont()), tx = x + offset;
        g.setColour (panel());
        g.fillRect (tx - 6.0f, y - 5.0f, tw + 12.0f, 10.0f);
        textIn (g, title, capsFont(), tx, y + 4.0f, goldText(), J::centredLeft);
    }
    void node (juce::Graphics& g, float x, float y)
    {
        g.setColour (panel());
        g.fillEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f);
        g.setColour (gold());
        g.drawEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f, 0.9f);
    }
    void down (juce::Graphics& g, float x, float y1, float y2)     // a short flow line between two sections
    {
        g.setColour (gold());
        g.fillRect (x - 0.45f, y1, 0.9f, y2 - y1);
        node (g, x, y1);
        node (g, x, y2);
    }
    void across (juce::Graphics& g, float x1, float x2, float y)
    {
        g.setColour (gold());
        g.fillRect (x1, y - 0.45f, x2 - x1, 0.9f);
        node (g, x1, y);
        node (g, x2, y);
    }
    void divider (juce::Graphics& g, float x, float y1, float y2)
    {
        g.setColour (faint());
        g.fillRect (x - 0.25f, y1, 0.5f, y2 - y1);
    }
    void gaps (juce::Graphics& g, const juce::String& s, float x, float y, float size, float spacing, J just, juce::Colour c)
    {
        textIn (g, s, font (size, false, spacing), x, y, c, just);
    }
    float rulerX (float note, int start) { return kRulerX + (note - (float) start) / 48.0f * kRulerW; }
    juce::String dot (const char* a, const char* b) { return juce::String (a) + juce::String::fromUTF8 (" \xc2\xb7 ") + b; }
}

// ================================================================================================ panel

HarmonicsToldPanel::HarmonicsToldPanel (HarmonicsToldAudioProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    using namespace HtParams;
    now = proc.readParams();

    backdrop.setBounds (0, 0, panelW, panelH);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    // ---- header, preset, mode
    for (int i = 0; i < HarmonicsToldAudioProcessor::kNumZooms; ++i)
        zoomMenu.addItem (juce::String (juce::roundToInt (HarmonicsToldAudioProcessor::kZooms[i] * 100.0f)) + "%", i + 1);
    zoomMenu.setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
    zoomMenu.setBounds (772, 16, 74, 20);
    zoomMenu.setName ("Zoom");
    zoomMenu.onChange = [this]
    {
        const int z = zoomMenu.getSelectedId() - 1;
        if (z >= 0 && onZoomChosen) onZoomChosen (z);
    };
    addAndMakeVisible (zoomMenu);

    presetMenu.setName ("Preset");
    for (int i = 0; i < proc.getNumPrograms(); ++i) presetMenu.addItem (proc.getProgramName (i), i + 1);
    presetMenu.setBounds (28, 63, 206, 20);
    presetMenu.onChange = [this]
    {
        const int id = presetMenu.getSelectedId();
        if (id > 0) { proc.setCurrentProgram (id - 1); shownProgram = id - 1; }
    };
    addAndMakeVisible (presetMenu);
    segs (mode, { "Chords", "Shift register", "Spiraltone" }, { 252, 63, 330, 20 });
    menu (variation, "Variation", { 752, 63, 80, 20 });

    // ---- the bars: a click locks a harmonic
    bars.setName ("bars");
    bars.setBounds (juce::Rectangle<float> (kBarX - kBarStep * 0.5f, kBarTop - 3.0f, kBarStep * 24.0f, 131.0f).toNearestInt());
    bars.onClick = [this] (int h) { if (now.mode != ht::ModeSpiral) proc.getEngine().toggleLock (h); };
    addAndMakeVisible (bars);

    // ---- pitch
    knob (tonic, "TONIC", 62, kCY + 53, 27, [this] { return noteText (now.tonic); });
    knob (fine, "FINE", 146, kCY + 53, 18, [this] { return centText (now.fine); });
    knob (degree, "DEGREE", 236, kCY + 53, 27, [this]
    {
        if (now.mode == ht::ModeChords && chord::isTriad (now.interval))
        {
            static const char* const roman[7] = { "I", "ii", "iii", "IV", "V", "vi", "vii" };
            const int s = chord::stepsFor (now.degree, true);
            return juce::String (roman[chord::wrap (s, 7)]) + " (" + (s > 0 ? "+" : "") + juce::String (s) + ")";
        }
        return semitoneText (now.mode == ht::ModeShift ? (int) chord::shiftNote (now.degree, now.interval) : chord::stepsFor (now.degree, false));
    });
    knob (interval, "INTERVAL", 334, kCY + 53, 27, [this]
    {
        if (now.mode == ht::ModeShift) return juce::String (chord::setName (chord::setFor (now.interval)));
        if (now.mode == ht::ModeSpiral)
        {
            const double v = chord::spiralSpeed (now.interval);
            return v == 0.0 ? juce::String ("still") : (v > 0.0 ? "+" : "") + juce::String (v, 2) + " oct/s";
        }
        return intervalText (now.interval);
    });
    knob (glide, "GLIDE", 420, kCY + 53, 18, [this] { return glideText (now.glide); });
    const float menuY = kCY + 127.0f;
    snapMenu = &menu (pitchSnap, "Snap", { 26, menuY, 84, 20 }, "SNAP");
    snapMenu->changeItemText (1, "Snap Off");
    scaleMenu = &menu (pitchScale, "Scale", { 118, menuY, 180, 20 }, "SCALE");
    scaleMenu->changeItemText (1, "Scale Off");
    menu (pitchKey, "Key", { 306, menuY, 46, 20 }, "KEY");
    menu (midiNotes, "MIDI notes", { 360, menuY, 94, 20 }, "MIDI NOTES");

    // ---- timbre
    knob (centroid, "CENTROID", 526, kCY + 56, 31, [this]
    {
        if (now.mode == ht::ModeSpiral) return juce::String (12.0 * chord::spiralSpacing (now.centroid), 1) + " st";
        return harmonicText (now.centroid);
    });
    knob (flux, "FLUX", 614, kCY + 56, 27, [this] { return percentText (now.flux); });
    button (hLock, "H-LOCK", 526, kCY + 122);
    button (hClear, "CLEAR", 614, kCY + 122);

    // ---- FM
    knob (fmDepth, "DEPTH", 708, kCY + 53, 21, [this] { return percentText (now.fmDepth); });
    knob (fmRate, "RATE", 762, kCY + 53, 21, [this] { return rateText (now.fmRate); });
    knob (fmFine, "FINE", 815, kCY + 53, 18, [this] { return centText (now.fmFine); });
    segs (fmTrack, { "Ratio", "Hz" }, { 688, kCY + 95, 144, 20 });
    {
        auto& r = *(ratioMenu = &menu (fmRatio, "FM ratio", { 688, kCY + 128, 62, 20 }));
        for (int i = 0; i < r.getNumItems(); ++i) r.changeItemText (i + 1, juce::String::fromUTF8 ("\xc3\x97 ") + r.getItemText (i));
    }
    menu (fmWave, "FM wave", { 754, kCY + 128, 84, 20 });

    // ---- movement
    for (int i = 0; i < ht::kNumMoves; ++i)
    {
        const float x = kLeft + kCol * (float) i;
        knob (moveDepth[i], "DEPTH", x + 30, kDY + 65, 18, [this, i] { return signedPercentText (now.move[i].depth); });
        menu (moveShape[i], "shape", { x + 52, kDY + 42, 107, 20 });
        menu (moveClock[i], "clock", { x + 52, kDY + 72, 107, 20 });
        knob (moveRate[i], "RATE", x + kCol - 27, kDY + 65, 18, [this, i] { return now.move[i].clock == 0 ? rateText (now.move[i].rate) : juce::String ("synced"); });
    }

    // ---- patterns
    menu (dClock, "D-Gate clock", { 28, kEY + 38, 82, 20 }, "CLOCK");
    knob (dLength, "LENGTH", 144, kEY + 44, 16, [this] { return percentText (now.dLength); });
    steps (dStep, 190, kEY, 29.5f, [this] { return proc.getEngine().shown().dStep.load(); });
    menu (hClock, "H-Lock clock", { 448, kEY + 38, 82, 20 }, "CLOCK");
    menu (hClearEvery, "Clear every", { 538, kEY + 38, 94, 20 }, "CLEAR EVERY");
    steps (hStep, 650, kEY, 24.5f, [this] { return proc.getEngine().shown().hStep.load(); });

    // ---- mix
    const char* const levels[3] = { levelN, levelH, levelP };
    const char* const pans[3] = { panN, panH, panP };
    for (int i = 0; i < 3; ++i)
    {
        const float x = kLeft + 124.0f * (float) i;
        auto level = [this, i] { return i == 0 ? now.levelN : (i == 1 ? now.levelH : now.levelP); };
        auto pan = [this, i] { return i == 0 ? now.panN : (i == 1 ? now.panH : now.panP); };
        knob (levels[i], "LEVEL", x + 33, kFY + 60, 18, [level] { return percentText (level()); });
        knob (pans[i], "PAN", x + 91, kFY + 60, 18, [pan] { return panText (pan()); });
        lives.push_back ({ "on" + juce::String (i), { x + 55.0f, kFY + 53.0f, 14.0f, 14.0f }, [level] { return juce::String (level() > 0.0f ? "on" : ""); },
                           [x] (juce::Graphics& g, const juce::String& s) { drawLamp (g, x + 62.0f, kFY + 60.0f, s.isNotEmpty(), 2.4f); }, {} });
    }

    // ---- envelope, out
    segs (ampMode, { "Drone", "Env" }, { 407, kFY + 19, 120, 20 });
    menu (envFrom, "Envelope starts from", { 407, kFY + 66, 120, 20 }, "STARTS FROM");
    const char* const env[5] = { envAttack, envDecay, envSustain, envRelease, velocity };
    const char* const envNames[5] = { "A", "D", "S", "R", "VEL" };
    for (int i = 0; i < 5; ++i)
        knob (env[i], envNames[i], 554.0f + 41.5f * (float) i, kFY + 56, 16, [this, i]
        {
            const float v[5] = { now.envAttack, now.envDecay, now.envSustain, now.envRelease, now.velocity };
            return i == 2 || i == 4 ? percentText (v[i]) : timeText (v[i]);
        });
    knob (volume, "VOLUME", 800, kFY + 52, 20, [this] { return volumeText (now.volume); });
    lives.push_back ({ "limit", { 771.0f, kFY + 85.0f, 14.0f, 14.0f }, [this] { return juce::String (limitFor > 0 ? "on" : ""); },
                       [] (juce::Graphics& g, const juce::String& s) { drawLamp (g, 778.0f, kFY + 92.0f, s.isNotEmpty(), 2.6f); }, {} });

    // ---- the two displays
    lives.push_back ({ "harmonics", { 24.0f, kBY + 5.0f, 552.0f, kBH - 9.0f },
                       [this]
                       {
                           juce::String s;
                           for (int h : barHeight) s << h << ",";
                           return s << (int) locked << "," << centroidAt << "," << now.mode;
                       },
                       [this] (juce::Graphics& g, const juce::String&) { drawHarmonics (g); }, {} });
    lives.push_back ({ "notes", { 597.0f, kBY + 8.0f, 242.0f, kBH - 12.0f },
                       [this]
                       {
                           juce::String s = notes.big + "|" + notes.words + "|" + notes.right + "|" + notes.names + "|" + notes.noise + "|" + juce::String (notes.start);
                           for (int i = 0; i < notes.count; ++i)
                               s << "," << juce::roundToInt (notes.note[i] * 20.0f) << ":" << juce::roundToInt (notes.level[i] * 20.0f);
                           return s << "," << juce::roundToInt (notes.noiseNote * 20.0f) << (notes.gate ? "g" : "");
                       },
                       [this] (juce::Graphics& g, const juce::String&) { drawNotes (g); }, {} });

    lastGates = proc.getEngine().shown().gates.load();
    timerCallback();
    startTimerHz (30);
}

HarmonicsToldPanel::~HarmonicsToldPanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

// ------------------------------------------------------------------------------------------------ building blocks

juce::Component* HarmonicsToldPanel::findControl (const juce::String& id) const
{
    for (const auto& [name, c] : byId)
        if (name == id) return c;
    return nullptr;
}

juce::String HarmonicsToldPanel::shownText (const juce::String& id) const
{
    for (const auto& l : lives)
        if (l.id == id) return l.shown;
    return {};
}

void HarmonicsToldPanel::keep (const juce::String& name, std::unique_ptr<juce::Component> c, juce::Rectangle<float> r)
{
    c->setBounds (r.toNearestInt());
    c->setName (name);
    addAndMakeVisible (*c);
    byId.push_back ({ name, c.get() });
    owned.push_back (std::move (c));
}

// A text with its baseline at y, centred on x, dimmed with its control.
void HarmonicsToldPanel::words (const juce::String& id, const juce::String& owner, std::function<juce::String()> text_, float x, float y, float width,
                                float size, float spacing, juce::Colour colour)
{
    lives.push_back ({ id, { x - width * 0.5f - 1.0f, y - size, width + 2.0f, size + 3.0f },
                       [this, owner, text_] { return text_() + (isDimmed (owner) ? "\n" : ""); },
                       [x, y, size, spacing, colour] (juce::Graphics& g, const juce::String& s)
                       {
                           const bool dim = s.endsWithChar ('\n');
                           gaps (g, dim ? s.dropLastCharacters (1) : s, x, y, size, spacing, J::centred, colour.withMultipliedAlpha (dim ? dimAlpha : 1.0f));
                       }, {} });
}

void HarmonicsToldPanel::knob (const char* id, const char* name, float cx, float cy, float ring, std::function<juce::String()> text_)
{
    // the bounds hold the gold range arc too (it is drawn by the knob, so it dims with it)
    keep (id, std::make_unique<HtKnob> (proc.getValueTreeState(), id),
          { cx - ring - 2.0f, cy - ring - 2.0f, 2.0f * ring + 4.0f, 2.0f * ring + 4.0f });
    const juce::String n (name);
    words (juce::String (id) + "/name", id, [n] { return n; }, cx, cy - ring - 7.0f, textWidth (n, 10.0f, false, 1.2f) + 2.0f, 10.0f, 1.2f, text());
    words (id, id, std::move (text_), cx, cy + ring + 9.0f, juce::jmax (40.0f, 2.0f * ring + 26.0f), 10.0f, 0.0f, muted());
}

void HarmonicsToldPanel::segs (const char* id, juce::StringArray labels, juce::Rectangle<float> r)
{
    auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
    jassert (p != nullptr);
    keep (id, std::make_unique<HtSegments> (*p, std::move (labels), HtSegments::Kind::Pill), r);
}

HtMenu& HarmonicsToldPanel::menu (const char* id, const juce::String& name, juce::Rectangle<float> r, const char* title)
{
    auto m = std::make_unique<HtMenu> (proc.getValueTreeState(), id, name);
    auto& ref = *m;
    keep (id, std::move (m), r);
    ref.setName (name);
    if (title != nullptr)
    {
        const juce::String t (title);
        words (juce::String (id) + "/name", id, [t] { return t; }, r.getCentreX(), r.getY() - 5.0f, textWidth (t, 9.5f, false, 1.0f) + 2.0f, 9.5f, 1.0f, goldText());
    }
    return ref;
}

void HarmonicsToldPanel::button (const char* id, const char* name, float cx, float cy)
{
    auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
    jassert (p != nullptr);
    auto b = std::make_unique<HtButton> (*p);
    b->onPress = [this] { proc.getEngine().pressedByHand(); };
    keep (id, std::move (b), { cx - 16.0f, cy - 16.0f, 32.0f, 32.0f });
    const juce::String n (name);
    words (juce::String (id) + "/name", id, [n] { return n; }, cx, cy + 27.0f, 60.0f, 10.0f, 1.0f, text());
}

// Eight step lamps with their numbers; the number of the step that is playing lights up.
void HarmonicsToldPanel::steps (const char* const* ids, float x, float y, float step, std::function<int()> playing)
{
    for (int i = 0; i < 8; ++i)
    {
        const float cx = x + step * (float) i;
        auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (ids[i]));
        jassert (p != nullptr);
        keep (ids[i], std::make_unique<HtStep> (*p), { cx - 9.0f, y + 35.0f, 18.0f, 18.0f });
        const juce::String id (ids[i]), n (i + 1);
        lives.push_back ({ id + "/number", { cx - 8.0f, y + 54.0f, 16.0f, 13.0f },
                           [this, id, i, playing] { return juce::String (isDimmed (id) ? "d" : (playing() == i ? "n" : "l")); },
                           [cx, y, n] (juce::Graphics& g, const juce::String& s)
                           {
                               gaps (g, n, cx, y + 64.0f, 9.0f, 0.0f, J::centred, s == "n" ? lampText() : muted().withMultipliedAlpha (s == "d" ? dimAlpha : 1.0f));
                           }, {} });
    }
}

void HarmonicsToldPanel::attachPopups (juce::Component* parent)
{
    for (auto& c : owned)
        if (auto* k = dynamic_cast<juce::Slider*> (c.get()))
            k->setPopupDisplayEnabled (true, true, parent);
}

bool HarmonicsToldPanel::isDimmed (const juce::String& id) const
{
    auto* c = findControl (id);
    return c != nullptr && dimOf (*c) < 1.0f;
}

// A control that does nothing at the moment is dimmed (it still works, so it can be set up in advance).
void HarmonicsToldPanel::updateDimming()
{
    auto dim = [this] (const char* id, bool off) { if (auto* c = findControl (id)) setDim (*c, off); };
    using namespace HtParams;
    const bool spiral = now.mode == ht::ModeSpiral;
    for (const char* id : { hLock, hClear, hClock }) dim (id, spiral);
    dim (hClearEvery, spiral || now.hClock == 0);
    for (const char* id : hStep) dim (id, spiral || now.hClock == 0);
    dim (dLength, now.dClock == 0);
    for (const char* id : dStep) dim (id, now.dClock == 0);
    for (const char* id : { fmDepth, fmWave, fmTrack, fmFine }) dim (id, spiral);
    dim (fmRatio, spiral || now.fmTrack == ht::FmHz);
    dim (fmRate, spiral || now.fmTrack == ht::FmRatio);
    for (int i = 0; i < ht::kNumMoves; ++i) dim (moveRate[i], now.move[i].clock != 0);
    const bool drone = now.ampMode == ht::AmpDrone;
    for (const char* id : { envFrom, envAttack, envDecay, envSustain, envRelease }) dim (id, drone);
    dim (velocity, drone || now.envFrom == ht::EnvDegree);
}

// ------------------------------------------------------------------------------------------------ the harmonics

void HarmonicsToldPanel::updateHarmonics()
{
    const auto& s = proc.getEngine().shown();
    for (int h = 0; h < ht::kNumHarmonics; ++h)
    {
        const float level = s.harmonic[h].load (std::memory_order_relaxed);
        const float up = juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (level, -100.0f) / 48.0f);      // 48 dB from top to bottom
        barHeight[(size_t) h] = juce::roundToInt (juce::jmax (1.5f, up * (kBarBase - kBarTop)) * 2.0f);
    }
    locked = proc.getEngine().liveLocks();
    centroidAt = juce::roundToInt (s.centroid.load (std::memory_order_relaxed) * 230.0f);
}

void HarmonicsToldPanel::drawHarmonics (juce::Graphics& g) const
{
    if (now.mode == ht::ModeSpiral)
    {
        // The ten endless tones, from 20 Hz at the left to 20 kHz at the right
        for (int i = 0; i < notes.count; ++i)
        {
            const float up = (notes.note[i] - 15.5f) / 119.6f;            // MIDI 15.5 = 20 Hz, ten octaves
            if (up < 0.0f || up > 1.0f || notes.level[i] < 0.01f) continue;
            const float x = 28.0f + up * 541.0f, h = notes.level[i] * (kBarBase - kBarTop);
            g.setColour (text().withAlpha (0.62f));
            g.fillRoundedRectangle (x - 3.0f, kBarBase - h, 6.0f, h, 2.0f);
        }
        gaps (g, "20 Hz", 28.0f, 259.0f, 9.0f, 0.0f, J::centredLeft, muted());
        gaps (g, "ten endless tones", 298.5f, 259.0f, 9.0f, 0.0f, J::centred, muted());
        gaps (g, "20 kHz", 569.0f, 259.0f, 9.0f, 0.0f, J::centredRight, muted());
        return;
    }
    for (int h = 0; h < ht::kNumHarmonics; ++h)
    {
        const float x = kBarX + kBarStep * (float) h, tall = 0.5f * (float) barHeight[(size_t) h];
        const bool lock = (locked >> h) & 1u;
        g.setColour (lock ? lamp().withAlpha (0.95f) : text().withAlpha (0.62f));
        g.fillRoundedRectangle (x - 6.5f, kBarBase - tall, 13.0f, tall, juce::jmin (2.0f, tall * 0.5f));
        drawLamp (g, x, 243.0f, lock, 2.8f);
        gaps (g, juce::String (h + 1), x, 259.0f, 9.0f, 0.0f, J::centred, lock ? text() : muted());
    }
    const float cx = kBarX + kBarStep * 0.1f * (float) centroidAt;
    juce::Path p;
    p.addTriangle (cx - 4.0f, 110.0f, cx + 4.0f, 110.0f, cx, 116.0f);
    g.setColour (goldText());
    g.fillPath (p);
}

// ------------------------------------------------------------------------------------------------ the notes

void HarmonicsToldPanel::updateNotes()
{
    const auto& s = proc.getEngine().shown();
    const float position = s.interval.load (std::memory_order_relaxed);
    const int step = s.steps.load (std::memory_order_relaxed);
    notes.noiseNote = s.noise.load (std::memory_order_relaxed);
    notes.noise = "noise " + HtParams::noteName (notes.noiseNote);
    notes.names.clear();
    float middle = notes.noiseNote;
    if (now.mode == ht::ModeSpiral)
    {
        notes.count = ht::kSpiralTones;
        for (int i = 0; i < notes.count; ++i)
        {
            notes.note[i] = s.toneNote[i].load (std::memory_order_relaxed);
            notes.level[i] = s.toneLevel[i].load (std::memory_order_relaxed);
        }
        const double v = chord::spiralSpeed (position);
        notes.big = v == 0.0 ? "still" : (v > 0.0 ? "rising" : "falling");
        notes.words.clear();
        notes.right = juce::String (std::fabs (v), 2) + " oct/s";
    }
    else
    {
        notes.count = 3;
        float v[3];
        middle = 0.0f;
        for (int i = 0; i < 3; ++i)
        {
            v[i] = s.voice[i].load (std::memory_order_relaxed);
            notes.note[i] = v[i];
            notes.level[i] = 1.0f;
            middle += v[i] / 3.0f;
        }
        std::sort (v, v + 3);
        notes.names = HtParams::noteName (v[0]) + "   " + HtParams::noteName (v[1]) + "   " + HtParams::noteName (v[2]);
        if (now.mode == ht::ModeShift)
        {
            notes.big = chord::setName (chord::setFor (position));
            notes.words.clear();
            notes.right = "shift register";
        }
        else if (s.triad.load (std::memory_order_relaxed) != 0)
        {
            static const char* const roman[7] = { "I", "ii", "iii", "IV", "V", "vi", "vii" };
            static const char* const kind[3] = { "major", "minor", "diminished" };
            static const char* const shape[3] = { "2nd inversion", "1st inversion", "root position" };
            // (with a Scale on, the notes follow that scale, so the chord's kind is not named)
            notes.big = roman[chord::wrap (step, 7)];
            notes.words = now.scale == 0 ? kind[chord::quality (step)] : "in the scale";
            notes.right = shape[juce::jlimit (0, 2, (int) chord::inversion (position))];
        }
        else
        {
            notes.big = HtParams::semitoneText (step);
            notes.words.clear();
            notes.right = HtParams::intervalText (position);
        }
    }
    // The ruler shows four octaves and moves by whole octaves when the notes leave its middle
    if (middle < (float) notes.start + 8.0f || middle > (float) notes.start + 40.0f)
        notes.start = 12 * juce::roundToInt ((middle - 24.0f) / 12.0f);

    const int g = s.gates.load (std::memory_order_relaxed);
    gateFor = g != lastGates ? 4 : juce::jmax (0, gateFor - 1);
    lastGates = g;
    notes.gate = gateFor > 0;
}

void HarmonicsToldPanel::drawNotes (juce::Graphics& g) const
{
    const auto medium = font (15.0f, true);
    textIn (g, notes.big, medium, 606.0f, 136.0f, goldText(), J::centredLeft);
    if (notes.words.isNotEmpty())
        gaps (g, notes.words, 606.0f + widthOf (notes.big, medium) + 8.0f, 136.0f, 13.0f, 0.5f, J::centredLeft, text());
    gaps (g, notes.right, 832.0f, 136.0f, 10.5f, 0.0f, J::centredRight, muted());

    g.setColour (gold());
    g.fillRect (kRulerX, kRulerY - 0.45f, kRulerW, 0.9f);
    for (int n = 0; n <= 48; ++n)
    {
        const int k = n % 12;
        const bool c = k == 0, white = k == 2 || k == 4 || k == 5 || k == 7 || k == 9 || k == 11;
        const float x = rulerX ((float) (notes.start + n), notes.start), w = c ? 0.7f : 0.45f;
        g.setColour (gold());
        g.fillRect (x - 0.5f * w, kRulerY, w, c ? 11.0f : (white ? 5.0f : 2.5f));
        if (c) gaps (g, HtParams::noteName ((float) (notes.start + n)), x, kRulerY + 23.0f, 9.0f, 0.0f, J::centred, muted());
    }
    for (int i = 0; i < notes.count; ++i)
    {
        const float x = rulerX (notes.note[i], notes.start);
        if (x < kRulerX - 2.0f || x > kRulerX + kRulerW + 2.0f || notes.level[i] < 0.02f) continue;
        g.setColour (text().withAlpha (0.15f + 0.85f * notes.level[i]));
        g.fillRect (x - 0.45f, kRulerY - 14.0f, 0.9f, 14.0f);
        g.fillEllipse (x - 4.0f, kRulerY - 21.0f, 8.0f, 8.0f);
    }
    if (notes.names.isNotEmpty())
    {
        const auto f = font (12.0f, true);
        const float half = 0.5f * widthOf (notes.names, f);
        float middle = 0.0f;
        for (int i = 0; i < 3; ++i) middle += rulerX (notes.note[i], notes.start) / 3.0f;
        textIn (g, notes.names, f, juce::jlimit (kRulerX + half, kRulerX + kRulerW - half, middle), kRulerY - 29.0f, text(), J::centred);
    }
    g.setColour (text());
    g.drawEllipse (618.0f - 2.9f, 244.0f - 2.9f, 5.8f, 5.8f, 0.9f);
    gaps (g, notes.noise, 627.0f, 247.5f, 10.0f, 0.0f, J::centredLeft, muted());
    drawLamp (g, 742.0f, 244.0f, notes.gate);
    gaps (g, "degree gate", 752.0f, 247.5f, 10.0f, 0.0f, J::centredLeft, soft());
}

// ------------------------------------------------------------------------------------------------ 30 times a second

juce::Array<juce::Rectangle<int>> HarmonicsToldPanel::liveAreas() const
{
    juce::Array<juce::Rectangle<int>> a;
    for (const auto& l : lives) a.add (l.area.getSmallestIntegerContainer());
    return a;
}

void HarmonicsToldPanel::timerCallback()
{
    now = proc.readParams();
    if (proc.getCurrentProgram() != shownProgram)
    {
        shownProgram = proc.getCurrentProgram();
        presetMenu.setSelectedId (shownProgram + 1, juce::dontSendNotification);
    }
    // "Snap Off", "Scale Off" and the ratio's multiplication sign also on the closed menus (the control's own link puts in the plain name)
    const std::pair<HtMenu*, int> named[] = { { snapMenu, now.snap }, { scaleMenu, now.scale }, { ratioMenu, now.fmRatio } };
    for (const auto& [m, index] : named)
    {
        const auto t = m->getItemText (index);
        if (m->getText() != t) m->setText (t, juce::dontSendNotification);
    }
    updateDimming();
    updateHarmonics();
    updateNotes();
    limitFor = proc.getEngine().takeLimited() ? 8 : juce::jmax (0, limitFor - 1);

    tickAreas.clearQuick();
    for (auto& l : lives)
    {
        const auto s = l.state();
        if (s != l.shown)
        {
            l.shown = s;
            tickAreas.add (l.area.getSmallestIntegerContainer());
            repaint (tickAreas.getLast());
        }
    }
}

void HarmonicsToldPanel::paintOverChildren (juce::Graphics& g)
{
    for (const auto& l : lives)
        if (g.clipRegionIntersects (l.area.getSmallestIntegerContainer()))
            l.draw (g, l.shown);
}

std::vector<juce::Rectangle<float>> HarmonicsToldPanel::textBoxes()
{
    std::vector<juce::Rectangle<float>> boxes;
    textLog() = &boxes;
    juce::Image img (juce::Image::ARGB, panelW, panelH, true);
    juce::Graphics g (img);
    paintArt (g);
    for (const auto& l : lives) l.draw (g, l.shown);
    textLog() = nullptr;
    return boxes;
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void HarmonicsToldPanel::paintArt (juce::Graphics& g)
{
    g.setColour (panel());
    g.fillRoundedRectangle (0.0f, 0.0f, (float) panelW, (float) panelH, 14.0f);

    // Header: the title between two gold ornament lines
    textIn (g, "HARMONICS TOLD", titleFont(), 430.0f, titleBaseline, goldText(), J::centred);
    g.setColour (gold());
    g.fillRect (130.0f, 25.6f, ornamentLeftEnd - 130.0f, 0.8f);
    g.fillRect (ornamentRightStart, 25.6f, 720.0f - ornamentRightStart, 0.8f);
    for (float x : { ornamentLeftEnd, ornamentRightStart })
    {
        juce::Path diamond;
        diamond.addQuadrilateral (x, 22.5f, x + 3.5f, 26.0f, x, 29.5f, x - 3.5f, 26.0f);
        g.fillPath (diamond);
    }
    gaps (g, "PARTICLEDOTS", 22.0f, 30.0f, 9.5f, 2.0f, J::centredLeft, muted());
    gaps (g, "ZOOM", 766.0f, 30.0f, 9.5f, 1.2f, J::centredRight, goldText());

    frame (g, kLeft, kAY, kWide, kAH, dot ("PRESET", "MODE"));
    gaps (g, "VARIATION", 744.0f, 77.0f, 10.0f, 1.2f, J::centredRight, goldText());

    frame (g, kLeft, kBY, 568.0f, kBH, "HARMONICS");
    g.setColour (gold().withAlpha (0.28f));
    for (float y : { kBarTop, 0.5f * (kBarTop + kBarBase), kBarBase }) g.fillRect (28.0f, y - 0.2f, 541.0f, 0.4f);
    frame (g, 590.5f, kBY, 255.0f, kBH, "NOTES");

    frame (g, kLeft, kCY, 452.0f, kCH, "PITCH");
    frame (g, 474.5f, kCY, 192.0f, kCH, "TIMBRE");
    frame (g, 674.5f, kCY, 171.0f, kCH, "FM");

    frame (g, kLeft, kDY, kWide, kDH, "MOVEMENT");
    const char* const moves[4] = { "DEGREE", "INTERVAL", "CENTROID", "FLUX" };
    for (int i = 0; i < 4; ++i)
    {
        const float x = kLeft + kCol * (float) i;
        if (i > 0) divider (g, x, kDY + 12.0f, kDY + 106.0f);
        gaps (g, moves[i], x + kCol * 0.5f, kDY + 24.0f, 11.0f, 1.5f, J::centred, goldText());
    }

    frame (g, kLeft, kEY, 411.0f, kEH, "D-GATE PATTERN");
    frame (g, 434.5f, kEY, 411.0f, kEH, "H-LOCK PATTERN");

    frame (g, kLeft, kFY, 372.0f, kFH, "MIX");
    const juce::String parts[3] = { dot ("N", "NOISE"), dot ("H", "HARMONIC"), dot ("P", "PHASE") };
    for (int i = 0; i < 3; ++i)
    {
        const float x = kLeft + 124.0f * (float) i;
        if (i > 0) divider (g, x, kFY + 12.0f, kFY + 92.0f);
        gaps (g, parts[i], x + 62.0f, kFY + 21.0f, 10.5f, 1.0f, J::centred, goldText());
    }
    frame (g, 394.5f, kFY, 352.0f, kFH, "ENVELOPE");
    frame (g, 754.5f, kFY, 91.0f, kFH, "OUT");
    gaps (g, "limit", 786.0f, kFY + 95.5f, 9.0f, 0.0f, J::centredLeft, soft());

    // What moves what: Movement up into the knobs, the timbre into the harmonics, the mix through the envelope and out
    for (float x : { 236.0f, 334.0f, 530.0f, 640.0f }) down (g, x, kCY + kCH, kDY);
    down (g, 570.0f, kBY + kBH, kCY);
    across (g, 386.5f, 394.5f, kFY + 80.0f);
    across (g, 746.5f, 754.5f, kFY + 80.0f);
}

// ================================================================================================ editor

HarmonicsToldAudioProcessorEditor::HarmonicsToldAudioProcessorEditor (HarmonicsToldAudioProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, panelW, panelH);
    panel.attachPopups (this);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void HarmonicsToldAudioProcessorEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = HarmonicsToldAudioProcessor::kZooms[proc.getZoom()];
    setSize (juce::roundToInt ((float) panelW * s), juce::roundToInt ((float) panelH * s));
}

void HarmonicsToldAudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll (window()); }

void HarmonicsToldAudioProcessorEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) panelW));
}
