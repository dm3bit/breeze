#!/usr/bin/env python3
"""BT11P.5.3b.1: weighted assignment, using the existing strict C17 check protocol."""
import argparse
import csv
import datetime
import hashlib
import json
import os
from pathlib import Path
import platform
import statistics
import subprocess


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--cc', default='gcc')
    p.add_argument('--cpu', type=int)
    p.add_argument('--verify-only', action='store_true')
    p.add_argument('--sanitizers', action='store_true')
    p.add_argument('--out', type=Path)
    a = p.parse_args()
    if a.sanitizers and not a.verify_only:
        p.error('sanitizers require --verify-only')
    if a.cpu is not None:
        if a.cpu not in os.sched_getaffinity(0):
            p.error('CPU unavailable')
        os.sched_setaffinity(0, {a.cpu})
    root = Path(__file__).resolve().parents[1]
    src = root / 'benchmarks'
    manifest = json.loads((root / 'scripts/bt11p5_3b1-fingerprints.json').read_text())
    for name, digest in manifest.items():
        if hashlib.sha256((root / name).read_bytes()).hexdigest() != digest:
            raise RuntimeError(f'fingerprint mismatch: {name}')
    out = (a.out or root / 'benchmark-results' / ('bt11p5_3b1-' + datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve()
    out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1', UBSAN_OPTIONS='halt_on_error=1')
    opts = ['-O1', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-fno-pie', '-no-pie'] if a.sanitizers else ['-O3', '-DNDEBUG']
    flags = [a.cc, '-std=c17', '-Wall', '-Wextra', '-Wpedantic', '-Wconversion', '-Wshadow', '-Werror', *opts]
    def run(cmd, name):
        with (out / name).open('w') as f:
            subprocess.run(list(map(str, cmd)), stdout=f, stderr=subprocess.STDOUT, check=True, env=env, timeout=600)
    (out / 'metadata.json').write_text(json.dumps(dict(options=vars(a), flags=flags, compiler=subprocess.check_output([a.cc,'--version'], text=True), affinity=sorted(os.sched_getaffinity(0)), platform=platform.uname()._asdict(), fingerprints=manifest), default=str, indent=2))
    for command in (['lscpu'], ['powerprofilesctl','get']):
        try:
            run(command, command[0] + '.log')
        except (OSError, subprocess.CalledProcessError):
            pass
    schedules = [src / 'bt11p5_1_schedule.c', src / 'bt11p5_2_schedule.c']
    for name, sources in [('reference-check',[schedules[0],src/'bt11p5_1_check.c']), ('check',[*schedules,src/'bt11p5_2_check.c']), ('phase-check',[*schedules,src/'bt11p5_3_phase.c',src/'bt11p5_3_check.c']), ('weighted-check',[*schedules,src/'bt11p5_3_phase.c',src/'bt11p5_3_weighted.c',src/'bt11p5_3b1_check.c'])]:
        run([*flags,*sources,'-o',out/name],name+'-compile.log')
        run([out/name],name+'.log')
        print((out/(name+'.log')).read_text().strip())
    if not a.verify_only:
        run([out/'weighted-check','--report'],'cycle.csv')
        groups = {}
        with (out/'cycle.csv').open() as f:
            for row in csv.DictReader(f):
                key = tuple(row[k] for k in ('population','distribution','pattern','policy'))
                groups.setdefault(key, []).append(row)
        policies = ('balanced_ordinal','load_aware','weighted_greedy','weighted_locality')
        patterns = ('uniform','varied','phase_correlated','clustered')
        fields = ['population','distribution','pattern','policy','mean_weight','min_weight','max_weight','stddev_weight','peak_to_mean','min_due','max_due','assignment_cpu_us']
        totals = {}
        with (out/'summary.csv').open('w') as f:
            writer = csv.writer(f)
            writer.writerow(fields)
            for (n,d,w,p), rows in groups.items():
                assert len(rows) == 30 and [int(r['frame']) for r in rows] == list(range(30))
                loads = [int(r['weighted_load']) for r in rows]
                counts = [int(r['due']) for r in rows]
                total = (sum(loads),sum(counts))
                assert totals.setdefault((n,d,w),total) == total
                mean = statistics.mean(loads)
                writer.writerow([n,d,patterns[int(w)],policies[int(p)],mean,min(loads),max(loads),statistics.pstdev(loads),max(loads)/mean,min(counts),max(counts),rows[0]['assignment_cpu_us']])
        assert len(groups) == 192
        print(f'{len(groups)} reported complete cycles: totals PASS')
    print(out)


if __name__ == '__main__':
    main()
