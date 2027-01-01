# Changelog

## 0.1.0 — milestone 1 (tested in Logic on both Macs 2026-12-31: works)

- Three sounds at once: N (noise around the pitch), H (three voices of 24 harmonics) and P (three phase modulation voices), each with Level and Pan.
- Tonic, Degree and Interval: triads with two inversions in meantone, sliding through a fifth and unison to octaves.
- Centroid, Flux, H-Lock, Clear; locks by clicking the bars; locks made by hand are saved with the project.
- Modes: Chords, Shift register, Spiraltone.
- Movement for Degree, Interval, Centroid and Flux, in Logic's tempo or free; D-Gate pattern; H-Lock pattern.
- Linear FM from a built-in oscillator or the noise voice.
- Drones with no note. MIDI notes set Tonic or Degree; an envelope opened by keys or by changes of Degree.
- Pitch Snap, Scale (28) and Key; Variation for everything random; identical bounces; a safety limiter that is always on.
- 13 factory presets (8 after the manual's patch examples, 5 of my own) and Init, level matched.
- The panel in the gold sections look, 860 x 800 units, Zoom 75 to 200%, with the harmonics and the notes shown live.
- The complete control list (71 controls) is fixed from this version: `check/golden/layout-0.1.0.txt`. A project saved by 0.1.0 is stored in
  `check/golden/state-0.1.0.xml` and restored by every later version's check.
- Engine self-test, plugin-layer check (`HarmonicsToldCheck`), auval and pluginval (each can fail the build).
- Tested in Logic on the M4 Mac mini and the Intel Mac: everything in the test list works. Details in the README's Test results.
