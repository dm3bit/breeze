#!/usr/bin/env python3
"""Advanced NPC acceptance (Linux); uses production selectors and scheduler."""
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

WORKLOADS = ('full', 'dynamic', 'sleep50', 'sleep90')
MODES = ('serial', 'parallel')
MEMORY = ('instance_stride', 'context_bytes', 'tree_retained', 'tree_build_peak',
          'scheduler_retained', 'scheduler_build_peak', 'selection_bytes', 'result_bytes', 'population_bytes')


def stats(values):
    ordered = sorted(values)
    return dict(mean=statistics.mean(values), p50=ordered[math.ceil(.50*len(values))-1],
                p95=ordered[math.ceil(.95*len(values))-1], p99=ordered[math.ceil(.99*len(values))-1],
                max=ordered[-1])


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--cc', default='gcc')
    p.add_argument('--cpus', required=True, help='distinct logical CPUs; first is coordinator')
    p.add_argument('--count', type=int, default=100000)
    p.add_argument('--frames', type=int, default=120)
    p.add_argument('--warmup', type=int, default=30)
    p.add_argument('--repeats', type=int, default=3)
    p.add_argument('--block', type=int, default=256)
    p.add_argument('--verify-only', action='store_true')
    p.add_argument('--sanitizers', action='store_true')
    p.add_argument('--out', type=Path)
    a = p.parse_args()
    cpus = list(map(int, a.cpus.split(',')))
    if len(cpus)<2 or len(set(cpus))!=len(cpus) or not set(cpus)<=os.sched_getaffinity(0):
        p.error('choose at least two distinct available CPUs')
    if not (1<=a.count<=1000000 and 1<=a.frames<=10000 and 0<=a.warmup<=10000 and
            1<=a.block<=1000000 and a.repeats>0) or (a.sanitizers and not a.verify_only):
        p.error('invalid dimensions or sanitizer mode')
    root = Path(__file__).resolve().parents[1]
    out = (a.out or root/'benchmark-results'/('bt12_6-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve()
    out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1', UBSAN_OPTIONS='halt_on_error=1')

    def run(cmd, label):
        log = out/(label+'.log')
        with log.open('w') as f:
            subprocess.run(list(map(str,cmd)), stdout=f, stderr=subprocess.STDOUT, check=True, env=env)
        return log.read_text().splitlines()

    build = out/'build'
    cmake = ['cmake','-S',root,'-B',build,f'-DCMAKE_C_COMPILER={a.cc}',
             '-DCMAKE_BUILD_TYPE='+('Debug' if a.sanitizers else 'Release'),
             '-DBREEZE_BUILD_TESTS=ON','-DBREEZE_BUILD_EXAMPLES=ON','-DBREEZE_BUILD_BENCHMARKS=OFF',
             '-DBREEZE_ENABLE_TRACE='+('ON' if a.sanitizers else 'OFF'),'-DBREEZE_ENABLE_LTO=OFF',
             '-DBREEZE_ENABLE_SANITIZERS='+('ON' if a.sanitizers else 'OFF')]
    run(cmake,'configure')
    run(['cmake','--build',build,'--parallel','4'],'build')
    run(['ctest','--test-dir',build,'--output-on-failure'],'ctest')
    print('Production CTest suite PASS',flush=True)
    sources = [(root/'benchmarks'/n).resolve() for n in ('bench_combined_12_6.c','bt11p4_4_pool.c','bt11p4_4_pool.h','../examples/selector_npc_model.h')]
    flags = ['-std=c17','-D_GNU_SOURCE','-Wall','-Wextra','-Wpedantic','-Wconversion','-Wshadow','-Werror']
    flags += ['-O1','-g','-DBREEZE_ENABLE_TRACE=1','-fsanitize=address,undefined','-fno-omit-frame-pointer'] if a.sanitizers else ['-O3','-DNDEBUG']
    exe = out/'bench'
    run([a.cc,*flags,'-I',root/'include',*sources[:2],build/'libbreeze.a','-pthread','-lm','-o',exe],'compile')
    files = sources + list((root/'src').glob('*.[ch]')) + list((root/'include').glob('*.h')) + [root/'CMakeLists.txt',Path(__file__).resolve()]
    files += list((root/'tests').glob('*.c')) + [root/'tests/CMakeLists.txt',root/'examples/CMakeLists.txt']
    count,frames,warmup,repeats = (257,24,5,1) if a.verify_only else (a.count,a.frames,a.warmup,a.repeats)
    block = min(a.block,7) if a.verify_only else a.block
    topologies = ('npc',)
    (out/'metadata.json').write_text(json.dumps(dict(options=vars(a),flags=flags,cmake=cmake,affinity=sorted(os.sched_getaffinity(0)),
        effective=dict(count=count,frames=frames,warmup=warmup,repeats=repeats,block=block,topologies=topologies),
        compiler=run([a.cc,'--version'],'compiler'),fingerprints={str(f.relative_to(root)):hashlib.sha256(f.read_bytes()).hexdigest() for f in files}),default=str,indent=2))
    for cmd in (['lscpu'],['powerprofilesctl','get']):
        try: run(cmd,cmd[0])
        except (OSError,subprocess.CalledProcessError): pass
    rows,samples = [],[]
    for topology in topologies:
        oracles = {}
        for workload in WORKLOADS:
            oracle = None
            for rep in range(repeats):
                for mode in MODES[rep%2:]+MODES[:rep%2]:
                    lines = run([exe,count,frames,warmup,workload,mode,block,topology,
                                 'verify' if a.verify_only else 'measure',*cpus],f'{topology}-{workload}-{rep}-{mode}')
                    mem = tuple(map(int,lines[0].split(',')))
                    final = tuple(map(int,lines[-1].split(',')))
                    trace = [tuple(map(int,line.split(','))) for line in lines[1:-1]]
                    if len(mem)!=len(MEMORY) or len(final)!=8 or len(trace)!=frames+warmup or any(len(s)!=8 or s[0]!=i or not 0<=s[5]<=count for i,s in enumerate(trace)):
                        raise RuntimeError('invalid output')
                    semantic = ([(s[0],s[1],s[5],s[6],s[7]) for s in trace],final)
                    if oracle is None: oracle = (mem,semantic)
                    if (mem,semantic)!=oracle: raise RuntimeError(f'semantic or memory mismatch: {topology}/{workload}/{rep}/{mode}')
                    measured = trace[warmup:]
                    base = dict(topology=topology,workload=workload,repeat=rep,mode=mode,count=count,participants=1 if mode=='serial' else len(cpus))
                    row = dict(**base,**dict(zip(MEMORY,mem)),application_hash=final[0],destruction_hash=final[1],rng_draws=final[2],combat_scores=final[3],idle_scores=final[4],attack_entries=final[5],idle_entries=final[6],cancellations=final[7],evaluations=sum(s[5] for s in measured))
                    row['steady_bytes'] = sum(row[k] for k in ('population_bytes','tree_retained','scheduler_retained','selection_bytes','result_bytes'))
                    for name,col in [('schedule',2),('total',3),('cpu',4)]:
                        row.update({f'{name}_{k}_ns':v for k,v in stats([s[col] for s in measured]).items()})
                    row['execution_mean_ns'] = statistics.mean(s[3]-s[2] for s in measured)
                    row['aggregate_cpu_to_wall'] = sum(s[4] for s in measured)/sum(s[3] for s in measured)
                    rows.append(row)
                    samples.extend(dict(**base,step=s[0],frame=s[1],warmup=int(s[0]<warmup),schedule_ns=s[2],total_ns=s[3],cpu_ns=s[4],due=s[5],selection_hash=s[6],status_hash=s[7]) for s in trace)
            oracles[workload]=oracle[1]
            print(f'{topology}/{workload}: exact semantic digests PASS',flush=True)
        if not all(oracles['full'][1][2:]):
            raise RuntimeError('full workload did not exercise all selector families and cancellation')
    summary=[]
    for topology in topologies:
        for workload in WORKLOADS:
            for mode in MODES:
                subset=[r for r in rows if (r['topology'],r['workload'],r['mode'])==(topology,workload,mode)]
                summary.append(dict(topology=topology,workload=workload,mode=mode,**{k:statistics.median(r[k] for r in subset) for k in subset[0] if k.endswith('_ns') or k in (*MEMORY,'steady_bytes','evaluations','aggregate_cpu_to_wall')},worst_total_ns=max(r['total_max_ns'] for r in subset)))
    for name,data in [('raw',rows),('samples',samples),('summary',summary)]:
        with (out/(name+'.csv')).open('w',newline='') as f:
            w=csv.DictWriter(f,fieldnames=list(data[0])); w.writeheader(); w.writerows(data)
    print(f'{len(rows)} runs: exact selection, status, application and destruction digests PASS\n{out}')


if __name__=='__main__':
    main()
