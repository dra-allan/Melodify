# Drum Transcription Plan (Phase I)

Status: **active**. Preceded by the pitched-path work in Phase H.
Decision: **DSP-only** — no MuScriptor, no learned model, no AI in the product.
NeuralNote remains only the offline scoring reference that produced the drum labels.

## 1. Goal and scope

Transcribe the percussion in a loop to a separate **GM drum track (MIDI channel 10)**,
so a loop can produce pitched MIDI + drums. Keep the pitched detector untouched:
no drum notes in the pitched channel, and no drum gating that deletes guitar notes.

In scope:
- Offline/CLI first, then offline plugin export.
- Classes present in the corpus: **kick (36), snare (38), closed hat (42), crash (49)**.
- GM defaults for the other `TransientDetector` slots remain available
  (open hat 46, clap 39, rim 37, tom 45), but the corpus cannot score them yet.

Out of scope for the first pass:
- Live drum transcription on the audio thread.
- Velocity dynamics beyond a coarse RMS mapping.
- Drum *separation* from the pitched signal (no stems; the same mono mix is used).
- Learned models of any kind.

## 2. Reference data (already present)

`Tests/PolyCorpus/audio/*.mid` is the NeuralNote medium export. Drum notes are on
MIDI channel 10 (0-based channel 9):

| File | Drum notes | Pitches |
|------|-----------:|---------|
| `01_guitar_drums_98` | 76 | 36 kick, 38 snare, 42 hat, 49 crash |
| `02_guitar_keys_bass_drums_155` | 56 | 36, 38, 42 |
| `03`, `04`, `05`, `06`, `04b` | 0 | no channel-10 notes |

Caveats:
- The drum labels are NeuralNote's output, so they can be sparse or selective,
  like the pitched references. Treat absolute recall with the same caution.
- `06 full-band` has **no** channel-10 reference. That does **not** prove it has
  no drums; do not use it as a negative control without listening.
- Negative controls for false positives: `03 solo-guitar` and `05 melody-loop`
  (and `04 guitar+bass` if it is confirmed drum-free).
- Drum reference onsets use the same per-file BPM/offset calibration as the
  pitched references (`calibration.tsv`). `read_midi` stores note-ons only, so the
  first pass scores onsets, not durations.

## 3. Evaluation

New harness: `Tests/PolyCorpus/drum_eval.py`.

Metrics:
- **Per-class P/R/F1**: one-to-one onset matching, ±50 ms, same GM note.
- **Micro P/R/F1** across all classes.
- **Class-agnostic onset F1**: any drum class vs any reference drum onset, to
  separate timing errors from classification errors.
- **False positives per second** on the negative-control files.
- Per-file and pooled totals. Report the reference count next to the prediction
  count so sparse references are visible.

Matching is greedy and one-to-one, same as the pitched eval. A predicted kick and
hat at the same onset can both match their respective reference notes.

## 4. Algorithm plan (non-AI)

### 4.1 Onset detection

Start with the existing `TransientDetector` (`Source/Core/Percussion/`):
- RMS rise vs a slow envelope, 85 ms refractory, sensitivity parameter.
- It returns one `TriggerFeature` per onset: `lowRatio` (<300 Hz), `midRatio`
  (300–2000 Hz), and `zcr` (high-frequency/noise indicator).
- Its 8 slots are default GM notes; the centroids are only populated by training,
  so the drum path will **classify from the feature directly**, not from slots.

If the 85 ms refractory or time-domain RMS misses fast hats or merges kick+hat,
add a small **spectral-flux** onset detector over the existing FFT window
(positive magnitude difference, adaptive median threshold). Keep it DSP-only.

### 4.2 Multi-class classification

One transient can contain more than one drum (kick + hat is common). Emit up to
three classes from the same feature instead of a single nearest slot:

- **Kick 36**: high `lowRatio`, low `zcr`.
- **Snare 38**: high `midRatio`, medium/high `zcr`, low/mid `lowRatio`.
- **Hat 42 / crash 49**: high `zcr`, low `lowRatio`; distinguish by decay/energy
  if needed (crash is longer and louder). Without a reliable feature, emit 42
  for high-ZCR hits and leave 49 for a later pass.
- Suppress a second hit inside a class-specific cooldown (e.g. 40–60 ms) to avoid
  double triggers.

Initial thresholds are guesses. Calibrate them by a **grid search on the two
labeled files** (01, 02), maximizing per-class F1 with a penalty for negative-control
false positives. This is rule/threshold calibration, not model training.

### 4.3 Output

CLI mode `--drums` writes the same CSV shape as `--poly-notes`:

```
start_sec,end_sec,note,velocity
```

with GM drum notes and short durations (e.g. 40–80 ms). The plugin later maps
these to MIDI channel 10 in the offline import path.

## 5. Acceptance targets (first pass)

- Kick F1 ≥ 0.70, snare F1 ≥ 0.65, hat F1 ≥ 0.55 on 01+02.
- Class-agnostic onset F1 ≥ 0.75.
- Negative controls: < 0.5 false drum notes per second.
- Runtime: at least real-time on the same machine (the DSP path should be far
  faster than that).

These are starting points; revise once the harness shows real numbers.

## 6. Risks / open questions

- **Sparse references:** NeuralNote may omit ghost notes, so recall can look worse
  than the audio warrants.
- **Class confusion:** kick vs low tom, snare vs clap/rim, hat vs crash. The corpus
  cannot score toms/clap/rim.
- **Simultaneous drums:** one transient, several classes; the one-slot
  `TransientDetector` API must be bypassed in favor of feature rules.
- **Mix masking:** bass and guitar can dominate the low band and confuse kick.
- **Negative controls:** `06` has no drum labels but may contain drums; confirm by
  listening before using it as a control.
- **No AI:** do not add MuScriptor or any learned classifier to solve these; use
  better DSP features and explicit rules.

## 7. Next steps

1. Add `drum_eval.py` and confirm it scores a perfect reference as 100%.
2. Add `melodify_cli --drums` using `TransientDetector` features and provisional
   rules; print per-class counts.
3. Run the eval, inspect per-class confusion, and grid-search thresholds.
4. If onsets are the bottleneck, add spectral-flux onset detection.
5. Only after the CLI is credible, wire the same DSP path into the offline plugin
   export on channel 10.
