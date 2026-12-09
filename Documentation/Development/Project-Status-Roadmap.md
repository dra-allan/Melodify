# Melodify — Project Status & Roadmap Report

**Date:** 2026-12-09
**Branch:** `melodify/foundation` (HEAD: `23c260c`)
**Repository:** `/Users/draallan/Desktop/Melodify`

---

## 1. Product Vision (Locked)

**Melodify by AUDYO MACHINE** is a **live-first, real-time voice-to-MIDI performance plugin** — Dubler-style, not NeuralNote's slow offline transcription.

- **Inspiration:** Dodo MIDI (lightweight real-time pitch→MIDI) + Vochlea Dubler 2 (deep: triggers, chords, vowels, calibration, MIDI capture)
- **Differentiator:** **Vocal Gesture Intelligence** — humming→melody, loudness→velocity, vibrato→modulation, vowels→filter control, beatboxing→drums. One voice, several independent MIDI control streams.
- **Platform:** macOS Standalone + AU + VST3, one shared C++ engine (MelodifyCore), JUCE 9.0.6, C++23, CMake
- **UI:** Stitch-designed (dark charcoal / lavender hardware aesthetic), rebuilt natively in JUCE

### Strategic Pivot
NeuralNote's AI transcription (Studio) was found **too slow** in real testing. Melodify is now **Dubler-style live performance first**. Studio/transcription is "maybe later," not the foundation.

---

## 2. Milestone Plan vs. Actual Status

| # | Milestone | Plan | Status |
|---|-----------|------|--------|
| 1 | **Baseline** — clone NeuralNote, build unmodified | Environment + reproducible build | ✅ **DONE** |
| 2 | **MelodifyCore** — shared event architecture | Event types, pitch detector, note state machine, tests | ✅ **DONE** |
| 3 | **MelodifyLive** — real-time voice-to-MIDI v0.1 | YIN + note tracking + MIDI gen + latency tests | ✅ **DONE** (core) |
| 4 | **Integration** — plugin + UI wiring | Processor, editor, MIDI output, takes | 🟡 **~85% DONE** |

---

## 3. Commit Audit (all work, newest first)

| Commit | What It Delivers |
|--------|------------------|
| `23c260c` | **Recorded MIDI takes with drag-to-DAW export** — capture notes during performance, export as .mid, drag chip in editor |
| `5742da0` | **Input gain + direct confidence gating** — confidence = YIN depth × RMS; version bumped to 2.3.0 |
| `4a46716` | **Held-note transpose note-off fix** — transposed note-off matches the transposed note-on |
| `3fee1c9` | **Gate slider on confidence meter + transpose control UI** |
| `0ffeadd` | **Gate knob** (confidence threshold) + `latency_probe` tool |
| `b1ced80` | **Sensitivity knob** wired to YIN CMNDF threshold (0.10–0.20) |
| `1d4e966` | **Native Play screen shell** — Stitch design system in JUCE, sensitivity plumbed |
| `29e25eb` | **Streaming detection across block sizes 64–1024** — ring buffer, any host block size |
| `5dbb7da` | **Allocation-free parameter re-prepare in processBlock** |
| `e21388b` | tests: removed duplicate declarations in A2 regression test |
| `7e508af` | **Standalone: flush note-offs on stop/device change/quit** — no hanging notes |
| `a56e29d` | **Standalone: MIDI to virtual output, off the audio thread** |
| `84cab0b` | **Melodify plugin builds: Standalone, AU, VST3** |
| `eb54832` | **A2 regression test** — no false A2 after E4 ends (the 18.1s glitch) |
| `14f0e0a` | chore: submodule references |
| `64d9083` | **YIN fix: energy-weighted confidence** (CMNDF depth × RMS) |
| `943dc3b` | **melodify_cli** — WAV in → MIDI notes out |
| `1ef37eb` | **Held half steps + vibrato tests** |
| `fc90b25` | **NoteStateMachine fixes** + core source tracking |
| `2ebcd01` | **Real YIN pitch detection** — replaced autocorrelation hack |
| `ddfa328` | (upstream NeuralNote HEAD) |

**Uncommitted work-in-progress:** Take recording tests, `Source/Core/Takes/`, Stitch UI reference files in `UI/`, `Documentation/`, archive dir.

---

## 4. Feature Status vs. Full Roadmap

### 4.1 Pitch Intelligence Engine — ✅ COMPLETE
| Feature | Status | Where |
|---------|--------|-------|
| Real YIN (difference fn + CMNDF + parabolic interp) | ✅ | `Source/Core/Pitch/YinDetector.cpp` |
| Confidence = periodicity × signal energy | ✅ | Same (the A2 fix) |
| Voiced/unvoiced classification | ✅ | Same |
| Cents deviation from nearest semitone | ✅ | Same |
| Streaming at any block size (64–1024) | ✅ | `Source/Core/Streaming/StreamingPitchPipeline.h` |
| No false triggers in noise floor | ✅ | A2 regression test `eb54832` |

### 4.2 Note Event Engine — ✅ COMPLETE
| Feature | Status | Where |
|---------|--------|-------|
| Note-on/off state machine (SILENT→ATTACK→ACTIVE→RELEASE) | ✅ | `Source/Core/Notes/NoteStateMachine.cpp` |
| Hysteresis (no vibrato retrigger) | ✅ | Same |
| Legato transitions (off+on pair) | ✅ | Same |
| Held half-steps | ✅ | Test `1ef37eb` |
| Velocity from RMS × sensitivity | ✅ | Same |

### 4.3 MIDI Output — ✅ COMPLETE
| Feature | Status | Where |
|---------|--------|-------|
| `producesMidi()` + MidiBuffer at correct sample offsets | ✅ | `MelodifyAudioProcessor.cpp` |
| Standalone virtual MIDI port (off audio thread) | ✅ | `a56e29d` |
| Note-off flush on stop/device change/quit | ✅ | `7e508af` |
| AU/VST3 build | ✅ | `84cab0b` |

### 4.4 UI (Play Screen) — 🟡 ~85%
| Feature | Status | Notes |
|---------|--------|-------|
| Native Play screen shell from Stitch design | ✅ | `1d4e966` |
| Live note name display | ✅ | Editor |
| Confidence meter + gate marker | ✅ | `3fee1c9` |
| Sensitivity knob | ✅ | `b1ced80` |
| Transpose control | ✅ | `3fee1c9` |
| Input gain knob | ✅ | `5742da0` |
| MIDI activity LED | ✅ | Editor |
| **Take record/stop + drag chip** | ✅ | `23c260c` (tests in progress) |
| **Calibration wizard** (3-step: gain, range, noise floor) | ❌ | Stitch HTML exists in `UI/melodify_calibration_wizard/` — not wired |
| Pitch wheel / scale wheel visualization | ❌ | In Stitch design, not implemented |

### 4.5 Harmony & Music Theory — ❌ NOT STARTED
| Feature | Status |
|---------|--------|
| Scale lock (major/minor/pentatonic/blues) | ❌ Parameter reserved, engine not built |
| Key detection | ❌ |
| Chord expansion (single note → triads/7ths) | ❌ |
| Scale Tuning Manager screen | ❌ Stitch HTML exists, not wired |

### 4.5 Vocal Expression Engine — ❌ CORE ONLY
| Feature | Status |
|--------|--------|
| ExpressionFrame struct (amplitude, vibrato, brightness, breath, formants) | ✅ Defined in Core |
| Vibrato detection → CC1 | 🟡 Core detects vibrato rate/extent; no CC output |
| Amplitude → CC11 | ❌ |
| Vowel → user-mapped CC | ❌ |
| MIDI Mapping Matrix screen | ❌ Stitch HTML exists, not wired |

### 4.6 Percussion / Triggers — ❌ NOT STARTED
| Feature | Status |
|---------|--------|
| Transient detection | ❌ |
| 8 trainable triggers (kick/snare/hat) | ❌ |
| Triggers & Sound Library screen | ❌ Stitch HTML exists, not wired |

### 4.7 MIDI Capture / Takes — 🟡 CORE DONE, TESTS WIP
| Feature | Status |
|--------|--------|
| Note capture with PPQ timing from host playhead | ✅ Core (`Source/Core/Takes/`) |
| BPM/time-signature capture | ✅ Core |
| Standard MIDI File export | ✅ Core |
| Drag-to-DAW chip in editor | ✅ `23c260c` |
| Plugin-level take tests | 🟡 `TakeRecordingTests.cpp` modified, uncommitted |

### 4.6 Gesture Intelligence — ❌ NOT STARTED
Sustained-vowel, growl, slides, repeated-syllable classification — Phase 5 of the original vision. Not started.

---

## 5. Known Blockers

| # | Blocker | Impact | Fix Options |
|---|---------|--------|-------------|
| 1 | **Uncommitted changes** — take tests, Core/Takes, CMakeLists tweaks | Take-recording milestone incomplete | Review + commit |
| 2 | **`Source/Compat/expected` polyfill** — deduction-guide errors under AppleClang 14 | Blocks muscriptor.cpp compile in full-tree builds (MelodifyCore itself is unaffected) | Trim polyfill to only what muscriptor uses, or exclude muscriptor from plugin-only builds |
| 3 | **`vibrato.wav` never provided** — only `scale.wav` was tested | Vibrato real-audio validation incomplete | Record one |
| 4 | **MCP servers down** (ableton-mcp, rea) | Can't drive Ableton/REA for automated host testing | Restart servers |

---

## 6. Test Status

| Suite | Result |
|-------|--------|
| `MelodifyCoreTests` (unit + integration) | ✅ **20/20 passing, 122 assertions** — includes A2 regression, vibrato, half-steps, block sizes 64–1024 |
| Take recording tests | 🟡 Modified, uncommitted, not verified |
| Real-audio validation | ✅ `scale.wav` transcribes correctly (E4 at 17.95–18.16s, no ghost A2) |
| Real-audio vibrato | ⏸️ Awaiting `vibrato.wav` |
| Host verification (Logic/Ableton) | ❌ Not yet performed |

---

## 7. Remaining Roadmap (Priority Order)

### Phase A — Ship Milestone 4 (Integration)
1. Review & commit the uncommitted take-recording work; get `TakeRecordingTests` green
2. Resolve or isolate the `expected` polyfill so the full tree builds clean
3. Verify **Standalone** in a real DAW: virtual MIDI port drives an instrument; notes off on transport stop
4. Verify **AU/VST3** MIDI output in a host (document AU MIDI-out limitations honestly)
5. Record & validate `vibrato.wav` through the CLI

### Phase B — Complete the Play Screen (Stitch parity)
6. Pitch wheel / scale wheel visualization (hero display)
7. Calibration wizard (3-step: gain stage → pitch range → noise floor), wired to live detector
8. Preset name display, skin selector (hardware finishes)

### Phase C — Complete the Play Screen (Stitch parity)
9. Scale lock engine + Scale & Key screen (root, scale, stickiness)
10. Chord expansion (triads → 7ths) behind the Chords toggle

### Phase C — Expressive Engine
11. Vibrato → CC1, amplitude → CC11 output streams
12. MIDI Mapping Matrix screen (4 CC lanes with live meters)
13. Envelope follower, breath detection

### Phase D — Advanced Features
14. Transient detection + 8 trainable triggers (Triggers & Sound Library screen)
15. Gesture classification with confidence + priority

### Phase F — Product Polish
16. AU/VST3 compatibility matrix across Logic, Ableton, FL Studio, Reaper
17. CPU optimization, installer, code signing/notarization
17. Licensing, documentation, release packaging

---

## 8. Key Files Reference

| File | Purpose |
|------|---------|
| `Source/Core/Pitch/YinDetector.cpp` | Real YIN detector, energy-weighted confidence |
| `Source/Core/Notes/NoteStateMachine.cpp` | Note state machine (hysteresis, legato) |
| `Source/Core/Streaming/StreamingPitchPipeline.h` | Ring-buffer streaming for any block size |
| `Source/Core/Takes/` | Take capture + MIDI file export |
| `Source/Core/Tools/melodify_cli.cpp` | WAV → MIDI notes CLI |
| `Source/Plugin/MelodifyAudioProcessor.h/.cpp` | Audio thread: pipeline, MIDI emit, takes |
| `Source/Plugin/MelodifyAudioProcessorEditor.h/.cpp` | Minimal editor (note, confidence, MIDI LED) |
| `Source/Plugin/MelodifyParameters.h/.cpp` | APVTS: sensitivity, gate, transpose, gain, channel |
| `Source/Plugin/MelodifyLookAndFeel.h/.cpp` | Hardware aesthetic colours/drawing |
| `Source/Core/Tests/Pitch/PitchDetectionTests.cpp` | Pitch tests incl. A2 regression |
| `Source/Plugin/Tests/TakeRecordingTests.cpp` | Take tests (WIP) |
| `UI/melodify_*/` | Stitch HTML designs (reference) |
| `Documentation/Development/Baseline-Build-Report.md` | Original baseline environment report |
| `Documentation/Development/Compiler-Compatibility-Report.md` | `<expected>` compiler analysis |

---

## 9. Bottom Line

**The core engine is solid and proven**: real YIN, correct note handling, streaming across block sizes, no false triggers, and real-audio validation on `scale.wav`. The plugin builds in all three formats with working standalone MIDI routing and a native Play screen with take recording.

**Milestone 4 is ~85% done.** What separates you from a usable first prototype: committing and verifying the take-recording tests, resolving the muscriptor/`expected` build friction, and one real DAW session verifying MIDI routing end-to-end.

Everything beyond that (calibration, scale lock, chords, CC expression, triggers, gestures) is additive on top of a foundation that no longer needs to change.