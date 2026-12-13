#!/usr/bin/env python3
"""Score Melodify's drum detector against NeuralNote channel-10 references."""

import argparse
import json
import os
import subprocess
import sys

from eval import (DEFAULT_CLI, Note, audio_duration, load_calibration,
                  load_manifest, read_midi)

HERE = os.path.dirname(os.path.abspath(__file__))

GM_NAMES = {
    36: "kick", 37: "rim", 38: "snare", 39: "clap", 40: "snare2",
    42: "hat", 45: "tom", 46: "openhat", 49: "crash",
}


def run_drums(cli, wav, args):
    command = [cli, "--drums",
               "--drum-sens", f"{args.drum_sens:g}",
               "--drum-refractory", f"{args.drum_refractory:g}",
               "--kick-low", f"{args.kick_low:g}",
               "--kick-zcr", f"{args.kick_zcr:g}",
               "--snare-mid", f"{args.snare_mid:g}",
               "--snare-low", f"{args.snare_low:g}",
               "--snare-zcr", f"{args.snare_zcr:g}",
               "--hat-zcr", f"{args.hat_zcr:g}",
               "--hat-low", f"{args.hat_low:g}",
               wav]
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(f"{cli} failed on {wav}:\n{result.stderr}")
    notes = []
    for line in result.stdout.splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        start, _end, pitch, _velocity = line.split(",")
        notes.append(Note(float(start), int(pitch)))
    return notes


def match(refs, preds, tolerance, by_pitch=True):
    candidates = []
    for i, ref in enumerate(refs):
        for j, pred in enumerate(preds):
            dt = abs(ref.onset - pred.onset)
            if dt <= tolerance and (not by_pitch or ref.pitch == pred.pitch):
                candidates.append((dt, i, j))
    candidates.sort()
    used_ref, used_pred = set(), set()
    for _dt, i, j in candidates:
        if i in used_ref or j in used_pred:
            continue
        used_ref.add(i)
        used_pred.add(j)
    return used_ref, used_pred


def prf(tp, fp, fn):
    precision = tp / (tp + fp) if tp + fp else 0.0
    recall = tp / (tp + fn) if tp + fn else 0.0
    f1 = 2 * precision * recall / (precision + recall) if precision + recall else 0.0
    return precision, recall, f1


def score(refs, preds, tolerance):
    used_ref, used_pred = match(refs, preds, tolerance, by_pitch=True)
    tp = len(used_ref)
    return tp, len(preds) - tp, len(refs) - tp


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", default=os.path.join(HERE, "manifest.tsv"))
    parser.add_argument("--calibration", default=os.path.join(HERE, "calibration.tsv"))
    parser.add_argument("--cli", default=DEFAULT_CLI)
    parser.add_argument("--tol", type=float, default=0.05, help="onset tolerance in seconds")
    parser.add_argument("--negative", default="03,05",
                        help="comma-separated file ids used as negative controls")
    parser.add_argument("--drum-sens", type=float, default=0.6)
    parser.add_argument("--drum-refractory", type=float, default=85.0)
    parser.add_argument("--kick-low", type=float, default=0.45)
    parser.add_argument("--kick-zcr", type=float, default=0.35)
    parser.add_argument("--snare-mid", type=float, default=0.45)
    parser.add_argument("--snare-low", type=float, default=0.60)
    parser.add_argument("--snare-zcr", type=float, default=0.30)
    parser.add_argument("--hat-zcr", type=float, default=0.45)
    parser.add_argument("--hat-low", type=float, default=0.40)
    parser.add_argument("--self-test", action="store_true",
                        help="score the references against themselves (harness sanity check)")
    parser.add_argument("--json-out", default=None)
    args = parser.parse_args()

    if not args.self_test and not os.path.isfile(args.cli):
        sys.exit(f"detector not found: {args.cli}\nbuild it with: cmake --build build2 --target melodify_cli -j 8")

    manifest_dir = os.path.dirname(os.path.abspath(args.manifest))
    rows = load_manifest(args.manifest)
    calibration = load_calibration(args.calibration)
    negative = {item.strip() for item in args.negative.split(",") if item.strip()}

    print(f"onset tolerance +/-{args.tol * 1000:.0f} ms; "
          f"negative controls: {', '.join(sorted(negative)) or 'none'}")
    print(f"{'id':3} {'class':8} {'ref':>4} {'pred':>5} {'TP':>4} {'FP':>4} {'FN':>4} "
          f"{'P':>6} {'R':>6} {'F1':>6}")

    totals = {"tp": 0, "fp": 0, "fn": 0}
    any_totals = {"tp": 0, "fp": 0, "fn": 0}
    class_totals = {}
    files = []
    neg_files = []
    positive_ids = set()

    for row in rows:
        if not row["enabled"]:
            continue
        wav = os.path.join(manifest_dir, "audio", row["wav"])
        midi = os.path.join(manifest_dir, "audio", row["midi"])
        if not os.path.isfile(wav) or not os.path.isfile(midi):
            print(f"{row['id']:3} MISSING {wav}")
            continue

        refs = [note for note in read_midi(midi) if note.channel == 9]
        cal = calibration.get(row["id"], {})
        bpm = cal.get("bpm", row["bpm"])
        offset = cal.get("offset", 0.0)
        ticks_per_second = 60.0 / bpm
        for note in refs:
            note.onset = note.onset * ticks_per_second + offset

        if args.self_test:
            preds = [Note(n.onset, n.pitch) for n in refs]
        elif refs:
            preds = run_drums(args.cli, wav, args)
        else:
            duration = audio_duration(wav)
            if row["id"] in negative:
                preds = run_drums(args.cli, wav, args)
                rate = len(preds) / duration if duration else 0.0
                print(f"{row['id']:3} {'(neg)':8} {0:4d} {len(preds):5d} "
                      f"{'-':>4} {len(preds):5d} {'-':>4} {'-':>6} {'-':>6} "
                      f"{rate:5.2f}/s")
                neg_files.append({"id": row["id"], "preds": len(preds),
                                  "audio": duration, "fp_per_sec": rate})
            else:
                print(f"{row['id']:3} no drum reference (skipped)")
            continue

        if not refs:
            continue
        positive_ids.add(row["id"])
        duration = audio_duration(wav)

        file_entry = {"id": row["id"], "refs": len(refs), "preds": len(preds),
                      "audio": duration, "classes": {}, "any": None}

        for cls in sorted({note.pitch for note in refs}):
            refs_c = [note for note in refs if note.pitch == cls]
            preds_c = [note for note in preds if note.pitch == cls]
            tp, fp, fn = score(refs_c, preds_c, args.tol)
            precision, recall, f1 = prf(tp, fp, fn)
            print(f"{row['id']:3} {GM_NAMES.get(cls, str(cls)):8} {len(refs_c):4d} {len(preds_c):5d} "
                  f"{tp:4d} {fp:4d} {fn:4d} {precision:6.1%} {recall:6.1%} {f1:6.1%}")
            totals["tp"] += tp
            totals["fp"] += fp
            totals["fn"] += fn
            acc = class_totals.setdefault(cls, {"tp": 0, "fp": 0, "fn": 0})
            acc["tp"] += tp
            acc["fp"] += fp
            acc["fn"] += fn
            file_entry["classes"][str(cls)] = {
                "refs": len(refs_c), "preds": len(preds_c),
                "tp": tp, "fp": fp, "fn": fn,
                "precision": precision, "recall": recall, "f1": f1,
            }

        used_ref, _used_pred = match(refs, preds, args.tol, by_pitch=False)
        any_tp = len(used_ref)
        any_fp = len(preds) - any_tp
        any_fn = len(refs) - any_tp
        any_precision, any_recall, any_f1 = prf(any_tp, any_fp, any_fn)
        any_totals["tp"] += any_tp
        any_totals["fp"] += any_fp
        any_totals["fn"] += any_fn
        file_entry["any"] = {
            "tp": any_tp, "fp": any_fp, "fn": any_fn,
            "precision": any_precision, "recall": any_recall, "f1": any_f1,
        }
        print(f"{row['id']:3} {'(any)':8} {len(refs):4d} {len(preds):5d} "
              f"{any_tp:4d} {any_fp:4d} {any_fn:4d} "
              f"{any_precision:6.1%} {any_recall:6.1%} {any_f1:6.1%}")
        files.append(file_entry)

    print()
    precision, recall, f1 = prf(totals["tp"], totals["fp"], totals["fn"])
    print(f"micro same-class : TP {totals['tp']} FP {totals['fp']} FN {totals['fn']}  "
          f"P {precision:.1%}  R {recall:.1%}  F1 {f1:.1%}")
    any_precision, any_recall, any_f1 = prf(any_totals["tp"], any_totals["fp"], any_totals["fn"])
    print(f"micro class-agnostic: TP {any_totals['tp']} FP {any_totals['fp']} FN {any_totals['fn']}  "
          f"P {any_precision:.1%}  R {any_recall:.1%}  F1 {any_f1:.1%}")

    print("per class:")
    for cls, acc in sorted(class_totals.items()):
        p, r, f = prf(acc["tp"], acc["fp"], acc["fn"])
        print(f"  {GM_NAMES.get(cls, str(cls)):8} P {p:6.1%}  R {r:6.1%}  F1 {f:6.1%}")

    if neg_files:
        total_neg = sum(item["preds"] for item in neg_files)
        total_audio = sum(item["audio"] for item in neg_files)
        print(f"negative controls: {total_neg} predicted drum notes in "
              f"{total_audio:.1f}s ({total_neg / total_audio:.2f}/s)")

    if args.json_out:
        with open(args.json_out, "w") as handle:
            json.dump({
                "settings": vars(args),
                "files": files,
                "negative": neg_files,
                "micro": {
                    "tp": totals["tp"], "fp": totals["fp"], "fn": totals["fn"],
                    "precision": precision, "recall": recall, "f1": f1,
                    "any_tp": any_totals["tp"], "any_fp": any_totals["fp"],
                    "any_fn": any_totals["fn"], "any_precision": any_precision,
                    "any_recall": any_recall, "any_f1": any_f1,
                },
                "classes": {str(cls): acc for cls, acc in class_totals.items()},
            }, handle, indent=2)
        print(f"wrote {args.json_out}")


if __name__ == "__main__":
    main()
