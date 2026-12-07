#!/usr/bin/env python3
"""Compare production and research wake schedulers on the same production runtime."""
import argparse
import csv
import datetime
import hashlib
import json
import os
from pathlib import Path
import statistics
import subprocess
import math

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
out = (a.out or root/'benchmark-results'/('bt11i6-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve()
out.mkdir(parents=True, exist_ok=False)
env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1', UBSAN_OPTIONS='halt_on_error=1')
def run(cmd, label):
    path = out/(label+'.log')
    with path.open('w') as f:
        subprocess.run(list(map(str,cmd)), stdout=f, stderr=subprocess.STDOUT, check=True, env=env)
    return path.read_text()
flags = '-Werror' + (' -fno-pie' if a.sanitizers else '')
cmake = ['cmake','-S',root,'-B',out/'build','-DCMAKE_C_COMPILER='+a.cc,
         '-DCMAKE_BUILD_TYPE='+('Debug' if a.sanitizers else 'Release'),
         '-DBREEZE_BUILD_TESTS=ON','-DBREEZE_BUILD_BENCHMARKS=OFF','-DBREEZE_BUILD_EXAMPLES=OFF','-DBREEZE_ENABLE_TRACE=OFF','-DBREEZE_ENABLE_LTO=OFF',
         '-DBREEZE_ENABLE_SANITIZERS='+('ON' if a.sanitizers else 'OFF'),'-DCMAKE_C_FLAGS='+flags]
if a.sanitizers:
    cmake.append('-DCMAKE_EXE_LINKER_FLAGS=-no-pie')
src = root/'benchmarks'
names = ['bench_wake_11i6.c','bt11p6_wake.c','bt11p5_4_dynamic.c','bt11p5_3_phase.c']
paths = [src/name for name in names] + [src/name for name in ['bt11p6_wake.h','bt11p5_4_dynamic.h','bt11p5_3_phase.h','bt11p5_1_schedule.h','bt11p3c_model.h']]
paths += list((root/'src').glob('*.[ch]')) + list((root/'include').glob('*.h')) + [root/'tests/test_scheduled_timing.c',root/'tests/test_scheduler.c',root/'CMakeLists.txt',Path(__file__)]
(out/'metadata.json').write_text(json.dumps(dict(compiler=subprocess.check_output([a.cc,'--version'],text=True),affinity=sorted(os.sched_getaffinity(0)),options=vars(a),cmake=list(map(str,cmake)),fingerprints={str(f.relative_to(root)):hashlib.sha256(f.read_bytes()).hexdigest() for f in paths}),default=str,indent=2))
for command in (['lscpu'], ['powerprofilesctl','get']):
    try: run(command,command[0])
    except (OSError,subprocess.CalledProcessError): pass
run(cmake,'configure')
run(['cmake','--build',out/'build','--target','test_scheduler','test_scheduled_timing','-j','4'],'compile')
print(run([out/'build/tests/test_scheduler'],'check'),end='',flush=True)
print(run([out/'build/tests/test_scheduled_timing'],'timing-check'),end='',flush=True)
exe = out/'bench'
flags = ['-std=c17','-D_POSIX_C_SOURCE=200809L','-Wall','-Wextra','-Wpedantic','-Wconversion','-Wshadow','-Werror']
flags += ['-O1','-g','-fsanitize=address,undefined','-fno-pie','-no-pie'] if a.sanitizers else ['-O3','-DNDEBUG']
run([a.cc,*flags,'-I',root/'include',*[src/name for name in names],out/'build/libbreeze.a','-o',exe],'compile-bench')
n = 257 if a.verify_only else 10000 if a.quick else 100000
frames,warmup,repeats = (12,3,1) if a.verify_only else (30,5,1) if a.quick else (120,30,a.repeats)
rows,samples=[],[]
for asleep in [0,50,90,100]:
    for rep in range(repeats):
        traces={}
        modes=['research','production']
        for mode in modes[rep%2:]+modes[:rep%2]:
            lines=run([exe,n,frames,warmup,asleep,mode],f'{asleep}-{rep}-{mode}').splitlines()
            trace=[tuple(map(int,line.split(','))) for line in lines[:-1]]
            if len(trace)!=frames+warmup: raise RuntimeError('incomplete trace')
            traces[mode]=([(s[0],s[3],s[4]) for s in trace],lines[-1])
            measured=trace[warmup:]
            base=dict(count=n,asleep_percent=asleep,repeat=rep,mode=mode)
            row=dict(**base,evaluations=sum(s[3] for s in measured))
            for name,values in [('schedule',[s[1] for s in measured]),('total',[s[2] for s in measured])]:
                row.update({name+'_mean_ns':statistics.mean(values),name+'_p99_ns':sorted(values)[math.ceil(.99*len(values))-1],name+'_max_ns':max(values)})
            rows.append(row)
            samples.extend(dict(**base,frame=s[0],warmup=int(s[0]<warmup),schedule_ns=s[1],total_ns=s[2],due=s[3],status_hash=s[4]) for s in trace)
        if traces['research']!=traces['production']:
            raise RuntimeError(f'output or lifecycle mismatch: {asleep}/{rep}')
summary=[]
for asleep in [0,50,90,100]:
    for mode in ['research','production']:
        subset=[r for r in rows if r['asleep_percent']==asleep and r['mode']==mode]
        summary.append(dict(asleep_percent=asleep,mode=mode,**{k:statistics.median(r[k] for r in subset) for k in subset[0] if k.endswith('_ns') or k=='evaluations'}))
for name,data in [('raw',rows),('samples',samples),('summary',summary)]:
    with (out/(name+'.csv')).open('w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=list(data[0])); w.writeheader(); w.writerows(data)
print(f'{len(rows)} runs: exact due counts, status and lifecycle digests PASS\n{out}')
