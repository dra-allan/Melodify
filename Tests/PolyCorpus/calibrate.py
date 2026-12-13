#!/usr/bin/env python3
"""Estimate per-file tempo and time offset between a NeuralNote MIDI reference
and its source audio, using the detector's own chroma as the audio-side signal.

The exported MIDI files carry no tempo meta event and are often shifted by an
arbitrary amount (DAW placement / model latency), so absolute tick times cannot
be compared to audio time directly. This script finds the scale (seconds per
MIDI beat) and offset that maximize chroma agreement, then writes
calibration.tsv for eval.py.
"""

import argparse
import collections
import math
import os
import struct
import subprocess
import sys
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
DEFAULT_CLI = os.path.join(ROOT, "build2", "Source", "Core", "melodify_cli")


def read_vlq(data, i):
    value = 0
    while True:
        byte = data[i]
        i += 1
        value = (value << 7) | (byte & 0x7F)
        if not byte & 0x80:
            return value, i


def read_notes_with_offsets(path):
    data = open(path, "rb").read()
    header_len = struct.unpack(">I", data[4:8])[0]
    _, track_count, division = struct.unpack(">HHH", data[8:14])
    i = 8 + header_len
    open_notes = collections.defaultdict(collections.deque)
    notes = []
    for _ in range(track_count):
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
                status = running
            running = status
            kind = status & 0xF0
            channel = status & 0x0F
            if kind in (0x80, 0x90):
                pitch = data[i]
                velocity = data[i + 1]
                i += 2
                key = (channel, pitch)
                if kind == 0x90 and velocity > 0:
                    open_notes[key].append(tick)
                elif open_notes[key]:
                    start = open_notes[key].popleft()
                    notes.append((start / division, tick / division, pitch, channel))
            elif kind in (0xC0, 0xD0):
                i += 1
            elif kind == 0xFF:
                i += 1
                meta_len, i = read_vlq(data, i)
                i += meta_len
            elif kind in (0xF0, 0xF7):
                n, i = read_vlq(data, i)
                i += n
            else:
                raise ValueError(f"{path}: unsupported status 0x{status:02x}")
        i = end
    for (channel, pitch), queue in open_notes.items():
        for start in queue:
            notes.append((start / division, start / division + 0.5, pitch, channel))
    return notes, division


def read_chroma(cli, wav):
    result = subprocess.run([cli, "--chroma", wav], capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(result.stderr)
    times, rows = [], []
    for line in result.stdout.splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        values = [float(x) for x in line.split(",")]
        times.append(values[0])
        rows.append(values[1:])
    return times, rows


def normalize(rows):
    out = []
    for row in rows:
        norm = math.sqrt(sum(x * x for x in row))
        out.append([x / norm for x in row] if norm > 1e-9 else [0.0] * 12)
        if norm <= 1e-9:
            out[-1] = None
    return out


def downsample(times, rows, factor):
    ds_times, ds_rows = [], []
    for i in range(0, len(times) - factor + 1, factor):
        block = rows[i:i + factor]
        ds_times.append(times[i + factor // 2])
        ds_rows.append([sum(r[k] for r in block) / factor for k in range(12)])
    return ds_times, ds_rows


def render_reference(notes, scale, offset, times, hop):
    frames = [[0.0] * 12 for _ in times]
    n = len(times)
    for start, end, pitch, _channel in notes:
        f0 = int(round((start * scale + offset) / hop))
        f1 = int(round((end * scale + offset) / hop))
        f0 = min(n - 1, max(0, f0))
        f1 = min(n - 1, max(f0, f1))
        pc = pitch % 12
        for f in range(f0, f1 + 1):
            frames[f][pc] += 1.0
    return normalize(frames)


def similarity(audio, ref):
    total = 0.0
    count = 0
    for a, r in zip(audio, ref):
        if a is None or r is None:
            continue
        total += sum(x * y for x, y in zip(a, r))
        count += 1
    return total / max(count, 1)


def coarse_search(audio, notes, times, scales, offsets, valid=None):
    hop = times[1] - times[0]
    best = (-1.0, None, None)
    for scale in scales:
        ref0 = render_reference(notes, scale, 0.0, times, hop)
        n = len(times)
        for offset in offsets:
            if valid is not None and not valid(scale, offset):
                continue
            shift = int(round(offset / hop))
            if shift >= 0:
                a = audio[shift:]
                r = ref0[:n - shift]
            else:
                a = audio[:n + shift]
                r = ref0[-shift:]
            score = similarity(a, r)
            if score > best[0]:
                best = (score, scale, offset)
    return best


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", default=os.path.join(HERE, "manifest.tsv"))
    parser.add_argument("--cli", default=DEFAULT_CLI)
    parser.add_argument("--out", default=os.path.join(HERE, "calibration.tsv"))
    parser.add_argument("--id", nargs="*", help="only these manifest ids")
    args = parser.parse_args()

    manifest_dir = os.path.dirname(os.path.abspath(args.manifest))
    rows = []
    with open(args.manifest) as handle:
        for line in handle:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            fields = line.split("\t")
            rows.append({"id": fields[0], "category": fields[1], "wav": fields[2],
                         "midi": fields[3], "bpm": float(fields[4]), "enabled": fields[5] == "1"})

    output = []
    for row in rows:
        if args.id and row["id"] not in args.id:
            continue
        wav = os.path.join(manifest_dir, "audio", row["wav"])
        midi = os.path.join(manifest_dir, "audio", row["midi"])
        if not os.path.isfile(wav) or not os.path.isfile(midi):
            print(f"{row['id']}: missing files, skipped")
            continue

        notes, _ = read_notes_with_offsets(midi)
        notes = [n for n in notes if n[3] != 9]
        with wave.open(wav, "rb") as handle:
            duration = handle.getnframes() / float(handle.getframerate())

        times, rows_chroma = read_chroma(args.cli, wav)
        hop = times[1] - times[0]
        audio = normalize(rows_chroma)

        times_ds, rows_ds = downsample(times, rows_chroma, 4)
        audio_ds = normalize(rows_ds)
        hop_ds = times_ds[1] - times_ds[0]

        if row["id"] == "01":
            scales = [0.40 + 0.01 * i for i in range(51)]
        else:
            base = 60.0 / row["bpm"]
            scales = [base * (0.94 + 0.005 * i) for i in range(25)]
        offsets = [-5.0 + 0.1 * i for i in range(101)]

        first_beat = min(n[0] for n in notes)
        last_beat = max(n[1] for n in notes)

        def valid(scale, offset):
            return (first_beat * scale + offset >= -0.05
                    and last_beat * scale + offset <= duration + 0.25)

        coarse = coarse_search(audio_ds, notes, times_ds, scales, offsets, valid)
        if coarse[1] is None:
            print(f"{row['id']}: no valid tempo/offset fit")
            continue

        fine_scales = [coarse[1] + 0.001 * i for i in range(-10, 11)]
        fine_offsets = [coarse[2] + 0.01 * i for i in range(-15, 16)]
        fine = coarse_search(audio, notes, times, fine_scales, fine_offsets, valid)

        score, scale, offset = fine
        bpm = 60.0 / scale
        score_at_zero = similarity(audio, render_reference(notes, scale, 0.0, times, hop))
        print(f"{row['id']:3} {row['category']:17} bpm {bpm:7.2f} offset {offset:+7.3f} "
              f"sim {score:.3f} (zero {score_at_zero:.3f})")
        output.append(f"{row['id']}\t{bpm:.4f}\t{offset:.4f}\t{score:.4f}\t{score_at_zero:.4f}")

    with open(args.out, "w") as handle:
        handle.write("# id\tbpm\toffset_sec\tsimilarity\tsimilarity_offset0\n")
        handle.write("\n".join(output) + "\n")
    print(f"wrote {args.out}")


if __name__ == "__main__":
    main()
