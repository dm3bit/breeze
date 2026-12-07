#!/usr/bin/env python3
"""Focused production layout comparison against a frozen BT11P.8 checkout."""
import argparse
import csv
import datetime
import hashlib
import json
import math
import os
from pathlib import Path
import statistics
import subprocess


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--baseline', type=Path, required=True)
    p.add_argument('--cc', default='gcc')
    p.add_argument('--cpu', type=int)
    p.add_argument('--count', type=int, default=100000)
    p.add_argument('--frames', type=int, default=120)
    p.add_argument('--warmup', type=int, default=30)
    p.add_argument('--repeats', type=int, default=3)
    p.add_argument('--out', type=Path)
    a = p.parse_args()
    if not 1 <= a.count <= 1000000 or not 1 <= a.frames <= 65000 or not 0 <= a.warmup <= 65000 or a.repeats < 1:
        p.error('invalid benchmark dimensions')
    if a.cpu is not None:
        os.sched_setaffinity(0, {a.cpu})
    root = Path(__file__).resolve().parents[1]
    baseline = a.baseline.resolve()
    if baseline == root:
        p.error('baseline must be a separate frozen checkout')
    out = (a.out or root/'benchmark-results'/('bt11i1-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve()
    out.mkdir(parents=True, exist_ok=False)
    sources = ['bench_population_5_2.c', 'bt11p5_1_schedule.c', 'bt11p5_2_schedule.c',
               'bt11p5_1_schedule.h', 'bt11p5_2_schedule.h', 'bt11p3c_model.h']
    for name in sources:
        if (root/'benchmarks'/name).read_bytes() != (baseline/'benchmarks'/name).read_bytes():
            raise RuntimeError(f'benchmark source differs: {name}')
    flags = ['-std=c17','-O3','-DNDEBUG','-D_POSIX_C_SOURCE=200809L','-DBT11P3C_LAYOUT=2',
             '-Wall','-Wextra','-Wpedantic','-Wconversion','-Wshadow','-Werror']

    def run(cmd, label):
        with (out/(label+'.log')).open('w') as f:
            subprocess.run(list(map(str, cmd)), stdout=f, stderr=subprocess.STDOUT, check=True)
        return (out/(label+'.log')).read_text().splitlines()

    def hashes(path):
        files = list((path/'src').glob('*.[ch]')) + list((path/'include').glob('*.h')) + [path/'CMakeLists.txt'] + [path/'benchmarks'/name for name in sources]
        return {str(f.relative_to(path)): hashlib.sha256(f.read_bytes()).hexdigest() for f in sorted(files)}

    (out/'metadata.json').write_text(json.dumps(dict(options=vars(a), flags=flags,
        affinity=sorted(os.sched_getaffinity(0)), compiler=run([a.cc,'--version'],'compiler'),
        baseline_hashes=hashes(baseline), candidate_hashes=hashes(root),
        layout_probe_sha256=hashlib.sha256((root/'benchmarks/bt11i1_layout.c').read_bytes()).hexdigest()), default=str, indent=2))
    for command in (['lscpu'], ['powerprofilesctl','get']):
        try:
            run(command, command[0])
        except (OSError, subprocess.CalledProcessError):
            pass
    layouts = []
    for label, path in [('baseline', baseline), ('candidate', root)]:
        build = out/('build-'+label)
        run(['cmake','-S',path,'-B',build,f'-DCMAKE_C_COMPILER={a.cc}', '-DCMAKE_BUILD_TYPE=Release',
             '-DBREEZE_BUILD_TESTS=OFF','-DBREEZE_BUILD_BENCHMARKS=OFF','-DBREEZE_BUILD_EXAMPLES=OFF',
             '-DBREEZE_ENABLE_TRACE=OFF','-DBREEZE_ENABLE_SANITIZERS=OFF','-DBREEZE_ENABLE_LTO=OFF'],label+'-configure')
        run(['cmake','--build',build,'--parallel','4'],label+'-build')
        run([a.cc,*flags,'-I',path/'include',*[path/'benchmarks'/name for name in sources[:3]],
             build/'libbreeze.a','-lm','-o',out/label],label+'-compile')
        probe = out/('layout-'+label)
        run([a.cc,*flags,'-I',path/'include','-I',path/'benchmarks',root/'benchmarks/bt11i1_layout.c',
             build/'libbreeze.a','-lm','-o',probe],label+'-layout-compile')
        layouts.extend(dict(variant=label, **row) for row in csv.DictReader(run([probe],label+'-layout')))
    rows, samples = [], []
    fields = 'instance_bytes context_bytes evaluations min_due max_due status_hash order_hash application_hash destruction_hash'.split()
    for distribution, mode in [('full','full'), ('mixed','grouped_ordered')]:
        oracle = None
        for rep in range(a.repeats):
            for label in (('baseline','candidate') if rep % 2 == 0 else ('candidate','baseline')):
                lines = run([out/label,a.count,a.frames,a.warmup,distribution,'consecutive',mode],f'{distribution}-{rep}-{label}')
                header = list(map(int,lines[0].split(',')))
                times = list(map(int,lines[1:]))
                if len(header) != len(fields) or len(times) != a.frames:
                    raise RuntimeError('invalid benchmark output')
                if oracle is None:
                    oracle = header[1:]
                if oracle != header[1:]:
                    raise RuntimeError('semantic mismatch')
                ordered = sorted(times)
                rows.append(dict(distribution=distribution,repeat=rep,variant=label,**dict(zip(fields,header)),
                    mean_ns=statistics.mean(times),p50_ns=statistics.median(times),
                    p95_ns=ordered[math.ceil(.95*a.frames)-1],p99_ns=ordered[math.ceil(.99*a.frames)-1],max_ns=max(times)))
                samples.extend(dict(distribution=distribution,repeat=rep,variant=label,frame=i,elapsed_ns=t) for i,t in enumerate(times))
    summary = []
    for dist in ('full','mixed'):
        for label in ('baseline','candidate'):
            group = [r for r in rows if r['distribution']==dist and r['variant']==label]
            summary.append(dict(distribution=dist,variant=label,instance_bytes=group[0]['instance_bytes'],
                **{key:statistics.median(r[key] for r in group) for key in ('mean_ns','p50_ns','p95_ns','p99_ns','max_ns')}))
    for name, data in [('raw',rows),('samples',samples),('summary',summary),('layout',layouts)]:
        with (out/(name+'.csv')).open('w',newline='') as f:
            writer = csv.DictWriter(f,fieldnames=list(data[0]))
            writer.writeheader(); writer.writerows(data)
    print(f'{len(rows)} runs: identical evaluations and semantic digests PASS')
    print(out)


if __name__ == '__main__':
    main()
