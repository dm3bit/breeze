#!/usr/bin/env python3
"""BT11P.5.1 serial reference: fresh generic Breeze build and schedule oracle."""
import argparse
import csv
import datetime
import hashlib
import json
import os
from pathlib import Path
import subprocess


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--cc', default='gcc')
    p.add_argument('--cpu', type=int)
    p.add_argument('--counts', nargs='+', type=int, default=[10000, 100000])
    p.add_argument('--frames', type=int, default=120)
    p.add_argument('--repeats', type=int, default=3)
    p.add_argument('--quick', action='store_true')
    p.add_argument('--sanitizers', action='store_true')
    p.add_argument('--verify-only', action='store_true')
    p.add_argument('--out', type=Path)
    a = p.parse_args()
    if not 1 <= a.frames <= 65000 or not 1 <= min(a.counts) or max(a.counts) > 1000000 or a.repeats < 1:
        p.error('invalid frames/counts/repeats')
    if a.sanitizers and not a.verify_only:
        p.error('sanitizers require --verify-only')
    if a.cpu is not None:
        if a.cpu not in os.sched_getaffinity(0): p.error('CPU unavailable')
        os.sched_setaffinity(0, {a.cpu})
    root = Path(__file__).resolve().parents[1]
    src = root/'benchmarks'
    fingerprints = json.loads((root/'scripts/bt11p5_1-fingerprints.json').read_text())
    for name, digest in fingerprints.items():
        if hashlib.sha256((root/name).read_bytes()).hexdigest() != digest:
            raise RuntimeError(f'fingerprint mismatch: {name}')
    out = (a.out or root/'benchmark-results'/('bt11p5_1-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve()
    out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1', UBSAN_OPTIONS='halt_on_error=1')
    def run(cmd, name):
        with (out/(name+'.log')).open('w') as f:
            subprocess.run(list(map(str, cmd)), stdout=f, stderr=subprocess.STDOUT, check=True, env=env, timeout=600)
        return (out/(name+'.log')).read_text().strip()
    (out/'metadata.json').write_text(json.dumps(dict(options=vars(a), compiler=subprocess.check_output([a.cc,'--version'], text=True), affinity=sorted(os.sched_getaffinity(0)), fingerprints=fingerprints), default=str, indent=2))
    build = out/'build'
    run(['cmake','-S',root,'-B',build,f'-DCMAKE_C_COMPILER={a.cc}',f'-DCMAKE_BUILD_TYPE={"Debug" if a.sanitizers else "Release"}', '-DBREEZE_BUILD_TESTS=OFF','-DBREEZE_BUILD_EXAMPLES=OFF','-DBREEZE_BUILD_BENCHMARKS=OFF','-DBREEZE_ENABLE_LTO=OFF','-DBREEZE_ENABLE_TRACE=OFF',f'-DBREEZE_ENABLE_SANITIZERS={"ON" if a.sanitizers else "OFF"}'],'configure')
    run(['cmake','--build',build,'--parallel','4'],'build')
    opts = ['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie','-no-pie'] if a.sanitizers else ['-O3','-DNDEBUG']
    flags = [a.cc,'-std=c17','-D_POSIX_C_SOURCE=200809L','-DBT11P3C_LAYOUT=2','-Wall','-Wextra','-Wpedantic','-Wconversion','-Wshadow','-Werror',*opts]
    schedule = src/'bt11p5_1_schedule.c'
    run([*flags,schedule,src/'bt11p5_1_check.c','-o',out/'check'],'check-compile')
    run([out/'check'],'check')
    exe = out/'bench'
    run([*flags,'-I',root/'include',src/'bench_population_5_1.c',schedule,build/'libbreeze.a','-lm','-o',exe],'bench-compile')
    fields = 'mode count frames instance_bytes context_bytes evaluations min_due max_due elapsed_ns status_hash application_hash destruction_hash'.split()
    def bench(count, frames, mode, label):
        values = run([exe,count,frames,mode],label).split(',')
        if len(values) != len(fields): raise RuntimeError('invalid output')
        row = dict(zip(fields, values))
        return row
    def compare(a,b):
        for k in fields[1:]:
            if k != 'elapsed_ns' and a[k] != b[k]: raise RuntimeError(f'oracle mismatch: {k}')
    for count in (1, 19, 20, 257, 1025):
        for frames in (1, 31, 120):
            x = bench(count,frames,'lod',f'verify-{count}-{frames}-lod')
            y = bench(count,frames,'oracle',f'verify-{count}-{frames}-oracle')
            compare(x,y)
    print('15 generic integration oracle comparisons: PASS')
    if a.verify_only: return
    rows = []
    counts = [1000] if a.quick else a.counts
    frames = 30 if a.quick else a.frames
    for count in counts:
        oracle = bench(count,frames,'oracle',f'oracle-{count}')
        for rep in range(a.repeats):
            for mode in (('full','lod') if rep%2 == 0 else ('lod','full')):
                row = bench(count,frames,mode,f'timing-{count}-{rep}-{mode}')
                if mode == 'lod': compare(row,oracle)
                elif int(row['evaluations']) != count*frames: raise RuntimeError('full coverage mismatch')
                row.update(repeat=rep, mean_frame_ns=int(row['elapsed_ns'])/frames, evaluation_fraction=int(row['evaluations'])/(count*frames))
                rows.append(row)
    with (out/'raw.csv').open('w',newline='') as f:
        w = csv.DictWriter(f,fieldnames=list(rows[0])); w.writeheader(); w.writerows(rows)
    print(out)

if __name__ == '__main__': main()
