#!/usr/bin/env python3
"""BT11P.5.3b.2 heterogeneous callback workloads; follows BT11P.5.3a protocol."""
import argparse
import csv
import datetime
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import statistics
import subprocess


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--cc', default='gcc')
    p.add_argument('--cpu', type=int)
    p.add_argument('--counts', nargs='+', type=int, default=[10000, 100000])
    p.add_argument('--frames', type=int, default=120)
    p.add_argument('--warmup', type=int, default=30)
    p.add_argument('--repeats', type=int, default=3)
    p.add_argument('--quick', action='store_true')
    p.add_argument('--verify-only', action='store_true')
    p.add_argument('--sanitizers', action='store_true')
    p.add_argument('--out', type=Path)
    p.add_argument('--seed', type=int, default=42)
    p.add_argument('--distributions', nargs='+', choices=['mixed','full','low'], default=['mixed','low'])
    p.add_argument('--patterns', nargs='+', choices=['varied','phase_correlated','clustered'], default=['varied','phase_correlated','clustered'])
    p.add_argument('--intensities', nargs='+', choices=['control','moderate','heavy'], default=['control','moderate','heavy'])
    p.add_argument('--no-calibration', action='store_true')
    a = p.parse_args()
    if not (a.quick or a.verify_only) and a.frames % 30: p.error('use complete 30-frame cycles')
    if len(set(a.patterns)) != len(a.patterns) or len(set(a.intensities)) != len(a.intensities): p.error('duplicate patterns or intensities')
    if not 1 <= a.frames <= 65000 or not 0 <= a.warmup <= 65000 or not 1 <= min(a.counts) or max(a.counts) > 1000000 or a.repeats < 1 or len(set(a.counts)) != len(a.counts):
        p.error('invalid frames/counts/repeats/warmup')
    if not 1 <= a.seed <= 2**32-1 or len(set(a.distributions)) != len(a.distributions): p.error('invalid seed or distributions')
    if a.sanitizers and not a.verify_only: p.error('sanitizers require --verify-only')
    if a.cpu is not None:
        if a.cpu not in os.sched_getaffinity(0): p.error('CPU unavailable')
        os.sched_setaffinity(0, {a.cpu})
    root = Path(__file__).resolve().parents[1]
    src = root/'benchmarks'
    fingerprints = json.loads((root/'scripts/bt11p5_3b2-fingerprints.json').read_text())
    for name, digest in fingerprints.items():
        if hashlib.sha256((root/name).read_bytes()).hexdigest() != digest:
            raise RuntimeError(f'fingerprint mismatch: {name}')
    out = (a.out or root/'benchmark-results'/('bt11p5_3b2-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve()
    out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1', UBSAN_OPTIONS='halt_on_error=1')
    opts = ['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie','-no-pie'] if a.sanitizers else ['-O3','-DNDEBUG']
    flags = [a.cc,'-std=c17','-D_POSIX_C_SOURCE=200809L','-Wall','-Wextra','-Wpedantic','-Wconversion','-Wshadow','-Werror',*opts]
    def run(cmd, name):
        with (out/(name+'.log')).open('w') as f:
            subprocess.run(list(map(str, cmd)), stdout=f, stderr=subprocess.STDOUT, check=True, env=env, timeout=600)
        return (out/(name+'.log')).read_text().strip()
    (out/'metadata.json').write_text(json.dumps(dict(options=vars(a), flags=flags, compiler=subprocess.check_output([a.cc,'--version'], text=True), affinity=sorted(os.sched_getaffinity(0)), platform=platform.uname()._asdict(), fingerprints=fingerprints), default=str, indent=2))
    for command in (['lscpu'], ['powerprofilesctl','get']):
        try: run(command, command[0])
        except (OSError, subprocess.CalledProcessError): pass
    schedules = [src/'bt11p5_1_schedule.c',src/'bt11p5_2_schedule.c']
    for stage, sources in [('reference-check',[schedules[0],src/'bt11p5_1_check.c']), ('check',[*schedules,src/'bt11p5_2_check.c']), ('phase-check',[*schedules,src/'bt11p5_3_phase.c',src/'bt11p5_3_check.c']), ('weighted-check',[*schedules,src/'bt11p5_3_phase.c',src/'bt11p5_3_weighted.c',src/'bt11p5_3b1_check.c'])]:
        run([*flags,*sources,'-o',out/stage],stage+'-compile')
        print(run([out/stage],stage))
    build = out/'build'
    run(['cmake','-S',root,'-B',build,f'-DCMAKE_C_COMPILER={a.cc}',f'-DCMAKE_BUILD_TYPE={"Debug" if a.sanitizers else "Release"}', '-DBREEZE_BUILD_TESTS=OFF','-DBREEZE_BUILD_EXAMPLES=OFF','-DBREEZE_BUILD_BENCHMARKS=OFF','-DBREEZE_ENABLE_LTO=OFF','-DBREEZE_ENABLE_TRACE=OFF',f'-DBREEZE_ENABLE_SANITIZERS={"ON" if a.sanitizers else "OFF"}'],'configure')
    run(['cmake','--build',build,'--parallel','4'],'build')
    exe = out/'bench'
    run([*flags,'-DBT11P3C_LAYOUT=2','-I',root/'include',*schedules,src/'bench_population_5_3b2.c',src/'bt11p5_3_phase.c',src/'bt11p5_3_weighted.c',build/'libbreeze.a','-lm','-o',exe],'bench-compile')
    original = out/'original-bench'
    run([*flags,'-DBT11P3C_LAYOUT=2','-I',root/'include',*schedules,src/'bench_population_5_3.c',src/'bt11p5_3_phase.c',build/'libbreeze.a','-lm','-o',original],'original-compile')
    fields = 'instance_bytes context_bytes evaluations min_due max_due status_hash order_hash application_hash destruction_hash'.split()
    policies = ['balanced_ordinal','load_aware','weighted_greedy','weighted_locality']
    modes = ['reference','grouped_ordered','grouped_direct'] if a.quick or a.verify_only else ['grouped_ordered','grouped_direct']
    counts = [1,19,257] if a.verify_only else [1000] if a.quick else a.counts
    distributions = ['mixed','full','low'] if a.verify_only else ['mixed'] if a.quick else a.distributions
    workloads = [(i,p) for i in a.intensities for p in a.patterns if i == 'moderate' or p == 'phase_correlated']
    if a.quick or a.verify_only: workloads = [(i,'phase_correlated') for i in ('control','moderate','heavy')]
    if not workloads: p.error('no workloads selected; control/heavy require phase_correlated')
    frames = 30 if a.quick or a.verify_only else a.frames
    warmup = 3 if a.verify_only else a.warmup
    repeats = 1 if a.quick or a.verify_only else a.repeats
    (out/'effective-options.json').write_text(json.dumps(dict(counts=counts,distributions=distributions,workloads=workloads,frames=frames,warmup=warmup,repeats=repeats,modes=modes,policies=policies),indent=2))
    rows, sample_rows, cycle_rows, calibration = [], [], [], []
    seen, semantic = {}, {}
    def weights(count, pattern):
        if pattern == 'varied': return [1 << ((i*17+i//7)%4) for i in range(count)]
        if pattern == 'phase_correlated': return [8 if i%30 == 0 else 1 for i in range(count)]
        if pattern == 'clustered': return [8 if i<count//4 else 1 for i in range(count)]
        return [int(pattern.removeprefix('uniform'))]*count
    def execute(count, dist, policy, mode, intensity, pattern, rep, measured, pre, prefix=''):
        label = f'{prefix}{count}-{dist}-{policy}-{mode}-{intensity}-{pattern}-{rep}'
        lines = run([exe,count,measured,pre,dist,'consecutive',mode,policy,a.seed,pattern,intensity],label).splitlines()
        values = list(map(int,lines[0].split(',')))
        phase_ns, phase_hash = map(int,lines[1].split(','))
        histogram = list(map(int,lines[2].split(',')))
        weighted = list(map(int,lines[3].split(',')))
        work_hash, calls, iterations, rounds = map(int,lines[4].split(','))
        samples = [tuple(map(int,line.split(','))) for line in lines[5:]]
        if len(values)!=len(fields) or len(histogram)!=30 or len(weighted)!=30 or len(samples)!=measured: raise RuntimeError('invalid output')
        if rounds != {'control':0,'moderate':16,'heavy':64}[intensity]: raise RuntimeError('rounds mismatch')
        periods = [1 if dist=='full' else 30 if dist=='low' else 1 if j%20==0 else 2 if j%20<4 else 6 if j%20<10 else 30 for j in range(count)]
        w = weights(count,pattern)
        if sum(histogram)!=sum(30//period for period in periods) or sum(weighted)!=sum(v*(30//period) for v,period in zip(w,periods)): raise RuntimeError('cycle totals mismatch')
        key = count,dist,policy,pattern
        if seen.setdefault(key,(phase_hash,histogram,weighted))!=(phase_hash,histogram,weighted): raise RuntimeError('assignment mismatch')
        elapsed,due,loads = map(list,zip(*samples))
        if due != [histogram[(pre+j)%30] for j in range(measured)] or loads != [weighted[(pre+j)%30] for j in range(measured)]: raise RuntimeError('frame coverage mismatch')
        if calls!=sum(histogram[j%30] for j in range(pre+measured)) or iterations!=rounds*sum(weighted[j%30] for j in range(pre+measured)): raise RuntimeError('callback work mismatch')
        row = dict(count=count,distribution=dist,policy=policy,mode=mode,intensity=intensity,pattern=pattern,repeat=rep,frames=measured,phase_ns=phase_ns,phase_hash=phase_hash,work_hash=work_hash,calls=calls,iterations=iterations,rounds=rounds,**dict(zip(fields,values)))
        if (sum(due),min(due),max(due))!=(row['evaluations'],row['min_due'],row['max_due']): raise RuntimeError('evaluation mismatch')
        # Intensity must not alter original guard behavior. Different phase assignments may.
        skey = (key,pre,measured)
        digest = tuple(row[k] for k in ('status_hash','application_hash','destruction_hash'))
        if semantic.setdefault(skey,digest)!=digest: raise RuntimeError('guard semantic mismatch')
        ordered = sorted(elapsed)
        corr = statistics.correlation(loads,elapsed) if len(set(loads))>1 and len(set(elapsed))>1 else None
        row.update(mean_ns=statistics.mean(elapsed),p50_ns=statistics.median(elapsed),p95_ns=ordered[math.ceil(.95*measured)-1],p99_ns=ordered[math.ceil(.99*measured)-1],max_ns=max(elapsed),ns_per_due=sum(elapsed)/sum(due) if sum(due) else None,cycle_mean_due=statistics.mean(histogram),cycle_min_due=min(histogram),cycle_max_due=max(histogram),cycle_stddev_due=statistics.pstdev(histogram),cycle_mean_weight=statistics.mean(weighted),cycle_min_weight=min(weighted),cycle_max_weight=max(weighted),cycle_stddev_weight=statistics.pstdev(weighted),weight_latency_corr=corr,frame_budget_percent=statistics.mean(elapsed)*60/1e7)
        if not prefix:
            sample_rows.extend(dict(count=count,distribution=dist,policy=policy,mode=mode,intensity=intensity,pattern=pattern,repeat=rep,frame=pre+j,elapsed_ns=t,due=n,weighted_due=l) for j,(t,n,l) in enumerate(samples))
        return row
    def write_csv(name,data):
        with (out/name).open('w',newline='') as f:
            writer=csv.DictWriter(f,fieldnames=list(data[0])); writer.writeheader(); writer.writerows(data)
    # Full-frequency calibration, identical guard history for all weight classes.
    # This is total evaluation cost, not an isolated callback microbenchmark.
    if not a.no_calibration and not a.verify_only:
        for rep in range(repeats):
            for intensity in ('control','moderate','heavy'):
                for pattern in ('uniform1','uniform2','uniform4','uniform8'):
                    calibration.append(execute(1000 if a.quick else 10000,'full','balanced_ordinal','grouped_ordered',intensity,pattern,rep,30,warmup,'calibration-'))
        write_csv('calibration.csv',calibration)
    for count in counts:
        for dist in distributions:
            for intensity,pattern in workloads:
                for rep in range(repeats):
                    result={}
                    for policy in policies[rep%4:]+policies[:rep%4]:
                        compared={}
                        for mode in modes[rep%len(modes):]+modes[:rep%len(modes)]:
                            row=execute(count,dist,policy,mode,intensity,pattern,rep,frames,warmup)
                            compared[mode]=row
                            result[policy,mode]=row
                        ref=compared.get('reference',compared['grouped_ordered'])
                        for mode,row in compared.items():
                            keys=tuple(fields)+('phase_hash','work_hash','calls','iterations','rounds')
                            for k in keys:
                                if k=='order_hash' and mode=='grouped_direct': continue
                                if row[k]!=ref[k]: raise RuntimeError(f'oracle mismatch {mode} {k}')
                    for (policy,mode),row in result.items():
                        base=result['balanced_ordinal',mode]
                        row['speedup']=base['mean_ns']/row['mean_ns']
                        row['p99_speedup']=base['p99_ns']/row['p99_ns']
                        rows.append(row)
    # Keep the unmodified guard as a separate control. Verify the wrapper does
    # not alter status/lifecycle semantics; compare timing only as context.
    originals=[]
    for row in rows:
        if row['intensity']!='control' or row['pattern']!='phase_correlated' or row['policy'] not in ('balanced_ordinal','load_aware'): continue
        count,dist,policy,mode,rep=(row[k] for k in ('count','distribution','policy','mode','repeat'))
        lines=run([original,count,frames,warmup,dist,'consecutive',mode,policy,a.seed],f'original-{count}-{dist}-{policy}-{mode}-{rep}').splitlines()
        baseline=dict(zip(fields,map(int,lines[0].split(','))))
        for k in fields[2:]:
            if baseline[k]!=row[k]: raise RuntimeError(f'original guard mismatch: {k}')
        _,phase_hash=map(int,lines[1].split(','))
        if phase_hash!=row['phase_hash']: raise RuntimeError('original phase mismatch')
        hist=list(map(int,lines[2].split(',')))
        if hist!=seen[count,dist,policy,'phase_correlated'][1]: raise RuntimeError('original histogram mismatch')
        pairs=[tuple(map(int,line.split(','))) for line in lines[3:]]
        if len(pairs)!=frames or [n for _,n in pairs]!=[hist[(warmup+j)%30] for j in range(frames)]: raise RuntimeError('original sample mismatch')
        times=[t for t,_ in pairs]
        originals.append(dict(count=count,distribution=dist,policy=policy,mode=mode,repeat=rep,frames=frames,**baseline,mean_ns=statistics.mean(times),p95_ns=sorted(times)[math.ceil(.95*frames)-1],p99_ns=sorted(times)[math.ceil(.99*frames)-1],max_ns=max(times),wrapped_mean_ns=row['mean_ns']))
    if originals: write_csv('original.csv',originals)
    for (count,dist,policy,pattern),(phase_hash,histogram,weighted) in seen.items():
        cycle_rows.extend(dict(count=count,distribution=dist,policy=policy,pattern=pattern,phase_hash=phase_hash,frame=j,due=n,weighted_due=w) for j,(n,w) in enumerate(zip(histogram,weighted)))
    write_csv('raw.csv',rows); write_csv('samples.csv',sample_rows); write_csv('cycle.csv',cycle_rows)
    group_keys=('count','distribution','policy','mode','intensity','pattern')
    groups={}
    for row in rows: groups.setdefault(tuple(row[k] for k in group_keys),[]).append(row)
    metrics=('mean_ns','p50_ns','p95_ns','p99_ns','max_ns','ns_per_due','cycle_mean_due','cycle_min_due','cycle_max_due','cycle_stddev_due','cycle_mean_weight','cycle_min_weight','cycle_max_weight','cycle_stddev_weight','weight_latency_corr','frame_budget_percent','speedup','p99_speedup','phase_ns')
    summary=[]
    for key,group in groups.items():
        summary.append(dict(zip(group_keys,key),**{k:statistics.median(v) if (v:=[r[k] for r in group if r[k] is not None]) else None for k in metrics}))
    write_csv('summary.csv',summary)
    print(f'{len(rows)} runs: oracle digests and callback work PASS; {len(originals)} original guard comparisons PASS; {out}')

if __name__=='__main__': main()
