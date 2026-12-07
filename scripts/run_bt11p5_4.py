#!/usr/bin/env python3
"""Focused dynamic frequency migration probe; no recovery or runtime execution."""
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

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--cc', default='gcc')
p.add_argument('--cpu', type=int)
p.add_argument('--quick', action='store_true')
p.add_argument('--verify-only', action='store_true')
p.add_argument('--sanitizers', action='store_true')
p.add_argument('--out', type=Path)
p.add_argument('--repeats', type=int, default=3)
a = p.parse_args()
if a.repeats < 1 or (a.sanitizers and not a.verify_only):
    p.error('invalid repeats or sanitizers without --verify-only')
if a.cpu is not None:
    os.sched_setaffinity(0, {a.cpu})
root = Path(__file__).resolve().parents[1]
src = root/'benchmarks'
out = (a.out or root/'benchmark-results'/('bt11p5_4-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve()
out.mkdir(parents=True, exist_ok=False)
flags = [a.cc, '-std=c17', '-D_POSIX_C_SOURCE=200809L', '-Wall', '-Wextra', '-Wpedantic', '-Wconversion', '-Wshadow', '-Werror']
flags += ['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie','-no-pie'] if a.sanitizers else ['-O3','-DNDEBUG']
env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1', UBSAN_OPTIONS='halt_on_error=1')
def run(cmd, label):
    path = out/(label+'.log')
    with path.open('w') as f:
        subprocess.run(list(map(str,cmd)), stdout=f, stderr=subprocess.STDOUT, check=True, env=env)
    return path.read_text()
files = ['bt11p5_4_dynamic','bt11p5_1_schedule','bt11p5_2_schedule','bt11p5_3_phase']
manifest = {str(f.relative_to(root)):hashlib.sha256(f.read_bytes()).hexdigest() for f in [src/(name+ext) for name in files for ext in ('.c','.h')] + [src/'bt11p5_4_check.c',src/'bench_schedule_5_4.c']}
(out/'metadata.json').write_text(json.dumps(dict(flags=flags,compiler=subprocess.check_output([a.cc,'--version'],text=True),affinity=sorted(os.sched_getaffinity(0)),options=vars(a),fingerprints=manifest),default=str,indent=2))
for command in (['lscpu'],['powerprofilesctl','get']):
    try: run(command,command[0])
    except (OSError,subprocess.CalledProcessError): pass
run([*flags,src/'bt11p5_4_check.c',*[src/(x+'.c') for x in files[:2]],'-o',out/'check'],'check-compile')
print(run([out/'check'],'check'),end='',flush=True)
run([*flags,src/'bench_schedule_5_4.c',*[src/(x+'.c') for x in files],'-o',out/'bench'],'bench-compile')
n = 257 if a.verify_only else 1000 if a.quick else 100000
frames,warmup,repeats = (12,3,1) if a.verify_only else (30,5,1) if a.quick else (120,30,a.repeats)
rates = [0,n//1000,n//100,n//10]
rows,samples = [],[]
for rate in sorted(set(rates)):
    for rep in range(repeats):
        traces={}
        modes=['scan','rebuild','bitmap']
        for mode in modes[rep%3:]+modes[:rep%3]:
            lines=run([out/'bench',n,rate,frames,warmup,mode],f'{rate}-{rep}-{mode}').splitlines()
            construction,storage,output=map(int,lines[0].split(','))
            trace=[tuple(map(int,line.split(','))) for line in lines[1:]]
            assert len(trace)==frames+warmup
            traces[mode]=[(s[0],s[3],s[4]) for s in trace]
            measured=trace[warmup:]
            base=dict(count=n,requests=rate,repeat=rep,mode=mode)
            row=dict(**base,construction_ns=construction,storage_bytes=storage,output_bytes=output)
            for name,values in [('migration',[s[1] for s in measured]),('collection',[s[2] for s in measured]),('total',[s[1]+s[2] for s in measured])]:
                row.update({name+'_mean_ns':statistics.mean(values),name+'_p99_ns':sorted(values)[math.ceil(.99*len(values))-1],name+'_max_ns':max(values)})
            rows.append(row)
            samples.extend(dict(**base,step=s[0],warmup=int(s[0]<warmup),migration_ns=s[1],collection_ns=s[2],due=s[3],order_hash=s[4]) for s in trace)
        if not traces['scan']==traces['bitmap']==traces['rebuild']:
            raise RuntimeError(f'output mismatch: {rate}/{rep}')
for name,data in [('raw',rows),('samples',samples)]:
    with (out/(name+'.csv')).open('w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=list(data[0])); w.writeheader(); w.writerows(data)
summary=[]
for rate in sorted(set(rates)):
    for mode in ['scan','rebuild','bitmap']:
        subset=[r for r in rows if r['requests']==rate and r['mode']==mode]
        summary.append(dict(requests=rate,mode=mode,**{k:statistics.median(r[k] for r in subset) for k in subset[0] if k.endswith('_ns') or k.endswith('_bytes')}))
with (out/'summary.csv').open('w',newline='') as f:
    w=csv.DictWriter(f,fieldnames=list(summary[0])); w.writeheader(); w.writerows(summary)
print(f'{len(rows)} runs: exact due-count and ordered digest equivalence PASS\n{out}')
