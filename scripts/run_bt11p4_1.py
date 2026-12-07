#!/usr/bin/env python3
"""Persistent pthread workers, static contiguous ranges; GCC/Linux only."""
import argparse
import csv
import datetime
import hashlib
import json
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
    p.add_argument('--workers', nargs='+', type=int, default=[1, 2, 4])
    p.add_argument('--counts', nargs='+', type=int, default=[1000, 10000, 100000])
    p.add_argument('--repeats', type=int, default=3)
    p.add_argument('--quick', action='store_true')
    p.add_argument('--sanitizers', action='store_true')
    p.add_argument('--tsan', action='store_true')
    p.add_argument('--verify-only', action='store_true')
    p.add_argument('--out', type=Path)
    a = p.parse_args()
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
    fingerprints = json.loads((root/'scripts/bt11p4_1-fingerprints.json').read_text())
    for name, digest in fingerprints.items():
        if hashlib.sha256((root/name).read_bytes()).hexdigest() != digest:
            raise RuntimeError(f'fingerprint mismatch: {name}')
    out = (a.out or root/'benchmark-results'/('bt11p4_1-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve()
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
    run([*flags,src/'bt11p4_1_pool_check.c',src/'bt11p4_1_pool.c','-o',out/'pool-check'],'pool-check-compile')
    run([out/'pool-check'],'pool-check')
    common = [*flags,'-I',root/'include','-I',root/'src','-DBT11P3C_LAYOUT=2','-include',src/'bt11p3c_model.h']
    core = [src/'bt11p2_specialized.c',src/'bt11p2c.c',src/'bt11p3a_storage.c',build/'libbreeze.a','-lm']
    if not a.tsan:
        for check in ('bt11p3a_check','bt11p3c_check'):
            run([*common,src/(check+'.c'),*core,'-o',out/check],check+'-compile')
            run([out/check],check)
        if 'transcript,eda41eb3c1c2b1db' not in (out/'bt11p3c_check.log').read_text():
            raise RuntimeError('differential transcript mismatch')
    run([*common,src/'bt11p4_1_parallel_check.c',src/'bt11p4_1_pool.c',*core,'-o',out/'parallel-check'],'parallel-check-compile')
    run([out/'parallel-check'],'parallel-check')
    exe = out/'bench'
    run([*common,src/'bench_parallel_4_1.c',src/'bt11p4_1_pool.c',*core,'-o',exe],'bench-compile')
    digests = {}
    def measure(n, sweeps, phase, mode, workers, rep, prefix):
        cpus = a.cpus[:workers] if mode == 'pool' else a.cpus[:1]
        name = f'{prefix}-{n}-{phase}-{mode}-{workers}-{rep}'
        run([exe,n,sweeps,mode,*cpus], name, {'BREEZE_PHASE':phase})
        records = [line.split(',')[1:] for line in (out/(name+'.log')).read_text().splitlines() if line.startswith('result,')]
        if len(records)!=1 or len(records[0])!=8: raise RuntimeError('missing result: '+name)
        count, ticks, warmup, wall, cpu, status, app, destruction = map(int, records[0])
        if (count,ticks,warmup)!=(n,sweeps,256) or wall<=0 or cpu<=0: raise RuntimeError('invalid result: '+name)
        d = (status,app,destruction)
        if digests.setdefault((n,sweeps,phase),d)!=d: raise RuntimeError('checksum mismatch: '+name)
        return dict(count=n,phase=phase,mode=mode,workers=workers,cpus=' '.join(map(str,cpus)),repeat=rep,sweeps=ticks,warmup=warmup,elapsed_ns=wall,cpu_ns=cpu,update_ns=wall/ticks,ns_per_agent=wall/(n*ticks),cpu_ns_per_agent=cpu/(n*ticks),effective_cpus=cpu/wall,checksum=status,application_checksum=app,destruction_checksum=destruction)
    for n in (1, 257):
        for phase in ('correlated','decorrelated'):
            measure(n,32,phase,'serial',1,0,'verify')
            for w in a.workers: measure(n,32,phase,'pool',w,0,'verify')
    print('Partition, repeated dispatch and serial/parallel checksum checks passed',flush=True)
    if a.verify_only: return
    rows = []
    rng = random.Random(0x9e3779b9)
    modes = [('serial',1)]+[('pool',w) for w in a.workers]
    for n in ([1000] if a.quick else a.counts):
        sweeps = 32 if a.quick else min(65000,max(20,2000000//n))
        for rep in range(a.repeats):
            phases = ['correlated','decorrelated']; rng.shuffle(phases)
            for phase in phases:
                for mode,w in modes[rep%len(modes):]+modes[:rep%len(modes)]:
                    rows.append(measure(n,sweeps,phase,mode,w,rep,'timing'))
    write_csv(out/'raw.csv',rows)
    groups = {}
    for r in rows: groups.setdefault((r['count'],r['phase'],r['mode'],r['workers']),{})[r['repeat']] = r
    summary = []
    for (n,phase,mode,w),group in groups.items():
        med = statistics.median(r['update_ns'] for r in group.values())
        base = groups[(n,phase,'serial',1)]
        ratios = [base[k]['update_ns']/r['update_ns'] for k,r in group.items()]
        speedup = statistics.median(ratios)
        spread = 100*(max(ratios)-min(ratios))/speedup
        summary.append(dict(count=n,phase=phase,mode=mode,workers=w,repetitions=len(group),median_update_ns=med,median_ns_per_agent=med/n,median_cpu_ns_per_agent=statistics.median(r['cpu_ns_per_agent'] for r in group.values()),median_effective_cpus=statistics.median(r['effective_cpus'] for r in group.values()),paired_speedup=speedup,parallel_efficiency=speedup/w,frame_budget_pct=med*60/1e7,speedup_spread_pct=spread,classification='SMOKE' if len(group)<3 else 'NOISY' if spread>5 else 'STABLE'))
    write_csv(out/'summary.csv',summary)
    print(f'{len(rows)} timing records, checksum validation passed: {out}',flush=True)


if __name__ == '__main__': main()
