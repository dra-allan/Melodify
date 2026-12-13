# Polyphonic transcription corpus

Reference transcriptions generated with NeuralNote (medium) from the source
loops, then scored against Melodify's detectors. Audio and MIDI files are kept
out of git; drop them into `audio/` using the names in `manifest.tsv`.

**Decision (2026-12-12): the product is DSP-only.** MuScriptor and other learned
models are not used. NeuralNote is only the offline scoring teacher that produced
these references. See `Documentation/Development/Drum-Transcription-Plan.md`.

## Reference timing must be calibrated

The exported MIDI files contain no tempo meta event, so note timing is stored in
ticks at a 960 PPQ grid with no BPM. They are also shifted by an arbitrary
amount relative to the WAV (DAW placement, model latency), and that offset
differs per file. Neither the filename BPM nor a zero offset is reliable enough
for scoring.

`calibrate.py` estimates both from the audio, using the detector's 12-bin chroma:
it searches a tempo scale (seconds per MIDI beat) and time offset that maximize
chroma agreement, with hard constraints that the first and last reference notes
stay inside the audio. Results are written to `calibration.tsv`:

```
id  bpm     offset_sec
01  98.20   +3.730
02  154.97  +4.870
03  98.16   +1.040
04  92.10   +2.730
05  95.09   +2.450
06  100.00  +1.110
```

`eval.py` reads `calibration.tsv` automatically and falls back to
`manifest.tsv` when a file is missing. Regenerate after changing the corpus:

```sh
python3 Tests/PolyCorpus/calibrate.py
```

Reference channel 10 (MIDI channel 9, drums) is excluded from pitched scoring
by default; drums are scored separately in Phase I. `04b` is a bass-stem stress
case whose NeuralNote reference is unusable (one note) and is disabled in the
manifest.

Drum references: `01` has 76 channel-10 notes (36/38/42/49), `02` has 56
(36/38/42), the rest have none. `03`/`05` are negative controls; `06` has no drum
labels but may contain drums, so confirm by listening before using it as a
control.

## Run

```sh
cmake --build build2 --target melodify_cli -j 8
python3 Tests/PolyCorpus/eval.py --mode notes --voices 6 --min-sal 0.4
```

Options: `--tol 0.05` (onset tolerance seconds), `--pitch-tol 0` (semitones),
`--ghost 50` (passes through to the detector's ghost-cleanup control),
`--voices N` (detector voice cap, 1..8), `--min-sal F` (drop candidates below
this fraction of the strongest peak), `--min-note N`, `--max-note N`,
`--gate F` (fundamental gate vs frame max; defaults 36, 84, 0.16),
`--release N` (frames to hold a note after salience drops; default 5),
`--calibration PATH`, `--cli PATH`, `--json-out PATH`.

## Metrics

Note-level precision/recall/F1 over onsets: a prediction matches a reference
note when its onset is within `--tol` and its pitch is within `--pitch-tol`.
Matching is one-to-one. Both exact-pitch and +/-1 semitone F1 are printed.

`fid` is a reference-independent fidelity score: predicted note segments are
rendered into a chroma sequence and compared with the detector's chroma of the
audio (mean cosine similarity). It answers "does this transcription explain the
audio?" without trusting the reference's note selection.

## Baseline (2026-12-12, notes mode, voices 6, min-sal 0.4, ghost 50)

| id | category | refs | preds | F1 | F1 +/-1 | fid |
|----|----------|------|-------|----|---------|-----|
| 01 | guitar+drums | 219 | 851 | 11.4% | 12.5% | 0.795 |
| 02 | mixed-band | 60 | 323 | 11.0% | 12.0% | 0.814 |
| 03 | solo-guitar | 179 | 325 | 23.4% | 23.4% | 0.741 |
| 04 | guitar+bass | 345 | 428 | 20.7% | 21.5% | 0.662 |
| 05 | melody-loop | 30 | 72 | 9.8% | 9.8% | 0.747 |
| 06 | full-band | 185 | 357 | 25.5% | 27.7% | 0.805 |
| **micro** | | 918 | 2356 | **17.5%** | **18.5%** | |

The peak loop now honors the detector's note range, so C2 (36) and C6 (84) are
active. That adds real low/high content: mean fidelity rose from 0.748 to 0.761,
while F1 against the selective reference fell slightly (18.4% -> 17.5%). For the
"all audible content" objective, fidelity is the primary signal; F1 is a
regression check.

### What the numbers mean

The NeuralNote references are incomplete for mixed material. On the full mix
the detector's transcription explains the audio better than the reference does
(e.g. 01: fid 0.800 vs reference 0.746; 04: 0.638 vs 0.497), and most predicted
notes that miss the reference have fundamental energy in the audio. The
reference is still useful for solo guitar (03) and as a regression baseline, but
absolute F1 against it should not be read as transcription accuracy for
full-band loops. Use `fid` alongside F1.

Voice cap barely matters: 4 vs 6 voices gives 17.4% vs 17.5% F1 and mean
fidelity 0.755 vs 0.761, so the plugin's 4-voice path is not the current
bottleneck. Note-release hold (2-7 frames) changes mean fidelity by <0.001;
keep the default 5.

Known limits of the current handcrafted detector: 4 voices in the plugin (6 in
this eval), no instrument separation, mono summing, range C2-C6. Drums are not
gated out of the pitched path; corpus analysis says aggressive transient gating
would delete real guitar notes. `ThirdParty/muscriptor.cpp` is vendored but
**not used** (no-AI decision). Bass/low fundamentals remain weak; the wider range,
low-band pass, and six-harmonic weighting did not fix it.

A low-band pass (11 kHz downsample, notes 24-47) was tried for the bass in `04`.
It produced mistuned and late low notes (e.g. reference 25 -> predicted 27 at
+60 ms) and only 1 extra exact match, so it is not used. Clean bass handling needs
a subharmonic-aware pitch method or a learned model, not just a wider range.


## Drum transcription (Phase I, in progress)

`drum_eval.py` scores channel-10 onsets per GM class (+/-50 ms, one-to-one),
plus a class-agnostic onset score and false positives per second on negative
controls. The CLI path is `melodify_cli --drums`, using `TransientDetector`
onsets and low/mid/ZCR rules (kick 36, snare 38, hat 42; crash 49 later). Full
plan and caveats: `Documentation/Development/Drum-Transcription-Plan.md`.
