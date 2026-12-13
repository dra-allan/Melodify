# YAMNet — ONNX audio-event classifier

Google **YAMNet** (MobileNetV1 on AudioSet, 521 classes). Used to **route** a clip to the right
mode (piano / guitar / generic) and as a confidence/ensemble signal.

| File | Source | Size | SHA-256 |
|---|---|---|---|
| `yamnet.onnx` | HF `audiomagic/yamnet-onnx` (waveform-in, dynamic length) | 16,093,355 B | `d3835ffbbd4a1bb3e777f0ca217b5007907f5171dd5d17c4236b95b2af8f908e` |
| `yamnet_class_map.csv` | YAMNet class map (AudioSet ontology) | 14,096 B | `cdf24d193e196d9e95912a2667051ae203e92a2ba09449218ccb40ef787c6df2` |

- **License:** Apache-2.0 (see `LICENSE`). Copyright 2022/2019 Google LLC. Class names: AudioSet
  ontology, CC BY 4.0.
- **Interface:** input `waveform` `float32[N]` mono @ 16 kHz, dynamic length ([-1,1]).
  Outputs per frame: `output_0` scores `[frames, 521]`, `output_1` embeddings `[frames, 1024]`,
  `output_2` log-mel patches. Framing: 0.96 s window, 0.48 s hop.
  `frames = 1 + ceil(max(0, N - 15360) / 7680)`.
- **Note:** YAMNet scores are not calibrated across classes — don't treat as probabilities.
