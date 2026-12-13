# Melodify — UI Gap Analysis & Implementation Plan

**Date:** 2026-12-09  
**Repo:** `github.com/dra-allan/Melodify` (`main`)  
**Version:** 2.3.0  
**Related:** [Project-Status-Roadmap.md](Project-Status-Roadmap.md), [melodify_design_system.md](../../UI%20design/melodify_design_system.md)

---

## 1. Current Implementation Audit

### 1.1 Core & Plugin Engine (`MelodifyCore` + `MelodifyAudioProcessor`)
- **Pitch & Note Engine:** Real-time YIN pitch detection (`Source/Core/Pitch/YinDetector.*`), note state machine (`Source/Core/Notes/NoteStateMachine.*`), and allocation-free streaming pipeline (`Source/Core/Streaming/StreamingPitchPipeline.*`).
- **MIDI & Takes:** Host MIDI output + macOS Standalone virtual port (`"Melodify MIDI Out"` via `StandaloneMidiSink`), take capture with PPQ timing, musicalization (`TakeMusicalizer`), and drag-to-DAW Standard MIDI File export.
- **Exposed APVTS Parameters (`Source/Plugin/MelodifyParameters.*`):**
  1. `minFrequency` (`40–200 Hz`, default `65.0`)
  2. `maxFrequency` (`800–2000 Hz`, default `1100.0`)
  3. `confidenceThreshold` (`0.0–1.0`, default `0.80`)
  4. `sensitivity` (`0.10–0.20` YIN CMNDF dip threshold, default `0.15`)
  5. `noteOnThresholdMs` (`5–100 ms`, default `25.0`)
  6. `noteOffThresholdMs` (`20–500 ms`, default `80.0`)
  7. `minNoteDurationMs` (`10–200 ms`, default `30.0`)
  8. `velocitySensitivity` (`0.1–2.0`, default `1.0`)
  9. `midiChannel` (`1–16`, default `1`)
  10. `transpose` (`-24 to +24` semitones, default `0`)
  11. `inputGainDb` (`-24 to +24 dB`, default `0.0`)
- **Defined but Unwired Engine Capabilities:**
  - `EngineConfiguration` (`Source/Core/Events/EngineConfiguration.h`) includes fields for noise gate (`noiseGateDb`, `enableNoiseGate`), pitch bend (`pitchBendRangeSemitones`), scale lock/harmony (`enableScaleLock`, `scaleName`, `scaleRoot`, `enableHarmony`, `harmonyIntervals`), and expression (`enableExpression`, `expressionSmoothingMs`), none of which are wired into `StreamingPitchPipeline` yet.
  - `ExpressionFrame` (`Source/Core/Events/ExpressionFrame.h`) defines amplitude, vibrato, brightness, breath, and formant fields, but no extractor produces it yet.
  - `Source/Core/Harmony`, `Source/Core/Expression`, `Source/Core/Percussion`, and `Source/Core/Gestures` are empty placeholder directories.
  - `ThirdParty/TinySoundFont` is vendored and linked for future internal synth/drum auditioning.

### 1.2 Current Native JUCE UI (`Source/Plugin/MelodifyAudioProcessorEditor.*`)
- Single fixed `980×620` window (`setResizable(false, false)`) using hardcoded Anodized Titanium colors in `MelodifyAudioProcessorEditor.cpp` and `MelodifyLookAndFeel.*`.
- **Header:** Brand mark, `Melodify / AUDYO MACHINE`, `TakeRecordButton` (`REC / ARMED / STOP`), `TakeDragChip` (drag-to-DAW `.mid`), and passive `listening / idle` indicator.
- **Tab strip:** Static `PLAY` badge and `VOICE > MIDI` label.
- **Input column:** `INPUT LEVEL` dB + meter bar, interactive `INPUT GAIN` slider, read-only rows (`RANGE`, `MIDI CH`, `WINDOW`, `HOP`), interactive `TRANSPOSE` slider, and `SIGNAL / SILENCE` LED.
- **Center Pitch well:** Confidence ring + 48-tick track, `VOICED / SILENT`, note name, `Hz`, cents bar (`±50 ct`), and interactive `CONFIDENCE / GATE` slider.
- **Output column:** `MIDI` LED, `LAST NOTE` + velocity, `EVENTS` (`ON / OFF`), read-only rows (`ON HOLD`, `OFF HOLD`, `MIN LEN`), and rotary `SENSITIVITY` knob (`MIN PERIODICITY %`).
- **Footer:** `MIDI OUT` LED (`VIRTUAL PORT` / `TO HOST`) and `AUDYO MACHINE / V2.3`.

---

## 2. UI Designs Not Yet Implemented

Reference prototypes in `UI design/`:
- `melodify_design_system.md`
- `melodify_main_performance/code.html`
- `melodify_triggers_sound_library/code.html`
- `melodify_scale_tuning_manager/code.html`
- `melodify_midi_mapping_matrix/code.html`
- `melodify_calibration_wizard/code.html`

### 2.1 Shared Shell, Navigation & Customization
| Design Element | Status | Notes |
|---|---|---|
| **5-Tab Navigation** (`Play`, `Triggers`, `Scale & Key`, `MIDI Matrix`, `Settings`) | Missing | Currently only a static `PLAY` badge. |
| **Preset Selector & A/B Compare** | Missing | Preset dropdown, Prev/Next arrows, Save (`bookmark_add`), `A / B` state compare. |
| **Header Mic Meter & Input Badge** | Missing | Full-width 6 px input meter with green target marker + device badge (`AUDYO USB`) + clickable `listening / muted` toggle. |
| **11 Hardware Skins** | Missing | `Anodized Titanium`, `Brushed Silver`, `Warm Brass`, `Studio Pearl`, `Gunmetal Steel`, `Military Olive`, `Carbon Graphite`, `Arctic Frost`, `Desert Sandstone`, `Deep Plum`, `Sunset Amber`. |
| **Resize Grip / Zoom Selector** | Missing | `75%`, `90%`, `100%`, `115%`, `125%` scaling + bottom-right resize grip. |
| **Footer Sound & Output Strip** | Partial | Missing `Sound` selector (`Warm Pad`, `Analog Lead`, `808 Sub`, `External MIDI Only`), `Skin` selector, `Size` selector, and `Audio Out` LED. *(Preserve existing JUCE `TakeRecordButton` and `TakeDragChip`.)* |

### 2.2 Main `Play` Screen (`melodify_main_performance/code.html`)
- **Quick Triggers Panel (left):** 2×3 silicone pad grid (`Kick`, `Snare`, `Hat`, `Clap`, `Rim`, `+ Train`) + `Edit` link.
- **Interactive 7-Petal Scale Wheel (center):** Notes pop outward on hit/hover; animated concentric rings + pitch-bend arc around center hub (`+0¢`).
- **Center Top Controls:** `Demo Voice` & `Live Mic` toggles, `Input` & `Stickiness` sliders.
- **Key, Scale & Chords Strip:** `Key` & `Scale` dropdowns, `Chords` toggle switch + voicing mode (`Triads`, `7ths`, `Sus4`, `Add9`, `Power 5th`, `Octave`, `Off`).
- **Interactive Chord Trigger Strip:** Diatonic chord buttons (`i Am`, `III C`, `iv Dm`, `v Em`, `VI F`, `VII G`) + `Hold` toggle.
- **Artifact Rejection Strip:** Interactive `Gate` (dB), `Min Hold` (ms), and `Ghost Filter: ON/OFF` controls.
- **MIDI Riff Capture Buffer:** Live pill strip of recent notes with `Play` & `Clear` buttons (complements `REC` / `DRAG TAKE`).
- **Vocal Expression Panel (right):** 2×2 circular gauges (`Open / aaa`, `Bright / eee`, `Warm / ooo`, `Level / env`) with `Tap to Lock` state and `MIDI` link.

### 2.3 Four Unbuilt Screens
1. **`Triggers` (`melodify_triggers_sound_library/code.html`):**
   - 8-slot Drum Pad grid (2×4, e.g. `Kick — buck` … `Train Slot 8`) + global `Sens.` slider.
   - Selected trigger name editor, Mute/Delete buttons, **12-Take Trainer** (`Record Takes`, `Clear Takes`, `Velocity Response`, 1–12 take indicators), and **Sound Library (808 Kit)** note selector grid (`C1 / 36` – `D#2 / 51`).
2. **`Scale & Key` (`melodify_scale_tuning_manager/code.html`):**
   - **12-Note Chromatic Scale Wheel** with clickable wedges, root highlight, `Sing in Notes`, and `Reset`.
   - `Key & Scale Restriction`, `Chord Voicing`, `Stickiness` (%), `Reference Tuning` (`430–450 Hz`), and **Suggested Scales** table with live match %.
3. **`MIDI Matrix` (`melodify_midi_mapping_matrix/code.html`):**
   - Per-engine **MIDI Output Channels** (`Triggers` CH 10, `Pitch` CH 01, `Chords` CH 02), **MIDI Output Device**, **Pitch Bend** (`Range`: `±2/12/24/48 st`, `Response`: `IntelliBend` / `TruBend`), and `NOTE ON` / `NOTE OFF` activity LEDs.
   - **CC1–CC4 Rotary Dials & Mapping Matrix** (`Volume CC1`, `Vowel CC2`, `Brightness CC3`, `Mod CC4`) with `Map ↗` buttons and min–max range badges.
4. **`Settings` & Calibration Wizard (`melodify_calibration_wizard/code.html`):**
   - **Audio Device Settings** (`Driver Type`, `Input Device`, `Sample Rate`, `Buffer Size`, `Hardware Skin`, `Virtual MIDI Port` status).
   - **3-Step Voice Calibration Wizard:**
     - Step 1: **Gain Stage** (target `-18 to -6 dB`, clip `0 dB`).
     - Step 2: **Pitch Range** (lowest & highest note capture in Hz).
     - Step 3: **Noise Floor** (ambient capture for gate threshold).

---

## 3. Phased Implementation Plan

### Phase A — Release Hardening (Immediate)
1. **Fix take MIDI filename format:** Replace `Time::toString(true, true, false, false)` in `MelodifyAudioProcessor::writeTakeMidiFile()` with `Time::formatted("%Y%m%d-%H%M%S")` (plus collision safety) and add a unit test in `TakeRecordingTests.cpp`.
2. **Repo & build hygiene:** Fix `ThirdParty/muscriptor.cpp` submodule/vendoring warning, verify licenses, run a clean build + `auval`, and tune sensitivity on dry vocals.

### Phase B — Multi-Tab Shell, Skins & Settings/Calibration (No New DSP Required)
1. **Themeable `MelodifyLookAndFeel`:** Introduce a `SkinPalette` / `MelodifyTheme` struct supporting all 11 Stitch hardware skins (`titanium`, `silver`, `brass`, `pearl`, `gunmetal`, `olive`, `graphite`, `arctic`, `sandstone`, `plum`, `sunset`) with live switching.
2. **5-Tab Shell + Header/Footer Upgrade:** Refactor `MelodifyAudioProcessorEditor` into a persistent shell (header with brand mark, take record/drag, preset/A-B selector, listening pill, 5-tab nav bar, full-width header mic meter, and footer with skin/size selector + MIDI Out status) hosting modular view components (`PlayView`, `SettingsView`, and clear "coming next" / wired placeholders for `Triggers`, `Scale & Key`, and `MIDI Matrix` until their DSP lands).
3. **`Settings` & 3-Step Calibration Wizard:** Expose existing APVTS parameters (`minFrequency`, `maxFrequency`, `midiChannel`, `noteOnThresholdMs`, `noteOffThresholdMs`, `minNoteDurationMs`, `velocitySensitivity`) and wire the 3-step Calibration Wizard (`Gain Stage` -> `inputGainDb`, `Pitch Range` -> `minFrequency`/`maxFrequency`, `Noise Floor` -> `confidenceThreshold`).

### Phase C / E / F — Vertical Feature Slices (DSP + UI Together)
- **Phase C (`Scale & Key`):** Implement `Source/Core/Harmony/` (scale masks, quantizer, key matcher, diatonic chords) -> wire `Scale & Key` tab + Play screen 7-petal Scale Wheel & Chord Strip.
- **Phase E (`MIDI Matrix` & Expression):** Populate `ExpressionFrame` (amplitude, vibrato, brightness/formants) and emit MIDI CC + Pitch Bend -> wire `MIDI Matrix` tab + Play screen 4 Expression rings.
- **Phase F (`Triggers` & Audition):** Implement `Source/Core/Percussion/` (transient detection + 12-take classifier) and internal `TinySoundFont` auditioning -> wire `Triggers` tab + Play screen Quick Triggers.
