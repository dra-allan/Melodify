# Models

ONNX models used by Melodify's transcription engines. Binaries are fetched locally and are **not
committed** (see `.gitignore`); each folder's `README.md` records provenance, licence and average
interface. Each model keeps the licence of its weights — **all are cleared for commercial use**
(MIT / Apache-2.0 / CC BY 4.0) with attribution.

| Folder | Model | Role | Licence | Interface |
|---|---|---|---|---|
| `basic_pitch/` | Spotify Basic Pitch | generic AMT engine | Apache-2.0 | 22.05 kHz `[B,43844,1]` → note/onset/contour |
| `demucs/` | Meta htdemucs | stem separation (drums/bass/vocals/other) | MIT | 44.1 kHz waveform → 4 stems *(verify IO)* |
| `piano/` | ByteDance high-res piano | solo-piano engine | CC BY 4.0 | 16 kHz `[1,160000]` → 4×`[1,1001,88]` |
| `yamnet/` | Google YAMNet | mode routing / confidence | Apache-2.0 | 16 kHz `[N]` → `[frames,521]` + embeddings |
| `guitar/` | GAPS guitar CRNN (Riley) | guitar engine | MIT | CRNN, needs `.onnx` + `.onnx.data` *(verify IO)* |

## Re-fetch

```
python3 Tests/PolyCorpus/eval.py ...   # expects basic_pitch/nmp.onnx
```
Pinned download URLs and SHA-256 are in each subfolder's `README.md`.

## Excluded on licence grounds

- ADTOF drums ONNX (`thebluescreen/adtof-drums-onnx`) — **CC BY-NC-SA 4.0 (non-commercial)**.
  Drums come from the Demucs drum stem + the C++ `TransientDetector` instead.
