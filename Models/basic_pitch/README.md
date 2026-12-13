# Basic Pitch (Spotify) — ONNX model

Official Spotify **Basic Pitch** ICASSP-2022 model, used by Melodify's neural transcription engine.

| File | Source | Size | SHA-256 |
|---|---|---|---|
| `nmp.onnx` | `basic_pitch/saved_models/icassp_2022/nmp.onnx` from the official PyPI wheel `basic_pitch-0.4.0-py2.py3-none-any.whl` | 230,444 B | `2c3c1d144bfa61ad236e92e169c13535c880469a12a047d4e73451f2c059a0ec` |

- **License:** Apache-2.0 (see `LICENSE`, `NOTICE`). Copyright 2022 Spotify AB.
- **Upstream:** https://github.com/spotify/basic-pitch
- **Interface:** input `[batch, 43844, 1]` float32 mono audio at 22050 Hz (the graph computes
  its own log-CQT internally); outputs `StatefulPartitionedCall:1` = note posteriorgram and
  `:2` = onset posteriorgram, both `[batch, 172, 88]` (MIDI 21–108), plus `:0` = contour
  `[batch, 172, 264]`.

## Use

```
cmake -S . -B build-neural -DMELODIFY_NEURAL=ON
cmake --build build-neural --target melodify_cli

./build-neural/Source/Core/melodify_cli \
  --engine basic-pitch --model Models/basic_pitch/nmp.onnx song.wav
```

`--onset` (0.5), `--frame` (0.3), `--min-len` (0.10 s), and `--latency-ms` (76) tune the decode.

## Scoring

```
python3 Tests/PolyCorpus/eval.py \
  --cli build-neural/Source/Core/melodify_cli \
  --engine basic-pitch --model Models/basic_pitch/nmp.onnx --json-out neural.json
```
