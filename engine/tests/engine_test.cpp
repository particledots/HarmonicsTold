// Self-test for the Harmonics Told engine. Run automatically by the build; the build fails if any check fails.
//
// Everything is measured in the sound the engine makes, or in what it reports to the panel: tuning, what Flux and Centroid
// do to each voice, false tones, clicks, loudness, locks, the two patterns, Shift Register, Spiraltone, Movement, notes and
// envelope, repeatability, the limiter, the presets, and CPU.

#include "harmonicstold/Engine.h"
#include "harmonicstold/Presets.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>
#include <string>
#include <vector>

using namespace harmonicstold;

static int failures = 0, checks = 0;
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

static const double kPi = 3.14159265358979323846;
using Wave = std::vector<float>;
struct Stereo { Wave l, r; };

// ------------------------------------------------------------------------------------------------ helpers

// Runs an engine as Logic would: blocks, tempo, place in the song.
struct Player
{
    Engine e;
    Params p;
    double sr;
    int block;
    bool playing = false, offline = false;
    double bpm = 120.0, ppq = 0.0, bar = 4.0;
    std::function<void (Params&, double)> automate;        // called before each block with the time in seconds
    double clock = 0.0;

    explicit Player (const Params& q, double rate = 48000.0, int blockSize = 256) : p (q), sr (rate), block (blockSize)
    {
        e.setParams (p);
        e.prepare (sr, block);
    }
    Stereo run (double seconds)
    {
        const auto n = (size_t) (seconds * sr + 0.5);
        Stereo s { Wave (n), Wave (n) };
        for (size_t at = 0; at < n;)
        {
            const int m = (int) std::min<size_t> ((size_t) block, n - at);
            if (automate) automate (p, clock);
            e.setParams (p);
            e.setTransport (bpm, playing, ppq, bar, offline);
            float* ch[2] = { s.l.data() + at, s.r.data() + at };
            e.process (ch, 2, m);
            at += (size_t) m;
            clock += m / sr;
            ppq += m / sr * bpm / 60.0;
        }
        return s;
    }
};

static void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const std::complex<double> wl = std::polar (1.0, -2.0 * kPi / (double) len);
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

struct Spectrum
{
    std::vector<double> mag;
    double hzPerBin;
    Spectrum (const Wave& x, double sr, size_t from, size_t size = 65536)
    {
        std::vector<std::complex<double>> a (size);
        for (size_t i = 0; i < size; ++i)
        {
            const double t = 2.0 * kPi * (double) i / (double) size;      // a window whose skirts fall below -110 dB
            const double w = 0.27105140069342 - 0.43329793923448 * std::cos (t) + 0.21812299954311 * std::cos (2 * t)
                             - 0.06592544638803 * std::cos (3 * t) + 0.01081174209837 * std::cos (4 * t) - 0.00077658482522 * std::cos (5 * t)
                             + 0.00001388721735 * std::cos (6 * t);
            a[i] = (from + i < x.size() ? (double) x[from + i] : 0.0) * w;
        }
        fft (a);
        mag.resize (size / 2);
        for (size_t i = 0; i < mag.size(); ++i) mag[i] = std::abs (a[i]);
        hzPerBin = sr / (double) size;
    }
    double top() const { return *std::max_element (mag.begin(), mag.end()); }
    // the strongest tones, as MIDI notes, lowest first
    std::vector<double> tones (int most, double floorDb = -40.0) const
    {
        auto m = mag;
        const double limit = top() * std::pow (10.0, floorDb / 20.0);
        std::vector<double> out;
        for (int k = 0; k < most; ++k)
        {
            const auto i = (size_t) (std::max_element (m.begin() + 2, m.end() - 2) - m.begin());
            if (m[i] < limit) break;
            const double a = std::log (mag[i - 1]), b = std::log (mag[i]), c = std::log (mag[i + 1]);
            out.push_back (69.0 + 12.0 * std::log2 (((double) i + 0.5 * (a - c) / (a - 2 * b + c)) * hzPerBin / 440.0));
            for (size_t j = i > 14 ? i - 14 : 0; j < std::min (m.size(), i + 15); ++j) m[j] = 0.0;
        }
        std::sort (out.begin(), out.end());
        return out;
    }
    // power between two frequencies
    double power (double lo, double hi) const
    {
        double s = 0.0;
        for (size_t i = 0; i < mag.size(); ++i) { const double f = (double) i * hzPerBin; if (f >= lo && f < hi) s += mag[i] * mag[i]; }
        return s;
    }
};

// Loudness as a meter shows it (BS.1770 weighting, both channels, no gate), from sample 'from' to 'to'. 48 kHz.
static double loudness (const Stereo& s, size_t from = 0, size_t to = (size_t) -1)
{
    to = std::min (to, s.l.size());
    double power = 0.0;
    for (const Wave* w : { &s.l, &s.r })
    {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0, u1 = 0, u2 = 0, v1 = 0, v2 = 0, sum = 0;
        for (size_t i = from > 4800 ? from - 4800 : 0; i < to; ++i)
        {
            const double x = (*w)[i];
            const double y = 1.53512485958697 * x - 2.69169618940638 * x1 + 1.19839281085285 * x2 + 1.69065929318241 * y1 - 0.73248077421585 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            const double v = y - 2.0 * u1 + u2 + 1.99004745483398 * v1 - 0.99007225036621 * v2;
            u2 = u1; u1 = y; v2 = v1; v1 = v;
            if (i >= from) sum += v * v;
        }
        power += sum / (double) (to - from);
    }
    return -0.691 + 10.0 * std::log10 (std::max (power, 1.0e-12));
}

static double peakOf (const Stereo& s, size_t from = 0)
{
    double m = 0.0;
    for (size_t i = from; i < s.l.size(); ++i) m = std::max ({ m, (double) std::fabs (s.l[i]), (double) std::fabs (s.r[i]) });
    return m;
}
static double rms (const Wave& w, size_t from, size_t to)
{
    double s = 0.0;
    for (size_t i = from; i < to; ++i) s += (double) w[i] * w[i];
    return std::sqrt (s / (double) std::max<size_t> (1, to - from));
}
static bool same (const Stereo& a, const Stereo& b) { return a.l == b.l && a.r == b.r; }

// Only one of N, H, P, in the middle, well below the limiter.
static Params solo (char which)
{
    Params p;
    p.levelN = which == 'N' ? 1.0f : 0.0f;
    p.levelH = which == 'H' ? 1.0f : 0.0f;
    p.levelP = which == 'P' ? 1.0f : 0.0f;
    p.panN = p.panH = p.panP = 0.0f;
    p.volume = 0.48f;
    return p;
}

// ------------------------------------------------------------------------------------------------ tuning

static bool tonesAre (const std::vector<double>& got, std::vector<double> want, double cents)
{
    std::sort (want.begin(), want.end());
    if (got.size() != want.size()) return false;
    for (size_t i = 0; i < want.size(); ++i) if (std::fabs (got[i] - want[i]) * 100.0 > cents) return false;
    return true;
}
static std::string list (const std::vector<double>& v)
{
    std::string s;
    for (double x : v) { char b[32]; std::snprintf (b, sizeof b, "%.3f ", x); s += b; }
    return s;
}

static void testTuning()
{
    // P with Flux at the right is three pure sines: the notes can be read straight off the spectrum.
    struct Case { const char* what; double interval; float degree; std::vector<double> want; };
    const auto M = chord::kMeantone;
    std::vector<Case> cases = {
        { "second inversion", 0.05, 0.0f, { 60.0, 60.0 + M[2], 60.0 + M[4] - 12.0 } },
        { "first inversion", 0.2, 0.0f, { 60.0, 48.0 + M[2], 48.0 + M[4] } },
        { "root triad", 0.33, 0.0f, { 60.0, 60.0 + M[2], 60.0 + M[4] } },
        { "fifth", 0.5, 0.0f, { 60.0, 67.0 } },
        { "unison", 0.8, 0.0f, { 60.0 } },
        { "octaves", 1.0, 0.0f, { 48.0, 60.0, 72.0 } },
        { "a whole-tone cluster", 0.8 + 0.2 * 2.0 / 12.0, 0.0f, { 58.0, 60.0, 62.0 } },
        { "stacked fifths", 0.8 + 0.2 * 7.0 / 12.0, 0.0f, { 53.0, 60.0, 67.0 } },
        { "fifth, Degree +5 semitones", 0.5, 5.0f / 12.0f, { 65.0, 72.0 } },
        { "unison, Degree -24", 0.8, -2.0f, { 36.0 } },
    };
    for (int d = -14; d <= 14; d += 1)
        cases.push_back ({ "a triad of the scale", 0.33, (float) d / 7.0f, { 60.0 + chord::meantone (d), 60.0 + chord::meantone (d + 2), 60.0 + chord::meantone (d + 4) } });
    for (const auto& c : cases)
    {
        Params p = solo ('P');
        p.flux = 1.0f; p.interval = (float) c.interval; p.degree = c.degree;
        Player pl (p);
        const auto s = pl.run (1.8);
        const auto got = Spectrum (s.l, 48000.0, 16000).tones (4);
        CHECK (tonesAre (got, c.want, 0.6), "%s (Degree %.2f): %s", c.what, c.degree, list (got).c_str());
    }
    // The qualities: I ii iii IV V vi vii
    const int q[7] = { chord::Major, chord::Minor, chord::Minor, chord::Major, chord::Major, chord::Minor, chord::Diminished };
    for (int d = -14; d <= 14; ++d)
    {
        CHECK (chord::quality (d) == q[((d % 7) + 7) % 7], "quality of step %d", d);
        const double third = chord::meantone (d + 2) - chord::meantone (d), fifth = chord::meantone (d + 4) - chord::meantone (d);
        CHECK ((chord::quality (d) == chord::Major) == (third > 3.5) && (chord::quality (d) == chord::Diminished) == (fifth < 6.5), "step %d: third %.2f fifth %.2f", d, third, fifth);
    }
    // Scale on: every triad note is a whole note of the scale; the tonic's own note stays
    for (int scale = 1; scale <= scales::kNumScales; ++scale)
        for (int key = 0; key < 12; key += 5)
            for (int d = -14; d <= 14; ++d)
            {
                const double tonic = chord::snapTonic (61.3, 0, scale, key);
                const auto n = chord::notes (tonic, 0.33, d, scale, key);
                const int mask = scales::maskFor (scale);
                bool ok = true;
                for (double v : n.voice) ok = ok && v == std::round (v) && ((mask >> chord::wrap ((int) v - key, 12)) & 1);
                CHECK (ok, "scale %d key %d step %d: %.2f %.2f %.2f", scale, key, d, n.voice[0], n.voice[1], n.voice[2]);
            }
    CHECK (chord::snapTonic (61.4, 0, 0, 0) == 61.4 && chord::snapTonic (61.4, 1, 0, 0) == 61.0 && chord::snapTonic (65.0, 2, 0, 0) == 67.0
           && chord::snapTonic (62.0, 2, 0, 0) == 60.0 && chord::snapTonic (71.0, 2, 0, 0) == 72.0, "Pitch Snap");
    // Interval moves without a jump anywhere beyond the triads
    double worst = 0.0;
    for (int i = 4001; i < 10000; ++i)
    {
        const auto a = chord::notes (60.0, i * 1e-4, 0, 0, 0), b = chord::notes (60.0, (i + 1) * 1e-4, 0, 0, 0);
        for (int v = 0; v < 3; ++v) worst = std::max (worst, std::fabs (a.voice[v] - b.voice[v]));
    }
    CHECK (worst < 0.8, "Interval's biggest jump %.3f semitones", worst);      // (the small holds at fifth, unison, octaves)
    std::printf ("tuning: %d chords measured in the sound, all within 0.6 cents; 28 scales\n", (int) cases.size());
}

// ------------------------------------------------------------------------------------------------ what Flux and Centroid do

static void testVoices()
{
    auto spectrum = [] (Params p) { Player pl (p); return Spectrum (pl.run (1.9).l, 48000.0, 24000); };
    const double f0 = 261.6255653;
    auto harmonic = [&] (const Spectrum& s, int h) { return std::sqrt (s.power (f0 * h - 12, f0 * h + 12)); };

    // H: Centroid is the loudest harmonic, and at Flux right nearly the only one
    for (int h : { 1, 5, 12, 24 })
    {
        Params p = solo ('H');
        p.interval = 0.8f; p.centroid = (float) (h - 1) / 23.0f; p.flux = 1.0f;
        const auto s = spectrum (p);
        int loudest = 1;
        for (int k = 1; k <= 24; ++k) if (harmonic (s, k) > harmonic (s, loudest)) loudest = k;
        const double next = std::max (h > 1 ? harmonic (s, h - 1) : 0.0, h < 24 ? harmonic (s, h + 1) : 0.0);
        CHECK (loudest == h && next < 0.02 * harmonic (s, h), "Flux right: harmonic %d alone (loudest %d, neighbour %.3f)", h, loudest, next / harmonic (s, h));
    }
    {
        Params p = solo ('H');
        p.interval = 0.8f; p.centroid = 11.0f / 23.0f; p.flux = 0.0f;
        const auto s = spectrum (p);
        double lo = 1e9, hi = 0;
        for (int k = 1; k <= 24; ++k) if (k < 11 || k > 13) { lo = std::min (lo, harmonic (s, k)); hi = std::max (hi, harmonic (s, k)); }
        CHECK (hi / lo < 1.1 && harmonic (s, 12) > 2.0 * hi, "Flux left: all 24 equal (%.2f), Centroid stands out (%.2f)", hi / lo, harmonic (s, 12) / hi);
    }
    // P: most partials at the left, a pure sine at the right; the ratio blends neighbours
    {
        int count[3] = {};
        const float flux[3] = { 0.0f, 0.5f, 1.0f };
        for (int i = 0; i < 3; ++i)
        {
            Params p = solo ('P');
            p.interval = 0.8f; p.centroid = 1.0f / 7.0f; p.flux = flux[i];
            const auto s = spectrum (p);
            for (int k = 1; k <= 60; ++k) if (harmonic (s, k) > 0.01 * std::sqrt (s.power (20, 20000))) ++count[i];
        }
        CHECK (count[0] > count[1] && count[1] > count[2] && count[2] == 1 && count[0] >= 8, "P partials: %d, %d, %d", count[0], count[1], count[2]);
        Params p = solo ('P');
        p.interval = 0.8f; p.centroid = 1.5f / 7.0f; p.flux = 0.8f;                 // ratio 2.5: an even mix of 2 and 3
        const auto s = spectrum (p);
        CHECK (std::fabs (harmonic (s, 3) / harmonic (s, 4) - 1.0) < 0.15, "ratio 2.5: partials 3 and 4 alike (%.2f)", harmonic (s, 3) / harmonic (s, 4));
    }
    // N: wide at the left, narrow at the right; Interval and Centroid do nothing to it
    {
        double share[3] = {};
        const float flux[3] = { 0.0f, 0.5f, 1.0f };
        for (int i = 0; i < 3; ++i)
        {
            Params p = solo ('N');
            p.flux = flux[i];
            const auto s = spectrum (p);
            share[i] = s.power (f0 - 60, f0 + 60) / s.power (20, 22000);
        }
        CHECK (share[0] < 0.05 && share[1] > share[0] && share[2] > 0.999, "noise close to the pitch: %.3f, %.3f, %.4f", share[0], share[1], share[2]);
        Params a = solo ('N'), b = a;
        b.centroid = 0.9f; b.interval = 0.9f;
        Player pa (a), pb (b);
        CHECK (same (pa.run (0.5), pb.run (0.5)), "Interval and Centroid leave N alone");
    }
    // FM reaches all three
    for (char w : { 'N', 'H', 'P' })
    {
        Params a = solo (w), b = a;
        b.fmDepth = 0.5f;
        Player pa (a), pb (b);
        const auto x = pa.run (0.5), y = pb.run (0.5);
        double d = 0;
        for (size_t i = 0; i < x.l.size(); ++i) d = std::max (d, (double) std::fabs (x.l[i] - y.l[i]));
        CHECK (d > 0.02, "FM changes %c (%.3f)", w, d);
    }
    std::printf ("voices: Centroid and Flux do what they say on N, H and P; FM reaches all three\n");
}

// ------------------------------------------------------------------------------------------------ false tones

static void testAliasing()
{
    double worstPlain = -200, worstFm = -200;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (double tonic : { 48.3, 72.3, 84.3, 96.3 })
            for (char w : { 'H', 'P' })
                for (float flux : { 0.0f, 0.4f })
                    for (float fm : { 0.0f, 0.5f, 1.0f })
                    {
                        Params p = solo (w);
                        p.tonic = (float) tonic; p.interval = 0.8f; p.flux = flux;
                        p.centroid = w == 'H' ? 0.5f : 1.0f;
                        p.fmDepth = fm; p.fmRatio = fm > 0.0f ? 2 : 0;           // ratio 1: every sideband is a harmonic too
                        p.volume = 0.35f;
                        Player pl (p, sr);
                        const size_t n = 65536;
                        const auto s = pl.run (((double) n + 20000.0) / sr);
                        const Spectrum sp (s.l, sr, 20000, n);
                        const double f = 440.0 * std::pow (2.0, (std::round (tonic * 1e6) * 1e-6 - 69.0) / 12.0);
                        double bad = 0.0;
                        for (size_t i = 0; i < sp.mag.size(); ++i)
                        {
                            const double hz = (double) i * sp.hzPerBin;
                            if (hz < 30.0 || hz > 20000.0) continue;
                            if (std::fabs (hz - f * std::round (hz / f)) > 9.0 * sp.hzPerBin) bad = std::max (bad, sp.mag[i]);
                        }
                        const double rel = 20.0 * std::log10 (std::max (bad, 1e-12) / sp.top());
                        (fm > 0.0f ? worstFm : worstPlain) = std::max (fm > 0.0f ? worstFm : worstPlain, rel);
                        CHECK (rel < (fm > 0.0f ? -55.0 : -75.0), "%c, Tonic %.1f, Flux %.1f, FM %.1f, %.0f Hz: false tones at %.0f dB", w, tonic, flux, fm, sr, rel);
                    }
    std::printf ("aliasing: false tones at most %.0f dB, with deep FM %.0f dB (44.1, 48 and 96 kHz)\n", worstPlain, worstFm);
}

// ------------------------------------------------------------------------------------------------ clicks

// Throws a control from one end to the other every quarter second and compares what appears above 9 kHz with the same two
// settings standing still. A click is a burst up there.
static double burst (const Stereo& s, size_t from)
{
    // 4th-order high-pass at 9 kHz, twice
    double z[2][4] = {};
    const double w = std::tan (kPi * 9000.0 / 48000.0);
    double top = 0.0;
    Wave x = s.l;
    for (int pass = 0; pass < 2; ++pass)
        for (int b = 0; b < 2; ++b)
        {
            const double q = b == 0 ? 0.541196100146197 : 1.306562964876377, n = 1.0 / (1.0 + w / q + w * w);
            const double a1 = 2.0 * (w * w - 1.0) * n, a2 = (1.0 - w / q + w * w) * n;
            double *m = z[b], x1 = 0, x2 = 0, y1 = 0, y2 = 0;
            (void) m;
            for (float& v : x)
            {
                const double y = n * (v - 2.0 * x1 + x2) - a1 * y1 - a2 * y2;
                x2 = x1; x1 = v; y2 = y1; y1 = y;
                v = (float) y;
            }
        }
    for (size_t i = from; i < x.size(); ++i) top = std::max (top, (double) std::fabs (x[i]));
    return 20.0 * std::log10 (std::max (top, 1e-9));
}

static void testClicks()
{
    struct Throw { const char* what; std::function<void (Params&, bool)> set; };
    const std::vector<Throw> throws = {
        { "Centroid", [] (Params& p, bool b) { p.centroid = b ? 1.0f : 0.0f; } },
        { "Flux", [] (Params& p, bool b) { p.flux = b ? 1.0f : 0.3f; } },
        { "Interval", [] (Params& p, bool b) { p.interval = b ? 0.9f : 0.05f; } },
        { "Interval across the triads' edge", [] (Params& p, bool b) { p.interval = b ? 0.45f : 0.39f; } },
        { "Degree", [] (Params& p, bool b) { p.degree = b ? 0.6f : -1.0f; } },
        { "Tonic", [] (Params& p, bool b) { p.tonic = b ? 70.0f : 40.0f; } },
        { "Volume", [] (Params& p, bool b) { p.volume = b ? 0.48f : 0.0f; } },
        { "the levels", [] (Params& p, bool b) { p.levelN *= 1.0f; p.levelH = b ? p.levelH : p.levelH; p.panN = p.panH = p.panP = b ? 1.0f : -1.0f; } },
        { "Fine", [] (Params& p, bool b) { p.fine = b ? 1.0f : -1.0f; } },
        { "H-Lock", [] (Params& p, bool b) { p.hLock = b; p.centroid = b ? 0.3f : 0.1f; } },
        { "FM depth", [] (Params& p, bool b) { p.fmDepth = b ? 0.3f : 0.0f; } },
        { "Mode", [] (Params& p, bool b) { p.mode = b ? ModeSpiral : ModeChords; } },
        { "Shift Register", [] (Params& p, bool b) { p.mode = b ? ModeShift : ModeChords; } },
        { "Scale", [] (Params& p, bool b) { p.scale = b ? 6 : 0; } },
        { "the envelope", [] (Params& p, bool b) { p.ampMode = b ? AmpEnv : AmpDrone; } },
    };
    double worst = -200.0;
    for (char w : { 'H', 'P', 'N' })
        for (const auto& t : throws)
        {
            if (w == 'N' && std::strcmp (t.what, "Flux") == 0) continue;          // (the noise itself reaches up there)
            Params base = solo (w);
            base.tonic = 48.2f; base.centroid = 0.2f; base.flux = w == 'N' ? 0.9f : 0.75f;
            double still = -200.0;
            for (bool b : { false, true }) { Params p = base; t.set (p, b); Player pl (p); still = std::max (still, burst (pl.run (0.6), 9600)); }
            Player pl (base);
            pl.automate = [&] (Params& p, double time) { t.set (p, ((int) (time / 0.25)) & 1); };
            const double got = burst (pl.run (2.0), 9600);
            worst = std::max (worst, got);
            CHECK (got < std::max (still + 3.0, -60.0), "%c, %s thrown end to end: %.0f dB above 9 kHz (still: %.0f)", w, t.what, got, still);
        }
    std::printf ("clicks: %d controls thrown end to end on N, H and P: at most %.0f dB above 9 kHz\n", (int) throws.size(), worst);
}

// ------------------------------------------------------------------------------------------------ loudness

static void testLoudness()
{
    double lo[3], hi[3];
    const char names[3] = { 'H', 'P', 'N' };
    for (int k = 0; k < 3; ++k)
    {
        lo[k] = 1e9; hi[k] = -1e9;
        for (float tonic : { 48.0f, 60.0f, 72.0f })
            for (float interval : { 0.05f, 0.33f, 0.5f, 0.8f, 1.0f })
                for (float flux : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
                    for (float centroid : { 0.0f, 0.15f, 0.3f, 0.6f, 1.0f })
                    {
                        if (names[k] == 'N' && (interval != 0.33f || centroid != 0.0f)) continue;
                        Params p = solo (names[k]);
                        p.tonic = tonic; p.interval = interval; p.flux = flux; p.centroid = centroid;
                        Player pl (p);
                        const double l = loudness (pl.run (names[k] == 'N' ? 6.0 : 1.4), 9600);
                        lo[k] = std::min (lo[k], l); hi[k] = std::max (hi[k], l);
                    }
    }
    std::printf ("loudness over Tonic, Interval, Flux, Centroid: H %.1f..%.1f, P %.1f..%.1f, N %.1f..%.1f LUFS\n", lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]);
    CHECK (hi[0] - lo[0] < 4.5, "H within %.1f dB", hi[0] - lo[0]);
    CHECK (hi[1] - lo[1] < 6.5, "P within %.1f dB", hi[1] - lo[1]);
    CHECK (hi[2] - lo[2] < 4.0, "N within %.1f dB", hi[2] - lo[2]);
    // Sweeping Interval slowly: no step in loudness, and unison reached by sliding never cancels
    for (char w : { 'H', 'P' })
    {
        Player pl (solo (w));
        pl.p.centroid = 0.15f; pl.p.flux = 0.5f;
        pl.automate = [] (Params& p, double t) { p.interval = (float) std::min (1.0, t / 16.0); };
        const auto s = pl.run (17.0);
        double worst = 0.0, last = loudness (s, 12000, 60000);
        for (size_t at = 36000; at + 48000 < s.l.size(); at += 24000) { const double l = loudness (s, at, at + 48000); worst = std::max (worst, std::fabs (l - last)); last = l; }
        CHECK (worst < 1.5, "%c, Interval swept: biggest half-second step %.2f dB", w, worst);
    }
}

// ------------------------------------------------------------------------------------------------ locks

static int bits (uint32_t m) { int n = 0; while (m) { n += (int) (m & 1u); m >>= 1; } return n; }

static void testLocks()
{
    auto press = [] (Player& pl, bool Params::* button) { pl.p.*button = true; pl.run (0.02); pl.p.*button = false; pl.run (0.02); };
    Params p = solo ('H');
    p.interval = 0.8f; p.flux = 0.9f;
    Player pl (p);
    for (int h : { 3, 7, 12 }) { pl.p.centroid = (float) (h - 1) / 23.0f; pl.run (0.05); press (pl, &Params::hLock); }
    CHECK (pl.e.liveLocks() == ((1u << 2) | (1u << 6) | (1u << 11)), "three harmonics locked (%x)", pl.e.liveLocks());
    CHECK (pl.e.handLocks() == pl.e.liveLocks(), "pressed while stopped: kept with the project");
    pl.p.centroid = 1.0f;
    const auto s = Spectrum (pl.run (1.9).l, 48000.0, 24000);
    auto harmonic = [&] (int h) { return std::sqrt (s.power (261.6256 * h - 12, 261.6256 * h + 12)); };
    for (int h : { 3, 7, 12 }) CHECK (std::fabs (harmonic (h) / harmonic (24) - 1.0) < 0.05, "locked harmonic %d at full level (%.2f)", h, harmonic (h) / harmonic (24));
    CHECK (harmonic (5) < 0.02 * harmonic (24), "the others are not");
    // Flux at zero clears; below 10 % nothing new is locked; Clear clears
    pl.p.flux = 0.0f; pl.run (0.2);
    CHECK (pl.e.liveLocks() == 0 && pl.e.handLocks() == 0, "Flux at zero clears the locks");
    pl.p.flux = 0.06f; pl.run (0.2); press (pl, &Params::hLock);
    CHECK (pl.e.liveLocks() == 0, "no new lock with Flux below 10 %%");
    pl.p.flux = 0.5f; pl.run (0.2); press (pl, &Params::hLock);
    CHECK (bits (pl.e.liveLocks()) == 1, "locked again");
    press (pl, &Params::hClear);
    CHECK (pl.e.liveLocks() == 0 && pl.e.handLocks() == 0, "Clear clears");
    // Clicking a bar
    pl.e.toggleLock (4); pl.run (0.01);
    CHECK (pl.e.liveLocks() == 16u && pl.e.handLocks() == 16u, "a click on harmonic 5 locks it");
    pl.e.toggleLock (4);
    CHECK (pl.e.handLocks() == 0u, "a second click takes it off, even before the sound has run");
    pl.run (0.01);
    CHECK (pl.e.liveLocks() == 0u, "... and in the sound");

    // The pattern: locks on its steps, clears after its rounds; locks made by hand stay, and come back when playback starts
    Params q = solo ('H');
    q.flux = 0.8f; q.centroid = 0.5f; q.move[MoveCentroid] = { 0.5f, ShapeRandomSteps, presets::Eighth, 0.2f };
    q.hClock = presets::StepEighth; q.hClearEvery = 1;
    Player r (q);
    r.e.setHandLocks (1u << 22);
    r.playing = true;
    r.block = 64;
    int most = 0, cleared = 0, last = 0;
    bool handStays = true;
    for (int i = 0; i < 600; ++i)
    {
        r.run (0.02);
        const int n = bits (r.e.liveLocks());
        handStays = handStays && ((r.e.liveLocks() >> 22) & 1u);
        most = std::max (most, n);
        if (n < last) ++cleared;
        last = n;
    }
    CHECK (most >= 4 && most <= 5 && cleared >= 4 && cleared <= 6 && handStays, "12 s at 120: four locks a round (%d with the one by hand), cleared each round (%d times)", most, cleared);
    CHECK (r.e.handLocks() == (1u << 22), "the pattern's locks are not saved");
    // Automation of Flux to zero while playing clears what sounds but not what is saved
    r.p.flux = 0.0f; r.run (0.1);
    CHECK (r.e.liveLocks() == 0 && r.e.handLocks() == (1u << 22), "Flux at zero while playing: silent locks, saved ones kept");
    r.p.flux = 0.8f; r.p.hClock = 0; r.playing = false; r.run (0.1); r.playing = true; r.run (0.1);
    CHECK (r.e.liveLocks() == (1u << 22), "playback starts: the locks made by hand are back (%x)", r.e.liveLocks());
    std::printf ("locks: button, clicks, Clear, Flux at zero, pattern and rounds, saved and restored\n");
}

// ------------------------------------------------------------------------------------------------ D-Gate, Shift Register

static void testPatterns()
{
    // D-Gate holds Degree between its steps
    Params p = solo ('P');
    p.interval = 0.8f; p.move[MoveDegree] = { 0.5f, ShapeRampUp, presets::Bar1, 0.2f };
    Player open (p, 48000.0, 64);
    open.playing = true;
    int changes = open.e.shown().gates.load();
    open.run (1.99);
    changes = open.e.shown().gates.load() - changes;
    CHECK (changes == 24, "no clock: every one of the 24 steps of a two-octave ramp sounds (%d)", changes);
    p.dClock = presets::StepQuarter; p.dLength = 0.05f;
    for (int i = 0; i < 8; ++i) p.dStep[i] = true;
    Player held (p, 48000.0, 64);
    held.playing = true;
    changes = held.e.shown().gates.load();
    held.run (1.99);
    changes = held.e.shown().gates.load() - changes;
    CHECK (changes >= 3 && changes <= 7, "a quarter-note clock: Degree changes only on its steps (%d)", changes);

    // Shift Register: one tone at first, then one voice per pulse
    Params s = solo ('P');
    s.mode = ModeShift; s.flux = 1.0f; s.interval = 0.75f;                  // chromatic
    Player shift (s, 48000.0, 64);
    auto voices = [&] { std::vector<double> v; for (auto& x : shift.e.shown().voice) v.push_back (std::round (x.load() * 100.0) / 100.0); return v; };
    shift.run (0.1);
    CHECK ((voices() == std::vector<double> { 60, 60, 60 }), "a single tone at first (%s)", list (voices()).c_str());
    shift.p.degree = 1.0f; shift.run (0.2);
    CHECK ((voices() == std::vector<double> { 60, 60, 60 }), "Degree alone changes nothing");
    shift.p.midiNotes = NotesDegree; shift.p.degree = 0.0f;
    const int keys[4] = { 64, 67, 71, 48 };
    const std::vector<std::vector<double>> want = { { 64, 60, 60 }, { 64, 67, 60 }, { 64, 67, 71 }, { 48, 67, 71 } };
    for (int i = 0; i < 4; ++i)
    {
        shift.e.noteOn (keys[i], 1.0f); shift.run (0.05); shift.e.noteOff (keys[i]); shift.run (0.05);
        CHECK (voices() == want[(size_t) i], "key %d moves the next voice (%s)", keys[i], list (voices()).c_str());
    }
    // The six note sets
    for (int set = 0; set < chord::kNumSets; ++set)
    {
        bool ok = true;
        int different = 0;
        double last = -99;
        for (double d = -2.0; d <= 2.0; d += 0.01)
        {
            const double n = chord::shiftNote (d, (set + 0.5) / 6.0);
            ok = ok && ((chord::kSetMask[set] >> chord::wrap ((int) n, 12)) & 1) && std::fabs (n) <= 24.0;
            if (n != last) { ++different; last = n; }
        }
        const int count[6] = { 13, 13, 13, 9, 49, 5 };
        CHECK (ok && different == count[set], "note set %s: %d notes over four octaves", chord::setName (set), different);
    }
    std::printf ("patterns: D-Gate holds and samples; the Shift Register moves one voice per pulse; six note sets\n");
}

// ------------------------------------------------------------------------------------------------ Spiraltone

static void testSpiral()
{
    for (float interval : { 0.75f, 0.25f, 0.5f })
    {
        Params p = solo ('H');
        p.levelP = 1.0f; p.mode = ModeSpiral; p.interval = interval; p.centroid = 0.0f; p.flux = 0.0f;
        Player pl (p, 48000.0, 64);
        pl.run (0.2);
        // follow the loudest tone: it must move the right way, and the loudness must stay
        int k = 0;
        for (int i = 1; i < kSpiralTones; ++i) if (pl.e.shown().toneLevel[i] > pl.e.shown().toneLevel[k]) k = i;
        const double before = pl.e.shown().toneNote[k];
        pl.run (0.5);
        const double moved = (pl.e.shown().toneNote[k] - before) / 12.0 / 0.5, want = chord::spiralSpeed (interval);
        CHECK (std::fabs (moved - want) < 0.02, "Interval %.2f: %.3f octaves a second (%.3f)", interval, moved, want);
        const auto s = pl.run (20.0);
        double lo = 1e9, hi = -1e9;
        for (size_t at = 0; at + 48000 <= s.l.size(); at += 48000) { const double l = loudness (s, std::max<size_t> (at, 9600), at + 48000); lo = std::min (lo, l); hi = std::max (hi, l); }
        CHECK (hi - lo < 1.0, "the loudness stays while it turns (%.2f dB)", hi - lo);
    }
    CHECK (chord::spiralSpeed (0.5) == 0.0 && chord::spiralSpeed (1.0) > 0.0 && chord::spiralSpeed (0.0) < 0.0, "still in the middle, up to the right, down to the left");
    CHECK (std::fabs (chord::spiralSpacing (0.0) - 1.0) < 1e-9 && chord::spiralSpacing (1.0) < 0.04, "spacing from an octave to very narrow");
    // As loud as the chords
    Params a = solo ('H'), b = a;
    b.mode = ModeSpiral; b.interval = 0.7f; b.levelP = 1.0f; a.levelP = 1.0f;
    Player pa (a), pb (b);
    const double la = loudness (pa.run (4.0), 9600), lb = loudness (pb.run (4.0), 9600);
    CHECK (std::fabs (la - lb) < 3.0, "Spiraltone %.1f LUFS, chords %.1f", lb, la);
    std::printf ("spiraltone: rises, falls and stands still as it should; %.1f LUFS beside the chords' %.1f\n", lb, la);
}

// ------------------------------------------------------------------------------------------------ Movement, notes, envelope

static void testPlaying()
{
    // Synced movement depends only on the place in the song, whatever came before
    Params p = solo ('H');
    for (auto& m : p.move) m = { 0.4f, ShapeRandomSteps, presets::Quarter, 0.2f };
    auto placeAt = [&] (double from, double to)
    {
        Player pl (p); pl.playing = true; pl.ppq = from;
        pl.run ((to - from) / 2.0);
        return std::vector<float> { pl.e.shown().centroid.load(), pl.e.shown().interval.load(), (float) pl.e.shown().steps.load() };
    };
    CHECK (placeAt (0.0, 16.5) == placeAt (12.0, 16.5), "bar 5 moves the same whether playback starts at bar 1 or bar 4");
    p.variation = 1;
    const auto other = placeAt (12.0, 16.5);
    p.variation = 0;
    CHECK (other != placeAt (12.0, 16.5), "another Variation, other random steps");
    // A synced ramp is where it should be, also in 3/4
    for (double bar : { 4.0, 3.0 })
    {
        Params q = solo ('H');
        q.centroid = 0.5f; q.move[MoveCentroid] = { 0.5f, ShapeRampUp, presets::Bar1, 0.2f };
        Player pl (q); pl.playing = true; pl.bar = bar; pl.ppq = 7.0 * bar;
        pl.run (0.5);                                                       // one beat
        CHECK (std::fabs (pl.e.shown().centroid.load() - 1.0 / bar) < 0.01, "one beat into a %.0f/4 bar: %.3f", bar, pl.e.shown().centroid.load());
    }
    // Keys: Tonic, and back to the knob when playback starts
    Params t = solo ('P');
    Player k (t, 48000.0, 64);
    k.run (0.05);
    CHECK (k.e.shown().voice[0].load() == 60.0f, "no note: the Tonic knob");
    k.e.noteOn (65, 1.0f); k.run (0.1);
    CHECK (k.e.shown().voice[0].load() == 65.0f, "a key sets the tonic (%.2f)", k.e.shown().voice[0].load());
    k.e.noteOff (65); k.run (0.3);
    CHECK (k.e.shown().voice[0].load() == 65.0f && rms (k.run (0.2).l, 0, 9600) > 0.01, "a drone stays on it");
    k.playing = true; k.run (0.1);
    CHECK (k.e.shown().voice[0].load() == 60.0f, "playback starts: back to the knob");
    k.e.pitchBend (2.0f); k.run (0.2);
    CHECK (std::fabs (k.e.shown().voice[0].load() - 62.0f) < 0.01f, "pitch bend");
    k.p.midiNotes = NotesIgnored; k.e.pitchBend (0.0f); k.e.noteOn (70, 1.0f); k.run (0.2);
    CHECK (std::fabs (k.e.shown().voice[0].load() - 60.0f) < 0.01f, "Ignored: keys do not move the pitch");
    // Glide
    {
        Params g = solo ('P');
        g.glide = 0.9f;
        Player pl (g, 48000.0, 64);
        pl.e.noteOn (60, 1.0f); pl.run (0.1); pl.e.noteOn (72, 1.0f); pl.run (0.1);
        const float mid = pl.e.shown().voice[0].load();
        pl.run (3.0);
        CHECK (mid > 60.5f && mid < 71.0f && std::fabs (pl.e.shown().voice[0].load() - 72.0f) < 0.01f, "Glide slides (%.2f on the way)", mid);
    }
    // Envelope: silent without a key, sounding with one, silent after the release; velocity
    Params e = solo ('H');
    e.ampMode = AmpEnv; e.envAttack = 0.0f; e.envRelease = 0.3f; e.velocity = 1.0f;
    {
        Player pl (e);
        CHECK (peakOf (pl.run (0.5)) == 0.0, "Env: silent with no key");
        pl.e.noteOn (60, 1.0f);
        const auto loud = pl.run (0.5);
        CHECK (rms (loud.l, 4800, 24000) > 0.02, "a key opens it");
        pl.e.noteOff (60); pl.run (0.6);
        CHECK (peakOf (pl.run (0.3)) < 1e-6, "silent after the release");
        pl.e.noteOn (60, 0.3f);
        const auto soft = pl.run (0.5);
        CHECK (std::fabs (rms (soft.l, 4800, 24000) / rms (loud.l, 4800, 24000) - 0.3) < 0.06, "velocity 30 %%: %.2f", rms (soft.l, 4800, 24000) / rms (loud.l, 4800, 24000));
        pl.e.noteOn (64, 1.0f); pl.e.noteOff (64); pl.run (0.1);
        CHECK (pl.e.shown().voice[0].load() == 60.0f && rms (pl.run (0.2).l, 0, 9600) > 0.005, "two keys: back to the one still held");
        pl.e.allNotesOff(); pl.run (0.6);
        CHECK (peakOf (pl.run (0.2)) < 1e-6, "All Notes Off");
    }
    // The envelope started by changes of Degree (the module's Gate output)
    e.envFrom = EnvDegree; e.interval = 0.8f; e.envSustain = 0.0f; e.envDecay = 0.4f;
    e.move[MoveDegree] = { 0.5f, ShapeRampUp, presets::Bar1, 0.2f };
    e.dClock = presets::StepQuarter; e.dLength = 0.2f;
    for (int i = 0; i < 8; ++i) e.dStep[i] = true;
    {
        Player pl (e);
        pl.playing = true;
        const auto s = pl.run (4.0);
        int strikes = 0;
        for (int b = 1; b < 8; ++b)
        {
            const auto at = (size_t) (b * 24000);
            if (rms (s.l, at + 200, at + 2200) > 3.0 * rms (s.l, at - 2200, at - 200)) ++strikes;
        }
        CHECK (strikes >= 6, "every change of Degree strikes the envelope (%d of 7)", strikes);
    }
    std::printf ("playing: Movement follows the song, keys, glide, bend, envelope from keys or from Degree\n");
}

// ------------------------------------------------------------------------------------------------ repeatable

static Params randomParams (std::mt19937& g)
{
    auto u = [&g] { return std::uniform_real_distribution<float> (0.0f, 1.0f) (g); };
    auto n = [&g] (int k) { return std::uniform_int_distribution<int> (0, k - 1) (g); };
    Params p;
    p.mode = n (3); p.variation = n (64); p.tonic = 24.0f + 72.0f * u(); p.fine = 2 * u() - 1; p.degree = 4 * u() - 2; p.interval = u();
    p.glide = n (2) ? u() : 0.0f; p.midiNotes = n (3); p.centroid = u(); p.flux = u(); p.hLock = n (2); p.hClear = n (8) == 0;
    p.fmDepth = n (2) ? u() : 0.0f; p.fmWave = n (3); p.fmTrack = n (2); p.fmRatio = n (kNumRatios); p.fmRate = 2000.0f * u() * u(); p.fmFine = 2 * u() - 1;
    for (auto& m : p.move) m = { 2 * u() - 1, n (kNumShapes), n (kNumMoveClocks), 20.0f * u() };
    p.dClock = n (kNumStepClocks); p.dLength = u(); p.hClock = n (kNumStepClocks); p.hClearEvery = n (kNumClearEvery);
    for (bool& s : p.dStep) s = n (2);
    for (bool& s : p.hStep) s = n (2);
    p.levelN = u(); p.levelH = u(); p.levelP = u(); p.panN = 2 * u() - 1; p.panH = 2 * u() - 1; p.panP = 2 * u() - 1; p.volume = u();
    p.ampMode = n (2); p.envFrom = n (3); p.envAttack = u(); p.envDecay = u(); p.envSustain = u(); p.envRelease = u(); p.velocity = u();
    p.snap = n (3); p.scale = n (29); p.key = n (12);
    return p;
}

static void testRepeatable()
{
    // Two bounces of the same bars, one of them after playing something else, and in other block sizes: the same samples
    std::mt19937 g (11u);
    int wrong = 0;
    for (int i = 0; i < 40; ++i)
    {
        const Params p = i < presets::kNumPresets ? presets::get (i) : randomParams (g);
        auto bounce = [&] (int block, bool before)
        {
            Player pl (p, 48000.0, block);
            pl.e.setHandLocks (0x15u);
            if (before)
            {
                pl.p = randomParams (g);
                pl.e.noteOn (50, 0.5f); pl.run (0.7); pl.e.noteOff (50); pl.run (0.3);
                pl.p = p;
                pl.run (0.2);
                pl.e.setHandLocks (0x15u);
                pl.e.allNotesOff();
            }
            pl.offline = true; pl.playing = true; pl.ppq = 8.0;
            auto a = pl.run (0.5);
            pl.e.noteOn (57, 0.8f);
            auto b = pl.run (1.0);
            a.l.insert (a.l.end(), b.l.begin(), b.l.end());
            a.r.insert (a.r.end(), b.r.begin(), b.r.end());
            return a;
        };
        const auto one = bounce (256, false);
        // (before = true leaves the envelope in its release; it is cut by the start, so the bounce must still match)
        if (! same (one, bounce (256, false)) || ! same (one, bounce (480, false)) || ! same (one, bounce (17, false)) || ! same (one, bounce (512, true)))
        { ++wrong; std::printf ("  setting %d differs between bounces (%d %d %d %d)\n", i, same (one, bounce (256, false)), same (one, bounce (480, false)), same (one, bounce (17, false)), same (one, bounce (512, true))); }
    }
    CHECK (wrong == 0, "%d of 40 settings differ between bounces", wrong);
    std::printf ("repeatable: 40 settings bounced five ways (three block sizes, with and without playing before): identical\n");
}

// ------------------------------------------------------------------------------------------------ never dangerous

static void testSafety()
{
    // Everything at its loudest
    Params p;
    p.levelN = p.levelH = p.levelP = 1.0f; p.volume = 1.0f; p.flux = 0.0f; p.fmDepth = 1.0f; p.fmWave = FmNoise;
    Player loud (p);
    const double top = peakOf (loud.run (5.0));
    CHECK (top <= Engine::kCeiling + 1e-5 && loud.e.takeLimited(), "the limiter holds everything at maximum at %.3f", top);
    // Random settings, notes and tempo, at every sample rate
    double worst = 0.0;
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        std::mt19937 g ((unsigned) sr);
        Player pl (Params(), sr, 333);
        bool finite = true;
        for (int i = 0; i < 160; ++i)
        {
            pl.p = randomParams (g);
            pl.bpm = 40.0 + (double) (g() % 260);
            if (i % 9 == 0) { pl.playing = ! pl.playing; pl.ppq = (double) (g() % 64) - 8.0; }
            if (i % 3 == 0) pl.e.noteOn ((int) (g() % 128), 0.9f);
            if (i % 4 == 0) pl.e.noteOff ((int) (g() % 128));
            if (i % 5 == 0) pl.e.toggleLock ((int) (g() % 24));
            const auto s = pl.run (0.09);
            for (float x : s.l) finite = finite && std::isfinite (x);
            worst = std::max (worst, peakOf (s));
        }
        CHECK (finite && worst <= Engine::kCeiling + 1e-5, "%.0f Hz: finite, peak %.3f", sr, worst);
    }
    // A steady sound has no offset
    for (char w : { 'N', 'H', 'P' })
    {
        Params q = solo (w);
        Player pl (q);
        const auto s = pl.run (4.0);
        double m = 0;
        for (float x : s.l) m += x;
        CHECK (std::fabs (m / (double) s.l.size()) < 0.003, "%c: offset %.5f", w, m / (double) s.l.size());
    }
    // The same sound at every sample rate
    for (int preset : { 0, 9 })
    {
        double l[3];
        const double rates[3] = { 44100.0, 48000.0, 96000.0 };
        for (int i = 0; i < 3; ++i) { Player pl (presets::get (preset), rates[i]); const auto s = pl.run (4.0); l[i] = 20.0 * std::log10 (rms (s.l, 9600, s.l.size())); }
        CHECK (std::fabs (l[0] - l[1]) < 1.0 && std::fabs (l[2] - l[1]) < 1.0, "%s: %.1f, %.1f, %.1f dB at 44.1, 48, 96 kHz", presets::name (preset), l[0], l[1], l[2]);
    }
    std::printf ("safety: everything at maximum peaks at %.3f; random settings at five sample rates peak at %.3f\n", top, worst);
}

// ------------------------------------------------------------------------------------------------ presets

static void testPresets (bool print)
{
    double init = 0.0;
    std::string line;
    double top = 0.0;
    for (int i = 0; i < presets::kNumPresets; ++i)
    {
        const Params p = presets::get (i);
        CHECK (p.snap == 0 && p.scale == 0 && p.key == 0, "%s leaves Snap, Scale and Key alone", presets::name (i));
        Player pl (p);
        pl.e.setHandLocks (presets::locks (i));
        pl.playing = true;
        pl.e.noteOn (60, 100.0f / 127.0f);
        const auto s = pl.run (p.ampMode == AmpEnv && p.envFrom == EnvKeys ? 1.5 : 24.0);      // (a struck sound: its first second and a half)
        const double l = loudness (s), peak = peakOf (s);
        if (i == 0) init = l;
        top = std::max (top, peak);
        if (print) std::printf ("  %-22s %.1f LUFS, peak %.1f dB, volume for a match %.3f\n", presets::name (i), l, 20 * std::log10 (peak), p.volume * std::pow (10.0, (init - l) / 40.0));
        CHECK (std::fabs (l - init) < 1.5, "%s is %.1f dB from Init", presets::name (i), l - init);
        CHECK (peak < 0.85, "%s stays below the limiter (%.2f)", presets::name (i), peak);
    }
    std::printf ("presets: %d, all within 1.5 dB of Init (%.1f LUFS), highest peak %.1f dB\n", presets::kNumPresets, init, 20 * std::log10 (top));
}

// ------------------------------------------------------------------------------------------------ CPU

static void testCpu()
{
    struct Case { const char* what; double sr, limit; std::function<void (Params&)> set; };
    auto heavy = [] (Params& p)
    {
        p.levelN = p.levelH = p.levelP = 0.8f; p.flux = 0.3f; p.fmDepth = 0.5f; p.fmWave = FmTriangle;
        for (auto& m : p.move) m = { 0.3f, ShapeRandomGlide, 0, 5.0f };
        p.hClock = presets::StepSixteenth; p.dClock = presets::StepSixteenth;
    };
    const Case cases[] = { { "first load", 48000.0, 8.0, [] (Params&) {} }, { "everything on", 48000.0, 8.0, heavy },
                           { "spiraltone", 48000.0, 8.0, [] (Params& p) { p.mode = ModeSpiral; } }, { "everything on", 96000.0, 14.0, heavy },
                           { "silent", 48000.0, 2.0, [] (Params& p) { p.ampMode = AmpEnv; } } };
    for (const auto& c : cases)
    {
        Params p;
        c.set (p);
        double best = 1e9;
        for (int k = 0; k < 3; ++k)
        {
            Player pl (p, c.sr, 128);
            pl.run (0.2);
            const auto t0 = std::chrono::steady_clock::now();
            pl.run (8.0);
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 8.0 * 100.0);
        }
        std::printf ("cpu: %s at %.0f kHz: %.2f%% of one core (limit %.0f%%)\n", c.what, c.sr / 1000.0, best, c.limit);
        CHECK (best < c.limit, "%s at %.0f Hz costs %.2f%% (limit %.0f%%)", c.what, c.sr, best, c.limit);
    }
}

int main (int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : "";
    auto want = [&] (const char* name) { return only.empty() || only == name; };
    if (want ("tuning")) testTuning();
    if (want ("voices")) testVoices();
    if (want ("aliasing")) testAliasing();
    if (want ("clicks")) testClicks();
    if (want ("loudness")) testLoudness();
    if (want ("locks")) testLocks();
    if (want ("patterns")) testPatterns();
    if (want ("spiral")) testSpiral();
    if (want ("playing")) testPlaying();
    if (want ("repeatable")) testRepeatable();
    if (want ("safety")) testSafety();
    if (want ("presets")) testPresets (! only.empty());
    if (want ("cpu")) testCpu();
    std::printf ("engine tests: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
