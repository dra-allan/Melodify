# GAPS Guitar CRNN (Riley et al.) — ONNX

Guitar transcription CRNN (GAPS), used as the guitar mode's engine.

| File | Source | Size | SHA-256 |
|---|---|---|---|
| `guitar_crnn.onnx` (graph) | HF `baroned/musicnote-ondevice-models` | 980,468 B | `8c3d54228e834e7ee72ea04c43babb106cc0bd9f1ca7315a1e6c46b67d43ae14` |
| `guitar_crnn.onnx.data` (weights) | same repo | 98,705,408 B | `a9eb1e2b466230102b1ada67ea7b13da5644d4aec213475899ecc9deac8ce484` |

- **License:** MIT (see `LICENSE`). Weights from `xavriley/midi-transcription-models`
  (`guitar-gaps-paper-version-12200_iterations.pth`), Riley et al., arXiv:2402.15258.
  Exported to ONNX (opset 18), outputs as positional tensors.
- **IMPORTANT:** the graph stores weights in the external `.data` sidecar — **both files must sit
  in this folder together** or `onnxruntime` will fail to load.
- **Interface (verified):** input `waveform` `float32[batch, 160000]` — mono 16 kHz, 10 s.
  Outputs 4 heads `[1, 1001, 88]` (`reg_onset_output`, `reg_offset_output`, `frame_output`,
  `velocity_output`) at 100 fps. **Same contract as the piano model** — one engine serves both.
- **Caveat:** trained on GuitarSet/GAPS; solo-guitar oriented, reverb/phone audio degrades accuracy.
