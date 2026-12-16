# Melodify — Project Status & Roadmap

**Date:** 2026-12-12
**Repo:** github.com/dra-allan/Melodify, branch `main` (HEAD `5a2369e`)
**Local path:** `/Users/draallan/Desktop/Melodify` (previous clone kept at `Melodify-old`)
**Version:** 2.4.1

**Use scope (2026-12-12b, SUPERSEDES earlier note):** **commercial distribution.** The product may be sold/distributed. The workflow is: record/collect an audio loop → play it back into the plugin → transcribe to MIDI, plus live performance. Because this is now commercial, the earlier personal-use allowance for MuScriptor's **CC BY-NC 4.0 weights is revoked** — MuScriptor stays out. Neural transcription is instead delivered via the commercially-licensed stack in **Phase J** (Demucs MIT, Basic Pitch Apache-2.0, ByteDance piano CC-BY-4.0, YAMNet Apache-2.0, ONNX Runtime MIT).

> **DECISION CHANGE — 2026-12-12b (overrides all prior "No-AI" notes below).**
> The "No-AI / DSP-only" constraint is **lifted** for commercial release. Rationale: the reference product (TONIQ by INSEKTIQ) is precise and fast because it runs **stem separation (Demucs) + dedicated AMT models (ByteDance High-res Piano, Basic Pitch) on ONNX Runtime with the CoreML/Metal execution provider** — and every one of those upstream components is permissively licensed for commercial use, unlike the CC BY-NC MuScriptor weights. TONIQ's own `.tqm` weights are AES-encrypted and proprietary and are **not** used. See **Phase J**. The handcrafted DSP engine (YIN/FFT, note state machine) is retained for the real-time path; neural models run offline on a worker thread.

---

## 1. Product Vision (locked)

**Melodify by AUDYO MACHINE** is a live-first, real-time voice-to-MIDI performance plugin, in the spirit of Dubler: sing or hum, get MIDI.

- **Differentiator:** Vocal Gesture Intelligence: humming→melody, loudness→velocity, vibrato→modulation, vowels→filter, beatboxing→drums.
- **Platform:** macOS Standalone + AU + VST3 from one shared C++ engine (MelodifyCore). JUCE, C++23, CMake.
- **UI:** Stitch-designed dark charcoal / lavender hardware look, rebuilt natively in JUCE.
- **Pivot:** offline AI transcription (NeuralNote-style) was too slow. Live performance is the product. Studio mode is "maybe later".
- **Update 2026-12-12:** offline *loop* transcription is back in scope (record/loop → play into plugin → MIDI). Live remains the main product. The reference is NeuralNote with the **medium** model (the small model is not usable).
- **Update 2026-12-12b:** adding a **neural transcription engine (Phase J)** for commercial release — Demucs stem separation + Basic Pitch + ByteDance High-res Piano + YAMNet on ONNX Runtime (CoreML/Metal EP). This replaces the peak-picker for offline/poly/loop work and closes the precision gap to TONIQ; the live YIN path stays DSP.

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

### 4.4 Play screen & 5-tab shell ✅ (core controls + Settings/Calibration)
Live note, Hz, cents, confidence meter with gate, sensitivity knob, input gain, transpose, MIDI activity LED, take record/stop with drag chip, 5-tab shell (`Play`, `Triggers`, `Scale & Key`, `MIDI Matrix`, `Settings`), factory preset selector + A/B compare, 11 Stitch hardware skins, UI zoom (`75%–125%`), and `Settings` view with 3-step Calibration Wizard (`Gain Stage` → `Pitch Range` → `Noise Floor`) and full APVTS parameter sliders.
**Not built:** pitch/scale wheel (depends on Harmony engine), expression rings, quick trigger pads, and DSP-backed `Triggers` / `Scale & Key` / `MIDI Matrix` screens (currently placeholder panels).

### 4.5 MIDI takes ✅
PPQ timing from the host playhead, tempo capture, Standard MIDI File export, drag to DAW. Files are named `Melodify-Take-YYYYMMDD-HHMMSS-<firstNote>.mid` (with `-2`, `-3` collision suffix if exported in the same second).

### 4.6 Harmony and scale ✅
Scale lock, key/scale matching (`ScaleEngine`), diatonic chord expansion (`Triads`, `7ths`, `Sus4`, `Add9`, `Power 5th`, `Octave`), Reference Tuning (`430–450 Hz`), `Scale & Key` tab (12-note wheel, Suggested Scales), and Play screen harmony strip.

### 4.7 Expression engine ✅ (core + MIDI Matrix)
`ExpressionEngine` extracts amplitude, warmth, spectral brightness, and vibrato modulation into `ExpressionFrame`, emits MIDI CCs (`CC1`–`CC4`, configurable CC numbers) and Pitch Bend (`±2` to `±48 st`), and drives the `MIDI Matrix` tab.

### 4.8 Percussion and triggers ✅
Real-time `TransientDetector` with 8 trainable beatbox/percussion trigger slots (up to 12 takes per slot, spectral-centroid + band-energy matching), per-slot MIDI note & velocity sensitivity toggle, and interactive `TriggersView` pad grid.

### 4.9 Instrument input & polyphonic / file import 🔄 (mono works; poly is weak)
Convert mono instruments (guitar, bass, flute) and polyphonic parts/chords (piano, guitar chords, audio loops) to MIDI, plus drop-in WAV/AIFF/MP3 file conversion and automatic Key detection.
Mono Instrument mode (full-band primary + high-band secondary) is usable. **Poly / Chords is not usable on real mixed loops** — see 4.11.

### 4.10 Usability, soft-mic sensitivity & hint bar 🔄 (in progress)
- **Soft/earphone mic support:** logarithmic dB energy confidence curve so quiet humming on earphones, phone mics, and low-quality inputs triggers reliably without shouting.
- **Chord export:** capture all chord voices into recorded MIDI takes so dragging to DAW exports full chords.
- **Auto Key Detector:** Krumhansl-Schmuckler chroma key detection for live vocals, instruments, and dropped samples.
- **UI polish:** machined hardware fader caps & segmented meters (replacing generic round sliders), live hover Hint Bar explaining every control in plain English, and simplified Play/Expression layout matching Stitch.

### 4.11 Polyphonic / mixed-loop transcription — current reality ⚠️
The "Poly / Chords" engine is a small spectral peak picker, not a polyphonic transcriber. Audit (2026-12-12):

- **3 harmonics only.** `PolyphonicDetector.cpp:176-197` sums h1/h2/h3 with fixed weights; no spectral whitening, no inharmonicity, no iterative harmonic cancellation.
- **API supports 8 voices; plugin chord path still 4.** The peak search now honors the configured range (36–84 by default), but the plugin's chord arrays/UI are 4-note. 4 vs 6 voices measured 17.4% vs 17.5% F1 and 0.755 vs 0.761 mean fidelity, so this is not the current bottleneck.
- **Drums are not rejected in the pitched path.** `TransientDetector` exists but is not used there. Corpus analysis shows this is the right call for now: pitched false positives are not enriched at drum onsets, and many true positives coincide with drum hits. Drum transcription is Phase I, on a separate channel.
- **Mono sum only** (`MelodifyAudioProcessor.cpp:252-261`). Bass and drums can mask the guitar.
- **Live poly ignores Transpose** (`MelodifyAudioProcessor.cpp:766-860`); mono/instrument modes apply it.
- **Offline file import reuses the same detector** (`MelodifyAudioProcessor.cpp:1690-1740`), now with the calibrated eval behind it.
- **Real-audio validation now exists for pitched loops:** `Tests/PolyCorpus/` (calibration, F1, fidelity). Synthetic sine triads remain the only unit-test fixture.
- **MuScriptor is vendored but will not be used.** Decision 2026-12-12: the product stays DSP-only (no AI). MuScriptor's quality path is documented but rejected for now. **(Superseded 2026-12-12b: neural transcription returns via the commercially-licensed Phase J stack; MuScriptor itself stays excluded because its weights are CC BY-NC.)**

Consequence: the roadmap's earlier "Smooth Poly Chords ✅" claim was over-stated. Treat live poly as **solo/dominant instrument only**; mixed-loop work is offline and now has an eval harness.

**2026-12-12 evening update (first calibrated baseline):** `Tests/PolyCorpus/` now has the corpus, `calibrate.py`, `eval.py`, and a baseline. The NeuralNote MIDI references carry no tempo and an arbitrary per-file time offset; `calibrate.py` estimates both from audio chroma and writes `calibration.tsv`. Offsets range from -2.4 s to +4.9 s, so uncalibrated scores were mostly measuring misalignment.
- Baseline (notes, 6 voices, min-sal 0.4, ghost 50): micro **F1 17.5%** exact, 18.5% +/-1; per-file 10-26%; mean audio-chroma fidelity 0.761. Earlier 18.4/19.6 used a peak search capped at notes 37-83; the peak loop now honors the full range (36-84), adding real low/high content.
- The references are **incomplete for mixed loops**: detector notes that miss the reference usually have real fundamental energy, and the detector's own chroma fidelity is often higher than the reference's (01 0.800 vs 0.746; 04 0.638 vs 0.497). F1 against this reference is a regression signal, not a quality ceiling.
- Detector changes landed: 8-voice API (plugin still 4; eval uses 6), relative-salience floor (default 0.4), range/gate/release setters, peak search honors the range, extended 2-8 harmonic filter removed (it did not help). HPF/transient gating are deprioritized by corpus evidence; instrument separation is not pursued.
- **No-AI decision:** do not integrate MuScriptor or any learned model. The product is handcrafted DSP. NeuralNote stays only as the offline scoring teacher. The remaining pitched gap (bass/low fundamentals) is documented and deferred; Phase I drums is next.

---

## 5. Tests

| Suite | Result (2026-12-12) |
|-------|---------------------|
| MelodifyCoreTests | ✅ 453 assertions in 48 test cases |
| MelodifyPluginTests | ✅ 61 assertions in 8 test cases |
| `auval -v aufx MLDF AuMa` | ✅ pass (warns the AU is `aufx` but emits MIDI) |
| Real audio: `scale.wav` (TikTok clip) | ✅ eight-note scale transcribed |
| Real audio: your own dry recordings, vibrato | ⏸ not done |
| Poly eval corpus (mixed loops vs NeuralNote medium MIDI) | ✅ harness + calibrated baseline: 17.5% F1 / 18.5% +/-1 (notes, 6 voices, min-sal 0.4); mean fidelity 0.761. Reference incomplete on mixes — see §11 |
| Drum eval (channel-10 refs in 01/02) | ⏳ harness + DSP classifier next; refs: 01 = 76, 02 = 56 GM notes — see `Drum-Transcription-Plan.md` |
| Host matrix (Logic, FL Studio, Reaper) | ❌ not done. Ableton tested by hand |

---

## 6. Known issues and risks

1. **MIDI filename format (fixed).** Switched `writeTakeMidiFile()` to `Time::formatted("%Y%m%d-%H%M%S")` with `-2`/`-3` collision suffixing instead of deleting existing files; covered by a `[take][filename]` unit test in `TakeRecordingTests.cpp`.
2. **Licensing needs a proper check.** The original LICENSE (Damien Ronssin / NeuralNote) was replaced with an MIT license under AUDYO MACHINE. If any NeuralNote-derived code remains in the tree, its original license terms and notices may still have to be kept. Check this before any public release. Also confirm the licences of muscriptor and the soundfonts (the soundfont credit text is kept in `Installers/license.txt`).
3. **`ThirdParty/muscriptor.cpp` was committed as an embedded git repo, not a submodule.** Fresh clones of the repo won't contain it. Either add it as a proper submodule or vendor the files.
4. **Install artifacts were flaky.** In the last session the VST3, AU and Standalone bundles were intermittently empty after builds. Do one clean build and confirm each binary exists before calling a release.
5. **Speech and noise become notes.** The detector transcribes any pitched sound. Rejecting speech, applause and breath is not done.
6. **Airy and soft vocals** lose notes when the gate and sensitivity are strict. Tune with your own recordings.
7. **Latency.** A 2048-sample analysis window plus the 25 ms note-on confirmation gives a perceptible delay. `latency_probe` exists to measure it. Smaller windows raise the minimum pitch.
8. **~~No-AI constraint (2026-12-12)~~ LIFTED 2026-12-12b.** Learned models are now allowed **commercially** via the Phase J stack (Demucs/Basic Pitch/ByteDance piano/YAMNet on ONNX Runtime). MuScriptor stays excluded only because its weights are CC BY-NC (non-commercial). Bass/low-fundamental and speech-rejection gaps are now owned by Phase J models, not DSP rules.
9. **Bass/low-fundamental gap.** The pitched detector is weak on bass-heavy `04` (fidelity 0.662). A wider range, an 11 kHz low-band pass, and six-harmonic weighting all failed or were neutral. Clean bass likely needs subharmonic-aware pitch with a long window, or a learned model (ruled out), so it is deferred.
10. **Drum references are sparse.** Only `01` (76 notes) and `02` (56) have channel-10 labels; `06 full-band` has none and may still contain drums. Do not use unlabeled files as negative controls without listening.
8. **Wide vibrato** may still retrigger notes (the 60-cent switch threshold is a first guess).
9. **AU limits.** Logic and others may not route MIDI out of an `aufx` audio effect. Standalone's virtual port is the reliable route today.
10. **Only the macOS installer exists**, and it is not yet built into a signed, notarized `.pkg`.
11. **No Windows or Linux.** Those installers were deleted. The Standalone MIDI sink is macOS only.
12. **Build time.** Full configure and build is very slow on this machine (hundreds of seconds). Build one target at a time.
13. **Poly engine is a peak picker, not a transcriber.** 3 harmonics, plugin 4 voices (API supports 8), C2–C6, no HPSS/transient rejection, mono sum, relative-salience floor 0.4. See §4.11. Do not promise mixed-mix results from the live path.
14. **Poly ignores Transpose** in the live path (`MelodifyAudioProcessor.cpp:766-860`) and in offline poly import.
15. **Poly eval exists but the references are incomplete.** `Tests/PolyCorpus/` has 6 calibrated loops and a harness; NeuralNote medium omits real notes on mixes, so F1 understates quality. Use `fid` alongside F1 and treat solo-guitar (03) as the cleanest reference.
16. **MuScriptor is vendored but not linked.** Weights are CC BY-NC 4.0 (fine for personal use, not for distribution). Its repo was committed as an embedded git repo, not a submodule; fresh clones lose it. Intel Mac + CPU is the target for now (Metal path is only tested on Apple Silicon).

---

## 7. Roadmap (priority order)

### Phase A: Release hardening (next)
1. ~~Fix MIDI filename format and same-minute collisions, with a test.~~ ✅ Done
2. Resolve the licensing check and the `muscriptor.cpp` submodule problem.
3. Clean build from a fresh clone; verify all three formats and auval.
4. Record dry `scale.wav` and `vibrato.wav`; run them through the CLI and tune.
5. Build the macOS `.pkg`; sign and notarize.

### Phase B: Play screen & shell parity
6. ~~Calibration wizard (gain → pitch range → noise floor).~~ ✅ Done (`SettingsView`)
7. 5-tab shell, preset selector + A/B compare, 11 hardware skins, zoom (`75%–125%`) ✅ Done; pitch/scale wheel remains (paired with Phase C Harmony).
8. Sensitivity tuning for airy vocals; speech rejection.

### Phase C: Harmony
9. ~~Scale lock engine and Scale & Key screen.~~ ✅ Done (`ScaleEngine` + `ScaleKeyView` + Play harmony strip)
10. ~~Chord expansion.~~ ✅ Done (diatonic triads/7ths + Sus4/Add9/Power5th/Octave)

### Phase D: Usability, Soft-Mic, Key Detection & Instrument/Polyphonic Input (DONE)
11. **Soft-vocal & quiet vowel sensitivity:** Logarithmic dB energy curve (`-64 dB` floor, `-46 dB` full confidence), `45%` default gate, `50 Hz` bassy-voice floor + sub-octave protection, and `120 ms` note-off hold so soft vowels (`aa ee ii oo uu`) never drop out.
12. **Velocity Sensitivity Switch:** Main-screen `Vel Sens` toggle + Fixed Velocity control so users can switch between dynamic vocal loudness and fixed-velocity MIDI output.
13. **Advanced Spread Chords & Voice-Leading:** `Adv Spread` chord voicing (`[R, 5th, R+12, 3rd+12]` — moving middle note up an octave + doubling bass an octave up) plus smart same-octave-zone **Voice Leading** inversion.
14. **Automatic Key Detector (`KeyDetector`) & Strict Scale Lock:** Normalized 12-bin chroma + Krumhansl-Schmuckler, auto-reset on playback restart/loop, `NoteStateMachine` stickiness & octave-jump guard, strict diatonic lock across all modes.
15. **Dynamic Ghost Note Cleanup (`0%–100%`), Dual-Band Instrument & Smooth Poly Chords:** Full-band + secondary high-band Instrument mode, unified salience Poly Chords with octave-harmonic suppression and dB velocity. *(Live poly quality is far weaker than this implied — corrected in §4.11.)*
16. **Dubler 2 Quick Wins & Analog Skin:** `IntelliBend`, `MIDI OUT` mute toggle, Pitch Well compass spokes, and `Vintage Analog` console skin.

### Phase E: Expression ✅
17. ~~Vibrato → CC1, amplitude → CC11, envelope follower, breath.~~ ✅ Done (`ExpressionEngine` + CC1–CC4 & Pitch Bend output)
18. ~~MIDI Mapping Matrix screen.~~ ✅ Done (`MidiMatrixView`)

### Phase F: Percussion and Triggers ✅
19. `TransientDetector` + 8 trainable beatbox/percussion triggers (12-take training, spectral matching, velocity toggle) and `TriggersView` pad grid.

### Phase G: Product Polish
20. Built-in 4-voice Preview Synth toggle for instant auditioning without an external instrument.
21. Host compatibility matrix (Logic, Ableton, FL Studio, Reaper) & signed/notarized `.pkg` release packaging.

### Phase H: Mixed-Loop Transcription (ACTIVE — personal, offline)
**Goal:** a guitar (or piano) loop that contains drums/bass/other instruments transcribes to usable MIDI with handcrafted DSP, using NeuralNote medium only as the offline scoring reference. No learned model in the product.

**Decisions (2026-12-12):**
- Personal use only; offline (record/loop → play back into plugin). CC BY-NC weights acceptable.
- Reference/teacher = **NeuralNote medium**. NeuralNote small is rejected as unusable.
- We are not chasing live mixed-mix poly; live poly is "solo/dominant instrument".
- **DSP-only:** no MuScriptor, no learned model (2026-12-12). *(Superseded 2026-12-12b — see Phase J; Phase H pitched work stays as the DSP baseline/regression reference.)*

**Steps:**
22. **Build the eval corpus first** (§11). ✅ 6 enabled loops + 1 disabled bass-stem stress case.
23. **Reference scores:** run NeuralNote medium on every corpus loop, save MIDI next to it, compute precision/recall/F1 against it with ±50 ms onset tolerance. ✅ Harness + baseline; per-file calibration is mandatory because the MIDI has no tempo and an arbitrary offset. The reference is selective/incomplete on mixes, so `fid` (audio-chroma fidelity) is reported alongside F1.
24. **Quick live-poly wins:** input HPF (80–100 Hz), gate around transients using `TransientDetector`, HPSS-lite percussive suppression, 6–8 voices, quadratic peak interpolation, per-note confidence/velocity, and fix Transpose in poly + offline poly. Partial: 8-voice API + relative-salience floor done; HPF, transient gating, HPSS, interpolation, and Transpose fixes still open.
25. ~~**MuScriptor loop path:** link `muscriptor_ggml`...~~ **Rejected 2026-12-12 (no AI).** Kept as a documented option only; do not build it into the product.
26. ~~**Weights handling:** download-on-demand for MuScriptor...~~ **Rejected with step 25.**
27. **UX:** label live mode "Poly — solo/dominant instrument" and route full mixes to the loop/import path.

**Acceptance targets (first pass, vs NeuralNote medium):**
- Solo guitar loops: F1 ≥ 0.85.
- Guitar + drums: F1 ≥ 0.70.
- Guitar + bass + drums: F1 ≥ 0.55 and trending up.
- Negative controls (drums only, speech, applause): < 5% false notes.
- Loop processing faster than NeuralNote medium on the same machine, or clearly justified.

**Pitched-path findings (2026-12-12):**
- Drums: NeuralNote's reference MIDI includes GM drums on channel 10 (`01`: 76 notes, `02`: 56; kick 36, snare 38, hat 42, crash 49). They are excluded from pitched scoring. Do **not** add aggressive transient gating: in the corpus, FPs are not enriched at drum onsets (`01`: 26% of FPs in ~30% drum-window coverage; `02`: 40% in ~46%), and many TPs coincide with drum hits (`02`: 22/22). Drum transcription is a separate phase (I).
- Pitch range: extending the detector from C2-C6 (36-84) to E1-C7 (28-96) reduced audio fidelity (`04` 0.638->0.595, `06` 0.786->0.613) because low bins pick up kick/rumble. Keep 36-84.
- Peak search: the loop had been hardcoded to 37-83 regardless of the configured range. It now honors the range (36-84), which raised mean fidelity 0.748->0.761 and lowered F1 18.4->17.5 (extra real notes miss the selective reference). Six-harmonic weighting was also tried and did not help (18.2/19.2, fidelity changes <0.01); keep three harmonics.
- Low-band bass pass: 11 kHz downsample + notes 24-47 produced mistuned/late low notes (reference 25 -> predicted 27 at +60 ms; only 1 extra exact match) and did not improve F1. Not used; clean bass needs subharmonic-aware pitch or a learned model.
- Voice cap: 4 vs 6 voices is 17.4% vs 17.5% F1 and 0.755 vs 0.761 mean fidelity. The plugin 4-voice path is not the bottleneck; do not refactor the chord/UI arrays to 6 for now.
- Note-release hold: 2-7 frames changes mean fidelity by <0.001; durations are not the bottleneck. Keep 5.
- Handcrafted pitch/duration tuning is saturated on this corpus. The remaining gap is note identity (especially bass/low fundamentals) and mixed-instrument confusion; the next real lever is a learned engine (MuScriptor) or instrument separation, not more scalar tuning.

---

### Phase I: Drum Transcription (ACTIVE — DSP-only)

**Goal:** transcribe the percussion in the same loops to a separate GM drum track (channel 10), so a full loop can produce pitched MIDI + drums. Full plan: `Documentation/Development/Drum-Transcription-Plan.md`.

Decisions:
- DSP-only rules, no learned classifier.
- One transient may emit several classes (e.g. kick + hat); do not force a single nearest slot.
- Keep drums separate from the pitched detector: no drum notes in the pitched channel, no drum gating that deletes guitar notes.
- Offline/CLI first; plugin channel-10 export after the eval is credible.

Steps:
1. `Tests/PolyCorpus/drum_eval.py`: per-class onset P/R/F1, micro, class-agnostic onset F1, negative-control FP/s.
2. `melodify_cli --drums`: `TransientDetector` onsets + low/mid/ZCR rules, provisional thresholds.
3. Grid-search thresholds on `01`/`02`; inspect class confusion.
4. Add spectral-flux onset detection if the 85 ms refractory or RMS detector misses hats/merges hits.
5. Wire the same DSP path into offline plugin export on channel 10.

References: `01` = 76 drum notes (36/38/42/49), `02` = 56 (36/38/42). `03`/`05` are negative controls; `06` has no drum labels and must be listened to before use as a control.

---

## Phase J: Neural Transcription Engine (ONNX Runtime) — ACTIVE, commercial

**Goal:** close the precision/quality gap to the reference product (TONIQ) and make loop/poly/piano transcription usable — fast — while keeping the live YIN path real-time. Approach mirrors TONIQ: **separate stems → run dedicated AMT models → run on GPU via ONNX Runtime + CoreML/Metal**, all from the same model stack TONIQ uses (the upstream open-source ones, not their encrypted `.tqm`).

**Decision basis:** TONIQ's `.tqm` models are AES-encrypted and license-locked; they are NOT extracted. The precision and speed come from third-party models + ONNX Runtime acceleration, which we import from upstream.

### J.1 Licensing (commercial-clean)
| Component | Upstream | License | Obligation |
|---|---|---|---|
| ONNX Runtime (+ CoreML EP, Metal) | microsoft/onnxruntime | MIT | keep license text |
| Demucs 4.1.0 | facebookresearch/demucs | MIT | attribution |
| Basic Pitch 0.4.0 | spotify/basic-pitch | Apache-2.0 | NOTICE file |
| ByteDance High-res Piano | bytedance/piano_transcription | CC-BY-4.0 (weights), Apache-2.0 (code) | **attribution required** |
| YAMNet | TF-Hub | Apache-2.0 | NOTICE |
| MuScriptor | — | CC BY-NC 4.0 | **excluded** (non-commercial) |

Ship a `THIRD-PARTY-NOTICES` in the installer with all of the above. Model weights are **downloaded on first run or bundled** (decide: bundle = big installer like TONIQ's 366 MB; download = smaller installer, needs update/channel + checksum).

### J.2 Architecture
- **Add ONNX Runtime (C++ API)** as a JUCE-linked dependency; CoreML execution provider on macOS (Metal/ANE), CPU fallback.
- **Thread split:** audio thread stays allocation-free DSP (YIN/FFT live). Neural inference runs on a **worker/message thread** over whole buffers (offline/loop/ARA-style), never the audio thread.
- **Modality split (unchanged UX rule):** live = DSP (solo/dominant instrument); offline loop/import = neural. Keep both, route by input path.
- **Pre/post:** decode WAV/AIFF/MP3 (existing minimp3/JUCE) → optional Demucs stem split → per-stem AMT → merge to MIDI take.
- Keep the note state machine only for the DSP path; neural models emit notes directly with their own onset/offset.

### J.3 Steps
1. **J1 — Infra:** ONNX Runtime + CoreML EP linked; model loader with thread + checksum; `melodify_cli --engine basic-pitch` offline path.
2. **J2 — Basic Pitch:** run on `Tests/PolyCorpus`; score vs the existing NeuralNote medium baseline (17.5% F1 / 0.761 fid). Target: beat baseline on solo + simple mixes.
3. **J3 — Demucs separation:** split loop → transcribe stems → merge. Re-run corpus against Phase H acceptance targets (solo ≥0.85, +drums ≥0.70, +bass+drums ≥0.55). This is the main lever.
4. **J4 — ByteDance High-res Piano:** dedicated piano profile (exact onset/offset + pedal). Unlock precise piano transcription.
5. **J5 — YAMNet gating:** audio-event tagging to reject speech/applause/breath (retires known issue #5) and route instrument type.
6. **J6 — ARA (optional, later):** ARA SDK for full-clip non-causal analysis; biggest timing upgrade, heaviest integration.
7. **Docs/tests:** per-model eval rows in `Tests/PolyCorpus`; record runtime vs NeuralNote medium (the "faster than NeuralNote" claim is the CoreML/Metal EP benefit — measure it).

### J.4 UI (redesign scope)
Per `Documentation/Development/UI-Gap-Analysis-and-Implementation-Plan.md`, add:
- **Model/engine selector** and an "Analyze" action with progress (offline).
- **Stem lanes** (drums/bass/other/vocal) when Demucs runs.
- **Piano-roll / note editor** view for offline results (edit before export).
- Keep the real-time Play screen untouched (DSP).

### J.5 Acceptance
- Beats NeuralNote medium baseline on the calibrated corpus (F1 and/or fid) — see Phase H targets.
- Runtime ≤ NeuralNote medium on the same machine (CoreML/Metal).
- Negative controls (speech/applause) < 5% false notes via YAMNet gating.
- Live path latency unchanged (DSP path untouched).
- Commercially clean installer with full `THIRD-PARTY-NOTICES`.

### J.6 Risks
- **Installer size** — bundling Demucs+piano+Basic Pitch is hundreds of MB (TONIQ is 366 MB). Mitigate with on-demand model download + checksums.
- **CPU/GPU floor** — CoreML/Metal speed assumes Apple Silicon; Intel Macs fall back to CPU and will be slower.
- **Intel Mac build** is the stated target; validate the CoreML EP there or ship CPU-only.
- **Scope creep vs live product** — neural work must not regress the real-time engine.

**J1 status — scaffold landed (2026-12-12b):**
- `Source/Core/Neural/`: `NeuralEngine.h` (interface + `NeuralNote` + factory), `NeuralEngineFactory.cpp`, `BasicPitchEngine.{h,cpp}`.
- CMake options `MELODIFY_NEURAL` (default OFF) and `MELODIFY_COREML`; ONNX Runtime found via `-DMELODIFY_ONNXRUNTIME_DIR=…` or fetched prebuilt and linked; CoreML EP path guarded for later.
- CLI: `melodify_cli --engine basic-pitch --model <path.onnx> <file.wav>` prints `start_sec,end_sec,note,velocity`. Verified it builds clean with `MELODIFY_NEURAL=OFF` (graceful "not compiled in"), and the DSP path still transcribes correctly.
- **J2 status — Basic Pitch scored (2026-12-12b):** model = official Spotify ICASSP-2022 `nmp.onnx` (230,444 B, SHA-256 `2c3c1d14…`), committed at `Models/basic_pitch/` (with Apache-2.0 `LICENSE`/`NOTICE`). Loaded via ORT 1.20.1 CPU. Decoder maps `StatefulPartitionedCall:1`=note / `:2`=onset `[1,172,88]`, does its own 22.05 kHz resample, 30-frame window overlap, a **76 ms CQT-latency correction** (measured; without it F1 collapses to 8%), and an **onset-strength gate** (default 0.4) that requires real onset evidence per note. Tunable `--onset`/`--frame`/`--min-len`/`--latency-ms`/`--onset-strength`.
  - **Result on `Tests/PolyCorpus` (defaults onset 0.5 / frame 0.3 / min-len 100 ms / onset-strength 0.4): micro F1 39.7% (P 38.2% / R 41.5%), ±1 39.9%** — **2.28× the DSP baseline** (17.4% / 18.4%). Per-category: solo-guitar 51.4%, guitar+bass 44.0%, mixed-band 35.4%, guitar+drums 33.0%; weak on melody-loop (10.4%) and the synthetic bass-stem stress (0%, 1 ref).
  - Precision is still the limiter — drums/bass bleed into pitched output. **The real unlock is Demucs stem separation** (below), not more threshold tuning.
- **J3 next — precision via stems + routing (mirror TONIQ):**
  1. **Demucs (htdemucs) stem separation** ONNX front-end → run Basic Pitch on melodic stems (no drums) → per-stem notes with source tags. Highest-leverage precision win.
  2. **Percussion gating**: YAMNet/transient detect → drop pitched FPs coincident with drum onsets; route drum stem to the percussion mode.
  3. **Per-mode models**: padded piano model (ByteDance) for piano; mono pitch on vocals/bass stems.
  4. **Contour `:0`** → pitch-bend/vibrato; **ensemble/confidence fusion** across stems.
  5. **CoreML/Metal EP + FP16** (speed; macOS ≥13.3 min for ORT's dylib — build from source if older target needed).

---

## 8. Start here tomorrow

1. `git status` and `git log --oneline -5` on `main`.
2. Read `Documentation/Development/Drum-Transcription-Plan.md`.
3. Add `Tests/PolyCorpus/drum_eval.py`; verify a perfect reference scores 100%.
4. Add `melodify_cli --drums` with `TransientDetector` onsets + low/mid/ZCR rules; run the eval on `01`/`02` plus negative controls `03`/`05`.
5. Only after the CLI is credible, wire channel-10 drum export into the offline plugin path.
6. **Start Phase J:** link ONNX Runtime + CoreML EP; get `melodify_cli --engine basic-pitch` running on the corpus and compare to the NeuralNote baseline. MuScriptor is excluded (non-commercial weights).

---

## 9. Key files

| File | Purpose |
|------|---------|
| `Source/Core/Pitch/YinDetector.cpp` | YIN detector (mono) |
| `Source/Core/Pitch/PolyphonicDetector.cpp` | Poly spectral detector — frozen after Phase H; see §4.11 |
| `Source/Core/Percussion/TransientDetector.*` | Percussion onset/feature source for Phase I drums; not used for pitched gating |
| `Tests/PolyCorpus/drum_eval.py` | Drum onset/class eval harness (Phase I) |
| `Documentation/Development/Drum-Transcription-Plan.md` | Full Phase I plan, references, metrics, DSP rules |
| `ThirdParty/muscriptor.cpp/` | Multi-instrument model (MIT code, CC BY-NC weights); **not used — no-AI decision** |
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
| `Documentation/Development/UI-Gap-Analysis-and-Implementation-Plan.md` | Full UI gap analysis & phased implementation plan |

---

## 10. Bottom line

The engine is solid, the plugin works in a real DAW, and the Play screen has its core controls. Milestone 4 is functionally done. What's left before it's shippable is release hygiene: licensing, a clean-clone build, a signed installer, and testing on your own voice. Everything after that (calibration, scale lock, CC expression, triggers) is additive.

**2026-12-12 correction:** the weak point is polyphonic/mixed-loop transcription. The live poly path is a 3-harmonic peak picker and will not handle a guitar loop with drums/bass. Phase H built the calibrated eval and improved the handcrafted detector (17.5% F1 / 18.5% ±1, mean fidelity 0.761 against an incomplete reference).

**2026-12-12b direction:** the product is now **commercial** and **no longer DSP-only**. Poly/loop/piano work moves to the **Phase J neural engine** (Demucs + Basic Pitch + ByteDance High-res Piano + YAMNet on ONNX Runtime/CoreML), which is what closes the gap to TONIQ. The live YIN path stays DSP for real-time; Phase I drums stays DSP-only for now. MuScriptor remains excluded (CC BY-NC).

---

## 11. Poly evaluation corpus & reference workflow

### 11.1 What to collect

Aim for **25–35 loops**, each **8–20 s**, 44.1 or 48 kHz WAV (16/24-bit), dry-ish, no heavy mastering, no fades shorter than 50 ms. Prefer loops with a clear, known chord progression. Keep 2–3 takes of the same performance where possible (DI vs mic, center vs panned).

| # | Category | What to get | Why |
|---|----------|-------------|-----|
| 1 | Solo acoustic guitar | Strummed open chords (C, G, D, Am, Em, F), fingerpicked arpeggios, barre chords | Baseline accuracy |
| 2 | Solo electric guitar | Clean arpeggios, distorted power chords, palm-muted | Timbre robustness |
| 3 | Guitar + drums | Strummed chords over kick/snare/hats, no bass | Transient rejection |
| 4 | Guitar + bass + drums | Full-band simple progressions | Realistic target |
| 5 | Guitar + piano/keys | Two harmonic instruments | Instrument separation |
| 6 | Guitar + vocals | Guitar under a sung melody | Masking test |
| 7 | Solo piano | Block chords, arpeggios, sustain pedal | Second instrument profile |
| 8 | Piano + drums / piano + bass + drums | Same ladder as guitar | Generalization |
| 9 | Solo bass | 4-string and 5-string low B | Low-register / range |
| 10 | Dense mix | Full arrangement, doubled guitar, cymbals, reverb | Stress test / failure mode |
| 11 | Same loop, positions | Guitar center vs 30% L/R; DI vs amp sim; dry vs reverb | Stereo/mix sensitivity |
| 12 | Tunings | Drop D, 7-string, capo | Note-range coverage |
| 13 | Negative controls | Drums only, speech over music, applause, noise | False-positive rate |
| 14 | Known single-note lines | Scale/arpeggio phrases with known notes | Timing sanity check |
| 15 | Paired takes | Same performance DI + mic | Timbre invariance |

### 11.2 Naming and delivery

- `ph_<nn>_<category>_<instrument>_<bpm>_<key>.wav`
  e.g. `ph_04_band_acgtr_100_Cmaj.wav`
- Reference MIDI next to it, same basename: `ph_04_band_acgtr_100_Cmaj.mid`
- Optional sidecar `.txt` with chord names / ground-truth notes.
- If you can, also deliver an **isolated guitar stem** (`..._guitarstem.wav`) and its MIDI. That is the ideal target; the full-mix MIDI is the realistic one.

### 11.3 Reference workflow (NeuralNote medium)

1. Open the loop in NeuralNote, select the **medium** model (not small).
2. Do not quantize; keep raw timing.
3. Export MIDI next to the WAV.
4. For loops with other instruments, also run NeuralNote on the isolated guitar stem if you have it; keep both MIDIs.
5. Drop the folder at `Tests/PolyCorpus/` — audio + MIDI + sidecars. Add a row to `manifest.tsv`, then run `python3 Tests/PolyCorpus/calibrate.py` (the MIDI has no tempo and an arbitrary offset).

### 11.4 Metrics

- Note-level **precision / recall / F1** with ±50 ms onset tolerance and exact pitch (also report ±1 semitone to expose octave errors).
- **Calibration is mandatory**: `calibrate.py` estimates seconds-per-tick and offset from audio chroma, because the exported MIDI carries neither tempo nor a reliable start time.
- **Fidelity (`fid`)**: render the predicted note segments to chroma and compare with the audio chroma. This is reference-independent and exposes when the reference is missing real notes.
- Per category, not just overall.
- Negative controls: count of emitted notes (target < 5% of frames).
- Runtime vs NeuralNote medium on the same machine.

Baseline (2026-12-12): 17.5% F1 exact / 18.5% +/-1 (notes, 6 voices, min-sal 0.4); mean fidelity 0.761. The low F1 is dominated by reference incompleteness on mixes, not only detector error. Treat changes as relative improvements on this fixed corpus, and use `fid` to check that a "gain" is not just deleting real notes.

### 11.6 Vocal melody workflow (2026-12-16)

Priority user case: short dry vocal melody takes (soft singing, humming, headset mic), one phrase at a time, up to 16 bars. Input may be a file loaded into the plugin or audio captured while the DAW plays; DAW count-in and transport timing stay authoritative. Output is one editable melody MIDI clip/track, drag-and-drop first, with file export as a fallback. Keep performed note timing by default; quantization must be a deliberate, undoable edit. Preserve note dynamics by default with a uniform-velocity option. Reuse the existing scale/key controls for optional pitch correction. Keep the fast voice path light enough to avoid the DAW freezes reported with TONIQ.

Current implementation milestone: dedicated Voice (fast) offline path, quiet-take gain recovery, piano-roll move/resize/pitch edit, explicit quantize + undo, dynamics preserve/flatten control, detected-key apply action, and timing-preserving MIDI export. Accuracy claims are blocked on usable ground truth: the vocal WAV in `Tests/PolyCorpus2/audio/` has a MIDI reference symlink whose Desktop target is absent. Restore a local reference MIDI and add several soft headset takes with different ranges and phrase lengths before tuning thresholds further.

Follow-up expression milestone: capture a continuous pitch curve alongside note events; export it as MIDI pitch-bend data; add preserve/reduce/flatten expression choices; and make note-on/off cleanup independently adjustable. The current note-only imported-audio representation cannot preserve a sung vibrato curve, so do not imply that it does.

### 11.7 User feedback and integrated transcription workflow (2026-12-16)

The vocal path is fast and already produces useful notes. The user's observed gaps are guitar-mode latency, MIDI timing that does not follow the DAW tempo, unclear control names, limited piano-roll space/keyboard, unreliable stem access and a non-working new drag button (retain the existing working drag behavior), missing triplet/strength quantize choices, and the sense that transcription is separate from the live plugin. Prioritize short vocal melodies, then guitar and polyphonic mixes. Keep one shared offline-engine selector on the Play and Transcribe screens, send imported audio to Transcribe automatically, and make the piano roll the central place to review/edit MIDI. Planned follow-up includes pitch-bend/vibrato controls and extraction of bass, topline, or chord MIDI from polyphonic results. Guitar and Demucs runtimes still need profiling against the local corpus before optimization claims.

Version 2.4 implementation: imported MIDI adopts the most recently reported DAW tempo; quantize supports eighth/sixteenth/thirty-second straight and triplet grids with 25–100% strength; the roll has a labeled keyboard and uses more vertical space; engine choice is mirrored on Play; audio transcription navigates to its own screen; stem files are selectable from the stem action. Bass/topline/chord extraction and note-to-chord editing remain follow-up work because the current result model flattens each detected event to one pitch.

Version 2.4.1 UI and MIDI follow-up: reorganized the transcription controls into compact workflow rows so the note editor gets more room at common plugin sizes; tooltips now explain engine tradeoffs and stem behavior. Editing the visible lead pitch, timing, or velocity now preserves any additional pitches already grouped into that detected event when exporting MIDI. Independent voice selection and bass/topline/chord extraction remain follow-up work.

### 11.5 Drum references

Drum notes live on MIDI channel 10 in the same NeuralNote exports. `01` has 76
(36/38/42/49), `02` has 56 (36/38/42), the rest have none. Drum evaluation uses the
same `calibration.tsv` timing, ±50 ms one-to-one onset matching, per-class and
micro P/R/F1, plus a class-agnostic onset score. Negative controls: `03` and `05`
(confirm `04`/`06` by listening before using them). Details and caveats:
`Documentation/Development/Drum-Transcription-Plan.md`.
