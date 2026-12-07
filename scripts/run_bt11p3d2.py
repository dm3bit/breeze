#!/usr/bin/env python3
"""BT11P.3d.2: software prefetching."""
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
import time

LAYOUTS = ['narrow']
MODES = [f'{layout}_{access}' for access in ('index','linear') for layout in LAYOUTS]
BLOCKS = [16,32,64,128,256,512,1024]
ORDERS = ['sequential','shuffled']
def cases(stage, distances, targets):
    orders=['shuffled'] if stage=='screen' else ['shuffled','sequential','blocks-32','blocks-256']
    result=[('narrow_linear','sequential')]
    for order in orders:
        result.append(('narrow_index',order))
        for distance in distances:
            for target in targets:
                result.append(('narrow_index',f'{order}@{target}-{distance}'))
    if stage=='screen': result.append(('narrow_index','sequential'))
    return result
FIELDS = ['workload','count','order','sweeps','warmup','elapsed_ns','ns_per_agent','checksum','nodes','state_bytes','context_bytes','instance_bytes','application_checksum','destruction_checksum']

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def command(args, log, env=None):
    with log.open('w') as f:
        try:
            subprocess.run([str(a) for a in args], stdout=f, stderr=subprocess.STDOUT, check=True, env=env)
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
    raw, counters, all_rows = [], [], []
    for job in manifest:
        path = out/job['log']
        if not path.exists():
            raise RuntimeError(f'missing run: {path}')
        row, events = read_result(path)
        for key in ('workload','count','order','sweeps'):
            if str(job[key]) != row[key]: raise RuntimeError(f'mismatched {key}: {path}')
        all_rows.append(row)
        if job['kind']=='timing': raw.append({'repeat':job['repeat'], **row})
        else:
            for name, value, enabled, running, per_agent in events:
                counters.append(dict(repeat=job['repeat'],workload=row['workload'],count=row['count'],order=row['order'],event=name,
                    raw=value,time_enabled=enabled,time_running=running,running_fraction=int(running)/int(enabled),scaled_per_agent=per_agent))
    write_csv(out/'raw.csv',['repeat',*FIELDS],raw)
    write_csv(out/'counters.csv',['repeat','workload','count','order','event','raw','time_enabled','time_running','running_fraction','scaled_per_agent'],counters)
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
    for count in sorted({r['count'] for r in raw},key=int):
        reps=sorted({r['repeat'] for r in raw if r['count']==count})
        configurations=sorted({(r['workload'],r['order']) for r in raw if r['count']==count})
        for mode,order in configurations:
            ratios=[]; recoveries=[]
            for rep in reps:
                candidate=lookup[mode,count,order,rep]
                seq=lookup[mode,count,order.split('@')[0],rep]
                shuffled=lookup['narrow_index',count,'shuffled',rep]
                ratios.append(candidate/seq)
                if order.startswith('shuffled@') and shuffled>lookup['narrow_index',count,'sequential',rep]: recoveries.append(100*(shuffled-candidate)/(shuffled-lookup['narrow_index',count,'sequential',rep]))
            med=statistics.median(ratios)
            spread=(max(ratios)-min(ratios))/med*100
            paired.append(dict(workload=mode,count=count,order=order,median_ratio_to_matched_no_prefetch=med,spread_pct=spread,repetitions=len(ratios),locality_recovery_pct=statistics.median(recoveries) if recoveries else '',valid_recovery_pairs=len(recoveries),classification='SMOKE' if len(ratios)<3 else 'NOISY' if spread>5 else 'STABLE'))
    write_csv(out/'ratios.csv',list(paired[0]),paired)
    # The population visits are independent, so matched digests must agree
    # across variants AND traversal order, before and after destruction.
    matched={}
    layouts={}
    for row in all_rows:
        key=(row['count'],row['warmup'],row['sweeps'])
        values=tuple(row[k] for k in ('nodes','state_bytes','instance_bytes','checksum','application_checksum','destruction_checksum'))
        if key in matched and matched[key]!=values:
            raise RuntimeError(f'matched semantic checksum differs: {key}, {row}')
        matched[key]=values
        mode=row['workload']
        layout=tuple(int(row[k]) for k in ('nodes','state_bytes','instance_bytes','context_bytes'))
        if mode in layouts and layouts[mode]!=layout:
            raise RuntimeError(f'inconsistent layout: {mode}')
        layouts[mode]=layout
    if set(layouts)!=set(MODES) or len({v[:3] for v in layouts.values()})!=1:
        raise RuntimeError('instance layout isolation failed')
    for name in LAYOUTS:
        if layouts[name+'_index']!=layouts[name+'_linear']:
            raise RuntimeError('context layout mismatch')
    if layouts['narrow_index'][3]!=120: raise RuntimeError('expected narrow context size missing')
    storage=[]
    for job in manifest:
        lines=[line.split(',')[1:] for line in (out/job['log']).read_text().splitlines() if line.startswith('storage,')]
        if len(lines)!=1 or len(lines[0])!=5: raise RuntimeError('missing storage accounting')
        stride,backing_bytes,separate_context_bytes,indices,context_offset=map(int,lines[0]); count=job['count']; mode=job['workload']
        instance_size,context_size=layouts[mode][2:]
        if backing_bytes!=count*stride or indices!=(count*8 if mode.endswith('_index') else 0):
            raise RuntimeError('incorrect backing or traversal storage (x86-64 experiment)')
        if stride!=instance_size or separate_context_bytes!=count*context_size or context_offset:
            raise RuntimeError('incorrect separate layout')
        storage.append(dict(workload=mode,count=count,order=job['order'],repeat=job['repeat'],kind=job['kind'],stride=stride,
            backing_bytes=backing_bytes,separate_context_bytes=separate_context_bytes,index_bytes=indices,context_offset=context_offset,
            slot_padding_bytes=0,
            total_requested_bytes=backing_bytes+separate_context_bytes+indices))
    write_csv(out/'storage.csv',list(storage[0]),storage)
    write_csv(out/'layout.csv',['workload','nodes','state_bytes','instance_bytes','header_bytes','context_bytes'],
        [dict(workload=m,nodes=v[0],state_bytes=v[1],instance_bytes=v[2],header_bytes=v[2]-v[1],context_bytes=v[3])
         for m,v in layouts.items()])
    counter_groups={}
    for row in counters:
        counter_groups.setdefault((row['workload'],row['count'],row['order'],row['event']),[]).append(row)
    counter_summary=[]
    for (mode,count,order,event),rows in sorted(counter_groups.items()):
        samples=[float(r['scaled_per_agent']) for r in rows]
        med=statistics.median(samples)
        counter_summary.append(dict(workload=mode,count=count,order=order,event=event,repetitions=len(samples),
            median_per_agent=med,min_per_agent=min(samples),max_per_agent=max(samples),
            spread_pct=(max(samples)-min(samples))/med*100 if med else 0,
            min_running_fraction=min(float(r['running_fraction']) for r in rows)))
    write_csv(out/'counter_summary.csv',['workload','count','order','event','repetitions','median_per_agent',
        'min_per_agent','max_per_agent','spread_pct','min_running_fraction'],counter_summary)
    print(f'{len(raw)} timing runs, {len(result)} summary rows, {len(counters)} available counter records: {out}')

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--cc',default='gcc'); p.add_argument('--cpu',type=int,default=0)
    p.add_argument('--repeats',type=int,default=4); p.add_argument('--counts',nargs='+',type=int,default=[100000])
    p.add_argument('--stage',choices=['screen','validate'],default='screen')
    p.add_argument('--distances',nargs='+',type=int)
    p.add_argument('--targets',nargs='+',choices=['context','instance','both','lines'],default=['context','instance','both','lines'])
    p.add_argument('--large',action='store_true',help='include one million agents (high memory and warmup cost)')
    p.add_argument('--quick',action='store_true'); p.add_argument('--no-counters',action='store_true')
    p.add_argument('--counter-repeats',type=int,help='default 3; quick mode 1')
    p.add_argument('--sanitizers',action='store_true'); p.add_argument('--verify-only',action='store_true')
    p.add_argument('--out',type=Path); p.add_argument('--analyze',type=Path)
    args=p.parse_args()
    if args.analyze: analyze(args.analyze); return
    if args.cpu not in os.sched_getaffinity(0): p.error('CPU not in allowed affinity mask')
    counter_repeats=args.counter_repeats if args.counter_repeats is not None else (1 if args.quick else 3)
    if args.repeats<1 or counter_repeats<1: p.error('repeats must be positive')
    counts=sorted(set(([1000] if args.quick else args.counts)+([1000000] if args.large else [])))
    if any(c<1 or c>1000000 for c in counts): p.error('counts must be in 1..1000000')
    distances=sorted(set(args.distances or ([1,2,4,8,16,32] if args.stage=='screen' else [8])))
    if args.quick: distances=[4]
    if any(d<1 or d>1024 for d in distances): p.error('distances must be in 1..1024')
    root=Path(__file__).resolve().parents[1]
    fingerprints=json.loads((root/'scripts/bt11p2-fingerprints.json').read_text())
    for name, expected in fingerprints.items():
        if sha(root/name)!=expected: raise RuntimeError(f'BT11 baseline fingerprint mismatch: {name}')
    experimental=json.loads((root/'scripts/bt11p2c-fingerprints.json').read_text())
    for name, expected in experimental.items():
        if sha(root/name)!=expected: raise RuntimeError(f'BT11P.2c experimental fingerprint mismatch: {name}')
    new_fingerprints=json.loads((root/'scripts/bt11p2d-fingerprints.json').read_text())
    for name,expected in new_fingerprints.items():
        if sha(root/name)!=expected: raise RuntimeError(f'BT11P.2d experimental fingerprint mismatch: {name}')
    population_fingerprints=json.loads((root/'scripts/bt11p3a-fingerprints.json').read_text())
    for name,expected in population_fingerprints.items():
        if sha(root/name)!=expected: raise RuntimeError(f'BT11P.3a fingerprint mismatch: {name}')
    combined_fingerprints=json.loads((root/'scripts/bt11p3b-fingerprints.json').read_text())
    for name,expected in combined_fingerprints.items():
        if sha(root/name)!=expected: raise RuntimeError(f'BT11P.3b fingerprint mismatch: {name}')
    context_fingerprints=json.loads((root/'scripts/bt11p3c-fingerprints.json').read_text())
    for name,expected in context_fingerprints.items():
        if sha(root/name)!=expected: raise RuntimeError(f'BT11P.3c fingerprint mismatch: {name}')
    traversal_fingerprints=json.loads((root/'scripts/bt11p3d1-fingerprints.json').read_text())
    for name,expected in traversal_fingerprints.items():
        if sha(root/name)!=expected: raise RuntimeError(f'BT11P.3d.1 fingerprint mismatch: {name}')
    out=(args.out or root/'benchmark-results'/('bt11p3d2-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve()
    out.mkdir(parents=True,exist_ok=False)
    core=['benchmarks/bt11p2_specialized.c','benchmarks/bt11p2c.c','benchmarks/bt11p3a_storage.c']
    prefetch_fingerprints=json.loads((root/'scripts/bt11p3d2-fingerprints.json').read_text())
    for name,expected in prefetch_fingerprints.items():
        if sha(root/name)!=expected: raise RuntimeError(f'prefetch fingerprint mismatch: {name}')
    sources=sorted(set(prefetch_fingerprints)|set(experimental)|set(new_fingerprints)|set(population_fingerprints)|set(combined_fingerprints)|set(context_fingerprints)|set(traversal_fingerprints))
    build=out/'build'; executables={}; compile_commands={}
    flags=[args.cc,'-D_GNU_SOURCE','-std=c17','-O3','-DNDEBUG','-Wall','-Wextra','-Wpedantic','-Wconversion','-Wshadow','-Werror','-I',root/'include','-I',root/'src']
    def verify(directory, name, trace=False, san=False):
        build_flags=['-DCMAKE_C_FLAGS=-fno-pie','-DCMAKE_EXE_LINKER_FLAGS=-no-pie'] if san else ['-DCMAKE_C_FLAGS_RELEASE=-O3 -DNDEBUG']
        command(['cmake','-S',root,'-B',directory,f'-DCMAKE_BUILD_TYPE={"Debug" if san else "Release"}',f'-DCMAKE_C_COMPILER={args.cc}',
            *build_flags,'-DBREEZE_BUILD_TESTS=OFF','-DBREEZE_BUILD_EXAMPLES=OFF','-DBREEZE_BUILD_BENCHMARKS=OFF',
            f'-DBREEZE_ENABLE_TRACE={"ON" if trace else "OFF"}','-DBREEZE_ENABLE_LTO=OFF',f'-DBREEZE_ENABLE_SANITIZERS={"ON" if san else "OFF"}'],out/(name+'configure.log'))
        command(['cmake','--build',directory,'--parallel','4'],out/(name+'build.log'))
        check_flags=flags if not san else [f for f in flags if f not in ('-O3','-DNDEBUG')]+['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie','-no-pie']
        env=dict(os.environ,ASAN_OPTIONS='detect_leaks=1:halt_on_error=1',UBSAN_OPTIONS='halt_on_error=1') if san else None
        transcripts=set()
        for layout in LAYOUTS:
            index=0 if layout=="original" else 2
            label=name+layout+'-'
            check=out/(label+'check_specialized')
            layout_flags=[f'-DBT11P3C_LAYOUT={index}','-include',root/'benchmarks/bt11p3c_model.h']
            command([*check_flags,*layout_flags,*(['-DBREEZE_ENABLE_TRACE=1'] if trace else []),root/'benchmarks/bt11p3c_check.c',
                *[root/s for s in core],directory/'libbreeze.a','-lm','-o',check],out/(label+'check-compile.log'))
            log=out/(label+'check.log')
            command([check],log,env=env)
            digest=[line for line in log.read_text().splitlines() if line.startswith('transcript,')]
            if len(digest)!=1: raise RuntimeError(f'missing transcript: {log}')
            transcripts.add(digest[0])
        if len(transcripts)!=1: raise RuntimeError(f'cross-layout differential transcript mismatch: {name}')
        print(f'{name or "release-"} narrow-layout differential verification passed',flush=True)
    order_check=out/'order_check'
    command([*flags,root/'benchmarks/bt11p3d1_order_check.c','-o',order_check],out/'order-compile.log')
    command([order_check],out/'order-check.log')
    if args.sanitizers:
        command([*flags,'-fsanitize=address,undefined','-fno-pie','-no-pie',root/'benchmarks/bt11p3d1_order_check.c','-o',out/'order_check_san'],out/'order-san-compile.log')
        command([out/'order_check_san'],out/'order-san-check.log')
    verify(build,'')
    verify(out/'build-trace','trace-',trace=True)
    if args.sanitizers:
        verify(out/'build-san','san-',san=True)
        verify(out/'build-san-trace','san-trace-',trace=True,san=True)
    for layout in LAYOUTS:
        index=0 if layout=="original" else 2
        exe=out/('bench_prefetch_d2_'+layout)
        cc_args=[*flags,f'-DBT11P3C_LAYOUT={index}','-include',root/'benchmarks/bt11p3c_model.h',root/'benchmarks/bench_prefetch_d2.c',*[root/s for s in core],build/'libbreeze.a','-lm','-o',exe]
        command(cc_args,out/(layout+'-compile.log'))
        command(['nm','-S','--size-sort',exe],out/(layout+'-symbols.log'))
        command(['objdump','-dr','--disassemble=bt11p2d_tick',exe],out/(layout+'-tick-disassembly.log'))
        executables[layout]=exe; compile_commands[layout]=list(map(str,cc_args))
    # Test the public experiment bound without contaminating timing samples.
    # These runs start from zero and include the full warmup and finalization.
    digests=set()
    for layout,exe in executables.items():
        log=out/(layout+'-boundary.log')
        command(['taskset','-c',args.cpu,exe,layout+'_linear',1,'sequential',65000,'timing'],log)
        row,_=read_result(log)
        digests.add(tuple(row[k] for k in ('checksum','application_checksum','destruction_checksum')))
        with (out/(layout+'-boundary-rejected.log')).open('w') as f:
            result=subprocess.run(['taskset','-c',str(args.cpu),str(exe),layout+'_linear','1','sequential','65001','timing'],stdout=f,stderr=subprocess.STDOUT)
            if result.returncode!=1: raise RuntimeError(f'over-limit workload not rejected: {layout}')
            f.write('65001 measured sweeps rejected: PASS\n')
    if len(digests)!=1: raise RuntimeError('maximum-duration checksum mismatch')
    print('65000 measured sweeps accepted and 65001 rejected: PASS',flush=True)
    metadata=dict(compiler=subprocess.check_output([args.cc,'--version'],text=True),platform=platform.platform(),cpu=args.cpu,
                  binary_sha256={k:sha(v) for k,v in executables.items()},production_fingerprints=fingerprints,benchmark_fingerprints={s:sha(root/s) for s in sources},
                  compile_commands=compile_commands,counts=counts,repeats=args.repeats,counter_repeats=counter_repeats,stage=args.stage,distances=distances,targets=args.targets,quick=args.quick,sanitizers=args.sanitizers,verify_only=args.verify_only)
    for key,path in [('cpuinfo','/proc/cpuinfo'),('perf_event_paranoid','/proc/sys/kernel/perf_event_paranoid'),
                     ('governor',f'/sys/devices/system/cpu/cpu{args.cpu}/cpufreq/scaling_governor'),('epp',f'/sys/devices/system/cpu/cpu{args.cpu}/cpufreq/energy_performance_preference'),('no_turbo','/sys/devices/system/cpu/intel_pstate/no_turbo'),('core_type',f'/sys/devices/system/cpu/cpu{args.cpu}/topology/core_type')]:
        try: metadata[key]=Path(path).read_text()
        except OSError: pass
    def optional_text(path):
        try: return Path(path).read_text().strip()
        except OSError: return ''
    sensors={str(sensor/'temp'):optional_text(sensor/'type') for sensor in sorted(Path('/sys/class/thermal').glob('thermal_zone*')) if (sensor/'temp').exists()}
    metadata['temperature_sources']=sensors
    (out/'metadata.json').write_text(json.dumps(metadata,indent=2))
    if args.verify_only:
        print(f'verification complete: {out}'); return
    jobs=[]
    configurations=cases(args.stage,distances,list(dict.fromkeys(args.targets)))
    for rep in range(1,args.repeats+1):
        for c in counts:
            sweeps=32 if args.quick else min(65000,max(8,(2000000+c-1)//c))
            variants=configurations.copy()
            random.Random(11601+rep).shuffle(variants)
            for m,o in variants:
                jobs.append(dict(kind='timing',repeat=rep,workload=m,count=c,order=o,sweeps=sweeps,log=f'timing-{rep}-{m}-{c}-{o}.log'))
    if not args.no_counters:
        c=max(counts)
        selected=[(m,o) for m,o in configurations if '@' not in o or args.stage=='validate' or o.endswith(('-4','-8','-16'))]
        for rep in range(1,counter_repeats+1):
            sweeps=32 if args.quick else min(65000,max(16,(4000000+c-1)//c))
            variants=selected.copy(); random.Random(11701+rep).shuffle(variants)
            for m,o in variants:
                jobs.append(dict(kind='counters',repeat=rep,workload=m,count=c,order=o,sweeps=sweeps,log=f'counters-{rep}-{m}-{c}-{o}.log'))
    (out/'manifest.json').write_text(json.dumps(jobs,indent=2))
    freq=f'/sys/devices/system/cpu/cpu{args.cpu}/cpufreq/scaling_cur_freq'
    with (out/'environment.csv').open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=['job','stage','monotonic_ns','scaling_cur_freq_khz','thermal_zones_mC'])
        writer.writeheader()
        def sample(job,stage):
            writer.writerow(dict(job=job,stage=stage,monotonic_ns=time.monotonic_ns(),
                scaling_cur_freq_khz=optional_text(freq),thermal_zones_mC=json.dumps({path:optional_text(path) for path in sensors})))
            f.flush()
        for i,j in enumerate(jobs,1):
            print(f'{i}/{len(jobs)} {j["log"]}',flush=True)
            sample(j['log'],'before')
            command(['taskset','-c',args.cpu,executables[j['workload'].split('_')[0]],j['workload'],j['count'],j['order'],j['sweeps'],j['kind']],out/j['log'])
            sample(j['log'],'after')
    analyze(out)

if __name__=='__main__': main()
