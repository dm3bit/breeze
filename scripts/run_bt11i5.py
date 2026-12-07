#!/usr/bin/env python3
"""Compare production and accepted research scheduling (Linux; no behavior ticks)."""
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
    p.add_argument('--cpu', type=int)
    p.add_argument('--count', type=int, default=100000)
    p.add_argument('--frames', type=int, default=120)
    p.add_argument('--warmup', type=int, default=30)
    p.add_argument('--repeats', type=int, default=3)
    a = p.parse_args()
    if not (1 <= a.count <= 1000000 and 1 <= a.frames <= 10000 and 0 <= a.warmup <= 10000 and a.repeats > 0):
        p.error('invalid dimensions')
    if a.cpu is not None:
        os.sched_setaffinity(0, {a.cpu})
    root = Path(__file__).resolve().parents[1]
    out = root/'benchmark-results'/('bt11i5-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))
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
    src = root/'benchmarks'
    names = ['bt11p5_1_schedule','bt11p5_2_schedule','bt11p5_3_phase','bt11p5_4_dynamic']
    sources = [src/'bench_schedule_11i5.c'] + [src/(n+'.c') for n in names]
    flags = ['-std=c17','-D_POSIX_C_SOURCE=200809L','-O3','-DNDEBUG','-Wall','-Wextra','-Wpedantic','-Wconversion','-Wshadow','-Werror']
    exe = out/'bench'
    run([a.cc,*flags,'-I',root/'include',*sources,build/'libbreeze.a','-o',exe],'compile')
    files = sources + [src/(n+'.h') for n in names] + list((root/'src').glob('*.[ch]')) + list((root/'include').glob('*.h')) + [root/'CMakeLists.txt',Path(__file__).resolve()]
    (out/'metadata.json').write_text(json.dumps(dict(options=vars(a),flags=flags,compiler=run([a.cc,'--version'],'compiler'),affinity=sorted(os.sched_getaffinity(0)),
        hashes={str(f.relative_to(root)):hashlib.sha256(f.read_bytes()).hexdigest() for f in files}),indent=2))
    for cmd in (['lscpu'],['powerprofilesctl','get']):
        try: run(cmd,cmd[0])
        except (OSError,subprocess.CalledProcessError): pass
    rows, samples, summary = [], [], []
    scenarios = [('ordered',0,'consecutive'),('direct',0,'consecutive'),('dynamic',0,'consecutive'),('dynamic',max(1,a.count//100),'gaps')]
    for mode, requests, cadence in scenarios:
        for rep in range(a.repeats):
            traces = {}
            for variant in (('research','production') if rep%2 == 0 else ('production','research')):
                lines = run([exe,a.count,requests,a.frames,a.warmup,mode,variant,cadence],f'{mode}-{requests}-{rep}-{variant}')
                construction,storage,output = map(int,lines[0].split(','))
                trace = [tuple(map(int,line.split(','))) for line in lines[1:]]
                if len(trace) != a.frames+a.warmup: raise RuntimeError('incomplete trace')
                traces[variant] = [(s[0],s[1],s[4],s[5]) for s in trace]
                base = dict(mode=mode,requests=requests,cadence=cadence,repeat=rep,variant=variant)
                row = dict(**base,construction_ns=construction,storage_bytes=storage,output_bytes=output)
                measured = trace[a.warmup:]
                for name,values in [('migration',[s[2] for s in measured]),('collection',[s[3] for s in measured]),('total',[s[2]+s[3] for s in measured])]:
                    row.update({name+'_mean_ns':statistics.mean(values),name+'_p95_ns':sorted(values)[math.ceil(.95*len(values))-1],name+'_p99_ns':sorted(values)[math.ceil(.99*len(values))-1],name+'_max_ns':max(values)})
                rows.append(row)
                samples.extend(dict(**base,step=s[0],frame=s[1],warmup=int(s[0]<a.warmup),migration_ns=s[2],collection_ns=s[3],due=s[4],order_hash=s[5]) for s in trace)
            if traces['research'] != traces['production']: raise RuntimeError(f'semantic mismatch: {mode}/{requests}/{rep}')
        for variant in ('research','production'):
            subset = [r for r in rows if (r['mode'],r['requests'],r['cadence'],r['variant']) == (mode,requests,cadence,variant)]
            summary.append(dict(mode=mode,requests=requests,cadence=cadence,variant=variant,**{k:statistics.median(r[k] for r in subset) for k in subset[0] if k.endswith('_ns') or k.endswith('_bytes')}))
    for name,data in [('raw',rows),('samples',samples),('summary',summary)]:
        with (out/(name+'.csv')).open('w') as f:
            w = csv.DictWriter(f,fieldnames=data[0].keys()); w.writeheader(); w.writerows(data)
    print(f'{len(rows)} runs: exact due counts and ordered digests PASS\n{out}')


if __name__ == '__main__':
    main()
