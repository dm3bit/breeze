#!/usr/bin/env python3
"""Validate and compare raw large-period collection samples (ABBA)."""
import argparse
import csv
import math
from pathlib import Path
from statistics import mean


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def p99(values):
    return sorted(values)[math.ceil(0.99 * len(values)) - 1]


def load(path, samples, rounds):
    cases = {}
    periods = (1, 10, 30, 60, 100, 300, 1000, 3000)
    expected = {(page, p, config, 1, 1) for page in (4096, 100000)
                for p in periods for config in ("single", "mixed")}
    expected |= {(page, p, "mixed", wake, 17) for page in (4096, 100000)
                 for p in (100, 1000) for wake in (0, 1)}
    with path.open(newline="") as stream:
        for row in csv.DictReader(stream):
            page, period, wake, stride, resident, r, i, due, ns, memory = (
                int(row[k]) for k in ("page_size", "period", "wake", "stride", "resident",
                                      "round", "sample", "due", "collect_ns", "scheduler_bytes"))
            key = (page, period, row["config"], wake, stride)
            require(resident == 100000 and key in expected and 0 <= r < rounds and 0 <= i < samples
                    and ns >= 0 and memory > 0, f"Invalid sample in {path}: {row}")
            frame = (33 + i) * stride
            width = min(stride, period)
            # Independent count by residues over the last distinct phases.
            wanted = sum((resident + period - 1 - ((frame - k) % period)) // period
                         for k in range(width))
            require(due == wanted, f"Incorrect due count in {path}: {row}")
            entries = cases.setdefault(key, {})
            require((r, i) not in entries, f"Duplicate sample in {path}")
            entries[r, i] = (ns, memory, due)
    require(set(cases) == expected and all(len(v) == rounds * samples for v in cases.values()),
            f"Incomplete benchmark matrix in {path}")
    return cases


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--samples", type=int, default=200)
    parser.add_argument("--rounds", type=int, default=1)
    args = parser.parse_args()
    require(args.samples > 0 and args.rounds > 0, "Positive samples and rounds required")
    runs = [load(args.directory / f"{name}.csv", args.samples, args.rounds)
            for name in ("A1", "B1", "B2", "A2")]
    import sys
    writer = csv.writer(sys.stdout)
    writer.writerow(("page_size", "period", "config", "wake", "stride", "scheduler_bytes",
                     "mean_due", "baseline_mean_us", "candidate_mean_us", "change_pct",
                     "baseline_p99_us", "candidate_p99_us", "pair1_change_pct", "pair2_change_pct"))
    for key in sorted(runs[0]):
        arrays = [[v[0] for v in run[key].values()] for run in runs]
        a, b = arrays[0] + arrays[3], arrays[1] + arrays[2]
        memory = {v[1] for run in runs for v in run[key].values()}
        require(len(memory) == 1, f"Unexpected memory difference: {key}")
        due = mean(v[2] for v in runs[0][key].values())
        require(mean(a) > 0 and mean(arrays[0]) > 0 and mean(arrays[3]) > 0,
                f"Zero baseline mean: {key}")
        writer.writerow((*key, memory.pop(), f"{due:.3f}", f"{mean(a)/1000:.3f}",
                         f"{mean(b)/1000:.3f}", f"{(mean(b)/mean(a)-1)*100:.2f}",
                         f"{p99(a)/1000:.3f}", f"{p99(b)/1000:.3f}",
                         f"{(mean(arrays[1])/mean(arrays[0])-1)*100:.2f}",
                         f"{(mean(arrays[2])/mean(arrays[3])-1)*100:.2f}"))


if __name__ == "__main__":
    main()
