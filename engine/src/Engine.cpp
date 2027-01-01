#include "harmonicstold/Engine.h"

#include <algorithm>
#include <cmath>

namespace harmonicstold
{
namespace
{
    constexpr double kTau = 6.283185307179586476925;
    constexpr float kLoudness = 0.52f;       // so that the first-load sound leaves room below the limiter
    constexpr int kMiddleC = 60;             // the key that leaves Tonic and Degree where their knobs are

    inline double noteToHz (double note) { return 440.0 * std::exp2 ((note - 69.0) / 12.0); }
    inline float envTime (float knob) { return 0.001f * std::pow (10000.0f, std::clamp (knob, 0.0f, 1.0f)); }   // 1 ms .. 10 s
    inline double glideSeconds (float knob) { return 0.002 * std::pow (1000.0, std::clamp ((double) knob, 0.0, 1.0)); }
    // 1 well below 'from', 0 above 'to'
    inline double fadeOut (double x, double from, double to) { return x <= from ? 1.0 : (x >= to ? 0.0 : (to - x) / (to - from)); }
    inline double db (double v) { return std::pow (10.0, v / 20.0); }

    // sin (2 pi x), for any x not astronomically large. Written so the compiler can do four at once.
    inline float sinTurns (float x)
    {
        x -= (float) (int) (x + (x >= 0.0f ? 0.5f : -0.5f));                 // -0.5 .. 0.5
        x = x > 0.25f ? 0.5f - x : (x < -0.25f ? -0.5f - x : x);              // -0.25 .. 0.25, same sine
        const float t = x * 6.28318530718f, t2 = t * t;
        return t * (1.0f + t2 * (-1.0f / 6.0f + t2 * (1.0f / 120.0f + t2 * (-1.0f / 5040.0f + t2 * (1.0f / 362880.0f - t2 * (1.0f / 39916800.0f))))));
    }

    inline uint64_t mix64 (uint64_t x)
    {
        x += 0x9E3779B97F4A7C15ull;
        x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
        x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
        return x ^ (x >> 31);
    }

    // How strongly the ear (and a loudness meter) hears a frequency, as a power.
    inline double earPower (double hz)
    {
        const double low = hz * hz / (hz * hz + 45.0 * 45.0), x = std::pow (hz / 1650.0, 2.6);
        return low * low * std::pow (10.0, 0.4 * x / (1.0 + x));
    }
    // A gentle turn-down for sounds whose centre lies above 'corner'.
    inline double tilt (double hz, double corner, double amount, double steep)
    {
        return db (-amount / (1.0 + std::exp (-(std::log2 (std::max (1.0, hz)) - std::log2 (corner)) * steep)));
    }
}

float Engine::Envelope::next (float attackStep, float decayCoef, float sustain, float releaseCoef)
{
    switch (stage)
    {
        case Attack:
            level += attackStep;
            if (level >= 1.0f) { level = 1.0f; stage = Decay; }
            break;
        case Decay:
        case Sustain:
            level = sustain + (level - sustain) * decayCoef;
            if (stage == Decay && std::fabs (level - sustain) < 1.0e-4f) stage = Sustain;
            break;
        case Release:
            level *= releaseCoef;
            if (level < 1.0e-5f) { level = 0.0f; stage = Idle; }
            break;
        case Idle:
        default:
            level = 0.0f;
            break;
    }
    return level;
}

Engine::Engine()
{
    for (int h = 0; h < kNumHarmonics; ++h)
    {
        // Spread starting phases: 24 sines starting together would be a row of spikes, five times as high as it is loud.
        const double a = -kTau * 0.5 * h * (h + 1) / (double) kNumHarmonics;
        phaseSin[h] = (float) std::sin (a);
        phaseCos[h] = (float) std::cos (a);
        harmonicSemis[h] = (float) (12.0 * std::log2 (h + 1.0));
        view.harmonic[h].store (0.0f);
    }
    for (int i = 0; i < kEarPoints; ++i) ear[i] = (float) earPower (noteToHz (i * 0.25 - 40.0));
    for (auto& v : view.voice) v.store (60.0f);
    for (auto& v : view.toneNote) v.store (60.0f);
    for (auto& v : view.toneLevel) v.store (0.0f);
    view.noise.store (60.0f); view.centroid.store (0.0f); view.flux.store (0.0f); view.interval.store (0.0f);
    view.steps.store (0); view.triad.store (1); view.dStep.store (-1); view.hStep.store (-1); view.gates.store (0);
}

void Engine::prepare (double sampleRate, int /*maxBlockSize*/)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    factor = sr <= 50000.0 ? 2 : 1;
    fs = sr * factor;
    if (factor > 1) for (auto& d : decim) d.prepare (sr, factor);
    tailCoef = (float) std::exp (-1.0 / (0.002 * sr));
    limiterCoef = (float) (1.0 / (0.08 * sr));
    lastL = lastR = 0.0f;
    limiter = 1.0f;
    playing = false;
    restart();
}

void Engine::restart()
{
    if (factor > 1) for (auto& d : decim) d.reset();
    // What was sounding fades away in a few milliseconds under the new start (no click). In a bounce there is nothing before.
    tailL = offline ? 0.0f : lastL;
    tailR = offline ? 0.0f : lastR;
    tickPos = 0;
    ticks = 0;
    first = true;
    fadeNow = 0.0f;
    anchorBeat = beatNow();
    sinceAnchor = 0;
    if (offline) limiter = 1.0f;
    if (stackSize == 0)                                 // a drone goes back to the Tonic knob, unless a key is held now
    {
        lastNote = -1;
        noteVel = 1.0f;
        keyGate = false;
        env = Envelope();
    }
    notePulse = false;
    lockWas = clearWas = false;
    lastSteps = 0;
    bend = bendTarget;
    for (auto& f : freePos) f = 0.0;
    lastDStep = lastHStep = lastRound = INT64_MIN;
    nextShiftVoice = 0;
    for (auto& s : shiftNotes) s = 0.0;
    heldDegree = 0.0;
    lastTriad = -1;
    degreeGate = 0.0;
    handLive = handSaved;
    patternLocks = 0;
    for (int i = 0; i < 4; ++i) ph[i] = 0.0;
    for (int i = 0; i < kSpiralTones; ++i) { tonePh[i] = std::fmod (0.37 * i, 1.0); toneDrift[i] = 0.0; }
    spin = 0.0;
    fmPh = 0.0;
    n1 = Svf();
    n2 = Svf();
    lastNoise = 0.0f;
    rng = mix64 ((uint64_t) (params.variation + 1) * 7919u) | 1u;
    velNow = noteVel;
}

double Engine::smooth (double seconds) const { return 1.0 - std::exp (-(double) kTick / (fs * seconds)); }

float Engine::random (int which, int64_t index) const
{
    const uint64_t r = mix64 (mix64 ((uint64_t) (params.variation + 1) * 1000003u + (uint64_t) which) ^ (uint64_t) index);
    return (float) ((double) (r >> 11) * (2.0 / 9007199254740992.0) - 1.0);
}

// ------------------------------------------------------------------------------------------------ Logic, notes, locks

void Engine::setTransport (double tempo, bool nowPlaying, double ppq, double beatsPerBar, bool isOffline)
{
    offline = isOffline;
    tempo = (tempo > 1.0 && tempo < 2000.0) ? tempo : 120.0;
    barBeats = beatsPerBar > 0.1 ? beatsPerBar : 4.0;
    if (tempo != bpm) { anchorBeat = beatNow(); sinceAnchor = 0; bpm = tempo; }
    if (! std::isfinite (ppq)) ppq = beatNow();
    if (nowPlaying && ! playing) { anchorBeat = ppq; sinceAnchor = 0; playing = true; restart(); }
    else if (nowPlaying && std::fabs (ppq - beatNow()) > 0.002) { anchorBeat = ppq; sinceAnchor = 0; }   // a jump in the song
    playing = nowPlaying;
}

void Engine::noteOn (int note, float vel)
{
    note = std::clamp (note, 0, 127);
    int w = 0;
    for (int i = 0; i < stackSize; ++i)
        if (noteStack[i] != note) noteStack[w++] = noteStack[i];
    stackSize = w;
    if (stackSize < 128) noteStack[stackSize++] = note;
    lastNote = note;
    noteVel = std::clamp (vel, 0.0f, 1.0f);
    if (env.stage == Envelope::Idle) velNow = noteVel;
    keyGate = true;
    notePulse = true;
    if (params.envFrom != EnvDegree) env.gateOn();
}

void Engine::noteOff (int note)
{
    int w = 0;
    bool found = false;
    for (int i = 0; i < stackSize; ++i)
    {
        if (noteStack[i] == note) { found = true; continue; }
        noteStack[w++] = noteStack[i];
    }
    stackSize = w;
    if (! found) return;
    if (stackSize > 0) lastNote = noteStack[stackSize - 1];        // back to the key still held
    else { keyGate = false; if (degreeGate <= 0.0) env.gateOff(); }
}

void Engine::allNotesOff()
{
    stackSize = 0;
    keyGate = false;
    env.gateOff();
}

void Engine::setHandLocks (uint32_t mask)
{
    toggles.store (0);
    newHand.store (mask & 0xFFFFFFu);
    hasNewHand.store (true);
}

uint32_t Engine::handLocks() const
{
    return (hasNewHand.load() ? newHand.load() : publishedHand.load()) ^ toggles.load();
}

// ------------------------------------------------------------------------------------------------ Movement

double Engine::moveValue (int which, double beat)
{
    const Move& m = params.move[which];
    const double length = kMoveClock[std::clamp (m.clock, 0, kNumMoveClocks - 1)];
    const double pos = length == 0.0 ? freePos[which] : beat / (length < 0.0 ? -length * barBeats : length) + 1.0e-7;
    freePos[which] += std::clamp ((double) m.rate, 0.0, 100.0) * kTick / fs;
    const double whole = std::floor (pos), p = pos - whole;
    const auto k = (int64_t) whole;
    switch (m.shape)
    {
        case ShapeSine:        return std::sin (kTau * p);
        case ShapeTriangle:    return p < 0.25 ? 4.0 * p : (p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0);
        case ShapeRampUp:      return 2.0 * p - 1.0;
        case ShapeRampDown:    return 1.0 - 2.0 * p;
        case ShapeSquare:      return p < 0.5 ? 1.0 : -1.0;
        case ShapeRandomSteps: return random (which, k);
        case ShapeRandomGlide:
        default:
        {
            const double a = random (which, k), b = random (which, k + 1);
            return a + (b - a) * (0.5 - 0.5 * std::cos (0.5 * kTau * p));
        }
    }
}

// ------------------------------------------------------------------------------------------------ one decision

void Engine::tick()
{
    const Params& P = params;
    const double dt = kTick / fs, beat = beatNow();
    bool pulse = notePulse;
    notePulse = false;

    // ---- Movement
    double moved[kNumMoves];
    for (int i = 0; i < kNumMoves; ++i) moved[i] = std::clamp ((double) P.move[i].depth, -1.0, 1.0) * moveValue (i, beat);
    const double interval = std::clamp ((double) P.interval + moved[MoveInterval], 0.0, 1.0);
    const double centroid = std::clamp ((double) P.centroid + moved[MoveCentroid], 0.0, 1.0);
    const double fluxWanted = std::clamp ((double) P.flux + moved[MoveFlux], 0.0, 1.0);
    fluxNow += first ? fluxWanted - fluxNow : smooth (0.008) * (fluxWanted - fluxNow);
    if (std::fabs (fluxNow - fluxWanted) < 1.0e-5) fluxNow = fluxWanted;

    // ---- the D-Gate pattern
    bool open = true;
    const double dLen = kStepClock[std::clamp (P.dClock, 0, kNumStepClocks - 1)] * (kStepClock[std::clamp (P.dClock, 0, kNumStepClocks - 1)] < 0.0 ? -barBeats : 1.0);
    if (dLen > 0.0)
    {
        const double pos = beat / dLen + 1.0e-7;
        const auto k = (int64_t) std::floor (pos);
        const int s = (int) (k - 8 * (int64_t) std::floor ((double) k / 8.0));
        open = P.dStep[s] && pos - (double) k < std::clamp ((double) P.dLength, 0.05, 1.0);
        // (one step back is only Logic's rounding, not a new step)
        if (k > lastDStep || k < lastDStep - 1) { if (P.dStep[s]) { pulse = true; open = true; } lastDStep = k; }
        view.dStep.store (s, std::memory_order_relaxed);
    }
    else { lastDStep = INT64_MIN; view.dStep.store (-1, std::memory_order_relaxed); }

    // ---- which notes
    double wanted = (double) P.degree + 2.0 * moved[MoveDegree];
    if (P.midiNotes == NotesDegree && lastNote >= 0) wanted += (lastNote - kMiddleC) / 12.0;
    wanted = std::clamp (wanted, -2.0, 2.0);
    double tonic = chord::snapTonic (std::clamp ((double) P.tonic, 0.0, 127.0), P.snap, P.scale, P.key);
    if (P.midiNotes == NotesTonic && lastNote >= 0) tonic += lastNote - kMiddleC;      // the key itself is never moved

    const int mode = std::clamp (P.mode, 0, 2);
    const bool triad = mode == ModeChords && chord::isTriad (interval);
    double target[4];
    bool changed = false;
    int steps = lastSteps;
    if (mode == ModeShift)
    {
        // Each pulse gives the next voice the note Degree is on.
        if (pulse)
        {
            const double n = chord::shiftNote (wanted, interval);
            changed = shiftNotes[nextShiftVoice] != n;
            shiftNotes[nextShiftVoice] = n;
            nextShiftVoice = (nextShiftVoice + 1) % 3;
            steps = (int) n;
            heldDegree = wanted;
        }
        else if (first) steps = 0;
        const int mask = scales::maskFor (P.scale);
        auto place = [&] (double n) { return chord::wrap ((int) n, 12) == 0 ? tonic + n : chord::nearestInScale (tonic + n, mask, P.key); };
        for (int v = 0; v < 3; ++v) target[v] = place (shiftNotes[v]);
        target[3] = place (steps);
    }
    else
    {
        if (open || pulse || (first && dLen <= 0.0)) heldDegree = wanted;
        steps = chord::stepsFor (heldDegree, triad);
        changed = ! first && lastTriad == (triad ? 1 : 0) && steps != lastSteps;
        const auto n = chord::notes (tonic, triad || mode == ModeChords ? interval : chord::kUnison, steps, P.scale, P.key);
        for (int v = 0; v < 3; ++v) target[v] = n.voice[v];
        target[3] = n.root;
    }
    lastSteps = steps;
    lastTriad = triad ? 1 : 0;
    if (changed) view.gates.fetch_add (1, std::memory_order_relaxed);

    // ---- the envelope
    if (changed && P.envFrom != EnvKeys)
    {
        env.gateOn();
        if (env.level < 1.0e-4f && ! keyGate) velNow = 1.0f;
        const double length = dLen > 0.0 ? dLen * 60.0 / bpm * std::clamp ((double) P.dLength, 0.05, 1.0) : 0.1;
        degreeGate = std::max (length, (double) envTime (P.envAttack));
    }
    else if (degreeGate > 0.0)
    {
        degreeGate -= dt;
        if (degreeGate <= 0.0 && ! (keyGate && P.envFrom == EnvBoth)) env.gateOff();
    }
    const float e = env.next ((float) (dt / envTime (P.envAttack)), (float) std::exp (-4.0 * dt / envTime (P.envDecay)),
                              std::clamp (P.envSustain, 0.0f, 1.0f), (float) std::exp (-4.0 * dt / envTime (P.envRelease)));
    const float velWanted = keyGate || P.envFrom == EnvKeys ? noteVel : 1.0f;
    velNow += (float) smooth (0.005) * (velWanted - velNow);
    const float ampWanted = P.ampMode == AmpDrone ? 1.0f : e * (1.0f - std::clamp (P.velocity, 0.0f, 1.0f) * (1.0f - velNow));
    ampNow += (float) smooth (0.001) * (ampWanted - ampNow);
    if (ampWanted == 0.0f && ampNow < 1.0e-6f) ampNow = 0.0f;
    if (first) ampNow = ampWanted;

    // ---- locks
    if (hasNewHand.exchange (false)) { handSaved = handLive = newHand.load(); patternLocks = 0; }
    if (const uint32_t t = toggles.exchange (0) & 0xFFFFFFu)
    {
        const uint32_t live = handLive | patternLocks, off = t & live, on = t & ~live;
        handSaved = (handSaved & ~off) | on;
        handLive = (handLive & ~off) | on;
        patternLocks &= ~off;
    }
    const double at = 1.0 + (kNumHarmonics - 1) * centroid;
    const uint32_t bit = 1u << std::clamp ((int) std::lround (at) - 1, 0, kNumHarmonics - 1);
    if (mode != ModeSpiral)
    {
        const bool lockEdge = P.hLock && ! lockWas, clearEdge = P.hClear && ! clearWas;
        const bool byHand = (lockEdge || clearEdge) && (handPress.exchange (false) || ! playing);
        if (clearEdge) { handLive = patternLocks = 0; if (byHand) handSaved = 0; }
        if (lockEdge && fluxNow > 0.1) { if (byHand) { handSaved |= bit; handLive |= bit; } else patternLocks |= bit; }
        const double unit = kStepClock[std::clamp (P.hClock, 0, kNumStepClocks - 1)], hLen = unit < 0.0 ? -unit * barBeats : unit;
        if (hLen > 0.0)
        {
            const auto k = (int64_t) std::floor (beat / hLen + 1.0e-7);
            const auto round = (int64_t) std::floor ((double) k / 8.0);
            const int s = (int) (k - 8 * round);
            if (k > lastHStep || k < lastHStep - 1)
            {
                const int every = kClearEvery[std::clamp (P.hClearEvery, 0, kNumClearEvery - 1)];
                if (every > 0 && round != lastRound && round % every == 0) patternLocks = 0;
                lastRound = round;
                lastHStep = k;
                if (P.hStep[s] && fluxNow > 0.1) patternLocks |= bit;
            }
            view.hStep.store (s, std::memory_order_relaxed);
        }
        else { lastHStep = lastRound = INT64_MIN; view.hStep.store (-1, std::memory_order_relaxed); }
        if (fluxNow < 0.005)
        {
            handLive = patternLocks = 0;
            if (! playing && P.flux < 0.005f) handSaved = 0;
        }
    }
    else handPress.store (false);
    lockWas = P.hLock;
    clearWas = P.hClear;
    publishedHand.store (handSaved);
    shownLocks.store (handLive | patternLocks, std::memory_order_relaxed);

    // ---- pitches: gliding, and voices that land on one and the same note brought together
    bend += (float) smooth (0.005) * (bendTarget - bend);
    const double glide = P.glide > 0.0f ? 1.0 - std::exp (-3.0 * dt / glideSeconds (P.glide)) : smooth (0.0025);
    const double offset = std::clamp ((double) P.fine, -1.0, 1.0) + bend;
    if (first) tonicNow = offset;
    tonicNow += smooth (0.008) * (offset - tonicNow);                // (Fine and bend, smoothed)
    double hz[4];
    for (int v = 0; v < 4; ++v)
    {
        pitchNow[v] += first ? target[v] - pitchNow[v] : glide * (target[v] - pitchNow[v]);
        if (std::fabs (target[v] - pitchNow[v]) < 1.0e-5) pitchNow[v] = target[v];
        hz[v] = noteToHz (pitchNow[v] + tonicNow);
        const double want = hz[v] / fs;
        if (first) inc[v] = want;
        dInc[v] = (want - inc[v]) / kTick;
        pull[v] = 0.0;
    }
    for (int v = 0; v < 3; ++v)
    {
        // The first voice on a note leads; the others' phases are drawn to it over about 30 ms, and the group shares its
        // level, so unison is as loud as a chord and never cancels itself out.
        int lead = v, size = 0;
        for (int w = 0; w < 3; ++w)
            if (std::fabs (target[w] - target[v]) < 1.0e-3 && std::fabs (pitchNow[w] - pitchNow[v]) < 0.02) { ++size; if (w < lead) lead = w; }
        if (lead != v)
        {
            double d = ph[lead] - ph[v];
            d -= std::floor (d + 0.5);
            pull[v] = d * smooth (0.03) / kTick;
        }
        const double want = 1.0 / std::sqrt ((double) size);
        share[v] += first ? want - share[v] : smooth (0.06) * (want - share[v]);
    }

    // ---- FM
    const double fine = std::exp2 (std::clamp ((double) P.fmFine, -1.0, 1.0) / 12.0);
    const double fmHz = std::min (0.2 * fs, fine * (P.fmTrack == FmHz ? std::clamp ((double) P.fmRate, 0.0, 20000.0)
                                                                       : hz[3] * kRatios[std::clamp (P.fmRatio, 0, kNumRatios - 1)]));
    if (first) fmInc = fmHz / fs;
    dFmInc = (fmHz / fs - fmInc) / kTick;
    const double depth = std::clamp ((double) P.fmDepth, 0.0, 1.0);
    const float dev = mode == ModeSpiral ? 0.0f : (float) (2.0 * depth * depth);
    if (first) fmDev.set (dev);
    {
        float next = fmDev.goal + (float) smooth (0.008) * (dev - fmDev.goal);
        if (dev == 0.0f && next < 1.0e-5f) next = 0.0f;
        fmDev.to (next);
    }
    const float devNow = std::max (dev, std::max (fmDev.v, fmDev.goal));
    const double fmWide = P.fmWave == FmNoise ? 0.0 : fmHz;

    // ---- Spiraltone in or out: the sound dips for a moment while H and P change over
    const bool wantSpiral = mode == ModeSpiral;
    if (first) spiral = wantSpiral;
    if (wantSpiral != spiral)
    {
        fadeNow = std::max (0.0f, fadeNow - (float) (dt / 0.006));
        if (fadeNow == 0.0f && master.goal == 0.0f) spiral = wantSpiral;
    }
    else fadeNow = std::min (1.0f, fadeNow + (float) (dt / 0.005));

    // ---- the voices' sound
    harmonicLevels (at, fluxNow, hz, share, devNow, (float) fmWide);
    {
        // P: the two modulators are the two whole numbers around the ratio; each of the eight fades by itself.
        const double ratio = 1.0 + 7.0 * centroid;
        const int lower = std::min (7, (int) ratio);
        const float upper = (float) (ratio - lower);
        double top = ratio;
        const auto k = (float) smooth (0.004);
        for (int q = 1; q <= 8; ++q)
        {
            const float w = q == lower ? 1.0f - upper : (q == lower + 1 ? upper : 0.0f);
            if (first) { ratioA[q] = ratioB[q] = w; ratioW[q].set (w); }
            ratioA[q] += k * (w - ratioA[q]);
            ratioB[q] += k * (ratioA[q] - ratioB[q]);
            ratioW[q].to (ratioB[q]);
            if (ratioB[q] > 0.01f) top = std::max (top, (double) q);
        }
        // Depth is held back for high notes, so the highest partials never fold back into the audible range.
        const double hzTop = std::max ({ hz[0], hz[1], hz[2] }) * (1.0 + devNow);
        const double room = ((0.5 * fs + 4000.0 - 3.0 * fmWide * (devNow > 0.001f ? 1.0 : 0.0)) / hzTop - 1.0) / top - 3.2;
        const double deep = std::min (5.0 * std::pow (1.0 - fluxNow, 1.5), std::max (0.0, room));
        if (first) index.set ((float) (deep / kTau));
        index.to ((float) (deep / kTau));
        const double bright = hz[0] * (1.0 + ratio * std::min (deep, 2.0));
        const double g = 0.62 * 0.577 * 1.414 * 0.75 * 1.414 * tilt (bright, 1500.0, 3.2, 2.2);
        for (int v = 0; v < 3; ++v)
        {
            const auto want = (float) (g * share[v] * fadeOut (hz[v], 17000.0, 20000.0));
            if (first) gainP[v].set (want);
            gainP[v].to (want);
        }
    }
    {
        // N: the noise's width, from 2.5 Hz (Flux right) to 20 kHz (Flux left), at a steady loudness.
        const double wide = 1.0 - fluxNow, width = std::min (20000.0, 2.5 * std::pow (8000.0, wide));
        noiseG = (float) std::tan (0.5 * kTau * std::min (width / fs, 0.45));
        const double steady = 0.62 * std::max (0.0, 1.0 - wide / 0.35);
        const double k = tilt (hz[3] + 0.5 * width, 2000.0, 4.5, 1.6) * 3.0 * 0.62 * 0.9 * 1.72 * fadeOut (hz[3], 17000.0, 20000.0);
        const auto lv = (float) (k * 0.577 * std::sqrt (std::max (0.0, 1.0 - steady * steady)) * std::sqrt (0.5 * fs / width) * 0.577 * 1.732);
        const auto st = (float) (k * 0.333 * steady);
        if (first) { noiseLevel.set (lv); noiseSteady.set (st); }
        noiseLevel.to (lv);
        noiseSteady.to (st);
    }
    spiralTick (interval, centroid, fluxNow, pitchNow[3] + tonicNow);

    // ---- the mix
    const float lv[3] = { P.levelN, P.levelH, P.levelP }, pn[3] = { P.panN, P.panH, P.panP };
    const auto k = (float) smooth (0.008);
    for (int i = 0; i < 3; ++i)
    {
        const float l = std::clamp (lv[i], 0.0f, 1.0f), p = std::clamp (pn[i], -1.0f, 1.0f);
        level[i] += first ? l - level[i] : k * (l - level[i]);
        if (l == 0.0f && level[i] < 1.0e-5f) level[i] = 0.0f;
        pan[i] += first ? p - pan[i] : k * (p - pan[i]);
        const float a = (pan[i] + 1.0f) * 0.785398163f;
        const float wl = level[i] * std::cos (a) * 1.41421356f, wr = level[i] * std::sin (a) * 1.41421356f;
        if (first) { mixL[i].set (wl); mixR[i].set (wr); }
        mixL[i].to (wl);
        mixR[i].to (wr);
    }
    const float vol = std::clamp (P.volume, 0.0f, 1.0f);
    volumeNow += first ? vol - volumeNow : k * (vol - volumeNow);
    if (vol == 0.0f && volumeNow < 1.0e-5f) volumeNow = 0.0f;
    if (first) master.set (0.0f);
    master.to (kLoudness * 2.0f * volumeNow * volumeNow * ampNow * fadeNow);

    // ---- for the panel
    for (int v = 0; v < 3; ++v) view.voice[v].store ((float) (pitchNow[v] + tonicNow), std::memory_order_relaxed);
    view.noise.store ((float) (pitchNow[3] + tonicNow), std::memory_order_relaxed);
    view.centroid.store ((float) centroid, std::memory_order_relaxed);
    view.flux.store ((float) fluxNow, std::memory_order_relaxed);
    view.interval.store ((float) interval, std::memory_order_relaxed);
    view.steps.store (steps, std::memory_order_relaxed);
    view.triad.store (triad ? 1 : 0, std::memory_order_relaxed);
    first = false;
    ++ticks;
}

// H: how loud each harmonic is. Centroid is the loudest; Flux sets how steeply the others fall away from it; a locked one is
// at full level. The result is brought to the same loudness whatever the shape (voice by voice, as the ear hears it).
void Engine::harmonicLevels (double at, double flux, const double* hz, const double* weight, float dev, float fmHz)
{
    const uint32_t locks = handLive | patternLocks;
    const double slope = 36.0 * std::pow (flux, 1.6), lift = 8.0 * std::pow (1.0 - flux, 4.0);
    const double lockStep = smooth (0.004);
    double a[kNumHarmonics], sum = 0.0, top = 0.0;
    for (int h = 0; h < kNumHarmonics; ++h)
    {
        const double d = std::fabs (h + 1 - at);
        double x = db (-slope * d + lift * std::exp (-d * d / 0.7));
        const double want = (locks >> h) & 1u ? 1.0 : 0.0;
        lockAmt[h] += first ? want - lockAmt[h] : lockStep * (want - lockAmt[h]);
        x += (std::max (1.0, x) - x) * lockAmt[h];
        a[h] = x;
        sum += x * x;
        top = std::max (top, x);
    }
    for (int h = 0; h < kNumHarmonics; ++h) view.harmonic[h].store ((float) (a[h] / top), std::memory_order_relaxed);

    const auto k = (float) smooth (0.004);
    const double folds = fs - 20000.0;                     // what lies above this would come back as a false tone
    for (int v = 0; v < 3; ++v)
    {
        const double note = pitchNow[v] + tonicNow;
        double heard = 0.0, keep[kNumHarmonics];
        for (int h = 0; h < kNumHarmonics; ++h)
        {
            const double f = hz[v] * (h + 1);
            keep[h] = fadeOut (f, 18000.0, 20000.0);
            if (dev > 0.0005f) keep[h] *= fadeOut (f * (1.0 + dev) + 4.0 * fmHz, folds - 16000.0, folds - 8000.0);
            const int i = std::clamp ((int) ((note + harmonicSemis[h] + 40.0) * 4.0 + 0.5), 0, kEarPoints - 1);
            if (f < 20000.0) heard += a[h] * a[h] * ear[i];
        }
        const double g = 0.62 * 0.577 * 1.414 * weight[v] / std::sqrt (std::max (heard, sum * 0.05));
        for (int h = 0; h < kNumHarmonics; ++h)
        {
            const auto want = (float) (a[h] * g * keep[h]);
            if (first) ampA[h][v] = ampB[h][v] = want;
            const float s0 = ampB[h][v] * phaseCos[h], c0 = ampB[h][v] * phaseSin[h];
            ampA[h][v] += k * (want - ampA[h][v]);          // two gentle steps: a jump of Centroid fades from one shape to the
            ampB[h][v] += k * (ampA[h][v] - ampB[h][v]);    // other instead of rushing through all that lies between
            const float s = ampB[h][v] * phaseCos[h], c = ampB[h][v] * phaseSin[h];
            hs[h][v] = s0;
            hc[h][v] = c0;
            dhs[h][v] = (s - s0) * (1.0f / kTick);
            dhc[h][v] = (c - c0) * (1.0f / kTick);
        }
    }
}

// Ten sines, evenly spaced. All move the same way; each is loudest in the middle and silent where it starts again.
void Engine::spiralTick (double interval, double centroid, double flux, double note)
{
    const double want = chord::spiralSpacing (centroid);
    spacing += first ? want - spacing : smooth (0.02) * (want - spacing);
    spin += chord::spiralSpeed (interval) / spacing * kTick / fs;
    spin -= kSpiralTones * std::floor (spin / kSpiralTones);
    for (int k = 0; k < kSpiralTones; ++k)
    {
        double q = k + spin;
        q -= kSpiralTones * std::floor (q / kSpiralTones);
        const double pos = q - kSpiralTones / 2;
        const auto r = (int64_t) std::floor ((double) ticks * kTick / fs / 0.05 + 0.1 * k);
        toneDrift[k] += smooth (0.12) * ((double) random (16 + k, r) - toneDrift[k]);
        const double at = note + 12.0 * (spacing * pos + toneDrift[k] * flux * flux);
        const double f = noteToHz (at);
        double g = (0.5 + 0.5 * std::cos (kTau * pos / kSpiralTones)) * fadeOut (f, 16000.0, 20000.0);
        if (f > 2500.0) g *= std::pow (2500.0 / f, 0.35);
        const double in = std::min (f, 20000.0) / fs;
        if (first) { toneInc[k] = in; toneGain[k].set ((float) (0.69 * g)); }
        dToneInc[k] = (in - toneInc[k]) / kTick;
        toneGain[k].to ((float) (0.69 * g));
        view.toneNote[k].store ((float) at, std::memory_order_relaxed);
        view.toneLevel[k].store ((float) g, std::memory_order_relaxed);
    }
}

// ------------------------------------------------------------------------------------------------ sound

void Engine::render (float* outL, float* outR, int n)
{
    if (master.v == 0.0f && master.d == 0.0f)
    {
        // Silent (the envelope has closed): only the phases go on. (Every ramp starts its next tick from its goal.)
        for (int i = 0; i < n; ++i)
        {
            for (int v = 0; v < 4; ++v)
            {
                inc[v] += dInc[v];
                const double p = ph[v] + inc[v];
                ph[v] = p >= 1.0 ? p - 1.0 : p;
            }
            for (int k = 0; k < kSpiralTones; ++k)
            {
                toneInc[k] += dToneInc[k];
                const double p = tonePh[k] + toneInc[k];
                tonePh[k] = p >= 1.0 ? p - 1.0 : p;
            }
            fmPh += fmInc;
            fmPh -= (double) (int) fmPh;
            fmInc += dFmInc;
        }
        std::fill (outL, outL + n, 0.0f);
        std::fill (outR, outR + n, 0.0f);
        return;
    }

    const bool useH = mixL[1].v != 0.0f || mixL[1].d != 0.0f || mixR[1].v != 0.0f || mixR[1].d != 0.0f;
    const bool useP = mixL[2].v != 0.0f || mixL[2].d != 0.0f || mixR[2].v != 0.0f || mixR[2].d != 0.0f;
    const bool fmOn = fmDev.v != 0.0f || fmDev.d != 0.0f;
    const int fmWave = params.fmWave;
    alignas (32) float gp[4] = {}, dgp[4] = {};
    for (int v = 0; v < 3; ++v) { gp[v] = gainP[v].v; dgp[v] = gainP[v].d; }
    float w[9], dw[9];
    for (int q = 1; q <= 8; ++q) { w[q] = ratioW[q].v; dw[q] = ratioW[q].d; }

    for (int i = 0; i < n; ++i)
    {
        // FM: linear, the same for every voice; it may push the frequency through zero.
        double bendBy = 1.0;
        if (fmOn)
        {
            fmPh += fmInc;
            fmPh -= (double) (int) fmPh;
            const float s = sinTurns ((float) fmPh), s2 = s * s;
            float m = s;
            if (fmWave == FmTriangle)                                   // a triangle from its first four partials
                m = 0.83f * s * (1.0f - (3.0f - 4.0f * s2) / 9.0f + (5.0f - 20.0f * s2 + 16.0f * s2 * s2) / 25.0f
                                 - (7.0f - 56.0f * s2 + 112.0f * s2 * s2 - 64.0f * s2 * s2 * s2) / 49.0f);
            else if (fmWave == FmNoise) m = std::clamp (lastNoise, -1.0f, 1.0f);
            bendBy += (double) (m * fmDev.v);
        }
        fmInc += dFmInc;
        fmDev.v += fmDev.d;

        alignas (32) float x[4], s[4], c[4];
        for (int v = 0; v < 4; ++v)
        {
            inc[v] += dInc[v];
            double p = ph[v] + inc[v] * bendBy + pull[v];
            p = p >= 1.0 ? p - 1.0 : p;
            p = p < 0.0 ? p + 1.0 : p;
            ph[v] = p;
            x[v] = (float) p;
        }
        for (int v = 0; v < 4; ++v) s[v] = sinTurns (x[v]);
        for (int v = 0; v < 4; ++v) c[v] = sinTurns (x[v] + 0.25f);

        float H = 0.0f, P = 0.0f;
        if (spiral)
        {
            for (int k = 0; k < kSpiralTones; ++k)
            {
                toneInc[k] += dToneInc[k];
                tonePh[k] += toneInc[k];
                tonePh[k] -= (double) (int) tonePh[k];
                toneGain[k].v += toneGain[k].d;
                const float y = toneGain[k].v * sinTurns ((float) tonePh[k]);
                if (k & 1) P += y; else H += y;
            }
        }
        else
        {
            alignas (32) float sum[4] = {}, sh[4], ch[4];
            for (int v = 0; v < 4; ++v) { sh[v] = s[v]; ch[v] = c[v]; }
            if (useH)
            {
                for (int h = 0; h < kNumHarmonics; ++h)
                    for (int v = 0; v < 4; ++v)
                    {
                        hs[h][v] += dhs[h][v];
                        hc[h][v] += dhc[h][v];
                        sum[v] += hs[h][v] * sh[v] + hc[h][v] * ch[v];
                        const float next = ch[v] * c[v] - sh[v] * s[v];          // on to the next harmonic
                        sh[v] = sh[v] * c[v] + ch[v] * s[v];
                        ch[v] = next;
                    }
                H = sum[0] + sum[1] + sum[2];
            }
            if (useP)
            {
                alignas (32) float mod[4] = {}, s0[4] = {}, s1[4], y[4];
                for (int v = 0; v < 4; ++v) s1[v] = s[v];
                for (int q = 1; q <= 8; ++q)
                    for (int v = 0; v < 4; ++v)
                    {
                        mod[v] += w[q] * s1[v];
                        const float s2 = 2.0f * c[v] * s1[v] - s0[v];
                        s0[v] = s1[v];
                        s1[v] = s2;
                    }
                for (int v = 0; v < 4; ++v) y[v] = sinTurns (x[v] + index.v * mod[v]) * gp[v];
                P = y[0] + y[1] + y[2];
            }
        }
        for (int q = 1; q <= 8; ++q) w[q] += dw[q];
        for (int v = 0; v < 4; ++v) gp[v] += dgp[v];
        index.v += index.d;

        rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
        float white = (float) ((double) (int64_t) rng * 1.0842021724855044e-19);
        white = n2.low (n1.low (white, noiseG, 1.8478f), noiseG, 0.7654f);
        const float N = (noiseSteady.v + noiseLevel.v * white) * s[3];
        noiseSteady.v += noiseSteady.d;
        noiseLevel.v += noiseLevel.d;
        lastNoise = N;

        const float part[3] = { N, H, P };
        float l = 0.0f, r = 0.0f;
        for (int k = 0; k < 3; ++k)
        {
            l += part[k] * mixL[k].v;
            r += part[k] * mixR[k].v;
            mixL[k].v += mixL[k].d;
            mixR[k].v += mixR[k].d;
        }
        outL[i] = l * master.v;
        outR[i] = r * master.v;
        master.v += master.d;
    }
    for (int v = 0; v < 3; ++v) gainP[v].v = gp[v];
    for (int q = 1; q <= 8; ++q) ratioW[q].v = w[q];
}

void Engine::process (float* const* out, int numChannels, int numSamples)
{
    float bufL[kTick], bufR[kTick];
    float peak = 0.0f;
    bool held = false;
    for (int pos = 0; pos < numSamples;)
    {
        if (tickPos == 0) tick();
        const int n = std::min (numSamples - pos, (kTick - tickPos) / factor);     // project samples up to the next tick
        render (bufL, bufR, n * factor);
        tickPos += n * factor;
        sinceAnchor += n * factor;
        if (tickPos >= kTick)
            tickPos = 0;
        for (int i = 0; i < n; ++i)
        {
            float l = factor > 1 ? decim[0].process (bufL + i * factor) : bufL[i];
            float r = factor > 1 ? decim[1].process (bufR + i * factor) : bufR[i];
            l += tailL; r += tailR;
            tailL *= tailCoef; tailR *= tailCoef;
            if (! std::isfinite (l) || ! std::isfinite (r)) { l = r = 0.0f; }
            // The safety limiter: it turns down at once and comes back gently. It cannot be switched off.
            const float top = std::max (std::fabs (l), std::fabs (r));
            const float want = top > kCeiling ? kCeiling / top : 1.0f;
            if (want < limiter) { limiter = want; held = true; }
            else limiter += (1.0f - limiter) * limiterCoef;
            if (top * limiter > kCeiling) limiter = want;
            l *= limiter; r *= limiter;
            peak = std::max (peak, top * limiter);
            lastL = l; lastR = r;
            if (numChannels > 1) { out[0][pos + i] = l; out[1][pos + i] = r; }
            else out[0][pos + i] = 0.5f * (l + r);
        }
        pos += n;
    }
    if (std::fabs (tailL) < 1.0e-9f) tailL = 0.0f;
    if (std::fabs (tailR) < 1.0e-9f) tailR = 0.0f;
    if (peak > outPeak.load (std::memory_order_relaxed)) outPeak.store (peak, std::memory_order_relaxed);
    if (held) limited.store (true, std::memory_order_relaxed);
}
} // namespace harmonicstold
