#!/usr/bin/env python3
"""Score Melodify's polyphonic detector against NeuralNote MIDI references."""

import argparse
import math
import os
import struct
import subprocess
import sys
import wave
from dataclasses import dataclass

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
DEFAULT_CLI = os.path.join(ROOT, "build2", "Source", "Core", "melodify_cli")
DEFAULT_MODEL = os.path.join(ROOT, "Models", "basic_pitch", "nmp.onnx")


@dataclass
class Note:
    onset: float
    pitch: int
    channel: int = 0


def read_vlq(data, i):
    value = 0
    while True:
        byte = data[i]
        i += 1
        value = (value << 7) | (byte & 0x7F)
        if not byte & 0x80:
            return value, i


def read_midi(path):
    data = open(path, "rb").read()
    if data[:4] != b"MThd":
        raise ValueError(f"{path}: not a MIDI file")
    header_len = struct.unpack(">I", data[4:8])[0]
    _, track_count, division = struct.unpack(">HHH", data[8:14])
    if division & 0x8000:
        raise ValueError(f"{path}: SMPTE timing is not supported")

    notes = []
    i = 8 + header_len
    for _ in range(track_count):
        if data[i:i + 4] != b"MTrk":
            raise ValueError(f"{path}: missing MTrk chunk at {i}")
        length = struct.unpack(">I", data[i + 4:i + 8])[0]
        i += 8
        end = i + length
        tick = 0
        running = None
        while i < end:
            delta, i = read_vlq(data, i)
            tick += delta
            status = data[i]
            if status & 0x80:
                i += 1
            else:
                if running is None:
                    raise ValueError(f"{path}: running status without status byte")
                status = running
            running = status
            kind = status & 0xF0
            channel = status & 0x0F

            if kind in (0x80, 0x90):
                pitch = data[i]
                velocity = data[i + 1]
                i += 2
                if kind == 0x90 and velocity > 0:
                    notes.append(Note(tick / division, pitch, channel))
            elif kind in (0xC0, 0xD0):
                i += 1
            elif kind == 0xFF:
                meta_type = data[i]
                i += 1
                meta_len, i = read_vlq(data, i)
                i += meta_len
            elif kind in (0xF0, 0xF7):
                length2, i = read_vlq(data, i)
                i += length2
            else:
                raise ValueError(f"{path}: unsupported status 0x{status:02x}")
        i = end
    return notes


def read_pred(path):
    notes = []
    with open(path, "r") as handle:
        for line in handle:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            start, _end, pitch, _velocity = line.split(",")
            notes.append(Note(float(start), int(pitch)))
    return notes


def run_detector(cli, wav, ghost, mode, voices=0, min_sal=None, min_note=None, max_note=None, gate=None, release=None,
                 engine=None, model=None, neural_args=None, voice_args=None):
    if engine == "voice":
        command = [cli, "--voice", *(voice_args or []), wav]
    elif engine:
        command = [cli, "--engine", engine, "--model", model, *(neural_args or []), wav]
    else:
        flag = "--poly-notes" if mode == "notes" else "--poly"
        command = [cli, flag, "--ghost", f"{ghost:g}"]
        if voices:
            command += ["--voices", str(voices)]
        if min_sal is not None:
            command += ["--min-sal", f"{min_sal:g}"]
        if min_note is not None:
            command += ["--min-note", str(min_note)]
        if max_note is not None:
            command += ["--max-note", str(max_note)]
        if gate is not None:
            command += ["--gate", f"{gate:g}"]
        if release is not None:
            command += ["--release", str(release)]
        command.append(wav)
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(f"{cli} failed on {wav}:\n{result.stderr}")
    notes, segments = [], []
    for line in result.stdout.splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        start, end, pitch, _velocity = line.split(",")
        notes.append(Note(float(start), int(pitch)))
        segments.append((float(start), float(end), int(pitch)))
    return notes, segments


def load_chroma(cli, wav):
    result = subprocess.run([cli, "--chroma", wav], capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(f"{cli} --chroma failed on {wav}:\n{result.stderr}")
    times, rows = [], []
    for line in result.stdout.splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        values = [float(x) for x in line.split(",")]
        times.append(values[0])
        rows.append(values[1:])
    return times, rows


def normalize_rows(rows):
    out = []
    for row in rows:
        norm = math.sqrt(sum(x * x for x in row))
        out.append([x / norm for x in row] if norm > 1e-9 else None)
    return out


def render_segments(segments, times, hop):
    frames = [[0.0] * 12 for _ in times]
    count = len(times)
    for start, end, pitch in segments:
        first = max(0, min(count - 1, int(round(start / hop))))
        last = max(0, min(count - 1, int(round(end / hop))))
        for frame in range(first, last + 1):
            frames[frame][pitch % 12] = 1.0
    return normalize_rows(frames)


def chroma_similarity(a, b):
    total = 0.0
    count = 0
    for x, y in zip(a, b):
        if x is None or y is None:
            continue
        total += sum(p * q for p, q in zip(x, y))
        count += 1
    return total / max(count, 1)


def count_matches(refs, preds, tolerance, pitch_tolerance):
    candidates = []
    for i, ref in enumerate(refs):
        for j, pred in enumerate(preds):
            dt = abs(ref.onset - pred.onset)
            dp = abs(ref.pitch - pred.pitch)
            if dt <= tolerance and dp <= pitch_tolerance:
                candidates.append((dt + 0.002 * dp, i, j))
    candidates.sort()
    used_ref = set()
    used_pred = set()
    for _cost, i, j in candidates:
        if i in used_ref or j in used_pred:
            continue
        used_ref.add(i)
        used_pred.add(j)
    return len(used_ref)


def audio_duration(path):
    with wave.open(path, "rb") as handle:
        return handle.getnframes() / float(handle.getframerate())


def load_calibration(path):
    calibration = {}
    if not os.path.isfile(path):
        return calibration
    with open(path) as handle:
        for line in handle:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            fields = line.split("\t")
            calibration[fields[0]] = {"bpm": float(fields[1]), "offset": float(fields[2])}
    return calibration


def load_manifest(path):
    rows = []
    with open(path) as handle:
        for line in handle:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            fields = line.split("\t")
            if len(fields) < 6:
                raise ValueError(f"bad manifest row: {line}")
            rows.append({
                "id": fields[0],
                "category": fields[1],
                "wav": fields[2],
                "midi": fields[3],
                "bpm": float(fields[4]),
                "enabled": fields[5] == "1",
            })
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", default=os.path.join(HERE, "manifest.tsv"))
    parser.add_argument("--calibration", default=os.path.join(HERE, "calibration.tsv"))
    parser.add_argument("--cli", default=DEFAULT_CLI)
    parser.add_argument("--tol", type=float, default=0.05, help="onset tolerance in seconds")
    parser.add_argument("--pitch-tol", type=int, default=0, help="pitch tolerance in semitones")
    parser.add_argument("--ghost", type=float, default=50.0, help="ghost cleanup percent")
    parser.add_argument("--voices", type=int, default=0, help="detector voice cap (0 = default)")
    parser.add_argument("--min-sal", type=float, default=None,
                        help="minimum salience relative to strongest peak (default: detector default 0.4)")
    parser.add_argument("--min-note", type=int, default=None, help="lowest MIDI note (default: detector default 36)")
    parser.add_argument("--max-note", type=int, default=None, help="highest MIDI note (default: detector default 84)")
    parser.add_argument("--gate", type=float, default=None,
                        help="fundamental gate vs frame max (default: detector default 0.16)")
    parser.add_argument("--release", type=int, default=None,
                        help="frames to hold a note after salience drops (default: detector default 5)")
    parser.add_argument("--mode", choices=["notes", "chords"], default="notes",
                        help="emit per-pitch note segments or chord changes")
    parser.add_argument("--engine", default=None,
                        help="neural engine name (e.g. basic-pitch); requires --model")
    parser.add_argument("--model", default=None, help="path to the neural engine model (.onnx)")
    parser.add_argument("--exclude-drums", action="store_true", default=True)
    parser.add_argument("--include-drums", dest="exclude_drums", action="store_false")
    parser.add_argument("--json-out", default=None)
    parser.add_argument("--onset", type=float, default=None, help="neural onset threshold")
    parser.add_argument("--frame", type=float, default=None, help="neural frame threshold")
    parser.add_argument("--min-len", type=float, default=None, help="neural min note length (s)")
    parser.add_argument("--latency-ms", type=float, default=None, help="neural latency (ms)")
    parser.add_argument("--onset-strength", type=float, default=None, help="neural min onset strength")
    parser.add_argument("--voice-min-freq", type=float, default=None)
    parser.add_argument("--voice-max-freq", type=float, default=None)
    parser.add_argument("--voice-conf", type=float, default=None)
    parser.add_argument("--voice-yin", type=float, default=None)
    parser.add_argument("--voice-note-on", type=float, default=None)
    parser.add_argument("--voice-note-off", type=float, default=None)
    parser.add_argument("--voice-min-dur", type=float, default=None)
    parser.add_argument("--voice-smooth", type=float, default=None)
    args = parser.parse_args()

    neural_args = []
    for opt, val in (("--onset", args.onset), ("--frame", args.frame),
                     ("--min-len", args.min_len), ("--latency-ms", args.latency_ms),
                     ("--onset-strength", args.onset_strength)):
        if val is not None:
            neural_args += [opt, f"{val:g}"]
    voice_args = []
    for opt, val in (("--voice-min-freq", args.voice_min_freq), ("--voice-max-freq", args.voice_max_freq),
                     ("--voice-conf", args.voice_conf), ("--voice-yin", args.voice_yin),
                     ("--voice-note-on", args.voice_note_on), ("--voice-note-off", args.voice_note_off),
                     ("--voice-min-dur", args.voice_min_dur), ("--voice-smooth", args.voice_smooth)):
        if val is not None:
            voice_args += [opt, f"{val:g}"]

    if not os.path.isfile(args.cli):
        sys.exit(f"detector not found: {args.cli}\nbuild it with: cmake --build build2 --target melodify_cli -j 8")
    if args.engine and args.engine != "voice" and not args.model:
        args.model = DEFAULT_MODEL
    if args.engine and args.engine != "voice" and not args.model:
        sys.exit("--engine requires --model <path.onnx>")
    if args.engine and args.engine != "voice" and not os.path.isfile(args.model):
        sys.exit(f"model not found: {args.model}")

    manifest_dir = os.path.dirname(os.path.abspath(args.manifest))
    rows = load_manifest(args.manifest)
    calibration = load_calibration(args.calibration)

    print(f"onset tolerance +/-{args.tol * 1000:.0f} ms, pitch tolerance +/-{args.pitch_tol} semitone(s)")
    print(f"{'id':3} {'category':17} {'bpm':>7} {'off':>6} {'ref':>5} {'pred':>5} {'TP':>5} {'FP':>5} {'FN':>5} "
          f"{'P':>6} {'R':>6} {'F1':>6} {'F1+/-1':>7} {'fid':>6} {'refend':>7} {'audio':>7}")

    results = []
    totals = {"tp": 0, "fp": 0, "fn": 0, "tp1": 0, "fp1": 0, "fn1": 0}
    category_f1 = {}

    for row in rows:
        wav = os.path.join(manifest_dir, "audio", row["wav"])
        midi = os.path.join(manifest_dir, "audio", row["midi"])
        if not os.path.isfile(wav) or not os.path.isfile(midi):
            print(f"{row['id']:3} MISSING {wav}")
            continue

        refs = read_midi(midi)
        if args.exclude_drums:
            refs = [n for n in refs if n.channel != 9]

        cal = calibration.get(row["id"], {})
        bpm = cal.get("bpm", row["bpm"])
        offset = cal.get("offset", 0.0)
        ticks_per_second = 60.0 / bpm
        for note in refs:
            note.onset = note.onset * ticks_per_second + offset

        preds, segments = run_detector(args.cli, wav, args.ghost, args.mode, args.voices,
                                       args.min_sal, args.min_note, args.max_note, args.gate, args.release,
                                       engine=args.engine, model=args.model,
                                       neural_args=neural_args, voice_args=voice_args)
        chroma_times, chroma_rows = load_chroma(args.cli, wav)
        chroma_hop = chroma_times[1] - chroma_times[0]
        fidelity = chroma_similarity(normalize_rows(chroma_rows),
                                     render_segments(segments, chroma_times, chroma_hop))
        duration = audio_duration(wav)

        tp = count_matches(refs, preds, args.tol, args.pitch_tol)
        tp1 = count_matches(refs, preds, args.tol, args.pitch_tol + 1)
        ref_count = len(refs)
        pred_count = len(preds)
        fp = pred_count - tp
        fn = ref_count - tp
        fp1 = pred_count - tp1
        fn1 = ref_count - tp1

        precision = tp / pred_count if pred_count else 0.0
        recall = tp / ref_count if ref_count else 0.0
        f1 = 2 * precision * recall / (precision + recall) if precision + recall else 0.0
        precision1 = tp1 / pred_count if pred_count else 0.0
        recall1 = tp1 / ref_count if ref_count else 0.0
        f11 = 2 * precision1 * recall1 / (precision1 + recall1) if precision1 + recall1 else 0.0
        last_ref = max((n.onset for n in refs), default=0.0)

        result = {
            "id": row["id"],
            "category": row["category"],
            "enabled": row["enabled"],
            "bpm": bpm,
            "offset": offset,
            "refs": ref_count,
            "preds": pred_count,
            "tp": tp, "fp": fp, "fn": fn,
            "precision": precision, "recall": recall, "f1": f1,
            "f1_semitone": f11,
            "last_ref": last_ref,
            "audio": duration,
            "fid": fidelity,
        }
        results.append(result)

        print(f"{row['id']:3} {row['category']:17} {bpm:7.2f} {offset:+6.2f} {ref_count:5d} {pred_count:5d} "
              f"{tp:5d} {fp:5d} {fn:5d} {precision:6.1%} {recall:6.1%} {f1:6.1%} {f11:7.1%} "
              f"{fidelity:6.3f} {last_ref:7.1f} {duration:7.1f}")

        if refs and (min(n.onset for n in refs) < -0.05 or last_ref > duration + 0.25):
            print(f"    warning: calibrated reference extends outside audio "
                  f"({min(n.onset for n in refs):.2f}..{last_ref:.2f}s)")

        if row["enabled"]:
            totals["tp"] += tp
            totals["fp"] += fp
            totals["fn"] += fn
            totals["tp1"] += tp1
            totals["fp1"] += fp1
            totals["fn1"] += fn1
            category_f1.setdefault(row["category"], []).append(f1)

    tp, fp, fn = totals["tp"], totals["fp"], totals["fn"]
    precision = tp / (tp + fp) if tp + fp else 0.0
    recall = tp / (tp + fn) if tp + fn else 0.0
    f1 = 2 * precision * recall / (precision + recall) if precision + recall else 0.0
    tp1, fp1, fn1 = totals["tp1"], totals["fp1"], totals["fn1"]
    precision1 = tp1 / (tp1 + fp1) if tp1 + fp1 else 0.0
    recall1 = tp1 / (tp1 + fn1) if tp1 + fn1 else 0.0
    f11 = 2 * precision1 * recall1 / (precision1 + recall1) if precision1 + recall1 else 0.0

    print()
    print(f"micro exact : TP {tp} FP {fp} FN {fn}  P {precision:.1%}  R {recall:.1%}  F1 {f1:.1%}")
    print(f"micro +/-1  : TP {tp1} FP {fp1} FN {fn1}  P {precision1:.1%}  R {recall1:.1%}  F1 {f11:.1%}")
    print("macro F1 by category:")
    for category, values in sorted(category_f1.items()):
        print(f"  {category:17} {sum(values) / len(values):.1%}  ({len(values)} file(s))")

    if args.json_out:
        import json
        with open(args.json_out, "w") as handle:
            json.dump({"settings": vars(args), "files": results,
                       "micro": {"precision": precision, "recall": recall, "f1": f1,
                                 "precision_semitone": precision1, "recall_semitone": recall1,
                                 "f1_semitone": f11}}, handle, indent=2)
        print(f"wrote {args.json_out}")


if __name__ == "__main__":
    main()
