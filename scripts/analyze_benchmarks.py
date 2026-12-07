#!/usr/bin/env python3
"""Normalize Breeze's 4096-operation ubench suites and flag regressions."""
import argparse
import csv
import math
import statistics
from pathlib import Path

BATCH = 4096
SUITES = {
    'runtime': ('condition', 'immediate_action', 'running_action', 'inverter_condition'),
    'memory': ('sequence_8', 'sequence_64', 'selector_8', 'selector_64', 'resume_after_64', 'nested_16'),
    'reactive': ('sequence_8', 'sequence_64', 'selector_8', 'selector_64', 'resume_after_64', 'nested_16', 'memory_resume_after_64'),
    'parallel': ('all_8', 'all_64', 'any_64', 'running_8', 'running_64', 'cached_64', 'activate_abort_64'),
}
BASELINES = ('bt42-runtime-batched.csv', 'bt43-memory.csv', 'bt44-reactive.csv')


def read_csv(path):
    result = {}
    with path.open(newline='') as stream:
        reader = csv.DictReader(stream, skipinitialspace=True)
        for row in reader:
            name = row['name'].strip()
            mean = float(row['mean (ns)'])
            ci = float(row['confidence (%)'])
            if name in result or not math.isfinite(mean) or mean <= 0 or not math.isfinite(ci) or ci < 0:
                raise ValueError(f'{path}: invalid or duplicate row {name}')
            result[name] = (mean / BATCH, ci)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    parser.add_argument('--baseline-dir', type=Path, help='optional directory of historical BT4 CSVs')
    parser.add_argument('--repeats', type=int, default=3)
    args = parser.parse_args()
    if args.repeats < 1:
        parser.error('repeats must be positive')
    baseline = {}
    if args.baseline_dir is not None:
        for file in BASELINES:
            baseline.update(read_csv(args.baseline_dir / file))
    records = []
    problems = []
    for suite, cases in SUITES.items():
        names = [f'{suite}.{case}' for case in cases]
        runs = []
        for r in range(1, args.repeats + 1):
            base = args.directory / f'run-{r}-{suite}'
            try:
                data = read_csv(base.with_suffix('.csv'))
                rc = int(base.with_suffix('.exit').read_text().strip())
                if set(data) != set(names):
                    raise ValueError('unexpected or missing benchmark names')
                if rc:
                    problems.append(f'{base.name}: exit {rc}; entire run excluded')
                    continue
                runs.append(data)
            except (OSError, ValueError, KeyError) as exc:
                problems.append(f'{base.name}: {exc}')
        for name in names:
            valid = [run[name][0] for run in runs if run[name][1] <= 2.5]
            med = statistics.median(valid) if valid else None
            spread = (max(valid) - min(valid)) / med * 100 if valid else None
            old = baseline.get(name)
            delta = (med / old[0] - 1) * 100 if old and med is not None else None
            if len(valid) != args.repeats:
                flag = 'INCOMPLETE'
            elif spread > 5:
                flag = 'NOISY'
            elif delta is not None and delta > 10:
                flag = 'CHECK REGRESSION'
            elif delta is not None and delta < -10:
                flag = 'CHECK IMPROVEMENT'
            else:
                flag = 'BASELINE' if old is None else 'OK'
            records.append((name, len(valid), med, spread, old[0] if old else None, delta, flag))
    def fmt(value):
        return '-' if value is None else f'{value:.2f}'
    print('All times ns/operation; activate_abort_64 = tick + abort.')
    print(f'{"Benchmark":39} {"Valid":>5} {"Median":>10} {"Spread%":>9} {"Old":>10} {"Delta%":>9}  Flag')
    for name, count, med, spread, old, delta, flag in records:
        print(f'{name:39} {count:5} {fmt(med):>10} {fmt(spread):>9} {fmt(old):>10} {fmt(delta):>9}  {flag}')
    with (args.directory / 'summary.csv').open('w', newline='') as stream:
        writer = csv.writer(stream)
        writer.writerow(('benchmark', 'valid_runs', 'median_ns', 'spread_pct', 'historical_ns', 'delta_pct', 'flag'))
        writer.writerows(records)
    for problem in problems:
        print('WARNING:', problem)
    return 1 if problems or any(row[-1] in ('INCOMPLETE', 'NOISY') for row in records) else 0


if __name__ == '__main__':
    raise SystemExit(main())
