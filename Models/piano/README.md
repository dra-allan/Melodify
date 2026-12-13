# High-resolution Piano Transcription (ByteDance) — ONNX, note-only

ByteDance high-resolution piano transcription (Kong et al.), note sub-model only. Best-in-class
for **solo piano** — use as the piano mode's engine.

| File | Source | Size | SHA-256 |
|---|---|---|---|
| `piano-notes-v1.onnx` | HF `Clement11800/pianino-model` | 98,689,388 B | `9e33ffc0382fb023e0b1aac2abd0c3cb26a5d56fbcc246d7f2c0fc33c569f2ba` |

- **License:** CC BY 4.0 (see `LICENSE`). Original weights via Zenodo 4034264 (CC BY 4.0);
  code `bytedance/piano_transcription` / `piano_transcription_inference` (MIT/Apache-2.0).
- **Attribution:** "High-resolution Piano Transcription with Pedals by Regressing Onset and
  Offset Times", Qiuqiang Kong, Bochen Li, Xuchen Song, Yuan Wan, Yuxuan Wang, IEEE/ACM TASLP 2021.
  Modified: torch→ONNX (opset 17), pedal sub-network removed, fixed 10 s input.
- **Interface:** input `audio` `float32[1, 160000]` = 10 s mono @ 16 kHz.
  Outputs (each `float32[1,1001,88]`, 100 fps × 88 keys A0–C8):
  `reg_onset_output`, `reg_offset_output`, `frame_output`, `velocity_output`.
  Longer audio: 10 s windows, 50% overlap, keep each window's middle; decode with the original
  onset/offset peak-picking + sub-frame regression.
- **Caveat:** trained on MAESTRO (solo classical piano / Disklavier). Voices, other instruments,
  heavy reverb and phone recordings degrade accuracy.
