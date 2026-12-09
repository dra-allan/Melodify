# Melodify — Project Status & Roadmap

**Date:** 2026-12-09
**Repo:** github.com/dra-allan/Melodify, branch `main` (HEAD `5a2369e`)
**Local path:** `/Users/draallan/Desktop/Melodify` (previous clone kept at `Melodify-old`)
**Version:** 2.3.0 (Info.plist confirmed)

---

## 1. Product Vision (locked)

**Melodify by AUDYO MACHINE** is a live-first, real-time voice-to-MIDI performance plugin, in the spirit of Dubler: sing or hum, get MIDI.

- **Differentiator:** Vocal Gesture Intelligence: humming→melody, loudness→velocity, vibrato→modulation, vowels→filter, beatboxing→drums.
- **Platform:** macOS Standalone + AU + VST3 from one shared C++ engine (MelodifyCore). JUCE, C++23, CMake.
- **UI:** Stitch-designed dark charcoal / lavender hardware look, rebuilt natively in JUCE.
- **Pivot:** offline AI transcription (NeuralNote-style) was too slow. Live performance is the product. Studio mode is "maybe later".

---

## 2. Milestones

| # | Milestone | Status |
|---|-----------|--------|
| 1 | Baseline build | ✅ Done |
| 2 | MelodifyCore: event types, pitch detector, note state machine, tests | ✅ Done |
| 3 | MelodifyLive: YIN + note tracking + MIDI + latency tooling | ✅ Done |
| 4 | Integration: plugin, Play screen, MIDI out, takes | ✅ Functionally done. Developer-tested in Ableton and working. Broader host matrix and release packaging still open |

---

## 3. Recent history

Hashes before `004b848` come from the old local repo (branch `melodify/foundation`). Run `git log --oneline` on `main` to confirm they carried over.

| Commit | What it delivers |
|--------|------------------|
| `5a2369e` | Descriptive MIDI take filenames; vendored TinySoundFont, minimp3, muscriptor; Tools and Installers CMake files |
| `004b848` | Repo cleanup: AUDYO MACHINE license, NeuralNote references removed, macOS installer project set to 2.3.0, Linux/Windows installers deleted |
| `23c260c` | Recorded MIDI takes with drag-to-DAW export |
| `5742da0` | Input gain + confidence = YIN depth × RMS |
| `4a46716` | Transposed note-off matches the transposed note-on |
| `3fee1c9` / `0ffeadd` / `b1ced80` | Gate, transpose, sensitivity controls; `latency_probe` tool |
| `1d4e966` | Native Play screen shell from the Stitch design |
| `29e25eb` / `5dbb7da` | Streaming at block sizes 64–1024; allocation-free re-prepare |
| `a56e29d` / `7e508af` | Standalone virtual MIDI port; note-off flush on stop/quit |
| `eb54832` / `64d9083` | A2 ghost-note regression test and fix |
| `943dc3b` / `1ef37eb` / `2ebcd01` | CLI runner, held half steps, real YIN |

---

## 4. Feature status

### 4.1 Pitch engine ✅
Real YIN (difference function, CMNDF, parabolic interpolation), confidence from periodicity × energy, voiced/unvoiced, cents deviation, streaming at any block size, no ghost notes on the noise floor (A2 regression test).

### 4.2 Note engine ✅
Note state machine, hysteresis, legato, held half steps, velocity from loudness, transpose-safe note-off.

### 4.3 MIDI output ✅
Host MIDI buffer with sample offsets; Standalone virtual port "Melodify MIDI Out"; note-off flush on stop, device change and quit.

### 4.4 Play screen ✅ (core controls)
Live note, Hz, cents, confidence meter with gate, sensitivity knob, input gain, transpose, MIDI activity LED, take record/stop with drag chip.
**Not built:** calibration wizard, pitch/scale wheel, preset and skin selectors.

### 4.5 MIDI takes ✅
PPQ timing from the host playhead, tempo capture, Standard MIDI File export, drag to DAW. Files are named `Melodify-Take-<timestamp>-<firstNote>.mid`. See known issues for a naming bug to check.

### 4.6 Harmony and scale ❌
Scale lock, key detection, chord expansion, Scale & Key screen. Stitch HTML exists, none wired.

### 4.7 Expression engine ❌ (core only)
`ExpressionFrame` is defined and vibrato is measured, but there is no CC output (vibrato→CC1, amplitude→CC11, vowel→mapped CC) and no MIDI Mapping Matrix screen.

### 4.8 Percussion and triggers ❌
Transient detection, 8 trainable triggers, Triggers screen.

### 4.9 Instrument input (non-vocal audio) ❌
Convert guitar, piano or other instrument loops to MIDI, not just voice. The current engine is monophonic: it can follow a single-note line (lead guitar, bass, flute, a one-finger piano line) but not chords or layered parts. Not started. Planned after scale lock (see Phase D).

### 4.10 Gesture intelligence ❌
Sustained vowel, growl, slides, repeated syllables.

---

## 5. Tests

| Suite | Result (2026-12-09) |
|-------|---------------------|
| MelodifyCoreTests | ✅ 163 assertions in 35 test cases |
| MelodifyPluginTests | ✅ 44 assertions in 6 test cases |
| `auval -v aufx MLDF AuMa` | ✅ pass (warns the AU is `aufx` but emits MIDI) |
| Real audio: `scale.wav` (TikTok clip) | ✅ eight-note scale transcribed |
| Real audio: your own dry recordings, vibrato | ⏸ not done |
| Host matrix (Logic, FL Studio, Reaper) | ❌ not done. Ableton tested by hand |

---

## 6. Known issues and risks

1. **MIDI filename format needs checking.** The code calls JUCE `Time::toString(true, true, false, false)`, which most likely produces something like `9-Dec-2026-1016am`, not the `YYYYMMDD-HHMMSS` the comment describes. It also has no seconds, so two takes in the same minute with the same first note overwrite each other. Fix: `Time::formatted("%Y%m%d-%H%M%S")`.
2. **Licensing needs a proper check.** The original LICENSE (Damien Ronssin / NeuralNote) was replaced with an MIT license under AUDYO MACHINE. If any NeuralNote-derived code remains in the tree, its original license terms and notices may still have to be kept. Check this before any public release. Also confirm the licences of muscriptor and the soundfonts (the soundfont credit text is kept in `Installers/license.txt`).
3. **`ThirdParty/muscriptor.cpp` was committed as an embedded git repo, not a submodule.** Fresh clones of the repo won't contain it. Either add it as a proper submodule or vendor the files.
4. **Install artifacts were flaky.** In the last session the VST3, AU and Standalone bundles were intermittently empty after builds. Do one clean build and confirm each binary exists before calling a release.
5. **Speech and noise become notes.** The detector transcribes any pitched sound. Rejecting speech, applause and breath is not done.
6. **Airy and soft vocals** lose notes when the gate and sensitivity are strict. Tune with your own recordings.
7. **Latency.** A 2048-sample analysis window plus the 25 ms note-on confirmation gives a perceptible delay. `latency_probe` exists to measure it. Smaller windows raise the minimum pitch.
8. **Wide vibrato** may still retrigger notes (the 60-cent switch threshold is a first guess).
9. **AU limits.** Logic and others may not route MIDI out of an `aufx` audio effect. Standalone's virtual port is the reliable route today.
10. **Only the macOS installer exists**, and it is not yet built into a signed, notarized `.pkg`.
11. **No Windows or Linux.** Those installers were deleted. The Standalone MIDI sink is macOS only.
12. **Build time.** Full configure and build is very slow on this machine (hundreds of seconds). Build one target at a time.

---

## 7. Roadmap (priority order)

### Phase A: Release hardening (next)
1. Fix MIDI filename format and same-minute collisions, with a test.
2. Resolve the licensing check and the `muscriptor.cpp` submodule problem.
3. Clean build from a fresh clone; verify all three formats and auval.
4. Record dry `scale.wav` and `vibrato.wav`; run them through the CLI and tune.
5. Build the macOS `.pkg`; sign and notarize.

### Phase B: Play screen parity
6. Calibration wizard (gain → pitch range → noise floor).
7. Pitch/scale wheel, preset name, skins.
8. Sensitivity tuning for airy vocals; speech rejection.

### Phase C: Harmony
9. Scale lock engine and Scale & Key screen.
10. Chord expansion.

### Phase D: Instrument input (after scales)
11. **Mono instrument mode:** a source selector (Voice / Instrument) that retunes the existing engine: wider pitch range, instrument-friendly gate and note timing, no vocal assumptions. Test on guitar, bass and flute loops via the CLI first.
12. **Polyphonic mode (chords, piano, full guitar parts):** needs a different detector, since YIN finds one pitch at a time. Options to evaluate: a neural note transcriber (offline or near-live) or a polyphonic spectral method. This was the original "Studio" idea; pick the approach after real tests on your own loops.
13. **Loop and file input:** drop in an audio loop (WAV) and convert it to a MIDI clip, in addition to live input. Reuses the take export and drag-to-DAW code.
14. Decide whether polyphony is live, offline only, or both. Offline is far easier and is likely the first version.

### Phase E: Expression
15. Vibrato → CC1, amplitude → CC11, envelope follower, breath.
16. MIDI Mapping Matrix screen.

### Phase F: Percussion and gestures
17. Transient detection and 8 trainable triggers.
18. Gesture classification.

### Phase G: Product polish
19. Host compatibility matrix (Logic, Ableton, FL Studio, Reaper).
20. CPU and latency optimisation.
21. Licensing, docs, release packaging.

---

## 8. Start here tomorrow

1. `git status` and `git log --oneline -5` on `main`.
2. Fix take filenames (issue 1) and add a test.
3. Look into the `muscriptor.cpp` embedded-repo warning (issue 3).
4. Record your own dry scale and vibrato takes.

---

## 9. Key files

| File | Purpose |
|------|---------|
| `Source/Core/Pitch/YinDetector.cpp` | YIN detector |
| `Source/Core/Notes/NoteStateMachine.cpp` | Note logic |
| `Source/Core/Streaming/StreamingPitchPipeline.h` | Ring-buffer pipeline |
| `Source/Core/Takes/` | Take capture and MIDI export |
| `Source/Core/Tools/melodify_cli.cpp` | WAV → notes CLI |
| `Source/Plugin/MelodifyAudioProcessor.*` | Audio thread, MIDI emit, take file writing |
| `Source/Plugin/MelodifyAudioProcessorEditor.*` | Play screen UI |
| `Source/Plugin/MelodifyParameters.*` | Parameters |
| `Source/Plugin/MelodifyLookAndFeel.*` | Look and feel |
| `Source/Plugin/Tests/` | Plugin tests (takes, transpose note-off) |
| `Installers/Mac/Melodify.pkgproj` | macOS installer project |
| `UI design/` | Stitch HTML screens and design system |

---

## 10. Bottom line

The engine is solid, the plugin works in a real DAW, and the Play screen has its core controls. Milestone 4 is functionally done. What's left before it's shippable is release hygiene: licensing, a clean-clone build, a signed installer, and testing on your own voice. Everything after that (calibration, scale lock, CC expression, triggers) is additive.
