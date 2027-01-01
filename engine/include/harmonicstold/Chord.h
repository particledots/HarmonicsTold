// Harmonics Told engine: which notes sound. Pure arithmetic, header only.
//
//   Interval 0 .. 0.4    triads: second inversion, first inversion, root position (the root stays in its octave; the
//                        inversions move the fifth, or the third and the fifth, down an octave)
//            0.4 .. 0.5  the third slides down to the root: a fifth
//            0.5 .. 0.8  the fifth slides down: unison
//            0.8 .. 1    two voices leave the root up and down: octaves
//   On a triad Degree has 7 steps per octave (the triads of the major scale), elsewhere 12.
//
// Tuning: with Scale Off the triads (and the steps between them) are in quarter-comma meantone, everything else in equal
// temperament. With a Scale on, the steps and every note of a triad land on the nearest note of that scale and key, in
// equal temperament. The tonic's own note and its octaves are never moved.

#pragma once
#include "Scales.h"
#include <cmath>

namespace harmonicstold
{
namespace chord
{
    constexpr double kMeantone[7] = { 0.0, 1.93157, 3.86314, 5.03422, 6.96578, 8.89735, 10.82892 };
    constexpr int kMajor[7] = { 0, 2, 4, 5, 7, 9, 11 };
    constexpr double kTriadEnd = 0.4, kFifth = 0.5, kUnison = 0.8;
    constexpr double kFlat = 0.012;            // fifth, unison and octaves each hold for this much of the knob on both sides

    enum Inversion { SecondInversion = 0, FirstInversion = 1, RootPosition = 2, NotTriad = 3 };
    enum Quality { Major = 0, Minor = 1, Diminished = 2 };

    inline int floorDiv (int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
    inline int wrap (int a, int b) { return a - b * floorDiv (a, b); }
    inline double meantone (int step) { return kMeantone[wrap (step, 7)] + 12.0 * floorDiv (step, 7); }
    inline int major (int step) { return kMajor[wrap (step, 7)] + 12 * floorDiv (step, 7); }

    inline bool isTriad (double interval) { return interval < kTriadEnd; }
    inline int inversion (double interval)
    {
        return interval >= kTriadEnd ? NotTriad : (interval < kTriadEnd / 3.0 ? SecondInversion : (interval < kTriadEnd * 2.0 / 3.0 ? FirstInversion : RootPosition));
    }
    // I ii iii IV V vi vii
    inline int quality (int step) { const int d = wrap (step, 7); return d == 6 ? Diminished : ((d == 1 || d == 2 || d == 5) ? Minor : Major); }

    // Degree (octaves, -2..+2) as a whole number of steps.
    inline int stepsFor (double degree, bool triad) { return (int) std::lround (degree * (triad ? 7.0 : 12.0)); }

    // The note of a scale (12-bit mask, root 'key') nearest to a pitch; a tie goes down.
    inline double nearestInScale (double pitch, int mask, int key)
    {
        if (mask == 0) return pitch;
        const int n = (int) std::lround (pitch);
        for (int d = 0; d < 12; ++d)
            for (int s : { -d, d })
                if ((mask >> wrap (n + s - key, 12)) & 1) return n + s;
        return pitch;
    }

    struct Notes { double voice[3]; double root; };     // pitches as MIDI notes (fractions allowed)

    // 'tonic' is the note the chords are built on. 'steps' counts from it (7 or 12 per octave, as stepsFor).
    inline Notes notes (double tonic, double interval, int steps, int scaleMenu, int key)
    {
        const int mask = scales::maskFor (scaleMenu);
        Notes n;
        if (isTriad (interval))
        {
            double p[3];
            for (int i = 0; i < 3; ++i)
            {
                const int s = steps + 2 * i;
                if (mask == 0) p[i] = tonic + meantone (s);
                else p[i] = wrap (s, 7) == 0 ? tonic + major (s) : nearestInScale (tonic + major (s), mask, key);
            }
            const int inv = inversion (interval);
            if (inv != RootPosition) p[2] -= 12.0;
            if (inv == FirstInversion) p[1] -= 12.0;
            for (int i = 0; i < 3; ++i) n.voice[i] = p[i];
            n.root = p[0];
            return n;
        }
        n.root = wrap (steps, 12) == 0 ? tonic + steps : nearestInScale (tonic + steps, mask, key);
        double x = interval;
        for (double flat : { kFifth, kUnison, 1.0 })
            if (std::fabs (x - flat) < kFlat) x = flat;
        double a = 0.0, b = 0.0;
        if (x < kFifth)
        {
            const double t = (x - kTriadEnd) / (kFifth - kTriadEnd);
            a = kMeantone[2] * (1.0 - t);
            b = kMeantone[4] + (7.0 - kMeantone[4]) * t;
        }
        else if (x < kUnison) b = 7.0 * (1.0 - (x - kFifth) / (kUnison - kFifth));
        else { const double t = (x - kUnison) / (1.0 - kUnison); a = -12.0 * t; b = 12.0 * t; }
        n.voice[0] = n.root;
        n.voice[1] = n.root + a;
        n.voice[2] = n.root + b;
        return n;
    }

    // Shift Register: Interval picks the notes Degree may use (semitones from the tonic, within four octaves).
    constexpr int kNumSets = 6;
    constexpr int kSetMask[kNumSets] = { 0x0A1, 0x089, 0x091, 0x081, 0xFFF, 0x001 };    // 1-4-5, minor, major, octaves + fifths, chromatic, octaves
    inline const char* setName (int i)
    {
        static const char* const names[kNumSets] = { "suspended", "minor", "major", "fifths", "chromatic", "octaves" };
        return names[i < 0 ? 0 : (i >= kNumSets ? kNumSets - 1 : i)];
    }
    inline int setFor (double interval) { const int i = (int) (interval * kNumSets); return i < 0 ? 0 : (i >= kNumSets ? kNumSets - 1 : i); }
    inline double shiftNote (double degree, double interval) { return nearestInScale (degree * 12.0, kSetMask[setFor (interval)], 0); }

    // Pitch Snap and Scale on the Tonic knob. Steps: octaves and fifths above C.
    inline double snapTonic (double tonic, int snap, int scaleMenu, int key)
    {
        const int mask = scales::maskFor (scaleMenu);
        double t = tonic;
        if (snap == 2)
        {
            const double octave = 12.0 * std::floor (tonic / 12.0), in = tonic - octave;
            t = octave + (in < 3.5 ? 0.0 : (in < 9.5 ? 7.0 : 12.0));
        }
        else if (snap == 1) t = std::round (tonic);
        return mask != 0 ? nearestInScale (t, mask, key) : t;
    }

    // Spiraltone: the speed (octaves per second, + is up) for Interval, and the spacing (octaves) for Centroid.
    inline double spiralSpeed (double interval)
    {
        const double x = 2.0 * interval - 1.0, a = (std::fabs (x) - 0.03) / 0.97;
        return a <= 0.0 ? 0.0 : (x < 0.0 ? -1.5 : 1.5) * std::pow (a, 2.2);
    }
    inline double spiralSpacing (double centroid) { return std::pow (2.0, -5.0 * centroid); }
} // namespace chord
} // namespace harmonicstold
