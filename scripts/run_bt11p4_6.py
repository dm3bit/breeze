#!/usr/bin/env python3
"""Multithreaded acceptance: generic and specialized, throughput and frame latency; GCC/Linux benchmark."""
import argparse
import csv
import datetime
import hashlib
import json
import math
import os
from pathlib import Path
import random
import statistics
import subprocess


def write_csv(path, rows):
    with path.open('w', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--cc', default='gcc')
    p.add_argument('--cpus', nargs='+', type=int, required=True,
                   help='ordered logical CPUs; serial/coordinator use first, workers use prefix')
    p.add_argument('--workers', nargs='+', type=int, default=[4, 6])
    p.add_argument('--counts', nargs='+', type=int, default=[1000, 10000, 50000, 100000])
    p.add_argument('--blocks', nargs='+', type=int, default=[1024])
    p.add_argument('--sweeps', type=int, default=512)
    p.add_argument('--latency-sweeps', type=int, default=512)
    p.add_argument('--repeats', type=int, default=3)
    p.add_argument('--quick', action='store_true')
    p.add_argument('--sanitizers', action='store_true')
    p.add_argument('--tsan', action='store_true')
    p.add_argument('--verify-only', action='store_true')
    p.add_argument('--out', type=Path)
    a = p.parse_args()
    if not 1 <= a.sweeps <= 65000 or not 1 <= a.latency_sweeps <= 65000 or len(a.blocks)!=1 or not 1<=a.blocks[0]<=999999 or a.blocks[0]%8:
        p.error('invalid sweeps or blocks')
    if len(set(a.cpus)) != len(a.cpus) or not set(a.cpus) <= os.sched_getaffinity(0):
        p.error('CPUs must be distinct and allowed')
    if min(*a.workers, *a.counts, a.repeats) < 1 or max(a.counts) > 1000000 or max(a.workers) > len(a.cpus):
        p.error('invalid counts/workers/repeats or insufficient CPUs')
    if len(set(a.workers)) != len(a.workers) or len(set(a.counts)) != len(a.counts):
        p.error('duplicate worker/count values')
    if a.sanitizers and a.tsan:
        p.error('ASan/UBSan and TSan must run separately')
    if (a.sanitizers or a.tsan) and not a.verify_only:
        p.error('sanitizers require --verify-only; never benchmark instrumented binaries')
    root = Path(__file__).resolve().parents[1]
    src = root/'benchmarks'
    fingerprints = json.loads((root/'scripts/bt11p4_6-fingerprints.json').read_text())
    for name, digest in fingerprints.items():
        if hashlib.sha256((root/name).read_bytes()).hexdigest() != digest:
            raise RuntimeError(f'fingerprint mismatch: {name}')
    out = (a.out or root/'benchmark-results'/('bt11p4_6-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve()
    out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1', UBSAN_OPTIONS='halt_on_error=1', TSAN_OPTIONS='halt_on_error=1')
    def run(cmd, name, extra=None):
        with (out/(name+'.log')).open('w') as f:
            subprocess.run(list(map(str, cmd)), stdout=f, stderr=subprocess.STDOUT, check=True, env=dict(env, **(extra or {})), timeout=600)
    topology = {}
    for cpu in a.cpus:
        base = Path(f'/sys/devices/system/cpu/cpu{cpu}')
        topology[cpu] = {}
        for field in ('topology/core_id', 'topology/physical_package_id', 'topology/thread_siblings_list', 'topology/core_type', 'cpufreq/cpuinfo_max_freq', 'cpufreq/scaling_governor', 'cpufreq/energy_performance_preference'):
            try: topology[cpu][field] = (base/field).read_text().strip()
            except OSError: pass
    (out/'metadata.json').write_text(json.dumps(dict(compiler=subprocess.check_output([a.cc,'--version'], text=True), options=vars(a), fingerprints=fingerprints, topology=topology, inherited_affinity=sorted(os.sched_getaffinity(0)), coordinator_cpu=a.cpus[0]), default=str, indent=2))
    os.sched_setaffinity(0, set(a.cpus))
    build = out/'build'
    opts = ['-O3','-DNDEBUG']
    if a.sanitizers: opts = ['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie','-no-pie']
    if a.tsan: opts = ['-O1','-g','-fsanitize=thread','-fno-omit-frame-pointer','-fno-pie','-no-pie']
    cmake_flags = '-fsanitize=thread -fno-omit-frame-pointer -fno-pie' if a.tsan else ''
    run(['cmake','-S',root,'-B',build,f'-DCMAKE_C_COMPILER={a.cc}',f'-DCMAKE_BUILD_TYPE={"Debug" if a.sanitizers or a.tsan else "Release"}',f'-DCMAKE_C_FLAGS={cmake_flags}',f'-DCMAKE_EXE_LINKER_FLAGS={"-no-pie" if a.tsan else ""}','-DBREEZE_BUILD_TESTS=OFF','-DBREEZE_BUILD_EXAMPLES=OFF','-DBREEZE_BUILD_BENCHMARKS=OFF','-DBREEZE_ENABLE_LTO=OFF','-DBREEZE_ENABLE_TRACE=OFF',f'-DBREEZE_ENABLE_SANITIZERS={"ON" if a.sanitizers else "OFF"}'],'configure')
    run(['cmake','--build',build,'--parallel','4'],'build')
    flags = [a.cc,'-D_GNU_SOURCE','-std=c17','-Wall','-Wextra','-Wpedantic','-Wconversion','-Wshadow','-Werror',*opts,'-pthread']
    run([*flags,src/'bt11p4_4_pool_check.c',src/'bt11p4_4_pool.c','-o',out/'pool-check'],'pool-check-compile')
    run([out/'pool-check'],'pool-check')
    common = [*flags,'-I',root/'include','-I',root/'src','-DBT11P3C_LAYOUT=2','-include',src/'bt11p3c_model.h']
    core = [src/'bt11p2_specialized.c',src/'bt11p2c.c',src/'bt11p3a_storage.c',build/'libbreeze.a','-lm']
    for check in ('bt11p3a_check','bt11p3c_check'):
        run([*common,src/(check+'.c'),*core,'-o',out/check],check+'-compile')
        run([out/check],check)
        if check == 'bt11p3c_check' and 'transcript,eda41eb3c1c2b1db' not in (out/(check+'.log')).read_text():
            raise RuntimeError('differential transcript mismatch')
    exes = {}
    allocation_exes = {}
    for variant in ('generic','v6b'):
        flags2 = common + (['-DBT46_GENERIC=1'] if variant=='generic' else [])
        name = variant+'-parallel-check'
        run([*flags2,src/'bt11p4_6_parallel_check.c',src/'bt11p4_4_pool.c',*core,'-o',out/name],name+'-compile')
        run([out/name],name)
        exe = out/(variant+'-bench')
        run([*flags2,src/'bench_parallel_4_6.c',src/'bt11p4_4_pool.c',*core,'-o',exe],variant+'-bench-compile')
        exes[variant]=exe
        if not (a.sanitizers or a.tsan):
            alloc_exe=out/(variant+'-allocation-check')
            wraps=['-Wl,--wrap='+name for name in ('malloc','calloc','realloc','aligned_alloc','free')]
            run([*flags2,'-DBT46_CHECK_ALLOC=1',src/'bench_parallel_4_6.c',src/'bt11p4_4_pool.c',*core,*wraps,'-o',alloc_exe],variant+'-allocation-check-compile')
            allocation_exes[variant]=alloc_exe
    digests = {}
    layouts = {}
    rows = []
    frames = []
    rng = random.Random(0x9e3779b9)
    # Generic parallel uses the same participant count as the largest V6b group.
    modes = [('generic','serial',1),('generic','pool',max(a.workers)),('v6b','serial',1)] + [('v6b','pool',w) for w in a.workers]
    deadline = 1e9 / 60 * .02
    def measure(n,sweeps,phase,variant,mode,w,rep,prefix,latency=False):
        name=f'{prefix}-{n}-{phase}-{variant}-{mode}-{w}-{rep}'
        block=a.blocks[0] if mode=='pool' else 0
        extra=dict(BREEZE_PHASE=phase,BREEZE_BLOCK=str(block) if block else '',BREEZE_LATENCY='1' if latency else '0')
        run([exes[variant],n,sweeps,mode,*a.cpus[:w]],name,extra)
        lines=(out/(name+'.log')).read_text().splitlines()
        rec=[line.split(',')[1:] for line in lines if line.startswith('result,')]
        align=[line.split(',')[1:] for line in lines if line.startswith('alignment,')]
        layout=[line.split(',')[1:] for line in lines if line.startswith('layout,')]
        if len(rec)!=1 or len(rec[0])!=8 or align!=[['0','0']] or len(layout)!=1 or len(layout[0])!=3:
            raise RuntimeError('invalid layout or result '+name)
        stride,cold,context=map(int,layout[0])
        if cold or context!=120 or stride<=0 or (variant=='v6b' and stride!=192) or (stride*max(block,8))%64:
            raise RuntimeError('invalid stride '+name)
        if layouts.setdefault(variant,stride)!=stride: raise RuntimeError('inconsistent instance stride '+name)
        count,ticks,warmup,wall,cpu,status,app,destroy=map(int,rec[0])
        if (count,ticks,warmup)!=(n,sweeps,256) or wall<=0 or cpu<=0: raise RuntimeError('invalid record '+name)
        if digests.setdefault((n,sweeps,phase),(status,app,destroy))!=(status,app,destroy): raise RuntimeError('checksum mismatch '+name)
        samples=[tuple(map(int,line.split(',')[1:])) for line in lines if line.startswith('frame,')]
        if latency:
            if len(samples)!=sweeps or any(i!=j or value<=0 for j,(i,value) in enumerate(samples)) or sum(value for _,value in samples)>wall:
                raise RuntimeError('invalid latency samples '+name)
        elif samples: raise RuntimeError('unexpected latency samples '+name)
        row=dict(count=n,phase=phase,variant=variant,mode=mode,workers=w,repeat=rep,measurement='latency' if latency else 'throughput',sweeps=ticks,warmup=warmup,block=block,instance_bytes=stride,context_bytes=context,total_bytes=n*(stride+context),elapsed_ns=wall,cpu_ns=cpu,update_ns=wall/ticks,ns_per_agent=wall/(n*ticks),cpu_ns_per_agent=cpu/(n*ticks),effective_cpus=cpu/wall,checksum=status,application_checksum=app,destruction_checksum=destroy)
        if prefix=='latency' and latency:
            for i,value in samples:
                frames.append(dict(count=n,phase=phase,variant=variant,mode=mode,workers=w,repeat=rep,frame=i,latency_ns=value))
        return row
    for n in (1,257,a.blocks[0]+1):
        for phase in ('correlated','decorrelated'):
            for variant in exes:
                for mode,w in [('serial',1),('pool',max(a.workers))]:
                    for latency in (False,True):
                        measure(n,32,phase,variant,mode,w,0,'verify-latency' if latency else 'verify',latency)
    for variant,exe in allocation_exes.items():
        for phase in ('correlated','decorrelated'):
            for mode,w in [('serial',1),('pool',max(a.workers))]:
                name=f'alloc-{variant}-{phase}-{mode}-{w}'
                run([exe,257,32,mode,*a.cpus[:w]],name,dict(BREEZE_PHASE=phase,BREEZE_BLOCK=str(a.blocks[0]),BREEZE_LATENCY='1'))
                lines=(out/(name+'.log')).read_text().splitlines()
                if 'allocation-check,PASS' not in lines: raise RuntimeError('allocation verification missing '+name)
                rec=[line.split(',')[1:] for line in lines if line.startswith('result,')]
                if len(rec)!=1 or tuple(map(int,rec[0][-3:]))!=digests[(257,32,phase)]: raise RuntimeError('allocation check checksum mismatch '+name)
    if a.verify_only: return
    for n in ([1000] if a.quick else a.counts):
        for rep in range(a.repeats):
            configs=[(phase,*m) for phase in ('correlated','decorrelated') for m in modes]
            rng.shuffle(configs)
            # Separate processes for aggregate timing and latency samples, with
            # identical warmup/input and deterministic, interleaved run order.
            for phase,variant,mode,w in configs:
                for latency in (False,True) if rep%2==0 else (True,False):
                    sweeps=32 if a.quick else (a.latency_sweeps if latency else a.sweeps)
                    rows.append(measure(n,sweeps,phase,variant,mode,w,rep,'latency' if latency else 'timing',latency))
    write_csv(out/'raw.csv',rows)
    write_csv(out/'frames.csv',frames)
    groups={}
    for row in rows:
        if row['measurement']=='throughput':
            groups.setdefault((row['count'],row['phase'],row['variant'],row['mode'],row['workers']),{})[row['repeat']]=row
    summary=[]
    for (n,phase,variant,mode,w),group in groups.items():
        base=groups[(n,phase,'generic','serial',1)]
        own=groups[(n,phase,variant,'serial',1)]
        same_topology=groups.get((n,phase,'generic',mode,w))
        ratios=[own[k]['update_ns']/row['update_ns'] for k,row in group.items()]
        speed=statistics.median(ratios)
        spread=100*(max(ratios)-min(ratios))/speed
        med=statistics.median(row['update_ns'] for row in group.values())
        summary.append(dict(count=n,phase=phase,variant=variant,mode=mode,workers=w,repetitions=len(group),median_update_ns=med,median_cpu_ns_per_agent=statistics.median(row['cpu_ns_per_agent'] for row in group.values()),median_effective_cpus=statistics.median(row['effective_cpus'] for row in group.values()),paired_speedup_vs_generic_serial=statistics.median(base[k]['update_ns']/row['update_ns'] for k,row in group.items()),paired_speedup_vs_own_serial=speed,paired_speedup_vs_generic_same_workers=(statistics.median(same_topology[k]['update_ns']/row['update_ns'] for k,row in group.items()) if same_topology else ''),paired_cpu_ratio_vs_own_serial=statistics.median(row['cpu_ns']/own[k]['cpu_ns'] for k,row in group.items()),speedup_spread_pct=spread,classification='REFERENCE' if mode=='serial' else 'SMOKE' if len(group)<3 else 'NOISY' if spread>5 else 'STABLE',frame_budget_pct=med*60/1e7))
    write_csv(out/'summary.csv',summary)
    frame_groups={}
    for frame in frames:
        key=tuple(frame[k] for k in ('count','phase','variant','mode','workers'))
        frame_groups.setdefault(key,{}).setdefault(frame['repeat'],[]).append(frame['latency_ns'])
    def distribution(samples):
        ordered=sorted(samples)
        def percentile(q): return ordered[math.ceil(q*len(ordered))-1]
        misses=sum(value>deadline for value in ordered)
        return dict(samples=len(ordered),mean_ns=statistics.mean(ordered),p50_ns=percentile(.5),p95_ns=percentile(.95),p99_ns=percentile(.99),max_ns=ordered[-1],stddev_ns=statistics.pstdev(ordered),deadline_ns=deadline,deadline_misses=misses,deadline_miss_pct=100*misses/len(ordered))
    latency_runs=[]; latency_summary=[]
    for key,group in frame_groups.items():
        labels=dict(zip(('count','phase','variant','mode','workers'),key))
        for rep,samples in group.items():
            latency_runs.append(dict(**labels,repeat=rep,**distribution(samples)))
        pooled=[value for samples in group.values() for value in samples]
        latency_summary.append(dict(**labels,repetitions=len(group),**distribution(pooled)))
    write_csv(out/'latency_runs.csv',latency_runs)
    write_csv(out/'latency_summary.csv',latency_summary)
    print(f'{len(rows)} timing records, {len(frames)} frame samples, checksum validation passed: {out}',flush=True)

if __name__=='__main__': main()
