# Demucs (htdemucs) — ONNX stem separator

Meta **htdemucs** source-separation model, used to split a mix into drums / bass / vocals /
other before transcription so drum transients no longer pollute the pitched-note decoder.

| File | Source | Size | SHA-256 |
|---|---|---|---|
| `htdemucs.onnx` | HF `smank/htdemucs-onnx` @ `469b019bf7ac20e03dc68a8fa791323434862390` | 304,321,552 B | `d2b401f322558cd57d67a752ed7be3fa55178a0626011eda8ac7bb74e17280c0` |

- **License:** MIT (see `LICENSE`). Weights: Meta Platforms, Inc. (htdemucs). Conversion MIT.
- **Upstream:** https://github.com/facebookresearch/demucs · converter https://huggingface.co/smank/htdemucs-onnx
- **Interface (verified):** input `mix` `float32[1, 2, 343980]` — stereo, 44.1 kHz, a **7.8 s**
  segment (the graph reshapes to a fixed 343,980-sample segment internally, so feed exactly that
  length or a multiple). Output `sources` `float32[1, S, 2, 343980]`; for htdemucs `S = 4` in
  canonical order **drums, bass, other, vocals**.

## Use

Separate first, then run the pitched engines on the melodic stems (bass/vocals/other) and
per-cussion on the drums stem. Offline import only — CPU separation is slow.
