# Harmonics Told

An original AU instrument (also built as VST3) for Logic Pro: three ways of making a tone at once (noise, 24 harmonics and
phase modulation), led by chords, with locks, patterns and built-in movement. It drones without a single note. Inspired by
the Make Noise soundhack tELHARMONIC. It is not a copy, contains no Make Noise or soundhack code or artwork, and is not
affiliated with them. The module's manual was used only to understand what the controls do.

Status: **finished (version 0.1.0).** Tested in Logic on both Macs: works.

## The panel

The "gold sections" look of Anamnesis 0.3.1: black, gold hairline frames, gold lines showing what moves what, cream knob caps
inside gold range arcs, and blue as the only colour (it means "on" or "locked"). 860 x 800 units; **Zoom** (top right) offers 75%
to 200% and is saved with the project. Double-click a knob to return it to its default; hold Shift for finer moves. A control
that does nothing at the moment is dimmed but still works.

- **Preset / Mode / Variation**.
- **Harmonics**: the 24 harmonics as they sound now, 48 dB from top to bottom. Blue bars are locked. **Click a bar** to lock that
  harmonic, click again to free it. The small triangle is Centroid. In Spiraltone it shows the ten endless tones instead.
- **Notes**: the three notes sounding, on a ruler in Logic's note names, the chord, the noise voice's note, and a lamp that
  lights when Degree changes.
- **Pitch**, **Timbre**, **FM**, **Movement**, **D-Gate pattern**, **H-Lock pattern**, **Mix**, **Envelope**, **Out** (the limit
  lamp lights when the safety limiter is working).

## What it does

**Three voices of sound.** All follow the same notes.

| | What it is | Centroid | Flux to the left | Flux to the right |
|---|---|---|---|---|
| **N** | one noise voice: two noise sidebands around the pitch | nothing | full noise | a fluttering sine |
| **H** | three voices of 24 harmonics | the loudest harmonic | all 24 equal | that harmonic nearly alone |
| **P** | three phase modulation voices | the ratio, 1 to 8 (2.5 is an even mix of 2 and 3) | the most partials | a pure sine |

**Notes.** **Tonic** (C0 to C6) is the key. **Interval** goes from triads (second inversion, first inversion, root position) through
a fifth and unison to octaves, sliding in between. **Degree** (two octaves each way) has 7 steps per octave on a triad (I ii iii IV V
vi vii) and 12 elsewhere. **Glide** slides every change.

**Locks.** **H-Lock** keeps the harmonic under Centroid at full level; it needs Flux above 10%. Flux at zero, or **Clear**, frees them
all. Locks you make by hand are saved with the project. Locks made by the pattern or by automation last until they are cleared
or playback starts.

**Movement** moves Degree, Interval, Centroid and Flux around where their knobs are: a shape (two of them random), a depth each way,
and a clock in Logic's tempo or **Free** with its own Rate.

**D-Gate pattern.** With its clock Off, Degree always follows. With a clock, Degree is only let through on the lit steps, for Length of
each step, and is held in between. **H-Lock pattern**: each lit step locks the harmonic under Centroid; the pattern's locks are cleared
after 1, 2, 4 or 8 rounds.

**Modes.** **Chords** is the above. **Shift register**: each step of the D-Gate pattern (or each key, with MIDI notes on Set Degree) gives
the next of the three voices the note Degree is on; Interval picks the notes it may use (suspended, minor, major, fifths, chromatic,
octaves). **Spiraltone**: ten sines that rise or fall for ever. Interval is the speed (still in the middle, up to the right, down to the
left), Centroid the spacing (an octave at the left, very close at the right), Flux a random drift. Half of them are in H, half in P, so
their pans spread it.

**FM**: linear, on all three voices, from a built-in oscillator (sine, triangle) or the noise voice, at a ratio of the note or in Hz.

**MIDI notes**: **Set Tonic** (C3 leaves the knob where it is), **Set Degree** (the white keys play the seven chords of the key) or
**Ignored** (keys then only open the envelope). One note at a time, the last one wins; pitch bend is ±2. **Envelope**: **Drone** always sounds; **Env** opens with the keys,
with every change of Degree, or both.

**Tuning.** With Scale Off, triads and the seven steps between them are in quarter-comma meantone (purer thirds) and everything else is
in equal temperament. With a **Scale** on, Tonic, the Degree steps and every note of a triad land on the nearest note of that scale and
**Key**, in equal temperament, so they are in tune with other tracks. **Pitch Snap** (Semitones, or Steps: octaves and fifths above C)
acts only on the Tonic knob. A key you play is never moved. All three are Off on first load, and presets leave them alone.

**Never dangerously loud**: a limiter at -1 dB is always on. It cannot be switched off.

**The same every time**: when playback starts, phases, noise, free movement and patterns start again, and everything random comes from
**Variation** and the place in the song. So two bounces of the same bars are identical. Another Variation gives other random moves.

## Logic and an instrument that plays by itself

- It sounds as soon as it is on a track, also while Logic is stopped. To silence it: mute the track, bypass it, or set Env.
- Logic loads only the instruments it thinks a project needs, and counts a track with no regions as not needed. So after reopening a
  project a drone can be silent until its track is clicked. To prevent that, once per track: draw an empty region on it with the Pencil
  tool. (Or, for the whole project: File > Project Settings > General, switch off "Only load plug-ins needed for project playback".)

## Presets

They set every control that makes the sound, and the locks; never Pitch Snap, Scale or Key. Level matched (within 1.5 dB of Init).

| Preset | What it is |
|---|---|
| Init | Every control at its default |
| Sequential Harmonics | Manual p. 19: Centroid stepped, Flux opening slowly |
| Additive Rows | Manual p. 20: each round writes four harmonics and clears the old ones |
| Interstellar Drone | Manual p. 21: the noise voice in FM, two slow movements |
| Ascending Run | Manual p. 21: a rising run, struck by every change of Degree |
| Degree Bass | Manual p. 22: play the white keys, each is a chord (**needs notes**) |
| Wind Chimes | Manual p. 22: random harmonics locked and cleared, with wind |
| Broken Arpeggios | Manual p. 24: the Shift register |
| Spiral Drift | Manual p. 31: a slow endless rise, left and right |
| Locked Choir | Two harmonics always on, others written around them |
| Slow Cadence | A new triad every bar, sliding |
| Glass Ratios | Struck glass (**needs notes**) |
| Breath Organ | Three drawn harmonics and air (**needs notes**) |
| Falling Glass | Close tones sinking for ever |

## How the module maps to the plugin

| tELHARMONIC | Harmonics Told |
|---|---|
| Tonic, Interval, Degree, Centroid, Flux | the same |
| Tonic input | MIDI notes, or Logic's automation |
| Interval, Degree, Centroid and Flux inputs, and their attenuators | Movement |
| D-Gate input | D-Gate pattern, or MIDI notes on Set Degree |
| Gate output and light | Envelope starts from Degree changes; the lamp in Notes |
| H-Lock button and input | H-Lock and Clear, the bars, the H-Lock pattern |
| FM input | FM |
| N, H and P outputs | Level and Pan for each |
| The colour light | the Notes display |
| Holding the button for the hidden modes | Mode |

**My version's choices, not the module's** (the manual does not say): the lowest note; the curves and strength of Flux, FM and phase
modulation; the shape of the noise and its small steady part; the harmonics' starting phases; the same loudness for every setting;
where exactly Interval holds its fifth, unison and octaves; the Spiraltone's ten tones, speed, curve and drift; voices that meet on one note
are brought into step; everything under Movement, the patterns, MIDI, the envelope, Variation and tuning with a Scale.

**Where the manual disagrees with itself**: it calls P's answer to Flux the "inverse" of N's and H's, but by its own descriptions all three get
purer to the right (followed here). H-Lock needs Flux above 10% (p. 9) or above 0% (p. 12): new locks need 10%, and they clear at 0%.
Triads are in meantone (p. 13) or equal temperament (p. 15): meantone here, for triads only.

## CPU

The engine test measures the heaviest settings on the GitHub machine and **fails the build** over 8% of one core at 48 kHz or 14% at
96 kHz. Up to 50 kHz the sound is made at twice the project's rate and filtered down; above that, at the project's rate. The measured
numbers are on each Actions run.

## How it is built and checked

Every push runs the **Build Harmonics Told** workflow (GitHub Actions). Nothing is compiled on a Mac at home.

1. **Engine self-test** (Linux): every Interval position and Degree step measured in the sound; what Centroid and Flux do to N, H and P;
   false tones; every control thrown end to end without clicks; loudness over Tonic, Interval, Flux and Centroid; locks; the two patterns;
   Shift register; Spiraltone; Movement in time with the song; notes, glide and envelope; 40 settings bounced five ways, sample for sample;
   the limiter; the presets' loudness; CPU limits.
2. **Plugin-layer check** (`HarmonicsToldCheck`, Linux, no host): the control list against `check/golden/layout-0.1.0.txt`; saved projects
   with zoom, preset and locks; the presets; droning with no note; identical bounces; the panel at every zoom, every text fits and touches
   nothing in every mode, the dimming, buttons, steps, bars and menus; drawing cost; heavy automation. The run uploads **panel-pictures**.
3. **macOS build**: AU and VST3, universal, ad-hoc signed, Apple's **auval** and **pluginval** (strictness 5). Either one failing makes the
   build red. Then the package with the shared installer (checked byte-identical) and INSTALL.txt, also as a private draft release.

## Reused code (all from particledots repos)

- From **TZULATOR**: the repo layout, the workflow, the check program's structure, the panel's drawing method, knobs, switches, button and menus,
  the envelope, glide, the last-note-wins key handling, the preset system, the FM ratio list, Pitch Snap's idea, the 28 scales, the filter that
  brings the sound down to the project's rate, and the installer.
- From **Anamnesis 0.3.1** (through TZULATOR's copy): `Style.h` (colours, fonts, lamp), unchanged except namespace, panel size and title.
- From **Fourarea**: the idea of how a pattern follows Logic's place in the song.
- **New**: the N, H and P voices, chords and tuning, locks, Shift register, Spiraltone, Movement, the two patterns, FM, the limiter, the restart
  that makes bounces identical, the two displays, the step lamps and the panel layout.

Fonts: Space Grotesk and Marcellus (SIL Open Font License, in `plugin/Fonts`).

## Folders

| Folder | What it is |
|---|---|
| `engine/` | The audio engine and the presets. Plain C++, no plugin code. Reusable for later plugins. |
| `plugin/` | The plugin wrapper: what Logic sees, the list of controls (`Parameters`), and the panel. |
| `check/` | `HarmonicsToldCheck`: tests the plugin layer without a host, and its stored references (`golden/`). |
| `tools/install/` | The same installer as the other particledots plugins (unchanged). |
| `.github/workflows/` | The automatic build. |

## Notes

- Universal binary (Apple Silicon and Intel), macOS 11 or newer, signed ad-hoc. Test machines: M4 Mac mini (macOS Tahoe, Logic Pro
  11.2.2) and an Intel Mac (macOS 12.7.8, Logic Pro 10.7.8).
- Fixed identifiers (never to be changed): name Harmonics Told, bundle id `com.particledots.harmonicstold`, manufacturer code `Pdot`, plugin
  code `Harm`, AU type instrument (`aumu`).
- The 71 controls are fixed from 0.1.0; new ones can only be added at the end.
- In Logic: **AU Instruments > particledots > Harmonics Told**.

## Plan

1. **Milestone 1 (0.1.0)**: everything above, with the complete control list and the factory presets. Tested on both
   Macs: works. No further milestone is planned.

## Later (ideas, not built unless asked)

- A step sequencer for Degree and Centroid.
- Playing several notes at once.
- Separate outputs for N, H and P.
- The side chain into FM.
- Mod wheel and aftertouch.

## Test results

**0.1.0, 2026-12-31: works.** Tested in Logic by Bryn on both Macs (M4 Mac mini and the Intel Mac), build of commit cdb63d1 (Actions run
53099763717). Reported: "all fine" for the whole test list, and no CPU overload or dropouts on either Mac. The list:

1. Installing with the shared installer.
2. Loading it: it sounds at once with no notes, and the window looks like the approved picture.
3. Interval, Degree, Centroid and Flux turned slowly and fast: no clicks, no loud jumps.
4. Locking harmonics by clicking the bars, and Clear.
5. All 13 presets after Init.
6. Spiraltone falls to the left of Interval's middle and rises to the right.
7. Save and reopen: the locks and the zoom come back.
8. Locked Choir with Logic's CPU meter open.
