#!/usr/bin/env python3
"""Coordinator participation and population alignment; GCC/Linux benchmark."""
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
    p.add_argument('--counts', nargs='+', type=int, default=[100000])
    p.add_argument('--blocks', nargs='+', type=int, default=[512])
    p.add_argument('--sweeps', type=int, default=512)
    p.add_argument('--empty-sweeps', type=int, default=4096)
    p.add_argument('--repeats', type=int, default=3)
    p.add_argument('--quick', action='store_true')
    p.add_argument('--sanitizers', action='store_true')
    p.add_argument('--tsan', action='store_true')
    p.add_argument('--verify-only', action='store_true')
    p.add_argument('--out', type=Path)
    a = p.parse_args()
    if not 1 <= a.sweeps <= 65000 or len(a.blocks)!=1 or not 1<=a.blocks[0]<=1000000 or not 1<=a.empty_sweeps<=65000:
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
    fingerprints = json.loads((root/'scripts/bt11p4_4-fingerprints.json').read_text())
    for name, digest in fingerprints.items():
        if hashlib.sha256((root/name).read_bytes()).hexdigest() != digest:
            raise RuntimeError(f'fingerprint mismatch: {name}')
    out = (a.out or root/'benchmark-results'/('bt11p4_4-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve()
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
    if not a.tsan:
        for check in ('bt11p3a_check','bt11p3c_check'):
            run([*common,src/(check+'.c'),*core,'-o',out/check],check+'-compile')
            run([out/check],check)
        if 'transcript,eda41eb3c1c2b1db' not in (out/'bt11p3c_check.log').read_text():
            raise RuntimeError('differential transcript mismatch')
    run([*common,src/'bt11p4_4_parallel_check.c',src/'bt11p4_4_pool.c',*core,'-o',out/'parallel-check'],'parallel-check-compile')
    for policy in ('static','weighted','dynamic'):
        for part in (0,1):
            run([out/'parallel-check'], f'parallel-check-{policy}-{part}', {'BREEZE_CHECK_POLICY':policy,'BREEZE_PARTICIPATE':str(part)})
    exe = out/'bench'
    run([*common,src/'bench_parallel_4_4.c',src/'bt11p4_4_pool.c',*core,'-o',exe],'bench-compile')
    digests = {}
    rows = []
    empty_rows = []
    rng = random.Random(0x9e3779b9)
    modes = [('serial',1,0,0)] + [('pool',w,part,z) for w in a.workers for part in (0,1) for z in (0,1)]
    def measure(n, sweeps, phase, mode, w, part, aligned, rep, prefix):
        name=f'{prefix}-{n}-{phase}-{mode}-{w}-{part}-{aligned}-{rep}'
        extra=dict(BREEZE_PHASE=phase,BREEZE_BLOCK=str(a.blocks[0]) if mode=='pool' else '',BREEZE_WEIGHTS='',BREEZE_PROFILE='0',BREEZE_PARTICIPATE=str(part),BREEZE_ALIGNED=str(aligned),BREEZE_EMPTY='0')
        run([exe,n,sweeps,mode,*a.cpus[:w]],name,extra)
        lines=(out/(name+'.log')).read_text().splitlines()
        rec=[line.split(',')[1:] for line in lines if line.startswith('result,')]
        align=[line.split(',')[1:] for line in lines if line.startswith('alignment,')]
        if len(rec)!=1 or len(rec[0])!=8 or len(align)!=1: raise RuntimeError('missing record '+name)
        count,ticks,warmup,wall,cpu,status,app,destroy=map(int,rec[0]); b,g=map(int,align[0])
        if (count,ticks,warmup)!=(n,sweeps,256) or wall<=0 or cpu<=0 or (aligned and (b or g)): raise RuntimeError('invalid record '+name)
        if digests.setdefault((n,sweeps,phase),(status,app,destroy))!=(status,app,destroy): raise RuntimeError('checksum mismatch '+name)
        return dict(count=n,phase=phase,mode=mode,workers=w,participate=part,aligned=aligned,backing_mod64=b,guards_mod64=g,repeat=rep,sweeps=ticks,warmup=warmup,block=a.blocks[0] if mode=='pool' else 0,elapsed_ns=wall,cpu_ns=cpu,update_ns=wall/ticks,ns_per_agent=wall/(n*ticks),cpu_ns_per_agent=cpu/(n*ticks),effective_cpus=cpu/wall,checksum=status,application_checksum=app,destruction_checksum=destroy)
    for n in (1,257):
        for phase in ('correlated','decorrelated'):
            for mode,w,part,z in [modes[0]]+[m for m in modes[1:] if m[1]==max(a.workers)]:
                measure(n,32,phase,mode,w,part,z,0,'verify')
    if a.verify_only: return
    for rep in range(a.repeats):
        em=[(w,part) for w in a.workers for part in (0,1)]; rng.shuffle(em)
        for w,part in em:
            name=f'empty-{w}-{part}-{rep}'
            run([exe,1,a.empty_sweeps,'pool',*a.cpus[:w]],name,dict(BREEZE_EMPTY='1',BREEZE_PARTICIPATE=str(part)))
            rec=[line.split(',')[1:] for line in (out/(name+'.log')).read_text().splitlines() if line.startswith('empty,')]
            ticks,wall,cpu=map(int,rec[0]); assert ticks==a.empty_sweeps and wall>0 and cpu>0
            empty_rows.append(dict(workers=w,participate=part,repeat=rep,sweeps=ticks,update_ns=wall/ticks,cpu_ns_per_update=cpu/ticks))
    for n in ([1000] if a.quick else a.counts):
        sweeps=32 if a.quick else a.sweeps
        for rep in range(a.repeats):
            phases=['correlated','decorrelated']; rng.shuffle(phases)
            for phase in phases:
                order=modes.copy(); rng.shuffle(order)
                for mode,w,part,z in order: rows.append(measure(n,sweeps,phase,mode,w,part,z,rep,'timing'))
    write_csv(out/'raw.csv',rows); write_csv(out/'empty.csv',empty_rows)
    groups={}
    for r in rows: groups.setdefault((r['count'],r['phase'],r['mode'],r['workers'],r['participate'],r['aligned']),{})[r['repeat']]=r
    summary=[]
    for (n,phase,mode,w,part,z),group in groups.items():
        base=groups[(n,phase,mode,w,0,0)]; mp=groups[(n,phase,mode,w,0,z)]; ma=groups[(n,phase,mode,w,part,0)]; serial=groups[(n,phase,'serial',1,0,0)]
        ratios=[r['update_ns']/base[k]['update_ns'] for k,r in group.items()]; med=statistics.median(r['update_ns'] for r in group.values())
        summary.append(dict(count=n,phase=phase,mode=mode,workers=w,participate=part,aligned=z,repetitions=len(group),median_update_ns=med,median_cpu_ns_per_agent=statistics.median(r['cpu_ns_per_agent'] for r in group.values()),paired_speedup=statistics.median(serial[k]['update_ns']/r['update_ns'] for k,r in group.items()),paired_ratio_vs_baseline=statistics.median(ratios),paired_ratio_participation=statistics.median(r['update_ns']/mp[k]['update_ns'] for k,r in group.items()),paired_ratio_alignment=statistics.median(r['update_ns']/ma[k]['update_ns'] for k,r in group.items()),ratio_spread_pct=100*(max(ratios)-min(ratios))/statistics.median(ratios),frame_budget_pct=med*60/1e7))
    write_csv(out/'summary.csv',summary)
    print(f'{len(rows)} timing records, {len(empty_rows)} empty dispatch records, checksum validation passed: {out}',flush=True)

if __name__=='__main__': main()
