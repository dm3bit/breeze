#!/usr/bin/env python3
"""Compare scalar, batch and external persistent-worker execution (Linux)."""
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
    p.add_argument('--cc', default='gcc')
    p.add_argument('--cpus', required=True, help='comma-separated distinct logical CPUs; first is coordinator')
    p.add_argument('--count', type=int, default=100000)
    p.add_argument('--frames', type=int, default=120)
    p.add_argument('--warmup', type=int, default=30)
    p.add_argument('--repeats', type=int, default=3)
    p.add_argument('--block', type=int, default=256)
    a = p.parse_args()
    cpus = list(map(int, a.cpus.split(',')))
    if len(cpus) < 2 or len(set(cpus)) != len(cpus) or not set(cpus) <= os.sched_getaffinity(0):
        p.error('choose at least two distinct available CPUs')
    if not (1 <= a.count <= 1000000 and 1 <= a.frames <= 65000 and 0 <= a.warmup <= 65000 and 1 <= a.block <= 1000000 and a.repeats > 0):
        p.error('invalid dimensions')
    root = Path(__file__).resolve().parents[1]
    out = root/'benchmark-results'/('bt11i4-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))
    out.mkdir(parents=True)
    def run(cmd, label):
        with (out/(label+'.log')).open('w') as f:
            subprocess.run(list(map(str, cmd)), stdout=f, stderr=subprocess.STDOUT, check=True)
        return (out/(label+'.log')).read_text().splitlines()
    build = out/'build'
    run(['cmake','-S',root,'-B',build,f'-DCMAKE_C_COMPILER={a.cc}','-DCMAKE_BUILD_TYPE=Release',
         '-DBREEZE_BUILD_TESTS=OFF','-DBREEZE_BUILD_EXAMPLES=OFF','-DBREEZE_BUILD_BENCHMARKS=OFF',
         '-DBREEZE_ENABLE_TRACE=OFF','-DBREEZE_ENABLE_LTO=OFF','-DBREEZE_ENABLE_SANITIZERS=OFF'],'configure')
    run(['cmake','--build',build,'--parallel','4'],'build')
    sources = [root/'benchmarks'/n for n in ('bench_batch_11i4.c','bt11p4_4_pool.c','bt11p4_4_pool.h','bt11p3c_model.h')]
    flags = ['-std=c17','-O3','-DNDEBUG','-D_GNU_SOURCE','-DBT11P3C_LAYOUT=2','-Wall','-Wextra','-Wpedantic','-Wconversion','-Wshadow','-Werror']
    exe = out/'bench'
    run([a.cc,*flags,'-I',root/'include',*sources[:2],build/'libbreeze.a','-pthread','-lm','-o',exe],'compile')
    files = sources + list((root/'src').glob('*.[ch]')) + list((root/'include').glob('*.h')) + [root/'CMakeLists.txt',Path(__file__).resolve()]
    (out/'metadata.json').write_text(json.dumps(dict(options=vars(a),flags=flags,compiler=run([a.cc,'--version'],'compiler'),
        hashes={str(f.relative_to(root)):hashlib.sha256(f.read_bytes()).hexdigest() for f in files}),indent=2))
    for cmd in (['lscpu'],['powerprofilesctl','get']):
        try: run(cmd,cmd[0])
        except (OSError,subprocess.CalledProcessError): pass
    rows, samples = [], []
    variants = ['scalar','batch','parallel']
    for selection in ('dense','indexed'):
        oracle = None
        for rep in range(a.repeats):
            for variant in variants[rep%3:]+variants[:rep%3]:
                lines = run([exe,a.count,a.frames,a.warmup,selection,variant,a.block,*cpus],f'{selection}-{rep}-{variant}')
                digest = tuple(map(int,lines[0].split(',')))
                times = list(map(int,lines[1:]))
                if len(digest)!=6 or len(times)!=a.frames: raise RuntimeError('invalid output')
                if oracle is None: oracle = digest
                if digest != oracle: raise RuntimeError('semantic mismatch')
                ordered = sorted(times)
                rows.append(dict(selection=selection,repeat=rep,variant=variant,instance_bytes=digest[0],context_bytes=digest[1],due=digest[2],status_hash=digest[3],application_hash=digest[4],destruction_hash=digest[5],mean_ns=statistics.mean(times),p95_ns=ordered[math.ceil(.95*a.frames)-1],p99_ns=ordered[math.ceil(.99*a.frames)-1],max_ns=max(times)))
                samples.extend(dict(selection=selection,repeat=rep,variant=variant,frame=i,elapsed_ns=t) for i,t in enumerate(times))
    summary = [dict(selection=s,variant=v,**{k:statistics.median(r[k] for r in rows if r['selection']==s and r['variant']==v) for k in ('mean_ns','p95_ns','p99_ns','max_ns')}) for s in ('dense','indexed') for v in variants]
    for name,data in [('raw',rows),('samples',samples),('summary',summary)]:
        with (out/(name+'.csv')).open('w') as f:
            w = csv.DictWriter(f,fieldnames=data[0].keys()); w.writeheader(); w.writerows(data)
    print(f'{len(rows)} runs: exact semantic digests PASS\n{out}')

if __name__ == '__main__':
    main()
