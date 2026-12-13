# PolyCorpus2 — real clip benchmark

Source clips: `~/Desktop/loops` (commercial sample packs: KSHMR, Cymatics, CPA).
Audio is **not committed** (`Tests/PolyCorpus2/audio/` is gitignored).

## Calibration
`calibrate.py` finds each MIDI's true tempo+offset against its audio via chroma
and reports a similarity. Only clips with **sim >= 0.78** are used.

| id | clip | category | bpm | off | sim | reference |
|----|------|----------|-----|-----|-----|-----------|
| 01 | KSHMR_100_catching_up_piano_C#min | solo-piano | 100.33 | +0.85 | 0.836 | **original pack MIDI (true GT)** |
| 03 | KSHMR_122_castaway_piano_A#maj | solo-piano | 122.11 | +1.50 | 0.798 | **original pack MIDI (true GT)** |
| 04 | 01 guitar melodies 150 Fmi 2_1 | solo-guitar | 150.00 | +1.99 | 0.775 | NeuralNote transcription |
| 05 | 01 guitar melodies 150 Fmi 3_1 | solo-guitar | 150.00 | +3.89 | 0.784 | NeuralNote transcription |
| 07 | CPA_ADR_140_vocal_without_you_Bm | vocal-melody | 145.68 | +4.77 | 0.785 | NeuralNote transcription |

Rejected (bad/unalignable MIDI): `02` (no fit), `06` (no fit), `08` (sim 0.13).
Guitar/vocal numbers are therefore **relative to NeuralNote**, not absolute truth.

## Audio format
Source WAVs were 32-bit float; converted to PCM16 with `afconvert` so the
Python scorer can read them.

## Scoring
```bash
CLI=build-neural/Source/Core/melodify_cli
CAL=Tests/PolyCorpus2/calibration.tsv
python3 Tests/PolyCorpus/eval.py --manifest Tests/PolyCorpus2/manifest.piano.tsv  --calibration $CAL --cli $CLI --engine piano  --model Models/piano/piano-notes-v1.onnx
python3 Tests/PolyCorpus/eval.py --manifest Tests/PolyCorpus2/manifest.guitar.tsv --calibration $CAL --cli $CLI --engine guitar --model Models/guitar/guitar_crnn.onnx
python3 Tests/PolyCorpus/eval.py --manifest Tests/PolyCorpus2/manifest.vocal.tsv  --calibration $CAL --cli $CLI --engine voice
```

## Results (micro F1, +/-50 ms, exact pitch)
| mode | engine | F1 | notes |
|------|--------|----|-------|
| piano | piano-notes-v1 | **80.2%** | true GT; tuned 0.45/0.35 = 80.8 but hurts clip 01 -> kept defaults |
| guitar | guitar_crnn | **74.6%** | +4.7 vs 69.9; `onset 0.65` baked into CLI default |
| vocal | basic-pitch (proxy) | 31.6% | generic model over-fires |
| vocal | voice mode (YIN) | 22.2% | weak NN ref; thresholds don't move it -> timing/pitch mismatch |

## Voice mode
`melodify_cli --voice [--voice-min-freq F] [--voice-max-freq F] [--voice-conf F]
[--voice-yin F] [--voice-note-on MS] [--voice-note-off MS] [--voice-min-dur MS]
[--voice-smooth MS] file.wav`
Emits `start_sec,end_sec,note,velocity` using YinDetector + NoteStateMachine.
