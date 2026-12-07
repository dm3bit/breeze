#!/usr/bin/env python3
"""Compare constant state offsets with earlier specialization variants; no production changes."""
import argparse
import csv
import datetime
import hashlib
import json
import os
from pathlib import Path
import platform
import random
import statistics
import subprocess

MODES = ['advanced', 'specialized', 'callbacks', 'constants', 'offsets']
ORDERS = ['sequential', 'shuffled']
FIELDS = ['workload','count','order','sweeps','warmup','elapsed_ns','ns_per_agent','checksum','nodes','state_bytes','context_bytes']

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def command(args, log):
    with log.open('w') as f:
        try:
            subprocess.run([str(a) for a in args], stdout=f, stderr=subprocess.STDOUT, check=True)
        except subprocess.CalledProcessError as e:
            raise RuntimeError(f"command failed; see {log}") from e

def read_result(path):
    lines = path.read_text().splitlines()
    rows = [line.split(',')[1:] for line in lines if line.startswith('result,')]
    if len(rows) != 1 or len(rows[0]) != len(FIELDS):
        raise RuntimeError(f'invalid result: {path}')
    return dict(zip(FIELDS, rows[0])), [line.split(',')[1:] for line in lines if line.startswith('counter,')]

def write_csv(path, fields, rows):
    with path.open('w', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=fields)
        writer.writeheader(); writer.writerows(rows)

def analyze(out):
    manifest = json.loads((out/'manifest.json').read_text())
    raw, counters = [], []
    for job in manifest:
        path = out/job['log']
        if not path.exists():
            raise RuntimeError(f'missing run: {path}')
        row, events = read_result(path)
        for key in ('workload','count','order','sweeps'):
            if str(job[key]) != row[key]: raise RuntimeError(f'mismatched {key}: {path}')
        if job['kind']=='timing': raw.append({'repeat':job['repeat'], **row})
        else:
            for name, value, enabled, running, per_agent in events:
                counters.append(dict(workload=row['workload'],count=row['count'],order=row['order'],event=name,
                    raw=value,time_enabled=enabled,time_running=running,running_fraction=int(running)/int(enabled),scaled_per_agent=per_agent))
    write_csv(out/'raw.csv',['repeat',*FIELDS],raw)
    write_csv(out/'counters.csv',['workload','count','order','event','raw','time_enabled','time_running','running_fraction','scaled_per_agent'],counters)
    groups={}
    for row in raw: groups.setdefault((row['workload'],int(row['count']),row['order']),[]).append(row)
    result=[]
    for (mode,count,order),rows in sorted(groups.items()):
        samples=[float(r['ns_per_agent']) for r in rows]; med=statistics.median(samples)
        if len({r['checksum'] for r in rows})!=1: raise RuntimeError(f'nondeterministic checksum {mode} {count} {order}')
        spread=(max(samples)-min(samples))/med*100 if med else 0
        result.append(dict(workload=mode,count=count,order=order,repetitions=len(samples),median_ns=med,
                           min_ns=min(samples),max_ns=max(samples),spread_pct=spread,frame_ms=med*count/1e6,
                           frame_budget_pct=med*count/1e9*60*100,classification='SMOKE' if len(samples)<3 else 'NOISY' if spread>5 else 'STABLE'))
    write_csv(out/'summary.csv',['workload','count','order','repetitions','median_ns','min_ns','max_ns','spread_pct','frame_ms','frame_budget_pct','classification'],result)
    paired=[]
    lookup={(r['workload'],r['count'],r['order'],r['repeat']):float(r['ns_per_agent']) for r in raw}
    comparisons=[('specialized','advanced'),('callbacks','specialized'),('constants','callbacks'),('constants','advanced'),('offsets','constants'),('offsets','advanced')]
    for count in sorted({r['count'] for r in raw},key=int):
        for order in ORDERS:
            for candidate,reference in comparisons:
                ratios=[lookup[candidate,count,order,r]/lookup[reference,count,order,r]
                        for r in sorted({x['repeat'] for x in raw})]
                med=statistics.median(ratios)
                paired.append(dict(comparison=f'{candidate}/{reference}',count=count,order=order,
                                   median_ratio=med,spread_pct=(max(ratios)-min(ratios))/med*100,repetitions=len(ratios)))
        for mode in MODES:
            ratios=[lookup[mode,count,'shuffled',r]/lookup[mode,count,'sequential',r]
                    for r in sorted({x['repeat'] for x in raw})]
            med=statistics.median(ratios)
            paired.append(dict(comparison=f'{mode}:shuffled/sequential',count=count,order='both',
                               median_ratio=med,spread_pct=(max(ratios)-min(ratios))/med*100,repetitions=len(ratios)))
    write_csv(out/'ratios.csv',['comparison','count','order','median_ratio','spread_pct','repetitions'],paired)
    for count in {r['count'] for r in raw}:
        for order in ORDERS:
            matched=[r for r in raw if r['count']==count and r['order']==order]
            if len({(r['sweeps'],r['checksum'],r['state_bytes'],r['context_bytes']) for r in matched})!=1:
                raise RuntimeError('matched specialized checksum or layout differs')
    print(f'{len(raw)} timing runs, {len(result)} summary rows, {len(counters)} available counter records: {out}')

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--cc',default='gcc'); p.add_argument('--cpu',type=int,default=0)
    p.add_argument('--repeats',type=int,default=4); p.add_argument('--counts',nargs='+',type=int,default=[1000,10000,100000])
    p.add_argument('--large',action='store_true',help='include one million agents (high memory and warmup cost)')
    p.add_argument('--quick',action='store_true'); p.add_argument('--no-counters',action='store_true')
    p.add_argument('--out',type=Path); p.add_argument('--analyze',type=Path)
    args=p.parse_args()
    if args.analyze: analyze(args.analyze); return
    if args.cpu not in os.sched_getaffinity(0): p.error('CPU not in allowed affinity mask')
    if args.repeats<1: p.error('repeats must be positive')
    counts=sorted(set(([1000] if args.quick else args.counts)+([1000000] if args.large else [])))
    if any(c<1 or c>1000000 for c in counts): p.error('counts must be in 1..1000000')
    root=Path(__file__).resolve().parents[1]
    fingerprints=json.loads((root/'scripts/bt11p2-fingerprints.json').read_text())
    for name, expected in fingerprints.items():
        if sha(root/name)!=expected: raise RuntimeError(f'BT11 baseline fingerprint mismatch: {name}')
    experimental=json.loads((root/'scripts/bt11p2c-fingerprints.json').read_text())
    for name, expected in experimental.items():
        if sha(root/name)!=expected: raise RuntimeError(f'BT11P.2c experimental fingerprint mismatch: {name}')
    out=(args.out or root/'benchmark-results'/('bt11p2c-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve()
    out.mkdir(parents=True,exist_ok=False)
    build=out/'build'; exe=out/'bench_specialized'
    command(['cmake','-S',root,'-B',build,'-DCMAKE_BUILD_TYPE=Release',f'-DCMAKE_C_COMPILER={args.cc}',
             '-DCMAKE_C_FLAGS_RELEASE=-O3 -DNDEBUG','-DBREEZE_BUILD_TESTS=OFF','-DBREEZE_BUILD_EXAMPLES=OFF',
             '-DBREEZE_BUILD_BENCHMARKS=OFF','-DBREEZE_ENABLE_TRACE=OFF','-DBREEZE_ENABLE_LTO=OFF','-DBREEZE_ENABLE_SANITIZERS=OFF'],out/'configure.log')
    command(['cmake','--build',build,'--parallel','4'],out/'build.log')
    sources=['benchmarks/bench_specialized_c.c','benchmarks/bt11p1_leaf.c','benchmarks/bt11p1_leaf.h','benchmarks/bt106_guard_model.h','benchmarks/bt11p2_specialized.c','benchmarks/bt11p2_specialized.h','benchmarks/bt11p2c_check.c','benchmarks/bt11p2c.c','benchmarks/bt11p2c.h','benchmarks/bt11p2c_offsets.inc']
    flags=[args.cc,'-std=c17','-O3','-DNDEBUG','-Wall','-Wextra','-Wpedantic','-Wconversion','-Wshadow','-Werror','-I',root/'include','-I',root/'src']
    cc_args=[*flags,root/sources[0],root/sources[1],root/sources[4],root/sources[7],build/'libbreeze.a','-lm','-o',exe]
    command(cc_args,out/'compile.log')
    command([*flags,'-c',root/sources[7],'-o',out/'specialized_b.o'],out/'object-compile.log')
    command(['nm','-S','--size-sort',out/'specialized_b.o'],out/'symbols.log')
    command([*flags,'-c',root/sources[4],'-o',out/'specialized_a.o'],out/'baseline-object-compile.log')
    command(['nm','-S','--size-sort',out/'specialized_a.o'],out/'baseline-symbols.log')
    command(['objdump','-dr',out/'specialized_b.o'],out/'disassembly.log')
    command(['size',out/'specialized_a.o',out/'specialized_b.o'],out/'code-size.log')
    check=out/'check_specialized'
    command([*flags,root/sources[6],root/sources[4],root/sources[7],build/'libbreeze.a','-lm','-o',check],out/'check-compile.log')
    command([check],out/'check.log')
    # A trace-enabled independent build verifies exact event ordering.
    tb=out/'build-trace'
    command(['cmake','-S',root,'-B',tb,'-DCMAKE_BUILD_TYPE=Release',f'-DCMAKE_C_COMPILER={args.cc}',
        '-DBREEZE_BUILD_TESTS=OFF','-DBREEZE_BUILD_EXAMPLES=OFF','-DBREEZE_BUILD_BENCHMARKS=OFF',
        '-DBREEZE_ENABLE_TRACE=ON','-DBREEZE_ENABLE_LTO=OFF','-DBREEZE_ENABLE_SANITIZERS=OFF'],out/'trace-configure.log')
    command(['cmake','--build',tb,'--parallel','4'],out/'trace-build.log')
    tc=out/'check_trace'
    command([*flags,'-DBREEZE_ENABLE_TRACE=1',root/sources[6],root/sources[4],root/sources[7],tb/'libbreeze.a','-lm','-o',tc],out/'trace-compile.log')
    command([tc],out/'trace-check.log')
    metadata=dict(compiler=subprocess.check_output([args.cc,'--version'],text=True),platform=platform.platform(),cpu=args.cpu,
                  binary_sha256=sha(exe),production_fingerprints=fingerprints,benchmark_fingerprints={s:sha(root/s) for s in sources},
                  compile_command=list(map(str,cc_args)),counts=counts,repeats=args.repeats,quick=args.quick)
    for key,path in [('cpuinfo','/proc/cpuinfo'),('perf_event_paranoid','/proc/sys/kernel/perf_event_paranoid'),
                     ('governor',f'/sys/devices/system/cpu/cpu{args.cpu}/cpufreq/scaling_governor'),('epp',f'/sys/devices/system/cpu/cpu{args.cpu}/cpufreq/energy_performance_preference'),('no_turbo','/sys/devices/system/cpu/intel_pstate/no_turbo'),('core_type',f'/sys/devices/system/cpu/cpu{args.cpu}/topology/core_type')]:
        try: metadata[key]=Path(path).read_text()
        except OSError: pass
    (out/'metadata.json').write_text(json.dumps(metadata,indent=2))
    jobs=[]
    for rep in range(1,args.repeats+1):
        cases=[(m,c,o) for c in counts for o in ORDERS for m in MODES]
        random.Random(11601+rep).shuffle(cases)
        for m,c,o in cases:
            # Same sweeps for matched condition comparisons, enough work for small populations.
            sweeps=max(8,(2000000+c-1)//c)
            if args.quick: sweeps=32
            jobs.append(dict(kind='timing',repeat=rep,workload=m,count=c,order=o,sweeps=sweeps,log=f'timing-{rep}-{m}-{c}-{o}.log'))
    if not args.no_counters:
        c=max(counts)
        for o in ORDERS:
            for m in MODES:
                sweeps=32 if args.quick else max(16,(4000000+c-1)//c)
                jobs.append(dict(kind='counters',repeat=0,workload=m,count=c,order=o,sweeps=sweeps,log=f'counters-{m}-{c}-{o}.log'))
    (out/'manifest.json').write_text(json.dumps(jobs,indent=2))
    for i,j in enumerate(jobs,1):
        print(f'{i}/{len(jobs)} {j["log"]}',flush=True)
        command(['taskset','-c',args.cpu,exe,j['workload'],j['count'],j['order'],j['sweeps'],j['kind']],out/j['log'])
    analyze(out)

if __name__=='__main__': main()
